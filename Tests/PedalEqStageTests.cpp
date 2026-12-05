// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
//
// U1 step 6: the G7 in the block stage, its header (Preset ▾, A | B, Curve,
// the CPU text, NOT HERE / OFF), the preset menu and its dialogs, drawn
// against the targets (docs/design/reference/fx-g7-README.md §4, §5).

#include "FakeDevice.h"
#include "TestSignals.h"
#include "UiSnapshot.h"

#include "engine/blocks/PedalEqBlock.h"
#include "session/PresetLibrary.h"
#include "session/ShowSession.h"
#include "ui/BlockPanel.h"
#include "ui/ChainStrip.h"
#include "ui/Inspector.h"
#include "ui/StageView.h"
#include "ui/FxPresets.h"
#include "ui/PedalEqStage.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/FocusRings.h"
#include "ui/theme/EncoreFonts.h"
#include "ui/theme/Paint.h"

namespace encore::test
{

namespace
{
    juce::Image stageTarget (const juce::String& name)
    {
        return juce::ImageFileFormat::loadFrom (juce::File (ENCORE_SOURCE_ROOT "/docs/design/reference/target").getChildFile (name + ".png"));
    }

    /** ui-compare.py's score: mean RGB difference of `drawn` (its origin at
        area's top left) against `area` of the target. */
    double meanDiff (const juce::Image& target, juce::Rectangle<int> area, const juce::Image& drawn)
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

    juce::StringArray menuTexts (const juce::PopupMenu& menu)
    {
        juce::StringArray texts;

        for (juce::PopupMenu::MenuItemIterator it (menu); it.next();)
        {
            const auto& item = it.getItem();
            texts.add ((item.isSectionHeader ? "# " : item.isTicked ? "* " : ! item.isEnabled ? "- " : "") + item.text
                       + (item.shortcutKeyDescription.isNotEmpty() ? " | " + item.shortcutKeyDescription : juce::String()));
        }

        return texts;
    }
}

class PedalEqStageTests final : public juce::UnitTest
{
public:
    PedalEqStageTests() : juce::UnitTest ("Pedal EQ stage (U1)", "Encore") {}

    static void playOneBlock (AudioEngine& engine)
    {
        std::vector<float> in ((size_t) blockSize, 0.0f), outL ((size_t) blockSize), outR ((size_t) blockSize);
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
                              .getChildFile ("encore-g7stage-" + juce::String (juce::Random::getSystemRandom().nextInt()));
        temp.createDirectory();
        const juce::ScopeGuard cleanUp { [temp] { temp.deleteRecursively(); } };

        FakeDevice device;
        AudioEngine engine;
        engine.audioDeviceAboutToStart (&device);

        beginTest ("A show with a G7 on Mid push, its block stage in a 1440 x 900 window");
        PresetLibrary library (temp.getChildFile ("presets"));
        ShowSession session (engine);
        expect (session.newShow (temp.getChildFile ("Stage.encore"), "Stage").wasOk());
        pumpUntil (engine, [&] { return ! session.isBuilding(); });
        session.addBlock ("pedalEq", 4);
        pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain() != nullptr && engine.getChain()->getBlocks().size() == 5; });
        auto* g7 = dynamic_cast<PedalEqBlock*> (engine.getChain()->getBlocks()[4].get());
        expect (g7 != nullptr);

        if (g7 == nullptr)
            return;

        expect (session.pickPreset (4, "factory:midPush", library));

        // The window the targets show: 1440 x 900, the block stage at (266, 236).
        juce::Component window;
        window.setBounds (0, 0, 1440, 900);
        auto panelOwner = std::make_unique<BlockPanel> (*g7);   // goes before the patch is rebuilt (the inspector test)
        auto& panel = *panelOwner;
        panel.getExpressionPedal = [] (const juce::String& id) { return id == "g800" ? 2 : 0; };
        window.addAndMakeVisible (panel);
        bool curveSetting = true;
        int curveSaves = 0;
        panel.setFxUnit (session, 4, library, [&] { return curveSetting; }, [&] (bool shown) { curveSetting = shown; ++curveSaves; });
        panel.setBounds (266, 236, 886, 544);
        panel.refresh();

        const auto compare = [this, &panel] (const juce::String& target, juce::Rectangle<int> area, const juce::String& what, double limit)
        {
            const auto drawn = panel.createComponentSnapshot (area - panel.getPosition(), false, 1.0f);
            writeSnapshot (drawn, target + "-" + what);
            const auto image = stageTarget (target);
            expect (image.isValid(), target);

            if (! image.isValid())
                return;

            const auto mean = meanDiff (image, area, drawn);
            logMessage (target + " " + what + ": mean difference " + juce::String (mean, 2));
            expectLessThan (mean, limit, target + " " + what);
        };

        const juce::Rectangle<int> header (266, 236, 886, 26);

