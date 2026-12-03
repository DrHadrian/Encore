// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "engine/dsp/MatchedZ.h"

#include <algorithm>
#include <cmath>

namespace encore::dsp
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
    int rootsOf (const std::array<double, 3>& p, std::array<Complex, 2>& out) noexcept
    {
        const auto a = p[0], b = p[1], c = p[2];

        if (std::abs (a) < 1.0e-300)
        {
            if (std::abs (b) < 1.0e-300)
                return 0;

            out[0] = Complex (-c / b, 0.0);
            return 1;
        }

        const auto root = std::sqrt (Complex (b * b - 4.0 * a * c, 0.0));
        out[0] = (-b + root) / (2.0 * a);
        out[1] = (-b - root) / (2.0 * a);
        return 2;
    }

    /** A section's roots term: product over zeros of (jw - r) / (1 - e^r' z^-1)
        over the same for its poles; a root whose two sides meet counts 1. */
    Complex rootsRatio (const MatchedZBand::Section& sec, double w, Complex z1) noexcept
    {
        const Complex jw (0.0, w);
        Complex num { 1.0, 0.0 }, den { 1.0, 0.0 };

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

        return num / den;
    }

    Complex polyAtZ (double c0, double c1, double c2, double w) noexcept
    {
        const auto z1 = std::polar (1.0, -w);
        return c0 + c1 * z1 + c2 * z1 * z1;
    }
}

//==============================================================================
Complex AnalogSection::at (double ratio) const noexcept
{
    const Complex s (0.0, ratio);
    return (num[0] * s * s + num[1] * s + num[2]) / (den[0] * s * s + den[1] * s + den[2]);
}

AnalogBand AnalogBand::make (const FilterSettings& settings, double sampleRate) noexcept
{
    AnalogBand band;
    band.fc = design::clampFrequency (settings.frequency, sampleRate);
    const auto q = settings.q;
    const auto db = std::clamp (settings.gainDb, -FilterBandDesign::maxGainDb, FilterBandDesign::maxGainDb);
    const auto order = std::clamp ((settings.slopeDbPerOctave + 3) / 6, 1, FilterBandDesign::maxSlopeDbPerOctave / 6);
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
                    const auto sq = clampQ (design::butterworthQ (order, pair));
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
                const auto sq = design::butterworthQ (order, pair);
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

Complex AnalogBand::at (double frequency) const noexcept
{
    Complex h { 1.0, 0.0 };

    for (int s = 0; s < numSections; ++s)
        h *= sections[(size_t) s].at (frequency / fc);

    return h;
}

//==============================================================================
MatchedZBand MatchedZBand::make (const FilterSettings& settings, double sampleRate) noexcept
{
    MatchedZBand band;
    band.analog = AnalogBand::make (settings, sampleRate);
    const auto wc = 2.0 * pi * band.analog.fc / sampleRate;

    for (int s = 0; s < band.analog.numSections; ++s)
    {
        const auto& a = band.analog.sections[(size_t) s];
        auto& out = band.sections[(size_t) s];

        auto map = [wc] (const std::array<double, 3>& poly, MatchedZBand::Roots& roots) noexcept
        {
            std::array<Complex, 2> r {};
            roots.count = rootsOf (poly, r);

            for (int i = 0; i < roots.count; ++i)
            {
                const auto scaledRoot = r[(size_t) i] * wc;
                roots.analog[(size_t) i] = scaledRoot;
                roots.image[(size_t) i] = std::exp (Complex (scaledRoot.real(), std::clamp (scaledRoot.imag(), -rootClamp, rootClamp)));
            }
        };

        map (a.den, out.poles);
        map (a.num, out.zeros);

        // The polynomials in z^-1 from the digital roots.
        auto poly = [] (const MatchedZBand::Roots& roots, double& c1, double& c2) noexcept
        {
            c1 = c2 = 0.0;

            if (roots.count >= 1)
            {
                const auto z0 = roots.image[0];

                if (roots.count == 1)
                {
                    c1 = -z0.real();
                }
                else
                {
                    const auto z1 = roots.image[1];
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

        BiquadDesign d;
        d.b0 = k;
        d.b1 = k * b1;
        d.b2 = k * b2;
        d.a1 = a1;
        d.a2 = a2;
        band.design.sections[(size_t) s] = d;

        out.ratioScale = (haRef / (k * hdRef)) / rootsRatio (out, wRef, std::polar (1.0, -wRef));
    }

    band.numSections = band.analog.numSections;
    band.design.numSections = band.numSections;
    return band;
}

Complex MatchedZBand::ratioAt (double w, Complex z1) const noexcept
{
    Complex r { 1.0, 0.0 };

    for (int s = 0; s < numSections; ++s)
        r *= sections[(size_t) s].ratioScale * rootsRatio (sections[(size_t) s], w, z1);

    return r;
}

Complex MatchedZBand::digitalAt (Complex z1) const noexcept
{
    // The sections' numerators and denominators multiplied apart, one division.
    const auto z2 = z1 * z1;
    Complex num { 1.0, 0.0 }, den { 1.0, 0.0 };

    for (int s = 0; s < design.numSections; ++s)
    {
        const auto& b = design.sections[(size_t) s];
        num *= b.b0 + b.b1 * z1 + b.b2 * z2;
        den *= 1.0 + b.a1 * z1 + b.a2 * z2;
    }

    return num / den;
}


} // namespace encore::dsp
