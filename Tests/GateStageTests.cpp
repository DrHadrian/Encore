// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).
//
// U2: the gates in the block stage, drawn against the targets
// (docs/design/reference/fx-gates-README.md §4).

#include "FakeDevice.h"
#include "UiSnapshot.h"

#include "engine/blocks/PedalGateBlock.h"
#include "session/PresetLibrary.h"
#include "session/ShowSession.h"
#include "ui/BlockPanel.h"
#include "ui/PedalGateStage.h"
#include "ui/theme/EncoreFxTheme.h"
#include "ui/theme/FocusRings.h"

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
            expectEquals (PedalGateStage::dbText (-61.5f), minus + "62 dB");
        }

        panelOwner.reset();
        engine.audioDeviceStopped();
    }
};

static GateStageTests gateStageTests;

} // namespace encore::test
