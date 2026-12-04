// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore::kit::fxArt
{

/** The FX Units' rendered art (docs/design/reference/fx-*-README.md, §2 of
    each), built into the app as one zip resource (Resources/ui/fx/<unit>/,
    packed by CMakeLists.txt as the amp art is). RGBA PNG at 4x of the face's
    px ("g7/geq_body.png").

    Loaded lazily on the message thread and cached by name, as kit::ampArt:
    the first ask decodes, later ones return the same image. Never from the
    audio thread (asserted). */

/** A layer by its path under Resources/ui/fx ("g7/geq_body.png"); a null
    image when there is no such file. */
juce::Image get (const juce::String& path);

/** The same layer as an FX Unit that's off draws it: brightness and
    saturation (theme::fx::colour::offBrightness / offSaturation, the CSS
    filters on unpremultiplied colour), made once and cached. */
juce::Image off (const juce::String& path);

/** Frame k of a strip of `numFrames` frames stacked top to bottom (the
    treadle strips: 21 frames of 160 x 84 face px), from get() or off();
    a null image when out of range. */
juce::Image frame (const juce::String& path, int k, int numFrames, bool isOff = false);

/** The layer (or its off look) halved `level` times, each pixel the mean of
    the four under it (premultiplied), made once and cached: drawn small (the
    chain tile at 0.4 is a tenth of the art), one bilinear step from 4x
    aliases the thin slots and print; a browser's area filter doesn't.
    level 0 = the art itself. */
juce::Image halved (const juce::String& path, int level, bool isOff = false);

/** The level to draw an image `sourceWidth` px wide at `deviceWidth` device
    px: the most halvings that keep it at least as wide. */
int levelFor (int sourceWidth, float deviceWidth) noexcept;

/** Every file built in, sorted ("g7/geq_body.png", ...). */
juce::StringArray names();

/** Drops the decoded images (they load again when asked). */
void clearCache();
int numCached();

} // namespace encore::kit::fxArt
