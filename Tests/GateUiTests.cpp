// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
//
// U2, the gates' UI: the Pedal Gate "S2" and the Studio Gate "X4"
// (docs/design/reference/fx-gates-README.md). Each state is rendered under its
// target's name (fx-s2-*, fx-x4-*, fx-gate-*), for docs/design/tools/ui-compare.py.

#include "AllocationCounter.h"

#include "app/AppSettings.h"
#include "engine/blocks/PedalGateBlock.h"
#include "engine/core/Realtime.h"
#include "ui/GateFeed.h"
#include "platform/SystemTuning.h"
#include "session/BlockNames.h"
#include "session/PatchBuilder.h"
#include "session/PreShowCheck.h"
#include "ui/AudioSettingsView.h"
#include "ui/ChainStrip.h"
#include "ui/kit/FxArt.h"
#include "ui/kit/MenuHeader.h"
#include "ui/kit/StatusBar.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreTheme.h"

#include <juce_gui_basics/juce_gui_basics.h>

namespace encore::test
{

namespace
{
    BlockModel block (juce::String id, juce::String type)
    {
        BlockModel b;
        b.id = std::move (id);
        b.type = std::move (type);
        return b;
    }

    /** The Add block menu as rows of text ("[header]", "[[FX Units]]", "<family>", "item | model"). */
    juce::StringArray rowsOf (const juce::PopupMenu& menu)
    {
        juce::StringArray rows;

        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        {
            const auto& item = it.getItem();

            if (item.isSeparator)
                rows.add ("---");
            else if (item.isSectionHeader)
                rows.add ("[" + item.text + "]");
            else if (auto* header = dynamic_cast<kit::MenuHeader*> (item.customComponent.get()))
                rows.add ((header->getKind() == kit::MenuHeader::Kind::fxUnits ? "[[" : "<") + item.text
                          + (header->getKind() == kit::MenuHeader::Kind::fxUnits ? "]]" : ">"));
            else
                rows.add (item.text + (item.shortcutKeyDescription.isNotEmpty() ? " | " + item.shortcutKeyDescription : juce::String())
                          + (item.isEnabled ? juce::String() : juce::String (" (disabled)")));
        }

        return rows;
    }
}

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

        beginTest ("Blocks named by type (decision 40): numbered in chain order only when the type repeats; earlier means feeding");
        {
            PatchModel patch;
            auto& main = patch.mainLane().blocks;
            main = { block ("g1", "pedalGate"), block ("amp", "nam"), block ("g2", "pedalGate"), block ("cab", "cab"), block ("x", "studioGate") };
            auto od = block ("od", "plugin");
            od.plugin.name = "Overdrive";
            main.insert (main.begin(), od);

            const auto names = blockNames::forPatch (patch);
            expectEquals (names.at ("od"), juce::String ("Overdrive"));
            expectEquals (names.at ("g1"), juce::String ("Pedal Gate 1"));
            expectEquals (names.at ("amp"), juce::String ("Amp"));
            expectEquals (names.at ("g2"), juce::String ("Pedal Gate 2"));
            expectEquals (names.at ("cab"), juce::String ("Cab"), "one of its type: no number");
            expectEquals (names.at ("x"), juce::String ("Studio Gate"));
            expectEquals (blockNames::nameOf (patch, "nope"), juce::String());
            expect (blockNames::isEarlier (patch, 1, 3) && ! blockNames::isEarlier (patch, 3, 1) && ! blockNames::isEarlier (patch, 2, 2));

            // Split paths: path A, then path B, are numbered in signal order; B doesn't count A as earlier.
            PatchModel split;
            split.lanes.resize (2);
            split.lanes[0].blocks = { block ("in", "pedalGate"), block ("s", splitBlockType), block ("a", "pedalGate"),
                                      block ("m", mergeBlockType), block ("out", "pedalGate") };
            split.lanes[1].blocks = { block ("b", "pedalGate") };
            const auto order = blockNames::chainOrder (split);
            expect (order == std::vector<int> { 0, 1, 2, 5, 3, 4 }, "before the split, path A, path B, then the merge");
            const auto n = blockNames::forPatch (split);
            expectEquals (n.at ("in") + ", " + n.at ("a") + ", " + n.at ("b") + ", " + n.at ("out"),
                          juce::String ("Pedal Gate 1, Pedal Gate 2, Pedal Gate 3, Pedal Gate 4"));
            expect (blockNames::isEarlier (split, 0, 5), "before the split feeds path B");
            expect (! blockNames::isEarlier (split, 2, 5), "path A doesn't feed path B");
            expect (blockNames::isEarlier (split, 5, 4) && blockNames::isEarlier (split, 2, 4), "both paths feed what's after the merge");
        }

