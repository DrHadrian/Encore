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
#include "ui/GateDisplay.h"
#include "ui/GateFeed.h"
#include "platform/SystemTuning.h"
#include "session/BlockNames.h"
#include "session/PatchBuilder.h"
#include "session/PreShowCheck.h"
#include "ui/AudioSettingsView.h"
#include "ui/ChainStrip.h"
#include "ui/kit/ClickFocus.h"
#include "ui/kit/FxArt.h"
#include "ui/kit/PedalGateFace.h"
#include "ui/kit/MenuHeader.h"
#include "ui/kit/StatusBar.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/EncoreTheme.h"

#include "UiSnapshot.h"
#include "ui/theme/FocusRings.h"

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

    juce::Image targetImage (const juce::String& name)
    {
        return juce::ImageFileFormat::loadFrom (juce::File (ENCORE_SOURCE_ROOT "/docs/design/reference/target").getChildFile (name + ".png"));
    }

    /** The mean difference (0-255 per channel) between a target's area and a drawing laid over it at drawnOrigin. */
    double meanDifference (const juce::Image& target, juce::Rectangle<int> area, const juce::Image& drawn, juce::Point<int> drawnOrigin)
    {
        juce::Image over (juce::Image::ARGB, area.getWidth(), area.getHeight(), true);
        {
            juce::Graphics g (over);
            g.drawImageAt (target.getClippedImage (area), 0, 0);
            g.drawImageAt (drawn, -drawnOrigin.x, -drawnOrigin.y);
        }

        double sum = 0.0;

        for (int y = 0; y < area.getHeight(); ++y)
            for (int x = 0; x < area.getWidth(); ++x)
            {
                const auto a = over.getPixelAt (x, y), b = target.getPixelAt (area.getX() + x, area.getY() + y);
                sum += std::abs ((int) a.getRed() - (int) b.getRed()) + std::abs ((int) a.getGreen() - (int) b.getGreen())
                     + std::abs ((int) a.getBlue() - (int) b.getBlue());
            }

        return sum / (3.0 * area.getWidth() * area.getHeight());
    }

    /** The boards' recorded playing (S2Edit / X4Edit gSim, gRun): 4 s in 160 steps of 25 ms,
        palm-mute chugs, a fast run, a held chord, over a noise floor. */
    struct BoardSim
    {
        static std::function<double()> rand (juce::uint32 seed)
        {
            return [s = seed]() mutable { s = s * 1664525u + 1013904223u; return (double) s / 4294967296.0; };
        }

        static std::vector<double> levels (int n, juce::uint32 seed, double floor, double lift)
        {
            static const double events[][3] { { 6, -16, 3.2 }, { 14, -17, 3.4 }, { 22, -15, 3.0 }, { 30, -18, 3.6 }, { 44, -14, 1.6 },
                                               { 70, -20, 5.5 }, { 74, -21, 5.5 }, { 78, -20, 5.5 }, { 82, -19, 5.5 }, { 100, -12, 0.55 } };
            auto r = rand (seed);
            std::vector<double> lv;

            for (int i = 0; i < n; ++i)
            {
                const auto noise = floor + (r() - 0.5) * 4.0;
                auto sig = -140.0;

                for (const auto& e : events)
                    if (i >= e[0])
                        sig = std::max (sig, e[1] + lift - (i - e[0]) * e[2]);

                lv.push_back (10.0 * std::log10 (std::pow (10.0, noise / 10.0) + std::pow (10.0, sig / 10.0)));
            }

            return lv;
        }

        /** gRun's gate mode: the gain in dB per step. */
        static std::vector<double> gate (const std::vector<double>& key, double thr, double hyst, int holdSteps, double rel, double att, double range)
        {
            std::vector<double> g;
            bool open = true;
            int hold = 0;
            double gain = 0.0;

            for (const auto x : key)
            {
                if (x >= thr) { open = true; hold = holdSteps; }
                else if (open && x < thr - hyst) { if (hold > 0) --hold; else open = false; }

                const auto target = open ? 0.0 : range;
                gain = target > gain ? std::min (target, gain + att) : std::max (target, gain - rel);
                g.push_back (gain);
            }

            return g;
        }

        static std::vector<GateDisplay::Frame> frames (const std::vector<double>& input, const std::vector<double>& key, const std::vector<double>& g)
        {
            std::vector<GateDisplay::Frame> out;

            for (size_t i = 0; i < input.size(); ++i)
            {
                GateDisplay::Frame f;
                f.inputDb = (float) input[i];
                f.keyDb = (float) key[i];
                f.outputDb = (float) std::max (-90.0, input[i] + g[i]);
                f.reductionDb = (float) -g[i];
                f.open = g[i] > -3.0;
                out.push_back (f);
            }

            return out;
        }
    };

    /** board S2Edit's history: Detect Guitar (floor -78), Threshold 4.0 (-66 dB), Decay 3.0, Hard. */
    std::vector<GateDisplay::Frame> s2BoardFrames (double thresholdKnob = 4.0, double decayKnob = 3.0, bool soft = false)
    {
        const auto key = BoardSim::levels (160, 5, -78.0, 0.0), input = BoardSim::levels (160, 5, -62.0, 6.0);
        const auto relSteps = 20.0 * std::pow (40.0, decayKnob / 10.0) / 25.0, range = soft ? -15.0 : -90.0;
        return BoardSim::frames (input, key, BoardSim::gate (key, -78.0 + thresholdKnob * 3.0, 6.0, 1, std::abs (range) / std::max (1.0, relSteps), 200.0, range));
    }

    /** The S2 as board S2Edit draws it (fx-s2-on): Threshold 4.0 on EXP 1, Decay 3.0, Detect Guitar, Hard, on, open. */
    kit::PedalGateFace::State s2BoardState()
    {
        kit::PedalGateFace::State s;
        s.value = { 4.0f, 3.0f };
        s.pedal = { 1, 0 };
        s.guitar = true;
        return s;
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

        beginTest ("The S2 face at 1.8 matches the targets' face (on, off, pressed, Detect Input, Mode Soft, follower; OPEN follows the gate)");
        {
            const ScopedEncoreLook look;
            theme::focusRings::setVisibleForTests (false);

            struct Case { const char* target; std::function<void (kit::PedalGateFace::State&)> set; bool pressed; };
            const Case cases[] {
                { "fx-s2-on", [] (auto&) {}, false },
                { "fx-s2-off", [] (auto& s) { s.on = false; }, false },
                { "fx-s2-pressed", [] (auto&) {}, true },
                { "fx-s2-detect-input", [] (auto& s) { s.guitar = false; }, false },
                { "fx-s2-mode-soft", [] (auto& s) { s.soft = true; }, false },
                { "fx-s2-follower", [] (auto& s) { s.pedal = { 0, 0 }; s.value = { 4.0f, 2.0f }; s.thresholdDimmed = true; }, false },
            };

            for (const auto& c : cases)
            {
                kit::PedalGateFace face (kit::PedalGateFace::Mode::interactive);
                face.setScale (theme::fx::s2::stageScale);
                auto state = s2BoardState();
                c.set (state);
                face.setState (state);

                if (c.pressed)
                {
                    face.holdTreadleForTests();
                    face.advanceTreadleForTests (100.0);
                }

                const auto drawn = face.createComponentSnapshot (face.getLocalBounds(), false, 1.0f);
                writeSnapshot (drawn, juce::String (c.target) + "-face");
                const auto target = targetImage (c.target);
                expect (target.isValid(), c.target);

                if (! target.isValid())
                    continue;

                // fx-s2-on.json: the face box at (565, 389), 288 x 378.
                const auto mean = meanDifference (target, { 565, 389, 288, 378 }, drawn, face.getFaceArea().getTopLeft().roundToInt());
                logMessage (juce::String (c.target) + ": face mean difference " + juce::String (mean, 2));
                expectLessThan (mean, 6.0, c.target);
            }

            // OPEN follows the gate: lit while on and open, unlit closed (fx-s2-closed's board draws no
            // pedal, so the LED is checked here, against fx-s2-on's lit one).
            {
                kit::PedalGateFace face (kit::PedalGateFace::Mode::still);
                face.setScale (theme::fx::s2::stageScale);
                auto state = s2BoardState();
                const auto ledCentre = [&face] { return face.toLocal ({ theme::fx::s2::openLedX, theme::fx::s2::ledY, 0.0f, 0.0f }).getPosition().roundToInt(); };
                const auto amber = [&] (bool open)
                {
                    state.open = open;
                    face.setState (state);
                    const auto at = ledCentre();
                    const auto p = face.createComponentSnapshot (face.getLocalBounds(), false, 1.0f).getPixelAt (at.x, at.y);
                    return p.getRed() > 200 && p.getGreen() > 120;
                };
                expect (amber (true), "OPEN lit while the gate is open");
                expect (! amber (false), "OPEN unlit while it's closed");
            }

            // Holding the keys after a click: the ring round the hit circle (fx-s2-focus-knob).
            {
                kit::PedalGateFace face (kit::PedalGateFace::Mode::interactive);
                face.setScale (theme::fx::s2::stageScale);
                face.setState (s2BoardState());
                face.addToDesktop (0);
                face.setVisible (true);
                kit::clickFocus::take (*face.getKnob (kit::PedalGateFace::threshold));
                const auto target = targetImage ("fx-s2-focus-knob");

                if (! face.getKnob (kit::PedalGateFace::threshold)->hasKeyboardFocus (false))
                    logMessage ("SKIPPED: no keyboard focus on this desktop, so fx-s2-focus-knob wasn't compared");
                else if (target.isValid())
                {
                    const auto drawn = face.createComponentSnapshot (face.getLocalBounds(), false, 1.0f);
                    writeSnapshot (drawn, "fx-s2-focus-knob-face");
                    // Round the Threshold knob: the hit circle (68 px at 1.8) at (617.4, 506) and its ring.
                    const juce::Rectangle<int> around { 610, 499, 82, 82 };
                    const auto origin = face.getFaceArea().getTopLeft().roundToInt() + juce::Point<int> (around.getX() - 565, around.getY() - 389);
                    const auto mean = meanDifference (target, around, drawn, origin);
                    logMessage ("fx-s2-focus-knob: knob mean difference " + juce::String (mean, 2));
                    expectLessThan (mean, 6.0, "fx-s2-focus-knob");
                }

                kit::clickFocus::release (*face.getKnob (kit::PedalGateFace::threshold));
                face.removeFromDesktop();
            }
        }

        beginTest ("The S2's knobs, switches and treadle: maths, keys after a click, double-click, nothing by Tab, the treadle's timing");
        {
            const ScopedEncoreLook look;
            kit::PedalGateFace face (kit::PedalGateFace::Mode::interactive);
            face.setScale (theme::fx::s2::stageScale);
            face.setState (s2BoardState());
            std::vector<std::pair<int, float>> turns;
            face.onKnobTurned = [&] (int k, float v) { turns.push_back ({ k, v }); };

            expectWithinAbsoluteError (kit::PedalGateFace::angleFor (0.0f), -135.0f, 1.0e-4f);
            expectWithinAbsoluteError (kit::PedalGateFace::angleFor (5.0f), 0.0f, 1.0e-4f);
            expectWithinAbsoluteError (kit::PedalGateFace::angleFor (10.0f), 135.0f, 1.0e-4f);
            expectWithinAbsoluteError (kit::PedalGateFace::angleFor (12.0f), 135.0f, 1.0e-4f, "clamped");
            expectWithinAbsoluteError (kit::PedalGateFace::dragValue (4.0f, 25.0f), 5.0f, 1.0e-4f, "250 px for the travel");
            expectWithinAbsoluteError (kit::PedalGateFace::dragValue (4.0f, -500.0f), 0.0f, 1.0e-4f);

            auto* knob = face.getKnob (kit::PedalGateFace::threshold);
            expect (knob != nullptr && kit::clickFocus::isAllowed (*knob) && ! knob->getWantsKeyboardFocus(), "a knob: the keys from a click only");
            knob->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            expectWithinAbsoluteError (face.getState().value[0], 4.5f, 1.0e-4f);
            knob->keyPressed (juce::KeyPress (juce::KeyPress::leftKey, juce::ModifierKeys::shiftModifier, 0));
            expectWithinAbsoluteError (face.getState().value[0], 4.4f, 1.0e-4f, "Shift: 0.1; Left is down");
            for (int i = 0; i < 30; ++i)
                knob->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            expectWithinAbsoluteError (face.getState().value[0], 10.0f, 1.0e-4f, "stops at 10");
            expect (! turns.empty() && turns.back().first == 0 && juce::approximatelyEqual (turns.back().second, 10.0f));

            // Double-click resets to the engine's default (Threshold 3.0, Decay 4.0).
            const auto centre = knob->getLocalBounds().getCentre().toFloat();
            const auto event = juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), centre, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                 knob, knob, juce::Time::getCurrentTime(), centre, juce::Time::getCurrentTime(), 2, false);
            knob->mouseDoubleClick (event);
            expectWithinAbsoluteError (face.getState().value[0], 3.0f, 1.0e-4f);
            face.getKnob (kit::PedalGateFace::decay)->mouseDoubleClick (event);
            expectWithinAbsoluteError (face.getState().value[1], 4.0f, 1.0e-4f);
            expect (knob->hitTest (juce::roundToInt (centre.x), juce::roundToInt (centre.y)) && ! knob->hitTest (1, 1), "a hit circle, not its box");

            // Nothing on the face takes the keys by Tab; the switches and the treadle never take them.
            for (auto* c : face.getChildren())
                expect (! c->getWantsKeyboardFocus(), c->getTitle() + ": not in the Tab order");

            for (auto* c : { face.getDetectSwitch(), face.getModeSwitch(), face.getTreadle() })
                expect (! kit::clickFocus::isAllowed (*c) && ! c->getMouseClickGrabsKeyboardFocus(), c->getTitle() + ": mouse only");

            // The switches toggle on a screen reader's press (they need a window for a handler).
            bool guitar = true, soft = false;
            face.onDetectChanged = [&] (bool g) { guitar = g; };
            face.onModeChanged = [&] (bool s) { soft = s; };
            face.addToDesktop (0);

            for (auto* c : { face.getDetectSwitch(), face.getModeSwitch() })
            {
                auto* handler = c->getAccessibilityHandler();
                expect (handler != nullptr, c->getTitle() + ": an accessibility handler");

                if (handler != nullptr)
                    handler->getActions().invoke (juce::AccessibilityActionType::press);
            }

            face.removeFromDesktop();
            expect (! guitar && soft, "Detect to Input, Mode to Soft");

            // The treadle: the G7's motion (55 ms down to -9, 160 ms back with the overshoot).
            int toggles = 0;
            face.onTreadleToggled = [&] { ++toggles; };
            face.holdTreadleForTests();
            face.advanceTreadleForTests (27.5);
            expect (face.isTreadleMoving() && face.getTreadleAngle() < 0.0f && face.getTreadleAngle() > -9.0f);
            face.advanceTreadleForTests (30.0);
            expectWithinAbsoluteError (face.getTreadleAngle(), -9.0f, 1.0e-3f);
            face.releaseTreadleForTests (true);
            expectEquals (toggles, 1);
            auto overshoot = -9.0f;

            for (int i = 0; i < 20; ++i)
            {
                face.advanceTreadleForTests (10.0);
                overshoot = juce::jmax (overshoot, face.getTreadleAngle());
            }

            expect (overshoot > 0.5f && overshoot < 1.2f, "back with the overshoot to about +1.0 (" + juce::String (overshoot, 2) + ")");
            expect (! face.isTreadleMoving() && juce::approximatelyEqual (face.getTreadleAngle(), 0.0f));

            // A follower: the Threshold knob says where its value comes from.
            auto follower = s2BoardState();
            follower.thresholdDimmed = true;
            follower.leaderName = "Pedal Gate 1";
            face.setState (follower);
            expectEquals (dynamic_cast<juce::SettableTooltipClient*> (knob)->getTooltip(),
                          juce::String ("Threshold comes from Pedal Gate 1 while this gate follows it"));
        }

        beginTest ("The S2 still (a chain tile): no controls, no clicks, the tile treadle");
        {
            const ScopedEncoreLook look;
            kit::PedalGateFace face (kit::PedalGateFace::Mode::still);
            face.setScale (theme::fx::s2::tileScale);
            face.setTileTreadle (true);
            face.setState (s2BoardState());
            expectEquals (face.getNumChildComponents(), 0);
            bool self = true, children = true;
            face.getInterceptsMouseClicks (self, children);
            expect (! self && ! children && face.getKnob (0) == nullptr);
            const auto drawn = face.createComponentSnapshot (face.getLocalBounds(), false, 1.0f);
            expect (drawn.isValid() && drawn.getWidth() == kit::PedalGateFace::boundsFor (0.4f).getWidth());
        }

        beginTest ("The S2's gate display against the targets' display (on, off, frozen, follower, drag), from the board's recorded feed");
        {
            const ScopedEncoreLook look;
            const juce::String minus (juce::CharPointer_UTF8 ("\xe2\x88\x92")), dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));

            struct Case { const char* target; std::function<void (GateDisplay&)> set; };
            const auto lines = [&] (const juce::String& thresholdTail, const juce::String& floorTail)
            {
                GateDisplay::Lines l;
                l.thresholdDb = -66.0f;
                l.thresholdText = "Threshold " + minus + "66 dB" + dot + thresholdTail;
                l.floorDb = -78.0f;
                l.floorText = "Noise floor " + minus + "78 dB" + dot + floorTail;
                return l;
            };
            const Case cases[] {
                { "fx-s2-on", [&] (GateDisplay& d) { d.setLines (lines ("12 dB above the noise floor", "learned")); } },
                { "fx-s2-off", [&] (GateDisplay& d) { d.setLines (lines ("12 dB above the noise floor", "learned")); d.setOn (false); } },
                { "fx-s2-frozen", [&] (GateDisplay& d)
                  {
                      d.setLines (lines ("12 dB above the noise floor", "learning frozen"));
                      d.setChip ("Learning frozen" + dot + "tuner open", false);
                  } },
                { "fx-s2-follower", [&] (GateDisplay& d)
                  {
                      d.setFramesForTests (s2BoardFrames (4.0, 2.0));
                      d.setLines (lines ("from Pedal Gate 1", "learned"));
                  } },
                { "fx-s2-drag", [&] (GateDisplay& d)
                  {
                      d.setFramesForTests (s2BoardFrames (5.5, 3.0));
                      auto l = lines ("17 dB above the noise floor", "learned");
                      l.thresholdDb = -61.5f;
                      l.thresholdText = "Threshold " + minus + "62 dB" + dot + "17 dB above the noise floor";
                      d.setLines (l);
                      d.setReadout ("Threshold 5.5" + dot + minus + "62 dB, 17 dB above the noise floor" + dot + "EXP 1");
                  } },
            };

            for (const auto& c : cases)
            {
                GateDisplay display (GateDisplay::Style::pedal);
                display.setFramesForTests (s2BoardFrames());
                c.set (display);
                expectEquals (display.getWidth(), 602);
                const auto drawn = display.createComponentSnapshot (display.getLocalBounds(), false, 1.0f);
                writeSnapshot (drawn, juce::String (c.target) + "-display");
                const auto target = targetImage (c.target);

                if (! target.isValid())
                {
                    expect (false, c.target);
                    continue;
                }

                // The display's well at (408, 265), 602 x 114 (fx-s2-on.json). Off, the display is see-through
                // (45 %): it's laid over the stage as fx-s2-display-hidden draws it there.
                const juce::Rectangle<int> well { 408, 265, 602, 114 };
                auto mean = 0.0;

                if (juce::String (c.target) == "fx-s2-off")
                {
                    auto under = targetImage ("fx-s2-display-hidden").getClippedImage (well).createCopy();
                    {
                        juce::Graphics g (under);
                        g.drawImageAt (drawn, 0, 0);
                    }
                    mean = meanDifference (target, well, under, {});
                }
                else
                {
                    mean = meanDifference (target, well, drawn, {});
                }

                logMessage (juce::String (c.target) + ": display mean difference " + juce::String (mean, 2));
                expectLessThan (mean, 6.0, c.target);
            }
        }

        beginTest ("The X4's display: the threshold line drags and takes the keys after a click; a display draws its gate's feed");
        {
            const ScopedEncoreLook look;
            GateDisplay display (GateDisplay::Style::studio);
            display.setSize (640, 200);
            GateDisplay::Lines l;
            l.thresholdDb = -60.0f;
            l.closeDb = -66.0f;
            display.setLines (l);
            expectWithinAbsoluteError (display.yForDb (0.0f), 0.0f, 1.0e-4f);
            expectWithinAbsoluteError (display.yForDb (-90.0f), 200.0f, 1.0e-4f);
            expectWithinAbsoluteError (display.dbForY (display.yForDb (-37.5f)), -37.5f, 1.0e-3f);

            auto* line = display.getThresholdLine();
            expect (line != nullptr && kit::clickFocus::isAllowed (*line) && ! line->getWantsKeyboardFocus(), "the keys from a click only");
            expect (std::abs ((float) line->getBounds().getCentreY() - display.yForDb (-60.0f)) <= 1.0f, "the band sits on the line");

            std::vector<float> moved;
            bool dragging = false;
            display.onThresholdChanged = [&] (float db) { moved.push_back (db); };
            display.onThresholdDragging = [&] (bool active) { dragging = active; };

            line->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            expectWithinAbsoluteError (display.getLines().thresholdDb, -59.5f, 1.0e-4f);
            line->keyPressed (juce::KeyPress (juce::KeyPress::downKey, juce::ModifierKeys::shiftModifier, 0));
            expectWithinAbsoluteError (display.getLines().thresholdDb, -59.6f, 1.0e-4f);
            expect (std::abs ((float) line->getBounds().getCentreY() - display.yForDb (-59.6f)) <= 1.0f, "the band follows the line");

            // A drag: down by 20 px is 9 dB lower (200 px for 90 dB).
            juce::MouseInputSource source = juce::Desktop::getInstance().getMainMouseSource();
            const auto at = juce::Point<float> ((float) line->getWidth() * 0.5f, (float) line->getHeight() * 0.5f);
            const auto event = [&] (juce::Point<float> p)
            {
                return juce::MouseEvent (source, p, {}, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, line, line, juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 1, true);
            };
            line->mouseDown (event (at));
            expect (dragging);
            line->mouseDrag (event (at + juce::Point<float> (0.0f, 20.0f)));
            expectWithinAbsoluteError (display.getLines().thresholdDb, -68.6f, 0.11f);
            line->mouseDrag (event (at + juce::Point<float> (0.0f, -20.0f)));
            expectWithinAbsoluteError (display.getLines().thresholdDb, -50.6f, 0.11f, "up is higher");
            line->mouseUp (event (at + juce::Point<float> (0.0f, -20.0f)));
            expect (! dragging && ! moved.empty());
            kit::clickFocus::release (*line);

            // A display on a real gate takes a view of its feed, and draws what the feed pumps.
            PedalGateBlock s2;
            s2.prepare ({ 48000.0, 64 });
            s2.reset();
            {
                GateDisplay shown (GateDisplay::Style::pedal);
                shown.setGate (&s2);
                expect (s2.isDisplayActive() && GateFeed::numFeeds() == 1);
                std::vector<float> buffer (64, 0.1f);

                for (int b = 0; b < 75; ++b)
                {
                    float* ch[] = { buffer.data() };
                    s2.process (ch, 1, 64, {});
                }

                GateFeed::pumpAll();
                shown.refresh();
                expectEquals (shown.numFrames(), 20, "100 ms: 20 frames");
                shown.setGate (nullptr);
                expect (! s2.isDisplayActive() && GateFeed::numFeeds() == 0, "no gate shown: no feed");
            }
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
