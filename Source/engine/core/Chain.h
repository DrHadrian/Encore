// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <vector>

#include "engine/core/Block.h"
#include "engine/dsp/FadingDelay.h"
#include "model/Routing.h"

namespace encore
{

class MergeBlock;

/** What the player hands a chain beyond its own input (B2): the interface's
    inputs and the tuner, passed on to every block in ProcessContext. */
struct ChainInputs
{
    const float* const* inputs = nullptr;   // by input slot; null entries: absent
    int numInputs = 0;
    bool tunerOpen = false;
    bool cpuTight = false;                    // B4: passed to every block (ProcessContext::cpuTight)
};

/** An ordered list of blocks that processes a buffer in place.

    Built and prepared off the audio thread, then handed to the audio thread
    whole (see ChainHandover). Its block list never changes while it plays:
    to change the chain, build a new one and hand that over instead.

    Split paths (milestone 11): a "split" block in the main lane sends the
    signal down two paths at once: path A (the blocks after it, up to the
    "merge" block) and path B (blocks added with toPathB, kept after the main
    lane in getBlocks()). The merge mixes them, and the main lane goes on
    after it. The shorter path is delayed to line up with the longer one
    (plugin latency), so the two never comb. The split's on/off fades path B
    in and out; while it's off, path B costs nothing.

    Block indices (getBlocks()) are the patch's: the main lane first, then
    path B, as PatchModel's lanes.
*/
class Chain
{
public:
    /** What keeps sounding when the patch is switched away from. */
    enum class TailMode
    {
        tailsOnly,   // only delay/reverb blocks (and what follows them) ring out
        fullChain    // the whole patch keeps processing its decaying signal
    };

    Chain();

    /** Before handing over only. Main-lane blocks first, then path B's. */
    Block& addBlock (std::unique_ptr<Block> block, bool toPathB = false);

    /** Blocks in the main lane; the rest of getBlocks() are path B's. */
    int getNumMainBlocks() const noexcept   { return numMain; }

    /** Split paths (found by prepare()): the split and merge blocks' indices, -1 without. */
    bool hasSplit() const noexcept          { return splitAt >= 0; }
    int getSplitIndex() const noexcept      { return splitAt; }
    int getMergeIndex() const noexcept      { return mergeAt; }

    /** How much later path B is than path A, in samples (negative: A is later),
        and whether that was more than can be lined up (maxAlignmentSamples).
        Follows the blocks' latency while playing (a Pedal EQ's clip stage
        coming in, a gate's look-ahead): any thread. */
    int getPathLatencyDifference() const noexcept { return latencyB.load (std::memory_order_relaxed) - latencyA.load (std::memory_order_relaxed); }
    bool isAlignmentLimited() const noexcept      { return alignmentLimited.load (std::memory_order_relaxed); }

    /** The most two paths can differ and still be lined up (R0, 3 Dec 2026):
        the Studio EQ's Linear phase at High with both stages is 16 896
        samples at 192 kHz, so this leaves room for other latent blocks on the
        same path (about 170 ms at 192 kHz). Each split's two delay lines are
        sized for it in prepare: 2 lines x 2 channels x (32768 + 1) floats,
        512 KiB per split. */
    static constexpr int maxAlignmentSamples = 32768;
    static constexpr double pathBFadeSeconds = 0.02;

    /** When a path's latency changes while playing, the alignment delay moves
        to the new difference with a crossfade this long (as the Pedal EQ's
        clip stage fades in), never a jump. */
    static constexpr double alignmentFadeSeconds = 0.03;

    const std::vector<std::unique_ptr<Block>>& getBlocks() const noexcept { return blocks; }

    /** Whether block `earlier` comes before block `later` in the signal path
        (B2: what a gate may key from or link to; decision 10). Known once
        prepared. In a split, path B doesn't count path A as before it (nor
        A path B): they run side by side, not one after the other. */
    bool isEarlier (int earlier, int later) const noexcept;

    /** The block (by its index) with this saved id, or -1. */
    int indexOfModelId (const juce::String& modelId) const noexcept;

    /** Whether block i's output is copied for a block keyed from it. */
    bool isTap (int index) const noexcept
    {
        return juce::isPositiveAndBelow (index, (int) taps.size()) && taps[(size_t) index] != nullptr;
    }
    Block* findBlock (const juce::String& typeId) const noexcept;

    /** Off the audio thread, while this chain isn't playing. */
    void prepare (const ProcessSpec& spec);
    const ProcessSpec& getSpec() const noexcept { return preparedSpec; }

    /** Message thread: lets blocks free what the audio thread released. */
    void collectGarbage();

    /** Audio thread. numSamples <= spec.maxBlockSize. The signal comes in mono
        in channels[0]; channels must hold Block::maxChannels buffers. Returns
        how many channels the result has (1, or 2 after a stereo block). */
    int process (float* const* channels, int numSamples, const ChainInputs& inputs = {}) noexcept;
    void reset() noexcept;

    /** Channels at the end of the chain (1 or 2), known once prepared. */
    int getOutputChannels() const noexcept { return outputChannels; }

    //== Routing (any thread; the session sets them, the player reads them) ====
    /** Which input (the engine's input slot) the patch plays. */
    void setInputSlot (int slot) noexcept   { inputSlot.store (juce::jlimit (0, routing::maxInputs - 1, slot), std::memory_order_relaxed); }
    int getInputSlot() const noexcept        { return inputSlot.load (std::memory_order_relaxed); }

