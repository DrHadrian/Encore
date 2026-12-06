// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

#include "engine/core/FactoryPresets.h"
#include "engine/core/Parameter.h"

namespace encore
{

struct LinkBus;

struct ProcessSpec
{
    double sampleRate = 0.0;
    int maxBlockSize = 0;

    bool isValid() const noexcept { return sampleRate > 0.0 && maxBlockSize > 0; }
    bool operator== (const ProcessSpec& other) const noexcept
    {
        return juce::exactlyEqual (sampleRate, other.sampleRate) && maxBlockSize == other.maxBlockSize;
    }
};

/** What a chain tells each block about the current callback, beyond its own input. */
struct ProcessContext
{
    /** The chain's input (the dry guitar) for this block of samples, mono.
        Lets e.g. a gate after the amp listen to the clean signal. May be null. */
    const float* chainInput = nullptr;

    /** The interface's inputs this callback, by the engine's input slot
        (B2: a gate keyed from another input). numInputs entries; a null
        entry is an input that isn't there. May be null. */
    const float* const* inputs = nullptr;
    int numInputs = 0;

    /** The tuner is open (B2: noise learning freezes while tuning). */
    bool tunerOpen = false;

    /** The computer is short of CPU (B4, EQ-PLAN §2.6): the audio callback
        took over 85 % of its time for 8 buffers in a row, or overran, up to
        the last buffer (AudioEngine, CpuTightRule). A block that offers "When
        CPU is tight: Make it lighter" steps down; every other block ignores it. */
    bool cpuTight = false;

    /** Which chain callback this is (counts from 1; 0 = outside a chain), so a
        linked follower can tell its leader ran in this one (B2). */
    std::uint64_t callback = 0;

    /** The chain's latency at this block's input, in samples: what blocks
        before it added (B2: a follower lines its leader's decisions up). */
    int latencyIn = 0;

    /** An input by slot, or null. */
    const float* input (int slot) const noexcept
    {
        return inputs != nullptr && slot >= 0 && slot < numInputs ? inputs[slot] : nullptr;
    }
};

/** A block that loads a file (NAM model, cab IR...) shows a "Load" button for it. */
struct FileSlot
{
    juce::String buttonText;    // "Load model..."
    juce::String wildcard;      // "*.nam"
};

/** One processing unit in a chain: gate, EQ, and later NAM amp, cab IR, VST3...

    Subclasses implement prepareBlock/processBlock/resetBlock. The base class
    adds what every block needs and nobody should re-implement:
      - a click-free bypass (10 ms crossfade between dry and processed signal),
      - parameter ramps,
      - per-block CPU measurement shown in the UI.

    Threads: prepare() runs off the audio thread while the block isn't playing
    (it may allocate). process()/reset() run on the audio thread and must not
    allocate, lock or do I/O. setEnabled() and the parameters are safe from any thread.
*/
class Block
{
public:
    static constexpr int maxChannels = 2;

    Block (juce::String typeId, juce::String displayName);
    virtual ~Block();

    //== Any thread ============================================================
    const juce::String& getTypeId() const noexcept { return typeId; }
    const juce::String& getName() const noexcept   { return name; }

    /** The ID of the saved block this was built from (message thread). */
    const juce::String& getModelId() const noexcept         { return modelId; }
    void setModelId (const juce::String& id)                 { modelId = id; }

    /** The file path the saved patch asked for, kept even if loading failed
        (e.g. a USB stick not plugged in), so saving never drops it. */
    const juce::String& getRequestedFile() const noexcept   { return requestedFile; }
    void setRequestedFile (const juce::String& path)         { requestedFile = path; }

    /** The saved block's references by name (BlockModel::refs: a gate's
        keyInput, keyBlock, linkTo). Message thread, or before the block plays. */
    using Refs = std::map<juce::String, juce::String>;
    const Refs& getRefs() const noexcept                     { return refs; }
    void setRefs (Refs newRefs)                              { refs = std::move (newRefs); }
    juce::String getRef (const juce::String& key) const
    {
        const auto found = refs.find (key);
        return found != refs.end() ? found->second : juce::String();
    }

    void setEnabled (bool shouldBeEnabled) noexcept { enabled.store (shouldBeEnabled, std::memory_order_relaxed); }
    bool isEnabled() const noexcept                  { return enabled.load (std::memory_order_relaxed); }

    /** Which stomp switch (1..8) toggles this block, 0 = none. Any thread. */
    void setStomp (int number) noexcept { stomp.store (number, std::memory_order_relaxed); }
    int getStomp() const noexcept       { return stomp.load (std::memory_order_relaxed); }

    const std::vector<std::unique_ptr<Parameter>>& getParameters() const noexcept { return parameters; }
    Parameter* findParameter (const juce::String& id) const noexcept;

    /** Smoothed share of the buffer's time this block used (0.01 = 1 %). */
    double getCpuLoad() const noexcept { return cpuLoad.load (std::memory_order_relaxed); }

    /** How many channels (1 or 2) the block puts out when it gets
        inputChannels: what it gets for most; a stereo plugin 2; an amp or a
        cab 1 (an amp is mono, so a stereo signal is summed into it first).
        The chain mixes up or down before the block, so process() always gets
        this many channels. Asked when the chain is prepared, never while it plays. */
    virtual int getOutputChannels (int inputChannels) const noexcept { return inputChannels; }

