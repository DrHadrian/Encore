// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
//
// U1, the Pedal EQ "G7"'s UI (docs/design/reference/fx-g7-README.md). Each
// state is rendered under its target's name (fx-g7-*), for
// docs/design/tools/ui-compare.py.

#include "engine/blocks/PedalEqBlock.h"
#include "ui/kit/FxArt.h"
#include "ui/theme/EncoreFxTheme.h"

#include "TestSignals.h"
#include "UiSnapshot.h"

namespace encore::test
{

class PedalEqUiTests final : public juce::UnitTest
{
public:
    PedalEqUiTests() : juce::UnitTest ("Pedal EQ UI (U1)", "Encore") {}

    void runTest() override
    {
        beginTest ("The G7's art is built in: every file at 4x of its CSS size, the treadle strips 21 frames");
        {
            namespace g7 = theme::fx::g7;

            // README §2: the files, their CSS sizes (face px).
            const std::pair<const char*, juce::Point<float>> files[] {
                { "g7/geq_shadow.png", { 224, 274 } },     { "g7/geq_body.png", { 160, 210 } },     { "g7/geq_print.png", { 160, 210 } },
                { "g7/geq_slide_up.png", { 9, 15 } },      { "g7/geq_slide_mid.png", { 9, 15 } },   { "g7/geq_slide_down.png", { 9, 15 } },
                { "g7/geq_cap_white.png", { 19, 16 } },    { "g7/geq_cap_amber.png", { 19, 16 } },  { "g7/geq_cap_blue.png", { 19, 16 } },
                { "g7/geq_led_red_on.png", { 46, 46 } },   { "g7/geq_led_red_off.png", { 46, 46 } },
                { "g7/geq_led_amber_on.png", { 36, 36 } }, { "g7/geq_led_amber_off.png", { 36, 36 } },
                { "g7/geq_treadle_strip.png", { 160, 84 * g7::treadleFrames } },
                { "g7/geq_treadle_down_strip.png", { 160, 84 * g7::treadleFrames } },
                { "g7/geq_treadle_tile.png", { 160, 84 } },
            };

            expectEquals (kit::fxArt::names().size(), (int) std::size (files), "every file in the package, nothing else");

            for (const auto& [path, css] : files)
            {
                const auto image = kit::fxArt::get (path);
                expect (image.isValid(), path);
                expectEquals (image.getWidth(), juce::roundToInt (css.x * g7::artScale), path);
                expectEquals (image.getHeight(), juce::roundToInt (css.y * g7::artScale), path);
            }

            for (const auto* strip : { "g7/geq_treadle_strip.png", "g7/geq_treadle_down_strip.png" })
            {
                for (int k = 0; k < g7::treadleFrames; ++k)
                {
                    const auto f = kit::fxArt::frame (strip, k, g7::treadleFrames);
                    expect (f.getWidth() == juce::roundToInt (g7::faceW * g7::artScale)
                                && f.getHeight() == juce::roundToInt (g7::frameH * g7::artScale),
                            juce::String (strip) + " frame " + juce::String (k));
                }

                expect (! kit::fxArt::frame (strip, g7::treadleFrames, g7::treadleFrames).isValid(), "no frame past the last");
            }

            expect (! kit::fxArt::get ("g7/no-such-file.png").isValid());

            // Off: dimmer and greyer, alpha kept.
            const auto on = kit::fxArt::get ("g7/geq_body.png");
            const auto off = kit::fxArt::off ("g7/geq_body.png");
            expect (off.isValid() && off.getBounds() == on.getBounds());
            const auto centre = on.getBounds().getCentre();
            const auto a = on.getPixelAt (centre.x, centre.y), b = off.getPixelAt (centre.x, centre.y);
            expect (b.getBrightness() < a.getBrightness() * 0.7f, "off is darker");
            expectEquals (b.getAlpha(), a.getAlpha());
        }

        beginTest ("Nothing of the art loads while the G7 plays (the audio thread never asks)");
        {
            kit::fxArt::clearCache();
            const auto before = kit::fxArt::numCached();
            PedalEqBlock eq;
            eq.prepare (test::spec);
            auto buffer = test::sine (1000.0, 0.5f, 4096);

            for (int i = 0; i + 64 <= (int) buffer.size(); i += 64)
            {
                float* ch[] = { buffer.data() + i };
                eq.process (ch, 1, 64, {});
            }

            expectEquals (kit::fxArt::numCached(), before);
        }
    }
};

static PedalEqUiTests pedalEqUiTests;

} // namespace encore::test