    /** How loud it plays into each output (by the engine's output slot), as a
        gain (0 = off). Every output gets 0 dB (1.0) until told otherwise. */
    void setSendGain (int outputSlot, float gain) noexcept;
    float getSendGain (int outputSlot) const noexcept;

    int getLatencySamples() const noexcept;

    //== Patch switching =======================================================
    void setTailMode (TailMode mode) noexcept { tailMode.store (mode, std::memory_order_relaxed); }
    TailMode getTailMode() const noexcept     { return tailMode.load (std::memory_order_relaxed); }

    /** How a switch to and from this patch sounds (any thread).
        fadeIn: how quickly its input comes up when switched to.
        ringOut: how long it keeps getting the guitar (fading) when switched
        away from, so its amp and cab overlap the next patch instead of stopping. */
    void setSwitchFades (double fadeInSeconds, double ringOutSeconds) noexcept
    {
        fadeIn.store ((float) juce::jmax (0.001, fadeInSeconds), std::memory_order_relaxed);
        ringOut.store ((float) juce::jmax (0.001, ringOutSeconds), std::memory_order_relaxed);
    }

    float getFadeInSeconds() const noexcept  { return fadeIn.load (std::memory_order_relaxed); }
    float getRingOutSeconds() const noexcept { return ringOut.load (std::memory_order_relaxed); }

    static constexpr double defaultFadeInSeconds = 0.02;
    static constexpr double defaultRingOutSeconds = 0.15;

    /** Index of the first block with a tail, or -1 (computed by prepare()).
        With a split, a tail inside the paths makes this the split. */
    int getFirstTailBlock() const noexcept { return firstTailBlock; }

    /** Audio thread: process starting at a given block (earlier blocks are
        skipped: used to run only the tails of a patch that was switched away).
        Returns the channels of the result, as process(). */
    int processFrom (int firstBlock, float* const* channels, int numSamples, const ChainInputs& inputs = {}) noexcept;

    /** Message thread: remember every parameter and on/off state as "saved". */
    void saveSnapshot();

    /** Audio thread: return to the saved state (ramped, no clicks). Atomics only. */
    void restoreSnapshot() noexcept;

    //== Foot controls =========================================================
    /** Before the chain plays: let expression pedal `pedal` (1..4) move a
        parameter between min (heel) and max (toe). */
    void addExpressionTarget (int pedal, Parameter& parameter, float min, float max);

    /** Audio thread: a pedal moved (0..1). Atomics only. */
    void applyExpression (int pedal, float position) noexcept;

    /** True if pedal `pedal` moves anything in this patch. */
    bool usesExpression (int pedal) const noexcept;

    /** Audio thread: toggles every block assigned to stomp `number`. Returns
        true if there was one. Atomics only (the block's bypass ramp makes it click-free). */
    bool toggleStomp (int number) noexcept;

    /** Free-form label for the UI and debugging (usually the patch name). */
    juce::String label;

private:
    /** Audio thread: re-reads both paths' latency and moves the alignment. */
    void updateAlignment() noexcept;
    int sumLatency (int from, int to) const noexcept;

    int processRange (int from, int to, float* const* channels, int numChannels, int numSamples,
                      ProcessContext& context) noexcept;

    /** Off the audio thread: resolves keyBlock refs into taps (B2). */
    void resolveKeys();
    void resolveLinks();
    void clearTaps (int from, int to) noexcept;

    enum class Region { beforeSplit, pathA, pathB, afterMerge };
    Region regionOf (int index) const noexcept;

    std::vector<std::unique_ptr<Block>> blocks;
    int numMain = 0;                       // blocks [0, numMain) are the main lane, the rest path B
    int splitAt = -1, mergeAt = -1;
    MergeBlock* merge = nullptr;
    std::atomic<int> latencyA { 0 }, latencyB { 0 };
    std::atomic<bool> alignmentLimited { false };
    dsp::FadingDelay alignA, alignB;       // each delays its path to line up with the other
    juce::AudioBuffer<float> pathB;        // path B's own channels
    std::vector<float> pathBGain;          // its fade, per sample
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> pathBFade { 1.0f };
    bool pathBAsleep = false;
    ProcessSpec preparedSpec;
    juce::AudioBuffer<float> chainInput;   // copy of the dry input, for keyed blocks
    std::vector<std::unique_ptr<juce::AudioBuffer<float>>> taps;   // per block: its output, for a block keyed from it (B2)
    bool anyTaps = false;
    std::uint64_t callbackCount = 0;
    std::atomic<TailMode> tailMode { TailMode::tailsOnly };
    std::atomic<float> fadeIn { (float) defaultFadeInSeconds }, ringOut { (float) defaultRingOutSeconds };
    int firstTailBlock = -1;

    // Channels into and out of each block (prepare()), and at the end.
    std::vector<int> channelsIn, channelsOut;
    int outputChannels = 1;

    std::atomic<int> inputSlot { 0 };
    std::array<std::atomic<float>, (size_t) routing::maxOutputs> sendGains;

    struct ExpressionTarget { int pedal; Parameter* parameter; float min, max; };
    std::vector<ExpressionTarget> expressionTargets;   // fixed once the chain plays

    // Saved state, as atomics so the audio thread can restore it while the
    // message thread updates it. Sized when the chain is prepared.
    std::unique_ptr<std::atomic<float>[]> snapshotValues;
    std::unique_ptr<std::atomic<bool>[]> snapshotEnabled;
    size_t snapshotSize = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Chain)
};

} // namespace encore
