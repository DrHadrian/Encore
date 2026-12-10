// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/TickKnob.h"

#include "ui/kit/ClickFocus.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/Paint.h"

namespace encore::kit
{

namespace look = theme::fx::tickKnob;

namespace
{
    constexpr theme::type::Style labelStyle { 9.5f, theme::type::Weight::extraBold, 0.12f, true };
    constexpr theme::type::Style valueStyle { 11.0f, theme::type::Weight::regular, 0.0f, false, true };

    juce::Colour c (juce::uint32 argb, float alpha) { return juce::Colour (argb).withMultipliedAlpha (alpha); }
}

TickKnob::TickKnob()
{
    clickFocus::allow (*this);   // a click gives it the keys (U2 correction 1)
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

TickKnob::~TickKnob()
{
    clickFocus::releaseWhileGoing (*this);
}

void TickKnob::setLabel (const juce::String& name, const juce::String& accessibleName)
{
    labelCaps = theme::paint::caps (labelStyle, name);
    setTitle (accessibleName);
    repaint();
}

void TickKnob::setValue (float proportion, const juce::String& text)
{
    proportion = juce::jlimit (0.0f, 1.0f, proportion);

    if (! juce::approximatelyEqual (proportion, value) || text != valueText)
    {
        value = proportion;
        valueText = text;
        repaint();

        if (auto* handler = getAccessibilityHandler())
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
    }
}

void TickKnob::setKeySteps (float normal, float fine)
{
    keyStep = normal;
    fineStep = fine;
}

void TickKnob::setGreyed (bool shouldBeGreyed, const juce::String& reason)
{
    if (greyed != shouldBeGreyed || why != reason)
    {
        greyed = shouldBeGreyed;
        why = reason;
        setTooltip (greyed ? why : liveTip);

        if (greyed && dragging)
        {
            dragging = false;

            if (onDragging != nullptr)
                onDragging (false);
        }

        repaint();
    }
}

void TickKnob::setOnPedal (bool shouldBeOnPedal)
{
    if (onPedal != shouldBeOnPedal)
    {
        onPedal = shouldBeOnPedal;
        setDescription (onPedal ? "on an expression pedal" : juce::String());
        repaint();
    }
}

void TickKnob::setLiveTooltip (const juce::String& tip)
{
    liveTip = tip;

    if (! greyed)
        setTooltip (liveTip);
}

juce::Rectangle<float> TickKnob::getKnobBounds() const noexcept
{
    return { (float) (columnW - knobSize) * 0.5f, (float) knobTop, (float) knobSize, (float) knobSize };
}

bool TickKnob::hitTest (int x, int y)
{
    // The knob's circle (its column carries the tooltip in the board, but only the knob turns).
    const auto knob = getKnobBounds();
    return knob.getCentre().getDistanceFrom ({ (float) x, (float) y }) <= knob.getWidth() * 0.5f;
}

void TickKnob::paint (juce::Graphics& g)
{
    const auto alpha = greyed ? look::greyedAlpha : 1.0f;
    const auto knob = getKnobBounds();
    const auto centre = knob.getCentre();

    if (hovered && ! greyed)
    {
        g.setColour (juce::Colour (look::colour::hover));
        g.fillEllipse (knob);
    }

    // The ticks (viewBox 64 scaled to the knob): 11 over 270°, the ends and the top heavier.
    const auto unit = knob.getWidth() / look::tickBox;
    g.setColour (c (look::colour::tick, alpha));

    for (int i = 0; i <= 10; ++i)
    {
        const auto angle = juce::degreesToRadians (-135.0f + 27.0f * (float) i);
        const juce::Point<float> dir (std::sin (angle), -std::cos (angle));
        const auto heavy = i == 0 || i == 5 || i == 10;
        g.drawLine ({ centre + dir * (look::tickInner * unit), centre + dir * (look::tickOuter * unit) }, (heavy ? 1.6f : 1.0f) * unit);
    }

    // The cap, turned as a whole: its gradient, ring and drop shadow turn with it (the board's CSS).
    {
        juce::Graphics::ScopedSaveState save (g);
        g.addTransform (juce::AffineTransform::rotation (juce::degreesToRadians (getAngle()), centre.x, centre.y));

        const auto cap = juce::Rectangle<float> (look::cap, look::cap).withCentre (centre);
        juce::Path round;
        round.addEllipse (cap);

        juce::DropShadow (c (look::colour::capShadow, alpha), 3, { 0, 2 }).drawForPath (g, round);
        g.setColour (c (look::colour::capRing, alpha));
        g.fillEllipse (cap.expanded (1.0f));

        const juce::Point<float> light (cap.getX() + cap.getWidth() * 0.4f, cap.getY() + cap.getHeight() * 0.3f);
        const auto reach = light.getDistanceFrom (cap.getBottomRight());
        juce::ColourGradient grad (c (look::colour::capLight, alpha), light, c (look::colour::capDark, alpha), light.translated (reach, 0.0f), true);
        g.setGradientFill (grad);
        g.fillEllipse (cap);

        g.setColour (c (onPedal ? theme::fx::s2::pointerExp : look::colour::pointer, alpha));
        g.fillRoundedRectangle ({ centre.x - look::pointerW * 0.5f, cap.getY() + look::pointerTop, look::pointerW, look::pointerH }, 1.0f);
    }

    if (hasKeyboardFocus (false))
        theme::paint::focusRingAt (g, knob.expanded (2.0f), knobSize * 0.5f + 2.0f, 2.0f, true);

    // The name and the value.
    auto y = knob.getBottom() + 2.0f;
    theme::paint::text (g, labelCaps, { 0.0f, y, (float) columnW, 11.0f }, labelStyle,
                        c (look::colour::label, alpha).getARGB(), juce::Justification::centred);
    y += 13.0f;
    theme::paint::text (g, valueText, { -4.0f, y, (float) columnW + 8.0f, 14.0f }, valueStyle,
                        c (look::colour::value, alpha).getARGB(), juce::Justification::centred);
}

void TickKnob::set (float proportion)
{
    proportion = juce::jlimit (0.0f, 1.0f, proportion);

    if (! greyed && onChange != nullptr && ! juce::approximatelyEqual (proportion, value))
        onChange (proportion);
}

void TickKnob::mouseEnter (const juce::MouseEvent&)
{
    hovered = true;
    repaint();
}

void TickKnob::mouseExit (const juce::MouseEvent&)
{
    hovered = false;
    repaint();
}

void TickKnob::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (onMenu != nullptr)
            onMenu (*this);

        return;
    }

