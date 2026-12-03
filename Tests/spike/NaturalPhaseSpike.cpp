// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "NaturalPhaseSpike.h"

#include <algorithm>
#include <cmath>

namespace encore::spike
{

namespace
{
    constexpr double pi = 3.14159265358979323846;
    constexpr double rootClamp = 0.9 * pi;   // a root's image is held below Nyquist (as the matched sections' poles)

    double gainFromDb (double db) noexcept { return std::pow (10.0, db / 20.0); }
    double clampQ (double q) noexcept { return std::clamp (q, 0.01, 100.0); }

    AnalogSection section (std::array<double, 3> num, std::array<double, 3> den) noexcept
    {
        AnalogSection s;
        s.num = num;
        s.den = den;
        return s;
    }

    AnalogSection swapped (const AnalogSection& s) noexcept { return section (s.den, s.num); }

    AnalogSection scaled (AnalogSection s, double numScale, double denScale) noexcept
    {
        for (auto& c : s.num)
            c *= numScale;

        for (auto& c : s.den)
            c *= denScale;

        return s;
    }

    // The prototypes FilterDesign.cpp matches (the same algebra, as polynomials).
    AnalogSection bell (double q, double db) noexcept
    {
        const auto A = std::sqrt (gainFromDb (std::abs (db)));
        const auto boost = section ({ 1.0, A / q, 1.0 }, { 1.0, 1.0 / (A * q), 1.0 });
        return db >= 0.0 ? boost : swapped (boost);
    }

    AnalogSection lowShelfBoost (double q, double gain) noexcept
    {
        // A (s^2 + sqrt(A)/Q s + A) / (A s^2 + sqrt(A)/Q s + 1)
        const auto A = std::sqrt (gain);
        return section ({ A, A * std::sqrt (A) / q, A * A }, { A, std::sqrt (A) / q, 1.0 });
    }

    AnalogSection lowShelf (double q, double db) noexcept
    {
        const auto boost = lowShelfBoost (q, gainFromDb (std::abs (db)));
        return db >= 0.0 ? boost : swapped (boost);
    }

    AnalogSection highShelf (double q, double db) noexcept
    {
        // G / low shelf (G); a cut is its reciprocal.
        const auto gain = gainFromDb (std::abs (db));
        const auto low = lowShelfBoost (q, gain);
        return db >= 0.0 ? section ({ gain * low.den[0], gain * low.den[1], gain * low.den[2] }, low.num)
                         : section (low.num, { gain * low.den[0], gain * low.den[1], gain * low.den[2] });
    }

    AnalogSection firstOrderLowShelf (double db) noexcept
    {
        // (s + G wp) / (s + wp), wp = 1 / sqrt(G): (s + sqrt(G)) / (s + 1/sqrt(G))
        const auto r = std::sqrt (gainFromDb (std::abs (db)));
        const auto boost = section ({ 0.0, 1.0, r }, { 0.0, 1.0, 1.0 / r });
        return db >= 0.0 ? boost : swapped (boost);
    }

    AnalogSection firstOrderHighShelf (double db) noexcept
    {
        const auto low = firstOrderLowShelf (db);
        const auto gain = gainFromDb (db);
        return section ({ gain * low.den[0], gain * low.den[1], gain * low.den[2] }, low.num);
    }

    /** Roots of a s^2 + b s + c (or a first-order or constant polynomial). */
    int rootsOf (const std::array<double, 3>& p, std::array<Cd, 2>& out) noexcept
    {
        const auto a = p[0], b = p[1], c = p[2];

        if (std::abs (a) < 1.0e-300)
        {
            if (std::abs (b) < 1.0e-300)
                return 0;

            out[0] = Cd (-c / b, 0.0);
            return 1;
        }

        const auto root = std::sqrt (Cd (b * b - 4.0 * a * c, 0.0));
        out[0] = (-b + root) / (2.0 * a);
        out[1] = (-b - root) / (2.0 * a);
        return 2;
    }

    /** (jw - r) / (1 - e^(r' - jw)): analog over digital for one root; its
        limit 1 where they meet. */
    Cd rootRatio (double w, Cd analog, Cd mapped) noexcept
    {
        const auto x = Cd (0.0, w) - analog;
        const auto den = 1.0 - std::exp (mapped - Cd (0.0, w));

        if (std::abs (x) < 1.0e-12 && std::abs (den) < 1.0e-12)
            return { 1.0, 0.0 };

        return x / den;
    }

