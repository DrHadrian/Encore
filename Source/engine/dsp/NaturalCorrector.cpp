// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "engine/dsp/NaturalCorrector.h"

#include <algorithm>
#include <cmath>

namespace encore::dsp
{

namespace
{
    constexpr double pi = 3.14159265358979323846;

    using Matrix = std::array<Complex, 4>;   // row-major 2 x 2

    Matrix multiply (const Matrix& a, const Matrix& b) noexcept
    {
        return { a[0] * b[0] + a[1] * b[2], a[0] * b[1] + a[1] * b[3],
                 a[2] * b[0] + a[3] * b[2], a[2] * b[1] + a[3] * b[3] };
    }

    /** A placed band's scalar response h as a matrix on (L, R). */
    Matrix placed (NaturalCorrector::Place place, Complex h) noexcept
    {
        const Complex one { 1.0, 0.0 };

        switch (place)
        {
            case NaturalCorrector::Place::left:  return { h, {}, {}, one };
            case NaturalCorrector::Place::right: return { one, {}, {}, h };
            case NaturalCorrector::Place::mid:   return { 0.5 * (h + one), 0.5 * (h - one), 0.5 * (h - one), 0.5 * (h + one) };
            case NaturalCorrector::Place::side:  return { 0.5 * (one + h), 0.5 * (one - h), 0.5 * (one - h), 0.5 * (one + h) };
            case NaturalCorrector::Place::stereo:
            default:                             return { h, {}, {}, h };
        }
    }

