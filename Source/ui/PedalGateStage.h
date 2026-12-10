// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "engine/blocks/PedalGateBlock.h"
#include "ui/GateDisplay.h"
#include "ui/kit/PedalGateFace.h"

namespace encore
{

/** The S2 in the block stage (fx-gates-README §4): its display (600 x 112 in
    a 1 px well) above the pedal, 10 px apart, both centred and standing on
    the stage's bottom (padding 3 12 12); the pedal at 1.8, or smaller to fit:
    min (1.8, (stage height - 15 - 124 with the display) / 210), as the G7
    (Adrian, 10 Dec: not the board's 0.82 at 1180 x 720, about 0.95).

    It edits the block's parameters (the knobs, Detect, Mode, the treadle's
    on/off) and follows them on the UI timer (expression pedals, scenes, the
    OPEN LED, the learned floor, the display's feed), repainting only what
    changed. Message thread. */
class PedalGateStage final : public juce::Component
{
public:
    explicit PedalGateStage (PedalGateBlock&);
    ~PedalGateStage() override;

    void setDisplayShown (bool);
    bool isDisplayShown() const noexcept { return displayShown; }

    void resized() override;

    /** From the UI timer: the block's values, on/off, OPEN, the floor, the feed. */
    void refresh();

    float getFaceScale() const noexcept { return face.getScale(); }
    kit::PedalGateFace& getFace() noexcept { return face; }
    GateDisplay& getDisplay() noexcept { return display; }

    /** The stage's pedal scale for a content height (README §4). */
    static float scaleFor (int contentHeight, int contentWidth, bool displayShown) noexcept;

    /** The expression pedal that moves a parameter (0 = none), and the menu to
        assign one (the app's, BlockPanel's) aimed at a knob. */
    std::function<int (const juce::String& paramId)> getExpressionPedal;
    std::function<void (const juce::String& paramId, juce::Component& target)> onExpressionMenu;

    /** The gate this one follows, by name ("" = none) and block (null = none),
        for "· from Pedal Gate 1" and the greyed Threshold (the owner knows the patch). */
    std::function<juce::String()> getLeaderName;
    std::function<const GateBlock*()> getLeader;

    std::function<void()> onEdited;
    std::function<void()> onPowerToggled;

    /** The words the display and the inspector use (the engine's formulas; README §6). */
    static juce::String thresholdValueText (float knob, float floorDb);   // "4.0 · −66 dB"
    static juce::String decayValueText (float knob);                      // "3.0 · ~60 ms"
    static juce::String dbText (float db);                                 // "−66 dB"

    /** The face's state from the block (the stage's, and the chain tile's). */
    static kit::PedalGateFace::State faceState (const PedalGateBlock&, const std::function<int (const juce::String&)>& pedalFor,
                                                const juce::String& leaderName);

private:
    void setParameter (const juce::String& id, float value);
    void updateDisplay();
    float thresholdDb() const;
    bool isLinked() const;

    PedalGateBlock& block;
    GateDisplay display { GateDisplay::Style::pedal };
    kit::PedalGateFace face { kit::PedalGateFace::Mode::interactive };
    bool displayShown = true;
    int turning = -1;   // the knob being dragged (its readout on the display)

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PedalGateStage)
};

} // namespace encore
