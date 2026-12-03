// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

// R1b: Natural phase in the Studio EQ (EQ-PLAN §2.3; decision 0070).

#include "AllocationCounter.h"
#include "TestSignals.h"

#include "engine/blocks/StudioEqBlock.h"
#include "engine/core/Realtime.h"
#include "engine/dsp/MatchedZ.h"

#include <complex>

namespace encore::test
{

namespace
{
    using Eq = StudioEqBlock;
    using dsp::Complex;
    constexpr double twoPi = 2.0 * juce::MathConstants<double>::pi;

   #if JUCE_DEBUG
    constexpr bool quick = true;    // Debug builds are many times slower
   #else
    constexpr bool quick = false;
   #endif

    void set (Block& b, const juce::String& id, float v) { b.findParameter (id)->setValue (v); }
    void setSlot (Block& b, int slot, const char* suffix, float v) { set (b, Eq::slotId (slot, suffix), v); }

    void band (Eq& eq, int slot, Eq::Shape shape, float f, float gain, float q = 1.0f, int slopeIndex = 1)
    {
        setSlot (eq, slot, "Used", 1.0f);
        setSlot (eq, slot, "Shape", (float) shape);
        setSlot (eq, slot, "Freq", f);
        setSlot (eq, slot, "Gain", gain);
        setSlot (eq, slot, "Q", q);
        setSlot (eq, slot, "Slope", (float) slopeIndex);
    }

    /** The benchmark's 8 bands (BenchmarkTests). */
    void eightBands (Eq& eq)
    {
        band (eq, 0, Eq::Shape::lowCut, 80.0f, 0.0f, 0.7071f, 3);
        band (eq, 1, Eq::Shape::lowShelf, 150.0f, -2.0f, 0.7071f);
        band (eq, 2, Eq::Shape::bell, 300.0f, -3.0f, 1.2f);
        band (eq, 3, Eq::Shape::bell, 800.0f, 2.0f, 0.7f);
        band (eq, 4, Eq::Shape::bell, 2500.0f, 2.5f, 0.9f);
        band (eq, 5, Eq::Shape::notch, 4100.0f, 0.0f, 8.0f);
        band (eq, 6, Eq::Shape::highShelf, 6000.0f, -3.0f, 0.7071f);
        band (eq, 7, Eq::Shape::highCut, 11000.0f, 0.0f, 0.7071f);
    }

    void start (Block& b, double rate, int maxBlock = 64)
    {
        b.prepare ({ rate, maxBlock });
        b.reset();
    }

    void play (Block& b, std::vector<float>& x, int chunk = 64)
    {
        for (int offset = 0; offset < (int) x.size(); offset += chunk)
        {
            float* ch[] = { x.data() + offset };
            b.process (ch, 1, juce::jmin (chunk, (int) x.size() - offset), {});
        }
    }

    void playStereo (Block& b, std::vector<float>& l, std::vector<float>& r, int chunk = 64)
    {
        for (int offset = 0; offset < (int) l.size(); offset += chunk)
        {
            float* ch[] = { l.data() + offset, r.data() + offset };
            b.process (ch, 2, juce::jmin (chunk, (int) l.size() - offset), {});
        }
    }

    void settle (Eq& eq, double rate)
    {
        for (int i = 0; i < 4000 && eq.isPathChanging(); ++i)
        {
            std::vector<float> x (64, 0.0f);
            play (eq, x);
        }

        std::vector<float> x ((size_t) (rate / 4), 0.0f);
        play (eq, x);
    }

    Complex spectrumAt (const std::vector<float>& x, double f, double rate)
    {
        Complex sum;

        for (size_t t = 0; t < x.size(); ++t)
            sum += (double) x[t] * std::polar (1.0, -twoPi * f * (double) t / rate);

        return sum;
    }

    /** The analog curve of the bands in use (gain scale 100 %). */
    Complex analogAt (const Eq& eq, double f, double rate)
    {
        Complex h { 1.0, 0.0 };

        for (int s = 0; s < Eq::numSlots; ++s)
        {
            if (eq.findParameter (Eq::slotId (s, "Used"))->getChoiceIndex() != 1)
                continue;

            h *= dsp::AnalogBand::make (Eq::filterSettingsFor (eq.getBand (s), 100.0), rate).at (f);
        }

        return h;
    }

    struct Errors
    {
        double db = 0.0, degrees = 0.0;
        void add (Complex ratio)
        {
            db = std::max (db, std::abs (20.0 * std::log10 (std::abs (ratio))));
            degrees = std::max (degrees, std::abs (std::arg (ratio)) * 180.0 / juce::MathConstants<double>::pi);
        }
    };

