// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

// Native modules, stage B2: the gates in a show session. Removing a leader
// unlinks its followers in the same edit.

#include "TestSignals.h"
#include "FakeDevice.h"

#include <juce_events/juce_events.h>

#include "engine/blocks/PedalGateBlock.h"
#include "engine/blocks/StudioGateBlock.h"
#include "model/ShowJson.h"
#include "session/ShowSession.h"
#include "session/BlockNames.h"

namespace encore::test
{

class GateSessionTests final : public juce::UnitTest
{
public:
    GateSessionTests() : juce::UnitTest ("Gate session", "Encore") {}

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

    static void playOneBlock (AudioEngine& engine)
    {
        std::vector<float> in ((size_t) blockSize, 0.0f), outL ((size_t) blockSize), outR ((size_t) blockSize);
        const float* inputs[] = { in.data() };
        float* outputs[] = { outL.data(), outR.data() };
        engine.audioDeviceIOCallbackWithContext (inputs, 1, outputs, 2, blockSize, {});
    }

    static BlockModel gateModel (const char* id, const char* type, std::map<juce::String, juce::String> refs = {})
    {
        BlockModel b;
        b.id = id;
        b.type = type;
        b.refs = std::move (refs);
        return b;
    }

    static juce::File writeShow (const juce::File& folder, const ShowModel& show)
    {
        folder.createDirectory();
        folder.getChildFile ("show.json").replaceWithText (json::toJson (show));
        return folder;
    }

    void runTest() override
    {
        juce::MessageManager::getInstance();
        const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory)
                              .getChildFile ("encore-gates-" + juce::String (juce::Random::getSystemRandom().nextInt()));
        temp.createDirectory();

        FakeDevice device;
        AudioEngine engine;
        engine.audioDeviceAboutToStart (&device);

        beginTest ("Removing a leader unlinks its followers, and drops keys from it, in the same edit");
        {
            auto show = makeDefaultShow ("Links");
            auto& blocks = show.patches[0].mainLane().blocks;
            blocks.insert (blocks.begin(), gateModel ("lead", PedalGateBlock::typeId));
            blocks.push_back (gateModel ("follow", StudioGateBlock::typeId, { { "linkTo", "lead" }, { "keyBlock", "lead" }, { "keyInput", "Input 2" } }));
            blocks.push_back (gateModel ("other", PedalGateBlock::typeId, { { "linkTo", "follow" } }));

            ShowSession session (engine);
            expect (session.openShow (writeShow (temp.getChildFile ("Links.encore"), show)).wasOk());
            pumpUntil (engine, [&] { return ! session.isBuilding(); });

            auto* chain = engine.getChain();
            expect (chain != nullptr);

            if (chain != nullptr)
            {
                auto* follower = dynamic_cast<GateBlock*> (chain->getBlocks()[(size_t) chain->indexOfModelId ("follow")].get());
                expect (follower != nullptr && follower->getLinkState() == GateBlock::LinkState::following);
            }

            session.removeBlock (0);   // the leader
            pumpUntil (engine, [&] { return ! session.isBuilding(); });

            const auto* patch = session.getPatch (session.getActivePatchId());
            expect (patch != nullptr);

            if (patch != nullptr)
            {
                const auto& after = patch->mainLane().blocks;
                const auto& follow = *std::find_if (after.begin(), after.end(), [] (auto& b) { return b.id == "follow"; });
                expect (follow.refs.count ("linkTo") == 0 && follow.refs.count ("keyBlock") == 0, "unlinked, its key dropped");
                expectEquals (follow.refs.at ("keyInput"), juce::String ("Input 2"), "an input isn't a block: kept");
                const auto& other = *std::find_if (after.begin(), after.end(), [] (auto& b) { return b.id == "other"; });
                expectEquals (other.refs.at ("linkTo"), juce::String ("follow"), "a link to a block that stays is kept");
            }

            playOneBlock (engine);

            if (auto* rebuilt = engine.getChain())
            {
                auto* follower = dynamic_cast<GateBlock*> (rebuilt->getBlocks()[(size_t) rebuilt->indexOfModelId ("follow")].get());
                expect (follower != nullptr && follower->getLinkState() == GateBlock::LinkState::none);
            }
        }

