// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
//
// U2: the gate boards' simulated playing, for drawing the displays against the targets.

#pragma once

#include "ui/GateDisplay.h"

#include <cmath>
#include <functional>
#include <vector>

namespace encore::test
{

/** The boards' recorded playing (S2Edit / X4Edit gSim, gRun): 4 s in 160 steps of 25 ms,
    palm-mute chugs, a fast run, a held chord, over a noise floor. */
struct BoardSim
{
    static std::function<double()> rand (juce::uint32 seed)
    {
        return [s = seed]() mutable { s = s * 1664525u + 1013904223u; return (double) s / 4294967296.0; };
    }

    static std::vector<double> levels (int n, juce::uint32 seed, double floor, double lift)
    {
        static const double events[][3] { { 6, -16, 3.2 }, { 14, -17, 3.4 }, { 22, -15, 3.0 }, { 30, -18, 3.6 }, { 44, -14, 1.6 },
                                           { 70, -20, 5.5 }, { 74, -21, 5.5 }, { 78, -20, 5.5 }, { 82, -19, 5.5 }, { 100, -12, 0.55 } };
        auto r = rand (seed);
        std::vector<double> lv;

        for (int i = 0; i < n; ++i)
        {
            const auto noise = floor + (r() - 0.5) * 4.0;
            auto sig = -140.0;

            for (const auto& e : events)
                if (i >= e[0])
                    sig = std::max (sig, e[1] + lift - (i - e[0]) * e[2]);

            lv.push_back (10.0 * std::log10 (std::pow (10.0, noise / 10.0) + std::pow (10.0, sig / 10.0)));
        }

        return lv;
    }

    /** gRun's gate mode: the gain in dB per step. */
    static std::vector<double> gate (const std::vector<double>& key, double thr, double hyst, int holdSteps, double rel, double att, double range)
    {
        std::vector<double> g;
        bool open = true;
        int hold = 0;
        double gain = 0.0;

        for (const auto x : key)
        {
            if (x >= thr) { open = true; hold = holdSteps; }
            else if (open && x < thr - hyst) { if (hold > 0) --hold; else open = false; }

            const auto target = open ? 0.0 : range;
            gain = target > gain ? std::min (target, gain + att) : std::max (target, gain - rel);
            g.push_back (gain);
        }

        return g;
    }

    static std::vector<GateDisplay::Frame> frames (const std::vector<double>& input, const std::vector<double>& key, const std::vector<double>& g)
    {
        std::vector<GateDisplay::Frame> out;

        for (size_t i = 0; i < input.size(); ++i)
        {
            GateDisplay::Frame f;
            f.inputDb = (float) input[i];
            f.keyDb = (float) key[i];
            f.outputDb = (float) std::max (-90.0, input[i] + g[i]);
            f.reductionDb = (float) -g[i];
            f.open = g[i] > -3.0;
            out.push_back (f);
        }

        return out;
    }
};


/** gRun with every mode (X4Edit): "gate", "exp", "duck". */
inline std::vector<double> boardRun (const std::vector<double>& key, const juce::String& mode, double thr, double hyst, int holdSteps,
                                     double att, double rel, double range, double ratio)
{
    std::vector<double> g;
    bool open = true;
    int hold = 0;
    double gain = 0.0;

    for (const auto x : key)
    {
        double target;

        if (mode == "duck")
            target = x >= thr ? range : 0.0;
        else if (mode == "exp")
            target = x >= thr ? 0.0 : std::max (range, (x - thr) * (ratio - 1.0));
        else
        {
            if (x >= thr) { open = true; hold = holdSteps; }
            else if (open && x < thr - hyst) { if (hold > 0) --hold; else open = false; }
            target = open ? 0.0 : range;
        }

        if (mode == "duck")
            gain = target < gain ? std::max (target, gain - att) : std::min (target, gain + rel);
        else
            gain = target > gain ? std::min (target, gain + att) : std::max (target, gain - rel);

        g.push_back (gain);
    }

    return g;
}

/** Board X4Edit's history (x4Model): the key Guitar (floor -78) or the input itself, the input a
    keyed guitar a little louder; times in ms, steps of 25 ms. */
inline std::vector<GateDisplay::Frame> x4BoardFrames (const juce::String& mode = "gate", double thr = -60.0, double hyst = 6.0,
                                                      double holdMs = 20.0, double attMs = 0.5, double relMs = 80.0,
                                                      double range = -90.0, double ratio = 4.0, bool keyed = true)
{
    const auto key = BoardSim::levels (160, 9, keyed ? -78.0 : -60.0, 0.0);
    auto input = mode == "duck" ? BoardSim::levels (160, 23, -66.0, -8.0) : keyed ? BoardSim::levels (160, 9, -60.0, 12.0) : key;

    if (mode == "duck")
        for (size_t i = 0; i < input.size(); ++i)
            input[i] = std::max (input[i], -30.0 + 6.0 * std::sin ((double) i / 9.0));

    const auto steps = [] (double ms) { return std::max (0.04, ms / 25.0); };
    const auto g = boardRun (key, mode, thr, hyst, (int) std::round (holdMs / 25.0), std::abs (range) / steps (attMs) + 0.001,
                             std::abs (range) / steps (relMs), range, ratio);
    return BoardSim::frames (input, key, g);
}

} // namespace encore::test
