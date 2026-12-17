// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
//
// U2: the gates in the block stage, drawn against the targets
// (docs/design/reference/fx-gates-README.md §4).

#include "BoardFixtures.h"
#include "FakeDevice.h"
#include "GateBoardSim.h"
#include "UiSnapshot.h"

#include "engine/blocks/NamAmpBlock.h"
#include "engine/blocks/PedalGateBlock.h"
#include "engine/blocks/StudioGateBlock.h"
#include "app/AppSettings.h"
#include "app/MainComponent.h"
#include "model/ShowFolder.h"
#include "session/PresetLibrary.h"
#include "ui/GateFeed.h"
#include "session/ShowSession.h"
#include "ui/BlockPanel.h"
#include "ui/kit/PedalGateFace.h"
#include "ui/StudioGateTile.h"
#include "ui/ChainStrip.h"
#include "ui/Inspector.h"
#include "ui/PedalGateStage.h"
#include "ui/StudioGateRack.h"
#include "ui/StudioGateStage.h"
#include "ui/StageView.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/FocusRings.h"
#include "ui/kit/ClickFocus.h"

#include <map>
#include <optional>

namespace encore::test
{

namespace
{
    juce::Image gateTarget (const juce::String& name)
    {
        return juce::ImageFileFormat::loadFrom (juce::File (ENCORE_SOURCE_ROOT "/docs/design/reference/target").getChildFile (name + ".png"));
    }

    double meanDiffAt (const juce::Image& target, juce::Rectangle<int> area, const juce::Image& drawn)
    {
        double sum = 0.0;

        for (int y = 0; y < area.getHeight(); ++y)
            for (int x = 0; x < area.getWidth(); ++x)
            {
                const auto a = drawn.getPixelAt (x, y), b = target.getPixelAt (area.getX() + x, area.getY() + y);
                sum += std::abs ((int) a.getRed() - (int) b.getRed()) + std::abs ((int) a.getGreen() - (int) b.getGreen())
                     + std::abs ((int) a.getBlue() - (int) b.getBlue());
            }

        return sum / (3.0 * area.getWidth() * area.getHeight());
    }
    template <typename T>
    T* findChildOfType (juce::Component& root)
    {
        if (auto* t = dynamic_cast<T*> (&root))
            return t;

        for (auto* child : root.getChildren())
            if (auto* found = findChildOfType<T> (*child))
                return found;

        return nullptr;
    }

    juce::StringArray menuTexts (const juce::PopupMenu& menu)
    {
        juce::StringArray texts;

        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        {
            const auto& item = it.getItem();

            if (item.isSeparator)
                continue;

            texts.add ((item.isSectionHeader ? "# " : item.isTicked ? "* " : ! item.isEnabled ? "- " : "") + item.text);
        }

        return texts;
    }
}

class GateStageTests final : public juce::UnitTest
{
public:
    GateStageTests() : juce::UnitTest ("Gates stage (U2)", "Encore") {}

    static void playOneBlock (AudioEngine& engine)
    {
        std::vector<float> in ((size_t) blockSize, 0.0f), outL ((size_t) blockSize), outR ((size_t) blockSize);
        const float* inputs[] = { in.data() };
        float* outputs[] = { outL.data(), outR.data() };
        engine.audioDeviceIOCallbackWithContext (inputs, 1, outputs, 2, blockSize, {});
    }

    /** A block of a loud 220 Hz tone at the input (-6 dBFS): an open gate. */
    static void playLoudBlock (AudioEngine& engine, int& phase)
    {
        std::vector<float> in ((size_t) blockSize), outL ((size_t) blockSize), outR ((size_t) blockSize);

        for (auto& v : in)
            v = 0.5f * std::sin (juce::MathConstants<float>::twoPi * 220.0f * (float) phase++ / 48000.0f);

        const float* inputs[] = { in.data() };
        float* outputs[] = { outL.data(), outR.data() };
        engine.audioDeviceIOCallbackWithContext (inputs, 1, outputs, 2, blockSize, {});
    }

    static void pumpUntil (AudioEngine& engine, std::function<bool()> done, int timeoutMs = 10000)
    {
        const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

        while (! done() && juce::Time::getMillisecondCounter() < end)
        {
            juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            playOneBlock (engine);
            engine.collectGarbage();
        }
    }

    void runTest() override
    {
        juce::MessageManager::getInstance();
        const ScopedEncoreLook look;
        theme::focusRings::setVisibleForTests (false);

        const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("encore-gatestage-" + juce::String (juce::Random::getSystemRandom().nextInt()));
        temp.createDirectory();
        const juce::ScopeGuard cleanUp { [temp] { temp.deleteRecursively(); } };

        FakeDevice device;
        AudioEngine engine;
        engine.audioDeviceAboutToStart (&device);

        beginTest ("A show with an S2 (board S2Edit's settings), its block stage in a 1440 x 900 window");
        PresetLibrary library (temp.getChildFile ("presets"));
        ShowSession session (engine);
        expect (session.newShow (temp.getChildFile ("Gates.encore"), "Gates").wasOk());
        pumpUntil (engine, [&] { return ! session.isBuilding(); });
        session.addBlock ("pedalGate", 4);
        pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain() != nullptr && engine.getChain()->getBlocks().size() == 5; });
        auto* s2 = dynamic_cast<PedalGateBlock*> (engine.getChain()->getBlocks()[4].get());
        expect (s2 != nullptr);

        if (s2 == nullptr)
            return;

        s2->findParameter ("threshold")->setValue (4.0f);
        s2->findParameter ("decay")->setValue (3.0f);
        s2->findParameter ("detect")->setValue (1.0f);   // Guitar

        juce::Component window;
        window.setBounds (0, 0, 1440, 900);
        auto panelOwner = std::make_unique<BlockPanel> (*s2);
        auto& panel = *panelOwner;
        panel.getExpressionPedal = [] (const juce::String& id) { return id == "threshold" ? 1 : 0; };
        window.addAndMakeVisible (panel);
        bool displaySetting = true;
        int displaySaves = 0;
        panel.setFxUnit (session, 4, library, [&] { return displaySetting; }, [&] (bool shown) { displaySetting = shown; ++displaySaves; });
        panel.setBounds (266, 236, 886, 544);
        panel.refresh();

        auto* stage = panel.getPedalGateStage();
        expect (stage != nullptr, "an S2's panel has the S2's stage");

        if (stage == nullptr)
            return;

        const auto inWindow = [&] (juce::Component& c) { return c.getScreenBounds() - window.getScreenPosition(); };

        beginTest ("The S2's stage: the display above the pedal at 1.8, both standing on the stage's bottom (fx-s2-on)");
        {
            expectWithinAbsoluteError (stage->getFaceScale(), theme::fx::s2::stageScale, 1.0e-4f);
            const auto faceAt = stage->getFace().getFaceArea().translated ((float) inWindow (stage->getFace()).getX(), (float) inWindow (stage->getFace()).getY());
            expectEquals (faceAt.toNearestInt().toString(), juce::Rectangle<int> (565, 389, 288, 378).toString());
            expectEquals (inWindow (stage->getDisplay()).toString(), juce::Rectangle<int> (408, 265, 602, 114).toString());

            const auto drawn = panel.createComponentSnapshot (juce::Rectangle<int> (565, 389, 288, 378) - panel.getPosition(), false, 1.0f);
            writeSnapshot (drawn, "fx-s2-on-stage-face");
            const auto target = gateTarget ("fx-s2-on");

            if (target.isValid())
            {
                const auto mean = meanDiffAt (target, { 565, 389, 288, 378 }, drawn);
                logMessage ("fx-s2-on stage face: mean difference " + juce::String (mean, 2));
                expectLessThan (mean, 6.0, "fx-s2-on face in the stage");
            }

            expect (panel.getCurveButton() != nullptr && panel.getCurveButton()->getButtonText() == "Display"
                    && panel.getCurveButton()->getToggleState(), "Display, on");
            expect (s2->isDisplayActive(), "the display shows: the engine feeds it");
        }

        beginTest ("Display off: the pedal alone on the stage's bottom, the choice kept on this computer, the feed stopped");
        {
            panel.getCurveButton()->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (! displaySetting && displaySaves == 1, "the setting saved");
            expect (! stage->getDisplay().isVisible());
            expect (! s2->isDisplayActive(), "no display: nothing pushed");
            const auto faceAt = stage->getFace().getFaceArea().translated ((float) inWindow (stage->getFace()).getX(), (float) inWindow (stage->getFace()).getY());
            expectEquals (faceAt.toNearestInt().toString(), juce::Rectangle<int> (565, 389, 288, 378).toString(), "fx-s2-display-hidden: the pedal stays");
            panel.getCurveButton()->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (displaySetting && s2->isDisplayActive());
        }