    bool sameDesign (const FilterBandDesign& a, const FilterBandDesign& b) noexcept
    {
        if (a.numSections != b.numSections)
            return false;

        for (int s = 0; s < a.numSections; ++s)
        {
            const auto& x = a.sections[(size_t) s];
            const auto& y = b.sections[(size_t) s];

            if (x.b0 != y.b0 || x.b1 != y.b1 || x.b2 != y.b2 || x.a1 != y.a1 || x.a2 != y.a2)
                return false;
        }

        return true;
    }
}

//==============================================================================
NaturalCorrector::Sizes NaturalCorrector::sizesFor (double rate, double tapsAfterFactor) noexcept
{
    Sizes s;
    s.latency = std::max (1, (int) std::lround (latencyMs * rate / 1000.0));
    s.before = std::min (s.latency, 144);
    s.after = std::min ((int) std::lround (tapsAfterFactor * s.latency), 288);
    s.bins = 512;

    while (s.bins < 2 * (s.latency + s.after + 1))
        s.bins *= 2;

    return s;
}

void NaturalCorrector::prepare (double rate, double tapsAfterFactor)
{
    sampleRate = rate;
    sizes = sizesFor (rate, tapsAfterFactor);
    taps = sizes.before + sizes.after + 1;
    firstTap = sizes.latency - sizes.before;
    const auto length = firstTap + taps;
    numPartitions = std::max (1, (length - blockSize + blockSize - 1) / blockSize);
    half = sizes.bins / 2 + 1;

    slotRatio.assign ((size_t) (maxSlots * half), Complex { 1.0, 0.0 });
    slotAnalog.assign ((size_t) (maxSlots * half), Complex { 1.0, 0.0 });
    slotDigital.assign ((size_t) (maxSlots * half), Complex { 1.0, 0.0 });
    unitCircle.resize ((size_t) half);
    delays.resize ((size_t) half);

    for (int k = 0; k < half; ++k)
        delays[(size_t) k] = std::polar (1.0, -2.0 * pi * k * sizes.latency / sizes.bins);


    for (int k = 0; k < half; ++k)
        unitCircle[(size_t) k] = std::polar (1.0, -2.0 * pi * (k == 0 ? 1.0e-3 : (double) k) / sizes.bins);

    for (auto& t : targets)
        t.assign ((size_t) half, Complex {});

    for (auto& w : weights)
        w.assign ((size_t) half, 0.0);

    spectrum.assign ((size_t) sizes.bins, {});
    fft.prepare (std::max (sizes.bins, 2 * blockSize));
    col.assign ((size_t) taps, 0.0);
    rhs.assign ((size_t) taps, 0.0);
    solution.assign ((size_t) taps, 0.0);
    forward.assign ((size_t) taps, 0.0);

    for (auto& d : designed)
        d.assign ((size_t) taps, 0.0);

    for (auto& set : sets)
    {
        for (auto& t : set.taps)
            t.assign ((size_t) length, 0.0);

        for (auto& p : set.partitions)
            p.assign ((size_t) (numPartitions * 2 * blockSize), {});
    }

    for (auto& h : history)
        h.assign ((size_t) (2 * blockSize), 0.0f);

    inputLeft.assign ((size_t) (numPartitions * 2 * blockSize), {});
    inputRight.assign ((size_t) (numPartitions * 2 * blockSize), {});
    work.assign ((size_t) (2 * blockSize), {});
    workRight.assign ((size_t) (2 * blockSize), {});

    for (auto& s : slots)
    {
        s.count = 0;
        s.place = Place::stereo;
        s.fresh = false;
    }

    designsDone = 0;
    designNow();
    reset();
}

void NaturalCorrector::reset() noexcept
{
    for (auto& h : history)
        std::fill (h.begin(), h.end(), 0.0f);

    std::fill (inputLeft.begin(), inputLeft.end(), Fft::Complex {});
    std::fill (inputRight.begin(), inputRight.end(), Fft::Complex {});
    previousBlock.fill (0.0f);
    currentBlock.fill (0.0f);

    for (auto& t : tailOut)
        t.fill (0.0f);

    historyIndex = newestBlock = position = 0;
    fadePosition = blockSize;
}

void NaturalCorrector::setNumChannels (int channels) noexcept
{
    channels = std::clamp (channels, 1, 2);

    if (channels != numChannels)
    {
        numChannels = channels;
        pending = true;
    }
}

template <typename BandAt>
void NaturalCorrector::setSlotFrom (int index, BandAt&& bandAt, int count, Place place) noexcept
{
    if (index < 0 || index >= maxSlots)
        return;

    auto& slot = slots[(size_t) index];
    count = std::clamp (count, 0, maxBandsPerSlot);
    auto changed = count != slot.count || (count > 0 && place != slot.place);

    for (int i = 0; i < count && ! changed; ++i)
        changed = ! sameDesign (slot.bands[(size_t) i].design, bandAt (i).design);

    if (! changed)
        return;

    for (int i = 0; i < count; ++i)
        slot.bands[(size_t) i] = bandAt (i);

    slot.count = count;
    slot.place = place;
    slot.fresh = false;
    pending = true;
}

void NaturalCorrector::setSlot (int index, const MatchedZBand* bands, int count, Place place) noexcept
{
    setSlotFrom (index, [bands] (int i) -> const MatchedZBand& { return bands[i]; }, count, place);
}

void NaturalCorrector::setSlot (int index, const MatchedZBand* const* bands, int count, Place place) noexcept
{
    setSlotFrom (index, [bands] (int i) -> const MatchedZBand& { return *bands[i]; }, count, place);
}

bool NaturalCorrector::advanceDesign (int units) noexcept
{
    if (! isDesigning())
        return true;

    if (stepDesign (units))
    {
        // Nothing plays yet: the new kernels play from the start, no fade.
        current = 1 - current;
        fadePosition = blockSize;
    }

    return ! isDesigning();
}

int NaturalCorrector::unitsPerDesign() const noexcept
{
    int sections = 0;

    for (const auto& slot : slots)
        for (int i = 0; i < slot.count; ++i)
            sections += slot.bands[(size_t) i].numSections;

    const auto kernels = numKernelsFor (designForm);
    return sections * half + half * (1 + maxSlots / 4)
           + kernels * (half + Fft::unitsFor (sizes.bins) + 2 * taps * taps)
           + 4 * numPartitions * (Fft::unitsFor (2 * blockSize) + 2 * blockSize);
}

//==============================================================================
namespace
{
    /** sum of a[i] * b[k - 1 - i], i < k, in four running sums (a reduction
        compilers won't reorder by themselves). */
    double reversedDot (const double* a, const double* b, int k) noexcept
    {
        double s0 = 0.0, s1 = 0.0, s2 = 0.0, s3 = 0.0;
        const auto* bk = b + k - 1;
        int i = 0;

        for (; i + 4 <= k; i += 4)
        {
            s0 += a[i] * bk[-i];
            s1 += a[i + 1] * bk[-i - 1];
            s2 += a[i + 2] * bk[-i - 2];
            s3 += a[i + 3] * bk[-i - 3];
        }

        for (; i < k; ++i)
            s0 += a[i] * bk[-i];

        return (s0 + s1) + (s2 + s3);
    }
}

bool NaturalCorrector::stepDesign (int& units) noexcept
{
    while (units > 0)
    {
        switch (phase)
        {
            case Phase::idle:
            {
                if (! pending)
                    return false;

                pending = false;
                auto leftRight = false, midSide = false;

                numActive = 0;

                for (int i = 0; i < maxSlots; ++i)
                    if (slots[(size_t) i].count > 0)
                        activeSlots[(size_t) numActive++] = i;

                for (const auto& slot : slots)
                {
                    if (slot.count == 0 || numChannels < 2)
                        continue;

                    leftRight = leftRight || slot.place == Place::left || slot.place == Place::right;
                    midSide = midSide || slot.place == Place::mid || slot.place == Place::side;
                }

                designForm = leftRight ? (midSide ? Form::matrix : Form::leftRight) : (midSide ? Form::midSide : Form::scalar);
                phase = Phase::slots;
                phaseIndex = phaseBin = 0;
                break;
            }

            case Phase::slots:
            {
                while (phaseIndex < maxSlots && (slots[(size_t) phaseIndex].fresh || slots[(size_t) phaseIndex].count == 0))
                    ++phaseIndex;

                if (phaseIndex >= maxSlots)
                {
                    phase = Phase::combine;
                    phaseBin = 0;
                    break;
                }

                auto& slot = slots[(size_t) phaseIndex];
                auto* r = slotRatio.data() + phaseIndex * half;
                auto* a = slotAnalog.data() + phaseIndex * half;
                auto* d = slotDigital.data() + phaseIndex * half;
                int cost = 1;

                for (int i = 0; i < slot.count; ++i)
                    cost += slot.bands[(size_t) i].numSections;

                for (; phaseBin < half && units > 0; ++phaseBin, units -= cost)
                {
                    const auto k = phaseBin;
                    const auto w = 2.0 * pi * (k == 0 ? 1.0e-3 : (double) k) / sizes.bins;
                    const auto f = w * sampleRate / (2.0 * pi);
                    Complex ratio { 1.0, 0.0 }, analog { 1.0, 0.0 }, digital { 1.0, 0.0 };

                    for (int i = 0; i < slot.count; ++i)
                    {
                        const auto& band = slot.bands[(size_t) i];
                        ratio *= band.ratioAt (w, unitCircle[(size_t) k]);
                        analog *= band.analog.at (f);
                        digital *= band.digitalAt (unitCircle[(size_t) k]);
                    }

                    r[k] = ratio;
                    a[k] = analog;
                    d[k] = digital;
                }

                if (phaseBin >= half)
                {
                    slot.fresh = true;
                    ++phaseIndex;
                    phaseBin = 0;
                }

                break;
            }

            case Phase::combine:
            {
                const auto floorPower = std::pow (10.0, floorDb / 10.0);
                const auto kernels = numKernelsFor (designForm);

                for (; phaseBin < half && units > 0; ++phaseBin, units -= 2 + numActive)
                {
                    const auto k = phaseBin;
                    std::array<Complex, 4> c;
                    std::array<double, 4> power {};

                    if (designForm == Form::matrix)
                    {
                        // C_k = A_k C_(k-1) D_k^-1 in slot order, with A_k = D_k R_k;
                        // a digital response near zero is floored (C can't make up what
                        // a band removed before another mixes the channels).
                        Matrix C { Complex { 1.0, 0.0 }, {}, {}, Complex { 1.0, 0.0 } };
                        Matrix A = C;

                        for (int a = 0; a < numActive; ++a)
                        {
                            const auto s = activeSlots[(size_t) a];
                            const auto& slot = slots[(size_t) s];

                            if (slot.count == 0)   // emptied since the design began
                                continue;

                            const auto idx = (size_t) (s * half + k);
                            const auto ratio = slotRatio[idx], analog = slotAnalog[idx];
                            auto digital = slotDigital[idx];

                            if (std::abs (digital) < 1.0e-4)
                                digital = digital == Complex {} ? Complex { 1.0e-4, 0.0 } : digital * (1.0e-4 / std::abs (digital));

                            A = multiply (placed (slot.place, analog), A);
                            C = multiply (multiply (placed (slot.place, digital * ratio), C), placed (slot.place, 1.0 / digital));
                        }

                        c = C;
                        const auto p = std::max (std::norm (A[0]) + std::norm (A[1]), std::norm (A[2]) + std::norm (A[3]));
                        power.fill (p);
                    }
                    else
                    {
                        c.fill (Complex { 1.0, 0.0 });
                        power.fill (1.0);

                        for (int a = 0; a < numActive; ++a)
                        {
                            const auto s = activeSlots[(size_t) a];
                            const auto& slot = slots[(size_t) s];

                            if (slot.count == 0)   // emptied since the design began
                                continue;

                            const auto idx = (size_t) (s * half + k);
                            const auto ratio = slotRatio[idx];
                            const auto p = std::norm (slotAnalog[idx]);
                            auto into = [&] (int e) { c[(size_t) e] *= ratio; power[(size_t) e] *= p; };

                            if (designForm == Form::scalar || slot.place == Place::stereo)
                            {
                                into (0);
                                into (1);
                            }
                            else if (slot.place == Place::left || slot.place == Place::mid)
                            {
                                into (0);
                            }
                            else
                            {
                                into (1);
                            }
                        }
                    }

                    const auto f = k * sampleRate / sizes.bins;
                    const auto delay = delays[(size_t) k];

                    for (int e = 0; e < kernels; ++e)
                    {
                        const auto cares = power[(size_t) e] > floorPower && f <= topHz;
                        auto R = c[(size_t) e];

                        if (! cares && std::abs (R) > ratioCap)
                            R *= ratioCap / std::abs (R);

                        targets[(size_t) e][(size_t) k] = R * delay;
                        weights[(size_t) e][(size_t) k] = cares ? 1.0 : weightElsewhere;
                    }
                }

                if (phaseBin >= half)
                {
                    kernelIndex = 0;
                    phaseBin = 0;
                    phase = Phase::transform;
                    job.done = true;
                    job.size = 0;
                }

                break;
            }

            case Phase::transform:
            {
                if (job.size == 0)
                {
                    // Packed: real part the weights, imaginary part weights x target; both
                    // transform to real sequences, so one inverse FFT gives both.
                    const auto& T = targets[(size_t) kernelIndex];
                    const auto& W = weights[(size_t) kernelIndex];
                    const auto nyquist = sizes.bins / 2;

                    for (int k = 0; k < half; ++k)
                    {
                        auto wt = W[(size_t) k] * T[(size_t) k];

                        if (k == 0 || k == nyquist)
                            wt = Complex (wt.real(), 0.0);

                        spectrum[(size_t) k] = { (float) (W[(size_t) k] - wt.imag()), (float) wt.real() };

                        if (k > 0 && k < nyquist)
                        {
                            const auto conj = std::conj (wt);
                            spectrum[(size_t) (sizes.bins - k)] = { (float) (W[(size_t) k] - conj.imag()), (float) conj.real() };
                        }
                    }

                    units -= half;
                    fft.start (job, spectrum.data(), sizes.bins, true);
                    break;
                }

                units -= fft.step (job, units);

                if (job.done)
                {
                    // Normalised once (r0 = 1), so the recursion has no divisions inside.
                    const auto c0 = (double) spectrum[0].real();
                    const auto scale = c0 > 0.0 ? 1.0 / c0 : 1.0;

                    for (int m = 0; m < taps; ++m)
                    {
                        col[(size_t) m] = spectrum[(size_t) m].real() * scale;
                        rhs[(size_t) m] = spectrum[(size_t) (firstTap + m)].imag() * scale;
                    }

                    job.size = 0;
                    levinsonStep = 0;
                    phase = Phase::solve;
                }

                break;
            }

            case Phase::solve:
            {
                // Levinson's recursion for the symmetric Toeplitz system col * x = rhs
                // (Golub and Van Loan, Matrix Computations, algorithm 4.7.2), in double.
                // col and rhs come normalised (col[0] = 1).
                const auto n = taps;
                const auto* r = col.data();

                if (levinsonStep == 0)
                {
                    solution[0] = rhs[0];
                    forward[0] = levinsonAlpha = n > 1 ? -r[1] : 0.0;
                    levinsonError = 1.0;
                    levinsonStep = 1;
                }

                for (; levinsonStep < n && units > 0; ++levinsonStep)
                {
                    const auto k = levinsonStep;
                    levinsonError *= (1.0 - levinsonAlpha * levinsonAlpha);
                    const auto dot = reversedDot (r + 1, solution.data(), k);

                    const auto mu = (rhs[(size_t) k] - dot) / levinsonError;

                    for (int i = 0; i < k; ++i)
                        solution[(size_t) i] += mu * forward[(size_t) (k - 1 - i)];

                    solution[(size_t) k] = mu;

                    if (k < n - 1)
                    {
                        const auto dotY = reversedDot (r + 1, forward.data(), k);

                        levinsonAlpha = -(r[k + 1] + dotY) / levinsonError;

                        for (int i = 0, j = k - 1; i <= j; ++i, --j)
                        {
                            const auto yi = forward[(size_t) i], yj = forward[(size_t) j];
                            forward[(size_t) i] = yi + levinsonAlpha * yj;

                            if (i != j)
                                forward[(size_t) j] = yj + levinsonAlpha * yi;
                        }

                        forward[(size_t) k] = levinsonAlpha;
                    }

                    units -= 4 * k + 4;
                }

                if (levinsonStep >= n)
                {
                    std::copy (solution.begin(), solution.end(), designed[(size_t) kernelIndex].begin());

                    if (++kernelIndex < numKernelsFor (designForm))
                        phase = Phase::transform;
                    else
                        phase = Phase::finish;
                }

                break;
            }

            case Phase::finish:
            {
                // The kernels as the L/R matrix's entries.
                auto& set = sets[(size_t) (1 - current)];
                set.form = designForm;
                set.used = {};

                for (auto& t : set.taps)
                    std::fill (t.begin(), t.end(), 0.0);

                auto put = [&] (int entry, auto&& value)
                {
                    set.used[(size_t) entry] = true;

                    for (int m = 0; m < taps; ++m)
                        set.taps[(size_t) entry][(size_t) (firstTap + m)] = value (m);
                };

                const auto& h0 = designed[0];
                const auto& h1 = designed[1];

                switch (designForm)
                {
                    case Form::scalar:
                        put (0, [&] (int m) { return h0[(size_t) m]; });
                        put (3, [&] (int m) { return h0[(size_t) m]; });
                        break;

                    case Form::leftRight:
                        put (0, [&] (int m) { return h0[(size_t) m]; });
                        put (3, [&] (int m) { return h1[(size_t) m]; });
                        break;

                    case Form::midSide:
                        // L = M + S, R = M - S with M = (L + R) / 2, S = (L - R) / 2.
                        put (0, [&] (int m) { return 0.5 * (h0[(size_t) m] + h1[(size_t) m]); });
                        put (3, [&] (int m) { return 0.5 * (h0[(size_t) m] + h1[(size_t) m]); });
                        put (1, [&] (int m) { return 0.5 * (h0[(size_t) m] - h1[(size_t) m]); });
                        put (2, [&] (int m) { return 0.5 * (h0[(size_t) m] - h1[(size_t) m]); });
                        break;

                    case Form::matrix:
                        for (int e = 0; e < 4; ++e)
                            put (e, [&] (int m) { return designed[(size_t) e][(size_t) m]; });
                        break;
                }

                fillHead (set);
                units -= 4 * taps;
                phase = Phase::partitions;
                phaseIndex = phaseBin = 0;
                break;
            }

            case Phase::partitions:
            {
                auto& set = sets[(size_t) (1 - current)];

                for (; phaseIndex < 4 && units > 0;)
                {
                    if (! set.used[(size_t) phaseIndex] || phaseBin >= numPartitions)
                    {
                        ++phaseIndex;
                        phaseBin = 0;
                        continue;
                    }

                    const auto& h = set.taps[(size_t) phaseIndex];
                    auto* spec = set.partitions[(size_t) phaseIndex].data() + phaseBin * 2 * blockSize;

                    for (int i = 0; i < 2 * blockSize; ++i)
                    {
                        const auto t = blockSize + phaseBin * blockSize + i;
                        spec[i] = { i < blockSize && t < (int) h.size() ? (float) h[(size_t) t] : 0.0f, 0.0f };
                    }

                    fft.perform (spec, 2 * blockSize, false);
                    units -= Fft::unitsFor (2 * blockSize) + 2 * blockSize;
                    ++phaseBin;
                }

                if (phaseIndex >= 4)
                {
                    phase = Phase::idle;
                    ++designsDone;
                    return true;   // a new kernel set: fade to it
                }

                break;
            }
        }
    }

    return false;
}

void NaturalCorrector::designNow() noexcept
{
    pending = true;
    phase = Phase::idle;
    job.size = 0;
    int units = 1 << 30;

    while (! stepDesign (units))
        units = 1 << 30;

    current = 1 - current;
    fadePosition = blockSize;
}

void NaturalCorrector::playDelayNow() noexcept
{
    // A plain delay of D in both channels (the IIR bands uncorrected, lined
    // up), its partitions made at once (a few small transforms); the design
    // stays pending and fades in when done, in steps at the block's budget.
    auto& set = sets[(size_t) (1 - current)];
    set.form = Form::scalar;
    set.used = {};

    for (auto& t : set.taps)
        std::fill (t.begin(), t.end(), 0.0);

    for (const int e : { 0, 3 })
    {
        set.used[(size_t) e] = true;
        set.taps[(size_t) e][(size_t) sizes.latency] = 1.0;
    }

    fillHead (set);
    phase = Phase::partitions;
    phaseIndex = phaseBin = 0;
    int units = 1 << 30;
    stepDesign (units);
    --designsDone;   // not a design

    current = 1 - current;
    fadePosition = blockSize;
    job.size = 0;
    pending = true;
}

void NaturalCorrector::fillHead (KernelSet& set) noexcept
{
    for (int e = 0; e < 4; ++e)
        for (int u = 0; u < blockSize; ++u)
        {
            const auto t = blockSize - 1 - u;
            set.headReversed[(size_t) e][(size_t) u] = t < (int) set.taps[(size_t) e].size() ? (float) set.taps[(size_t) e][(size_t) t] : 0.0f;
        }
}

//==============================================================================
void NaturalCorrector::computeTails() noexcept
{
    const auto size = 2 * blockSize;
    newestBlock = (newestBlock + 1) % numPartitions;
    auto* xl = inputLeft.data() + newestBlock * size;
    auto* xr = inputRight.data() + newestBlock * size;

    // [previous block, this block] as L + jR, transformed, then split into
    // the two channels' spectra (each real: X(k) and conj X(N - k)).
    for (int i = 0; i < blockSize; ++i)
    {
        work[(size_t) i] = { previousBlock[(size_t) i], previousBlock[(size_t) (blockSize + i)] };
        work[(size_t) (blockSize + i)] = { currentBlock[(size_t) i], currentBlock[(size_t) (blockSize + i)] };
    }

    fft.perform (work.data(), size, false);

    for (int k = 0; k < size; ++k)
    {
        const auto a = work[(size_t) k];
        const auto b = std::conj (work[(size_t) ((size - k) % size)]);
        xl[k] = 0.5f * (a + b);
        xr[k] = Fft::Complex (0.0f, -0.5f) * (a - b);
    }

    previousBlock = currentBlock;
    const auto fading = fadePosition < blockSize;

    for (int which = 0; which < (fading ? 2 : 1); ++which)
    {
        const auto& set = sets[(size_t) (which == 0 ? current : 1 - current)];
        std::fill (work.begin(), work.end(), Fft::Complex {});
        std::fill (workRight.begin(), workRight.end(), Fft::Complex {});

        for (int p = 0; p < numPartitions; ++p)
        {
            const auto slot = ((newestBlock - p + numPartitions) % numPartitions) * size;
            const auto* inL = inputLeft.data() + slot;
            const auto* inR = inputRight.data() + slot;
            const auto offset = p * size;

            if (set.used[0])
                for (int i = 0; i < size; ++i)
                    work[(size_t) i] += set.partitions[0][(size_t) (offset + i)] * inL[i];

            if (set.used[1])
                for (int i = 0; i < size; ++i)
                    work[(size_t) i] += set.partitions[1][(size_t) (offset + i)] * inR[i];

            if (set.used[2])
                for (int i = 0; i < size; ++i)
                    workRight[(size_t) i] += set.partitions[2][(size_t) (offset + i)] * inL[i];

            if (set.used[3])
                for (int i = 0; i < size; ++i)
                    workRight[(size_t) i] += set.partitions[3][(size_t) (offset + i)] * inR[i];
        }

        // Y = YL + j YR, one inverse transform for both.
        for (int i = 0; i < size; ++i)
            work[(size_t) i] += Fft::Complex (0.0f, 1.0f) * workRight[(size_t) i];

        fft.perform (work.data(), size, true);
        auto& out = tailOut[(size_t) which];
        const auto scale = 1.0f / (float) size;

        for (int i = 0; i < blockSize; ++i)
        {
            out[(size_t) i] = work[(size_t) (blockSize + i)].real() * scale;
            out[(size_t) (blockSize + i)] = work[(size_t) (blockSize + i)].imag() * scale;
        }
    }
}

void NaturalCorrector::process (float* const* channels, int channelCount, int numSamples) noexcept
{
    channelCount = std::clamp (channelCount, 1, 2);
    const auto headUsed = firstTap < blockSize;

    for (int n = 0; n < numSamples; ++n)
    {
        const auto fading = fadePosition < blockSize;
        const auto g = fading ? (float) (fadePosition + 1) / (float) blockSize : 1.0f;
        float in[2];

        for (int c = 0; c < 2; ++c)
        {
            in[c] = c < channelCount ? channels[c][n] : 0.0f;
            auto& hist = history[(size_t) c];
            hist[(size_t) historyIndex] = hist[(size_t) (historyIndex + blockSize)] = in[c];
            currentBlock[(size_t) (c * blockSize + position)] = in[c];
        }

        for (int row = 0; row < channelCount; ++row)
        {
            float y[2] = { tailOut[0][(size_t) (row * blockSize + position)],
                           fading ? tailOut[1][(size_t) (row * blockSize + position)] : 0.0f };

            if (headUsed)
            {
                // y += sum over t < 64 of h[t] x[n - t], for each input channel: the
                // reversed head against the last 64 inputs, contiguous (four sums).
                for (int which = 0; which < (fading ? 2 : 1); ++which)
                {
                    const auto& set = sets[(size_t) (which == 0 ? current : 1 - current)];

                    for (int column = 0; column < 2; ++column)
                    {
                        const auto e = (size_t) (2 * row + column);

                        if (! set.used[e])
                            continue;

                        const auto& head = set.headReversed[e];
                        const auto* past = history[(size_t) column].data() + historyIndex + 1;
                        float a0 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;

                        for (int u = 0; u < blockSize; u += 4)
                        {
                            a0 += head[(size_t) u] * past[u];
                            a1 += head[(size_t) u + 1] * past[u + 1];
                            a2 += head[(size_t) u + 2] * past[u + 2];
                            a3 += head[(size_t) u + 3] * past[u + 3];
                        }

                        y[which] += (a0 + a1) + (a2 + a3);
                    }
                }
            }

            channels[row][n] = fading ? y[0] + (y[1] - y[0]) * g : y[0];
        }

        historyIndex = (historyIndex + 1) % blockSize;

        if (fading && ++fadePosition >= blockSize)
            current = 1 - current;

        if (++position == blockSize)
        {
            position = 0;
            int units = budget > 0 ? budget : (1 << 30);

            if (isDesigning() && fadePosition >= blockSize && stepDesign (units))
                fadePosition = 0;   // the next block fades to the new kernels

            computeTails();
        }
    }
}

Complex NaturalCorrector::kernelResponse (int row, int column, double w) const noexcept
{
    const auto& set = sets[(size_t) current];
    const auto e = (size_t) (2 * std::clamp (row, 0, 1) + std::clamp (column, 0, 1));

    if (! set.used[e])
        return {};

    Complex sum;

    for (size_t t = 0; t < set.taps[e].size(); ++t)
        sum += set.taps[e][t] * std::polar (1.0, -w * (double) t);

    return sum;
}

} // namespace encore::dsp