        beginTest ("The header: Pedal EQ · G7 · DSP only, Preset: Mid push ▾, A | B, Curve, the CPU text, Load capture…");
        {
            expectEquals (panel.getPresetButton()->getButtonText(), juce::String ("Preset: Mid push"));
            expect (panel.getAButton()->getToggleState() && ! panel.getBButton()->getToggleState(), "A plays");
            expect (panel.getCurveButton()->getToggleState(), "the curve shows");

            // The target's buttons (fx-g7-on.json), in the window.
            const auto at = [&panel] (juce::Component* c) { return c->getBounds() + panel.getPosition(); };
            logMessage ("Preset " + at (panel.getPresetButton()).toString() + "  A " + at (panel.getAButton()).toString()
                        + "  B " + at (panel.getBButton()).toString() + "  Curve " + at (panel.getCurveButton()).toString());
            expectWithinAbsoluteError (at (panel.getCurveButton()).getRight(), 985, 2);
            expectWithinAbsoluteError (at (panel.getAButton()).getX(), 887, 1);
            expectWithinAbsoluteError (at (panel.getBButton()).getRight(), 933, 1);

            compare ("fx-g7-on", header, "header", 6.0);
        }

        beginTest ("The stage: the curve above the pedal at 1.8, both standing on the stage's bottom");
        {
            // The board's values (fx-g7-README §1; the engine's own Mid push differs, see PedalEqUiTests).
            const std::pair<const char*, float> board[] { { "g100", 0.0f }, { "g200", 1.0f }, { "g400", 3.0f }, { "g800", 6.0f },
                                                          { "g1k6", 4.0f }, { "g3k2", 1.0f }, { "g6k4", -1.0f }, { "level", 2.0f } };

            for (const auto& [id, db] : board)
                g7->findParameter (id)->setValue (db);

            panel.refresh();
            auto* stage = panel.getPedalEqStage();
            expect (stage != nullptr);

            if (stage == nullptr)
                return;

            expectWithinAbsoluteError (stage->getFaceScale(), theme::fx::g7::stageScale, 1.0e-4f);
            const auto curveAt = stage->getCurve().getBounds().translated (panel.getX() + stage->getX(), panel.getY() + stage->getY());
            expectEquals (curveAt.toString(), juce::Rectangle<int> (409, 270, 600, 104).toString());
            expect (panel.getPresetButton()->getButtonText().contains ("(edited)"), "the board's values aren't the engine's Mid push");

            compare ("fx-g7-on", { 267, 263, 884, 516 }, "stage", 6.0);
            session.pickPreset (4, "factory:midPush", library);
            panel.refresh();
        }

        beginTest ("Curve off: the pedal alone, the choice kept on this computer");
        {
            panel.getCurveButton()->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (! curveSetting && curveSaves == 1, "the setting saved");
            expect (! panel.getPedalEqStage()->getCurve().isVisible());
            compare ("fx-g7-curve-hidden", { 267, 263, 884, 516 }, "stage", 6.0);

            panel.getCurveButton()->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (curveSetting && panel.getPedalEqStage()->getCurve().isVisible());
        }

        beginTest ("B plays: B pressed; Off: the OFF chip after the label, no CPU text and no separator");
        {
            expect (session.switchAB (4));
            panel.refresh();
            expect (panel.getBButton()->getToggleState() && ! panel.getAButton()->getToggleState());
            expect (session.switchAB (4));
            panel.refresh();

            g7->setEnabled (false);
            panel.refresh();
            compare ("fx-g7-off", header, "header", 6.0);
            g7->setEnabled (true);
            panel.refresh();

            // The show's capture isn't here: DSP only, NOT HERE 8 px after the label, its tooltip.
            g7->setRequestedFile (temp.getChildFile ("Buffer 9V.nam").getFullPathName());
            panel.refresh();
            compare ("fx-g7-capture-missing", header, "header", 6.0);
            g7->setRequestedFile ({});
            panel.refresh();
        }

        beginTest ("A / B as the boards (fx-ab): the pair 46 x 20, the playing one pressed; right-click copies");
        {
            // The pair with its border, 46 x 20 (fx-g7-on: at 886.6, 239).
            const auto pair = [&panel]
            {
                const auto a = panel.getAButton()->getBounds(), b = panel.getBButton()->getBounds();
                return a.getUnion (b);
            };
            expectEquals (pair().getWidth(), 46);
            expectEquals ((pair() + panel.getPosition()).toString(), juce::Rectangle<int> (887, 239, 46, 20).toString());   // the board's 886.6

            // In the header, as fx-g7-on (A plays) and fx-g7-b draw it; fx-ab has the same pair on the board's backdrop.
            const auto abShot = [&] (const juce::String& target, const juce::String& what)
            {
                panel.refresh();
                const auto drawn = panel.createComponentSnapshot (pair(), false, 1.0f);
                writeSnapshot (drawn, "fx-ab-" + what);
                const auto image = stageTarget (target);

                if (image.isValid())
                {
                    // The board lays the pair at x 886.6: the better of the two whole-pixel places.
                    const auto area = pair() + panel.getPosition();
                    const auto mean = juce::jmin (meanDiff (image, area, drawn), meanDiff (image, area.translated (-1, 0), drawn));
                    logMessage (target + " A | B (" + what + "): mean difference " + juce::String (mean, 2));
                    // A 46 x 20 crop of two letters, where a fraction of a pixel moves every
                    // edge (the whole header is under 5): 10 here (8.2-9.0 on Linux and Windows).
                    expectLessThan (mean, 10.0, target + " " + what);
                }
            };

            abShot ("fx-g7-on", "a-plays");
            expect (session.switchAB (4));
            abShot ("fx-g7-b", "b-plays");
            expect (session.switchAB (4));
            panel.refresh();

            // A click on the one not playing switches; on the playing one, nothing.
            panel.getAButton()->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (! session.isBPlaying (4), "A was playing: still A");
            panel.getBButton()->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (session.isBPlaying (4), "B plays");
            expect (panel.getBButton()->getToggleState() && ! panel.getAButton()->getToggleState());
            panel.getAButton()->triggerClick();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (! session.isBPlaying (4));
        }

