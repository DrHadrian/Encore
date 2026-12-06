// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "engine/blocks/PedalEqBlock.h"
#include "ui/kit/PedalEqCurve.h"
#include "ui/kit/PedalEqFace.h"

namespace encore
{

/** The G7 in the block stage (fx-g7-README §4): its curve (when shown) above
    the pedal with a 12 px gap, both centred and standing on the stage's
    bottom (padding 6 12 14); the pedal at 1.8, or smaller to fit:
    min (1.8, (stage height - 20 - 116 with the curve) / 210), as the amp.

    It edits the block's parameters (faders and points, Q, Input, the
    treadle's on/off) and follows them on the UI timer (expression pedals,
    scenes, HOT), repainting only what changed. Message thread. */
class PedalEqStage final : public juce::Component
{
public:
    explicit PedalEqStage (PedalEqBlock&);
    ~PedalEqStage() override;

    void setCurveShown (bool);
    bool isCurveShown() const noexcept { return curveShown; }

    /** Lays the curve and the pedal out in the stage's content area (this
        component's bounds are that area). */
    void resized() override;

    /** From the UI timer: the block's values, on/off, HOT. */
    void refresh();

    float getFaceScale() const noexcept;
    kit::PedalEqFace& getFace() noexcept { return face; }
    kit::PedalEqCurve& getCurve() noexcept { return curve; }

    /** The expression pedal that moves a parameter (0 = none), and the menu to
        assign one (the app's, BlockPanel's) aimed at a fader or a point. */
    std::function<int (const juce::String& paramId)> getExpressionPedal;
    std::function<void (const juce::String& paramId, juce::Component& target)> onExpressionMenu;

    /** After any edit made here (a value, a switch, on/off). */
    std::function<void()> onEdited;

    /** Turned on or off with the treadle. */
    std::function<void()> onPowerToggled;

    static juce::String paramIdFor (int fader);

private:
    void setParameter (const juce::String& id, float value);

    PedalEqBlock& block;
    kit::PedalEqCurve curve;
    kit::PedalEqFace face { kit::PedalEqFace::Mode::interactive };
    bool curveShown = true;

    // What the curve was last built from (it's rebuilt only when one changes).
    std::vector<float> shownValues;
    int draggedFader = -1, draggedPoint = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalEqStage)
};

} // namespace encore
