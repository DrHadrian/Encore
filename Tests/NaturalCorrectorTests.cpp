// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

// R1b, step 2: the Natural phase correction (dsp/NaturalCorrector), against
// the analog prototypes (decision 0070; docs/research/natural-phase.md).

#include "AllocationCounter.h"
#include "TestSignals.h"

#include "engine/core/Realtime.h"
#include "engine/dsp/NaturalCorrector.h"

namespace encore::test
{

namespace
{
    using dsp::FilterShape;
    using dsp::Complex;
    using Corrector = dsp::NaturalCorrector;
    using Place = Corrector::Place;
    constexpr double pi = 3.14159265358979323846;

   #if JUCE_DEBUG
    constexpr bool quick = true;    // Debug builds are many times slower
   #else
    constexpr bool quick = false;
   #endif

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
    const char* shapeNames[] = { "bell", "low shelf", "high shelf", "low cut", "high cut", "notch", "band pass", "all pass", "tilt" };
    const int allSlopes[] = { 6, 12, 18, 24, 30, 36, 48, 72, 96 };

    struct Errors
    {
        double db = 0.0, degrees = 0.0;
        void add (Complex ratio) noexcept
        {
            db = std::max (db, std::abs (20.0 * std::log10 (std::abs (ratio))));
            degrees = std::max (degrees, std::abs (std::arg (ratio)) * 180.0 / pi);
        }
        void add (const Errors& e) noexcept { db = std::max (db, e.db); degrees = std::max (degrees, e.degrees); }
    };

    /** One Stereo band, IIR then the correction, against its prototype (20 Hz -
        20 kHz, where the analog curve is above -40 dB). */
    Errors againstPrototype (const dsp::MatchedZBand& b, const Corrector& c, double rate)
    {
        Errors e;

        for (double f = 20.0; f <= std::min (20000.0, 0.4999 * rate); f *= 1.006)
        {
            const auto analog = b.analog.at (f);

            if (20.0 * std::log10 (std::abs (analog) + 1.0e-300) <= -40.0)
                continue;

            const auto w = 2.0 * pi * f / rate;
            e.add (b.digitalAt (w) * c.kernelResponse (0, 0, w) * std::polar (1.0, w * c.getLatency()) / analog);
        }

        return e;
    }

    using Matrix = std::array<Complex, 4>;

    Matrix multiply (const Matrix& a, const Matrix& b)
    {
        return { a[0] * b[0] + a[1] * b[2], a[0] * b[1] + a[1] * b[3], a[2] * b[0] + a[3] * b[2], a[2] * b[1] + a[3] * b[3] };
    }

    Matrix placed (Place p, Complex h)
    {
        const Complex one { 1.0, 0.0 };

        switch (p)
        {
            case Place::left:  return { h, {}, {}, one };
            case Place::right: return { one, {}, {}, h };
            case Place::mid:   return { 0.5 * (h + one), 0.5 * (h - one), 0.5 * (h - one), 0.5 * (h + one) };
            case Place::side:  return { 0.5 * (one + h), 0.5 * (one - h), 0.5 * (one - h), 0.5 * (one + h) };
            case Place::stereo:
            default:           return { h, {}, {}, h };
        }
    }
}

class NaturalCorrectorTests final : public juce::UnitTest
{
public:
    NaturalCorrectorTests() : juce::UnitTest ("Natural phase correction", "Encore") {}