        beginTest ("The smallest window (1180 x 720): the pedal fits under the display, as the G7 (Adrian, 10 Dec: about 0.95, not the board's 0.82)");
        {
            panel.setBounds (266, 236, 626, 364);
            panel.refresh();
            logMessage ("small: scale " + juce::String (stage->getFaceScale(), 3));
            expectWithinAbsoluteError (stage->getFaceScale(), 0.95f, 0.02f);
            const auto display = inWindow (stage->getDisplay());
            const auto face = stage->getFace().getFaceArea().translated ((float) inWindow (stage->getFace()).getX(), (float) inWindow (stage->getFace()).getY());
            expectWithinAbsoluteError ((int) std::round (face.getBottom()), 587, 1, "on the stage's bottom (fx-s2-small)");
            expectWithinAbsoluteError (display.getBottom() + theme::fx::gate::s2DisplayGap, juce::roundToInt (face.getY()), 1, "10 px above the pedal");
            expect (display.getY() >= panel.getY() + 26 + 3, "under the header");
            panel.setBounds (266, 236, 886, 544);
            panel.refresh();
        }

        beginTest ("The S2's words: the readout and the inspector values from the engine's formulas (README §6)");
        {
            const juce::String minus (juce::CharPointer_UTF8 ("\xe2\x88\x92")), dot (juce::CharPointer_UTF8 (" \xc2\xb7 "));
            expectEquals (PedalGateStage::thresholdValueText (4.0f, -78.0f), "4.0" + dot + minus + "66 dB");
            expectEquals (PedalGateStage::decayValueText (3.0f), "3.0" + dot + "~60 ms");
            expectEquals (PedalGateStage::decayValueText (2.0f), "2.0" + dot + "~42 ms", "fx-s2-follower: to the ms");
            expectEquals (PedalGateStage::dbText (-61.5f), minus + "62 dB");
        }

        panelOwner.reset();