    Cd rootsRatio (const MztBand::Section& s, double w) noexcept
    {
        Cd r { 1.0, 0.0 };

        for (int i = 0; i < s.zeros.count; ++i)
            r *= rootRatio (w, s.zeros.analog[(size_t) i], s.zeros.mapped[(size_t) i]);

        for (int i = 0; i < s.poles.count; ++i)
            r /= rootRatio (w, s.poles.analog[(size_t) i], s.poles.mapped[(size_t) i]);

        return r;
    }

    Cd polyAtZ (double c0, double c1, double c2, double w) noexcept
    {
        const auto z1 = std::polar (1.0, -w);
        return c0 + c1 * z1 + c2 * z1 * z1;
    }
}

//==============================================================================
Cd AnalogSection::at (double ratio) const noexcept
{
    const Cd s (0.0, ratio);
    return (num[0] * s * s + num[1] * s + num[2]) / (den[0] * s * s + den[1] * s + den[2]);
}

AnalogBand AnalogBand::make (const dsp::FilterSettings& settings, double sampleRate) noexcept
{
    using dsp::FilterShape;
    AnalogBand band;
    band.fc = dsp::design::clampFrequency (settings.frequency, sampleRate);
    const auto q = settings.q;
    const auto db = std::clamp (settings.gainDb, -dsp::FilterBandDesign::maxGainDb, dsp::FilterBandDesign::maxGainDb);
    const auto order = std::clamp ((settings.slopeDbPerOctave + 3) / 6, 1, dsp::FilterBandDesign::maxSlopeDbPerOctave / 6);
    auto add = [&band] (const AnalogSection& s) noexcept { band.sections[(size_t) band.numSections++] = s; };

    switch (settings.shape)
    {
        case FilterShape::bell:
            if (std::abs (db) >= 1.0e-6)
                add (bell (clampQ (q), db));
            break;

        case FilterShape::lowShelf:
        case FilterShape::highShelf:
        case FilterShape::tiltShelf:
        {
            if (std::abs (db) < 1.0e-6)
                break;

            const auto low = settings.shape == FilterShape::lowShelf;

            if (order == 2)
            {
                add (low ? lowShelf (clampQ (q), db) : highShelf (clampQ (q), db));
            }
            else
            {
                for (int pair = 0; pair < order / 2; ++pair)
                {
                    const auto sq = clampQ (dsp::design::butterworthQ (order, pair));
                    add (low ? lowShelf (sq, db * 2.0 / order) : highShelf (sq, db * 2.0 / order));
                }

                if (order % 2 != 0)
                    add (low ? firstOrderLowShelf (db / order) : firstOrderHighShelf (db / order));
            }

            if (settings.shape == FilterShape::tiltShelf)
                band.sections[0] = scaled (band.sections[0], std::pow (10.0, -db / 40.0), 1.0);

            break;
        }

        case FilterShape::lowCut:
        case FilterShape::highCut:
        {
            const auto lowCut = settings.shape == FilterShape::lowCut;

            for (int pair = 0; pair < order / 2; ++pair)
            {
                const auto sq = dsp::design::butterworthQ (order, pair);
                add (lowCut ? section ({ 1.0, 0.0, 0.0 }, { 1.0, 1.0 / sq, 1.0 }) : section ({ 0.0, 0.0, 1.0 }, { 1.0, 1.0 / sq, 1.0 }));
            }

            if (order % 2 != 0)
                add (lowCut ? section ({ 0.0, 1.0, 0.0 }, { 0.0, 1.0, 1.0 }) : section ({ 0.0, 0.0, 1.0 }, { 0.0, 1.0, 1.0 }));

            break;
        }

        case FilterShape::notch:
            for (int i = 0; i < std::max (1, (order + 1) / 2); ++i)
                add (section ({ 1.0, 0.0, 1.0 }, { 1.0, 1.0 / clampQ (q), 1.0 }));
            break;

        case FilterShape::bandPass:
        {
            const auto n = std::max (1, (order + 1) / 2);
            const auto sq = clampQ (n == 1 ? q : q * std::sqrt (std::pow (2.0, 1.0 / n) - 1.0));

            for (int i = 0; i < n; ++i)
                add (section ({ 0.0, 1.0 / sq, 0.0 }, { 1.0, 1.0 / sq, 1.0 }));

            break;
        }

        case FilterShape::allPass:
            for (int pair = 0; pair < order / 2; ++pair)
                add (section ({ 1.0, -1.0 / clampQ (q), 1.0 }, { 1.0, 1.0 / clampQ (q), 1.0 }));

            if (order % 2 != 0)
                add (section ({ 0.0, -1.0, 1.0 }, { 0.0, 1.0, 1.0 }));

            break;
    }

    return band;
}

Cd AnalogBand::at (double frequency) const noexcept
{
    Cd h { 1.0, 0.0 };

    for (int s = 0; s < numSections; ++s)
        h *= sections[(size_t) s].at (frequency / fc);

    return h;
}

//==============================================================================
MztBand MztBand::make (const dsp::FilterSettings& settings, double sampleRate) noexcept
{
    MztBand band;
    band.analog = AnalogBand::make (settings, sampleRate);
    const auto wc = 2.0 * pi * band.analog.fc / sampleRate;

    for (int s = 0; s < band.analog.numSections; ++s)
    {
        const auto& a = band.analog.sections[(size_t) s];
        auto& out = band.sections[(size_t) s];

        auto map = [wc] (const std::array<double, 3>& poly, MztBand::Roots& roots) noexcept
        {
            std::array<Cd, 2> r {};
            roots.count = rootsOf (poly, r);

            for (int i = 0; i < roots.count; ++i)
            {
                const auto scaledRoot = r[(size_t) i] * wc;
                roots.analog[(size_t) i] = scaledRoot;
                roots.mapped[(size_t) i] = Cd (scaledRoot.real(), std::clamp (scaledRoot.imag(), -rootClamp, rootClamp));
                roots.image[(size_t) i] = std::exp (roots.mapped[(size_t) i]);
            }
        };

        map (a.den, out.poles);
        map (a.num, out.zeros);

        // The polynomials in z^-1 from the mapped roots.
        auto poly = [] (const MztBand::Roots& roots, double& c1, double& c2) noexcept
        {
            c1 = c2 = 0.0;

            if (roots.count >= 1)
            {
                const auto z0 = std::exp (roots.mapped[0]);

                if (roots.count == 1)
                {
                    c1 = -z0.real();
                }
                else
                {
                    const auto z1 = std::exp (roots.mapped[1]);
                    c1 = -(z0 + z1).real();
                    c2 = (z0 * z1).real();
                }
            }
        };

        double b1, b2, a1, a2;
        poly (out.zeros, b1, b2);
        poly (out.poles, a1, a2);

        // One gain: matched to the prototype where it is largest of DC, the
        // band's frequency (or a quarter of the rate) and near Nyquist.
        double wRef = 1.0e-4;
        auto haRef = a.at (wRef / wc);

        for (const auto w : { std::min (wc, 0.5 * pi), 0.95 * pi })
        {
            const auto h = a.at (w / wc);

            if (std::abs (h) > std::abs (haRef))
            {
                haRef = h;
                wRef = w;
            }
        }

        const auto hdRef = polyAtZ (1.0, b1, b2, wRef) / polyAtZ (1.0, a1, a2, wRef);
        auto k = std::abs (haRef) / std::max (std::abs (hdRef), 1.0e-300);

        if ((haRef / (k * hdRef)).real() < 0.0)
            k = -k;

        dsp::BiquadDesign d;
        d.b0 = k;
        d.b1 = k * b1;
        d.b2 = k * b2;
        d.a1 = a1;
        d.a2 = a2;
        band.design.sections[(size_t) s] = d;

        out.ratioScale = (haRef / (k * hdRef)) / rootsRatio (out, wRef);
    }

    band.numSections = band.analog.numSections;
    band.design.numSections = band.numSections;
    return band;
}

Cd MztBand::ratioAt (double w) const noexcept
{
    Cd r { 1.0, 0.0 };

    for (int s = 0; s < numSections; ++s)
        r *= sections[(size_t) s].ratioScale * rootsRatio (sections[(size_t) s], w);

    return r;
}

Cd MztBand::ratioAt (double w, Cd z1) const noexcept
{
    Cd r { 1.0, 0.0 };
    const Cd jw (0.0, w);

    for (int s = 0; s < numSections; ++s)
    {
        const auto& sec = sections[(size_t) s];
        auto num = sec.ratioScale, den = Cd { 1.0, 0.0 };

        // (jw - r) / (1 - e^r' z^-1) for each root: zeros over poles.
        for (int i = 0; i < sec.zeros.count; ++i)
        {
            const auto x = jw - sec.zeros.analog[(size_t) i];
            const auto d = 1.0 - sec.zeros.image[(size_t) i] * z1;

            if (std::norm (x) < 1.0e-24 && std::norm (d) < 1.0e-24)
                continue;

            num *= x;
            den *= d;
        }

        for (int i = 0; i < sec.poles.count; ++i)
        {
            const auto x = jw - sec.poles.analog[(size_t) i];
            const auto d = 1.0 - sec.poles.image[(size_t) i] * z1;

            if (std::norm (x) < 1.0e-24 && std::norm (d) < 1.0e-24)
                continue;

            num *= d;
            den *= x;
        }

        r *= num / den;
    }

    return r;
}

Cd MztBand::digitalAt (double w) const noexcept
{
    Cd h { 1.0, 0.0 };

    for (int s = 0; s < design.numSections; ++s)
        h *= design.sections[(size_t) s].responseAt (w);

    return h;
}

//==============================================================================
Corrector::Sizes Corrector::sizesFor (double rate, double latencyMs) noexcept
{
    Sizes s;
    s.latency = (int) std::lround (latencyMs * rate / 1000.0);
    s.halfWidth = std::min (s.latency, 144);   // more taps than about 3 ms at 48 kHz adds nothing measurable
    s.bins = 512;

    while (s.bins < 2 * (s.latency + s.halfWidth + 1))
        s.bins *= 2;
    return s;
}

void Corrector::prepare (double rate, double latencyMs)
{
    sampleRate = rate;
    sizes = sizesFor (rate, latencyMs);
    taps = 2 * sizes.halfWidth + 1;
    firstTap = sizes.latency - sizes.halfWidth;
    const auto length = firstTap + taps;
    numPartitions = std::max (1, (length - blockSize + blockSize - 1) / blockSize);

    const auto half = sizes.bins / 2 + 1;
    bandRatio.assign ((size_t) (maxBands * half), Cd { 1.0, 0.0 });
    bandPower.assign ((size_t) (maxBands * half), 1.0);
    bandFresh.fill (false);
    unitCircle.resize ((size_t) half);

    for (int k = 0; k < half; ++k)
        unitCircle[(size_t) k] = std::polar (1.0, -2.0 * pi * (k == 0 ? 1.0e-3 : (double) k) / sizes.bins);

    ratioAcc.assign ((size_t) half, Cd { 1.0, 0.0 });
    powerAcc.assign ((size_t) half, 1.0);
    spectrum.assign ((size_t) sizes.bins, {});
    fftBig.prepare (std::max (sizes.bins, 2 * blockSize));
    col.assign ((size_t) taps, 0.0);
    rhs.assign ((size_t) taps, 0.0);
    solution.assign ((size_t) taps, 0.0);
    forward.assign ((size_t) taps, 0.0);
    scratch.assign ((size_t) taps, 0.0);

    for (auto& k : kernel)
        k.assign ((size_t) length, 0.0);

    for (auto& p : partitionSpectra)
        p.assign ((size_t) (numPartitions * 2 * blockSize), {});

    for (auto& h : history)
        h.assign ((size_t) (2 * blockSize), 0.0f);

    inputBlocks.assign ((size_t) (numPartitions * 2 * blockSize), {});
    work.assign ((size_t) (2 * blockSize), {});
    numBands = 0;
    pending = false;
    phase = Phase::idle;
    designsDone = 0;
    designNow();
    reset();
}

void Corrector::reset() noexcept
{
    for (auto& h : history)
        std::fill (h.begin(), h.end(), 0.0f);

    std::fill (inputBlocks.begin(), inputBlocks.end(), dsp::Fft::Complex {});
    previousBlock.fill (0.0f);
    currentBlock.fill (0.0f);

    for (auto& t : tailOut)
        t.fill (0.0f);

    historyIndex = 0;
    newestBlock = 0;
    position = 0;
    fadePosition = blockSize;
}

void Corrector::setBands (const MztBand* newBands, int count) noexcept
{
    const auto n = std::min (count, maxBands);
    auto same = [] (const dsp::FilterBandDesign& a, const dsp::FilterBandDesign& b) noexcept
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
    };

