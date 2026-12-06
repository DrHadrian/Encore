// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "ui/kit/MenuHeader.h"

#include "ui/theme/EncoreFonts.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreTheme.h"

namespace encore::kit
{

namespace
{
    constexpr int textIndent = 10, rightPad = 10;   // as the look's items in a menu without check marks
    constexpr int fxUnitsHeight = 22;               // as a section header
    constexpr theme::type::Style familyStyle { 11.0f, theme::type::Weight::semibold };

    juce::Font fontFor (MenuHeader::Kind kind)
    {
        return theme::font (kind == MenuHeader::Kind::fxUnits ? theme::type::paneHeader : familyStyle);
    }

    juce::String shownText (MenuHeader::Kind kind, const juce::String& text)
    {
        return kind == MenuHeader::Kind::fxUnits ? text.toUpperCase() : text;
    }
}

MenuHeader::MenuHeader (Kind k, juce::String t)
    : juce::PopupMenu::CustomComponent (false), kind (k), text (std::move (t))
{
    setInterceptsMouseClicks (false, false);
}

void MenuHeader::addTo (juce::PopupMenu& menu, Kind kind, const juce::String& text)
{
    juce::PopupMenu::Item item;
    item.text = text;   // for screen readers and tests
    item.isEnabled = false;
    item.customComponent = new MenuHeader (kind, text);
    menu.addItem (std::move (item));
}

void MenuHeader::getIdealSize (int& idealWidth, int& idealHeight)
{
    idealWidth = juce::roundToInt (theme::textWidth (fontFor (kind), shownText (kind, text))) + textIndent + rightPad;
    idealHeight = kind == Kind::fxUnits ? fxUnitsHeight : theme::fx::size::menuSubHeaderH;
}

void MenuHeader::paint (juce::Graphics& g)
{
    g.setFont (fontFor (kind));
    g.setColour (juce::Colour (kind == Kind::fxUnits ? theme::fx::colour::menuFxHeader : theme::fx::colour::menuSubHeader));
    g.drawText (shownText (kind, text), getLocalBounds().toFloat().withTrimmedLeft ((float) textIndent),
                juce::Justification::centredLeft, true);
}

} // namespace encore::kit