        //======================================================================
        beginTest ("The X4, look Display (board X4Edit, fx-x4-display-on): a new X4 with the code's defaults");
        session.addBlock ("studioGate", 5);
        pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain() != nullptr && engine.getChain()->getBlocks().size() == 6; });
        auto* x4 = dynamic_cast<StudioGateBlock*> (engine.getChain()->getBlocks()[5].get());
        expect (x4 != nullptr);

        if (x4 == nullptr)
            return;

        auto x4Owner = std::make_unique<BlockPanel> (*x4);
        auto& x4Panel = *x4Owner;
        window.addAndMakeVisible (x4Panel);
        x4Panel.setFxUnit (session, 5, library, [] { return true; }, [] (bool) {});
        x4Panel.setBounds (266, 236, 886, 544);
        x4Panel.refresh();
        auto* x4Stage = x4Panel.getStudioGateStage();
        expect (x4Stage != nullptr, "an X4's panel has the X4's stage");

        if (x4Stage == nullptr)
            return;

        x4Stage->getDisplay().setFramesForTests (x4BoardFrames());
        x4Panel.refresh();
        const auto target = gateTarget ("fx-x4-display-on");

        const auto compare = [&] (const juce::Image& t, const juce::String& name, juce::Rectangle<int> area, double limit)
        {
            const auto drawn = x4Panel.createComponentSnapshot (area - x4Panel.getPosition(), false, 1.0f);
            writeSnapshot (drawn, name);

            if (t.isValid())
            {
                const auto mean = meanDiffAt (t, area, drawn);
                logMessage (name + ": mean difference " + juce::String (mean, 2));
                expectLessThan (mean, limit, name);
            }
        };

        {
            const auto keys = inWindow (x4Stage->getModeKeys());
            expect (keys.getPosition() == juce::Point<int> (279, 270) && keys.getHeight() == 24, "the mode keys");
            expectWithinAbsoluteError (keys.getWidth(), 213, 5, "the mode keys' width: their words (JUCE's Inter is a little wider)");
            expectEquals (x4Stage->getWellBounds().translated (inWindow (*x4Stage).getX(), inWindow (*x4Stage).getY()).toString(),
                          juce::Rectangle<int> (279, 302, 860, 305).toString(), "the well grows");
            expectEquals (x4Stage->getKnobGroupBounds().translated (inWindow (*x4Stage).getX(), inWindow (*x4Stage).getY()).toString(),
                          juce::Rectangle<int> (279, 615, 860, 152).toString(), "the knob row's group");

            // The row's controls, each where it is drawn against where the board has it (their words make them a little wider).
            const auto compareControl = [&] (juce::Component& c, const juce::String& name, juce::Rectangle<int> boardRect, double limit)
            {
                const auto at = inWindow (c);
                const auto drawn = x4Panel.createComponentSnapshot (juce::Rectangle<int> (at.getX(), at.getY(), boardRect.getWidth(), boardRect.getHeight()) - x4Panel.getPosition(), false, 1.0f);
                writeSnapshot (drawn, name);
                // The board sits at fractional pixels (662.7): the best of the 1 px shifts.
                auto mean = 1.0e9;

                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx)
                        mean = std::min (mean, meanDiffAt (target, boardRect.translated (dx, dy), drawn));

                logMessage (name + ": mean difference " + juce::String (mean, 2));
                expectLessThan (mean, limit, name);
            };

            // Small text controls drawn by the kit's own buttons and fields: their 11-12 px words differ by
            // rasterisation from Chrome's (sub-pixel; DirectWrite on Windows more), so a looser bound than
            // the large areas (Windows CI: 11.0 for the modes, 13.2 for Look-ahead).
            if (target.isValid())
            {
                compareControl (x4Stage->getModeKeys(), "fx-x4-display-on-modes", { 279, 270, 40, 24 }, 15.0);
                compareControl (x4Stage->getKeyButton(), "fx-x4-display-on-key", { 537, 271, 118, 22 }, 15.0);
                compareControl (x4Stage->getKeyHighPass(), "fx-x4-display-on-hp", { 663, 271, 64, 22 }, 15.0);
                compareControl (x4Stage->getListenButton(), "fx-x4-display-on-listen", { 807, 273, 46, 18 }, 15.0);
                compareControl (x4Stage->getLookAheadButton(), "fx-x4-display-on-lookahead", { 870, 273, 76, 18 }, 15.0);
                compareControl (x4Stage->getLookAheadTime(), "fx-x4-display-on-time", { 954, 271, 52, 22 }, 15.0);
            }
            compare (target, "fx-x4-display-on-history", { 280, 303, 673, 303 }, 8.0);
            compare (target, "fx-x4-display-on-side", { 954, 303, 184, 303 }, 8.0);
            compare (target, "fx-x4-display-on-knobs", { 279, 615, 860, 152 }, 8.0);
            compare (target, "fx-x4-display-on-header", { 267, 237, 300, 25 }, 8.0);
            compare (target, "fx-x4-display-on-stage", { 266, 262, 886, 518 }, 8.0);
        }

        beginTest ("The X4's other looks against their targets (board X4Edit's states and history)");
        {
            struct Case
            {
                const char* target;
                std::map<juce::String, float> params;
                float floorDb;
                std::vector<GateDisplay::Frame> frames;
                bool history, on;
                std::function<void()> extra;
            };

            const auto reset = [&]
            {
                for (auto& p : x4->getParameters())
                    p->setValue (p->getSpec().defaultValue);

                x4->setEnabled (true);
            };

            const std::vector<Case> cases {
                { "fx-x4-display-expander", { { "mode", 1.0f }, { "ratio", 2.0f }, { "threshold", -55.0f }, { "range", -20.0f } }, -78.0f,
                  x4BoardFrames ("exp", -55.0, 6.0, 20.0, 0.5, 80.0, -20.0, 2.0), true, true, {} },
                { "fx-x4-display-smart", { { "mode", 3.0f }, { "smartOffset", 12.0f }, { "release", 60.485043f }, { "attack", 0.3f }, { "ratio", 2.0f } }, -78.0f,
                  x4BoardFrames ("gate", -66.0, 6.0, 20.0, 0.3, 60.485043, -90.0, 2.0), true, true, {} },
                { "fx-x4-display-smart-expander", { { "mode", 3.0f }, { "smartOffset", 6.0f }, { "release", 182.92203f }, { "smartCurve", 1.0f },
                                                     { "range", -15.0f }, { "key", 0.0f }, { "attack", 0.3f }, { "ratio", 2.0f } }, -60.0f,
                  x4BoardFrames ("exp", -54.0, 6.0, 20.0, 0.3, 182.92203, -15.0, 2.0, false), true, true, {} },
                { "fx-x4-display-lookahead", { { "lookahead", 1.0f } }, -78.0f, x4BoardFrames(), true, true, {} },
                // Off: asleep, so the board's history has no gain reduction (Range 0 dB runs it unchanged).
                { "fx-x4-display-off", {}, -78.0f, x4BoardFrames ("gate", -60.0, 6.0, 20.0, 0.5, 80.0, 0.0), true, false, {} },
                { "fx-x4-display-focus-knob", {}, -78.0f, x4BoardFrames(), false, true,
                  [&] { kit::clickFocus::take (x4Stage->getKnob (1)); } },
                { "fx-x4-display-hover-knob", {}, -78.0f, x4BoardFrames(), false, true,
                  [&] { x4Stage->getKnob (3).mouseEnter ({ juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                           &x4Stage->getKnob (3), &x4Stage->getKnob (3), juce::Time(), {}, juce::Time(), 0, false }); } },
                { "fx-x4-display-listen", {}, -78.0f, x4BoardFrames(), true, true,
                  [&] { x4Stage->getListenButton().setState (juce::Button::buttonDown); } },
                { "fx-x4-display-drag-threshold", { { "threshold", -52.0f } }, -78.0f, x4BoardFrames ("gate", -52.0), true, true,
                  [&] { x4Stage->getDisplay().onThresholdDragging (true); } },
            };

            for (const auto& c : cases)
            {
                reset();

                for (const auto& [id, v] : c.params)
                    x4->findParameter (id)->setValue (v);

                x4->setLearnedFloorDb (c.floorDb);
                x4->setEnabled (c.on);
                x4Stage->getDisplay().setFramesForTests (c.frames);
                x4Panel.refresh();

                if (c.extra != nullptr)
                    c.extra();

                const auto t = gateTarget (c.target);
                const juce::String name (c.target);

                if (c.history)
                    compare (t, name + "-history", { 280, 303, 673, 303 }, 8.0);

                compare (t, name + "-side", { 954, 303, 184, 303 }, 8.0);
                compare (t, name + "-knobs", { 279, 615, 860, 152 }, 8.0);

                if (kit::clickFocus::holder() != nullptr)
                    kit::clickFocus::release (*kit::clickFocus::holder());

                // Let go: the hover, Listen (and the engine's listen with it), the drag's readout.
                x4Stage->getKnob (3).mouseExit ({ juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                                  &x4Stage->getKnob (3), &x4Stage->getKnob (3), juce::Time(), {}, juce::Time(), 0, false });

                if (juce::String (c.target) == "fx-x4-display-listen")
                    expect (x4->isKeyListening(), "Listen held: the engine plays the key");

                x4Stage->getListenButton().setState (juce::Button::buttonNormal);
                expect (! x4->isKeyListening(), "let go: not listening");
                x4Stage->getDisplay().onThresholdDragging (false);
            }

            reset();
            x4->setLearnedFloorDb (-78.0f);
            x4Stage->getDisplay().setFramesForTests (x4BoardFrames());
            x4Panel.refresh();
        }

        beginTest ("The X4's words and greyed controls (README §5, §6; correction 2)");
        {
            const juce::String minus (juce::CharPointer_UTF8 ("\xe2\x88\x92"));
            const juce::StringArray values { minus + "60.0 dB", minus + "90 dB", "1:4.0", "0.50 ms", "20 ms", "80 ms", "6.0 dB", "10.0 ms" };

            for (int i = 0; i < StudioGateStage::numKnobs; ++i)
                expectEquals (x4Stage->getKnob (i).getValueText(), values[i]);

            expect (x4Stage->getKnob (2).isGreyed() && x4Stage->getKnob (2).getTooltip() == "Ratio is used in Expander mode", "Ratio greyed outside Expander");
            expect (! x4Stage->getKnob (6).isGreyed(), "Hysteresis is live in every mode");
            expect (x4Stage->getKnob (6).getTooltip().startsWith ("Hysteresis: how far below the threshold the level must fall before the gate closes (or a ducker lets go)"));
            expect (x4Stage->getLookAheadTime().isGreyed() && x4Stage->getLookAheadTime().getTooltip() == "Switch Look-ahead on first");
            expectEquals (x4Stage->getKeyHighPass().getText(), juce::String ("Off"));
            expectEquals (x4Stage->getKeyButton().getButtonText(), juce::String ("Guitar"));
            expect (x4Stage->getHelpText() == "Below the threshold it turns down by Range.");
            expect (x4Stage->getTransfer().getTitle() == "Transfer curve: Gate, threshold " + minus + "60 dB, range " + minus + "90 dB");
        }

        beginTest ("The X4's knobs: drag, keys after a click (0.5 dB, Shift 0.1), double-click resets; nothing by Tab");
        {
            auto& range = x4Stage->getKnob (1);
            expect (! range.getWantsKeyboardFocus(), "not in the Tab order");
            range.onChange (0.5f);
            expectWithinAbsoluteError (x4->findParameter ("range")->getValue(), -45.0f, 0.5f);
            range.keyPressed (juce::KeyPress (juce::KeyPress::upKey));
            expectWithinAbsoluteError (x4->findParameter ("range")->getValue(), -44.0f, 0.51f);
            range.onReset();
            expectWithinAbsoluteError (x4->findParameter ("range")->getValue(), -90.0f, 1.0e-3f);
            x4Panel.refresh();
            expectEquals (range.getValueText(), juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x92")) + "90 dB");
        }

        beginTest ("Modes: Expander lights Ratio; Smart shows the Smart curve pair and THRESH turns Threshold (Smart)");
        {
            x4Stage->getModeKeys().getSegmentButton (1)->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expectEquals (juce::roundToInt (x4->findParameter ("mode")->getValue()), 1);
            expect (! x4Stage->getKnob (2).isGreyed(), "Ratio live in Expander");
            expect (x4Panel.getTitle().isNotEmpty());
            x4Stage->getModeKeys().getSegmentButton (3)->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (x4Stage->getSmartCurve().isVisible(), "the Smart curve pair in Smart");
            expectEquals (x4Stage->knobParameter (0), juce::String ("smartOffset"));
            expectEquals (x4Stage->getKnob (0).getValueText(), juce::String ("9.0 dB"));
            expect (x4Stage->getKnob (2).isGreyed() && x4Stage->getKnob (2).getTooltip() == "Ratio is used when the Smart curve is Expander");
            x4Stage->getModeKeys().getSegmentButton (0)->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (! x4Stage->getSmartCurve().isVisible());
        }

        beginTest ("The smallest window (fx-x4-display-small): the row wraps (Look-ahead on a second line), the help hidden, the knobs closer");
        {
            x4Panel.setBounds (266, 236, 626, 364);
            x4Panel.refresh();
            const auto origin = inWindow (*x4Stage).getPosition();
            expectEquals (inWindow (x4Stage->getLookAheadButton()).getY(), 302 + 2, "Look-ahead on the second line");
            expectEquals (x4Stage->getWellBounds().translated (origin.x, origin.y).getY(), 332);
            expect (! x4Stage->isHelpShown(), "no help line at 720 px");
            expectEquals (x4Stage->getKnobGroupBounds().translated (origin.x, origin.y).toString(), juce::Rectangle<int> (279, 471, 600, 116).toString());
            x4Panel.setBounds (266, 236, 886, 544);
            x4Panel.refresh();
        }

        //======================================================================
        beginTest ("The X4, look Rack (board X4Rack, fx-x4-rack-on): the Look switch, kept on this computer");
        bool lookDisplay = true;
        x4Owner.reset();
        x4Owner = std::make_unique<BlockPanel> (*x4);
        auto& rackPanel = *x4Owner;
        window.addAndMakeVisible (rackPanel);
        rackPanel.setFxUnit (session, 5, library, [&] { return lookDisplay; }, [&] (bool d) { lookDisplay = d; });
        rackPanel.setBounds (266, 236, 886, 544);
        auto* rStage = rackPanel.getStudioGateStage();
        expect (rStage != nullptr && rackPanel.getLookButton (true) != nullptr);

        if (rStage == nullptr || rackPanel.getLookButton (true) == nullptr)
            return;

        rackPanel.getLookButton (true)->triggerClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        expect (! lookDisplay, "Rack kept on this computer");
        expect (rStage->getLook() == StudioGateStage::Look::rack && rStage->getRack()->isVisible());
        expect (rackPanel.getLookButton (true)->getToggleState() && ! rackPanel.getLookButton (false)->getToggleState());
        expect (x4->isDisplayActive(), "the rack's screen takes the feed");
        auto& rack = *rStage->getRack();
        rack.getDisplay().setFramesForTests (x4BoardFrames());
        rackPanel.refresh();

        const auto compareRack = [&] (const juce::Image& t, const juce::String& name, juce::Rectangle<int> area, double limit)
        {
            const auto drawn = rackPanel.createComponentSnapshot (area - rackPanel.getPosition(), false, 1.0f);
            writeSnapshot (drawn, name);

            if (t.isValid())
            {
                const auto mean = meanDiffAt (t, area, drawn);
                logMessage (name + ": mean difference " + juce::String (mean, 2));
                expectLessThan (mean, limit, name);
            }
        };

        {
            expectWithinAbsoluteError (rack.getScale(), 1.0f, 1.0e-4f);
            expectEquals ((rack.getFaceBounds().toNearestInt() + inWindow (rack).getPosition()).toString(), juce::Rectangle<int> (277, 281, 864, 477).toString());
            const auto t = gateTarget ("fx-x4-rack-on");
            compareRack (t, "fx-x4-rack-on-face", { 277, 281, 864, 477 }, 8.0);
            compareRack (t, "fx-x4-rack-on-header", { 267, 237, 884, 25 }, 8.0);
        }

        beginTest ("The X4's Rack looks against their targets");
        {
            struct Case
            {
                const char* target;
                std::map<juce::String, float> params;
                float floorDb;
                std::vector<GateDisplay::Frame> frames;
                std::function<void()> extra;
                bool on = true;
            };

            const auto reset = [&]
            {
                for (auto& p : x4->getParameters())
                    p->setValue (p->getSpec().defaultValue);

                x4->setEnabled (true);
                rack.setPage (StudioGateStage::Rack::Page::main);
                rack.setTransferShown (true);
            };

            const std::vector<Case> cases {
                { "fx-x4-rack-expander", { { "mode", 1.0f }, { "ratio", 2.0f }, { "threshold", -55.0f }, { "range", -20.0f } }, -78.0f,
                  x4BoardFrames ("exp", -55.0, 6.0, 20.0, 0.5, 80.0, -20.0, 2.0), {} },
                { "fx-x4-rack-smart", { { "mode", 3.0f }, { "smartOffset", 12.0f }, { "release", 60.485043f }, { "attack", 0.3f }, { "ratio", 2.0f } }, -78.0f,
                  x4BoardFrames ("gate", -66.0, 6.0, 20.0, 0.3, 60.485043, -90.0, 2.0), {} },
                { "fx-x4-rack-smart-expander", { { "mode", 3.0f }, { "smartOffset", 6.0f }, { "release", 182.92203f }, { "smartCurve", 1.0f },
                                                  { "range", -15.0f }, { "key", 0.0f }, { "attack", 0.3f }, { "ratio", 2.0f } }, -60.0f,
                  x4BoardFrames ("exp", -54.0, 6.0, 20.0, 0.3, 182.92203, -15.0, 2.0, false), {} },
                { "fx-x4-rack-key-page", { { "keyHp", 120.0f } }, -78.0f, x4BoardFrames(), [&] { rack.setPage (StudioGateStage::Rack::Page::key); } },
                { "fx-x4-rack-transfer-off", {}, -78.0f, x4BoardFrames(), [&] { rack.setTransferShown (false); } },
                { "fx-x4-rack-lookahead", { { "lookahead", 1.0f } }, -78.0f, x4BoardFrames(), {} },
                { "fx-x4-rack-listen", {}, -78.0f, x4BoardFrames(), [&] { rack.getListenKey().setState (juce::Button::buttonDown); } },
                { "fx-x4-rack-focus-encoder", {}, -78.0f, x4BoardFrames(), [&] { kit::clickFocus::take (rack.getEncoder (4)); } },
                { "fx-x4-rack-focus-threshold", {}, -78.0f, x4BoardFrames(), [&] { kit::clickFocus::take (rack.getThreshold()); } },
                { "fx-x4-rack-turn", { { "release", 240.0f } }, -78.0f, x4BoardFrames ("gate", -60.0, 6.0, 20.0, 0.5, 240.0), [&] { rack.getEncoder (4).onDragging (true); } },
                { "fx-x4-rack-off", {}, -78.0f, x4BoardFrames ("gate", -60.0, 6.0, 20.0, 0.5, 80.0, 0.0), {}, false },
            };

            for (const auto& c : cases)
            {
                reset();

                for (const auto& [id, v] : c.params)
                    x4->findParameter (id)->setValue (v);

                x4->setLearnedFloorDb (c.floorDb);
                x4->setEnabled (c.on);
                rack.getDisplay().setFramesForTests (c.frames);
                rackPanel.refresh();

                if (c.extra != nullptr)
                    c.extra();

                rackPanel.refresh();
                compareRack (gateTarget (c.target), juce::String (c.target) + "-face", { 277, 281, 864, 477 }, 8.0);

                if (kit::clickFocus::holder() != nullptr)
                    kit::clickFocus::release (*kit::clickFocus::holder());

                rack.getListenKey().setState (juce::Button::buttonNormal);
                rack.getEncoder (4).onDragging (false);
                expect (! x4->isKeyListening());
            }

            reset();
            x4->setLearnedFloorDb (-78.0f);
            rack.getDisplay().setFramesForTests (x4BoardFrames());
            rackPanel.refresh();
        }

        beginTest ("The Rack's keys and encoders edit the same parameters; its words");
        {
            rack.getModeKey (2).triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expectEquals (juce::roundToInt (x4->findParameter ("mode")->getValue()), 2, "DUCKER");
            rack.getModeKey (0).triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            rack.getEncoder (0).onChange (0.5f);
            expectWithinAbsoluteError (x4->findParameter ("range")->getValue(), -45.0f, 0.5f);
            rack.getEncoder (0).onReset();
            expectWithinAbsoluteError (x4->findParameter ("range")->getValue(), -90.0f, 1.0e-3f);
            expect (rack.getEncoder (1).isGreyed() && rack.getEncoder (1).numLit() == 0, "Ratio greyed outside Expander: its ring unlit");
            expect (! rack.getEncoder (5).isGreyed(), "HYST live (correction 2)");
            rack.getPageKey (StudioGateStage::Rack::Page::key).triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expectEquals (rack.encoderParameter (0), juce::String ("keyHp"));
            expect (rack.cellText (3).second == "OFF" && rack.getEncoder (3).isGreyed(), "LOOK-AHEAD OFF until switched on");
            rack.getEncoder (4).onChange (1.0f);
            expectEquals (juce::roundToInt (x4->findParameter ("detector")->getValue()), 1, "DETECTOR to RMS");
            rack.getDetectorKey (0).triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expectEquals (juce::roundToInt (x4->findParameter ("detector")->getValue()), 0, "PEAK");
            rack.getPageKey (StudioGateStage::Rack::Page::main).triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            rack.getOnKey().triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (! x4->isEnabled(), "ON turns it off");
            rack.getOnKey().triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (x4->isEnabled());
            expect (! rack.getModeKey (0).getWantsKeyboardFocus() && ! rack.getOnKey().getWantsKeyboardFocus(), "keys are mouse only");
        }

        beginTest ("The smallest window: the rack scales to fit the stage (as the S2, Adrian 10 Dec)");
        {
            rackPanel.setBounds (266, 236, 626, 364);
            rackPanel.refresh();
            logMessage ("rack small: scale " + juce::String (rack.getScale(), 3));
            expectWithinAbsoluteError (rack.getScale(), juce::jmin ((626.0f - 2.0f - 20.0f) / 864.0f, (364.0f - 26.0f - 18.0f) / 477.0f), 0.01f);
            rackPanel.setBounds (266, 236, 886, 544);
            rackPanel.getLookButton (false)->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (lookDisplay && rStage->getLook() == StudioGateStage::Look::display, "back to Display");
        }

        x4Owner.reset();

        beginTest ("The X4's key by name: an audio input with the device's name in brackets, an earlier block by type (correction 5, decision 40)");
        {
            expect (session.setGateKey (5, (int) StudioGateBlock::Key::audioInput, "Input 2"));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            playOneBlock (engine);
            auto* keyed = dynamic_cast<StudioGateBlock*> (engine.getChain()->getBlocks()[5].get());
            expect (keyed != nullptr);

            if (keyed != nullptr)
            {
                BlockPanel p (*keyed);
                p.getAudioInputs = [] { return std::vector<std::pair<juce::String, juce::String>> { { "Guitar", "Mic/Inst 1" }, { "Input 2", "Mic/Inst" } }; };
                p.setFxUnit (session, 5, library, [] { return true; }, [] (bool) {});
                expectEquals (p.keyDisplayName(), juce::String ("Input 2 (Mic/Inst)"));
                expectEquals (p.getStudioGateStage()->getKeyButton().getButtonText(), juce::String ("Input 2 (Mic/Inst)"), "the field names it so");
                p.getAudioInputs = [] { return std::vector<std::pair<juce::String, juce::String>> { { "Input 2", "Input 2" } }; };
                expectEquals (p.keyDisplayName(), juce::String ("Input 2"), "no brackets where the names agree");
            }

            expect (session.setGateKey (5, (int) StudioGateBlock::Key::block, session.getBlockId (4)));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            playOneBlock (engine);

            if (auto* byBlock = dynamic_cast<StudioGateBlock*> (engine.getChain()->getBlocks()[5].get()))
            {
                BlockPanel p (*byBlock);
                p.setFxUnit (session, 5, library, [] { return true; }, [] (bool) {});
                expectEquals (p.keyDisplayName(), juce::String ("Pedal Gate"), "the S2 before it, by its type");
            }

            expect (session.setGateKey (5, (int) StudioGateBlock::Key::guitar));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
        }

        beginTest ("The header's chips: Look-ahead (amber over this computer's limit), Link: leader off (README §5)");
        {
            auto* gate = dynamic_cast<StudioGateBlock*> (engine.getChain()->getBlocks()[5].get());
            expect (gate != nullptr);

            if (gate != nullptr)
            {
                gate->findParameter ("lookahead")->setValue (1.0f);
                bool over = false;
                juce::Component frame;
                frame.setBounds (0, 0, 1440, 900);
                auto hp = std::make_unique<BlockPanel> (*gate);
                frame.addAndMakeVisible (*hp);
                hp->isLatencyOverLimit = [&] { return over; };
                hp->setFxUnit (session, 5, library, [] { return true; }, [] (bool) {});
                hp->setBounds (266, 236, 886, 544);
                hp->refresh();

                const auto header = [&] (const char* target, const juce::String& name)
                {
                    const auto drawn = hp->createComponentSnapshot ({ 1, 1, 330, 25 }, false, 1.0f);
                    writeSnapshot (drawn, name);
                    const auto t = gateTarget (target);

                    if (t.isValid())
                    {
                        const auto mean = meanDiffAt (t, { 267, 237, 330, 25 }, drawn);
                        logMessage (name + ": mean difference " + juce::String (mean, 2));
                        expectLessThan (mean, 8.0, name);
                    }
                };

                header ("fx-x4-display-lookahead", "fx-x4-display-lookahead-header");
                over = true;
                hp->refresh();
                header ("fx-x4-display-lookahead-over", "fx-x4-display-lookahead-over-header");
                gate->findParameter ("lookahead")->setValue (0.0f);
                hp.reset();
            }

            // Link the X4 to the S2 before it, then switch the S2 off: the X4 runs on its own.
            expect (session.linkGate (5, session.getBlockId (4)));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            playOneBlock (engine);
            engine.getChain()->getBlocks()[4]->setEnabled (false);

            for (int i = 0; i < 40; ++i)   // past the bypass's 10 ms crossfade: asleep
                playOneBlock (engine);

            if (auto* follower = dynamic_cast<StudioGateBlock*> (engine.getChain()->getBlocks()[5].get()))
            {
                expect (follower->getLinkState() == GateBlock::LinkState::leaderOff, "the leader is off");
                juce::Component frame;
                frame.setBounds (0, 0, 1440, 900);
                BlockPanel lp (*follower);
                frame.addAndMakeVisible (lp);
                lp.setFxUnit (session, 5, library, [] { return true; }, [] (bool) {});
                lp.setBounds (266, 236, 886, 544);
                lp.refresh();
                const auto drawn = lp.createComponentSnapshot ({ 1, 1, 330, 25 }, false, 1.0f);
                writeSnapshot (drawn, "fx-x4-display-leader-off-header");

                if (const auto t = gateTarget ("fx-x4-display-leader-off"); t.isValid())
                {
                    const auto mean = meanDiffAt (t, { 267, 237, 330, 25 }, drawn);
                    logMessage ("fx-x4-display-leader-off header: mean difference " + juce::String (mean, 2));
                    expectLessThan (mean, 8.0, "Link: leader off in the header");
                }

                expect (lp.getStudioGateStage()->getKeyButton().getButtonText().startsWith ("From "), "a follower's key: from its leader");
            }

            engine.getChain()->getBlocks()[4]->setEnabled (true);
            expect (session.linkGate (5, {}));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
        }

        beginTest ("The inspectors: Linked to, Followers, Shared and Own, the noise floor, the X4's rows (fx-s2-on, -follower, fx-x4-display-smart)");
        {
            session.addBlock ("pedalGate", 6);
            pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain()->getBlocks().size() == 7; });
            expect (session.linkGate (6, session.getBlockId (4)));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            session.setBlockStomp (4, 1);
            session.setBlockStomp (5, 3);
            session.setBlockStomp (6, 2);
            playOneBlock (engine);

            auto& blocks = engine.getChain()->getBlocks();

            for (int i : { 4, 5, 6 })
                if (auto* g = dynamic_cast<GateBlock*> (blocks[(size_t) i].get()))
                    g->setLearnedFloorDb (-78.0f);

            blocks[4]->findParameter ("threshold")->setValue (4.0f);
            blocks[4]->findParameter ("decay")->setValue (3.0f);
            blocks[4]->findParameter ("detect")->setValue (1.0f);
            blocks[6]->findParameter ("threshold")->setValue (4.0f);
            blocks[6]->findParameter ("decay")->setValue (2.0f);
            blocks[6]->findParameter ("detect")->setValue (1.0f);

            for (int i = 0; i < 4; ++i)
                playOneBlock (engine);

            juce::Component frame;
            frame.setBounds (0, 0, 1440, 900);

            const auto shot = [&] (int index, const char* target, juce::Rectangle<int> area, double limit)
            {
                Inspector inspector (session);
                inspector.setPresetLibrary (&library);
                frame.addAndMakeVisible (inspector);
                // Taller than the board's 727: this patch has more assignments than the board's, and a
                // scroll bar would narrow the rows.
                inspector.setBounds (1160, 53, 272, 1200);
                inspector.setBlock (engine.getChain(), index);
                inspector.refresh();
                const auto drawn = inspector.createComponentSnapshot (area - inspector.getPosition(), false, 1.0f);
                const auto name = juce::String (target) + "-inspector";
                writeSnapshot (drawn, name);

                if (const auto t = gateTarget (juce::String (target).upToLastOccurrenceOf ("-params", false, false).isNotEmpty()
                                                   && juce::String (target).endsWith ("-params") ? juce::String (target).dropLastCharacters (7) : juce::String (target)); t.isValid())
                {
                    const auto mean = meanDiffAt (t, area, drawn);
                    logMessage (name + ": mean difference " + juce::String (mean, 2));
                    expectLessThan (mean, limit, name);
                }
            };

            // The leader: Linked to None, Followers LINK 1 Pedal Gate 2 with its note, Noise floor, Stomp 1.
            shot (4, "fx-s2-on", { 1160, 214, 272, 180 }, 8.0);
            // The follower: Linked to Pedal Gate 1, Shared, Own, Noise floor, Stomp 2; Threshold "4.0 · from Pedal Gate 1", LINK 1.
            shot (6, "fx-s2-follower", { 1160, 214, 272, 167 }, 8.0);
            shot (6, "fx-s2-follower-params", { 1160, 415, 272, 60 }, 10.0);   // two rows of text: Windows draws it a little differently

            // The X4 in Smart (High gain's values): Mode, Smart curve, Key, Key filter, Look-ahead, Stereo, Linked to, Noise floor, Stomp 3.
            auto* x4i = engine.getChain()->getBlocks()[5].get();
            for (const auto& [id, v] : std::initializer_list<std::pair<const char*, float>> { { "mode", 3.0f }, { "smartOffset", 12.0f }, { "release", 60.485043f },
                                                                                              { "attack", 0.3f }, { "ratio", 2.0f } })
                x4i->findParameter (id)->setValue (v);

            shot (5, "fx-x4-display-smart", { 1160, 158, 272, 296 }, 8.0);
            shot (5, "fx-x4-display-smart-params", { 1160, 483, 272, 210 }, 8.0);
        }

        beginTest ("The chain tiles: the S2 still at 0.4 with its link mark, the X4's rack tile; off; the leader off (fx-s2-tile-*, fx-x4-tile-*)");
        {
            ChainStrip strip (session);
            window.addAndMakeVisible (strip);
            strip.setBounds (266, 89, 1000, 139);
            strip.setChain (engine.getChain());
            strip.refresh();

            StudioGateTile* x4Tile = nullptr;
            std::vector<kit::PedalGateFace*> s2Faces;

            for (auto* c : strip.getChildren())
            {
                if (auto* t = dynamic_cast<StudioGateTile*> (c))
                    x4Tile = t;

                if (auto* f = dynamic_cast<kit::PedalGateFace*> (c))
                    s2Faces.push_back (f);
            }

            expect (x4Tile != nullptr && s2Faces.size() == 2, "the X4's rack tile and both S2s");

            if (x4Tile != nullptr && s2Faces.size() == 2)
            {
                bool self = true, children = true;
                x4Tile->getInterceptsMouseClicks (self, children);
                expect (! self && ! children, "the tile keeps the only click");
                expect (dynamic_cast<juce::TooltipClient*> (x4Tile) == nullptr && x4Tile->getWidth() == 151 && x4Tile->getHeight() == 84);
                expect (strip.linkMarkFor (4).number == "1" && strip.linkMarkFor (6).number == "1" && strip.linkMarkFor (5).number.isEmpty(),
                        "the leader and its follower: LINK 1");

                const auto shot = [&] (juce::Rectangle<int> tile, juce::Point<int> inTarget, const char* target, juce::Rectangle<int> part, double limit)
                {
                    strip.refresh();
                    const auto area = part.translated (tile.getX() - inTarget.x, tile.getY() - inTarget.y);
                    const auto drawn = strip.createComponentSnapshot (area, false, 1.0f);
                    writeSnapshot (drawn, target);

                    if (const auto t = gateTarget (juce::String (target).replace ("-mark", "")); t.isValid())
                    {
                        // The boards place tiles at fractional pixels (9.8): the best of the 1 px shifts.
                        auto mean = 1.0e9;

                        for (int dy = -1; dy <= 1; ++dy)
                            for (int dx = -1; dx <= 1; ++dx)
                                mean = std::min (mean, meanDiffAt (t, part.translated (dx, dy), drawn));

                        logMessage (juce::String (target) + ": mean difference " + juce::String (mean, 2));
                        expectLessThan (mean, limit, target);
                    }
                };

                const auto s2Tile = (s2Faces[0]->getFaceArea() + s2Faces[0]->getPosition().toFloat()).getSmallestIntegerContainer();
                expectEquals (s2Tile.getWidth(), 64);
                strip.selectBlock (0);

                // The leader: its face and link mark (fx-s2-tile-leader puts the tile at 10, 10).
                // The board's leader at the S2's defaults (Threshold 3, Decay 4). Only the tile and its mark
                // are compared: beside it are this chain's neighbours, not the board's.
                engine.getChain()->getBlocks()[4]->findParameter ("threshold")->setValue (3.0f);
                engine.getChain()->getBlocks()[4]->findParameter ("decay")->setValue (4.0f);
                shot (s2Tile, { 10, 10 }, "fx-s2-tile-leader", { 8, 8, 68, 88 }, 8.0);
                shot (s2Tile, { 10, 10 }, "fx-s2-tile-leader-mark", { 52, 2, 29, 18 }, 15.0);   // the mark (its neighbour's shadow behind it here)

                // The X4's tile: its art, print and LEDs (the mini history is the live feed's, the board's is simulated).
                const auto x4Bounds = x4Tile->getBounds();
                shot (x4Bounds, { 8, 8 }, "fx-x4-tile-on", { 8, 8, 151, 17 }, 8.0);
                shot (x4Bounds, { 8, 8 }, "fx-x4-tile-on", { 8, 68, 151, 24 }, 8.0);

                engine.getChain()->getBlocks()[5]->setEnabled (false);
                shot (x4Bounds, { 8, 8 }, "fx-x4-tile-off", { 8, 68, 151, 24 }, 8.0);
                engine.getChain()->getBlocks()[5]->setEnabled (true);

                // The leader off: the follower's mark amber.
                engine.getChain()->getBlocks()[4]->setEnabled (false);

                for (int i = 0; i < 40; ++i)
                    playOneBlock (engine);

                expect (strip.linkMarkFor (6).amber, "amber while the leader is off");
                engine.getChain()->getBlocks()[4]->setEnabled (true);

                for (int i = 0; i < 40; ++i)
                    playOneBlock (engine);

                expect (! strip.linkMarkFor (6).amber, "blue again");
            }

            window.removeChildComponent (&strip);
        }

        beginTest ("The Stage stomps: PEDAL GATE open and closed, STUDIO GATE off, OPEN live (fx-gate-stomps)");
        {
            auto* leader = dynamic_cast<GateBlock*> (engine.getChain()->getBlocks()[4].get());
            auto* x4 = engine.getChain()->getBlocks()[5].get();
            session.setBlockStomp (4, 1);
            session.setBlockStomp (6, 2);
            session.setBlockStomp (5, 3);
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            x4->setEnabled (false);

            const auto id = session.addLayout ("Gates", {});
            StageWidget stomps;
            stomps.type = StageWidgetType::stomps;
            stomps.x = 0;
            stomps.y = 4;
            stomps.width = 12;
            stomps.height = 8;
            session.setLayoutWidgets (id, { stomps });
            session.setDefaultLayout (id);
            pumpUntil (engine, [&] { return ! session.isBuilding(); });

            StageView view (engine, session);
            view.setBounds (0, 0, theme::size::referenceWidth, theme::size::referenceHeight);

            // The stomp tiles' left edges: the first row with runs of a tile's top border 80 px or longer
            // (on: #FF3B30, off: #3A3A3F), between the corners' curves.
            const auto tilesIn = [] (const juce::Image& drawn)
            {
                const auto isEdge = [] (juce::Colour c)
                {
                    const auto red = c.getRed() > 200 && c.getGreen() < 100 && c.getBlue() < 90;
                    const auto grey = std::abs (c.getRed() - 58) <= 2 && std::abs (c.getGreen() - 58) <= 2 && std::abs (c.getBlue() - 63) <= 2;
                    return red || grey;
                };
                std::vector<juce::Rectangle<int>> tiles;

                for (int y = 250; y < drawn.getHeight() && tiles.empty(); ++y)
                    for (int x = 0; x < 760; ++x)
                    {
                        int run = 0;

                        while (x + run < 760 && isEdge (drawn.getPixelAt (x + run, y)))
                            ++run;

                        if (run >= 80)
                            tiles.push_back ({ x - (112 - run) / 2, y, 112, 172 });

                        x += run;
                    }

                return tiles;
            };

            const auto shot = [&]
            {
                for (int i = 0; i < 3; ++i)
                    view.update ({});

                return view.createComponentSnapshot (view.getLocalBounds(), false, 1.0f);
            };

            const auto target = gateTarget ("fx-gate-stomps");
            const auto compare = [&] (const juce::Image& drawn, juce::Rectangle<int> tile, int index, const juce::String& what)
            {
                const auto crop = drawn.getClippedImage (tile);
                writeSnapshot (crop, "fx-gate-stomps-" + juce::String (index + 1));

                if (target.isValid())
                {
                    // The board's tiles at 15, 145, 275 (13 down); inside the tile (the stage's backdrop differs).
                    // The name and ON are the shared stomp tile's (stompNameTop, stompStateTop), which sit 2-4 px
                    // lower than the FX boards draw them (the G7's board too): the whole tile within 10, and
                    // what U2 adds (the OPEN line, Stomp n, the round foot: 62 down) within 8.
                    const auto best = [&] (juce::Rectangle<int> part)
                    {
                        auto mean = 1.0e9;

                        for (int dy = -1; dy <= 1; ++dy)
                            for (int dx = -1; dx <= 1; ++dx)
                                mean = std::min (mean, meanDiffAt (target, part.translated (15 + 130 * index + dx, 13 + dy),
                                                                   crop.getClippedImage (part)));

                        return mean;
                    };
                    const auto whole = best ({ 0, 0, 112, 172 }), added = best ({ 0, 62, 112, 110 });
                    logMessage ("fx-gate-stomps " + what + ": mean difference " + juce::String (whole, 2) + ", from the OPEN line down "
                                + juce::String (added, 2));
                    expectLessThan (whole, 10.0, what);
                    expectLessThan (added, 8.0, what + ": the OPEN line, Stomp n and the foot");
                }
            };

            // Loud: both S2s open (the follower shares the leader's detector).
            int phase = 0;

            for (int i = 0; i < 60; ++i)
                playLoudBlock (engine, phase);

            expect (leader != nullptr && leader->isOpen(), "the tone opens the gate");
            const auto open = shot();
            const auto tiles = tilesIn (open);
            expectEquals ((int) tiles.size(), 3, "three stomp tiles");

            if (tiles.size() == 3)
            {
                expectEquals (tiles[0].getHeight(), 172);
                compare (open, tiles[0], 0, "Stomp 1, open");

                // The LED lit: amber in the OPEN line (66 down, 8 px), left of the word.
                bool lit = false;

                for (int x = tiles[0].getX() + 20; x < tiles[0].getCentreX(); ++x)
                    lit = lit || open.getPixelAt (x, tiles[0].getY() + 73).getRed() > 240 && open.getPixelAt (x, tiles[0].getY() + 73).getGreen() > 160;

                expect (lit, "the OPEN LED lit");

                // Silence: closed, live (no rebuild of the stage).
                for (int i = 0; i < 200 && leader->isOpen(); ++i)
                    playOneBlock (engine);

                expect (! leader->isOpen(), "silence closes the gate");
                const auto closed = shot();
                compare (closed, tiles[1], 1, "Stomp 2, closed");
                compare (closed, tiles[2], 2, "Stomp 3, off");
            }

            x4->setEnabled (true);
            session.setBlockStomp (4, 0);
            session.setBlockStomp (6, 0);
            session.setBlockStomp (5, 0);
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
        }

        beginTest ("The Add block menu's Gate pair: enabled with an amp, one pick adds the linked pair (fx-gate-pair)");
        {
            ChainStrip strip (session);
            window.addAndMakeVisible (strip);
            strip.setBounds (266, 89, 1000, 139);
            strip.setChain (engine.getChain());
            strip.refresh();

            const auto findPair = [] (const juce::PopupMenu& menu)
            {
                std::optional<juce::PopupMenu::Item> found;

                for (juce::PopupMenu::MenuItemIterator it (menu, true); it.next();)
                    if (it.getItem().text == ChainStrip::gatePairText())
                        found = it.getItem();

                return found;
            };

            // Hidden until the rig test: the menu as it will be once the gates are offered.
            expect (findPair (strip.blockTypeMenu (0)).has_value() == isRigTestBuild(), "the Gate pair in the app's menu only in the rig-test build");
            strip.menuBlockTypes = [] { return getBlockTypes(); };

            const auto before = engine.getChain()->getBlocks().size();
            const auto pair = findPair (strip.blockTypeMenu (0));
            expect (pair.has_value() && pair->isEnabled, "the default patch has an amp: Gate pair enabled");

            if (pair.has_value() && pair->action != nullptr)
            {
                pair->action();
                pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain()->getBlocks().size() == before + 2; });
                expectEquals ((int) engine.getChain()->getBlocks().size(), (int) before + 2, "one pick: both gates");
                strip.setChain (engine.getChain());
                strip.refresh();

                // The pair goes around the amp: an S2 right before it, one right after it, one link group,
                // blue. Groups count in chain order, so the pair (first in the chain) is LINK 1 now and the
                // S2s linked before are LINK 2.
                const auto& blocks = engine.getChain()->getBlocks();
                int amp = -1;

                for (int i = 0; i < (int) blocks.size() && amp < 0; ++i)
                    if (blocks[(size_t) i]->getTypeId() == NamAmpBlock::typeId)
                        amp = i;

                expect (amp >= 1 && amp + 1 < (int) blocks.size(), "the amp between the pair");

                if (amp >= 1 && amp + 1 < (int) blocks.size())
                {
                    expect (blocks[(size_t) amp - 1]->getTypeId() == PedalGateBlock::typeId
                            && blocks[(size_t) amp + 1]->getTypeId() == PedalGateBlock::typeId, "a Pedal Gate on each side of the amp");
                    const auto first = strip.linkMarkFor (amp - 1), second = strip.linkMarkFor (amp + 1);
                    expect (first.number == "1" && second.number == "1" && ! first.amber && ! second.amber, "LINK 1, blue");

                    int otherGroup = 0;

                    for (int i = amp + 2; i < (int) blocks.size(); ++i)
                        otherGroup += strip.linkMarkFor (i).number == "2" ? 1 : 0;

                    expectEquals (otherGroup, 2, "the S2s linked before: LINK 2");
                }

                // Picked after another patch began to play: nothing is added to it (AUDIT-U2 item 2).
                const auto firstPatch = session.getActivePatchId();
                const auto stale = findPair (strip.blockTypeMenu (0));
                const auto other = session.addPatch ("Pair elsewhere");
                pumpUntil (engine, [&] { return ! session.isBuilding(); });
                session.selectPatch (other);
                pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain()->getBlocks().size() == 4; });
                const auto inOther = engine.getChain()->getBlocks().size();

                if (stale.has_value() && stale->action != nullptr)
                    stale->action();

                pumpUntil (engine, [&] { return ! session.isBuilding(); });
                expectEquals ((int) engine.getChain()->getBlocks().size(), (int) inOther, "the other patch untouched");
                session.selectPatch (firstPatch);
                pumpUntil (engine, [&]
                {
                    const auto& now = engine.getChain()->getBlocks();
                    return ! session.isBuilding() && now.size() > 8 && now[7]->getTypeId() == StudioGateBlock::typeId;
                });
                expect (session.deletePatch (other));
            }

            window.removeChildComponent (&strip);
        }

        beginTest ("Linked to: None, EARLIER GATES, the leader ticked; a pick after the patch changed under the open menu does nothing (fx-gate-linked-menu, step 8)");
        {
            // The chain now: S2 · amp · S2 (the pair) · cab · gate · EQ · S2 (6, leader) · X4 · S2 (8, follower).
            const auto firstPatch = session.getActivePatchId();
            const auto leaderId = session.getBlockId (6);
            expectEquals (session.getBlockRef (8, "linkTo"), leaderId, "the follower is linked to the S2 at 6");

            juce::Component frame;
            frame.setBounds (0, 0, 1440, 900);
            Inspector inspector (session);
            inspector.setPresetLibrary (&library);
            frame.addAndMakeVisible (inspector);
            inspector.setBounds (1160, 53, 272, 1200);
            inspector.setBlock (engine.getChain(), 8);
            inspector.refresh();

            const auto findLinkBox = [&]() -> juce::ComboBox*
            {
                std::function<juce::ComboBox* (juce::Component&)> find = [&] (juce::Component& c) -> juce::ComboBox*
                {
                    if (auto* box = dynamic_cast<juce::ComboBox*> (&c); box != nullptr && box->getTitle() == "Linked to")
                        return box;

                    for (auto* child : c.getChildren())
                        if (auto* found = find (*child))
                            return found;

                    return nullptr;
                };
                return find (inspector);
            };

            auto* box = findLinkBox();
            expect (box != nullptr && box->isVisible(), "Linked to in the follower's inspector");

            if (box != nullptr)
            {
                // The menu: None, the heading, then only the gates before this one (0, 2, 6 and the X4 at 7), the leader ticked.
                juce::StringArray items;
                juce::String heading;

                for (juce::PopupMenu::MenuItemIterator it (*box->getRootMenu()); it.next();)
                {
                    if (it.getItem().isSectionHeader)
                        heading = it.getItem().text;
                    else if (it.getItem().itemID != 0)
                        items.add (it.getItem().text);
                }

                expectEquals (heading, juce::String ("Earlier gates"));
                expectEquals (items.joinIntoString (", "), juce::String ("None, Pedal Gate 1, Pedal Gate 2, Pedal Gate 3, Studio Gate"),
                              "None and the four earlier gates, not this one");
                expectEquals (box->getText(), juce::String ("Pedal Gate 3"), "the leader (the third S2) shown, ticked when the menu opens");

                const auto pick = [&] (int itemId)
                {
                    box->setSelectedId (itemId, juce::sendNotification);   // what the menu's result does
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                    pumpUntil (engine, [&] { return ! session.isBuilding(); });
                };

                // The inspector on the rebuilt chain, once the engine plays it (slow Debug builds
                // take longer than one dispatch), showing the link as the patch has it.
                const auto reshow = [&] (int expectedId)
                {
                    const auto linked = session.getBlockRef (8, "linkTo").isNotEmpty();
                    pumpUntil (engine, [&]
                    {
                        const auto& now = engine.getChain()->getBlocks();
                        auto* g = now.size() > 8 ? dynamic_cast<GateBlock*> (now[8].get()) : nullptr;
                        return ! session.isBuilding() && g != nullptr
                            && (g->getLinkState() != GateBlock::LinkState::none) == linked;
                    });
                    inspector.setBlock (engine.getChain(), 8);
                    inspector.refresh();
                    box = findLinkBox();
                    expectEquals (box != nullptr ? box->getSelectedId() : -1, expectedId, "the box shows the patch's link");
                };

                // A pick on the menu as opened: None unlinks.
                box->showPopup();
                juce::PopupMenu::dismissAllActiveMenus();
                pick (1);
                expect (session.getBlockRef (8, "linkTo").isEmpty(), "None unlinks");

                // Linked again by the menu: the leader's item.
                reshow (1);
                box->showPopup();
                juce::PopupMenu::dismissAllActiveMenus();
                pick (4);   // None, then the gates at 0, 2, 6, 7
                expectEquals (session.getBlockRef (8, "linkTo"), leaderId, "the leader picked: linked");

                // The menu opens here; another patch (with its own gates) plays before the pick.
                reshow (4);
                box->showPopup();
                juce::PopupMenu::dismissAllActiveMenus();

                const auto other = session.addPatch ("Other gates");
                session.selectPatch (other);
                pumpUntil (engine, [&] { return ! session.isBuilding(); });

                // Shaped so that a pick resolved now would land: a linked S2 at 8 here too.
                for (int at = 4; at <= 8; ++at)
                {
                    session.addBlock ("pedalGate", at);
                    pumpUntil (engine, [&] { return ! session.isBuilding() && (int) engine.getChain()->getBlocks().size() == at + 1; });
                }

                expect (session.linkGate (8, session.getBlockId (4)));
                pumpUntil (engine, [&] { return ! session.isBuilding(); });
                expect (session.getBlockRef (8, "linkTo").isNotEmpty(), "the other patch's S2 at 8 linked");
                const auto blocksInOther = engine.getChain()->getBlocks().size();
                juce::StringArray linksBefore;

                for (int i = 0; i < (int) blocksInOther; ++i)
                    linksBefore.add (session.getBlockRef (i, "linkTo"));

                pick (1);   // the stale menu's None (would unlink the old patch's follower)
                pick (2);   // and an earlier gate

                for (int i = 0; i < (int) blocksInOther; ++i)
                    expectEquals (session.getBlockRef (i, "linkTo"), linksBefore[i], "the new patch untouched, block " + juce::String (i));

                session.selectPatch (firstPatch);
                pumpUntil (engine, [&]
                {
                    const auto& now = engine.getChain()->getBlocks();
                    return now.size() > 8 && now[7]->getTypeId() == StudioGateBlock::typeId;   // the first patch playing again
                });
                expectEquals (session.getBlockRef (8, "linkTo"), leaderId, "the old patch untouched too");
            }

            frame.removeChildComponent (&inspector);
        }

        beginTest ("Presets: the S2's four and the X4's eight in the code's order, user presets round trip, one folder each (fx-s2-preset-menu, fx-x4-display-preset-menu)");
        {
            // The chain: ... S2 (6) · X4 (7) · S2 (8).
            const auto dots = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6"));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            juce::String order;

            for (auto& b : engine.getChain()->getBlocks())
                order << b->getTypeId() << " ";

            auto& blocks = engine.getChain()->getBlocks();
            expect (blocks.size() > 8 && blocks[6]->getTypeId() == PedalGateBlock::typeId && blocks[7]->getTypeId() == StudioGateBlock::typeId, order);

            const auto menuFor = [&] (int index)
            {
                BlockPanel p (*engine.getChain()->getBlocks()[(size_t) index]);
                p.setFxUnit (session, index, library, [] { return true; }, [] (bool) {});
                int highlight = 0;
                return menuTexts (p.buildPresetMenu (highlight));
            };
            const auto userSection = [] (const juce::StringArray& texts)
            {
                juce::StringArray user;
                const auto from = texts.indexOf ("# Your presets");

                for (int i = from + 1; from >= 0 && i < texts.size() && ! texts[i].startsWith ("Save as new"); ++i)
                    user.add (texts[i]);

                return user;
            };

            // S2: High gain picked and ticked; three user presets saved here.
            expect (session.pickPreset (6, "factory:highGain", library));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });

            for (const auto* name : { "Quiet stage", "Church hall", "My chug" })
                expect (session.savePreset (6, name, library).wasOk(), name);

            expect (session.pickPreset (6, "factory:highGain", library));
            auto texts = menuFor (6);
            logMessage (texts.joinIntoString (" / "));
            const juce::StringArray s2Factory { "# Factory", "Clean / light hiss", "Single coils", "* High gain", "Djent tight" };

            for (int i = 0; i < s2Factory.size(); ++i)
                expectEquals (texts[i], s2Factory[i], "the S2's factory presets in the code's order");

            expectEquals (userSection (texts).joinIntoString (", "), juce::String ("Church hall, My chug, Quiet stage"), "Your presets, A-Z");
            expect (texts.contains ("Save as new preset" + dots));

            // X4: the eight, nothing ticked ("Preset: —").
            texts = menuFor (7);
            logMessage (texts.joinIntoString (" / "));
            const juce::StringArray x4Factory { "# Factory", "Clean / light hiss", "Single coils", "High gain", "Djent tight", "Ducking delay",
                                                "Ducking reverb", "Soft cleanup", "Ambient swell cleanup" };

            for (int i = 0; i < x4Factory.size(); ++i)
                expectEquals (texts[i], x4Factory[i], "the X4's factory presets in the code's order");

            // Round trips: a user preset brings its values back.
            blocks[6]->findParameter ("threshold")->setValue (7.0f);
            blocks[6]->findParameter ("decay")->setValue (2.0f);
            expect (session.savePreset (6, "Round trip", library).wasOk());
            blocks[6]->findParameter ("threshold")->setValue (1.0f);
            blocks[6]->findParameter ("decay")->setValue (9.0f);
            expect (session.pickPreset (6, "user:Round trip", library));
            expectWithinAbsoluteError (blocks[6]->findParameter ("threshold")->getValue(), 7.0f, 0.001f, "S2 Threshold back");
            expectWithinAbsoluteError (blocks[6]->findParameter ("decay")->getValue(), 2.0f, 0.001f, "S2 Decay back");

            blocks[7]->findParameter ("release")->setValue (250.0f);
            blocks[7]->findParameter ("threshold")->setValue (-52.0f);
            expect (session.savePreset (7, "Studio trip", library).wasOk());
            blocks[7]->findParameter ("release")->setValue (100.0f);
            blocks[7]->findParameter ("threshold")->setValue (-30.0f);
            expect (session.pickPreset (7, "user:Studio trip", library));
            expectWithinAbsoluteError (blocks[7]->findParameter ("release")->getValue(), 250.0f, 0.01f, "X4 Release back");
            expectWithinAbsoluteError (blocks[7]->findParameter ("threshold")->getValue(), -52.0f, 0.01f, "X4 Threshold back");

            // One folder per unit on this computer.
            const auto presetsFolder = library.getFolder();
            expect (presetsFolder.getChildFile ("pedalGate").getNumberOfChildFiles (juce::File::findFiles) == 4, "pedalGate: four files");
            expect (presetsFolder.getChildFile ("studioGate").getNumberOfChildFiles (juce::File::findFiles) == 1, "studioGate: one file");

            // After the switch-over the X4's type id is "gate": the same folder and the show's same copies.
            expect (library.exists ("gate", "Studio trip") && library.load ("gate", "Studio trip").has_value(), "the library under \"gate\"");
            expect (session.getShowPresets ("gate").count ("Studio trip") == 1, "the show's copy under \"gate\"");
            expect (presetTypeOf ("gate") == "studioGate" && presetTypeOf ("studioGate") == "studioGate" && presetTypeOf ("pedalGate") == "pedalGate");
            expect (! presetsFolder.getChildFile ("gate").exists(), "no second folder");

            // The ducking presets set Key to Block; which block stays the player's.
            expect (session.setGateKey (7, (int) StudioGateBlock::Key::guitar, {}));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            const auto keyBlockBefore = session.getBlockRef (7, "keyBlock");
            expect (session.pickPreset (7, "factory:duckDelay", library));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            expectEquals ((int) engine.getChain()->getBlocks()[7]->findParameter ("key")->getValue(), (int) StudioGateBlock::Key::block, "Key: Block");
            expectEquals (session.getBlockRef (7, "keyBlock"), keyBlockBefore, "the key block untouched by the preset");

            // A | B on a gate: the other set's values, the refs (link, key) stay the block's.
            const auto linkBefore = session.getBlockRef (8, "linkTo");
            expect (session.pickPreset (8, "factory:djentTight", library));
            expect (session.switchAB (8), "to B");
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            engine.getChain()->getBlocks()[8]->findParameter ("decay")->setValue (8.0f);
            expect (session.switchAB (8), "back to A");
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            expectWithinAbsoluteError (engine.getChain()->getBlocks()[8]->findParameter ("decay")->getValue(), 1.0f, 0.001f, "A: Djent tight's Decay");
            expect (session.switchAB (8), "to B again");
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            expectWithinAbsoluteError (engine.getChain()->getBlocks()[8]->findParameter ("decay")->getValue(), 8.0f, 0.001f, "B kept its Decay");
            expectEquals (session.getBlockRef (8, "linkTo"), linkBefore, "the link isn't part of A | B");
            expect (session.switchAB (8));
        }

        engine.audioDeviceStopped();

        beginTest ("The app: a patch rebuild with an X4 shown frees the old gate only after the views let go of it (AUDIT-U2 item 1)");
        {
            auto show = makeDefaultShow ("Gates");
            BlockModel s2, x4;
            s2.id = "s2";
            s2.type = PedalGateBlock::typeId;
            x4.id = "x4";
            x4.type = StudioGateBlock::typeId;
            auto& blocksInShow = show.patches[0].mainLane().blocks;
            blocksInShow.insert (blocksInShow.begin(), s2);   // a leader for the X4 to link to
            blocksInShow.push_back (x4);
            const auto folder = temp.getChildFile ("App gates");
            expect (ShowFolder::create (folder, show).wasOk());

            AppSettings settings (temp.getChildFile ("App settings"));
            settings.setLastShowFolder (folder);
            const auto setup = boardDeviceSetup();
            settings.setAudioDeviceState (&setup);

            const auto pumpFor = [] (int ms)
            {
                const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) ms;

                while (juce::Time::getMillisecondCounter() < end)
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
            };

            MainComponent main (settings, std::make_unique<BoardDeviceType>());
            main.setBounds (0, 0, 1440, 900);
            pumpFor (1500);

            auto* chain = main.getChainStrip() != nullptr ? main.getChainStrip()->getChain() : nullptr;
            int at = -1;

            for (int i = 0; chain != nullptr && i < (int) chain->getBlocks().size(); ++i)
                if (chain->getBlocks()[(size_t) i]->getTypeId() == StudioGateBlock::typeId)
                    at = i;

            expect (at >= 0, "the X4 plays");

            // The X4 shown twice: its chain tile and, selected, its block stage's display.
            main.getChainStrip()->selectBlock (at);
            pumpFor (500);
            expect (dynamic_cast<StudioGateStage*> (findChildOfType<StudioGateStage> (main)) != nullptr, "the X4's block stage is shown");
            expect (GateFeed::numFeeds() >= 1, "the tile and the display read a feed");
            const auto outlived = GateFeed::numOutlivedGates();
            const auto leaderId = main.getSession().getBlockId (0);

            // Rebuilds of the playing patch through linkGate (linked, unlinked, ...) and the key: some
            // played out, then a quick run, so chains are swapped out and freed within a tick or two.
            // The timer's order frees the old chain only after the tile and the stage let go of it.
            for (int i = 0; i < 12; ++i)
            {
                if (i % 3 == 2)
                    expect (main.getSession().setGateKey (at, (int) (i % 2 == 0 ? StudioGateBlock::Key::guitar : StudioGateBlock::Key::input), {}));
                else
                    expect (main.getSession().linkGate (at, i % 3 == 0 ? leaderId : juce::String()), "link " + juce::String (i));

                pumpFor (i < 3 ? 800 : 15 + 10 * (i % 4));
            }

            pumpFor (1500);

            expectEquals (GateFeed::numOutlivedGates(), outlived, "no view touched a freed gate");
            expect (main.getChainStrip()->getChain() != chain, "the strip holds the rebuilt chain");
        }
    }
};

static GateStageTests gateStageTests;

} // namespace encore::test
