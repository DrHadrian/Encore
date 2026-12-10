// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

// Native modules, stage B0 (decision 0062): hidden block types, and the show
// schema of shows that use a new module.

#include "TestSignals.h"

#include "engine/blocks/EngineProbeBlock.h"
#include "engine/blocks/PedalEqBlock.h"
#include "engine/blocks/PedalGateBlock.h"
#include "engine/blocks/StudioGateBlock.h"
#include "engine/blocks/StudioEqBlock.h"
#include "model/ShowJson.h"
#include "session/PatchBuilder.h"

namespace encore::test
{

class HiddenBlockTypeTests final : public juce::UnitTest
{
public:
    HiddenBlockTypeTests() : juce::UnitTest ("Hidden block types", "Encore") {}

    static const BlockType* findType (const std::vector<BlockType>& types, const juce::String& id)
    {
        for (const auto& t : types)
            if (t.id == id)
                return &t;

        return nullptr;
    }

    void runTest() override
    {
        beginTest ("A hidden type is known but not offered in the Add block menu");
        {
            const auto* probe = findType (getBlockTypes(), EngineProbeBlock::typeId);
            expect (probe != nullptr && probe->hidden);

            const auto menu = getMenuBlockTypes();
            expect (findType (menu, EngineProbeBlock::typeId) == nullptr);

            for (const auto& t : menu)
                expect (! t.hidden || isOfferedForRigTest (t), t.id);

            // The gates wait for Adrian's rig test (U2 step 13): hidden, offered only in the rig-test build.
            for (const auto* id : { PedalGateBlock::typeId, StudioGateBlock::typeId })
            {
                const auto* gate = findType (getBlockTypes(), id);
                expect (gate != nullptr && gate->hidden, id);
                expect (gate != nullptr && isOfferedForRigTest (*gate) == isRigTestBuild(), juce::String (id) + ": in the rig-test build only");
                expect ((findType (menu, id) != nullptr) == isRigTestBuild(), juce::String (id) + " in this build's menu");
            }

            // The menu players see: today's blocks, then the FX Units that passed
            // their rig test (the Pedal EQ, 6 Dec 2026).
            juce::StringArray ids;

            for (const auto& t : menu)
                ids.add (t.id);

            // The rig-test build also offers the units waiting for their rig test (the gates, U2).
            expectEquals (ids.joinIntoString (","), juce::String (isRigTestBuild() ? "nam,cab,gate,eq,delay,pedalEq,pedalGate,studioGate"
                                                                                  : "nam,cab,gate,eq,delay,pedalEq"));
        }

        beginTest ("createBlock still makes a hidden type");
        {
            auto block = createBlock (EngineProbeBlock::typeId);
            expect (block != nullptr);
            expect (block != nullptr && block->getTypeId() == EngineProbeBlock::typeId);
        }

        beginTest ("A hidden type loads from a show and plays");
        {
            auto show = makeDefaultShow ("Hidden");
            auto& patch = show.patches[0];
            BlockModel probe;
            probe.id = "probe-1";
            probe.type = EngineProbeBlock::typeId;
            probe.params["trim"] = -6.0f;
            patch.mainLane().blocks.push_back (probe);

            juce::String error;
            const auto loaded = json::fromJson (json::toJson (show), error);
            expect (loaded.has_value(), error);

            if (! loaded)
                return;

            juce::StringArray problems;
            auto chain = buildChain (loaded->patches[0], ShowFolder(), spec, problems);
            expect (problems.isEmpty(), problems.joinIntoString ("; "));

            const auto& blocks = chain->getBlocks();
            expect (! blocks.empty() && blocks.back()->getTypeId() == EngineProbeBlock::typeId);

            if (! blocks.empty())
                expectEquals (blocks.back()->findParameter ("trim")->getValue(), -6.0f);
        }

        beginTest ("The test unit at 0 dB is bit-exact passthrough");
        {
            EngineProbeBlock probe;
            probe.prepare (spec);
            const auto input = noise (0.5f, 4800);
            expect (runMono (probe, input) == input);
        }
    }
};

class NewModuleSchemaTests final : public juce::UnitTest
{
public:
    NewModuleSchemaTests() : juce::UnitTest ("Schema 5 (new modules)", "Encore") {}

    static BlockModel probeBlock()
    {
        BlockModel b;
        b.id = "probe-1";
        b.type = EngineProbeBlock::typeId;
        return b;
    }

