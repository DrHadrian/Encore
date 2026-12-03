// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "engine/dsp/Fft.h"
#include "engine/dsp/MatchedZ.h"

#include <array>
#include <vector>

namespace encore::dsp
{

/** The correction stage of Natural phase (R1, decision 0070;
    docs/research/natural-phase.md): after the bands play as matched-Z
    sections (MatchedZ.h), what is left, R = analog / digital, is smooth, and
    this plays it as a short FIR at a fixed latency, so the whole EQ follows
    the analog prototypes in magnitude **and** phase.

    **Latency** D = 1 ms at every rate (44 / 48 / 96 / 192 samples), the same
    whatever the bands do. The FIR has D taps before its peak and up to 2D
    after (capped at 144 / 288 taps: more adds nothing measurable).

    **Design** (weighted least squares; Golub and Van Loan's Levinson
    recursion for the Toeplitz normal equations, in double): R·e^(-jwD) on
    M/2 + 1 bins; weight 1 where the analog curve is above -46 dB and below
    20 kHz, 1e-3 elsewhere, where R's size is also capped at +18 dB so a
    stopband can't pull the fit. One inverse FFT gives both the weights'
    autocorrelation and the right-hand side. Each slot's R, analog and
    digital response on the bins is kept until the slot changes, so a design
    redoes only what moved.

    **Placement** (the Studio EQ's Stereo, Left, Right, Mid, Side bands): the
    correction is the 2 x 2 matrix C = (product of analog) (product of digital)^-1
    taken in slot order, played at the same latency (no stages in series):
    one FIR when every band is Stereo (or on mono), two for Left/Right bands
    (a kernel per channel), two for Mid/Side bands (M and S), four when both
    kinds are in use.

    **Playing:** the first 64 taps directly, the rest by uniformly
    partitioned overlap-save in blocks of 64, both channels in one complex
    FFT (Gardner, 1995): no latency beyond D, for any callback size. A new
    kernel set crossfades from the old over the next block of 64.

    **Following the bands:** setSlot() whenever a slot's designs change;
    once anything changed, a new kernel set is designed in the callback with
    a fixed budget per block (the slots' bins, the transforms in steps,
    Levinson's steps, the partition FFTs): more work makes a design take more
    blocks, never a callback heavier.

    Threads: prepare() on the message thread (allocates everything for the
    rate). Everything else on the audio thread: no allocation, no locks.
*/
class NaturalCorrector
{
public:
    static constexpr int blockSize = 64;
    static constexpr int maxSlots = 24;
    static constexpr int maxBandsPerSlot = 17;    // a band, or a spectral band's sub-bands
    static constexpr double latencyMs = 1.0;
    static constexpr double floorDb = -46.0;      // weight 1 above it
    static constexpr double weightElsewhere = 1.0e-3;
    static constexpr double ratioCap = 8.0;       // +18 dB where it doesn't matter
    static constexpr double topHz = 20000.0;

    enum class Place { stereo, left, right, mid, side };   // as StudioEqBlock::Place

    NaturalCorrector() : slots ((size_t) maxSlots) {}   // the slots' bands on the heap (about 800 KB)
    enum class Form { scalar, leftRight, midSide, matrix };

    struct Sizes
    {
        int latency = 0;   // D
        int before = 0;    // taps before the peak (D, at most 144)
        int after = 0;     // taps after it (2D, at most 288)
        int bins = 512;    // M
    };

    static Sizes sizesFor (double sampleRate, double tapsAfterFactor = 2.0) noexcept;

    void prepare (double sampleRate, double tapsAfterFactor = 2.0);

    /** Clears the signal history (the kernels stay). */
    void reset() noexcept;

    /** Mono (1) or two channels; on mono every band acts as Stereo. Takes
        effect with the next design (designNow() for at once). */
    void setNumChannels (int numChannels) noexcept;

    /** A slot's bands (count 0: unused) and placement. Copies; marks a new
        design only when something changed. */
    void setSlot (int slot, const MatchedZBand* bands, int count, Place place) noexcept;
    void setSlot (int slot, const MatchedZBand* const* bands, int count, Place place) noexcept;

    /** Designs the kernels now, all at once, and plays them with no fade
        (before playing, or for tests). */
    void designNow() noexcept;

