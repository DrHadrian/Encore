// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#include "FakeDevice.h"
#include "TestSignals.h"
#include "AllocationCounter.h"

#include <juce_events/juce_events.h>

#include "engine/blocks/PedalEqBlock.h"
#include "engine/core/Realtime.h"
#include "model/ShowJson.h"
#include "session/PresetLibrary.h"
#include "session/ShowSession.h"

namespace encore::test
{

/** U1's model (docs/design/reference/fx-g7-README.md §5, §7): the preset a
    block was picked from, A / B's own presets, the show's copies of user
    presets, this computer's preset library, "(edited)", and Remove capture. */
class FxPresetTests final : public juce::UnitTest
{
public:
    FxPresetTests() : juce::UnitTest ("FX Unit presets (U1)", "Encore") {}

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
        const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("encore-presets-" + juce::String (juce::Random::getSystemRandom().nextInt()));
        temp.createDirectory();
        const juce::ScopeGuard cleanUp { [temp] { temp.deleteRecursively(); } };

        FakeDevice device;
        AudioEngine engine;
        engine.audioDeviceAboutToStart (&device);

        beginTest ("The preset library: save, load, list A-Z, replace ignoring case, rename, delete; a damaged file is skipped");
        {
            PresetLibrary library (temp.getChildFile ("presets"));
            expect (library.loadAll ("pedalEq").empty());
            expect (library.save ("pedalEq", { "My lead", { { "g800", 6.0f } } }).wasOk());
            expect (library.save ("pedalEq", { "Ambient", { { "g100", -3.0f } } }).wasOk());
            expect (library.save ("pedalEq", { "A/B test", { { "level", 2.0f } } }).wasOk(), "a name that isn't a legal file name");
            expect (library.save ("pedalEq", { "   ", {} }).failed(), "an empty name");
            expect (library.getFolder().getChildFile ("pedalEq").isDirectory(), "one folder per unit type");

            auto all = library.loadAll ("pedalEq");
            expectEquals ((int) all.size(), 3);
            expectEquals (all[0].name, juce::String ("A/B test"));
            expectEquals (all[1].name, juce::String ("Ambient"));
            expectEquals (all[2].name, juce::String ("My lead"));
            expect (library.loadAll ("pedalGate").empty(), "another unit's presets are its own");

            expect (library.save ("pedalEq", { "MY LEAD", { { "g800", 3.0f } } }).wasOk());
            all = library.loadAll ("pedalEq");
            expectEquals ((int) all.size(), 3, "the same name in other case replaces it");
            expect (library.load ("pedalEq", "my lead")->values.at ("g800") == 3.0f);

            expect (library.rename ("pedalEq", "MY LEAD", "Lead 2").wasOk());
            expect (! library.exists ("pedalEq", "My lead") && library.exists ("pedalEq", "Lead 2"));
            expect (library.rename ("pedalEq", "Lead 2", "ambient").failed(), "a taken name");

            library.getFolder().getChildFile ("pedalEq").getChildFile ("Broken.encore-preset").replaceWithText ("{ not json");
            expectEquals ((int) library.loadAll ("pedalEq").size(), 3, "the damaged file is skipped, the rest listed");

            expect (library.remove ("pedalEq", "Ambient").wasOk());
            expect (! library.exists ("pedalEq", "Ambient"));
            expect (library.remove ("pedalEq", "Ambient").failed());
        }

        beginTest ("Picking presets, \"(edited)\", back to the preset, A / B with each set's preset");
        {
            PresetLibrary library (temp.getChildFile ("presets2"));
            ShowSession session (engine);
            expect (session.newShow (temp.getChildFile ("Pick.encore"), "Pick").wasOk());
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            session.addBlock ("pedalEq", 4);
            pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain() != nullptr && engine.getChain()->getBlocks().size() == 5; });
            auto* g7 = dynamic_cast<PedalEqBlock*> (engine.getChain()->getBlocks()[4].get());
            expect (g7 != nullptr);

            if (g7 == nullptr)
                return;

            expectEquals (session.getBlockPreset (4), juce::String());
            expect (! session.isPresetEdited (4), "no preset: never edited");

            expect (session.pickPreset (4, "factory:scoop", library));
            expectEquals (session.getBlockPreset (4), juce::String ("factory:scoop"));
            expectWithinAbsoluteError (g7->findParameter ("g800")->getValue(), -6.0f, 1.0e-4f);
            expect (! session.isPresetEdited (4));
            expect (! session.pickPreset (4, "factory:nope", library), "no such preset");
            expect (! session.pickPreset (4, "user:nope", library));