    void runTest() override
    {
        beginTest ("Only types marked as new modules count");
        {
            expect (isNewModuleBlockType (EngineProbeBlock::typeId));
            expect (isNewModuleBlockType (PedalEqBlock::typeId));
            expect (isNewModuleBlockType (PedalGateBlock::typeId));

            expect (isNewModuleBlockType (StudioGateBlock::typeId));
            expect (isNewModuleBlockType (StudioEqBlock::typeId));

            const juce::StringArray newModules { EngineProbeBlock::typeId, PedalEqBlock::typeId, PedalGateBlock::typeId,
                                                 StudioGateBlock::typeId, StudioEqBlock::typeId };

            for (const auto& t : getBlockTypes())
                if (! newModules.contains (t.id))
                    expect (! isNewModuleBlockType (t.id), t.id);

            expect (! isNewModuleBlockType ("noSuchType"));
            expectEquals (ShowModel::currentSchemaVersion, 6);   // 6: the X4 saved as "gate" after the switch-over (U2 step 12)
        }

        beginTest ("Without a new module a show keeps the version it needs today");
        {
            const auto show = makeDefaultShow ("Old");
            expectEquals (show.requiredSchemaVersion(), 1);
            expect (json::toJson (show).contains ("\"schemaVersion\": 1"));
        }

        beginTest ("With a new module it is saved as schema 5 and opens again here");
        {
            auto show = makeDefaultShow ("New");
            show.patches[0].mainLane().blocks.push_back (probeBlock());
            expectEquals (show.requiredSchemaVersion(), 5);

            const auto text = json::toJson (show);
            expect (text.contains ("\"schemaVersion\": 5"));

            juce::String error;
            const auto back = json::fromJson (text, error);
            expect (back.has_value(), error);
            expect (back.has_value() && back->requiredSchemaVersion() == 5);

            // A block in a cue's own patch counts too.
            auto cueOnly = makeDefaultShow ("Cue");
            PatchModel own = cueOnly.patches[0];
            own.mainLane().blocks.push_back (probeBlock());
            auto cue = RunItem::makeCue ("cue-own", "Own patch", {});
            cue.uniquePatch = own;
            cueOnly.runningOrder.children.push_back (cue);
            expectEquals (cueOnly.requiredSchemaVersion(), 5);
        }

        beginTest ("An older Encore refuses it with its \"newer Encore\" message");
        {
            // Encore before this change read up to schema 4: what it does with a
            // newer show is what this one does with one newer than 5.
            auto show = makeDefaultShow ("Newer");
            show.patches[0].mainLane().blocks.push_back (probeBlock());
            const auto newer = json::toJson (show).replace ("\"schemaVersion\": 5",
                                                           "\"schemaVersion\": " + juce::String (ShowModel::currentSchemaVersion + 1));
            juce::String error;
            expect (! json::fromJson (newer, error).has_value());
            expect (error.contains ("newer version of Encore"), error);
            expectGreaterThan (show.requiredSchemaVersion(), 4, "above what the previous Encore accepts");
        }
    }
};

class PedalEqRegistrationTests final : public juce::UnitTest
{
public:
    PedalEqRegistrationTests() : juce::UnitTest ("Pedal EQ registration", "Encore") {}

