// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "engine/dsp/Detector.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore
{

/** The X4's transfer curve (DESIGN-SYSTEM, Gates; README §4): in -> out,
    -90 ... 0 dB on both axes, in a square well (#0A0A0C, 1 px #1F1F24,
    radius 3): the 1:1 diagonal dashed, the threshold amber at 45 %, the
    curve white 1.6 px (dsp::steadyOutputDb, in 1 dB steps), and for the
    gate the hysteresis step dashed at 45 %. 134 px on the Display look,
    112 in the Rack's inset. Its accessible name says what it shows.
    Message thread. */
class GateTransfer final : public juce::Component
{
public:
    GateTransfer();

    struct Curve
    {
        dsp::GateMode mode = dsp::GateMode::gate;
        float thresholdDb = -60.0f, rangeDb = -90.0f, ratio = 4.0f, hysteresisDb = 6.0f;
        juce::String modeName = "Gate";   // for the accessible name

        bool operator== (const Curve&) const = default;
    };

    void setCurve (const Curve&);

    /** The Rack's inset (X4Rack): no well of its own, the 132 px drawing scaled to the
        component (110 px), the curve 1.8 px before scaling. */
    void setRackInset (bool);
    const Curve& getCurve() const noexcept { return curve; }

    /** The curve's path in a square of this side (tests). */
    static juce::Path curvePath (const Curve&, float side);

    void paint (juce::Graphics&) override;

private:
    Curve curve;
    bool rackInset = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GateTransfer)
};

} // namespace encore