        beginTest ("The Add block menu at U2 (fx-add-block-menu-u2): Dynamics with the Pedal Gate, the Studio Gate and the Gate pair");
        {
            // The types as U2 leaves them: the gates visible, the Noise gate gone (decision 41); the Studio EQ still hidden.
            std::vector<BlockType> atU2;

            for (auto t : getBlockTypes())
                if (t.id == "pedalGate" || t.id == "studioGate")
                    atU2.push_back ((t.hidden = false, t));
                else if (! t.hidden && t.id != "gate")
                    atU2.push_back (t);

            juce::PopupMenu menu;
            ChainStrip::addBlockTypes (menu, atU2, nullptr, ChainStrip::GatePair { true, {} });
            expectEquals (rowsOf (menu).joinIntoString (", "),
                          "[Amp & cab], Amp (NAM), Cab (IR), ---, EQ, Delay, ---, [[FX Units]], <Dynamics>, Pedal Gate | S2, Studio Gate | X4, "
                              + ChainStrip::gatePairText() + ", <Filter & EQ>, Pedal EQ | G7");

            juce::PopupMenu noAmp;
            ChainStrip::addBlockTypes (noAmp, atU2, nullptr, ChainStrip::GatePair { false, {} });
            expect (rowsOf (noAmp).contains (ChainStrip::gatePairText() + " (disabled)"), "no amp: the pair has nothing to go around");
        }