    void runTest() override
    {
        beginTest ("The Pedal EQ is visible (its rig test passed) and a new module");
        {
            const auto* type = HiddenBlockTypeTests::findType (getBlockTypes(), PedalEqBlock::typeId);
            expect (type != nullptr && ! type->hidden && type->newModule);
            expect (HiddenBlockTypeTests::findType (getMenuBlockTypes(), PedalEqBlock::typeId) != nullptr, "in every build's menu");

            auto block = createBlock (PedalEqBlock::typeId);
            expect (block != nullptr && block->getTypeId() == PedalEqBlock::typeId);
        }

        beginTest ("A show with a Pedal EQ saves as schema 5, loads back and plays");
        {
            auto show = makeDefaultShow ("G7");
            BlockModel g7;
            g7.id = "g7-1";
            g7.type = PedalEqBlock::typeId;
            g7.params["g800"] = 6.0f;
            g7.params["input"] = 2.0f;
            show.patches[0].mainLane().blocks.insert (show.patches[0].mainLane().blocks.begin(), g7);

            const auto text = json::toJson (show);
            expect (text.contains ("\"schemaVersion\": 5"));

            juce::String error;
            const auto loaded = json::fromJson (text, error);
            expect (loaded.has_value(), error);

            if (! loaded)
                return;

            juce::StringArray problems;
            auto chain = buildChain (loaded->patches[0], ShowFolder(), spec, problems);
            expect (problems.isEmpty(), problems.joinIntoString ("; "));
            const auto& first = chain->getBlocks().front();
            expect (first->getTypeId() == PedalEqBlock::typeId);
            expectEquals (first->findParameter ("g800")->getValue(), 6.0f);
            expectEquals (first->findParameter ("input")->getChoiceIndex(), 2);
        }

        beginTest ("A show round trip keeps the capture; a missing one plays DSP only");
        {
            const auto capture = juce::File (ENCORE_NAM_EXAMPLE_MODELS).getChildFile ("wavenet_a1_standard.nam");
            auto patch = makeDefaultShow ("Capture").patches[0];
            BlockModel g7;
            g7.id = "g7-cap";
            g7.type = PedalEqBlock::typeId;
            g7.file = capture.getFullPathName();
            patch.mainLane().blocks.insert (patch.mainLane().blocks.begin(), g7);

            juce::StringArray problems;
            auto chain = buildChain (patch, ShowFolder(), spec, problems);
            expect (problems.isEmpty(), problems.joinIntoString ("; "));
            auto* eq = dynamic_cast<PedalEqBlock*> (chain->getBlocks().front().get());
            expect (eq != nullptr && eq->getLoadedFile() == capture);

            PatchModel saved = patch;
            captureChain (*chain, saved, ShowFolder());
            expectEquals (saved.mainLane().blocks.front().file, capture.getFullPathName());

            juce::String error;
            const auto back = json::fromJson (json::toJson ([&] { auto show = makeDefaultShow ("Capture"); show.patches[0] = saved; return show; }()), error);
            expect (back.has_value() && back->patches[0].mainLane().blocks.front().file == capture.getFullPathName(), error);

            // Missing: a problem is reported, the block still builds and plays DSP only.
            auto missing = patch;
            missing.mainLane().blocks.front().file = "models/not here.nam";
            problems.clear();
            auto missingChain = buildChain (missing, ShowFolder(), spec, problems);
            auto* fallback = dynamic_cast<PedalEqBlock*> (missingChain->getBlocks().front().get());
            expect (fallback != nullptr && fallback->getLatestCapture() == nullptr);
            expectEquals (fallback->getLoadedFileInfo(), juce::String ("Capture not on this computer: DSP only"));

            PatchModel keep = missing;
            captureChain (*missingChain, keep, ShowFolder());
            expectEquals (keep.mainLane().blocks.front().file, juce::String ("models/not here.nam"), "what was asked for is kept");
            expectEquals (ShowFolder::subfolderFor (PedalEqBlock::typeId), juce::String ("models"), "copied into the show with the amps' captures");
        }
    }
};

static HiddenBlockTypeTests hiddenBlockTypeTests;
static PedalEqRegistrationTests pedalEqRegistrationTests;

class GateRegistrationTests final : public juce::UnitTest
{
public:
    GateRegistrationTests() : juce::UnitTest ("Gate registration", "Encore") {}

