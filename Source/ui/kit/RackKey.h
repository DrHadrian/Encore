// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore::kit
{

/** A rack key (design/RACK-GUIDELINE.md; X4Rack): the shared cap (x4/rack_key_up.png,
    rack_key_down.png while lit or held) as a 9-slice (24 / 20 art px, drawn 6 / 5 px),
    a 6 px LED lit in the function's colour with its glow, the label 8.5 px bold tracked
    0.1 em #E6E7EA, both centred (padding 0 3, gap 5). Lit = the button's toggle state;
    the owner decides what a click does. Mouse only (never by Tab); a screen reader's
    press clicks it. Greyed: 40 %, its tooltip says why; the owner ignores its clicks
    then (onClick checks isGreyed). */
class RackKey final : public juce::Button
{
public:
    explicit RackKey (const juce::String& label = {});

    void setLabel (const juce::String&);
    void setLedColour (juce::uint32 argb);
    void setLit (bool);
    bool isLit() const noexcept { return getToggleState(); }

    void setGreyed (bool greyed, const juce::String& why);
    bool isGreyed() const noexcept { return greyed; }
    void setLiveTooltip (const juce::String&);

    /** Its natural width: the cap's borders and padding, the LED, the gap, the label. */
    int idealWidth() const;

    /** The 9-slice cap (shared with the rack's readouts and tests). */
    static void paintCap (juce::Graphics&, juce::Rectangle<float>, bool down);

    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String label, liveTip, why;
    juce::uint32 led = 0xffFF3B30;
    bool greyed = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (RackKey)
};

} // namespace encore::kit