    for (int i = 0; i < n; ++i)
    {
        if (i >= numBands || ! same (bands[(size_t) i].design, newBands[i].design))
        {
            bands[(size_t) i] = newBands[i];
            bandFresh[(size_t) i] = false;
            pending = true;
        }
    }

    if (n != numBands)
        pending = true;

    numBands = n;
}

int Corrector::unitsPerDesign() const noexcept
{
    int roots = 0;

    for (int b = 0; b < numBands; ++b)
        roots += bands[(size_t) b].numSections;

    const auto half = sizes.bins / 2 + 1;
    return roots * half + half * (1 + numBands / 4) + dsp::Fft::unitsFor (sizes.bins) + 2 * taps * taps
           + numPartitions * (dsp::Fft::unitsFor (2 * blockSize) + 2 * blockSize);
}

bool Corrector::stepDesign (int& units) noexcept
{
    const auto half = sizes.bins / 2 + 1;
    auto binW = [this] (int k) noexcept { return 2.0 * pi * std::max (k, 1) / sizes.bins * (k == 0 ? 1.0e-3 : 1.0); };

    while (units > 0)
    {
        switch (phase)
        {
            case Phase::idle:
                if (! pending)
                    return false;

                pending = false;
                phase = Phase::bands;
                phaseBand = phaseBin = 0;
                break;

            case Phase::bands:
            {
                while (phaseBand < numBands && bandFresh[(size_t) phaseBand])
                    ++phaseBand;

                if (phaseBand >= numBands)
                {
                    phase = Phase::combine;
                    phaseBin = 0;
                    break;
                }

                const auto& band = bands[(size_t) phaseBand];
                auto* ratioOut = bandRatio.data() + phaseBand * half;
                auto* powerOut = bandPower.data() + phaseBand * half;
                const auto cost = std::max (1, band.numSections);

                for (; phaseBin < half && units > 0; ++phaseBin, units -= cost)
                {
                    const auto w = binW (phaseBin);
                    ratioOut[phaseBin] = band.ratioAt (w, unitCircle[(size_t) phaseBin]);
                    powerOut[phaseBin] = std::norm (band.analog.at (w * sampleRate / (2.0 * pi)));
                }

                if (phaseBin >= half)
                {
                    bandFresh[(size_t) phaseBand] = true;
                    ++phaseBand;
                    phaseBin = 0;
                }

                break;
            }

            case Phase::combine:
            {
                constexpr double floorPower = 2.5118864315095795e-05;   // -46 dB
                constexpr double weightElsewhere = 1.0e-3;
                constexpr double ratioCap = 8.0;                       // +18 dB where it doesn't matter
                const auto top = 20000.0;

                for (; phaseBin < half && units > 0; ++phaseBin, units -= 1 + numBands / 4)
                {
                    const auto k = phaseBin;
                    Cd product { 1.0, 0.0 };
                    double power = 1.0;

                    for (int b = 0; b < numBands; ++b)
                    {
                        product *= bandRatio[(size_t) (b * half + k)];
                        power *= bandPower[(size_t) (b * half + k)];
                    }

                    ratioAcc[(size_t) k] = product;
                    powerAcc[(size_t) k] = power;
                    const auto f = k * sampleRate / sizes.bins;
                    const auto cares = powerAcc[(size_t) k] > floorPower && f <= top;
                    const auto W = cares ? 1.0 : weightElsewhere;
                    auto R = ratioAcc[(size_t) k];

                    if (! cares && std::abs (R) > ratioCap)
                        R *= ratioCap / std::abs (R);

                    auto WT = W * R * std::polar (1.0, -2.0 * pi * k * sizes.latency / sizes.bins);

                    if (k == 0 || k == sizes.bins / 2)
                        WT = Cd (WT.real(), 0.0);

                    // Packed: real part the weights, imaginary part weights x target; both
                    // transform to real sequences, so one inverse FFT gives both.
                    spectrum[(size_t) k] = { (float) (W - WT.imag()), (float) WT.real() };

                    if (k > 0 && k < sizes.bins / 2)
                    {
                        const auto conj = std::conj (WT);
                        spectrum[(size_t) (sizes.bins - k)] = { (float) (W - conj.imag()), (float) conj.real() };
                    }
                }

                if (phaseBin >= half)
                {
                    fftBig.start (job, spectrum.data(), sizes.bins, true);
                    phase = Phase::transform;
                }

                break;
            }

            case Phase::transform:
                units -= fftBig.step (job, units);

                if (job.done)
                {
                    for (int m = 0; m < taps; ++m)
                    {
                        col[(size_t) m] = spectrum[(size_t) m].real();
                        rhs[(size_t) m] = spectrum[(size_t) (firstTap + m)].imag();
                    }

                    levinsonStep = 0;
                    phase = Phase::solve;
                }

                break;

            case Phase::solve:
            {
                // Levinson's recursion for the symmetric Toeplitz system col * x = rhs
                // (Golub and Van Loan, Matrix Computations, algorithm 4.7.2), in double.
                const auto n = taps;
                const auto r0 = col[0];
                auto r = [&] (int i) noexcept { return col[(size_t) i] / r0; };

                if (levinsonStep == 0)
                {
                    forward[0] = -r (1);
                    solution[0] = rhs[0] / r0;
                    levinsonError = 1.0;
                    scratch[0] = -r (1);   // alpha
                    levinsonStep = 1;
                }

                for (; levinsonStep < n && units > 0; ++levinsonStep)
                {
                    const auto k = levinsonStep;   // solving size k + 1
                    auto alpha = scratch[0];
                    levinsonError *= (1.0 - alpha * alpha);
                    double dot = 0.0;

                    for (int i = 0; i < k; ++i)
                        dot += r (i + 1) * solution[(size_t) (k - 1 - i)];

                    const auto mu = (rhs[(size_t) k] / r0 - dot) / levinsonError;

                    for (int i = 0; i < k; ++i)
                        solution[(size_t) i] += mu * forward[(size_t) (k - 1 - i)];

                    solution[(size_t) k] = mu;

                    if (k < n - 1)
                    {
                        double dotY = 0.0;

                        for (int i = 0; i < k; ++i)
                            dotY += r (i + 1) * forward[(size_t) (k - 1 - i)];

                        alpha = -(r (k + 1) + dotY) / levinsonError;

                        // z = y + alpha * reverse(y), in place, symmetric pairs.
                        for (int i = 0, j = k - 1; i <= j; ++i, --j)
                        {
                            const auto yi = forward[(size_t) i], yj = forward[(size_t) j];
                            forward[(size_t) i] = yi + alpha * yj;

                            if (i != j)
                                forward[(size_t) j] = yj + alpha * yi;
                        }

                        forward[(size_t) k] = alpha;
                        scratch[0] = alpha;
                    }

                    units -= 4 * k + 4;
                }

                if (levinsonStep >= n)
                {
                    finishSolve();
                    phase = Phase::partitions;
                    phaseBin = 0;
                }

                break;
            }

            case Phase::partitions:
            {
                const auto next = 1 - current;
                const auto& h = kernel[(size_t) next];

                for (; phaseBin < numPartitions && units > 0; ++phaseBin)
                {
                    auto* spec = partitionSpectra[(size_t) next].data() + phaseBin * 2 * blockSize;

                    for (int i = 0; i < 2 * blockSize; ++i)
                    {
                        const auto t = blockSize + phaseBin * blockSize + i;
                        spec[i] = { i < blockSize && t < (int) h.size() ? (float) h[(size_t) t] : 0.0f, 0.0f };
                    }

                    fftBig.perform (spec, 2 * blockSize, false);
                    units -= dsp::Fft::unitsFor (2 * blockSize) + 2 * blockSize;
                }

                if (phaseBin >= numPartitions)
                {
                    phase = Phase::idle;
                    ++designsDone;
                    return true;   // a new kernel: fade to it
                }

                break;
            }
        }
    }

    return false;
}

