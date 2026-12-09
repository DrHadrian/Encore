// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
//
// U2, the gates' UI: the Pedal Gate "S2" and the Studio Gate "X4"
// (docs/design/reference/fx-gates-README.md). Each state is rendered under its
// target's name (fx-s2-*, fx-x4-*, fx-gate-*), for docs/design/tools/ui-compare.py.


#include "ui/kit/FxArt.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreTheme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore::test
{

class GateUiTests final : public juce::UnitTest
{
public:
    GateUiTests() : juce::UnitTest ("Gates UI (U2)", "Encore") {}

    void runTest() override
    {
        beginTest ("The gates' art is built in: the S2 at 4x of its face px, the treadle strips 21 frames, the X4 face 864 x 477 at 2x, the key cap a 9-slice");
        {
            namespace s2 = theme::fx::s2;
            namespace x4 = theme::fx::x4;
            namespace g7 = theme::fx::g7;   // the treadle's frames and size are the G7's

            // design/textures/PEDAL-GATE-LAYERS.md: the files and their CSS sizes (face px).
            const std::pair<const char*, juce::Point<float>> s2Files[] {
                { "s2/pgate_shadow.png", { 224, 274 } },      { "s2/pgate_body.png", { 160, 210 } },       { "s2/pgate_print.png", { 160, 210 } },
                { "s2/pgate_slide_up.png", { 9, 15 } },       { "s2/pgate_slide_down.png", { 9, 15 } },
                { "s2/pgate_led_red_on.png", { 46, 46 } },    { "s2/pgate_led_red_off.png", { 46, 46 } },
                { "s2/pgate_led_amber_on.png", { 46, 46 } },  { "s2/pgate_led_amber_off.png", { 46, 46 } },
                { "s2/pgate_treadle_strip.png", { 160, 84 * g7::treadleFrames } },
                { "s2/pgate_treadle_down_strip.png", { 160, 84 * g7::treadleFrames } },
                { "s2/pgate_treadle_tile.png", { 160, 84 } },
            };
            // design/textures/RACK-LAYERS.md: the face at 2x, the tile and the key caps at 4x.
            const std::tuple<const char*, juce::Point<float>, float> x4Files[] {
                { "x4/x4_face.png", { x4::faceW, x4::faceH }, x4::artScale },
                { "x4/x4_tile.png", { 151, 84 }, 4.0f },
                { "x4/rack_key_up.png", { 40, 24 }, 4.0f },
                { "x4/rack_key_down.png", { 40, 24 }, 4.0f },
            };

            int s2Count = 0, x4Count = 0;

            for (const auto& name : kit::fxArt::names())
            {
                s2Count += name.startsWith ("s2/") ? 1 : 0;
                x4Count += name.startsWith ("x4/") ? 1 : 0;
            }

            expectEquals (s2Count, (int) std::size (s2Files), "every S2 file in the package, nothing else");
            expectEquals (x4Count, (int) std::size (x4Files), "every X4 file in the package, nothing else");

            for (const auto& [path, css] : s2Files)
            {
                const auto image = kit::fxArt::get (path);
                expect (image.isValid(), path);
                expectEquals (image.getWidth(), juce::roundToInt (css.x * s2::artScale), path);
                expectEquals (image.getHeight(), juce::roundToInt (css.y * s2::artScale), path);
            }

            for (const auto& [path, css, scale] : x4Files)
            {
                const auto image = kit::fxArt::get (path);
                expect (image.isValid(), path);
                expectEquals (image.getWidth(), juce::roundToInt (css.x * scale), path);
                expectEquals (image.getHeight(), juce::roundToInt (css.y * scale), path);
            }

            expectEquals (kit::fxArt::get ("x4/x4_face.png").getWidth(), 1728, "864 face px at 2 device px each");

            for (const auto* strip : { "s2/pgate_treadle_strip.png", "s2/pgate_treadle_down_strip.png" })
            {
                for (int k = 0; k < g7::treadleFrames; ++k)
                {
                    const auto f = kit::fxArt::frame (strip, k, g7::treadleFrames);
                    expect (f.getWidth() == juce::roundToInt (s2::faceW * s2::artScale) && f.getHeight() == juce::roundToInt (g7::frameH * s2::artScale),
                            juce::String (strip) + " frame " + juce::String (k));
                }

                expect (! kit::fxArt::frame (strip, g7::treadleFrames, g7::treadleFrames).isValid(), "no frame past the last");
            }

            // The key cap is a 9-slice (RACK-LAYERS.md: 24 / 20 art px): the rounded edges and their
            // shadow lie in the border slices, so the middle row and column stretch with nothing cut.
            for (const auto* cap : { "x4/rack_key_up.png", "x4/rack_key_down.png" })
            {
                const auto image = kit::fxArt::get (cap);
                const auto top = (int) x4::keySliceTop, side = (int) x4::keySliceSide;
                auto inside = true;

                for (int y = top; y < image.getHeight() - top; ++y)
                    for (int x = side; x < image.getWidth() - side; ++x)
                        inside = inside && image.getPixelAt (x, y).getAlpha() == 255;

                expect (image.getWidth() > 2 * side && image.getHeight() > 2 * top && inside, juce::String (cap) + ": opaque inside the slices");
                expect (image.getPixelAt (0, image.getHeight() / 2).getAlpha() < 255, juce::String (cap) + ": its edge in the border slice");
            }
        }

    }
};

static GateUiTests gateUiTests;

} // namespace encore::test