        beginTest ("The latency limit for blocks: per computer (10 ms until changed), in Settings > Audio, amber in the status bar and the pre-show check");
        {
            const auto folder = juce::File::createTempFile ("encore-limit");
            {
                AppSettings settings (folder);
                expectEquals (settings.getBlockLatencyLimitMs(), 10.0, "the default (Adrian, 9 Dec)");
                settings.setBlockLatencyLimitMs (8.0);
                settings.save();
            }
            {
                AppSettings settings (folder);
                expectEquals (settings.getBlockLatencyLimitMs(), 8.0, "kept on this computer");
                settings.setBlockLatencyLimitMs (500.0);
                expectEquals (settings.getBlockLatencyLimitMs(), AppSettings::maxBlockLatencyLimitMs, "within its range");
            }
            folder.deleteRecursively();

            // Settings > Audio: the popup shows the limit and sets it.
            juce::AudioDeviceManager dm;
            double limit = AppSettings::defaultBlockLatencyLimitMs;
            AudioSettingsView view (dm, {}, nullptr, [&limit] { return limit; }, [&limit] (double ms) { limit = ms; });
            view.setSize (1000, view.getIdealHeight());
            juce::ComboBox* popup = nullptr;

            for (auto* c : view.getChildren())
                if (auto* box = dynamic_cast<juce::ComboBox*> (c); box != nullptr && box->getTitle() == "Latency limit for blocks")
                    popup = box;

            expect (popup != nullptr && popup->isVisible() && popup->getText() == "10 ms", "Latency limit for blocks: 10 ms");

            if (popup != nullptr)
            {
                expect (popup->getTooltip().startsWith ("Blocks that add more latency than this are shown amber"));

                for (int i = 0; i < popup->getNumItems(); ++i)
                    if (popup->getItemText (i) == "5 ms")
                        popup->setSelectedId (popup->getItemId (i), juce::sendNotificationSync);

                expectEquals (limit, 5.0);
            }

            // The status bar's value turns amber.
            kit::StatusBar bar;
            bar.setItems ({ { "9.4 ms", "Round trip", 0, 0, true } });
            bar.setSize (bar.getIdealWidth(), kit::StatusBar::heightFor (false));
            const auto image = bar.createComponentSnapshot (bar.getLocalBounds(), false, 1.0f);
            int amberish = 0;

            for (int y = image.getHeight() / 2; y < image.getHeight(); ++y)
                for (int x = 0; x < image.getWidth(); ++x)
                    if (const auto p = image.getPixelAt (x, y); p.getRed() > 200 && p.getGreen() > 140 && p.getBlue() < 120)
                        ++amberish;

            expect (amberish > 10, "the round trip in amber");

            // The pre-show check: a patch whose blocks add more than the limit warns, and points at Settings > Audio.
            PreShowFacts facts;
            facts.deviceOpen = facts.callbacksRunning = true;
            facts.deviceType = "ASIO";
            facts.bufferSize = 64;
            facts.sampleRate = 48000.0;
            facts.blockLatencyLimitMs = 10.0;
            facts.patchBlockLatencyMs = { { "Crunch", 12.0 }, { "Clean", 5.0 } };   // Linear Medium; the most look-ahead
            int warned = 0;

            for (const auto& r : runPreShowChecks (facts))
                if (r.title.contains ("its blocks add"))
                {
                    ++warned;
                    expect (r.title.startsWith (juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x9c")) + "Crunch"), r.title);
                    expect (r.status == PreShowCheckResult::Status::warning && r.fix == PreShowCheckResult::Fix::audioSettings);
                }

            expectEquals (warned, 1, "only the patch over the limit");
        }

        beginTest ("One feed per gate: two views draw the same frames, nothing is popped while no view shows, no allocation after the ring");
        {
            PedalGateBlock s2;
            s2.prepare ({ 48000.0, 64 });
            s2.reset();
            std::vector<float> buffer (64);
            auto level = -60.0f;
            const auto play = [&] (int blocks)
            {
                for (int b = 0; b < blocks; ++b)
                {
                    for (int i = 0; i < 64; ++i)
                        buffer[(size_t) i] = juce::Decibels::decibelsToGain (level) * (i % 2 == 0 ? 1.0f : -1.0f);

                    level = juce::jmin (-6.0f, level + 0.1f);
                    float* ch[] = { buffer.data() };
                    s2.process (ch, 1, 64, {});
                }
            };

            expectEquals (GateFeed::numFeeds(), 0);
            expect (! s2.isDisplayActive());

            {
                const GateFeed::Viewer stage (s2), tile (s2);
                expect (&stage.feed() == &tile.feed(), "one feed for both views");
                expect (s2.isDisplayActive(), "active while a view shows it");
                expectEquals (GateFeed::numFeeds(), 1);

                play (75 * 4);   // 400 ms: 80 frames
                const auto before = realtimeAllocationCount();
                {
                    const rt::ScopedRealtimeSection counted;   // counts the pump's allocations (none: the ring exists)
                    GateFeed::pumpAll();
                }
                expectEquals (realtimeAllocationCount() - before, 0);
                expectEquals (stage.feed().size(), 80);

                // Over 4 s the ring keeps the newest 800, oldest first.
                const auto generation = stage.feed().getGeneration();
                for (int second = 0; second < 5; ++second)   // 5 s, pumped as the timer would (the engine's FIFO holds 2.5 s)
                {
                    play (75 * 10);
                    GateFeed::pumpAll();
                }
                expect (stage.feed().getGeneration() != generation, "new frames: views repaint");
                expectEquals (tile.feed().size(), GateFeed::ringFrames);
                auto rising = true;

                for (int i = 1; i < tile.feed().size(); ++i)
                    rising = rising && tile.feed().at (i).inputDb >= tile.feed().at (i - 1).inputDb - 0.01f;

                expect (rising, "oldest first, in order");
                expectWithinAbsoluteError (tile.feed().newest().inputDb, -6.0f, 0.2f, "the newest frame last");
            }

            expectEquals (GateFeed::numFeeds(), 0, "no view: the feed goes");
            expect (! s2.isDisplayActive(), "and the engine stops pushing");
            play (75);
            GateBlock::DisplayFrame frame;
            expect (! s2.popDisplayFrame (frame), "nothing waiting, nothing popped");
        }
    }
};

static GateUiTests gateUiTests;

} // namespace encore::test
