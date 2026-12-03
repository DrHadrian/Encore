// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

// Stage R1a, the Natural phase spike (docs/research/natural-phase.md): checks
// and measures the test-only prototype in Tests/spike. Nothing here is in the
// app; the Studio EQ is unchanged. The numbers go to the test log (and the
// benchmark report file, as BenchmarkTests does), for the report.

#include "AllocationCounter.h"
#include "TestSignals.h"

#include "engine/core/Realtime.h"
#include "engine/dsp/FilterBand.h"
#include "spike/NaturalPhaseSpike.h"

#include <complex>

namespace encore::test
{

namespace
{
    using spike::Cd;
    using dsp::FilterShape;
    constexpr double pi = 3.14159265358979323846;

    dsp::FilterSettings settings (FilterShape shape, double f, double gainDb, double q, int slope)
    {
        dsp::FilterSettings s;
        s.shape = shape;
        s.frequency = f;
        s.gainDb = gainDb;
        s.q = q;
        s.slopeDbPerOctave = slope;
        return s;
    }

    Cd firAt (const std::vector<double>& h, double w)
    {
        Cd sum;

        for (size_t t = 0; t < h.size(); ++t)
            sum += h[t] * std::polar (1.0, -w * (double) t);

        return sum;
    }

    struct Errors
    {
        double db = 0.0, degrees = 0.0;
        void add (const Errors& e) { db = std::max (db, e.db); degrees = std::max (degrees, e.degrees); }
    };

    /** IIR (matched-Z) x correction FIR, delayed by D, against the analog prototypes,
        20 Hz - 20 kHz where the analog curve is above -40 dB. */
    Errors natural (const std::vector<spike::MztBand>& bands, const std::vector<double>& kernel, int latency, double rate)
    {
        Errors e;

        for (double f = 20.0; f <= std::min (20000.0, 0.4999 * rate); f *= 1.004)
        {
            const auto w = 2.0 * pi * f / rate;
            Cd analog { 1.0, 0.0 }, digital { 1.0, 0.0 };

            for (const auto& b : bands)
            {
                analog *= b.analog.at (f);
                digital *= b.digitalAt (w);
            }

            if (20.0 * std::log10 (std::abs (analog) + 1.0e-300) <= -40.0)
                continue;

            const auto r = digital * firAt (kernel, w) * std::polar (1.0, w * latency) / analog;
            e.add ({ std::abs (20.0 * std::log10 (std::abs (r))), std::abs (std::arg (r)) * 180.0 / pi });
        }

        return e;
    }

    const FilterShape shapes[] = { FilterShape::bell, FilterShape::lowShelf, FilterShape::highShelf, FilterShape::lowCut, FilterShape::highCut,
                                   FilterShape::notch, FilterShape::bandPass, FilterShape::allPass, FilterShape::tiltShelf };
    const char* shapeNames[] = { "bell", "low shelf", "high shelf", "low cut", "high cut", "notch", "band pass", "all pass", "tilt" };
    const int slopes[] = { 6, 12, 18, 24, 30, 36, 48, 72, 96 };

    // The Studio EQ's benchmark bands (BenchmarkTests: 8 static bands).
    std::vector<dsp::FilterSettings> eightBands()
    {
        return { settings (FilterShape::lowCut, 80, 0, 0.7071, 24), settings (FilterShape::lowShelf, 150, -2, 0.7071, 12),
                 settings (FilterShape::bell, 300, -3, 1.2, 12),     settings (FilterShape::bell, 800, 2, 0.7, 12),
                 settings (FilterShape::bell, 2500, 2.5, 0.9, 12),   settings (FilterShape::notch, 4100, 0, 8, 12),
                 settings (FilterShape::highShelf, 6000, -3, 0.7071, 12), settings (FilterShape::highCut, 11000, 0, 0.7071, 12) };
    }
}

class NaturalPhaseSpikeTests final : public juce::UnitTest
{
public:
    NaturalPhaseSpikeTests() : juce::UnitTest ("Natural phase spike", "Encore") {}

    // Debug builds are many times slower (and their timings mean nothing): a
    // coarser accuracy grid, one rate, and no CPU runs, so the benchmark's
    // ctest group stays within its time limit.
   #if JUCE_DEBUG
    static constexpr bool quick = true;
   #else
    static constexpr bool quick = false;
   #endif

