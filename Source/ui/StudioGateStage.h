// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "engine/blocks/StudioGateBlock.h"
#include "ui/GateDisplay.h"
#include "ui/GateTransfer.h"
#include "ui/kit/DragField.h"
#include "ui/kit/SegmentedControl.h"
#include "ui/kit/TickKnob.h"

#include <array>

namespace encore
{

/** The X4 in the block stage, look Display (fx-gates-README §4, board X4Edit;
    padding 8 12 12, gaps 8):
    - a row of the mode keys (Gate · Expander · Ducker · Smart), in Smart the
      Smart curve pair, Key ▾, the key filter (HP, LP), Listen (held),
      Look-ahead and its time; it wraps in a narrow stage;
    - the history well (grows, at least 96 px): the gate display, and beside
      it the transfer curve and the GR meter;
    - the knob row (THRESH, RANGE, RATIO, ATTACK, HOLD, RELEASE, HYST, DET
      TIME), then Detector, Stereo and the mode's help (hidden in a short
      stage).

    A control that doesn't apply now is greyed with the reason as its tooltip
    (Ratio outside Expander, the look-ahead time while Look-ahead is off, what
    a follower takes from its leader). It edits the block's parameters and
    follows them on the UI timer, repainting only what changed. The key menu
    and the key's name come from the owner (it knows the patch and the show).
    Message thread. */
class StudioGateStage final : public juce::Component
{
public:
    explicit StudioGateStage (StudioGateBlock&);
    ~StudioGateStage() override;

    /** The look: Display (the mode row, the well, the knob row) or Rack (the 6U face,
        StudioGateRack.cpp). Per computer, the owner's setting; not an undo step. */
    enum class Look { display, rack };
    void setLook (Look);
    Look getLook() const noexcept { return look; }

    class Rack;
    Rack* getRack() const noexcept { return rack.get(); }

    /** The patch is over this computer's latency limit with the look-ahead on (the
        rack's readout amber; the owner knows the limit). */
    void setLookAheadOverLimit (bool);

    void resized() override;
    void paint (juce::Graphics&) override;

    /** From the UI timer: the block's values, the GR meter, the display's feed. */
    void refresh();

    /** The parameters the knob row shows, in its order (THRESH is Threshold (Smart) in Smart). */
    static constexpr int numKnobs = 8;
    kit::TickKnob& getKnob (int index) noexcept { return knobs[(size_t) index]; }
    juce::String knobParameter (int index) const;

    kit::SegmentedControl& getModeKeys() noexcept     { return modeKeys; }
    kit::SegmentedControl& getSmartCurve() noexcept   { return smartCurve; }
    kit::SegmentedControl& getDetector() noexcept     { return detector; }
    kit::SegmentedControl& getStereo() noexcept       { return stereo; }
    juce::TextButton& getKeyButton() noexcept         { return keyButton; }
    kit::DragField& getKeyHighPass() noexcept         { return keyHp; }
    kit::DragField& getKeyLowPass() noexcept          { return keyLp; }
    juce::TextButton& getListenButton() noexcept      { return listenButton; }
    juce::TextButton& getLookAheadButton() noexcept   { return lookAheadButton; }
    kit::DragField& getLookAheadTime() noexcept       { return lookAheadTime; }
    GateDisplay& getDisplay() noexcept                { return display; }
    GateTransfer& getTransfer() noexcept              { return transfer; }
    juce::Rectangle<int> getWellBounds() const noexcept   { return well; }
    juce::Rectangle<int> getKnobGroupBounds() const noexcept { return group; }
    bool isHelpShown() const noexcept                 { return helpShown; }
    const juce::String& getHelpText() const noexcept  { return helpText; }
    const juce::String& getGainReductionText() const noexcept { return grText; }

    /** Why a control can't be used now ("" = it can): "thr", "range", "ratio",
        "hyst", "dt", "key", "filter", "listen", "la", "laTime", "detector". */
    juce::String whyNot (const juce::String& control) const;

    /** The words (README §6; the code's formats with a typographic minus). */
    static juce::String valueText (const Parameter&, float value);   // "−60.0 dB", "1:4.0"
    static juce::String modeHelp (int mode);                         // "Below the threshold it turns down by Range."

    /** Hooks (the owner knows the patch, the show and the app's menus). */
    std::function<int (const juce::String& paramId)> getExpressionPedal;
    std::function<void (const juce::String& paramId, juce::Component& target)> onExpressionMenu;
    std::function<juce::String()> getLeaderName;
    std::function<const GateBlock*()> getLeader;
    std::function<juce::String()> getKeyName;                        // "Input 2 (Mic/Inst)", "Overdrive"
    std::function<void (juce::Component& target)> onKeyMenu;
    std::function<void()> onEdited;
    std::function<void()> onPowerToggled;

    /** The parameter's value as the knob row shows it now (tests). */
    float parameterValue (const juce::String& id) const;

private:
    class Well;
    friend class Well;

    void setParameter (const juce::String& id, float value);
    void setListening (bool);   // Listen held (either look): the engine plays the key
    void setProportion (const juce::String& id, float proportion);
    void updateControls();
    void updateDisplay();
    float thresholdDb() const;
    bool isFollowing() const;
    int modeIndex() const;
    void layoutRow (juce::Rectangle<int> area, int& bottom);

    StudioGateBlock& block;

    kit::SegmentedControl modeKeys, smartCurve, detector, stereo;
    juce::TextButton keyButton, listenButton, lookAheadButton;
    kit::DragField keyHp, keyLp, lookAheadTime;
    std::unique_ptr<Well> wellView;
    std::unique_ptr<Rack> rack;
    Look look = Look::display;
    bool lookAheadOverLimit = false;
    juce::String rackState;   // what the rack showed last (it repaints only on change)   // the well's background, the side panel; the display and the transfer in it
    GateDisplay display { GateDisplay::Style::studio };
    GateTransfer transfer;
    std::array<kit::TickKnob, numKnobs> knobs;

    juce::Rectangle<int> well, history, side, group, dividerRow1, dividerRow2, dividerKnobs, keyLabel;
    juce::Rectangle<int> detectorLabel, stereoLabel, helpBox, grBar, grLabel, grValue, transferLabel, transferCaption;
    juce::String helpText, grText;
    float grDb = 0.0f;
    bool helpShown = true, listening = false;
    int turningKnob = -1;
    bool draggingLine = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (StudioGateStage)
};

} // namespace encore