    void runTest() override
    {
        beginTest ("The Pedal Gate is hidden and a new module; today's gate is unchanged");
        {
            const auto* type = HiddenBlockTypeTests::findType (getBlockTypes(), PedalGateBlock::typeId);
            expect (type != nullptr && type->hidden && type->newModule);
            expect ((HiddenBlockTypeTests::findType (getMenuBlockTypes(), PedalGateBlock::typeId) != nullptr) == isRigTestBuild(), "offered in the rig-test build only");

            auto block = createBlock (PedalGateBlock::typeId);
            expect (block != nullptr && block->getTypeId() == PedalGateBlock::typeId);

            const auto menu = getMenuBlockTypes();   // kept: findType points into it
            const auto* old = HiddenBlockTypeTests::findType (menu, "gate");
            expect (old != nullptr && ! old->newModule, "the old gate stays in the menu, schema unchanged");
            auto oldBlock = createBlock ("gate");
            expect (oldBlock != nullptr && oldBlock->findParameter ("detectGuitar") != nullptr, "and is still today's");
        }

        beginTest ("The Studio Gate is hidden and a new module, under its own id while today's gate keeps \"gate\"");
        {
            const auto* type = HiddenBlockTypeTests::findType (getBlockTypes(), StudioGateBlock::typeId);
            expect (type != nullptr && type->hidden && type->newModule);
            expect ((HiddenBlockTypeTests::findType (getMenuBlockTypes(), StudioGateBlock::typeId) != nullptr) == isRigTestBuild(), "offered in the rig-test build only");
            auto block = createBlock (StudioGateBlock::typeId);
            expect (block != nullptr && block->getTypeId() == StudioGateBlock::typeId);
            expect (createBlock ("gate")->getTypeId() == juce::String ("gate"));
        }

        beginTest ("A show with a Studio Gate saves as schema 5, loads back and plays");
        {
            auto show = makeDefaultShow ("X4");
            BlockModel x4;
            x4.id = "x4-1";
            x4.type = StudioGateBlock::typeId;
            x4.params["mode"] = 2.0f;
            x4.params["range"] = -12.0f;
            x4.refs["keyBlock"] = "somewhere";
            show.patches[0].mainLane().blocks.push_back (x4);

            const auto text = json::toJson (show);
            expect (text.contains ("\"schemaVersion\": 5"));
            juce::String error;
            const auto loaded = json::fromJson (text, error);
            expect (loaded.has_value(), error);

            if (! loaded)
                return;

            juce::StringArray problems;
            auto chain = buildChain (loaded->patches[0], ShowFolder(), spec, problems);
            const auto& last = chain->getBlocks().back();
            expect (last->getTypeId() == StudioGateBlock::typeId);
            expectEquals (last->findParameter ("mode")->getChoiceIndex(), 2);
            expectEquals (last->findParameter ("range")->getValue(), -12.0f);
            expectEquals (last->getRef ("keyBlock"), juce::String ("somewhere"));
        }

        beginTest ("A show with a Pedal Gate saves as schema 5, loads back and plays");
        {
            auto show = makeDefaultShow ("S2");
            BlockModel s2;
            s2.id = "s2-1";
            s2.type = PedalGateBlock::typeId;
            s2.params["threshold"] = 5.0f;
            s2.params["detect"] = 1.0f;
            show.patches[0].mainLane().blocks.insert (show.patches[0].mainLane().blocks.begin(), s2);

            const auto text = json::toJson (show);
            expect (text.contains ("\"schemaVersion\": 5"));

            juce::String error;
            const auto loaded = json::fromJson (text, error);
            expect (loaded.has_value(), error);

            if (! loaded)
                return;

            juce::StringArray problems;
            auto chain = buildChain (loaded->patches[0], ShowFolder(), spec, problems);
            expect (problems.isEmpty(), problems.joinIntoString ("; "));
            const auto& first = chain->getBlocks().front();
            expect (first->getTypeId() == PedalGateBlock::typeId);
            expectEquals (first->findParameter ("threshold")->getValue(), 5.0f);
            expectEquals (first->findParameter ("detect")->getChoiceIndex(), 1);
        }
    }
};

static GateRegistrationTests gateRegistrationTests;

class BlockRefsTests final : public juce::UnitTest
{
public:
    BlockRefsTests() : juce::UnitTest ("Block references", "Encore") {}

    void runTest() override
    {
        beginTest ("References round-trip in a schema 5 show, and through a built chain");
        {
            auto show = makeDefaultShow ("Refs");
            BlockModel gate;
            gate.id = "s2-follow";
            gate.type = PedalGateBlock::typeId;
            gate.refs["keyInput"] = "Mic 2";
            gate.refs["linkTo"] = "s2-lead";
            show.patches[0].mainLane().blocks.push_back (gate);

            const auto text = json::toJson (show);
            expect (text.contains ("\"schemaVersion\": 5"));
            expect (text.contains ("\"refs\""));

            juce::String error;
            const auto back = json::fromJson (text, error);
            expect (back.has_value(), error);

            if (! back)
                return;

            const auto& loaded = back->patches[0].mainLane().blocks.back();
            expect (loaded.refs == gate.refs);

            juce::StringArray problems;
            auto chain = buildChain (back->patches[0], ShowFolder(), spec, problems);
            auto* built = chain->getBlocks().back().get();
            expectEquals (built->getRef ("keyInput"), juce::String ("Mic 2"));

            auto patch = back->patches[0];
            captureChain (*chain, patch, ShowFolder());
            expect (patch.mainLane().blocks.back().refs == gate.refs, "kept when the chain is written back");
        }

        beginTest ("A reference alone needs schema 5; a show without any has none");
        {
            auto show = makeDefaultShow ("Plain");
            expect (! json::toJson (show).contains ("\"refs\""));

            if (! show.patches[0].mainLane().blocks.empty())
            {
                show.patches[0].mainLane().blocks.front().refs["keyBlock"] = "x";
                expectEquals (show.requiredSchemaVersion(), 5);
            }
        }
    }
};

class StudioEqRegistrationTests final : public juce::UnitTest
{
public:
    StudioEqRegistrationTests() : juce::UnitTest ("Studio EQ registration", "Encore") {}