        beginTest ("The smallest window (1180 x 720): the pedal scales to fit, about 0.96");
        {
            panel.setBounds (266, 236, 626, 364);
            panel.refresh();
            logMessage ("small: scale " + juce::String (panel.getPedalEqStage()->getFaceScale(), 3));
            expectWithinAbsoluteError (panel.getPedalEqStage()->getFaceScale(), 0.96f, 0.02f);
            compare ("fx-g7-small", { 266, 236, 626, 364 }, "stage", 7.0);
            panel.setBounds (266, 236, 886, 544);
        }

        beginTest ("The preset menu: FACTORY with the picked one ticked, Your presets, Save as new preset…");
        {
            int highlight = 0;
            auto texts = menuTexts (panel.buildPresetMenu (highlight));
            logMessage (texts.joinIntoString (" / "));
            expect (texts.contains ("* Mid push"));
            expect (texts.contains ("- No presets saved yet"));
            expect (texts.contains (juce::String (juce::CharPointer_UTF8 ("Save as new preset\xe2\x80\xa6"))));
            expectEquals (highlight, 0, "not edited: nothing highlighted");

            g7->findParameter ("g800")->setValue (2.0f);
            texts = menuTexts (panel.buildPresetMenu (highlight));
            expect (highlight != 0, "edited: Save as new preset… highlighted");
            expect (texts.contains (juce::String (juce::CharPointer_UTF8 ("Back to \xe2\x80\x9cMid push\xe2\x80\x9d"))));
            session.backToPreset (4);
            panel.refresh();
        }

