// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "engine/core/Block.h"
#include "engine/dsp/Crossfade.h"
#include "engine/dsp/FilterBand.h"
#include "engine/dsp/LinearPhaseFilter.h"
#include "engine/dsp/MatchedZ.h"
#include "engine/dsp/NaturalCorrector.h"
#include "engine/dsp/Loudness.h"
#include "engine/dsp/Oversampler.h"
#include "engine/dsp/Saturation.h"
#include "engine/dsp/SpectralDetector.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace encore
{

/** The Studio EQ "Q24": a parametric EQ with 24 band slots (native module,
    an FX Unit; its DSP is the Encore Engine's). Spec: claude/EQ-PLAN.md §2;
    stage B3 (decision 0067) builds its core: the bands in Zero latency, the
    output tools, presets and A/B data.

    Every slot's parameters exist all the time (bNNUsed, bNNFreq ...), so
    presets, expression and scenes point at a slot; adding a band takes a
    free slot (a model edit, PatchBuilder.h). A free slot, a band that is off
    and a band that changes nothing cost nothing.

    Signal: the bands in use, in slot order, in series (gain scale inside
    them) -> auto gain -> output -> pan / width (stereo) -> invert. It keeps
    the channels it gets; no tail, no latency (Zero latency is the only phase
    mode until B5).

    Parameters B4, B5 and R1 bring to life (dynamics, placement, character,
    Quality, phase) are registered already, saved and loaded, and change
    nothing yet.

    Hidden from the Add block menu until its UI (U3) and the rig test; a
    show that uses it is schema 5.

    Threads: as every block: the constructor and prepareBlock on the message
    thread, processBlock and resetBlock on the audio thread (no allocation,
    no locks; it only designs, glides and plays). The getters marked "any
    thread" read atomics.
*/
class StudioEqBlock final : public Block
{
public:
    static constexpr auto typeId = "studioEq";
    static constexpr int numSlots = 24;

    // Choices: their order is saved in shows, never reorder.
    enum class Shape { bell, lowShelf, highShelf, lowCut, highCut, notch, bandPass, tiltShelf, allPass };
    static constexpr int numSlopes = 10;
    static constexpr std::array<int, numSlopes> slopeValues { 6, 12, 18, 24, 30, 36, 48, 72, 96, 96 };
    static constexpr int brickwallSlope = 9;   // plays as 96 dB/oct until Linear phase (B5)
    enum class Place { stereo, left, right, mid, side };
    enum class Mode { staticBand, dynamic, spectral };
    enum class Side { thisBand, dryGuitar };
    enum class SideFilter { follows, own };
    enum class Phase { zeroLatency, natural, linear };
    enum class LinearQuality { low, medium, high };
    enum class Character { clean, soft, warm };
    enum class Quality { live, high, max };
    enum class AutoGain { off, curve, smart };
    enum class CpuTight { keepTheSound, makeItLighter };
    enum class SpectralMethod { subBands, fft };   // B5: spectralMethod, block-wide
    static constexpr std::array<int, 4> displayRanges { 3, 6, 12, 30 };

    static constexpr float defaultFrequency = 1000.0f;
    static constexpr float defaultSideFrequency = 1000.0f;   // bNNSideFreq, 20 Hz .. 20 kHz (Proposed)
    static constexpr float defaultSideQ = 1.0f;              // bNNSideQ, 0.1 .. 10 (Proposed)
    static constexpr float defaultDensity = 50.0f;           // bNNDensity, 0 .. 100 % (B5)
    static constexpr float thresholdAutoBelowDb = -60.5f;   // the Thresh knob's bottom (-61) reads Auto

    /** "b07Gain": slot is 0-based, the id 1-based and two digits. */
    static juce::String slotId (int slot, const char* suffix);

    /** One slot's band as the parameters say. */
    struct BandSettings
    {
        bool used = false, on = true;
        Shape shape = Shape::bell;
        double frequency = defaultFrequency, gainDb = 0.0, q = 1.0;
        int slope = 1;   // index into slopeValues
    };

    /** A slot's settings as the engine designs them (gain scale applied to
        bells, shelves and tilt; Brickwall as 96 dB/oct). Any thread. */
    static dsp::FilterSettings filterSettingsFor (const BandSettings& band, double gainScalePercent) noexcept;

    /** The designs of the bands that play, in slot order, as the parameters
        are set now (their targets), for a curve: dsp::responseDb of these is
        what the audio plays once it settles. Message thread (it reads atomics). */
    std::vector<dsp::FilterBandDesign> getBandDesigns (double sampleRate) const;

    /** The settings of slot (0-based), as the parameters are set now. Any thread. */
    BandSettings getBand (int slot) const noexcept;

    /** How many slots are in use. Any thread. */
    int getNumBandsInUse() const noexcept;

    /** The parameters of one slot, in the plan's order (EQ-PLAN §2.9). */
    struct SlotParameters
    {
        Parameter *used, *on, *shape, *freq, *gain, *q, *slope;
        Parameter *place, *mode, *range, *thresh, *attack, *release, *side, *sideFilter;   // B4
        Parameter *sideFreq, *sideQ;   // B4: SideFilter Own's frequency and Q (registered after the rest)
        Parameter *density, *specTilt; // B5: spectral Density (0..100 %) and Tilt (Off, On), registered after B4's
    };

    const SlotParameters& getSlotParameters (int slot) const noexcept { return slots[(size_t) slot].p; }

    //== The output tools (EQ-PLAN §2.5) =========================================
    // Order: bands (gain scale inside) -> auto gain -> output -> pan / width
    // (stereo only) -> invert.

    /** Auto gain, Curve: the gain that gives pink noise from 80 Hz to 8 kHz
        (a guitar's range) the same RMS after the bands as before, from the
        response at 48 log-spaced points, recomputed every 10 ms while a band
        moves (Proposed). Any thread. */
    static constexpr double curveLowHz = 80.0, curveHighHz = 8000.0;
    static constexpr int curvePoints = 48;
    static constexpr double curveIntervalSeconds = 0.01;
    static double curveGainDb (std::span<const dsp::FilterBandDesign> designs, double sampleRate) noexcept;

    /** Auto gain, Smart (Proposed, tuned on the rig in U3): starts from the
        Curve value and corrects it by the difference in K-weighted loudness
        (BS.1770) between the EQ's input and the bands' output over 3 s; only
        while the input is above -45 LUFS, over the window and in the last
        100 ms (someone playing now), and the tuner is closed; at most
        1 dB per second, within +-6 dB of the Curve value. */
    static constexpr double smartWindowSeconds = 3.0, smartGateLufs = -45.0;
    static constexpr double smartRateDbPerSecond = 1.0, smartLimitDb = 6.0;

    static constexpr double autoGainRampSeconds = 0.02;   // how the applied auto gain moves (and a mode switch crossfades)
    static constexpr double invertFadeSeconds = 0.01;

    /** The auto gain applied now, dB (0 when Off). Any thread. */
    float getAutoGainDb() const noexcept { return autoGainNow.load (std::memory_order_relaxed); }

    //== Dynamic bands (EQ-PLAN §2.2; B4, values Proposed, tuned on the rig in U3)
    // A band with a gain (Bell, the shelves, Tilt) in Mode Dynamic moves its
    // gain from its own Gain towards Range while its sidechain is over the
    // threshold: 1 dB for each dB over, up to |Range|, with a soft knee;
    // Attack and Release smooth the movement in dB. Gain scale scales the
    // movement as it scales the Gain (Adrian, 28 Nov). Spectral plays as
    // Dynamic until B5 builds the real spectral bands.
    //
    // The sidechain: This band = the EQ's input (before any band, so bands
    // don't steer each other); Dry guitar = ProcessContext::chainInput (This
    // band when there's none). Filtered as the band (Follows: a Bell hears a
    // band pass at its frequency and Q, a low shelf a 12 dB/oct low pass at
    // its frequency, a high shelf a 12 dB/oct high pass, a Tilt everything)
    // or by its own band pass (Own: SideFreq, SideQ).
    static constexpr double detectorMs = 5.0;          // RMS of the filtered sidechain
    static constexpr double kneeDb = 6.0;              // soft knee, centred on the threshold
    static constexpr double autoWindowSeconds = 3.0;   // Auto threshold: a slow RMS of the sidechain ...
    static constexpr double autoAboveDb = 3.0;         // ... plus this
    static constexpr double playingDb = -50.0;         // Auto learns only while the source is above this (someone playing) ...
    static constexpr double playingMs = 50.0;          // ... measured this fast, ...
    static constexpr double playingChunkBelowDb = 30.0;  // ... and the 16 samples now not more than this below it
    static constexpr double settledDb = 1.0e-4;        // a movement this close to its target has arrived

    /** Bell, the shelves and Tilt can be dynamic; on the other shapes Mode is
        ignored and the band stays static (U3 greys the controls). */
    static bool canBeDynamic (Shape shape) noexcept;

    /** The law's static curve: how far the band moves (dB, in Range's
        direction, up to |Range|) for a sidechain this far over the threshold. */
    static double movementDb (double overDb, double rangeDb) noexcept;

    /** Mode as it plays: Spectral as Dynamic until B5 (B5 swaps its own path
        in here, the parameters stay as they are). */
    static Mode playedMode (Mode mode) noexcept { return mode; }

    //== Spectral bands, the sub-band method (EQ-PLAN §2.2; B5, Proposed) =======
    // A Spectral band (Bell, shelves, Tilt) with spectralMethod Sub-bands is
    // its static band plus up to 16 narrow dynamic bells across its range,
    // each detecting only its own narrow range (a band pass of the same width)
    // and moving only while that is over the threshold, with the band's Range,
    // Threshold (Auto: the band's own learned level), Attack and Release.
    // Density sets the spacing: 1/3 octave at 0 %, 1/6 at 50 %, 1/12 at 100 %
    // (the bells as wide as their spacing); a band wider than 16 of them
    // spreads its 16 out. Tilt adds +3 dB/oct to each one's level, relative to
    // the band's frequency. Range: a Bell's bandwidth, a low shelf from 4
    // octaves below its corner to half an octave above, a high shelf the
    // mirror, a Tilt 4 octaves either side. Sidechain as a dynamic band's;
    // with Own, the sub-bands hear the sidechain through the Own band pass.
    // Zero latency; in Linear phase their movement goes into the kernel.
    static constexpr int maxSubBands = 16;
    static constexpr double subBandSpacingAt0 = 1.0 / 3.0;   // octaves; halves every 50 % of Density
    static constexpr double spectralTiltDbPerOctave = 3.0;
    static constexpr double subBandFloorShare = 0.01;   // an unmixed level never drops below 1 % of what was heard (-20 dB)

    /** The mode a band plays: Mode as set; on a shape without a gain Static;
        Spectral as Dynamic once When CPU is tight has taken that step. */
    Mode modeOf (int slot) const noexcept;

    /** For tests and U3: how many sub-bands a spectral band has now, and one's
        frequency and movement (dB, gain scale applied). Audio thread values. */
    //== Spectral bands, the FFT method (spectralMethod FFT; B5, Proposed) ======
    // Per bin, as Pro-Q 4: within the band, only the bins over the threshold
    // move, each with the band's Range, Attack and Release in dB. Detection
    // is an STFT of the band's sidechain at linearQuality's resolution (the
    // kernel's own bins), a new spectrum every frame; Density spreads a bin's
    // movement to its neighbours (the same widths as the sub-bands), Tilt as
    // for the sub-bands. It is a linear-phase process: in Zero latency every
    // FFT spectral band plays in one linear-phase stage after the other
    // bands, adding that stage's latency; in Linear phase it joins the
    // kernel, and the latency isn't added twice.
    static constexpr int numSpectralSources = 6;   // Stereo, Left, Right, Mid, Side placements, and the dry guitar

    /** For tests and U3: an FFT spectral band's movement at a frequency now (dB, gain scale applied). */
    float getSpectralGainDb (int slot, double frequency) const noexcept;

    int getNumSubBands (int slot) const noexcept;
    double getSubBandFrequency (int slot, int subBand) const noexcept;
    float getSubBandGainDb (int slot, int subBand) const noexcept;

    /** The sidechain filter of a band (no sections = unfiltered). Any thread. */
    static dsp::FilterSettings sidechainSettingsFor (const BandSettings& band, SideFilter filter, double ownFrequency,
                                                     double ownQ, bool& filtered) noexcept;

    /** For U3's moving curve: the gain band `slot` plays now, its movement
        included, gain scale applied (dB); and the movement alone. Any thread,
        lock-free (updated every buffer). */
    float getLiveGainDb (int slot) const noexcept      { return liveGain[(size_t) slot].load (std::memory_order_relaxed); }
    float getDynamicGainDb (int slot) const noexcept   { return liveMove[(size_t) slot].load (std::memory_order_relaxed); }

    /** The threshold Auto has learned for `slot`, dB (-infinity before it has
        heard anything). Any thread. */
    float getAutoThresholdDb (int slot) const noexcept { return liveAuto[(size_t) slot].load (std::memory_order_relaxed); }

    //== Character (EQ-PLAN §2.4; B4, values Proposed, tuned on the rig in U3)
    // After the bands, before auto gain. Clean is not in the path (no
    // oversampling, no latency, bit-exact). Soft and Warm are the shared
    // dsp::Saturation curves, oversampled by Quality (Live 2x, High 4x,
    // Max 8x), Drive (0..24 dB) into the curve and the same taken off after
    // it, so a quiet signal keeps its level. Warm sits inside a +3 dB low
    // emphasis at 150 Hz (and its exact inverse after), for a little low-end
    // weight; a 1 Hz DC blocker follows. Coming into or out of the path, or
    // Soft <-> Warm, crossfades 30 ms; a Quality change crossfades 10 ms (the
    // Oversampler). The latency is reported, and split paths follow it.
    static constexpr double characterFadeSeconds = 0.03;
    static constexpr int characterWarmupSamples = 128;   // recent input run through a stage before it comes in
    static constexpr double dcBlockerHz = 1.0;

    /** The character stage is in the path now (its latency is reported). Any thread. */
    bool isCharacterInPath() const noexcept { return characterLatency.load (std::memory_order_relaxed) >= 0; }

    /** The character stage's oversampling latency while it's in the path,
        else 0. Any thread (an atomic: the Chain reads it every buffer). */
    int getLatencySamples() const noexcept override
    {
        return pathLatency.load (std::memory_order_relaxed) + juce::jmax (0, characterLatency.load (std::memory_order_relaxed));
    }

    //== Linear phase (EQ-PLAN §2.3; B5) ========================================
    // phase Linear plays the bands through dsp::LinearPhaseFilter at
    // linearQuality's resolution instead of the IIR bands; dynamic bands go
    // in with their movement, detected on the undelayed input (so they act
    // ahead of the sound by the latency).
    // A change of path (mode, resolution, or the Mid/Side stage coming or
    // going) warms the new path up on a copy of the input, then dips: the
    // old path out in 10 ms, the new one in over 10 ms (Adrian, 28 Nov: a
    // latency change can't be lined up either way), and the new latency is
    // reported at the dip's middle, so split paths follow it.
    static constexpr double pathDipSeconds = 0.01;

    /** The mode playing (Linear only while the Linear path plays). Any thread. */
    bool isLinearPlaying() const noexcept   { return linearPlaying.load (std::memory_order_relaxed); }

    //== Natural phase (EQ-PLAN §2.3; R1, decision 0070) ========================
    // phase Natural plays the bands as matched-Z sections (dsp/MatchedZ: the
    // analog prototype's poles and zeros, exact), then dsp::NaturalCorrector,
    // a short FIR that corrects what is left, so the EQ follows the analog
    // curves in magnitude and phase (within 0.1 dB and 5 degrees, 20 Hz -
    // 20 kHz, at every rate; docs/research/natural-phase.md). The latency is
    // fixed: 1 ms at every rate, whatever the bands do. Bands move, glide and
    // act as in Zero latency (the IIR sections every 16 samples); the
    // correction follows a design behind, crossfaded. Placement: one
    // correction for every placement, at the same latency (no stages in
    // series). FFT spectral bands stay a linear-phase stage after it, as in
    // Zero latency. Changing to or from Natural is a path change (B5's dip).
    static constexpr int correctorUnitsPerBlock = 8000;   // warming up: a design of 8 bands in about 7 blocks of 64 at 48 kHz (Proposed)
    static constexpr int correctorPlayUnitsPerBlock = 2000;   // playing (a band moving, a knob turned): a quarter of that (Claude)

    /** Natural phase plays now. Any thread. */
    bool isNaturalPlaying() const noexcept  { return naturalPlaying.load (std::memory_order_relaxed); }
    bool isPathChanging() const noexcept    { return pathChanging.load (std::memory_order_relaxed); }

    //== When CPU is tight (EQ-PLAN §2.6, decision 12; B4) ======================
    // With "Make it lighter", while ProcessContext::cpuTight holds, the block
    // takes one step down per tight stretch, then waits 1 s to see whether
    // that was enough (Proposed), in this order: Spectral bands act as
    // Dynamic; Linear phase becomes Zero latency; Natural phase becomes Zero
    // latency (R1); Quality becomes Live. Only a
    // step that changes something now is taken (Adrian, 28 Nov: if none is
    // left, the block isn't marked lighter); it never switches the EQ off.
    // It stays lighter until Back to full (no automatic return mid-show), and
    // isn't saved: a new block starts at full. "Keep the sound" changes
    // nothing. Each step crossfades as its setting does and reports its latency.
    static constexpr double lighterWaitSeconds = 1.0;
    enum LighterStep { spectralAsDynamic = 1, linearAsZeroLatency = 2, qualityLive = 4, naturalAsZeroLatency = 8 };
    static constexpr bool spectralBandsBuilt = true;

    /** The steps taken (LighterStep bits; 0 = at full), for U3's "Lighter: CPU
        was tight". Any thread. */
    int getLighterSteps() const noexcept { return lighterSteps.load (std::memory_order_relaxed); }
    bool isLighter() const noexcept      { return getLighterSteps() != 0; }

    /** U3's Back to full: the block returns to its full settings (crossfaded).
        Any thread (taken up at the next buffer). */
    void backToFull() noexcept { backToFullRequested.store (true, std::memory_order_relaxed); }

    //== Band listen (EQ-PLAN §2.1; B4 engine side; Edit only, not saved) =======
    // While a band is listened to, the output is the EQ's input through a
    // band pass at that band's frequency and Q (shelves and cuts: the side
    // they act on, a 12 dB/oct low or high pass; a Tilt: everything), on
    // every channel. A dynamic band plays its sidechain as its detector hears
    // it (its source and filter, Own or Follows), so the sidechain can be set
    // by ear. In and out (and from one band to another) crossfade 20 ms.
    static constexpr double listenFadeSeconds = 0.02;

    /** Listen to slot (0-based); clearListen() stops. Any thread (atomics,
        taken up at the next buffer). A slot that isn't in use plays nothing. */
    void setListen (int slot) noexcept  { listenRequest.store (juce::isPositiveAndBelow (slot, numSlots) ? slot : -1, std::memory_order_relaxed); }
    void clearListen() noexcept         { listenRequest.store (-1, std::memory_order_relaxed); }
    int getListen() const noexcept      { return listenRequest.load (std::memory_order_relaxed); }

    /** The listen filter of a static band (no sections = unfiltered). Any thread. */
    static dsp::FilterSettings listenSettingsFor (const BandSettings& band, bool& filtered) noexcept;

    static constexpr double toggleSeconds = 0.01;    // a band on, off, in or out of use glides to or from flat
    static constexpr int updateInterval = 16;        // samples between redesigns while a value moves

    StudioEqBlock();

    std::span<const FactoryPreset> getFactoryPresets() const noexcept override;
    bool isPresetParameter (const Parameter& parameter) const noexcept override;

private:
    void prepareBlock (const ProcessSpec& spec) override;
    void resetBlock() noexcept override;
    void processBlock (float* const* channels, int numChannels, int numSamples, const ProcessContext& context) noexcept override;

    struct Slot
    {
        SlotParameters p {};
        dsp::FilterBand<maxChannels> band, oldBand;   // oldBand: a Shape or Slope change's old setting, while it crossfades
        dsp::Crossfade fade;
        bool playing = false;                         // in use and on, as last applied
        int shape = -1, slope = -1;                   // as last applied
        int place = 0, oldPlace = 0;                  // Place as it plays (Stereo on a mono signal), and the old one while it crossfades
        int toggleRemaining = 0;                      // samples left of a glide to or from flat

        // Freq and Q ramp in log steps, as a knob turns (the parameter's own
        // ramp is linear: 30 Hz -> 30 kHz would jump octaves per chunk at first).
        juce::SmoothedValue<double, juce::ValueSmoothingTypes::Multiplicative> freqRamp, qRamp;

        // Dynamics (B4), audio thread.
        dsp::FilterBand<maxChannels> sideBand;        // the sidechain filter
        dsp::FilterSettings sideSettings {};          // as last designed
        bool sideFiltered = false, sideDesigned = false;
        std::array<double, maxChannels> sideMs {};    // the detector (mean square) per detection channel
        double autoMs = 0.0;                          // Auto threshold: the slow mean square, once learned
        bool autoLearned = false;
        double moveDb = 0.0;                          // the movement now (dB, before gain scale)
        double designedMoveDb = 0.0;                  // ... as the band was last designed with
        bool dynamic = false;                         // dynamics run this buffer
        bool spectral = false, subMoveChanged = false; // B5: the sub-bands run this buffer, and move
        bool fftSpectral = false, fftChanged = false; // B5: an FFT spectral band this buffer, with new bin movements
        double fftThresholdDb = 0.0;                  // its threshold now (Auto: learned; +infinity before)
        bool moveChanged = false;                     // the movement changes within this buffer

        // Natural phase (R1): the band's matched-Z image, kept for the settings it was made for.
        dsp::MatchedZBand natural {};
        dsp::FilterSettings naturalKey {};
        bool naturalValid = false;

        bool valuesMoving() const noexcept { return freqRamp.isSmoothing() || qRamp.isSmoothing() || p.gain->isSmoothing(); }
        void snapValues() noexcept
        {
            freqRamp.setCurrentAndTargetValue (p.freq->getValue());
            qRamp.setCurrentAndTargetValue (p.q->getValue());
            p.gain->snapToTarget();
        }
    };

    /** The design of a slot at its parameters' current (ramped) values, its
        dynamic movement added to its gain: Zero latency's (matched) design,
        what the curve and Linear phase use. Audio thread. */
    dsp::FilterBandDesign designNow (const Slot& slot, double gainScale, double moveDb = 0.0) const noexcept;
    dsp::FilterSettings settingsNow (const Slot& slot, double gainScale, double moveDb) const noexcept;

    /** What the IIR bands play: designNow, or in Natural phase the matched-Z
        image (kept in the slot for the correction). Audio thread. */
    dsp::FilterBandDesign playDesign (Slot& slot, double gainScale, double moveDb) noexcept;
    static const dsp::MatchedZBand& naturalOf (dsp::MatchedZBand& natural, dsp::FilterSettings& key, bool& valid,
                                               const dsp::FilterSettings& settings, double rate) noexcept;

    /** Natural phase: the correction kept in step with the bands (from the
        bands' settings while the path warms up), and the IIR bands switched
        between Zero latency's and Natural's designs. Audio thread. */
    void syncCorrector (int numChannels) noexcept;
    void setNaturalDesigns (bool natural) noexcept;

    /** Dynamics: the sidechain of every dynamic band through its detector,
        the movement per 16-sample chunk into `moves`. Audio thread. */
    void detectDynamics (const float* const* channels, int numChannels, int numSamples, const ProcessContext& context) noexcept;
    void detectSlot (Slot& slot, int index, const float* const* source, int numSource, int numSamples,
                     const std::uint8_t* playing, bool tunerOpen) noexcept;
    float* movesOf (int slot) noexcept { return moves.data() + (size_t) slot * (size_t) maxChunks; }

    /** B5: a spectral band's sub-bands. Audio thread. */
    struct SubBand
    {
        dsp::FilterBand<maxChannels> detector, band;
        std::array<double, maxChannels> ms {};
        double frequency = 1000.0, q = 4.0, tiltDb = 0.0;
        double moveDb = 0.0, designedMoveDb = 0.0;
        dsp::MatchedZBand natural {};                 // Natural phase (R1), as for a slot
        dsp::FilterSettings naturalKey {};
        bool naturalValid = false;
    };

    struct SubBands
    {
        std::array<SubBand, maxSubBands> subs {};
        int count = 0;
        std::array<double, 5> layoutKey { -1.0 };   // shape, frequency, Q, Density, Own: the layout follows them

        // A guard detector beyond each edge (hears, doesn't act), and the
        // unmixing: each detector also hears its neighbours through its band
        // pass's skirts, so the levels are solved for each one's own share
        // (power: heard = leakage x own; own = unmix x heard).
        std::array<dsp::FilterBand<maxChannels>, 2> guards;
        std::array<std::array<double, maxChannels>, 2> guardMs {};
        std::array<std::array<double, maxSubBands + 2>, maxSubBands + 2> unmix {};
    };

    void layOutSubBands (Slot& slot, int index) noexcept;
    void detectSubBands (Slot& slot, int index, const float* const* source, int numSource, int numSamples,
                         const std::uint8_t* playing, bool tunerOpen) noexcept;
    float* subMovesOf (int slot, int subBand) noexcept
    {
        return subMoves.data() + ((size_t) slot * maxSubBands + (size_t) subBand) * (size_t) maxChunks;
    }
    dsp::FilterBandDesign subBandDesign (const SubBand& sub, double moveDb, double gainScale) const noexcept;
    dsp::FilterBandDesign playSubDesign (SubBand& sub, double moveDb, double gainScale) noexcept;   // Natural: matched-Z
    static bool isScaled (int shape) noexcept;

    /** Picks up on/off, in/out of use, Shape and Slope. Audio thread. */
    void applyChoices (Slot& slot, double gainScale) noexcept;
    void processSlot (Slot& slot, float* const* channels, int numChannels, int numSamples) noexcept;

    /** A band in its placement (EQ-PLAN §2.1): Stereo both channels, Left or
        Right that channel alone, Mid or Side encoded to M/S around this band
        (M = (L + R) / 2, S = (L - R) / 2), filtered, decoded. A band that
        changes nothing touches nothing. Audio thread. */
    static void processPlaced (dsp::FilterBand<maxChannels>& band, Place place, float* const* channels, int numChannels,
                               int numSamples) noexcept;

    /** Audio thread: the Curve value from the bands' current designs (cheap:
        precomputed cosines, |H|^2 per section). */
    double curveNow() const noexcept;
    void processOutput (float* const* channels, int numChannels, int numSamples, bool tunerOpen) noexcept;

    /** The character stage (Soft or Warm): one per path, two so Soft <-> Warm
        can crossfade. Audio thread after prepare. */
    struct CharacterPath
    {
        dsp::Oversampler oversampler;
        dsp::LowEmphasis pre, post;          // Warm only
        dsp::FilterBand<maxChannels> dcBlocker;
        dsp::Saturation::Curve curve = dsp::Saturation::Curve::soft;

        void reset() noexcept { oversampler.reset(); pre.reset(); post.reset(); dcBlocker.reset(); }
    };

    void processCharacter (float* const* channels, int numChannels, int numSamples) noexcept;
    void runCharacter (CharacterPath& path, float* const* channels, int numChannels, int numSamples, float driveFrom,
                       float driveTo) noexcept;
    void rememberCharacterInput (const float* const* channels, int numChannels, int numSamples) noexcept;
    void warmUpCharacter (CharacterPath& path, int numChannels) noexcept;
    dsp::Quality qualityNow() const noexcept;

    /** Band listen: replaces the output, crossfaded. Audio thread. */
    void processListen (float* const* channels, int numChannels, int numSamples, const ProcessContext& context) noexcept;
    void copyEqInput (const float* const* channels, int numChannels, int numSamples) noexcept;

    /** Linear phase: which path should play, the change between paths, and
        the engine's slots kept in step with the bands. Audio thread. */
    struct PathConfig
    {
        bool linear = false;
        dsp::LinearPhaseFilter::Resolution resolution = dsp::LinearPhaseFilter::Resolution::medium;
        dsp::LinearPhaseFilter::Stages stages = dsp::LinearPhaseFilter::Stages::lr;
        bool spectralStage = false;   // Zero latency with FFT spectral bands: the IIR bands, then a linear-phase stage for them
        bool natural = false;         // R1: the IIR bands as matched-Z sections, then the Natural phase correction
        bool operator== (const PathConfig&) const = default;
    };

    PathConfig wantedPath (int numChannels) const noexcept;
    // designAtOnce false (the audio thread): Natural's correction starts as a
    // plain delay and fades in when designed, in steps.
    void startPath (const PathConfig& config, int numChannels, bool immediately, bool designAtOnce = true) noexcept;
    void syncEngine (dsp::LinearPhaseFilter& engine, int numChannels, bool stageOnly) noexcept;
    void spectralRange (int index, double& low, double& high) const noexcept;
    double bandThreshold (Slot& slot, int index, const float* const* source, int numSource, int numSamples,
                          const std::uint8_t* playing, bool tunerOpen) noexcept;
    void fftSpectralMoves (int index, const dsp::SpectralDetector& detector) noexcept;
    bool isFftSpectral (int index) const noexcept;
    float* binMovesOf (int slot) noexcept { return binMoves.data() + (size_t) slot * (size_t) maxBins; }
    void processPaths (float* const* channels, int numChannels, int numSamples, const ProcessContext& context) noexcept;
    void warmIirBands() noexcept;

    /** When CPU is tight: takes a step if one is due. Audio thread. */
    void followCpu (bool cpuIsTight, int numSamples) noexcept;
    void processBands (float* const* channels, int numChannels, int numSamples, const ProcessContext& context) noexcept;

    // On the heap, made once in the constructor (each slot holds two filter
    // bands: the 24 together are about 100 KB, too much for an object that
    // tests and tools put on the stack). Never resized.
    std::vector<Slot> slots;
    Parameter& phase;
    Parameter& linearQuality;
    Parameter& character;
    Parameter& drive;
    Parameter& quality;
    Parameter& output;
    Parameter& pan;
    Parameter& width;
    Parameter& autoGain;
    Parameter& gainScale;
    Parameter& invert;
    Parameter& cpuTight;
    Parameter& displayRange;
    Parameter* spectralMethod = nullptr;   // B5, registered after B4's parameters

    double sampleRate = 48000.0;
    int toggleSamples = 480;

    // Dynamics, audio thread; sized in prepare.
    juce::AudioBuffer<float> eqInput;              // the EQ's input this buffer (This band's sidechain, listen)
    juce::AudioBuffer<float> eqInputMidSide;       // ... as M and S, for Mid and Side bands' sidechains
    bool stereoNow = false;                        // the block gets two channels: placement plays
    std::vector<float> moves;                      // per slot, the movement at the end of each chunk
    std::vector<SubBands> subBands;                // per slot (B5; on the heap: large)
    std::vector<float> subMoves;                   // per slot and sub-band, per chunk
    std::array<dsp::SpectralDetector, numSpectralSources> spectralDetectors;   // B5: shared by the FFT bands with the same source
    std::vector<float> binMoves;                   // per slot, per bin: an FFT spectral band's movement (dB, before gain scale)
    std::vector<int> binMoveSize;                  // per slot: the bins binMoves holds now (0: at rest)
    std::vector<float> binTarget;                  // maxBins: scratch
    int maxBins = 2049;
    std::vector<std::uint8_t> playingInput, playingDry;   // per chunk: someone is playing (Auto learns)
    int maxChunks = 1;
    double detectorCoefficient = 0.0, playingInputMs = 0.0, playingDryMs = 0.0;
    std::array<std::atomic<float>, numSlots> liveGain {}, liveMove {}, liveAuto {};

    // Character, audio thread; sized in prepare.
    const dsp::Saturation saturation;
    std::array<CharacterPath, 2> characterPaths;
    int activePath = -1, fadingPath = -1;          // the path playing and the one fading out (-1: Clean, not in the path)
    int activeCharacter = 0;                       // as last applied
    dsp::Crossfade characterFade;
    juce::AudioBuffer<float> characterHistory, characterWarmup;
    int maxBlock = 512;
    std::atomic<int> characterLatency { -1 };     // -1: not in the path

    // Band listen: the request (any thread), what plays (audio thread).
    std::atomic<int> listenRequest { -1 };
    int listenSlot = -1;
    dsp::FilterBand<maxChannels> listenBand;
    dsp::FilterSettings listenSettings {};
    bool listenFiltered = false;
    juce::SmoothedValue<float> listenAmount;
    juce::AudioBuffer<float> listenBuffer;
    bool eqInputCopied = false;                    // this buffer

    // Linear phase, audio thread; sized in prepare.
    std::array<dsp::LinearPhaseFilter, 2> engines;
    int activeEngine = -1, targetEngine = -1;      // -1: the IIR bands
    PathConfig activeConfig, targetConfig;
    enum class PathState { steady, warming, dipOut, dipIn };
    PathState pathState = PathState::steady;
    int dipRemaining = 0, dipSamples = 480;
    bool iirAudible = true;
    juce::AudioBuffer<float> pathScratch;
    std::atomic<int> pathLatency { 0 };
    std::atomic<bool> linearPlaying { false }, pathChanging { false };

    // Natural phase (R1), audio thread; sized in prepare.
    dsp::NaturalCorrector corrector;
    bool naturalDesigns = false;                   // the IIR bands play matched-Z designs
    int correctorWarmUnits = 8000;                 // design work per block of 64 (and per buffer while warming up)
    std::atomic<bool> naturalPlaying { false };

    // When CPU is tight: written on the audio thread; Back to full is a request.
    std::atomic<int> lighterSteps { 0 };
    std::atomic<bool> backToFullRequested { false };
    int lighterWait = 0, lighterWaitSamples = 48000;   // audio thread

    // Output tools, audio thread.
    std::array<double, curvePoints> pointCos {}, pointCos2 {};
    bool curveDirty = true;
    int curveCountdown = 0, curveIntervalSamples = 480;
    double curveDb = 0.0, smartCorrectionDb = 0.0;
    dsp::SlidingLoudness inputLoudness, bandsLoudness;
    juce::SmoothedValue<float> autoGainDb, outputGain, panLeft, panRight, widthAmount, polarity;
    std::atomic<float> autoGainNow { 0.0f };
    AutoGain lastAutoGainMode = AutoGain::off;
};

} // namespace encore