    if (greyed)
        return;

    clickFocus::take (*this);
    dragging = true;
    startValue = value;

    if (onDragging != nullptr)
        onDragging (true);
}

void TickKnob::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging)
        set (startValue - (float) e.getDistanceFromDragStartY() / look::dragTravelPx);
}

void TickKnob::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
        return;

    dragging = false;

    if (onDragging != nullptr)
        onDragging (false);
}

void TickKnob::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! greyed && ! e.mods.isPopupMenu() && onReset != nullptr)
        onReset();
}

bool TickKnob::keyPressed (const juce::KeyPress& key)
{
    const auto step = key.getModifiers().isShiftDown() ? fineStep : keyStep;

    if (key.isKeyCode (juce::KeyPress::upKey) || key.isKeyCode (juce::KeyPress::rightKey))         set (value + step);
    else if (key.isKeyCode (juce::KeyPress::downKey) || key.isKeyCode (juce::KeyPress::leftKey))   set (value - step);
    else if (key.isKeyCode (juce::KeyPress::escapeKey) && clickFocus::holder() == this)            clickFocus::release (*this);
    else return false;

    return true;
}

void TickKnob::focusGained (FocusChangeType)
{
    clickFocus::arrived (*this);   // only a click gives a knob the keys
    repaint();
}

void TickKnob::focusLost (FocusChangeType)
{
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> TickKnob::createAccessibilityHandler()
{
    struct Value final : public juce::AccessibilityValueInterface
    {
        explicit Value (TickKnob& k) : knob (k) {}
        bool isReadOnly() const override { return knob.greyed; }
        double getCurrentValue() const override { return knob.value; }
        void setValue (double v) override { knob.set ((float) v); }
        juce::String getCurrentValueAsString() const override { return knob.valueText; }
        void setValueAsString (const juce::String&) override {}
        AccessibleValueRange getRange() const override { return { { 0.0, 1.0 }, (double) knob.keyStep }; }

        TickKnob& knob;
    };

    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider,
                                                         juce::AccessibilityActions{},
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
}

} // namespace encore::kit