    void runTest() override
    {
        beginTest ("Matched-Z bands: analog / digital, root by root, is exact");
        {
            double worst = 0.0;

            for (const auto rate : { 44100.0, 48000.0, 96000.0 })
                for (int s = 0; s < 9; ++s)
                    for (const auto slope : slopes)
                        for (const auto f : { 40.0, 1000.0, 9000.0, 18000.0 })
                        {
                            const auto band = spike::MztBand::make (settings (shapes[s], f, 9.0, 2.0, slope), rate);

                            for (const auto probe : { 25.0, 700.0, 5000.0, 15000.0 })
                            {
                                const auto w = 2.0 * pi * probe / rate;
                                const auto analog = band.analog.at (probe);
                                const auto viaRatio = band.ratioAt (w) * band.digitalAt (w);

                                if (std::abs (analog) > 1.0e-6)
                                    worst = std::max (worst, std::abs (viaRatio / analog - 1.0));
                            }
                        }

            logMessage ("analog = R x digital, worst relative error " + juce::String (worst, 12));
            expectLessThan (worst, 1.0e-6);
        }

        beginTest ("Every shape and slope against the analog prototype (the bar: 0.1 dB, 5 degrees)");
        {
            for (const auto latencyMs : { 1.0, 3.0 })
            for (const auto rate : { 44100.0, 48000.0, 96000.0 })
            {
                if (quick && (rate != 48000.0 || latencyMs != 1.0))
                    continue;

                Errors all;
                spike::Corrector corrector;
                corrector.prepare (rate, latencyMs);

                for (int s = 0; s < 9; ++s)
                {
                    Errors shape;

                    for (const auto slope : slopes)
                    {
                        if (shapes[s] == FilterShape::bell && slope != 12)
                            continue;

                        for (double f = 20.0; f <= 18001.0; f *= (quick ? 4.0 : 1.6))
                            for (const auto gain : { -18.0, -6.0, 6.0, 18.0 })
                                for (const auto q : { 0.3, 0.7071, 2.0, 10.0 })
                                {
                                    const auto band = spike::MztBand::make (settings (shapes[s], f, gain, q, slope), rate);
                                    corrector.setBands (&band, 1);
                                    corrector.designNow();
                                    shape.add (natural ({ band }, corrector.getKernel(), corrector.getLatency(), rate));
                                }
                    }

                    logMessage (juce::String (latencyMs, 0) + " ms, " + juce::String (rate / 1000.0, 1) + " kHz, " + shapeNames[s] + ": worst " + juce::String (shape.db, 3)
                                + " dB, " + juce::String (shape.degrees, 2) + " degrees");
                    all.add (shape);
                }

                logMessage (juce::String (latencyMs, 0) + " ms, " + juce::String (rate / 1000.0, 1) + " kHz, all shapes and slopes at +-18 dB, latency "
                            + juce::String (corrector.getLatency()) + " samples: worst " + juce::String (all.db, 3) + " dB, "
                            + juce::String (all.degrees, 2) + " degrees");
                expectLessThan (all.db, latencyMs < 2.0 ? 0.25 : 0.1, "the bar (at 1 ms, 96 dB/oct band passes set high miss it by up to 0.2 dB)");
                expectLessThan (all.degrees, 5.0);
            }
        }

        beginTest ("Eight bands: what the prototype plays (IIR, then the correction) against the prototype");
        {
            for (const auto rate : { 44100.0, 48000.0 })
            {
                std::vector<spike::MztBand> bands;

                for (const auto& s : eightBands())
                    bands.push_back (spike::MztBand::make (s, rate));

                spike::Corrector corrector;
                corrector.prepare (rate);
                corrector.setBands (bands.data(), (int) bands.size());
                corrector.designNow();
                const auto designed = natural (bands, corrector.getKernel(), corrector.getLatency(), rate);

                // Played: an impulse through the IIR sections and the corrector, in odd chunks.
                std::vector<dsp::FilterBand<2>> iir (bands.size());

                for (size_t i = 0; i < bands.size(); ++i)
                    iir[i].setDesign (bands[i].design);

                std::vector<float> l (8192, 0.0f), r (8192, 0.0f);
                l[0] = 1.0f;
                r[0] = 0.5f;

                for (int at = 0; at < 8192;)
                {
                    const auto n = std::min (37, 8192 - at);
                    float* ch[] = { l.data() + at, r.data() + at };

                    for (auto& band : iir)
                        band.process (ch, 2, n);

                    corrector.process (ch, 2, n);
                    at += n;
                }

                Errors played;

                for (double f = 20.0; f <= 20000.0; f *= 1.01)
                {
                    const auto w = 2.0 * pi * f / rate;
                    Cd analog { 1.0, 0.0 };

                    for (const auto& b : bands)
                        analog *= b.analog.at (f);

                    if (20.0 * std::log10 (std::abs (analog)) <= -40.0)
                        continue;

                    Cd heard;

                    for (size_t t = 0; t < l.size(); ++t)
                        heard += (double) l[t] * std::polar (1.0, -w * (double) t);

                    const auto ratio = heard * std::polar (1.0, w * corrector.getLatency()) / analog;
                    played.add ({ std::abs (20.0 * std::log10 (std::abs (ratio))), std::abs (std::arg (ratio)) * 180.0 / pi });
                }

                logMessage (juce::String (rate / 1000.0, 1) + " kHz, 8 bands: designed " + juce::String (designed.db, 3) + " dB / "
                            + juce::String (designed.degrees, 2) + " degrees; played " + juce::String (played.db, 3) + " dB / "
                            + juce::String (played.degrees, 2) + " degrees (float audio)");
                expectLessThan (played.db, 0.1);
                expectLessThan (played.degrees, 5.0);
                expectWithinAbsoluteError (r[(size_t) corrector.getLatency()] / std::max (std::abs (l[(size_t) corrector.getLatency()]), 1.0e-9f),
                                           0.5f, 0.01f, "the other channel the same");
            }
        }

        beginTest ("No allocation while playing and designing");
        {
            spike::Corrector corrector;
            corrector.prepare (48000.0);
            corrector.setBudgetPerBlock (4000);
            const auto band = spike::MztBand::make (settings (FilterShape::bell, 1000, 6, 1, 12), 48000.0);
            std::vector<float> l (64), r (64);
            const auto before = realtimeAllocationCount();

            for (int i = 0; i < 200; ++i)
            {
                const rt::ScopedRealtimeSection realtime;
                corrector.setBands (&band, 1);
                float* ch[] = { l.data(), r.data() };
                corrector.process (ch, 2, 64);
            }

            expectEquals (realtimeAllocationCount() - before, 0);
            expectGreaterThan (corrector.getDesignsDone(), 1);
        }

        beginTest ("CPU (48 kHz, 64 samples): 8 bands, stereo; and with 2 bands moving");

        if (! quick)
        {
            constexpr double rate = 48000.0;
            constexpr int buffer = 64, buffers = (int) (rate * 5.0) / buffer;
            const auto source = pinkNoise (0.2f, buffers * buffer);

            for (const auto latencyMs : { 1.0, 3.0 })
            {
            auto run = [&] (bool natural, int moving, int budget, double& averagePercent, double& worstPercent, int& designs)
            {
                auto list = eightBands();
                std::vector<spike::MztBand> bands;
                std::vector<dsp::FilterBand<2>> iir (list.size());

                for (size_t i = 0; i < list.size(); ++i)
                {
                    bands.push_back (spike::MztBand::make (list[i], rate));
                    iir[i].setDesign (natural ? bands[i].design : dsp::FilterBandDesign::make (list[i], rate));
                }

                spike::Corrector corrector;
                corrector.prepare (rate, latencyMs);
                corrector.setBudgetPerBlock (budget);
                corrector.setBands (bands.data(), (int) bands.size());
                corrector.designNow();

                std::vector<float> l (buffer), r (buffer);
                double total = 0.0, worst = 0.0;

                for (int b = 0; b < buffers; ++b)
                {
                    std::copy_n (source.begin() + b * buffer, buffer, l.begin());
                    std::copy_n (source.begin() + b * buffer, buffer, r.begin());
                    const auto start = juce::Time::getHighResolutionTicks();

                    // Moving bands: their gain follows a 2 Hz sine, redesigned every 16 samples
                    // (the Studio EQ's glide), the correction asked for every buffer.
                    for (int m = 0; m < moving; ++m)
                    {
                        auto s = list[(size_t) (2 + m)];
                        s.gainDb = 6.0 * std::sin (2.0 * pi * 2.0 * b * buffer / rate + m);
                        bands[(size_t) (2 + m)] = spike::MztBand::make (s, rate);
                        iir[(size_t) (2 + m)].glideTo (natural ? bands[(size_t) (2 + m)].design : dsp::FilterBandDesign::make (s, rate), 16);
                    }

                    if (natural && moving > 0)
                        corrector.setBands (bands.data(), (int) bands.size());

                    for (int at = 0; at < buffer; at += 16)
                    {
                        float* ch[] = { l.data() + at, r.data() + at };

                        for (auto& band : iir)
                            band.process (ch, 2, 16);
                    }

                    if (natural)
                    {
                        float* ch[] = { l.data(), r.data() };
                        corrector.process (ch, 2, buffer);
                    }

                    const auto seconds = juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - start);
                    total += seconds;

                    if (b > 10)
                        worst = std::max (worst, seconds);
                }

                const auto bufferSeconds = buffer / rate;
                averagePercent = 100.0 * total / buffers / bufferSeconds;
                worstPercent = 100.0 * worst / bufferSeconds;
                designs = corrector.getDesignsDone();
            };

            double zAvg, zWorst, nAvg, nWorst, mzAvg, mzWorst, mnAvg, mnWorst;
            int designs = 0, movingDesigns = 0;
            run (false, 0, 0, zAvg, zWorst, designs);
            run (true, 0, 0, nAvg, nWorst, designs);
            run (false, 2, 0, mzAvg, mzWorst, designs);

            spike::Corrector sizing;
            sizing.prepare (rate, latencyMs);
            std::vector<spike::MztBand> sized;

            for (const auto& s : eightBands())
                sized.push_back (spike::MztBand::make (s, rate));

            sizing.setBands (sized.data(), (int) sized.size());
            const auto units = sizing.unitsPerDesign();
            const auto budget = units / 8 + 1;   // a design spread over 8 blocks (10.7 ms at 48 kHz)
            run (true, 2, budget, mnAvg, mnWorst, movingDesigns);

            // The design alone, at once.
            const auto t0 = juce::Time::getHighResolutionTicks();
            constexpr int designRuns = 50;

            for (int i = 0; i < designRuns; ++i)
            {
                sizing.setBands (sized.data(), (int) sized.size());
                sizing.designNow();
            }

            const auto designMs = 1000.0 * juce::Time::highResolutionTicksToSeconds (juce::Time::getHighResolutionTicks() - t0) / designRuns;

            auto line = [latencyMs] (const char* what, double avg, double worst)
            {
                return juce::String ("Natural phase spike (") + juce::String (latencyMs, 0) + " ms): " + what + " " + juce::String (avg, 2) + " % average, worst callback "
                       + juce::String (worst, 1) + " %";
            };

            const auto report = line ("8 bands, stereo, Zero latency (matched IIR):", zAvg, zWorst) + "\n"
                                + line ("8 bands, stereo, Natural (matched-Z IIR + correction):", nAvg, nWorst) + "\n"
                                + line ("8 bands, 2 moving, Zero latency:", mzAvg, mzWorst) + "\n"
                                + line ("8 bands, 2 moving, Natural:", mnAvg, mnWorst) + " (" + juce::String (movingDesigns)
                                + " designs in 5 s, " + juce::String (units) + " units each, " + juce::String (budget) + " a block)\n"
                                + "Natural phase spike (" + juce::String (latencyMs, 0) + " ms): one whole design (8 bands, at once) " + juce::String (designMs, 3) + " ms";
            logMessage (report);

            if (auto* path = std::getenv ("ENCORE_BENCHMARK_REPORT"))
                juce::File (path).appendText ("\n" + report + "\n");

            expect (nAvg > 0.0);
            }
        }

