// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
//
// U1, the Pedal EQ "G7"'s UI (docs/design/reference/fx-g7-README.md). Each
// state is rendered under its target's name (fx-g7-*), for
// docs/design/tools/ui-compare.py.

#include "engine/blocks/PedalEqBlock.h"
#include "session/PatchBuilder.h"
#include "ui/ChainStrip.h"
#include "ui/kit/FxArt.h"
#include "ui/kit/MenuHeader.h"
#include "ui/kit/ClickFocus.h"
#include "ui/kit/PedalEqFace.h"
#include "ui/kit/PedalEqCurve.h"
#include "ui/PedalEqCurveData.h"
#include "ui/theme/FocusRings.h"
#include "ui/theme/EncoreFxTheme.h"

#include "TestSignals.h"
#include "UiSnapshot.h"

namespace encore::test
{

namespace
{
    /** A target picture from the design package (docs/design/reference/target). */
    juce::Image targetImage (const juce::String& name)
    {
        return juce::ImageFileFormat::loadFrom (juce::File (ENCORE_SOURCE_ROOT "/docs/design/reference/target").getChildFile (name + ".png"));
    }

    /** Mean difference (0-255, averaged over RGB) between `drawn` laid over
        `area` of `target` and that area: docs/design/tools/ui-compare.py's
        score (under 6 = the same drawing, different anti-aliasing). */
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

    /** The targets' G7 (board G7Edit, geometry fx-g7-on.json): 200 Hz +1, 400 Hz +3, 800 Hz +6 (on
        expression pedal 2), 1.6 kHz +4, 3.2 kHz +1, 6.4 kHz -1, Level +2. (The board calls this "Mid
        push"; the engine's Mid push is 800 Hz +6, 1.6 kHz +4 only, and the engine wins: this is what
        the target draws, to test the drawing.) */
    kit::PedalEqFace::State boardState()
    {
        kit::PedalEqFace::State s;
        s.db = { 0.0f, 1.0f, 3.0f, 6.0f, 4.0f, 1.0f, -1.0f, 2.0f };
        s.pedal[3] = 2;
        return s;
    }
}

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

        beginTest ("The Add block menu: AMP & CAB, today's effects plain, FX UNITS by family with model names; nothing hidden in the real menu");
        {
            // Every type, hidden ones too, to see the FX UNITS layout before the units are visible (target fx-add-block-menu).
            juce::PopupMenu menu;
            juce::StringArray picked;
            ChainStrip::addBlockTypes (menu, getBlockTypes(), [&] (const juce::String& id) { picked.add (id); });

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
                    rows.add (item.text + (item.shortcutKeyDescription.isNotEmpty() ? " | " + item.shortcutKeyDescription : juce::String()));
            }

            expectEquals (rows.joinIntoString (", "),
                          juce::String ("[Amp & cab], Amp (NAM), Cab (IR), ---, Noise gate, EQ, Delay, ---, [[FX Units]], "
                                        "<Dynamics>, Pedal Gate | S2, Studio Gate | X4, "
                                        "<Filter & EQ>, Pedal EQ | G7, Studio EQ | Q24, "
                                        "<Utility>, Engine probe"));

            // The FX UNITS and family headers can't be picked (JUCE's own section headers never can).
            for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
                if (it.getItem().customComponent != nullptr)
                    expect (! it.getItem().isEnabled, it.getItem().text);

            // The real menu leaves hidden types out, and a family with no visible unit shows no header.
            for (const auto& t : getMenuBlockTypes())
                expect (! t.hidden || isOfferedForRigTest (t), t.id);

            // Only a rig-test build (never a release) offers the Pedal EQ before the rig test.
            const auto* g7Type = [] () -> const BlockType*
            {
                for (const auto& t : getBlockTypes())
                    if (t.id == PedalEqBlock::typeId)
                        return &t;
                return nullptr;
            }();
            expect (g7Type != nullptr && g7Type->hidden, "the Pedal EQ stays hidden until the rig test");
            expect (g7Type != nullptr && isOfferedForRigTest (*g7Type) == isRigTestBuild());
            logMessage (isRigTestBuild() ? "a rig-test build: the Pedal EQ is offered" : "not a rig-test build: the Pedal EQ isn't offered");

            juce::PopupMenu real;
            ChainStrip::addBlockTypes (real, getMenuBlockTypes(), nullptr);
            auto fxHeaders = 0;

