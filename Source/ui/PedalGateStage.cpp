// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/PedalGateStage.h"

#include "ui/theme/EncoreFxTheme.h"

namespace encore
{

namespace s2 = theme::fx::s2;
namespace gate = theme::fx::gate;

namespace
{
    // The block stage's padding (S2Edit: 6 12 12). The board's display and pedal at 1.8 are 2 px taller
    // than the stage has, so its display reaches 3 px into the top padding (fx-s2-on: well at 265, under
    // the header at 262): the fit allows that much.
    constexpr int padTop = 3, padX = 12, padBottom = 12;
    constexpr int wellW = gate::s2DisplayW + 2, wellH = gate::s2DisplayH + 2;   // the display and its 1 px border

    const juce::String& dot()
    {
        static const juce::String text (juce::CharPointer_UTF8 (" \xc2\xb7 "));
        return text;
    }

    juce::String oneDecimal (float v) { return juce::String (v, 1); }

    float knobValue (const Block& block, const char* id)
    {
        auto* p = const_cast<Block&> (block).findParameter (id);
        return p != nullptr ? p->getValue() : 0.0f;
    }

    /** A gate's threshold now, dB: the S2's floor + Threshold, the X4's Threshold. */
    float thresholdOf (const GateBlock& gate)
    {
        if (dynamic_cast<const PedalGateBlock*> (&gate) != nullptr)
            return gate.getLearnedFloorDb() + PedalGateBlock::offsetDbFor (knobValue (gate, "threshold"));

        return knobValue (gate, "threshold");
    }
}

juce::String PedalGateStage::dbText (float db)
{
    return juce::String ((int) std::round (db)).replace ("-", juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92"))) + " dB";
}

juce::String PedalGateStage::thresholdValueText (float knob, float floorDb)
{
    return oneDecimal (knob) + dot() + dbText (floorDb + PedalGateBlock::offsetDbFor (knob));
}

juce::String PedalGateStage::decayValueText (float knob)
{
    // "About": the base release to the nearest ms (it follows the note from there).
    const auto ms = PedalGateBlock::releaseMsFor (knob);
    return oneDecimal (knob) + dot() + "~" + juce::String (juce::roundToInt (ms)) + " ms";
}

PedalGateStage::PedalGateStage (PedalGateBlock& b) : block (b)
{
    setInterceptsMouseClicks (false, true);
    addAndMakeVisible (display);
    addAndMakeVisible (face);
    display.setGate (&block);

    face.onKnobTurned = [this] (int knob, float value) { setParameter (knob == kit::PedalGateFace::threshold ? "threshold" : "decay", value); };
    face.onKnobDragging = [this] (int knob)
    {
        turning = knob;
        updateDisplay();
    };
    face.onDetectChanged = [this] (bool guitar) { setParameter ("detect", guitar ? 1.0f : 0.0f); };
    face.onModeChanged = [this] (bool soft) { setParameter ("soft", soft ? 1.0f : 0.0f); };
    face.onTreadleToggled = [this]
    {
        block.setEnabled (! block.isEnabled());
        refresh();

        if (onPowerToggled != nullptr)
            onPowerToggled();

        if (onEdited != nullptr)
            onEdited();
    };
    face.onKnobMenu = [this] (int knob, juce::Component& target)
    {
        if (onExpressionMenu != nullptr)
            onExpressionMenu (knob == kit::PedalGateFace::threshold ? "threshold" : "decay", target);
    };

    refresh();
}

PedalGateStage::~PedalGateStage() = default;

void PedalGateStage::setDisplayShown (bool shouldShow)
{
    if (displayShown != shouldShow)
    {
        displayShown = shouldShow;
        display.setVisible (displayShown);
        display.setGate (displayShown ? &block : nullptr);   // hidden: no feed, the engine stops pushing
        resized();
    }
}

float PedalGateStage::scaleFor (int contentHeight, int contentWidth, bool displayShown) noexcept
{
    const auto displayBlock = displayShown ? wellH + gate::s2DisplayGap : 0;
    const auto fit = ((float) contentHeight - (float) (padTop + padBottom) - (float) displayBlock) / s2::faceH;
    const auto byWidth = (float) (contentWidth - 2 * padX) / s2::faceW;
    return juce::jmax (0.2f, juce::jmin (s2::stageScale, fit, byWidth));
}

void PedalGateStage::setParameter (const juce::String& id, float value)
{
    if (auto* p = block.findParameter (id))
    {
        p->setValue (value);
        refresh();

        if (onEdited != nullptr)
            onEdited();
    }
}

void PedalGateStage::resized()
{
    const auto area = getLocalBounds().withTrimmedTop (padTop).withTrimmedBottom (padBottom).reduced (padX, 0);
    const auto scale = scaleFor (getHeight(), getWidth(), displayShown);

    if (! juce::approximatelyEqual (scale, face.getScale()))
        face.setScale (scale);

    // The face box stands on the stage's bottom, centred; its shadow hangs round it.
    const auto margin = kit::PedalGateFace::marginFor (scale);
    const auto faceW = juce::roundToInt (s2::faceW * scale), faceH = juce::roundToInt (s2::faceH * scale);
    const auto faceLeft = area.getX() + (area.getWidth() - faceW) / 2;
    const auto faceTop = area.getBottom() - faceH;
    face.setTopLeftPosition (faceLeft - (int) margin, faceTop - (int) margin);

    if (displayShown)
        display.setBounds (area.getX() + (area.getWidth() - wellW) / 2, faceTop - gate::s2DisplayGap - wellH, wellW, wellH);
}

bool PedalGateStage::isLinked() const
{
    // Following its leader, or on its own while the leader is off (fx-s2-leader-off keeps the follower's look).
    const auto state = block.getLinkState();
    return state == GateBlock::LinkState::following || state == GateBlock::LinkState::leaderOff;
}

float PedalGateStage::thresholdDb() const
{
    if (isLinked() && getLeader != nullptr)
        if (const auto* leader = getLeader())
            return thresholdOf (*leader);

    return thresholdOf (block);
}

void PedalGateStage::updateDisplay()
{
    const auto floor = block.getLearnedFloorDb();
    const auto knob = knobValue (block, "threshold");
    const auto threshold = thresholdDb();
    const auto following = isLinked();
    const auto leaderName = getLeaderName != nullptr ? getLeaderName() : juce::String();
    const auto frozen = block.isFrozenByTuner();

    GateDisplay::Lines lines;
    lines.thresholdDb = threshold;
    lines.thresholdText = "Threshold " + dbText (threshold) + dot()
                          + (following && leaderName.isNotEmpty() ? "from " + leaderName
                                                                  : juce::String (juce::roundToInt (threshold - floor)) + " dB above the noise floor");
    lines.floorDb = floor;
    lines.floorText = "Noise floor " + dbText (floor) + dot() + (frozen ? "learning frozen" : "learned");
    display.setLines (lines);
    display.setOn (block.isEnabled());
    display.setChip (frozen ? "Learning frozen" + dot() + "tuner open" : juce::String(), false,
                     frozen ? "Learning freezes while the tuner is open, so tuning notes aren't taken for noise" : juce::String());

    // The readout while a knob turns (README §6).
    juce::String readout;

    if (turning == kit::PedalGateFace::threshold)
    {
        const auto pedal = getExpressionPedal != nullptr ? getExpressionPedal ("threshold") : 0;
        readout = "Threshold " + oneDecimal (knob) + dot() + dbText (threshold) + ", "
                  + juce::String (juce::roundToInt (threshold - floor)) + " dB above the noise floor"
                  + (pedal > 0 ? dot() + "EXP " + juce::String (pedal) : juce::String());
    }
    else if (turning == kit::PedalGateFace::decay)
    {
        const auto ms = PedalGateBlock::releaseMsFor (knobValue (block, "decay"));
        readout = "Decay " + oneDecimal (knobValue (block, "decay")) + dot() + "about " + juce::String (juce::roundToInt (ms))
                  + " ms, follows the note";
    }

    display.setReadout (readout);
}

kit::PedalGateFace::State PedalGateStage::faceState (const PedalGateBlock& b, const std::function<int (const juce::String&)>& pedalFor,
                                                     const juce::String& leaderName)
{
    kit::PedalGateFace::State s;
    s.value = { knobValue (b, "threshold"), knobValue (b, "decay") };
    s.pedal = { pedalFor != nullptr ? pedalFor ("threshold") : 0, pedalFor != nullptr ? pedalFor ("decay") : 0 };
    s.guitar = knobValue (b, "detect") >= 0.5f;
    s.soft = knobValue (b, "soft") >= 0.5f;
    s.on = b.isEnabled();
    s.open = b.isOpen();
    const auto link = b.getLinkState();
    s.thresholdDimmed = link == GateBlock::LinkState::following || link == GateBlock::LinkState::leaderOff;
    s.leaderName = leaderName;
    return s;
}

void PedalGateStage::refresh()
{
    auto s = faceState (block, getExpressionPedal, getLeaderName != nullptr ? getLeaderName() : juce::String());

    // A knob being dragged keeps the value under the finger.
    if (turning >= 0)
        s.value[(size_t) turning] = face.getState().value[(size_t) turning];

    face.setState (s);
    updateDisplay();
    display.refresh();
}

} // namespace encore