        beginTest ("The Save preset dialog: drawn as the target, Enter saves, Esc cancels; a taken name greys Rename");
        {
            juce::String answer = "unset";
            auto dialog = std::make_unique<fxPresets::Dialog> (fxPresets::Dialog::Kind::save, "Pedal EQ", "Mid push 2", nullptr,
                                                               [&] (juce::String a) { answer = a; });
            window.addAndMakeVisible (dialog->getOverlay());
            dialog->getOverlay().setBounds (window.getLocalBounds());
            const auto frame = dialog->getFrame().getBounds() + dialog->getOverlay().getPosition();
            logMessage ("save dialog frame " + frame.toString());

            expectEquals (frame.toString(), juce::Rectangle<int> (499, 340, 442, 181).toString());
            dialog->getNameField()->grabKeyboardFocus();
            const auto drawn = window.createComponentSnapshot (frame, false, 1.0f);
            writeSnapshot (drawn, "fx-g7-save-preset-dialog");
            const auto target = stageTarget ("fx-g7-save-preset");

            if (target.isValid())
            {
                const auto mean = meanDiff (target, { 499, 340, 442, 181 }, window.createComponentSnapshot ({ 499, 340, 442, 181 }, false, 1.0f));
                logMessage ("fx-g7-save-preset dialog: mean difference " + juce::String (mean, 2));
                expectLessThan (mean, 9.0, "save dialog");   // the board draws the field's focus ring; a window-less test can't focus it
            }

            expectEquals (dialog->getNameField()->getText(), juce::String ("Mid push 2"));
            dialog->confirm();
            expectEquals (answer, juce::String ("Mid push 2"));
            window.removeChildComponent (&dialog->getOverlay());

            auto cancelled = std::make_unique<fxPresets::Dialog> (fxPresets::Dialog::Kind::remove, "Pedal EQ", "My lead", nullptr,
                                                                  [&] (juce::String a) { answer = a; });
            cancelled->cancel();
            expectEquals (answer, juce::String(), "Esc / Cancel answers nothing");

            using Use = fxPresets::Dialog::NameUse;
            auto rename = std::make_unique<fxPresets::Dialog> (fxPresets::Dialog::Kind::rename, "Pedal EQ", "My lead",
                                                               [] (const juce::String& n) { return n == "Tour clean" ? Use::preset : n == "Scoop" ? Use::factory : Use::free; },
                                                               [&] (juce::String a) { answer = a; });
            rename->getNameField()->setText ("Tour clean", true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);   // TextEditor tells its listeners async
            expect (! rename->getPrimary().isEnabled(), "a taken name: Rename disabled");
            rename->getNameField()->setText ("Tour clean 2", true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (rename->getPrimary().isEnabled());
            rename->getNameField()->setText ("scoop", true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (rename->getPrimary().isEnabled(), "the use test is the caller's (it ignores case)");

            // Save: a preset's name is allowed (it asks to replace after); a factory name isn't.
            auto save = std::make_unique<fxPresets::Dialog> (fxPresets::Dialog::Kind::save, "Pedal EQ", "Lead",
                                                             [] (const juce::String& n) { return n == "Tour clean" ? Use::preset : n == "Scoop" ? Use::factory : Use::free; },
                                                             [] (juce::String) {});
            save->getNameField()->setText ("Tour clean", true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (save->getPrimary().isEnabled(), "Save under a preset's name: asks to replace after");
            save->getNameField()->setText ("Scoop", true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (! save->getPrimary().isEnabled(), "Save under a factory preset's name: refused");
        }

        beginTest ("The preset actions run through their dialogs: save as new, a taken name asks to replace, rename, keep, delete");
        {
            const fxPresets::Target target { session, 4, library, [&engine]() -> Block* { return engine.getChain()->getBlocks()[4].get(); }, nullptr };

            // The dialog on top of the window: type a name and press Enter, or click a button.
            const auto answer = [&window] (const juce::String& typed, const juce::String& button)
            {
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                auto* overlay = window.getChildComponent (window.getNumChildComponents() - 1);

                if (overlay == nullptr)
                    return false;

                std::function<juce::Component* (juce::Component&, std::function<bool (juce::Component&)>)> find;
                find = [&find] (juce::Component& c, std::function<bool (juce::Component&)> is) -> juce::Component*
                {
                    if (is (c))
                        return &c;

                    for (auto* child : c.getChildren())
                        if (auto* found = find (*child, is))
                            return found;

                    return nullptr;
                };

                if (typed.isNotEmpty())
                {
                    auto* editor = dynamic_cast<juce::TextEditor*> (find (*overlay, [] (juce::Component& c) { return dynamic_cast<juce::TextEditor*> (&c) != nullptr; }));

                    if (editor == nullptr)
                        return false;

                    editor->setText (typed, true);
                    juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
                }

                auto* b = dynamic_cast<juce::Button*> (find (*overlay, [&button] (juce::Component& c)
                                                            { auto* tb = dynamic_cast<juce::TextButton*> (&c); return tb != nullptr && tb->getButtonText() == button; }));

                if (b == nullptr)
                    return false;

                b->triggerClick();
                juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
                return true;
            };

            const auto children = window.getNumChildComponents();
            fxPresets::run (panel, target, { fxPresets::Action::saveNew, {} });
            expect (answer ("My lead", "Save"), "the Save dialog");
            expectEquals (window.getNumChildComponents(), children, "the dialog went");
            expect (library.exists ("pedalEq", "My lead"));
            expectEquals (session.getBlockPreset (4), juce::String ("user:My lead"));

            fxPresets::run (panel, target, { fxPresets::Action::saveNew, {} });
            expect (answer ("my lead", "Save"), "Save under a taken name");
            expect (answer ({}, "Replace"), "asks to replace first");
            expect (library.exists ("pedalEq", "my lead") || library.exists ("pedalEq", "My lead"));

            fxPresets::run (panel, target, { fxPresets::Action::rename, fxPresets::pickedName (session, 4, *engine.getChain()->getBlocks()[4]) });
            expect (answer ("Lead 2", "Rename"), "the Rename dialog");
            expect (library.exists ("pedalEq", "Lead 2") && ! library.exists ("pedalEq", "My lead"));
            expectEquals (session.getBlockPreset (4), juce::String ("user:Lead 2"));

            // A user preset, edited: Save changes (highlighted), Save as new, Back, Rename, Delete (fx-g7-preset-menu-user).
            {
                engine.getChain()->getBlocks()[4]->findParameter ("g200")->setValue (5.0f);
                int highlight = 0;
                const auto texts = menuTexts (panel.buildPresetMenu (highlight));
                logMessage (texts.joinIntoString (" / "));
                const auto q = [] (const char* preset) { return juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x9c")) + preset + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x9d")); };
                const auto dots = juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6"));
                expect (texts.contains ("Save changes to " + q ("Lead 2")));
                expect (texts.contains ("Save as new preset" + dots));
                expect (texts.contains ("Back to " + q ("Lead 2")));
                expect (texts.contains ("Rename " + q ("Lead 2") + dots));
                expect (texts.contains ("Delete " + q ("Lead 2") + dots));
                expect (highlight != 0, "Save changes highlighted");
                session.backToPreset (4);
            }

            fxPresets::run (panel, target, { fxPresets::Action::remove, "Lead 2" });
            expect (answer ({}, "Cancel"), "Cancel deletes nothing");
            expect (library.exists ("pedalEq", "Lead 2"));
            fxPresets::run (panel, target, { fxPresets::Action::remove, "Lead 2" });
            expect (answer ({}, "Delete"), "the Delete dialog");
            expect (! library.exists ("pedalEq", "Lead 2"), "gone from this computer");

            // "Lead 2" is now only in this show: Save under it asks to replace too (Cancel here).
            fxPresets::run (panel, target, { fxPresets::Action::saveNew, {} });
            expect (answer ("Lead 2", "Save"), "Save under a preset only in this show");
            expect (answer ({}, "Cancel"), "asks to replace first");
            expect (! library.exists ("pedalEq", "Lead 2"), "Cancel saved nothing");
            expectEquals (window.getNumChildComponents(), children);

            // A factory preset's name: Save stays off; Cancel.
            fxPresets::run (panel, target, { fxPresets::Action::saveNew, {} });
            expect (answer ("Scoop", "Save"), "the Save dialog");
            expect (window.getNumChildComponents() == children + 1, "Save is off: the dialog stays");
            expect (answer ({}, "Cancel"));
            expect (! library.exists ("pedalEq", "Scoop"));
            expectEquals (window.getNumChildComponents(), children);

            // The show keeps its copy: it's now "in this show", and Keep puts it back.
            int highlight = 0;
            const auto texts = menuTexts (panel.buildPresetMenu (highlight));
            logMessage (texts.joinIntoString (" / "));
            fxPresets::run (panel, target, { fxPresets::Action::keep, "Lead 2" });
            expect (library.exists ("pedalEq", "Lead 2"), "kept on this computer again");
            expectEquals (window.getNumChildComponents(), children);
            session.pickPreset (4, "factory:midPush", library);
        }

        beginTest ("The inspector: FX Unit · Pedal EQ · G7, Preset, Q, Input, Character, Load capture…, the setup choices, parameters from zero");
        {
            window.removeChildComponent (&panel);
            panelOwner.reset();   // its block goes with the rebuild
            session.setBlockStomp (4, 2);
            session.setExpression (4, "g800", 2);
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
            auto* eq = dynamic_cast<PedalEqBlock*> (engine.getChain()->getBlocks()[4].get());
            expect (eq != nullptr);

            if (eq == nullptr)
                return;

            const std::pair<const char*, float> board[] { { "g100", 0.0f }, { "g200", 1.0f }, { "g400", 3.0f }, { "g800", 6.0f },
                                                          { "g1k6", 4.0f }, { "g3k2", 1.0f }, { "g6k4", -1.0f }, { "level", 2.0f } };
            for (const auto& [id, db] : board)
                eq->findParameter (id)->setValue (db);

            Inspector inspector (session);
            inspector.setPresetLibrary (&library);
            window.addAndMakeVisible (inspector);
            inspector.setBounds (1160, 53, 272, 727);
            inspector.setBlock (engine.getChain(), 4);
            inspector.refresh();

            // The Supply row (Adrian, 5 Dec, after the package) sits under Real pedal
            // clipping: the boards' rows from Quality on are 28 px lower here. So the
            // part down to Real pedal clipping is compared in place, the rest moved.
            constexpr int supplyRowTop = 318, supplyRowH = 28;   // in the window (Real pedal clipping ends at 318)

            const auto shot = [&] (const juce::String& target, juce::Rectangle<int> area, double limit)
            {
                inspector.refresh();
                const auto drawn = inspector.createComponentSnapshot ((area - inspector.getPosition()).withHeight (area.getHeight() + supplyRowH), false, 1.0f);
                writeSnapshot (drawn, target + "-inspector");
                const auto image = stageTarget (target);

                if (image.isValid())
                {
                    const auto top = area.withBottom (supplyRowTop);
                    const auto rest = area.withTop (supplyRowTop);
                    const auto drawnTop = drawn.getClippedImage ({ 0, 0, area.getWidth(), top.getHeight() });
                    const auto drawnRest = drawn.getClippedImage ({ 0, top.getHeight() + supplyRowH, area.getWidth(), rest.getHeight() });
                    const auto meanTop = meanDiff (image, top, drawnTop), meanRest = meanDiff (image, rest, drawnRest);
                    const auto mean = (meanTop * top.getHeight() + meanRest * rest.getHeight()) / area.getHeight();
                    logMessage (target + " inspector: mean difference " + juce::String (mean, 2)
                                + " (to Real pedal clipping " + juce::String (meanTop, 2) + ", from Quality " + juce::String (meanRest, 2) + ")");
                    expectLessThan (mean, limit, target + " inspector");
                }
            };

            // The block and parameters (the assignments' heel and toe are the board's own).
            shot ("fx-g7-on", { 1160, 53, 272, 575 }, 6.0);

            // Choices as fields, with real minus signs; Capture level greyed with DSP only.
            auto* inputBox = dynamic_cast<juce::ComboBox*> ([&inspector]() -> juce::Component*
            {
                std::function<juce::Component* (juce::Component&)> find = [&find] (juce::Component& c) -> juce::Component*
                {
                    if (c.getTitle() == "Input" && dynamic_cast<juce::ComboBox*> (&c) != nullptr)
                        return &c;

                    for (auto* child : c.getChildren())
                        if (auto* f = find (*child))
                            return f;

                    return nullptr;
                };
                return find (inspector);
            }());
            expect (inputBox != nullptr);

            if (inputBox != nullptr)
            {
                expectEquals (inputBox->getItemText (0), juce::String (juce::CharPointer_UTF8 ("Pad \xe2\x88\x92" "6 dB")));
                inputBox->setSelectedId (3, juce::sendNotificationSync);
                expectEquals (eq->findParameter ("input")->getChoiceIndex(), 2, "Boost +6 dB from the inspector");
                inputBox->setSelectedId (2, juce::sendNotificationSync);
            }

            // The show's capture isn't on this computer: amber Character, Remove, Capture level greyed.
            eq->setRequestedFile (temp.getChildFile ("Buffer 9V.nam").getFullPathName());
            inspector.refresh();
            shot ("fx-g7-capture-missing", { 1160, 53, 272, 575 }, 6.0);
            eq->setRequestedFile ({});
            inspector.refresh();

            // HOT next to Level while the pedal clips (fx-g7-hot: Input Boost, Level +9, pushed hard).
            {
                eq->findParameter ("input")->setValue (2.0f);
                eq->findParameter ("level")->setValue (9.0f);
                auto loud = test::sine (800.0, 0.9f, 8192);

                for (int i = 0; i + blockSize <= (int) loud.size(); i += blockSize)
                {
                    float* ch[] = { loud.data() + i };
                    eq->process (ch, 1, blockSize, {});
                }

                expect (eq->isHot(), "pushed hard: HOT");
                shot ("fx-g7-hot", { 1160, 53, 272, 575 }, 6.0);
                eq->findParameter ("input")->setValue (1.0f);
                eq->findParameter ("level")->setValue (2.0f);
            }

            // A capture (NAM's example model under a pedal's name): its info, Capture level
            // enabled, Remove; then Remove from the inspector: DSP only again.
            {
                const auto capture = temp.getChildFile ("Buffer 9V.nam");
                expect (juce::File (ENCORE_NAM_EXAMPLE_MODELS).getChildFile ("wavenet_a1_standard.nam").copyFileTo (capture));
                auto loaded = false;
                eq->loadFileAsync (capture, [&] (juce::String e) { loaded = e.isEmpty(); });
                pumpUntil (engine, [&] { return loaded; });
                expect (loaded, "the capture loads");
                session.markEdited();
                eq->findParameter ("captureLevel")->setValue (1.0f);
                eq->findParameter ("realClip")->setValue (1.0f);
                inspector.refresh();
                shot ("fx-g7-capture-loaded", { 1160, 53, 272, 575 }, 6.0);

                juce::TextButton* remove = nullptr;
                std::function<void (juce::Component&)> find = [&] (juce::Component& c)
                {
                    if (auto* b = dynamic_cast<juce::TextButton*> (&c); b != nullptr && b->getTitle() == "Remove")
                        remove = b;

                    for (auto* child : c.getChildren())
                        find (*child);
                };
                find (inspector);
                expect (remove != nullptr && remove->isVisible(), "Remove shows with a capture");

                if (remove != nullptr)
                {
                    remove->triggerClick();
                    pumpUntil (engine, [&] { return eq->getLoadedFileInfo() == "DSP only"; }, 3000);
                    expectEquals (eq->getLoadedFileInfo(), juce::String ("DSP only"), "removed from the inspector");
                    expect (session.getShow().patches[0].mainLane().blocks[4].file.isEmpty(), "and the show forgets the file");
                }

                eq->findParameter ("captureLevel")->setValue (0.0f);
                eq->findParameter ("realClip")->setValue (0.0f);
            }

            // A long capture name: one line with "…" in the header (at 330 px) and the inspector,
            // all of it in the tooltips (fx-g7-long-names).
            {
                const auto capture = temp.getChildFile ("Buffer 9V Klon-style clean boost, bright switch on (Adrian, rig 2).nam");
                expect (juce::File (ENCORE_NAM_EXAMPLE_MODELS).getChildFile ("wavenet_a1_standard.nam").copyFileTo (capture));
                auto loaded = false;
                eq->loadFileAsync (capture, [&] (juce::String e) { loaded = e.isEmpty(); });
                pumpUntil (engine, [&] { return loaded; });
                expect (loaded);

                session.pickPreset (4, "factory:midPush", library);   // the board's header: "Preset: Mid push"
                BlockPanel longPanel (*eq);
                longPanel.getExpressionPedal = [] (const juce::String& id) { return id == "g800" ? 2 : 0; };
                window.addAndMakeVisible (longPanel);
                longPanel.setFxUnit (session, 4, library, [] { return true; }, [] (bool) {});
                longPanel.setBounds (266, 236, 886, 544);
                longPanel.refresh();
                // Up to the CPU text's separator: with a capture playing, the CPU figure is this machine's.
                const auto drawn = longPanel.createComponentSnapshot ({ 0, 0, 724, 26 }, false, 1.0f);
                writeSnapshot (drawn, "fx-g7-long-names-header");

                if (const auto image = stageTarget ("fx-g7-long-names"); image.isValid())
                {
                    const auto mean = meanDiff (image, { 266, 236, 724, 26 }, drawn);
                    logMessage ("fx-g7-long-names header: mean difference " + juce::String (mean, 2));
                    // 330 px of letter-spaced caps, and the buttons at the board's fractional x
                    // (765.1, 886.6): the same drawing scores 5.7 (Linux) to 6.6 (Windows). 8 here.
                    expectLessThan (mean, 8.0, "fx-g7-long-names header");
                }

                shot ("fx-g7-long-names", { 1160, 53, 272, 575 }, 6.0);
                window.removeChildComponent (&longPanel);
                session.removeBlockFile (4);
                pumpUntil (engine, [&] { return eq->getLoadedFileInfo() == "DSP only"; }, 3000);
            }

            window.removeChildComponent (&inspector);
        }

        beginTest ("The chain tile: the still G7 at 0.4 with the tile treadle; selected; off with its OFF chip");
        {
            ChainStrip strip (session);
            window.addAndMakeVisible (strip);
            strip.setBounds (266, 89, 886, 139);
            strip.setChain (engine.getChain());
            strip.refresh();

            kit::PedalEqFace* face = nullptr;

            for (auto* c : strip.getChildren())
                if (auto* f = dynamic_cast<kit::PedalEqFace*> (c))
                    face = f;

            expect (face != nullptr, "the G7 tile draws the G7");

            if (face != nullptr)
            {
                bool self = true, children = true;
                face->getInterceptsMouseClicks (self, children);
                expect (! self && ! children, "the tile keeps the only click");
                const auto tile = (face->getFaceArea() + face->getPosition().toFloat()).getSmallestIntegerContainer();
                expectEquals (tile.getWidth(), 64);
                expectEquals (tile.getHeight(), 84);

                const auto tileShot = [&] (const juce::String& target, int around, double limit)
                {
                    strip.refresh();
                    const auto area = tile.expanded (around);
                    const auto drawn = strip.createComponentSnapshot (area, false, 1.0f);
                    writeSnapshot (drawn, target);
                    const auto image = stageTarget (target);

                    if (image.isValid())
                    {
                        const auto mean = meanDiff (image, juce::Rectangle<int> (8, 8, 64, 84).expanded (around), drawn);
                        logMessage (target + ": mean difference " + juce::String (mean, 2));
                        expectLessThan (mean, limit, target);
                    }
                };

                strip.selectBlock (0);
                tileShot ("fx-g7-tile-on", 0, 6.0);
                strip.selectBlock (4);
                tileShot ("fx-g7-tile-selected", 0, 6.0);

                // The outline: 3 px of the selection blue, 3 px out (the backdrop round it is the
                // strip's own, not the board's, so its pixels are checked rather than compared).
                {
                    const auto ring = tile.expanded (theme::size::selectionOffset + theme::size::selectionWidth / 2);
                    const auto drawn = strip.createComponentSnapshot (strip.getLocalBounds(), false, 1.0f);
                    const auto blue = theme::paint::c (theme::colour::tileSelection);

                    for (const auto at : { juce::Point<int> (ring.getCentreX(), ring.getY()), juce::Point<int> (ring.getCentreX(), ring.getBottom()),
                                           juce::Point<int> (ring.getX(), ring.getCentreY()), juce::Point<int> (ring.getRight(), ring.getCentreY()) })
                    {
                        const auto c = drawn.getPixelAt (at.x, at.y);
                        expect (std::abs (c.getRed() - blue.getRed()) < 24 && std::abs (c.getGreen() - blue.getGreen()) < 24
                                    && std::abs (c.getBlue() - blue.getBlue()) < 24,
                                "the outline at " + at.toString() + ": " + c.toDisplayString (false));
                    }
                }
                strip.selectBlock (0);

                auto* eq = engine.getChain()->getBlocks()[4].get();
                eq->setEnabled (false);
                tileShot ("fx-g7-tile-off", 0, 6.0);
                eq->setEnabled (true);
                strip.refresh();
            }

            window.removeChildComponent (&strip);
        }

        beginTest ("Stage: a G7 alone on its stomp shows its mini curve; at 45 % when off");
        {
            const auto id = session.addLayout ("G7", {});
            StageWidget stomps;
            stomps.type = StageWidgetType::stomps;
            stomps.x = 0;
            stomps.y = 4;
            stomps.width = 12;
            stomps.height = 8;
            session.setLayoutWidgets (id, { stomps });
            session.setDefaultLayout (id);
            pumpUntil (engine, [&] { return ! session.isBuilding(); });

            // The board's values (its mini curve draws them).
            {
                const std::pair<const char*, float> board[] { { "g100", 0.0f }, { "g200", 1.0f }, { "g400", 3.0f }, { "g800", 6.0f },
                                                              { "g1k6", 4.0f }, { "g3k2", 1.0f }, { "g6k4", -1.0f }, { "level", 2.0f } };
                for (const auto& [paramId, db] : board)
                    engine.getChain()->getBlocks()[4]->findParameter (paramId)->setValue (db);
            }

            StageView view (engine, session);
            view.setBounds (0, 0, theme::size::referenceWidth, theme::size::referenceHeight);

            const auto stompShot = [&] (const juce::String& target)
            {
                for (int i = 0; i < 3; ++i)
                    view.update ({});

                const auto drawn = view.createComponentSnapshot (view.getLocalBounds(), false, 1.0f);

                // The tile's top edge: the first run of its border colour 80 px or longer
                // (on: #FF3B30, 2 px; off: #3A3A3F, 1 px), between the corners' curves.
                const auto on = target.endsWith ("on");
                const auto isEdge = [on] (juce::Colour c)
                {
                    return on ? (c.getRed() > 200 && c.getGreen() < 100 && c.getBlue() < 90)
                              : (std::abs (c.getRed() - 58) <= 2 && std::abs (c.getGreen() - 58) <= 2 && std::abs (c.getBlue() - 63) <= 2);
                };
                juce::Point<int> at { -1, -1 };
                int width = 0;

                // Only in the widget: grid rows 4-12, columns 0-12 (the left half, below the toolbar).
                for (int y = 250; y < drawn.getHeight() && at.x < 0; ++y)
                    for (int x = 0; x < 760; ++x)
                    {
                        int run = 0;

                        while (x + run < 760 && isEdge (drawn.getPixelAt (x + run, y)))
                            ++run;

                        if (run >= 80)
                        {
                            at = { x, y };
                            width = run;
                            break;
                        }

                        x += run;
                    }

                expect (at.x >= 0, target + ": the stomp tile");

                if (at.x < 0)
                    return;

                const auto tile = juce::Rectangle<int> (at.x - (112 - width) / 2, at.y, 112, 172);
                const auto crop = drawn.getClippedImage (tile.expanded (8));
                writeSnapshot (crop, target);
                logMessage (target + ": top edge " + juce::String (width) + " px at " + at.toString());
                expectWithinAbsoluteError (width, 92, 6, "the tile at its reference size (112 wide, radius 10)");
                const auto image = stageTarget (target);

                if (image.isValid())
                {
                    // Inside the tile (the stage's own backdrop differs from the board's).
                    const auto mean = meanDiff (image, { 8, 8, 112, 172 }, crop.getClippedImage ({ 8, 8, 112, 172 }));
                    logMessage (target + ": mean difference " + juce::String (mean, 2));
                    expectLessThan (mean, 8.0, target);
                }
            };

            stompShot ("fx-g7-stomp-on");
            engine.getChain()->getBlocks()[4]->setEnabled (false);
            stompShot ("fx-g7-stomp-off");
            engine.getChain()->getBlocks()[4]->setEnabled (true);
        }

        beginTest ("A preset action on a patch that changed while its menu or dialog was open does nothing (U1 audit item 1)");
        {
            juce::Component host;   // its own top level, so the dialog sits on it
            host.setBounds (0, 0, 1440, 900);
            const auto block = [&engine]() -> Block* { return engine.getChain()->getBlocks().size() > 4 ? engine.getChain()->getBlocks()[4].get() : nullptr; };
            const auto first = session.getActivePatchId();

            // The menu opened on this patch; the patch changed before the pick.
            fxPresets::Target stale { session, 4, library, block, nullptr };
            stale.remember();
            expect (stale.isStillThere());
            const auto other = session.addPatch ("Other");
            session.selectPatch (other);
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            expect (session.getActivePatchId() == other && ! stale.isStillThere(), "another patch plays");

            const auto children = host.getNumChildComponents();
            fxPresets::run (host, stale, { fxPresets::Action::saveNew, {} });
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expectEquals (host.getNumChildComponents(), children, "no dialog for the other patch");

            // The dialog opened on this patch; the patch changed before Save.
            session.selectPatch (first);
            pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain()->getBlocks().size() == 5; });
            const auto presetBefore = session.getBlockPreset (4);
            fxPresets::run (host, { session, 4, library, block, nullptr }, { fxPresets::Action::saveNew, {} });
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expectEquals (host.getNumChildComponents(), children + 1, "the Save dialog");
            session.selectPatch (other);
            pumpUntil (engine, [&] { return ! session.isBuilding(); });

            if (auto* overlay = host.getChildComponent (host.getNumChildComponents() - 1))
            {
                std::function<void (juce::Component&)> answer = [&] (juce::Component& c)
                {
                    if (auto* editor = dynamic_cast<juce::TextEditor*> (&c))
                        editor->setText ("Wrong patch", true);

                    for (auto* child : c.getChildren())
                        answer (*child);
                };
                answer (*overlay);
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);

                std::function<juce::Button* (juce::Component&)> findSave = [&] (juce::Component& c) -> juce::Button*
                {
                    if (auto* b = dynamic_cast<juce::TextButton*> (&c); b != nullptr && b->getButtonText() == "Save")
                        return b;

                    for (auto* child : c.getChildren())
                        if (auto* found = findSave (*child))
                            return found;

                    return nullptr;
                };

                if (auto* save = findSave (*overlay))
                    save->triggerClick();
                else
                    expect (false, "the Save button");

                juce::MessageManager::getInstance()->runDispatchLoopUntil (60);
            }

            expectEquals (host.getNumChildComponents(), children, "the dialog went");
            expect (! library.exists ("pedalEq", "Wrong patch"), "nothing saved");
            session.selectPatch (first);
            pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain()->getBlocks().size() == 5; });
            expectEquals (session.getBlockPreset (4), presetBefore, "the first patch's block untouched");
        }

        beginTest ("A self-owned dialog goes with its window (U1 audit item 9)");
        {
            const auto before = fxPresets::Dialog::countForTests();
            auto host = std::make_unique<juce::Component>();
            host->setBounds (0, 0, 1440, 900);
            fxPresets::run (*host, { session, 4, library, [&engine]() -> Block* { return engine.getChain()->getBlocks()[4].get(); }, nullptr },
                            { fxPresets::Action::saveNew, {} });
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expectEquals (host->getNumChildComponents(), 1, "the Save dialog");
            expectEquals (fxPresets::Dialog::countForTests(), before + 1);
            host.reset();   // the app quitting with it open
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expectEquals (fxPresets::Dialog::countForTests(), before, "deleted with its window");
        }

        engine.audioDeviceStopped();
    }
};

static PedalEqStageTests pedalEqStageTests;

} // namespace encore::test