    /** Plays a plain delay of the latency at once (the bands uncorrected) and
        leaves the design pending, done in steps as process() runs: for the
        audio thread, where a design at once would be a long callback. */
    void playDelayNow() noexcept;

    /** Advances a pending design by `units` of work without playing (a path
        warming up); true once nothing is left to design. */
    bool advanceDesign (int units) noexcept;

    /** In place, 1 or 2 channels (as set). */
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    /** Work units per block for a design in steps (0: a design at once). */
    void setBudgetPerBlock (int units) noexcept { budget = units; }
    int unitsPerDesign() const noexcept;

    int getLatency() const noexcept { return sizes.latency; }
    const Sizes& getSizes() const noexcept { return sizes; }
    Form getForm() const noexcept { return sets[(size_t) current].form; }
    bool isDesigning() const noexcept { return pending || phase != Phase::idle; }
    int getDesignsDone() const noexcept { return designsDone; }

    /** The playing correction's response, row r, column c of the 2 x 2
        matrix in L/R (tests): what multiplies input c into output r. */
    Complex kernelResponse (int row, int column, double w) const noexcept;

private:
    struct SlotState
    {
        std::array<MatchedZBand, maxBandsPerSlot> bands {};
        int count = 0;
        Place place = Place::stereo;
        bool fresh = false;   // its bins are up to date
    };

    struct KernelSet;
    void fillHead (KernelSet& set) noexcept;

    struct KernelSet
    {
        Form form = Form::scalar;
        // In L/R, entry e = 2 * row + column; unused entries are zero.
        std::array<std::vector<double>, 4> taps;                     // the full kernels
        std::array<std::array<float, blockSize>, 4> headReversed {};  // taps 0..63, reversed
        std::array<std::vector<Fft::Complex>, 4> partitions;          // P spectra of 2B
        std::array<bool, 4> used {};
    };

    enum class Phase { idle, slots, combine, transform, solve, finish, partitions };

    bool stepDesign (int& units) noexcept;
    template <typename BandAt> void setSlotFrom (int slot, BandAt&& bandAt, int count, Place place) noexcept;
    void computeTails() noexcept;
    int numKernelsFor (Form form) const noexcept { return form == Form::scalar ? 1 : form == Form::matrix ? 4 : 2; }

    double sampleRate = 48000.0;
    Sizes sizes;
    int taps = 0, firstTap = 0, numPartitions = 1, half = 257;
    int numChannels = 2, budget = 0;

    std::array<int, maxSlots> activeSlots {};   // the slots with bands, at the design's start
    int numActive = 0;
    std::vector<SlotState> slots;   // maxSlots, made once in the constructor, never resized
    std::vector<Complex> slotRatio, slotAnalog, slotDigital;   // maxSlots x half
    std::vector<Complex> unitCircle;
    std::vector<Complex> delays;   // e^(-jwD) per bin

    // Design.
    bool pending = false;
    Phase phase = Phase::idle;
    Form designForm = Form::scalar;
    int phaseIndex = 0, phaseBin = 0, kernelIndex = 0;
    std::array<std::vector<Complex>, 4> targets;    // per kernel, per bin (R e^-jwD, capped)
    std::array<std::vector<double>, 4> weights;
    std::vector<Fft::Complex> spectrum;
    Fft fft;
    Fft::Job job;
    std::vector<double> col, rhs, solution, forward;
    double levinsonError = 0.0, levinsonAlpha = 0.0;
    int levinsonStep = 0;
    std::array<std::vector<double>, 4> designed;    // the kernels of the design in progress (taps, from firstTap)

    // Playing: two kernel sets (the playing one, and the one being faded to).
    std::array<KernelSet, 2> sets;
    int current = 0;
    int fadePosition = blockSize;
    int designsDone = 0;

    std::array<std::vector<float>, 2> history;   // 2B per channel
    int historyIndex = 0;
    std::vector<Fft::Complex> inputLeft, inputRight;   // P spectra each (ring)
    int newestBlock = 0;
    std::array<float, blockSize * 2> previousBlock {}, currentBlock {};
    std::array<std::array<float, blockSize * 2>, 2> tailOut {};
    std::vector<Fft::Complex> work, workRight;
    int position = 0;
};

} // namespace encore::dsp