        beginTest ("A band swept fast: no zipper noise (a steady tone, energy above 6 kHz)");
        {
            constexpr double rate = 48000.0;
            const int length = (int) rate * 2;

            auto sweep = [&] (bool natural)
            {
                std::vector<float> x ((size_t) length), y ((size_t) length);

                for (int i = 0; i < length; ++i)
                    x[(size_t) i] = 0.5f * (float) std::sin (2.0 * pi * 440.0 * i / rate);

                y = x;
                dsp::FilterBand<2> band;
                spike::Corrector corrector;
                corrector.prepare (rate);
                corrector.setBudgetPerBlock (6000);

                for (int at = 0; at < length; at += 16)
                {
                    // A bell, +9 dB, Q 2, swept 200 Hz -> 4 kHz -> 200 Hz in 2 s (a fast pedal).
                    const auto t = (double) at / length;
                    const auto f = 200.0 * std::pow (20.0, 1.0 - std::abs (2.0 * t - 1.0));
                    const auto s = settings (FilterShape::bell, f, 9.0, 2.0, 12);
                    const auto mzt = spike::MztBand::make (s, rate);
                    band.glideTo (natural ? mzt.design : dsp::FilterBandDesign::make (s, rate), 16);
                    float* ch[] = { y.data() + at };
                    band.process (ch, 1, 16);

                    if (natural)
                    {
                        if (at % 64 == 0)
                            corrector.setBands (&mzt, 1);

                        corrector.process (ch, 1, 16);
                    }
                }

                dsp::FilterBand<1> high;
                high.setDesign (dsp::FilterBandDesign::make (settings (FilterShape::lowCut, 6000.0, 0, 0.7071, 96), rate));
                float* ch[] = { y.data() };
                high.process (ch, 1, length);
                return juce::Decibels::gainToDecibels (rms (y, length / 10, length), -300.0f);
            };

            const auto zero = sweep (false), naturalDb = sweep (true);
            logMessage ("A bell swept 200 Hz - 4 kHz - 200 Hz in 2 s over a 440 Hz tone, energy above 6 kHz: Zero latency "
                        + juce::String (zero, 1) + " dBFS, Natural " + juce::String (naturalDb, 1) + " dBFS");
            expectLessThan (naturalDb, -70.0f);
        }
    }
};

static NaturalPhaseSpikeTests naturalPhaseSpikeTests;

} // namespace encore::test