            for (juce::PopupMenu::MenuItemIterator it (real); it.next();)
                fxHeaders += dynamic_cast<kit::MenuHeader*> (it.getItem().customComponent.get()) != nullptr ? 1 : 0;

            auto anyVisibleFx = false;

            for (const auto& t : getMenuBlockTypes())
                anyVisibleFx = anyVisibleFx || (t.family.isNotEmpty() && t.family != "Amp & cab");

            expect (anyVisibleFx || fxHeaders == 0, "no FX UNITS header while every unit is hidden");
        }

        beginTest ("The G7 face at 1.8 matches the targets' face (on, off, HOT, Q Wide, Input Pad and Boost, pressed)");
        {
            const ScopedEncoreLook look;
            theme::focusRings::setVisibleForTests (false);

            struct Case { const char* target; std::function<void (kit::PedalEqFace::State&)> set; bool pressed; };
            const Case cases[] {
                { "fx-g7-on", [] (auto&) {}, false },
                { "fx-g7-off", [] (auto& s) { s.on = false; }, false },
                { "fx-g7-hot", [] (auto& s) { s.hot = true; }, false },
                { "fx-g7-q-wide", [] (auto& s) { s.wide = true; }, false },
                { "fx-g7-input-pad", [] (auto& s) { s.input = 0; }, false },
                { "fx-g7-input-boost", [] (auto& s) { s.input = 2; }, false },
                { "fx-g7-pressed", [] (auto&) {}, true },
            };

            for (const auto& c : cases)
            {
                kit::PedalEqFace face (kit::PedalEqFace::Mode::interactive);
                face.setScale (theme::fx::g7::stageScale);
                auto state = boardState();
                c.set (state);
                face.setState (state);

                if (c.pressed)
                {
                    // Held: the pressed strip, its last frame (-9 deg).
                    face.holdTreadleForTests();
                    face.advanceTreadleForTests (100.0);
                }

                const auto drawn = face.createComponentSnapshot (face.getLocalBounds(), false, 1.0f);
                writeSnapshot (drawn, juce::String (c.target) + "-face");
                const auto target = targetImage (c.target);
                expect (target.isValid(), c.target);

                if (! target.isValid())
                    continue;

                // fx-g7-on.json: the face box at (565, 387), 288 x 378; the component starts 32 face px (57.6) before it.
                const auto faceInComponent = face.getFaceArea().getTopLeft().roundToInt();
                const auto mean = meanDifference (target, { 565, 387, 288, 378 }, drawn, faceInComponent);
                logMessage (juce::String (c.target) + ": face mean difference " + juce::String (mean, 2));
                expectLessThan (mean, 6.0, c.target);
            }
        }

        beginTest ("The faders: the 0 dB catch, the travel, keys, double-click; the switches; the treadle's timing");
        {
            const ScopedEncoreLook look;
            kit::PedalEqFace face (kit::PedalEqFace::Mode::interactive);
            face.setScale (theme::fx::g7::stageScale);
            std::vector<std::pair<int, float>> moves;
            face.onFaderMoved = [&] (int i, float db) { moves.push_back ({ i, db }); };

            expectEquals (kit::PedalEqFace::catchValue (0.3f), 0.0f);
            expectEquals (kit::PedalEqFace::catchValue (-0.29f), 0.0f);
            expectEquals (kit::PedalEqFace::catchValue (0.31f), 0.31f);
            expectWithinAbsoluteError (kit::PedalEqFace::faceYForDb (15.0f), 52.44f, 0.01f);
            expectWithinAbsoluteError (kit::PedalEqFace::faceYForDb (-15.0f), 117.56f, 0.01f);
            expectWithinAbsoluteError (kit::PedalEqFace::dbForFaceY (85.0f), 0.0f, 1.0e-4f);
            expectWithinAbsoluteError (kit::PedalEqFace::faceYForDb (30.0f), 52.44f, 0.01f, "clamped to the travel");

            auto* fader = face.getFader (3);
            expect (fader != nullptr && kit::clickFocus::isAllowed (*fader) && ! fader->getWantsKeyboardFocus(),
                    "a fader takes the keys from a click only (the keys below are sent straight to it)");
            fader->keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            expectWithinAbsoluteError (face.getState().db[3], 0.5f, 1.0e-4f);
            fader->keyPressed (juce::KeyPress (juce::KeyPress::upKey, juce::ModifierKeys::shiftModifier, 0));
            expectWithinAbsoluteError (face.getState().db[3], 0.6f, 1.0e-4f);
            fader->keyPressed (juce::KeyPress (juce::KeyPress::pageUpKey));
            expectWithinAbsoluteError (face.getState().db[3], 3.6f, 1.0e-4f);
            for (int i = 0; i < 10; ++i)
                fader->keyPressed (juce::KeyPress (juce::KeyPress::pageUpKey));
            expectWithinAbsoluteError (face.getState().db[3], 15.0f, 1.0e-4f, "stops at +15");
            fader->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey));
            expectWithinAbsoluteError (face.getState().db[3], 0.0f, 1.0e-4f);
            expect (! moves.empty() && moves.back().first == 3);

            // The switches and the treadle never take the keys (Adrian, 5 Dec): a click, or a screen reader's press.
            expect (! face.getQSwitch()->getWantsKeyboardFocus() && ! face.getInputSwitch()->getWantsKeyboardFocus()
                    && ! face.getTreadle()->getWantsKeyboardFocus());
            expect (! face.getFader (0)->getWantsKeyboardFocus(), "a fader wants the keys only while it holds them (a click)");

            bool wide = false;
            int input = 1;
            face.onQChanged = [&] (bool w) { wide = w; };
            face.onInputChanged = [&] (int i) { input = i; };
            // A handler needs a window (JUCE gives none to a component without a peer).
            face.addToDesktop (0);
            const auto press = [this] (juce::Component* c)
            {
                auto* handler = c->getAccessibilityHandler();
                expect (handler != nullptr, "an accessibility handler");

                if (handler != nullptr)
                    handler->getActions().invoke (juce::AccessibilityActionType::press);
            };
            press (face.getQSwitch());
            expect (wide && face.getState().wide);
            press (face.getQSwitch());
            expect (! wide);
            press (face.getInputSwitch());
            expectEquals (input, 2);
            press (face.getInputSwitch());
            expectEquals (input, 0, "a press cycles: Boost, then Pad");
            face.removeFromDesktop();

            // The treadle (README §8): frames by angle; ease-in press, overshooting release.
            expectEquals (kit::PedalEqFace::frameForAngle (0.0f), 2);
            expectEquals (kit::PedalEqFace::frameForAngle (-9.0f), 20);
            expectEquals (kit::PedalEqFace::frameForAngle (1.0f), 0);
            expectWithinAbsoluteError (kit::PedalEqFace::cubicBezier (0.42f, 0.0f, 1.0f, 1.0f, 1.0f), 1.0f, 1.0e-4f);

            int toggles = 0;
            face.onTreadleToggled = [&] { ++toggles; };
            face.holdTreadleForTests();
            expect (face.isTreadleMoving() && face.isTreadlePressed());
            face.advanceTreadleForTests (27.5);
            expect (face.getTreadleAngle() < 0.0f && face.getTreadleAngle() > -9.0f, "half way down");
            face.advanceTreadleForTests (30.0);   // 57.5 ms: down, and held there
            expectEquals (face.getTreadleAngle(), -9.0f);
            face.releaseTreadleForTests (true);   // let go inside: toggles
            expect (! face.isTreadlePressed());
            expectEquals (toggles, 1, "a release inside toggles once");

            auto maxAngle = -100.0f;
            for (int ms = 0; ms < 160; ms += 2)
            {
                face.advanceTreadleForTests (2.0);
                maxAngle = juce::jmax (maxAngle, face.getTreadleAngle());
            }

            expectWithinAbsoluteError (maxAngle, 1.0f, 0.15f, "overshoots to about +1 deg");
            face.advanceTreadleForTests (10.0);
            expect (! face.isTreadleMoving());
            expectEquals (face.getTreadleAngle(), 0.0f);
        }

        beginTest ("The curve (Input + bands + Level) matches the targets' curve: on, extremes, a drag with its readout");
        {
            const ScopedEncoreLook look;
            theme::focusRings::setVisibleForTests (false);

            struct Case { const char* target; std::array<float, 8> db; bool wide; int dragged; };
            const Case cases[] {
                { "fx-g7-on",       { 0.0f, 1.0f, 3.0f, 6.0f, 4.0f, 1.0f, -1.0f, 2.0f }, false, -1 },
                { "fx-g7-q-wide",   { 0.0f, 1.0f, 3.0f, 6.0f, 4.0f, 1.0f, -1.0f, 2.0f }, true, -1 },
                { "fx-g7-extremes", { 15.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, -15.0f, 0.0f }, false, -1 },
                { "fx-g7-drag",     { 0.0f, 1.0f, 3.0f, 7.5f, 4.0f, 1.0f, -1.0f, 2.0f }, false, 3 },
            };

            for (const auto& c : cases)
            {
                PedalEqBlock eq;
                eq.prepare (test::spec);

                for (int b = 0; b < PedalEqBlock::numBands; ++b)
                    eq.findParameter (PedalEqBlock::bandIds[(size_t) b])->setValue (c.db[(size_t) b]);

                eq.findParameter ("level")->setValue (c.db[7]);
                eq.findParameter ("qMode")->setValue (c.wide ? 1.0f : 0.0f);

                kit::PedalEqCurve curve;
                curve.setBounds (0, 0, theme::fx::g7::curveW, theme::fx::g7::curveH);
                curve.setResponse (pedalEqCurve::response (eq, 600));
                curve.setPoints (pedalEqCurve::points (eq, [] (const juce::String& id) { return id == "g800" ? 2 : 0; }));
                curve.setReadoutFor (c.dragged);

                if (c.dragged >= 0)
                    expectEquals (curve.getReadoutText(), juce::String (juce::CharPointer_UTF8 ("800 Hz \xc2\xb7 +7.5 dB \xc2\xb7 EXP 2")));

                const auto drawn = curve.createComponentSnapshot (curve.getLocalBounds(), false, 1.0f);
                const auto target = targetImage (c.target);
                expect (target.isValid(), c.target);

                if (target.isValid())
                {
                    const auto mean = meanDifference (target, { 409, 270, 600, 104 }, drawn, {});
                    logMessage (juce::String (c.target) + ": curve mean difference " + juce::String (mean, 2));
                    expectLessThan (mean, 6.0, c.target);
                }
            }

            // The points: where the dots sit, the grab areas, the touch area.
            PedalEqBlock eq;
            eq.findParameter ("g800")->setValue (6.0f);
            eq.findParameter ("level")->setValue (2.0f);
            eq.findParameter ("input")->setValue (2.0f);   // Boost +6
            const auto pts = pedalEqCurve::points (eq, nullptr);
            expectEquals (pts[3].gainDb, 6.0f);
            expectEquals (pts[3].shownDb, 14.0f, "gain + Level + Input");
            expectEquals (kit::PedalEqCurve::grabRadius (false), 13.0f);
            expectEquals (kit::PedalEqCurve::grabRadius (true), 22.0f);

            kit::PedalEqCurve curve;
            curve.setBounds (0, 0, 600, 104);
            curve.setPoints (pts);
            auto* handle = curve.getPoint (3);
            expect (handle != nullptr && handle->getWidth() == 44, "the handle covers the touch area");
            expect (handle->hitTest (22 + 12, 22), "12 px from the dot: a mouse grabs it");
            expect (! handle->hitTest (22 + 15, 22), "15 px from the dot: a mouse doesn't");

            float moved = 0.0f;
            curve.onPointMoved = [&] (int i, float db) { if (i == 3) moved = db; };
            handle->keyPressed (juce::KeyPress (juce::KeyPress::downKey));
            expectWithinAbsoluteError (moved, 5.5f, 1.0e-4f);
            expectWithinAbsoluteError (curve.getPoints()[3].shownDb, 13.5f, 1.0e-4f, "the dot follows at once");
        }

        beginTest ("A still face (chain tile, Stage) has no controls and takes no clicks");
        {
            kit::PedalEqFace tile (kit::PedalEqFace::Mode::still);
            tile.setScale (theme::fx::g7::tileScale);
            expectEquals (tile.getNumChildComponents(), 0);
            expect (tile.getFader (0) == nullptr && tile.getTreadle() == nullptr);
            bool self = true, children = true;
            tile.getInterceptsMouseClicks (self, children);
            expect (! self && ! children);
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

        beginTest ("The 0 dB catch holds a drag for 10 px, then goes on where it left off (rig test, 5 Dec)");
        {
            const auto k = 3.9f;   // screen px per dB at 1.8
            const auto half = theme::fx::g7::catchPx * 0.5f;
            using Face = kit::PedalEqFace;
            expectEquals (Face::dragWithCatch (0.0f, 4.0f, k), 0.0f, "from 0, 4 px up: still 0");
            expectEquals (Face::dragWithCatch (0.0f, -4.9f, k), 0.0f, "from 0, 4.9 px down: still 0");
            expectWithinAbsoluteError (Face::dragWithCatch (0.0f, half + 3.9f, k), 1.0f, 1.0e-4f, "past it, 1 dB per 3.9 px");
            expectWithinAbsoluteError (Face::dragWithCatch (2.0f, 0.0f, k), 2.0f, 1.0e-4f, "no drag, no change");
            expectWithinAbsoluteError (Face::dragWithCatch (2.0f, -2.0f * k, k), 0.0f, 1.0e-4f, "down to 0 dB");
            expectEquals (Face::dragWithCatch (2.0f, -2.0f * k - 9.0f, k), 0.0f, "held at 0 for 10 px");
            expectWithinAbsoluteError (Face::dragWithCatch (2.0f, -2.0f * k - 10.0f - k, k), -1.0f, 1.0e-4f, "then on: -1 dB");
            expectWithinAbsoluteError (Face::dragWithCatch (-3.0f, 3.0f * k + 10.0f + 2.0f * k, k), 2.0f, 1.0e-4f, "up through it");
        }

        beginTest ("A click on a G7 fader or point takes the keys; Esc or release hands them back to the show (rig test, 5 Dec)");
        {
            // The show's window wants the keys; the fader takes them from a click.
            juce::Component show;
            show.setWantsKeyboardFocus (true);
            kit::PedalEqFace face { kit::PedalEqFace::Mode::interactive };
            face.setScale (1.0f);
            show.addAndMakeVisible (face);
            show.setBounds (0, 0, 400, 400);
            show.addToDesktop (0);
            show.setVisible (true);
            show.toFront (true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (200);
            show.grabKeyboardFocus();
            logMessage (juce::String ("showing ") + (show.isShowing() ? "yes" : "no") + ", focus " + (show.hasKeyboardFocus (false) ? "yes" : "no"));

            auto& fader = *face.getFader (3);
            expect (kit::clickFocus::isAllowed (fader) && ! fader.getMouseClickGrabsKeyboardFocus(), "only take() gives it the keys");

            // The state, which needs no real focus (always checked; audit item 10).
            // Never by Tab, and nothing can give it the keys back but take()
            // (a popup handing focus back, audit item 2): it wants them only while it holds them.
            expect (! fader.getWantsKeyboardFocus(), "not in the Tab order");
            kit::clickFocus::take (fader);
            expect (kit::clickFocus::holder() == &fader);
            expect (fader.getWantsKeyboardFocus(), "wants the keys while it holds them");
            kit::clickFocus::take (*face.getFader (4));
            expect (kit::clickFocus::holder() == face.getFader (4) && ! fader.getWantsKeyboardFocus(), "one holder at a time");
            kit::clickFocus::release (*face.getFader (4));
            expect (kit::clickFocus::holder() == nullptr);
            expect (! face.getFader (4)->getWantsKeyboardFocus() && ! fader.getWantsKeyboardFocus(), "released: wants nothing");
            fader.grabKeyboardFocus();   // as a closing popup or Tab would
            expect (! fader.hasKeyboardFocus (false), "focus handed back to a released fader is refused");

            if (show.isShowing() && show.hasKeyboardFocus (false))
            {
                kit::clickFocus::take (fader);
                expect (fader.hasKeyboardFocus (false), "the clicked fader has the keys");
                expect (kit::clickFocus::holder() == &fader);

                // Up nudges it; Right selects the next fader; Esc hands the keys back.
                fader.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
                expectEquals (face.getState().db[3], 0.5f);
                fader.keyPressed (juce::KeyPress (juce::KeyPress::rightKey));
                expect (face.getFader (4)->hasKeyboardFocus (false), "Right: the 1.6 kHz fader");
                face.getFader (4)->keyPressed (juce::KeyPress (juce::KeyPress::escapeKey));
                expect (show.hasKeyboardFocus (false), "Esc: the show has the keys again");
                expect (kit::clickFocus::holder() == nullptr);

                // Space is never the fader's.
                kit::clickFocus::take (fader);
                expect (! fader.keyPressed (juce::KeyPress (juce::KeyPress::spaceKey)), "Space goes on to the show");
                kit::clickFocus::release (fader);
                expect (show.hasKeyboardFocus (false));
            }
            else
            {
                logMessage ("SKIPPED: no keyboard focus on this desktop, so the real-focus checks (arrows, Esc, Space) didn't run;"
                            " the state checks above did");
            }

            show.removeFromDesktop();
        }
    }
};

static PedalEqUiTests pedalEqUiTests;

} // namespace encore::test
