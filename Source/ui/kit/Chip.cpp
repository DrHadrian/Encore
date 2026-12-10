// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/Chip.h"

#include "ui/theme/EncoreFonts.h"
#include "ui/theme/Paint.h"

namespace encore::kit
{

using namespace theme;

namespace
{
    void coloursFor (ChipStyle style, juce::uint32& fill, juce::uint32& ink)
    {
        switch (style)
        {
            case ChipStyle::mute:  fill = colour::chipMuteBg;  ink = colour::chipMuteText;  return;
            case ChipStyle::amber: fill = colour::chipAmberBg; ink = colour::chipAmberText; return;
            case ChipStyle::exp:   fill = colour::chipExpBg;   ink = colour::chipExpText;   return;
            case ChipStyle::off:   fill = colour::chipOffBg;   ink = colour::chipOffText;   return;
            case ChipStyle::green: fill = colour::chipGreenBg; ink = colour::chipGreenText; return;
            case ChipStyle::plain: break;
        }

        fill = colour::chipPlainBg;
        ink = colour::chipPlainText;
    }
}

float chipWidth (const juce::String& text)
{
    const auto shown = paint::caps (type::tagChip, text);
    const auto glyphs = textWidth (font (type::tagChip), shown);
    return juce::jmax ((float) size::tagChipH, std::ceil (glyphs) + 2.0f * (float) size::tagChipPadX);
}

void paintChip (juce::Graphics& g, juce::Rectangle<float> bounds, const juce::String& text, ChipStyle style)
{
    juce::uint32 fill = 0, ink = 0;
    coloursFor (style, fill, ink);

    const auto r = bounds.withSizeKeepingCentre (bounds.getWidth(), juce::jmin (bounds.getHeight(), (float) size::tagChipH));
    g.setColour (paint::c (fill));
    g.fillRoundedRectangle (r, (float) size::tagChipRadius);
    paint::text (g, text, r, type::tagChip, ink, juce::Justification::centred);
}

namespace
{
    constexpr float markPadX = 5.0f, markIcon = 10.0f, markGap = 3.0f;

    /** The board's link icon (24 x 24, stroked 2.6, round caps) in a colour. */
    std::unique_ptr<juce::Drawable> linkIcon (juce::Colour ink)
    {
        const auto hex = "#" + ink.toDisplayString (false);
        return juce::Drawable::createFromSVGString ((
            "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"" + hex
            + "\" stroke-width=\"2.6\" stroke-linecap=\"round\"><path d=\"M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1\"/>"
              "<path d=\"M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1\"/></svg>"));
    }
}

float linkMarkWidth (const juce::String& number)
{
    return markPadX + markIcon + markGap + textWidth (font (type::tagChip), number) + markPadX;
}

void paintLinkMark (juce::Graphics& g, juce::Point<float> at, const juce::String& number, bool amber)
{
    juce::uint32 fill = 0, ink = 0;
    coloursFor (amber ? ChipStyle::amber : ChipStyle::exp, fill, ink);
    const auto r = juce::Rectangle<float> (at.x, at.y, linkMarkWidth (number), (float) size::tagChipH);
    g.setColour (juce::Colour (0xff0A0A0B));
    g.fillRoundedRectangle (r.expanded (1.0f), (float) size::tagChipRadius + 1.0f);
    g.setColour (paint::c (fill));
    g.fillRoundedRectangle (r, (float) size::tagChipRadius);

    const auto icon = juce::Rectangle<float> (r.getX() + markPadX, r.getCentreY() - markIcon * 0.5f, markIcon, markIcon);
    if (const auto drawable = linkIcon (paint::c (ink)))
        drawable->drawWithin (g, icon, juce::RectanglePlacement::centred, 1.0f);
    paint::text (g, number, r.withTrimmedLeft (markPadX + markIcon + markGap), type::tagChip, ink, juce::Justification::centredLeft);
}

Chip::Chip (ChipStyle s) : style (s)
{
    setInterceptsMouseClicks (false, false);
}

void Chip::setText (const juce::String& t)
{
    if (t != text)
    {
        text = t;
        repaint();
    }
}

void Chip::setStyle (ChipStyle s)
{
    if (s != style)
    {
        style = s;
        repaint();
    }
}

int Chip::getIdealWidth() const
{
    return (int) std::ceil (chipWidth (text));
}

void Chip::paint (juce::Graphics& g)
{
    if (text.isNotEmpty())
        paintChip (g, getLocalBounds().toFloat(), text, style);
}

} // namespace encore::kit
