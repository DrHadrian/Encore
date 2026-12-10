// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/DragField.h"

#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/Paint.h"

namespace encore::kit
{

using namespace theme;

namespace
{
    constexpr type::Style fieldStyle { 12.0f, type::Weight::regular, 0.0f, false, true };
    constexpr float greyedAlpha = 0.45f;   // the board's 0.45 on the key filter and look-ahead time
    constexpr float dragThresholdPx = 3.0f;
}

DragField::DragField()
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

DragField::~DragField() = default;

void DragField::setValue (float proportion, const juce::String& newText)
{
    proportion = juce::jlimit (0.0f, 1.0f, proportion);

    if (! juce::approximatelyEqual (proportion, value) || newText != text)
    {
        value = proportion;
        text = newText;
        repaint();

        if (auto* handler = getAccessibilityHandler())
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
    }
}

void DragField::setPrefix (const juce::String& p)
{
    prefix = p;
    repaint();
}

void DragField::setRightAligned (bool r)
{
    rightAligned = r;
    repaint();
}

void DragField::setAccessibleName (const juce::String& name)
{
    setTitle (name);
}

void DragField::setGreyed (bool shouldBeGreyed, const juce::String& reason)
{
    if (greyed != shouldBeGreyed || why != reason)
    {
        greyed = shouldBeGreyed;
        why = reason;
        setTooltip (greyed ? why : liveTip);

        if (greyed && editor != nullptr)
            finishEditing (false);

        repaint();
    }
}

void DragField::setLiveTooltip (const juce::String& tip)
{
    liveTip = tip;

    if (! greyed)
        setTooltip (liveTip);
}

void DragField::paint (juce::Graphics& g)
{
    if (greyed)
        g.beginTransparencyLayer (greyedAlpha);

    const auto r = getLocalBounds().toFloat();
    paint::inset (g, r, colour::fieldFill, colour::fieldBorder, 4.0f);

    // The value never ellipsised: right aligned it may reach into the left padding (the board's "1.0 ms").
    if (editor == nullptr)
    {
        g.setFont (font (fieldStyle));
        g.setColour (paint::c (colour::fieldText));
        g.drawText (prefix + text, rightAligned ? r.withTrimmedRight ((float) size::fieldPadX).withTrimmedLeft (2.0f) : r.withTrimmedLeft ((float) size::fieldPadX),
                    rightAligned ? juce::Justification::centredRight : juce::Justification::centredLeft, false);
    }

    if (greyed)
        g.endTransparencyLayer();
}

void DragField::resized()
{
    if (editor != nullptr)
        editor->setBounds (getLocalBounds().reduced (1));
}

void DragField::mouseDown (const juce::MouseEvent&)
{
    if (greyed || editor != nullptr)
        return;

    dragging = true;
    moved = false;
    startValue = value;
}

void DragField::mouseDrag (const juce::MouseEvent& e)
{
    if (! dragging)
        return;

    if (! moved && std::abs (e.getDistanceFromDragStartY()) < dragThresholdPx)
        return;

    if (! moved)
    {
        moved = true;

        if (onDragging != nullptr)
            onDragging (true);
    }

    const auto proportion = juce::jlimit (0.0f, 1.0f, startValue - (float) e.getDistanceFromDragStartY() / fx::tickKnob::dragTravelPx);

    if (onChange != nullptr && ! juce::approximatelyEqual (proportion, value))
        onChange (proportion);
}

void DragField::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
        return;

    dragging = false;

    if (moved)
    {
        if (onDragging != nullptr)
            onDragging (false);
    }
    else
    {
        startEditing();   // a click: type the value
    }
}

void DragField::startEditing()
{
    if (greyed || editor != nullptr)
        return;

    editor = std::make_unique<juce::TextEditor>();
    auto& e = *editor;
    e.setFont (font (fieldStyle));
    e.setJustification (rightAligned ? juce::Justification::centredRight : juce::Justification::centredLeft);
    e.setIndents (size::fieldPadX - 1, 0);
    e.setText (text, false);   // the value only, without the prefix
    e.onReturnKey = [this] { finishEditing (true); };
    e.onEscapeKey = [this] { finishEditing (false); };
    e.onFocusLost = [this] { finishEditing (true); };
    addAndMakeVisible (e);
    resized();
    e.selectAll();
    e.grabKeyboardFocus();
    repaint();
}

void DragField::finishEditing (bool commit)
{
    if (editor == nullptr)
        return;

    const auto typed = editor->getText().trim();
    // Destroyed after this call: a focus change while it goes must not come back here.
    auto gone = std::move (editor);
    gone->onFocusLost = nullptr;
    gone->onReturnKey = nullptr;
    gone->onEscapeKey = nullptr;
    repaint();

    if (commit && typed.isNotEmpty() && onTyped != nullptr)
        onTyped (typed);

    juce::MessageManager::callAsync ([owned = std::shared_ptr<juce::TextEditor> (std::move (gone))] {});
}

std::unique_ptr<juce::AccessibilityHandler> DragField::createAccessibilityHandler()
{
    struct Value final : public juce::AccessibilityValueInterface
    {
        explicit Value (DragField& f) : field (f) {}
        bool isReadOnly() const override { return field.greyed; }
        double getCurrentValue() const override { return field.value; }

        void setValue (double v) override
        {
            if (! field.greyed && field.onChange != nullptr)
                field.onChange (juce::jlimit (0.0f, 1.0f, (float) v));
        }

        juce::String getCurrentValueAsString() const override { return field.prefix + field.text; }

        void setValueAsString (const juce::String& s) override
        {
            if (! field.greyed && field.onTyped != nullptr)
                field.onTyped (s);
        }

        AccessibleValueRange getRange() const override { return { { 0.0, 1.0 }, 0.01 }; }

        DragField& field;
    };

    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider,
                                                         juce::AccessibilityActions{},
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
}

} // namespace encore::kit