void Corrector::finishSolve() noexcept
{
    auto& h = kernel[(size_t) (1 - current)];
    std::fill (h.begin(), h.end(), 0.0);

    for (int m = 0; m < taps; ++m)
        h[(size_t) (firstTap + m)] = solution[(size_t) m];

    auto& head = headReversed[1 - current];

    for (int u = 0; u < blockSize; ++u)
    {
        const auto t = blockSize - 1 - u;
        head[(size_t) u] = t < (int) h.size() ? (float) h[(size_t) t] : 0.0f;
    }
}

void Corrector::designNow() noexcept
{
    pending = true;
    phase = Phase::idle;
    int units = 1 << 30;

    while (! stepDesign (units))
        units = 1 << 30;

    current = 1 - current;
    fadePosition = blockSize;
}

void Corrector::computeTails() noexcept
{
    // The newest block's spectrum: [previous block, this block], L + j R.
    const auto size = 2 * blockSize;
    newestBlock = (newestBlock + 1) % numPartitions;
    auto* x = inputBlocks.data() + newestBlock * size;

    for (int i = 0; i < blockSize; ++i)
    {
        x[i] = { previousBlock[(size_t) i], previousBlock[(size_t) (blockSize + i)] };
        x[blockSize + i] = { currentBlock[(size_t) i], currentBlock[(size_t) (blockSize + i)] };
    }

    fftBig.perform (x, size, false);
    previousBlock = currentBlock;

    const auto fading = fadePosition < blockSize;

    for (int k = 0; k < (fading ? 2 : 1); ++k)
    {
        const auto which = k == 0 ? current : 1 - current;
        std::fill (work.begin(), work.end(), dsp::Fft::Complex {});

        for (int p = 0; p < numPartitions; ++p)
        {
            const auto* hp = partitionSpectra[(size_t) which].data() + p * size;
            const auto* xp = inputBlocks.data() + ((newestBlock - p + numPartitions) % numPartitions) * size;

            for (int i = 0; i < size; ++i)
                work[(size_t) i] += hp[i] * xp[i];
        }

        fftBig.perform (work.data(), size, true);
        auto& out = tailOut[(size_t) k];
        const auto scale = 1.0f / (float) size;

        for (int i = 0; i < blockSize; ++i)
        {
            out[(size_t) i] = work[(size_t) (blockSize + i)].real() * scale;
            out[(size_t) (blockSize + i)] = work[(size_t) (blockSize + i)].imag() * scale;
        }
    }
}

