// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/RackEncoder.h"

#include "ui/kit/AmpArt.h"
#include "ui/kit/ClickFocus.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/Paint.h"

namespace encore::kit
{

namespace x4 = theme::fx::x4;

namespace
{
    constexpr float greyedAlpha = 0.55f;
    constexpr float dimple = 5.0f, dimpleTop = 0.22f;
}

RackEncoder::RackEncoder (bool isBig) : big (isBig)
{
    clickFocus::allow (*this);   // a click gives it the keys (U2 correction 1)
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    setSize (sideFor (big), sideFor (big));
    ring = big ? x4::colour::ringThreshold : x4::colour::ringLit;
}

RackEncoder::~RackEncoder()
{
    clickFocus::releaseWhileGoing (*this);
}

juce::Rectangle<float> RackEncoder::getEncoderBounds() const noexcept
{
    const auto size = big ? x4::thresholdSize : x4::encoderSize;
    return juce::Rectangle<float> (size, size).withCentre (getLocalBounds().toFloat().getCentre());
}

void RackEncoder::setValue (float proportion, const juce::String& accessibleValue)
{
    proportion = juce::jlimit (0.0f, 1.0f, proportion);

    if (! juce::approximatelyEqual (proportion, value) || accessibleValue != valueText)
    {
        value = proportion;
        valueText = accessibleValue;
        repaint();

        if (auto* handler = getAccessibilityHandler())
            handler->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
    }
}

void RackEncoder::setRingColour (juce::uint32 argb)
{
    ring = argb;
    repaint();
}

void RackEncoder::setKeySteps (float normal, float fine)
{
    keyStep = normal;
    fineStep = fine;
}

void RackEncoder::setGreyed (bool shouldBeGreyed, const juce::String& reason)
{
    if (greyed != shouldBeGreyed || why != reason)
    {
        greyed = shouldBeGreyed;
        why = reason;
        setTooltip (greyed ? why : liveTip);
        repaint();
    }
}

void RackEncoder::setLiveTooltip (const juce::String& tip)
{
    liveTip = tip;

    if (! greyed)
        setTooltip (liveTip);
}

int RackEncoder::numLit() const noexcept
{
    return greyed ? 0 : juce::roundToInt (value * (float) (x4::ringDots - 1)) + 1;
}

bool RackEncoder::hitTest (int x, int y)
{
    const auto e = getEncoderBounds();
    return e.getCentre().getDistanceFrom ({ (float) x, (float) y }) <= e.getWidth() * 0.5f;
}

void RackEncoder::paint (juce::Graphics& g)
{
    const auto e = getEncoderBounds();
    const auto c = e.getCentre();

    // The ring: 15 dots from -135° to +135°, lit up to the value (the board's ring(): i <= round (v * 14)).
    const auto radius = big ? x4::ringRadiusBig * 74.0f / 80.0f : x4::ringRadius;
    const auto dot = big ? x4::ringDotBig * 74.0f / 80.0f : x4::ringDot;
    const auto lit = numLit();

    for (int i = 0; i < x4::ringDots; ++i)
    {
        const auto a = juce::degreesToRadians (-135.0f + x4::ringSweep * (float) i / (float) (x4::ringDots - 1) - 90.0f);
        g.setColour (juce::Colour (i < lit ? ring : x4::colour::ringUnlit));
        g.fillEllipse (juce::Rectangle<float> (2.0f * dot, 2.0f * dot).withCentre ({ c.x + radius * std::cos (a), c.y + radius * std::sin (a) }));
    }

    {
        juce::Graphics::ScopedSaveState save (g);

        if (greyed)
            g.beginTransparencyLayer (greyedAlpha);

        // The encoder (it never turns) with its drop shadow (0 4 px, blur 3, black 55 %), and the dimple.
        const auto art = ampArt::get ("knob_silver.png");
        juce::Path round;
        round.addEllipse (e.reduced (1.0f));
        juce::DropShadow (juce::Colours::black.withAlpha (0.55f), 3, { 0, 4 }).drawForPath (g, round);
        g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        g.setOpacity (1.0f);   // the shadow left its colour's alpha as the opacity images draw with
        g.drawImage (art, e, juce::RectanglePlacement::stretchToFit);

        const auto d = juce::Rectangle<float> (dimple, dimple).withCentre ({ c.x, e.getY() + e.getHeight() * dimpleTop + dimple * 0.5f });
        g.setColour (juce::Colours::white.withAlpha (0.35f));
        g.fillEllipse (d.translated (0.0f, 1.0f));
        g.setColour (juce::Colour (0xff1A1C20));
        g.fillEllipse (d);

        if (greyed)
            g.endTransparencyLayer();
    }

    if (hasKeyboardFocus (false))
    {
        const auto out = big ? 11.0f : 9.0f;   // the outline's offset from the encoder
        theme::paint::focusRingAt (g, e.expanded (out + 1.0f), e.getWidth() * 0.5f + out + 1.0f, 2.0f, true);
    }
}

void RackEncoder::set (float proportion)
{
    proportion = juce::jlimit (0.0f, 1.0f, proportion);

    if (! greyed && onChange != nullptr && ! juce::approximatelyEqual (proportion, value))
        onChange (proportion);
}

void RackEncoder::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        if (onMenu != nullptr && ! greyed)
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

void RackEncoder::mouseDrag (const juce::MouseEvent& e)
{
    if (dragging)
        set (startValue - (float) e.getDistanceFromDragStartY() / theme::fx::tickKnob::dragTravelPx);
}

void RackEncoder::mouseUp (const juce::MouseEvent&)
{
    if (! dragging)
        return;

    dragging = false;

    if (onDragging != nullptr)
        onDragging (false);
}

void RackEncoder::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! greyed && ! e.mods.isPopupMenu() && onReset != nullptr)
        onReset();
}

bool RackEncoder::keyPressed (const juce::KeyPress& key)
{
    const auto step = key.getModifiers().isShiftDown() ? fineStep : keyStep;

    if (key.isKeyCode (juce::KeyPress::upKey) || key.isKeyCode (juce::KeyPress::rightKey))         set (value + step);
    else if (key.isKeyCode (juce::KeyPress::downKey) || key.isKeyCode (juce::KeyPress::leftKey))   set (value - step);
    else if (key.isKeyCode (juce::KeyPress::escapeKey) && clickFocus::holder() == this)            clickFocus::release (*this);
    else return false;

    return true;
}

void RackEncoder::focusGained (FocusChangeType)
{
    clickFocus::arrived (*this);   // only a click gives an encoder the keys
    repaint();
}

void RackEncoder::focusLost (FocusChangeType)
{
    repaint();
}

std::unique_ptr<juce::AccessibilityHandler> RackEncoder::createAccessibilityHandler()
{
    struct Value final : public juce::AccessibilityValueInterface
    {
        explicit Value (RackEncoder& e) : encoder (e) {}
        bool isReadOnly() const override { return encoder.greyed; }
        double getCurrentValue() const override { return encoder.value; }
        void setValue (double v) override { encoder.set ((float) v); }
        juce::String getCurrentValueAsString() const override { return encoder.valueText; }
        void setValueAsString (const juce::String&) override {}
        AccessibleValueRange getRange() const override { return { { 0.0, 1.0 }, (double) encoder.keyStep }; }

        RackEncoder& encoder;
    };

    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider,
                                                         juce::AccessibilityActions{},
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
}

} // namespace encore::kit
