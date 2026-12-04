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
#include "ui/FxPresets.h"
#include "ui/PedalEqStage.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/FocusRings.h"
#include "ui/theme/EncoreFonts.h"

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
        BlockPanel panel (*g7);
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
            expectWithinAbsoluteError (at (panel.getAButton()).getX(), 887, 2);
            expectWithinAbsoluteError (at (panel.getBButton()).getRight(), 933, 2);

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
                expectLessThan (mean, 8.0, "save dialog");
            }

            expectEquals (dialog->getNameField()->getText(), juce::String ("Mid push 2"));
            dialog->confirm();
            expectEquals (answer, juce::String ("Mid push 2"));
            window.removeChildComponent (&dialog->getOverlay());

            auto cancelled = std::make_unique<fxPresets::Dialog> (fxPresets::Dialog::Kind::remove, "Pedal EQ", "My lead", nullptr,
                                                                  [&] (juce::String a) { answer = a; });
            cancelled->cancel();
            expectEquals (answer, juce::String(), "Esc / Cancel answers nothing");

            auto rename = std::make_unique<fxPresets::Dialog> (fxPresets::Dialog::Kind::rename, "Pedal EQ", "My lead",
                                                               [] (const juce::String& n) { return n == "Tour clean"; },
                                                               [&] (juce::String a) { answer = a; });
            rename->getNameField()->setText ("Tour clean", true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);   // TextEditor tells its listeners async
            expect (! rename->getPrimary().isEnabled(), "a taken name: Rename disabled");
            rename->getNameField()->setText ("Tour clean 2", true);
            juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            expect (rename->getPrimary().isEnabled());
        }

        engine.audioDeviceStopped();
    }
};

static PedalEqStageTests pedalEqStageTests;

} // namespace encore::test
