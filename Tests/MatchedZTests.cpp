// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

// R1b, step 1: the analog prototypes and their matched-Z images (dsp/MatchedZ),
// the base of the Studio EQ's Natural phase (decision 0070).

#include "TestSignals.h"

#include "engine/dsp/FilterBand.h"
#include "engine/dsp/MatchedZ.h"

namespace encore::test
{

namespace
{
    using dsp::FilterShape;
    constexpr double pi = 3.14159265358979323846;

    dsp::FilterSettings band (FilterShape shape, double f, double gainDb, double q, int slope)
    {
        dsp::FilterSettings s;
        s.shape = shape;
        s.frequency = f;
        s.gainDb = gainDb;
        s.q = q;
        s.slopeDbPerOctave = slope;
        return s;
    }

    const FilterShape allShapes[] = { FilterShape::bell, FilterShape::lowShelf, FilterShape::highShelf, FilterShape::lowCut, FilterShape::highCut,
                                      FilterShape::notch, FilterShape::bandPass, FilterShape::allPass, FilterShape::tiltShelf };
    const int allSlopes[] = { 6, 12, 18, 24, 30, 36, 48, 72, 96 };
}

class MatchedZTests final : public juce::UnitTest
{
public:
    MatchedZTests() : juce::UnitTest ("Matched-Z bands", "Encore") {}

    void runTest() override
    {
        beginTest ("The analog prototypes are the curves Zero latency is matched to");
        {
            double worst = 0.0;

            for (const auto f : { 100.0, 1000.0, 5000.0 })
                for (const auto g : { -12.0, 6.0, 18.0 })
                    for (const auto probe : { 50.0, 700.0, 3000.0, 12000.0 })
                    {
                        const auto check = [&] (const dsp::FilterSettings& s, double expected)
                        {
                            const auto a = dsp::AnalogBand::make (s, 48000.0);
                            worst = std::max (worst, std::abs (20.0 * std::log10 (std::abs (a.at (probe))) - expected));
                        };

                        check (band (FilterShape::bell, f, g, 1.3, 12), dsp::analog::bellDb (probe, f, 1.3, g));
                        check (band (FilterShape::lowShelf, f, g, 0.9, 12), dsp::analog::lowShelfDb (probe, f, 0.9, g));
                        check (band (FilterShape::highShelf, f, g, 0.9, 12), dsp::analog::highShelfDb (probe, f, 0.9, g));
                        check (band (FilterShape::lowShelf, f, g, 0.7, 36), dsp::analog::butterworthLowShelfDb (probe, f, 6, g));
                        check (band (FilterShape::highCut, f, 0.0, 0.7, 48), dsp::analog::butterworthLowPassDb (probe, f, 8));
                        check (band (FilterShape::lowCut, f, 0.0, 0.7, 30), dsp::analog::butterworthHighPassDb (probe, f, 5));
                    }

            logMessage ("Analog sections against FilterDesign's prototype magnitudes: worst " + juce::String (worst, 9) + " dB");
            expectLessThan (worst, 1.0e-6);
        }

        beginTest ("analog = R x digital, root by root, for every shape and slope at 44.1, 48, 96 and 192 kHz");
        {
            double worst = 0.0;
            int unstable = 0, sections = 0;

            for (const auto rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
                for (const auto shape : allShapes)
                    for (const auto slope : allSlopes)
                        for (const auto f : { 10.0, 40.0, 1000.0, 9000.0, 18000.0, 30000.0 })
                            for (const auto g : { -30.0, -6.0, 9.0, 30.0 })
                                for (const auto q : { 0.025, 0.7071, 4.0, 40.0 })
                                {
                                    const auto z = dsp::MatchedZBand::make (band (shape, f, g, q, slope), rate);

                                    for (int s = 0; s < z.design.numSections; ++s, ++sections)
                                        if (! z.design.sections[(size_t) s].isStable())
                                            ++unstable;

                                    for (const auto probe : { 25.0, 700.0, 5000.0, 15000.0, 19900.0 })
                                    {
                                        const auto w = 2.0 * pi * probe / rate;
                                        const auto analog = z.analog.at (probe);

                                        if (std::abs (analog) > 1.0e-6)
                                            worst = std::max (worst, std::abs (z.ratioAt (w) * z.digitalAt (w) / analog - 1.0));
                                    }
                                }

            logMessage ("R x digital / analog - 1: worst " + juce::String (worst, 12) + "; " + juce::String (sections) + " sections, "
                        + juce::String (unstable) + " unstable");
            expectLessThan (worst, 1.0e-6);
            expectEquals (unstable, 0);
        }

        beginTest ("The sections play what digitalAt says (on FilterBand's state-variable filters)");
        {
            constexpr double rate = 48000.0;
            double worst = 0.0;

            for (const auto shape : allShapes)
            {
                const auto z = dsp::MatchedZBand::make (band (shape, 2200.0, 7.0, 2.0, 24), rate);
                dsp::FilterBand<1> f;
                f.setDesign (z.design);
                auto x = impulse (8192);
                float* ch[] = { x.data() };
                f.process (ch, 1, (int) x.size());

                for (const auto probe : { 100.0, 2200.0, 9000.0 })
                {
                    const auto w = 2.0 * pi * probe / rate;
                    dsp::Complex heard;

                    for (size_t t = 0; t < x.size(); ++t)
                        heard += (double) x[t] * std::polar (1.0, -w * (double) t);

                    const auto expected = z.digitalAt (w);

                    if (std::abs (expected) > 1.0e-3)
                        worst = std::max (worst, std::abs (heard / expected - 1.0));
                }
            }

            expectLessThan (worst, 1.0e-4, "float audio");
        }

        beginTest ("A band that changes nothing has no sections (bit-exact, costs nothing)");
        {
            expectEquals (dsp::MatchedZBand::make (band (FilterShape::bell, 1000.0, 0.0, 1.0, 12), 48000.0).design.numSections, 0);
            expectEquals (dsp::MatchedZBand::make (band (FilterShape::highShelf, 1000.0, 0.0, 1.0, 24), 48000.0).design.numSections, 0);
        }
    }
};

static MatchedZTests matchedZTests;

} // namespace encore::test