void Corrector::process (float* const* channels, int numChannels, int numSamples) noexcept
{
    numChannels = std::min (numChannels, 2);
    const auto headUsed = firstTap < blockSize;

    for (int n = 0; n < numSamples; ++n)
    {
        const auto fading = fadePosition < blockSize;
        const auto g = fading ? (float) (fadePosition + 1) / (float) blockSize : 1.0f;

        for (int c = 0; c < 2; ++c)
        {
            const auto x = c < numChannels ? channels[c][n] : 0.0f;
            auto& hist = history[(size_t) c];
            hist[(size_t) historyIndex] = hist[(size_t) (historyIndex + blockSize)] = x;
            currentBlock[(size_t) (c * blockSize + position)] = x;

            if (c >= numChannels)
                continue;

            float y[2] = { tailOut[0][(size_t) (c * blockSize + position)], fading ? tailOut[1][(size_t) (c * blockSize + position)] : 0.0f };

            if (headUsed)
            {
                // y += sum over t < 64 of h[t] x[n - t]: the reversed head against the
                // last 64 inputs, contiguous (four sums, so it vectorises).
                const auto* past = hist.data() + historyIndex + 1;

                for (int k = 0; k < (fading ? 2 : 1); ++k)
                {
                    const auto& head = headReversed[k == 0 ? current : 1 - current];
                    float a0 = 0.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;

                    for (int u = 0; u < blockSize; u += 4)
                    {
                        a0 += head[(size_t) u] * past[u];
                        a1 += head[(size_t) u + 1] * past[u + 1];
                        a2 += head[(size_t) u + 2] * past[u + 2];
                        a3 += head[(size_t) u + 3] * past[u + 3];
                    }

                    y[k] += (a0 + a1) + (a2 + a3);
                }
            }

            channels[c][n] = fading ? y[0] + (y[1] - y[0]) * g : y[0];
        }

        historyIndex = (historyIndex + 1) % blockSize;

        if (fading && ++fadePosition >= blockSize)
            current = 1 - current;

        if (++position == blockSize)
        {
            position = 0;

            int units = budget > 0 ? budget : (1 << 30);

            if ((pending || phase != Phase::idle) && fadePosition >= blockSize && stepDesign (units))
                fadePosition = 0;   // the next block fades to the new kernel

            computeTails();
        }
    }
}

} // namespace encore::spike