            g7->findParameter ("g800")->setValue (-5.96f);
            expect (! session.isPresetEdited (4), "within half a step (0.05 dB)");
            g7->findParameter ("g800")->setValue (-5.9f);
            expect (session.isPresetEdited (4), "more than half a step");
            g7->findParameter ("g800")->setValue (-6.0f);
            expect (! session.isPresetEdited (4), "a change set back by hand clears it");
            g7->findParameter ("qMode")->setValue (1.0f);
            expect (session.isPresetEdited (4), "a choice differs");
            g7->findParameter ("quality")->setValue (2.0f);
            g7->findParameter ("qMode")->setValue (0.0f);
            expect (! session.isPresetEdited (4), "the setup (Quality) isn't part of a preset");

            g7->findParameter ("g100")->setValue (9.0f);
            expect (session.isPresetEdited (4));
            expect (session.backToPreset (4));
            expect (! session.isPresetEdited (4));
            expectWithinAbsoluteError (g7->findParameter ("g100")->getValue(), 0.0f, 1.0e-4f);

            // A / B: B starts as a copy, picked from the same; each keeps its own.
            expect (session.switchAB (4));
            expectEquals (session.getBlockPreset (4), juce::String ("factory:scoop"));
            expect (session.pickPreset (4, "factory:bright", library));
            expectEquals (session.getBlockPreset (4), juce::String ("factory:bright"));
            expect (session.switchAB (4));
            expectEquals (session.getBlockPreset (4), juce::String ("factory:scoop"), "A's preset back with A's values");
            expect (! session.isPresetEdited (4));
            expect (session.copyAB (4, true));
            expect (session.switchAB (4));
            expectEquals (session.getBlockPreset (4), juce::String ("factory:scoop"), "copy A to B carries the preset name");
        }

        beginTest ("User presets: save, the show's copy, rename, keep, delete (the show keeps its copy and sound)");
        {
            PresetLibrary library (temp.getChildFile ("presets3"));
            ShowSession session (engine);
            const auto showFolder = temp.getChildFile ("User.encore");
            expect (session.newShow (showFolder, "User").wasOk());
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            session.addBlock ("pedalEq", 4);
            pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain()->getBlocks().size() == 5; });
            auto* g7 = engine.getChain()->getBlocks()[4].get();

            g7->findParameter ("g800")->setValue (7.5f);
            g7->findParameter ("level")->setValue (2.0f);
            expect (session.savePreset (4, "My lead", library).wasOk());
            expectEquals (session.getBlockPreset (4), juce::String ("user:My lead"));
            expect (library.exists ("pedalEq", "My lead"), "written on this computer");
            const auto copies = session.getShowPresets ("pedalEq");
            expect (copies.count ("My lead") == 1 && copies.at ("My lead").at ("g800") == 7.5f, "and copied into the show");
            expect (copies.at ("My lead").count ("quality") == 0, "only the preset parameters");
            expect (! session.isPresetEdited (4));

            g7->findParameter ("g800")->setValue (3.0f);
            expect (session.isPresetEdited (4));
            expect (session.savePreset (4, "My lead", library).wasOk(), "save changes");
            expect (! session.isPresetEdited (4));
            expectEquals (library.load ("pedalEq", "My lead")->values.at ("g800"), 3.0f);

            expect (session.renamePreset ("pedalEq", "My lead", "Lead 2", library).wasOk());
            expectEquals (session.getBlockPreset (4), juce::String ("user:Lead 2"));
            expect (session.getShowPresets ("pedalEq").count ("Lead 2") == 1 && session.getShowPresets ("pedalEq").count ("My lead") == 0);
            expect (library.exists ("pedalEq", "Lead 2") && ! library.exists ("pedalEq", "My lead"));

            expect (session.deletePreset ("pedalEq", "Lead 2", library).wasOk());
            expect (! library.exists ("pedalEq", "Lead 2"));
            expect (session.getShowPresets ("pedalEq").count ("Lead 2") == 1, "the show keeps its copy");
            expect (! session.isPresetEdited (4), "and its sound");
            expect (session.backToPreset (4), "back to a preset only in the show works");

            // A name only the show keeps is taken: a rename can't overwrite its copy (U1 audit).
            expect (library.save ("pedalEq", { "Other", { { "g800", 1.0f } } }).wasOk());
            expect (session.renamePreset ("pedalEq", "Other", "lead 2", library).failed(), "the show's Lead 2");
            expect (library.exists ("pedalEq", "Other") && session.getShowPresets ("pedalEq").at ("Lead 2").at ("g800") == 3.0f,
                    "nothing renamed, the copy untouched");
            expect (library.remove ("pedalEq", "Other").wasOk());

            expect (session.keepPresetOnComputer ("pedalEq", "Lead 2", library).wasOk());
            expect (library.exists ("pedalEq", "Lead 2"), "kept on this computer again");

            // Picking another preset: the copy no block uses any more leaves the show.
            expect (session.pickPreset (4, "factory:flat", library));
            expect (session.getShowPresets ("pedalEq").empty());
        }

        beginTest ("Saved (schema 5) and read back: the preset, B's preset, the show's copies; a show from another computer lists them");
        {
            ShowModel show = makeDefaultShow ("Round trip");
            BlockModel g7;
            g7.id = newId();
            g7.type = "pedalEq";
            g7.params["g800"] = 6.0f;
            g7.preset = "user:Tour clean";
            g7.compare.other = { { "g800", 0.0f } };
            g7.compare.otherPreset = "factory:midPush";
            show.patches[0].mainLane().blocks.push_back (g7);
            show.presets["pedalEq"]["Tour clean"] = { { "g800", 6.0f }, { "level", 1.0f } };
            show.presets["pedalEq"]["Unused"] = { { "g800", 1.0f } };
            show.prunePresets();
            expect (show.presets["pedalEq"].count ("Unused") == 0, "a copy no block uses is dropped");
            expectEquals (show.requiredSchemaVersion(), 5);

            juce::String error;
            const auto back = json::fromJson (json::toJson (show), error);
            expect (back.has_value(), error);

            if (back)
            {
                const auto& b = back->patches[0].mainLane().blocks.back();
                expectEquals (b.preset, juce::String ("user:Tour clean"));
                expectEquals (b.compare.otherPreset, juce::String ("factory:midPush"));
                expect (back->presets == show.presets);
                expect (*back == show);
            }

            // An old block never gets a preset, whatever the file says.
            auto text = json::toJson (show).replace ("\"type\": \"eq\"", "\"type\": \"eq\", \"preset\": \"factory:x\"");
            if (const auto old = json::fromJson (text, error))
                for (const auto& b : old->patches[0].mainLane().blocks)
                    if (b.type == "eq")
                        expect (b.preset.isEmpty());

            // A show without presets saves none.
            const auto plain = makeDefaultShow ("Plain");
            expect (! json::toJson (plain).contains ("\"presets\""));
        }

        beginTest ("Remove capture: back to DSP only, and the show forgets the file (save and reload: still DSP only)");
        {
            // A real capture (NAM's example model) under a pedal's name.
            const auto capture = temp.getChildFile ("Buffer 9V.nam");
            const juce::File example (juce::File (ENCORE_NAM_EXAMPLE_MODELS).getChildFile ("wavenet_a1_standard.nam"));
            expect (example.copyFileTo (capture), "the example capture is there");
            const auto showFolder = temp.getChildFile ("Capture.encore");

            {
                ShowSession session (engine);
                expect (session.newShow (showFolder, "Capture").wasOk());
                pumpUntil (engine, [&] { return ! session.isBuilding(); });
                session.addBlock ("pedalEq", 4);
                pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain()->getBlocks().size() == 5; });
                auto* g7 = engine.getChain()->getBlocks()[4].get();

                auto loaded = false;
                g7->loadFileAsync (capture, [&] (juce::String e) { loaded = e.isEmpty(); });
                pumpUntil (engine, [&] { return loaded; });
                session.markEdited();
                expect (session.save().wasOk());
                expect (session.getShow().patches[0].mainLane().blocks[4].file.isNotEmpty(), "saved with the capture");

                expect (session.removeBlockFile (4));
                expectEquals (g7->getLoadedFileInfo(), juce::String ("DSP only"));
                expect (session.getShow().patches[0].mainLane().blocks[4].file.isEmpty());
                expect (session.save().wasOk());
            }

            {
                ShowSession session (engine);
                expect (session.openShow (showFolder).wasOk());
                pumpUntil (engine, [&] { return ! session.isBuilding(); });
                playOneBlock (engine);
                expectEquals (engine.getChain()->getBlocks()[4]->getLoadedFileInfo(), juce::String ("DSP only"), "still DSP only");
            }
        }

        beginTest ("Nothing of the presets touches the audio thread: a pick plays without allocating");
        {
            PresetLibrary library (temp.getChildFile ("presets4"));
            ShowSession session (engine);
            expect (session.newShow (temp.getChildFile ("Rt.encore"), "Rt").wasOk());
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            session.addBlock ("pedalEq", 4);
            pumpUntil (engine, [&] { return ! session.isBuilding() && engine.getChain()->getBlocks().size() == 5; });
            expect (session.pickPreset (4, "factory:midPush", library));

            auto& g7 = *engine.getChain()->getBlocks()[4];
            auto buffer = test::sine (800.0, 0.3f, 64);
            const auto before = realtimeAllocationCount();
            {
                const rt::ScopedRealtimeSection realtime;
                float* ch[] = { buffer.data() };
                g7.process (ch, 1, 64, {});
            }
            expectEquals (realtimeAllocationCount() - before, 0);
        }
    }
};

static FxPresetTests fxPresetTests;

} // namespace encore::test
