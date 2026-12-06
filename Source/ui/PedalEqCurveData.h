// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "engine/blocks/PedalEqBlock.h"
#include "ui/kit/PedalEqCurve.h"
#include "ui/kit/PedalEqFace.h"

#include <functional>

namespace encore
{

/** What the G7's curves draw (fx-g7-README §4: "the curve draws what you
    hear"): Input (-6 / 0 / +6 dB) + the seven bands (getBandDesigns with
    dsp::responseDb, at the block's running rate) + Level; not the 9 V clip,
    not the capture. From the block's live values, so an expression pedal or a
    scene moves it. Message thread (it reads the parameters' atomics). */
namespace pedalEqCurve
{
    /** dB at `numPoints` frequencies from 20 Hz to 20 kHz, even in log. */
    std::vector<float> response (const PedalEqBlock&, int numPoints);

    /** The seven points: frequency, the band's gain, where the dot sits
        (gain + Level + Input), and the pedal that moves it (0 = none). */
    std::array<kit::PedalEqCurve::Point, kit::PedalEqCurve::numPoints>
        points (const PedalEqBlock&, const std::function<int (const juce::String& paramId)>& pedalFor);

    /** The face as the block stands: the faders' values and pedals, Q,
        Input, on, HOT (the block stage, the chain tile). */
    kit::PedalEqFace::State faceState (const PedalEqBlock&, const std::function<int (const juce::String& paramId)>& pedalFor);

    /** The parameter a fader moves: the seven bands, then Level. */
    juce::String faderParamId (int fader);

    /** Input's offset in dB (Pad -6, Normal 0, Boost +6). */
    float inputDb (const PedalEqBlock&);
}

} // namespace encore