    /** Extra delay the block adds, in samples (0 for most). Any thread,
        including the audio thread every buffer (the Chain follows a latency
        that changes while playing, B2): no locks, nothing a message thread
        may free; keep it in an atomic. */
    virtual int getLatencySamples() const noexcept { return 0; }

    /** True for blocks whose sound rings on after the input stops (delay,
        reverb). Patch switching lets these ring out ("spill-over"). */
    virtual bool hasTail() const noexcept { return false; }

    //== Factory presets (FactoryPresets.h; any thread) ========================
    /** The block's compiled-in factory presets (none for most). */
    virtual std::span<const FactoryPreset> getFactoryPresets() const noexcept { return {}; }

    /** Whether a preset sets this parameter (default: every parameter). A
        block leaves out its setup settings (e.g. a Quality switch). */
    virtual bool isPresetParameter (const Parameter&) const noexcept { return true; }

    //== Keys (B2; message thread, while the chain isn't playing) ==============
    /** The chain resolved this block's ref "keyBlock" (Chain::prepare): the
        tap with the earlier block's output (numTapChannels channels, valid
        while this chain lives; null when it didn't resolve), and why not
        ("" when it did or wasn't asked for). Most blocks ignore it. */
    virtual void setKeyTap (const float* const* tapChannels, int numTapChannels, const juce::String& problem)
    {
        juce::ignoreUnused (tapChannels, numTapChannels, problem);
    }

    /** The engine's input slot for the ref "keyInput" (-1: not on this
        computer). AudioEngine::applyPatchRouting sets it when the chain is
        built and whenever the routing changes. Any thread. */
    virtual void setKeyInputSlot (int slot) noexcept { juce::ignoreUnused (slot); }

    /** A block that can lead a link (a gate) shares its decision here. */
    virtual const LinkBus* getLinkBus() const noexcept { return nullptr; }

    /** The chain resolved this block's ref "linkTo" (Chain::prepare): the
        leader's bus (null when it didn't resolve), and why not ("" when it
        did or wasn't asked for). */
    virtual void setLinkLeader (const LinkBus* leader, const juce::String& problem)
    {
        juce::ignoreUnused (leader, problem);
    }

    //== Files (message thread) ================================================
    /** Non-null if this block loads a file. */
    virtual const FileSlot* getFileSlot() const noexcept { return nullptr; }

    /** Loads in the background and swaps in without a gap; calls onDone on the
        message thread with an empty string on success, or an error message. */
    virtual void loadFileAsync (const juce::File&, std::function<void (juce::String error)> onDone)
    {
        if (onDone != nullptr)
            onDone ("This block doesn't load files");
    }

    /** Lets go of the loaded file: the block plays without it, as when it has
        none (U1's "Remove capture": the G7 goes back to DSP only). False if
        this block can't play without its file. */
    virtual bool unloadFile() { return false; }

    /** The file currently in use, if any. */
    virtual juce::File getLoadedFile() const { return {}; }

    /** One line about the loaded file for the UI ("48 kHz, ~9 % CPU"). */
    virtual juce::String getLoadedFileInfo() const { return {}; }

    //== Message thread ========================================================
    /** Frees anything the audio thread has finished with (e.g. a replaced model). */
    virtual void collectGarbage() {}

    //== Off the audio thread, while not playing ===============================
    void prepare (const ProcessSpec& spec);

    /** The spec of the last prepare() (invalid before the first). Message thread. */
    const ProcessSpec& getPreparedSpec() const noexcept { return preparedSpec; }

    //== Audio thread ==========================================================
    /** Processes numChannels channels in place. numSamples <= spec.maxBlockSize. */
    void process (float* const* channels, int numChannels, int numSamples,
                  const ProcessContext& context = {}) noexcept;
    void reset() noexcept;

protected:
    Parameter& addParameter (Parameter::Spec spec);

    virtual void prepareBlock (const ProcessSpec& spec) = 0;
    virtual void processBlock (float* const* channels, int numChannels, int numSamples,
                               const ProcessContext& context) noexcept = 0;
    virtual void resetBlock() noexcept = 0;

    /** Audio thread: the block starts processing again after being fully
        bypassed. Default: a clean state (resetBlock). */
    virtual void wakeBlock() noexcept { resetBlock(); }

    /** Audio thread: called instead of processBlock while fully bypassed
        (e.g. a plugin finishing its tail silently). Default: nothing. */
    virtual void idleBlock (int numSamples) noexcept { juce::ignoreUnused (numSamples); }

private:
    const juce::String typeId, name;
    juce::String modelId, requestedFile;
    Refs refs;
    std::vector<std::unique_ptr<Parameter>> parameters;

    std::atomic<bool> enabled { true };
    std::atomic<int> stomp { 0 };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetAmount { 1.0f };
    bool sleeping = false;                 // fully bypassed: processBlock is skipped entirely
    juce::AudioBuffer<float> dryCopy;      // preallocated for bypass crossfades

    std::atomic<double> cpuLoad { 0.0 };
    double secondsPerSample = 0.0;
    ProcessSpec preparedSpec;

    JUCE_DECLARE_WEAK_REFERENCEABLE (Block)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Block)
};

} // namespace encore
