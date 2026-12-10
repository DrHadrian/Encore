// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore::kit
{

/** A rack encoder (design/RACK-GUIDELINE.md; X4Rack): knob_silver.png (it never turns;
    a dark 5 px dimple at 22 % from its top) with a 15-dot LED ring from -135° to +135°,
    lit up to the value in its colour, all unlit (#1B2433) and the encoder at 55 % when
    it doesn't apply now (its tooltip says why). Two sizes: 46 px with the ring at 29 px
    (the six), 54 px with its ring at 32.5 px (THRESHOLD, amber).

    The owner keeps the value as a proportion of the travel (0 ... 1). Dragging up or
    down turns it (250 px for the whole travel), a double-click resets ("push to reset"),
    a right-click opens onMenu; after a click it holds the keys (kit::clickFocus: up /
    down by the key steps, Shift fine, Esc hands them back; never by Tab), with a 2 px
    focus ring 9 px out (THRESHOLD 11). Its bounds are the encoder with room round it
    for the ring and the focus (getEncoderBounds). Message thread. */
class RackEncoder final : public juce::Component,
                          public juce::SettableTooltipClient
{
public:
    explicit RackEncoder (bool big = false);
    ~RackEncoder() override;

    /** The component's side for an encoder of this kind (the encoder centred in it). */
    static int sideFor (bool big) noexcept { return big ? 80 : 70; }
    juce::Rectangle<float> getEncoderBounds() const noexcept;

    void setValue (float proportion, const juce::String& accessibleValue);
    float getValue() const noexcept { return value; }
    void setRingColour (juce::uint32 argb);
    void setKeySteps (float normal, float fine);
    void setGreyed (bool greyed, const juce::String& why);
    bool isGreyed() const noexcept { return greyed; }
    void setLiveTooltip (const juce::String&);

    /** How many of the 15 dots are lit (0 when greyed). */
    int numLit() const noexcept;

    std::function<void (float proportion)> onChange;
    std::function<void (bool dragging)> onDragging;
    std::function<void()> onReset;
    std::function<void (juce::Component& target)> onMenu;

    bool hitTest (int x, int y) override;
    void paint (juce::Graphics&) override;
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

    const bool big;
    juce::String valueText, liveTip, why;
    juce::uint32 ring = 0xffE6E7EA;
    float value = 0.0f, startValue = 0.0f, keyStep = 0.01f, fineStep = 0.002f;
    bool greyed = false, dragging = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackEncoder)
};

} // namespace encore::kit
