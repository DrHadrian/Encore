// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/PedalEqCurveData.h"

#include "engine/dsp/FilterBand.h"

namespace encore::pedalEqCurve
{

namespace
{
    double rateOf (const PedalEqBlock& block)
    {
        const auto rate = block.getPreparedSpec().sampleRate;
        return rate > 0.0 ? rate : 48000.0;   // not prepared yet: what the app usually runs at
    }

    float valueOf (const PedalEqBlock& block, const juce::String& id)
    {
        const auto* p = block.findParameter (id);
        return p != nullptr ? p->getValue() : 0.0f;
    }
}

float inputDb (const PedalEqBlock& block)
{
    const auto* input = block.findParameter ("input");
    const auto index = input != nullptr ? juce::roundToInt (input->getValue()) : 1;
    return index == 0 ? PedalEqBlock::padDb : index == 2 ? PedalEqBlock::boostDb : 0.0f;
}

std::vector<float> response (const PedalEqBlock& block, int numPoints)
{
    const auto rate = rateOf (block);
    const auto designs = block.getBandDesigns (rate);
    const auto offset = inputDb (block) + valueOf (block, "level");
    std::vector<float> db ((size_t) juce::jmax (0, numPoints));

    for (int i = 0; i < numPoints; ++i)
    {
        const auto f = kit::PedalEqCurve::frequencyAt (i, numPoints);
        db[(size_t) i] = f < rate * 0.5 ? offset + (float) dsp::responseDb (designs, f, rate) : db[(size_t) juce::jmax (0, i - 1)];
    }

    return db;
}

std::array<kit::PedalEqCurve::Point, kit::PedalEqCurve::numPoints>
    points (const PedalEqBlock& block, const std::function<int (const juce::String&)>& pedalFor)
{
    std::array<kit::PedalEqCurve::Point, kit::PedalEqCurve::numPoints> result {};
    const auto offset = inputDb (block) + valueOf (block, "level");

    for (int b = 0; b < PedalEqBlock::numBands; ++b)
    {
        auto& p = result[(size_t) b];
        p.frequency = PedalEqBlock::bandFrequencies[(size_t) b];
        p.gainDb = valueOf (block, PedalEqBlock::bandIds[(size_t) b]);
        p.shownDb = p.gainDb + offset;
        p.pedal = pedalFor != nullptr ? pedalFor (PedalEqBlock::bandIds[(size_t) b]) : 0;
    }

    return result;
}

juce::String faderParamId (int fader)
{
    return fader < PedalEqBlock::numBands ? juce::String (PedalEqBlock::bandIds[(size_t) fader]) : juce::String ("level");
}

kit::PedalEqFace::State faceState (const PedalEqBlock& block, const std::function<int (const juce::String&)>& pedalFor)
{
    kit::PedalEqFace::State s;

    for (int i = 0; i < kit::PedalEqFace::numFaders; ++i)
    {
        const auto id = faderParamId (i);
        s.db[(size_t) i] = valueOf (block, id);
        s.pedal[(size_t) i] = pedalFor != nullptr ? pedalFor (id) : 0;
    }

    s.wide = valueOf (block, "qMode") >= 0.5f;
    s.input = juce::roundToInt (valueOf (block, "input"));
    s.on = block.isEnabled();
    s.hot = block.isEnabled() && block.isHot();
    return s;
}

} // namespace encore::pedalEqCurve