        beginTest ("The Gate pair in one edit; refused without an amp; the learned floor survives the rebuild");
        {
            auto show = makeDefaultShow ("Pair");   // Amp -> Cab -> Gate -> EQ
            auto& blocks = show.patches[0].mainLane().blocks;
            blocks.push_back (gateModel ("smart", StudioGateBlock::typeId));
            blocks.back().params["mode"] = (float) StudioGateBlock::Mode::smart;

            ShowSession session (engine);
            expect (session.openShow (writeShow (temp.getChildFile ("Pair.encore"), show)).wasOk());
            pumpUntil (engine, [&] { return ! session.isBuilding(); });

            auto* chain = engine.getChain();
            expect (chain != nullptr);

            if (chain != nullptr)
                if (auto* smart = dynamic_cast<GateBlock*> (chain->getBlocks()[(size_t) chain->indexOfModelId ("smart")].get()))
                    smart->setLearnedFloorDb (-58.0f);   // as if it had learned it

            expect (session.addGatePair());
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            playOneBlock (engine);

            const auto* patch = session.getPatch (session.getActivePatchId());
            expect (patch != nullptr);

            if (patch != nullptr)
            {
                const auto& after = patch->mainLane().blocks;
                expectEquals (after[0].type, juce::String (PedalGateBlock::typeId));
                expectEquals (after[1].type, juce::String ("nam"));
                expectEquals (after[2].type, juce::String (PedalGateBlock::typeId));
                expectEquals (after[2].refs.at ("linkTo"), after[0].id);
                expectEquals (blockNames::linkGroup (*patch, after[0].id), 1, "the leader: link mark 1 (fx-gate-pair)");
                expectEquals (blockNames::linkGroup (*patch, after[2].id), 1, "its follower too");
                expectEquals (blockNames::nameOf (*patch, after[0].id), juce::String ("Pedal Gate 1"));
                expectEquals (blockNames::nameOf (*patch, after[2].id), juce::String ("Pedal Gate 2"));

                if (auto* rebuilt = engine.getChain())
                {
                    auto* follower = dynamic_cast<GateBlock*> (rebuilt->getBlocks()[(size_t) rebuilt->indexOfModelId (after[2].id)].get());
                    expect (follower != nullptr && follower->getLinkState() == GateBlock::LinkState::following);
                    auto* smart = dynamic_cast<GateBlock*> (rebuilt->getBlocks()[(size_t) rebuilt->indexOfModelId ("smart")].get());
                    expect (smart != nullptr && std::abs (smart->getLearnedFloorDb() - -58.0f) < 0.5f, "kept across the edit");
                }
            }

            // Without an amp: refused, the patch unchanged.
            while (session.getPatch (session.getActivePatchId())->mainLane().blocks.size() > 1)
                session.removeBlock (0);

            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            const auto before = session.getPatch (session.getActivePatchId())->mainLane().blocks.size();
            expect (! session.addGatePair());
            expectEquals (session.getPatch (session.getActivePatchId())->mainLane().blocks.size(), before);
        }

        beginTest ("Link and unlink in one edit each; only an earlier gate leads (U2 step 8)");
        {
            auto show = makeDefaultShow ("Linking");   // Amp -> Cab -> Gate -> EQ
            auto& blocks = show.patches[0].mainLane().blocks;
            blocks.insert (blocks.begin(), gateModel ("s2", PedalGateBlock::typeId));
            blocks.push_back (gateModel ("x4", StudioGateBlock::typeId));

            ShowSession session (engine);
            expect (session.openShow (writeShow (temp.getChildFile ("Linking.encore"), show)).wasOk());
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            const auto x4At = session.getPatch (session.getActivePatchId())->numBlocks() - 1;

            expect (session.earlierGates (x4At).contains ("s2"), "the S2 before it");
            expect (session.earlierGates (0).isEmpty(), "nothing before the first block");
            expect (! session.linkGate (0, "x4"), "a later gate can't lead");
            expect (! session.linkGate (x4At, "nothing"), "no such block");
            expect (session.linkGate (x4At, "s2"));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            playOneBlock (engine);
            expectEquals (session.getBlockRef (x4At, "linkTo"), juce::String ("s2"));

            if (auto* chain = engine.getChain())
            {
                auto* follower = dynamic_cast<GateBlock*> (chain->getBlocks()[(size_t) chain->indexOfModelId ("x4")].get());
                expect (follower != nullptr && follower->getLinkState() == GateBlock::LinkState::following, "it follows after the rebuild");
            }

            expect (! session.linkGate (x4At, "s2"), "already linked: no edit");
            expect (session.linkGate (x4At, {}), "unlink");
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            expect (session.getBlockRef (x4At, "linkTo").isEmpty());
            expect (! session.linkGate (x4At, {}), "nothing to unlink");

            beginTest ("The X4's key: Input, Guitar, an audio input by the show's name, an earlier block (U2 step 8)");
            expect (session.earlierBlocks (x4At).contains ("s2") && ! session.earlierBlocks (x4At).contains ("x4"));
            expect (session.setGateKey (x4At, (int) StudioGateBlock::Key::audioInput, "Input 2"));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            expectEquals (session.getBlockRef (x4At, "keyInput"), juce::String ("Input 2"));
            expect (session.setGateKey (x4At, (int) StudioGateBlock::Key::block, "s2"));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            expect (session.getBlockRef (x4At, "keyInput").isEmpty() && session.getBlockRef (x4At, "keyBlock") == "s2", "one ref at a time");
            expect (! session.setGateKey (0, (int) StudioGateBlock::Key::guitar), "not a Studio Gate");
            expect (! session.setGateKey (x4At, (int) StudioGateBlock::Key::block, "x4"), "not earlier: refused");
            expect (! session.setGateKey (x4At, (int) StudioGateBlock::Key::audioInput, {}), "an input needs its name");
            expect (session.setGateKey (x4At, (int) StudioGateBlock::Key::guitar));
            pumpUntil (engine, [&] { return ! session.isBuilding(); });
            playOneBlock (engine);
            expect (session.getBlockRef (x4At, "keyBlock").isEmpty());

            if (auto* chain = engine.getChain())
                if (auto* x4 = chain->getBlocks()[(size_t) chain->indexOfModelId ("x4")].get())
                    expectEquals (juce::roundToInt (x4->findParameter ("key")->getValue()), (int) StudioGateBlock::Key::guitar, "the playing block's key");
        }

        temp.deleteRecursively();
    }
};

static GateSessionTests gateSessionTests;

} // namespace encore::test
