// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore::kit
{

/** The FX Units' Display-look knob (the X4's knob row, board X4Edit): a 66 px
    column with the 44 px knob at the top (11 ticks over 270°, a 28 px cap
    with its pointer, turned as a whole), the name in capitals (9.5 / 800,
    tracked 0.12 em) and the value under it (11, tabular).

    The owner keeps the value as a proportion of the travel (0 ... 1, the
    parameter's own NormalisableRange) and its text. Dragging up or down
    turns it (250 px for the whole travel), a double-click calls onReset, a
    right-click onMenu. After a click it holds the keys (kit::clickFocus): up
    / down by the key steps, Shift for the fine ones, Esc hands them back;
    never by Tab. Greyed (a control that doesn't apply now): 40 %, its
    tooltip says why, and it can't be turned. Message thread. */
class TickKnob final : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    TickKnob();
    ~TickKnob() override;

    /** 66 wide; the knob 3 px down (room for its focus ring), then 2, the
        label 11, 2, the value 14. */
    static constexpr int columnW = 66, knobSize = 44, knobTop = 3, height = knobTop + 73;

    void setLabel (const juce::String& name, const juce::String& accessibleName);
    void setValue (float proportion, const juce::String& text);
    float getValue() const noexcept { return value; }
    const juce::String& getValueText() const noexcept { return valueText; }

    /** The key steps, as proportions of the travel (normal, with Shift). */
    void setKeySteps (float normal, float fine);

    /** Greyed with the reason (its tooltip), or live with its usual tooltip. */
    void setGreyed (bool greyed, const juce::String& why);
    bool isGreyed() const noexcept { return greyed; }
    void setLiveTooltip (const juce::String&);

    /** On an expression pedal: the pointer blue (the S2's rule, Proposed for the X4). */
    void setOnPedal (bool);

    std::function<void (float proportion)> onChange;
    std::function<void (bool dragging)> onDragging;
    std::function<void()> onReset;
    std::function<void (juce::Component& target)> onMenu;

    /** The pointer's angle, degrees from straight up (-135 ... 135). */
    float getAngle() const noexcept { return -135.0f + 270.0f * value; }
    juce::Rectangle<float> getKnobBounds() const noexcept;

    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override;
    void mouseEnter (const juce::MouseEvent&) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;
    void focusGained (FocusChangeType) override;
    void focusLost (FocusChangeType) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

private:
    void set (float proportion);

    juce::String labelCaps, valueText, liveTip, why;
    float value = 0.0f, startValue = 0.0f, keyStep = 0.01f, fineStep = 0.002f;
    bool greyed = false, dragging = false, hovered = false, onPedal = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TickKnob)
};

} // namespace encore::kit
