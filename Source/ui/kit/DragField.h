// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore::kit
{

/** A value field you drag or type in (the X4's key filter "HP Off" / "LP
    5.0 kHz" and the look-ahead time "1.0 ms", board X4Edit): an inset field
    (#141416, border #0C0C0E, radius 4, the inset shadow), 22 px, the text
    12 px in the field colour, left or right aligned, 8 px in.

    The owner keeps the value as a proportion of the travel (0 ... 1) and
    its text. Dragging up or down changes it (250 px for the whole travel);
    a click without a drag opens the text for typing (Enter or a click
    elsewhere commits, Esc cancels) and onTyped gets what was typed. It never
    takes the keys by Tab. Greyed: 45 %, its tooltip says why, nothing
    changes it. Message thread. */
class DragField final : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    DragField();
    ~DragField() override;

    static constexpr int height = 22;

    void setValue (float proportion, const juce::String& text);
    const juce::String& getText() const noexcept { return text; }
    float getValue() const noexcept { return value; }

    /** Drawn before the value ("HP "); typing edits the value only. */
    void setPrefix (const juce::String&);
    void setRightAligned (bool);
    void setAccessibleName (const juce::String& name);   // "Key high-pass"

    void setGreyed (bool greyed, const juce::String& why);
    bool isGreyed() const noexcept { return greyed; }
    void setLiveTooltip (const juce::String&);

    std::function<void (float proportion)> onChange;
    std::function<void (bool dragging)> onDragging;
    std::function<void (const juce::String& typed)> onTyped;

    bool isEditing() const noexcept { return editor != nullptr; }
    juce::TextEditor* getEditor() const noexcept { return editor.get(); }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    std::unique_ptr<juce::AccessibilityHandler> createAccessibilityHandler() override;

    /** Opens the text for typing (a click without a drag does this). */
    void startEditing();

private:
    void finishEditing (bool commit);

    juce::String text, prefix, liveTip, why;
    float value = 0.0f, startValue = 0.0f;
    bool rightAligned = false, greyed = false, dragging = false, moved = false;
    std::unique_ptr<juce::TextEditor> editor;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DragField)
};

} // namespace encore::kit