    void runTest() override
    {
        beginTest ("Sizes: 1 ms at every rate, D taps before the peak and 2D after");
        {
            for (const auto& [rate, latency] : { std::pair { 44100.0, 44 }, { 48000.0, 48 }, { 96000.0, 96 }, { 192000.0, 192 } })
            {
                const auto s = Corrector::sizesFor (rate);
                expectEquals (s.latency, latency);
                expectEquals (s.before, std::min (latency, 144));
                expectEquals (s.after, std::min (2 * latency, 288));
                expectGreaterOrEqual (s.bins, 2 * (s.latency + s.after + 1));
            }
        }

        beginTest ("Every shape and slope against the analog prototype (0.1 dB, 5 degrees)");
        {
            for (const auto rate : { 44100.0, 48000.0, 96000.0 })
            {
                if (quick && rate != 48000.0)
                    continue;

                Corrector c;
                c.prepare (rate);
                c.setNumChannels (1);
                Errors all, bandPasses;

                for (int s = 0; s < 9; ++s)
                {
                    Errors shape;

                    for (const auto slope : allSlopes)
                    {
                        if (allShapes[s] == FilterShape::bell && slope != 12)
                            continue;

                        std::vector<double> frequencies { 18000.0, 15000.0, 12000.0 };

                        for (double f = 20.0; f <= 18001.0; f *= (quick ? 4.0 : 1.5))
                            frequencies.push_back (f);

                        for (const auto f : frequencies)
                            for (const auto g : { -30.0, -18.0, -6.0, 6.0, 18.0, 30.0 })
                                for (const auto q : { 0.3, 0.7071, 2.0, 10.0 })
                                {
                                    const auto b = dsp::MatchedZBand::make (band (allShapes[s], f, g, q, slope), rate);
                                    c.setSlot (0, &b, 1, Place::stereo);
                                    c.designNow();
                                    const auto e = againstPrototype (b, c, rate);
                                    (allShapes[s] == FilterShape::bandPass && slope >= 72 ? bandPasses : shape).add (e);
                                }
                    }

                    logMessage (juce::String (rate / 1000.0, 1) + " kHz, " + shapeNames[s] + ": worst " + juce::String (shape.db, 3) + " dB, "
                                + juce::String (shape.degrees, 2) + " degrees");
                    all.add (shape);
                }

                logMessage (juce::String (rate / 1000.0, 1) + " kHz, every shape and slope (gain to +-30 dB): worst " + juce::String (all.db, 3)
                            + " dB, " + juce::String (all.degrees, 2) + " degrees; 72-96 dB/oct band passes " + juce::String (bandPasses.db, 3)
                            + " dB, " + juce::String (bandPasses.degrees, 2) + " degrees");
                expectLessThan (all.db, 0.1);
                expectLessThan (all.degrees, 5.0);
                expectLessThan (bandPasses.db, 0.25, "the one stated exception");
                expectLessThan (bandPasses.degrees, 5.0);
            }
        }

        beginTest ("Eight bands with every placement: (correction) x (digital) = (analog), as 2 x 2 matrices in slot order");
        {
            constexpr double rate = 48000.0;
            const std::vector<std::pair<dsp::FilterSettings, Place>> sets[] = {
                { { band (FilterShape::lowCut, 80, 0, 0.7, 24), Place::stereo }, { band (FilterShape::bell, 300, -3, 1.2, 12), Place::left },
                  { band (FilterShape::bell, 2500, 4, 0.9, 12), Place::right }, { band (FilterShape::highShelf, 6000, -3, 0.7, 12), Place::stereo } },
                { { band (FilterShape::lowShelf, 150, -4, 0.7, 12), Place::mid }, { band (FilterShape::bell, 3000, 5, 1.5, 12), Place::side },
                  { band (FilterShape::highCut, 11000, 0, 0.7, 24), Place::stereo } },
                { { band (FilterShape::lowCut, 60, 0, 0.7, 12), Place::stereo }, { band (FilterShape::bell, 400, -4, 1.0, 12), Place::left },
                  { band (FilterShape::bell, 1200, 3, 2.0, 12), Place::mid }, { band (FilterShape::notch, 4100, 0, 8.0, 12), Place::side },
                  { band (FilterShape::highShelf, 8000, 6, 0.7, 24), Place::right }, { band (FilterShape::bell, 12000, 9, 1.0, 12), Place::mid } } };
            const Corrector::Form forms[] = { Corrector::Form::leftRight, Corrector::Form::midSide, Corrector::Form::matrix };

            for (int set = 0; set < 3; ++set)
            {
                Corrector c;
                c.prepare (rate);
                std::vector<dsp::MatchedZBand> bands;

                for (const auto& [s, p] : sets[set])
                    bands.push_back (dsp::MatchedZBand::make (s, rate));

                for (size_t i = 0; i < bands.size(); ++i)
                    c.setSlot ((int) i, &bands[i], 1, sets[set][i].second);

                c.designNow();
                expect (c.getForm() == forms[set]);
                double worst = 0.0;

                for (double f = 20.0; f <= 20000.0; f *= 1.01)
                {
                    const auto w = 2.0 * pi * f / rate;
                    Matrix A { Complex { 1.0, 0.0 }, {}, {}, Complex { 1.0, 0.0 } }, D = A;

                    for (size_t i = 0; i < bands.size(); ++i)
                    {
                        A = multiply (placed (sets[set][i].second, bands[i].analog.at (f)), A);
                        D = multiply (placed (sets[set][i].second, bands[i].digitalAt (w)), D);
                    }

                    Matrix C;

                    for (int e = 0; e < 4; ++e)
                        C[(size_t) e] = c.kernelResponse (e / 2, e % 2, w) * std::polar (1.0, w * c.getLatency());

                    const auto total = multiply (C, D);

                    for (int row = 0; row < 2; ++row)
                    {
                        const auto norm = std::sqrt (std::norm (A[(size_t) (2 * row)]) + std::norm (A[(size_t) (2 * row + 1)]));

                        if (norm < 0.01)   // -40 dB
                            continue;

                        for (int col = 0; col < 2; ++col)
                            worst = std::max (worst, std::abs (total[(size_t) (2 * row + col)] - A[(size_t) (2 * row + col)]) / norm);
                    }
                }

                logMessage ("Placement set " + juce::String (set + 1) + ": worst error " + juce::String (20.0 * std::log10 (1.0 + worst), 4)
                            + " dB of the curve");
                expectLessThan (worst, 0.0116, "within 0.1 dB of the curve");   // 0.1 dB as a complex error
            }
        }

        beginTest ("It plays its kernels: an impulse into each channel, in odd chunks, against kernelResponse");
        {
            constexpr double rate = 48000.0;
            Corrector c;
            c.prepare (rate);
            const auto mid = dsp::MatchedZBand::make (band (FilterShape::highShelf, 9000, 6, 0.7, 12), rate);
            const auto left = dsp::MatchedZBand::make (band (FilterShape::bell, 14000, -6, 2.0, 12), rate);
            c.setSlot (0, &mid, 1, Place::mid);
            c.setSlot (1, &left, 1, Place::left);
            c.designNow();

            for (int column = 0; column < 2; ++column)
            {
                c.reset();
                std::vector<float> l (4096, 0.0f), r (4096, 0.0f);
                (column == 0 ? l : r)[0] = 1.0f;

                for (int at = 0; at < 4096;)
                {
                    const auto n = std::min (37, 4096 - at);
                    float* ch[] = { l.data() + at, r.data() + at };
                    c.process (ch, 2, n);
                    at += n;
                }

                double worst = 0.0;

                for (int row = 0; row < 2; ++row)
                    for (double f = 50.0; f <= 20000.0; f *= 1.1)
                    {
                        const auto w = 2.0 * pi * f / rate;
                        Complex heard;
                        const auto& y = row == 0 ? l : r;

                        for (size_t t = 0; t < y.size(); ++t)
                            heard += (double) y[t] * std::polar (1.0, -w * (double) t);

                        worst = std::max (worst, std::abs (heard - c.kernelResponse (row, column, w)));
                    }

                expectLessThan (worst, 1.0e-4, "float audio");
            }
        }

        beginTest ("A design in steps (fixed budget a block) gives the same kernels, and allocates nothing");
        {
            constexpr double rate = 48000.0;
            const auto b = dsp::MatchedZBand::make (band (FilterShape::highShelf, 8000, 9, 0.7, 24), rate);
            Corrector now, steps;
            now.prepare (rate);
            steps.prepare (rate);
            now.setSlot (3, &b, 1, Place::stereo);
            now.designNow();

            steps.setBudgetPerBlock (steps.unitsPerDesign() / 8 + 1);
            std::vector<float> l (64), r (64);
            const auto before = realtimeAllocationCount();
            int blocks = 0;

            {
                const rt::ScopedRealtimeSection realtime;
                steps.setSlot (3, &b, 1, Place::stereo);

                for (; blocks < 200 && (steps.isDesigning() || steps.getDesignsDone() < 2); ++blocks)
                {
                    float* ch[] = { l.data(), r.data() };
                    steps.process (ch, 2, 64);
                }

                for (int i = 0; i < 4; ++i)   // and the fade
                {
                    float* ch[] = { l.data(), r.data() };
                    steps.process (ch, 2, 64);
                }
            }

            expectEquals (realtimeAllocationCount() - before, 0);
            logMessage ("A design spread over " + juce::String (blocks) + " blocks of 64");
            expectLessOrEqual (blocks, 16);
            double worst = 0.0;

            for (double w = 0.01; w < pi; w += 0.05)
                worst = std::max (worst, std::abs (steps.kernelResponse (0, 0, w) - now.kernelResponse (0, 0, w)));

            expectLessThan (worst, 1.0e-9);
        }

        beginTest ("On the audio thread: a plain delay at once, the design faded in later in steps (no long callback)");
        {
            constexpr double rate = 48000.0;
            const auto shelf = dsp::MatchedZBand::make (band (FilterShape::highShelf, 8000, 9, 0.7, 24), rate);
            const auto bell = dsp::MatchedZBand::make (band (FilterShape::bell, 12000, -6, 1.0, 12), rate);
            Corrector now, later;

            for (auto* c : { &now, &later })
            {
                c->prepare (rate);
                c->setNumChannels (2);
                c->setSlot (0, &shelf, 1, Place::left);
                c->setSlot (1, &bell, 1, Place::mid);
            }

            now.designNow();
            const auto before = realtimeAllocationCount();
            std::vector<float> l (64), r (64);
            float* ch[] = { l.data(), r.data() };
            int blocks = 0;
            double delayError = 1.0, crossTalk = 1.0;

            {
                const rt::ScopedRealtimeSection realtime;
                later.playDelayNow();
                later.reset();
                delayError = std::abs (later.kernelResponse (0, 0, 1.0) - std::polar (1.0, -1.0 * later.getLatency()));
                crossTalk = std::abs (later.kernelResponse (0, 1, 1.0));
                later.setBudgetPerBlock (2000);

                for (; blocks < 400 && later.isDesigning(); ++blocks)
                    later.process (ch, 2, 64);

                for (int i = 0; i < 4; ++i)   // and the fade
                    later.process (ch, 2, 64);
            }

            expectEquals (realtimeAllocationCount() - before, 0);
            expectLessThan (delayError, 1.0e-6, "a plain delay first");
            expectLessThan (crossTalk, 1.0e-9);
            logMessage ("Left + Mid matrix at 2000 units a block: designed in " + juce::String (blocks) + " blocks of 64");
            double worst = 0.0;

            for (int row = 0; row < 2; ++row)
                for (int col = 0; col < 2; ++col)
                    for (double w = 0.01; w < pi; w += 0.05)
                        worst = std::max (worst, std::abs (later.kernelResponse (row, col, w) - now.kernelResponse (row, col, w)));

            expectLessThan (worst, 1.0e-9);
        }

        beginTest ("Nothing to correct: a plain delay of the latency");
        {
            Corrector c;
            c.prepare (48000.0);
            std::vector<float> x (512, 0.0f);
            x[0] = 1.0f;
            float* ch[] = { x.data() };
            c.setNumChannels (1);
            c.designNow();
            c.process (ch, 1, 512);
            expectWithinAbsoluteError (x[48], 1.0f, 1.0e-4f);
            expectLessThan (rms (x, 50, 512), 1.0e-5f);
        }
    }
};

static NaturalCorrectorTests naturalCorrectorTests;

} // namespace encore::test
