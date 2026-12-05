// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Controls that take the keyboard from a click: the one exception to
    decision 0025 (keyboard focus belongs to the show). Adrian, 5 Dec: a click
    on a G7 fader or curve point selects it, and the arrows nudge it, until
    Esc or a click anywhere else hands the keys back to the show (the nearest
    ancestor that wants them: the main window). Space is never taken.
    Message thread only. */
namespace encore::kit::clickFocus
{

/** Marks a control as one of these (keepKeysForTheShow leaves it alone). */
void allow (juce::Component&);
bool isAllowed (const juce::Component&) noexcept;

/** On its mouse down: it takes the keyboard. */
void take (juce::Component&);

/** Esc, or a click elsewhere: the keys go back to the show. */
void release (juce::Component&);

/** The control holding the keys from a click, or null (tests). */
juce::Component* holder() noexcept;

} // namespace encore::kit::clickFocus
