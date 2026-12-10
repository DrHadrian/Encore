// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/RackKey.h"

#include "ui/kit/FxArt.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/Paint.h"

namespace encore::kit
{

namespace x4 = theme::fx::x4;

namespace
{
    constexpr theme::type::Style labelStyle { 8.5f, theme::type::Weight::bold, 0.1f, true };
    constexpr float borderV = 6.0f, borderH = 5.0f, padX = 3.0f, ledGap = 5.0f;
    constexpr float greyedAlpha = 0.4f;
}

RackKey::RackKey (const juce::String& text) : juce::Button (text)
{
    setWantsKeyboardFocus (false);
    setMouseClickGrabsKeyboardFocus (false);
    setLabel (text);
}

void RackKey::setLabel (const juce::String& text)
{
    label = text;
    setTitle (text);
    repaint();
}

void RackKey::setLedColour (juce::uint32 argb)
{
    led = argb;
    repaint();
}

void RackKey::setLit (bool lit)
{
    setToggleState (lit, juce::dontSendNotification);
}

void RackKey::setGreyed (bool shouldBeGreyed, const juce::String& reason)
{
    if (greyed != shouldBeGreyed || why != reason)
    {
        greyed = shouldBeGreyed;
        why = reason;
        setTooltip (greyed ? why : liveTip);
        repaint();
    }
}

void RackKey::setLiveTooltip (const juce::String& tip)
{
    liveTip = tip;

    if (! greyed)
        setTooltip (liveTip);
}

int RackKey::idealWidth() const
{
    const auto text = theme::textWidth (theme::font (labelStyle), theme::paint::caps (labelStyle, label));
    return juce::roundToInt (2.0f * (borderH + padX) + x4::keyLed + ledGap + text);
}

void RackKey::paintCap (juce::Graphics& g, juce::Rectangle<float> r, bool down)
{
    // The 9-slice: 24 / 20 art px corners and edges drawn 6 / 5 px, the middle stretched.
    const auto art = fxArt::get (down ? "x4/rack_key_down.png" : "x4/rack_key_up.png");

    if (! art.isValid())
        return;

    const auto sw = (float) art.getWidth(), sh = (float) art.getHeight();
    const float sx[] { 0.0f, x4::keySliceSide, sw - x4::keySliceSide, sw };
    const float sy[] { 0.0f, x4::keySliceTop, sh - x4::keySliceTop, sh };
    const float dx[] { r.getX(), r.getX() + borderH, r.getRight() - borderH, r.getRight() };
    const float dy[] { r.getY(), r.getY() + borderV, r.getBottom() - borderV, r.getBottom() };

    juce::Graphics::ScopedSaveState save (g);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);

    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col)
        {
            const auto dest = juce::Rectangle<float>::leftTopRightBottom (dx[col], dy[row], dx[col + 1], dy[row + 1]);
            const auto src = juce::Rectangle<float>::leftTopRightBottom (sx[col], sy[row], sx[col + 1], sy[row + 1]);

            if (dest.isEmpty() || src.isEmpty())
                continue;

            g.drawImage (art, dest.getX(), dest.getY(), dest.getWidth(), dest.getHeight(),
                         juce::roundToInt (src.getX()), juce::roundToInt (src.getY()), juce::roundToInt (src.getWidth()), juce::roundToInt (src.getHeight()));
        }
}

void RackKey::paintButton (juce::Graphics& g, bool, bool down)
{
    if (greyed)
        g.beginTransparencyLayer (greyedAlpha);

    const auto r = getLocalBounds().toFloat();
    paintCap (g, r, getToggleState() || (down && ! greyed));

    // The LED and the label, centred together.
    const auto caps = theme::paint::caps (labelStyle, label);
    const auto font = theme::font (labelStyle);
    const auto textW = theme::textWidth (font, caps);
    const auto contentW = x4::keyLed + ledGap + textW;
    const auto x = r.getCentreX() - contentW * 0.5f;
    const auto ledBox = juce::Rectangle<float> (x, r.getCentreY() - x4::keyLed * 0.5f, x4::keyLed, x4::keyLed);

    if (getToggleState())
    {
        // Lit, with its glow (0 0 5 px in its colour).
        juce::Path dot;
        dot.addEllipse (ledBox);
        juce::DropShadow (juce::Colour (led), 5, {}).drawForPath (g, dot);
        g.setColour (juce::Colour (led));
        g.fillEllipse (ledBox);
    }

    theme::paint::text (g, caps, { ledBox.getRight() + ledGap, r.getY(), textW + 4.0f, r.getHeight() }, labelStyle, x4::colour::keyText);

    if (greyed)
        g.endTransparencyLayer();
}

} // namespace encore::kit