    /** Natural's impulse response against the analog curve, delayed by the latency. */
    Errors measure (Eq& eq, double rate)
    {
        const auto latency = eq.getLatencySamples();
        std::vector<float> x ((size_t) 16384, 0.0f);
        x[0] = 1.0f;
        play (eq, x, 37);
        Errors e;

        for (double f = 20.0; f <= std::min (20000.0, 0.49 * rate); f *= 1.02)
        {
            const auto analog = analogAt (eq, f, rate);

            if (20.0 * std::log10 (std::abs (analog)) <= -40.0)
                continue;

            e.add (spectrumAt (x, f, rate) * std::polar (1.0, twoPi * f * latency / rate) / analog);
        }

        return e;
    }
}

class StudioEqNaturalTests final : public juce::UnitTest
{
public:
    StudioEqNaturalTests() : juce::UnitTest ("Studio EQ natural phase", "Encore") {}

    void runTest() override
    {
        beginTest ("Natural phase plays the analog curve in magnitude and phase, 1 ms late, at 44.1, 48 and 96 kHz");
        {
            for (const auto rate : { 44100.0, 48000.0, 96000.0 })
            {
                if (quick && rate != 48000.0)
                    continue;

                Eq eq;
                set (eq, "phase", (float) Eq::Phase::natural);
                eightBands (eq);
                band (eq, 8, Eq::Shape::bell, 12000.0f, 9.0f, 1.0f);
                band (eq, 9, Eq::Shape::highShelf, 8000.0f, 6.0f, 0.7071f, 3);
                start (eq, rate);
                expect (eq.isNaturalPlaying());
                expectEquals (eq.getLatencySamples(), (int) std::lround (rate / 1000.0), "1 ms");
                settle (eq, rate);
                const auto e = measure (eq, rate);
                logMessage (juce::String (rate / 1000.0, 1) + " kHz, 10 bands: Natural within " + juce::String (e.db, 4) + " dB and "
                            + juce::String (e.degrees, 3) + " degrees of the analog curve (20 Hz - 20 kHz)");
                expectLessThan (e.db, 0.1);
                expectLessThan (e.degrees, 5.0);
            }

            // Zero latency, for comparison: its phase near the top is off.
            Eq zero;
            eightBands (zero);
            band (zero, 8, Eq::Shape::bell, 12000.0f, 9.0f, 1.0f);
            band (zero, 9, Eq::Shape::highShelf, 8000.0f, 6.0f, 0.7071f, 3);
            start (zero, 48000.0);
            expect (! zero.isNaturalPlaying());
            const auto z = measure (zero, 48000.0);
            logMessage ("Zero latency, the same bands: " + juce::String (z.db, 3) + " dB, " + juce::String (z.degrees, 2) + " degrees");
            expectGreaterThan (z.degrees, 5.0);
        }

        beginTest ("The latency is fixed: 1 ms whatever the bands do");
        {
            Eq eq;
            set (eq, "phase", (float) Eq::Phase::natural);
            start (eq, 48000.0);
            expectEquals (eq.getLatencySamples(), 48, "no band at all");
            std::vector<float> x (64, 0.0f);

            for (int i = 0; i < 24; ++i)
            {
                band (eq, i, (Eq::Shape) (i % 9), 100.0f * (float) (i + 1), (float) (i % 7) - 3.0f, 0.5f + (float) i * 0.2f, i % 9);

                for (int k = 0; k < 20; ++k)
                    play (eq, x);

                expectEquals (eq.getLatencySamples(), 48);
            }

            setSlot (eq, 3, "Mode", (float) Eq::Mode::dynamic);
            setSlot (eq, 4, "Place", (float) Eq::Place::mid);

            for (int k = 0; k < 50; ++k)
                play (eq, x);

            expectEquals (eq.getLatencySamples(), 48);
        }

        beginTest ("Changing to and from Natural while playing: a quick dip (no click), the latency follows, no allocation");
        {
            Eq eq;
            band (eq, 0, Eq::Shape::bell, 400.0f, 4.0f);
            start (eq, 48000.0);
            auto x = sine (200.0, 0.3f, 96000);
            auto* phaseParameter = eq.findParameter ("phase");
            std::vector<int> latency;
            latency.reserve (2000);
            const auto before = realtimeAllocationCount();
            {
                const rt::ScopedRealtimeSection realtime;

                for (int at = 0; at < 96000; at += 64)
                {
                    if (at == 9600)  phaseParameter->setValue ((float) Eq::Phase::natural);
                    if (at == 48000) phaseParameter->setValue ((float) Eq::Phase::zeroLatency);

                    float* ch[] = { x.data() + at };
                    eq.process (ch, 1, 64, {});
                    latency.push_back (eq.getLatencySamples());
                }
            }

            expectEquals (realtimeAllocationCount() - before, 0, "no allocation");
            expect (std::find (latency.begin(), latency.end(), 48) != latency.end(), "Natural's 48 samples while it played");
            expectEquals (latency.back(), 0, "back to Zero latency");

            // A dip, not a click: little energy above 3 kHz around the changes.
            dsp::FilterBand<1> high;
            high.setDesign (dsp::FilterBandDesign::make ({ dsp::FilterShape::lowCut, 3000.0, 0.0, 0.7071, 96 }, 48000.0));
            float* ch[] = { x.data() };
            high.process (ch, 1, (int) x.size());
            const auto hf = juce::Decibels::gainToDecibels (rms (x, 9600, 96000), -300.0f);
            logMessage ("Zero latency -> Natural -> Zero latency on a 200 Hz tone: energy above 3 kHz " + juce::String (hf, 1) + " dB");
            expectLessThan (hf, -70.0f);
        }

        beginTest ("A band swept fast in Natural: no zipper noise (a steady tone, energy above 6 kHz)");
        {
            auto sweepWith = [&] (Eq::Phase phase)
            {
                Eq eq;
                set (eq, "phase", (float) phase);
                band (eq, 0, Eq::Shape::bell, 200.0f, 9.0f, 2.0f);
                start (eq, 48000.0);
                settle (eq, 48000.0);
                auto x = sine (440.0, 0.5f, 96000);
                auto* freq = eq.findParameter (Eq::slotId (0, "Freq"));

                for (int at = 0; at < 96000; at += 64)
                {
                    const auto t = (double) at / 96000.0;
                    freq->setValue ((float) (200.0 * std::pow (20.0, 1.0 - std::abs (2.0 * t - 1.0))));
                    float* ch[] = { x.data() + at };
                    eq.process (ch, 1, 64, {});
                }

                dsp::FilterBand<1> high;
                high.setDesign (dsp::FilterBandDesign::make ({ dsp::FilterShape::lowCut, 6000.0, 0.0, 0.7071, 96 }, 48000.0));
                float* ch[] = { x.data() };
                high.process (ch, 1, (int) x.size());
                return juce::Decibels::gainToDecibels (rms (x, 9600, 96000), -300.0f);
            };

            const auto zero = sweepWith (Eq::Phase::zeroLatency), natural = sweepWith (Eq::Phase::natural);
            logMessage ("A bell swept 200 Hz - 4 kHz - 200 Hz in 2 s over a 440 Hz tone, energy above 6 kHz: Zero latency "
                        + juce::String (zero, 1) + " dBFS, Natural " + juce::String (natural, 1) + " dBFS");
            expectLessThan (natural, -70.0f);
        }

        beginTest ("Dynamic and spectral bands in Natural move as in Zero latency");
        {
            auto dipWith = [&] (Eq::Phase phase, Eq::Mode mode)
            {
                Eq eq;
                set (eq, "phase", (float) phase);
                band (eq, 0, Eq::Shape::bell, 1000.0f, 0.0f, 1.0f);
                setSlot (eq, 0, "Mode", (float) mode);
                setSlot (eq, 0, "Range", -12.0f);
                setSlot (eq, 0, "Thresh", -40.0f);
                start (eq, 48000.0);
                settle (eq, 48000.0);
                auto x = sine (1000.0, 0.5f, 48000);
                play (eq, x);
                return juce::Decibels::gainToDecibels (rms (x, 36000, 48000) / 0.3535534f, -300.0f);
            };

            for (auto mode : { Eq::Mode::dynamic, Eq::Mode::spectral })
            {
                const auto zero = dipWith (Eq::Phase::zeroLatency, mode), natural = dipWith (Eq::Phase::natural, mode);
                logMessage (juce::String (mode == Eq::Mode::dynamic ? "Dynamic" : "Spectral (sub-bands)") + " bell on a loud 1 kHz tone: Zero latency "
                            + juce::String (zero, 2) + " dB, Natural " + juce::String (natural, 2) + " dB");
                expectWithinAbsoluteError (natural, zero, 0.3f);
                expectLessThan (natural, -6.0f, "it acts");
            }
        }

        beginTest ("Placement in Natural: Left, Right, Mid and Side bands at the same latency, against the analog curves");
        {
            constexpr double rate = 48000.0;
            Eq eq;
            set (eq, "phase", (float) Eq::Phase::natural);
            band (eq, 0, Eq::Shape::lowShelf, 200.0f, -4.0f, 0.7071f);
            setSlot (eq, 0, "Place", (float) Eq::Place::mid);
            band (eq, 1, Eq::Shape::bell, 3000.0f, 6.0f, 1.5f);
            setSlot (eq, 1, "Place", (float) Eq::Place::left);
            band (eq, 2, Eq::Shape::highShelf, 9000.0f, 5.0f, 0.7071f);
            setSlot (eq, 2, "Place", (float) Eq::Place::side);
            start (eq, rate);

            std::vector<float> l (64, 0.0f), r (64, 0.0f);
            playStereo (eq, l, r);   // the block learns it's stereo
            settle (eq, rate);
            std::vector<float> warm ((size_t) 24000, 0.0f), warmR ((size_t) 24000, 0.0f);
            playStereo (eq, warm, warmR);
            expectEquals (eq.getLatencySamples(), 48, "one latency for every placement");

            using M = std::array<Complex, 4>;
            auto multiply = [] (const M& a, const M& b) { return M { a[0] * b[0] + a[1] * b[2], a[0] * b[1] + a[1] * b[3], a[2] * b[0] + a[3] * b[2], a[2] * b[1] + a[3] * b[3] }; };
            auto placed = [] (Eq::Place p, Complex h)
            {
                const Complex one { 1.0, 0.0 };

                switch (p)
                {
                    case Eq::Place::left:  return M { h, {}, {}, one };
                    case Eq::Place::right: return M { one, {}, {}, h };
                    case Eq::Place::mid:   return M { 0.5 * (h + one), 0.5 * (h - one), 0.5 * (h - one), 0.5 * (h + one) };
                    case Eq::Place::side:  return M { 0.5 * (one + h), 0.5 * (one - h), 0.5 * (one - h), 0.5 * (one + h) };
                    case Eq::Place::stereo:
                    default:               return M { h, {}, {}, h };
                }
            };

            std::array<std::vector<float>, 4> heard;   // [row][column]

            for (int column = 0; column < 2; ++column)
            {
                std::vector<float> a (16384, 0.0f), b (16384, 0.0f);
                (column == 0 ? a : b)[0] = 1.0f;
                playStereo (eq, a, b, 37);
                heard[(size_t) column] = a;          // row 0 (L)
                heard[(size_t) (2 + column)] = b;    // row 1 (R)
            }

            double worst = 0.0;
            const Eq::Place places[] = { Eq::Place::mid, Eq::Place::left, Eq::Place::side };

            for (double f = 20.0; f <= 20000.0; f *= 1.03)
            {
                M A { Complex { 1.0, 0.0 }, {}, {}, Complex { 1.0, 0.0 } };

                for (int s = 0; s < 3; ++s)
                    A = multiply (placed (places[s], dsp::AnalogBand::make (Eq::filterSettingsFor (eq.getBand (s), 100.0), rate).at (f)), A);

                const auto delay = std::polar (1.0, twoPi * f * 48 / rate);

                for (int row = 0; row < 2; ++row)
                {
                    const auto norm = std::sqrt (std::norm (A[(size_t) (2 * row)]) + std::norm (A[(size_t) (2 * row + 1)]));

                    for (int column = 0; column < 2; ++column)
                    {
                        const auto got = spectrumAt (heard[(size_t) (2 * row + column)], f, rate) * delay;
                        worst = std::max (worst, std::abs (got - A[(size_t) (2 * row + column)]) / norm);
                    }
                }
            }

            logMessage ("Mid, Left and Side bands in Natural: within " + juce::String (20.0 * std::log10 (1.0 + worst), 4) + " dB of the curve");
            expectLessThan (worst, 0.0116);
        }

        beginTest ("CPU: the design is spread over blocks; playing and moving bands allocate nothing");
        {
            Eq eq;
            set (eq, "phase", (float) Eq::Phase::natural);
            eightBands (eq);
            setSlot (eq, 3, "Mode", (float) Eq::Mode::dynamic);
            setSlot (eq, 3, "Range", -6.0f);
            setSlot (eq, 3, "Thresh", -40.0f);
            setSlot (eq, 4, "Mode", (float) Eq::Mode::spectral);
            setSlot (eq, 4, "Range", -6.0f);
            setSlot (eq, 4, "Thresh", -40.0f);
            start (eq, 48000.0);
            auto x = pinkNoise (0.3f, 48000);
            auto* gain = eq.findParameter (Eq::slotId (2, "Gain"));
            const auto before = realtimeAllocationCount();
            {
                const rt::ScopedRealtimeSection realtime;

                for (int at = 0; at < 48000; at += 64)
                {
                    gain->setValue ((float) (6.0 * std::sin (twoPi * 2.0 * at / 48000.0)));
                    float* ch[] = { x.data() + at };
                    eq.process (ch, 1, 64, {});
                }
            }

            expectEquals (realtimeAllocationCount() - before, 0);
        }
    }
};

static StudioEqNaturalTests studioEqNaturalTests;

} // namespace encore::test