    void runTest() override
    {
        beginTest ("The Studio EQ is hidden and a new module; today's EQ is unchanged");
        {
            const auto* type = HiddenBlockTypeTests::findType (getBlockTypes(), StudioEqBlock::typeId);
            expect (type != nullptr && type->hidden && type->newModule);
            const auto menu = getMenuBlockTypes();   // kept: findType points into it
            expect (HiddenBlockTypeTests::findType (menu, StudioEqBlock::typeId) == nullptr);
            const auto* old = HiddenBlockTypeTests::findType (menu, "eq");
            expect (old != nullptr && ! old->newModule, "today's EQ stays in the menu");
            expect (createBlock (StudioEqBlock::typeId)->getTypeId() == juce::String (StudioEqBlock::typeId));
            expect (createBlock ("eq")->findParameter ("midQ") != nullptr, "and is still today's");
        }

        beginTest ("A show with a Studio EQ saves as schema 5, loads back and plays its bands");
        {
            auto show = makeDefaultShow ("Q24");
            BlockModel q24;
            q24.id = "q24-1";
            q24.type = StudioEqBlock::typeId;
            q24.params["b03Used"] = 1.0f;
            q24.params["b03Shape"] = (float) StudioEqBlock::Shape::tiltShelf;
            q24.params["b03Gain"] = 4.0f;
            q24.params["b03Slope"] = 4.0f;
            q24.params["autoGain"] = (float) StudioEqBlock::AutoGain::smart;
            show.patches[0].mainLane().blocks.insert (show.patches[0].mainLane().blocks.begin(), q24);

            const auto text = json::toJson (show);
            expect (text.contains ("\"schemaVersion\": 5"));
            juce::String error;
            const auto loaded = json::fromJson (text, error);
            expect (loaded.has_value(), error);

            if (! loaded)
                return;

            juce::StringArray problems;
            auto chain = buildChain (loaded->patches[0], ShowFolder(), spec, problems);
            expect (problems.isEmpty(), problems.joinIntoString ("; "));
            auto* eq = dynamic_cast<StudioEqBlock*> (chain->getBlocks().front().get());
            expect (eq != nullptr);

            if (eq != nullptr)
            {
                expectEquals (eq->getNumBandsInUse(), 1);
                expect (eq->getBand (2).shape == StudioEqBlock::Shape::tiltShelf);
                expectEquals (eq->findParameter ("autoGain")->getChoiceIndex(), (int) StudioEqBlock::AutoGain::smart);
                expectEquals ((int) eq->getBandDesigns (spec.sampleRate).size(), 1);
            }
        }

        beginTest ("Show size and load time with 8 Studio EQs (every parameter written)");
        {
            auto show = makeDefaultShow ("Eight");
            auto& blocks = show.patches[0].mainLane().blocks;
            const auto before = json::toJson (show).getNumBytesAsUTF8();

            for (int i = 0; i < 8; ++i)
            {
                // As a captured chain writes it: every parameter's value.
                StudioEqBlock eq;
                BlockModel m;
                m.id = "q" + juce::String (i);
                m.type = StudioEqBlock::typeId;

                for (const auto& p : eq.getParameters())
                    m.params[p->getSpec().id] = p->getValue();

                m.params["b01Used"] = 1.0f;
                blocks.push_back (m);
            }

            const auto text = json::toJson (show);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            juce::String error;
            const auto loaded = json::fromJson (text, error);
            const auto t1 = juce::Time::getMillisecondCounterHiRes();
            juce::StringArray problems;
            auto chain = loaded ? buildChain (loaded->patches[0], ShowFolder(), spec, problems) : nullptr;
            const auto t2 = juce::Time::getMillisecondCounterHiRes();
            expect (chain != nullptr);

            const auto kib = (double) (text.getNumBytesAsUTF8() - before) / 1024.0;
            logMessage ("8 Studio EQs add " + juce::String (kib, 1) + " KiB to the show (" + juce::String (kib / 8.0, 1)
                        + " KiB each); reading it takes " + juce::String (t1 - t0, 1) + " ms, building the patch "
                        + juce::String (t2 - t1, 1) + " ms");
            expectLessThan (kib, 1024.0, "well under a megabyte");
        }
    }
};

static BlockRefsTests blockRefsTests;
static NewModuleSchemaTests newModuleSchemaTests;
static StudioEqRegistrationTests studioEqRegistrationTests;

} // namespace encore::test
