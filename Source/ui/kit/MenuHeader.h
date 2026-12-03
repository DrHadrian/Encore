// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore::kit
{

/** The Add block menu's two extra header looks (U1, fx-g7-README §9; target
    fx-add-block-menu), as menu items that can't be picked:
    - `fxUnits`: the "FX UNITS" section header, a step brighter than the
      usual one (theme::fx::colour::menuFxHeader), 22 px;
    - `family`: a family sub-header under it ("Filter & EQ"), 11 px 600,
      not caps, 20 px.
    JUCE draws its own section headers from their text alone, so these are
    custom menu components. For a menu without check marks (text 10 px in).
    Message thread. */
class MenuHeader final : public juce::PopupMenu::CustomComponent
{
public:
    enum class Kind { fxUnits, family };

    MenuHeader (Kind, juce::String text);

    /** Adds one to a menu, disabled (it can't be picked or highlighted). */
    static void addTo (juce::PopupMenu& menu, Kind kind, const juce::String& text);

    void getIdealSize (int& idealWidth, int& idealHeight) override;
    void paint (juce::Graphics&) override;

    Kind getKind() const noexcept { return kind; }
    const juce::String& getText() const noexcept { return text; }

private:
    Kind kind;
    juce::String text;
};

} // namespace encore::kit
