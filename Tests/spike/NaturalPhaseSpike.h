// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

// Stage R1a, a research spike: a prototype of Natural phase for the Studio
// EQ, test-only (not built into the app, the Studio EQ unchanged). The report
// is docs/research/natural-phase.md.
//
// Approach C ("matched-Z bands + a short correction FIR"):
//  1. Each band plays as IIR sections whose poles and zeros are the analog
//     prototype's, mapped by z = e^(sT) (the matched-Z, or matched pole-zero,
//     method; a root above Nyquist is held at 0.9 pi), one gain matched to
//     the prototype. No cramping of the resonances or the notches; what's
//     left is smooth.
//  2. What's left, R = analog / digital, is computed root by root (each root
//     contributes (jw - r) / (1 - e^(r' - jw)), smooth everywhere, its limit
//     1 where they meet), and one FIR per stage plays R delayed by D (the
//     fixed latency): designed by weighted least squares on M bins (weight 1
//     where the analog curve is above -46 dB, up to 20 kHz; 1e-3 elsewhere,
//     where R's size is also capped at +18 dB), the Toeplitz normal
//     equations solved by Levinson's recursion, in double.
//  3. The FIR plays with no added latency: its first 64 taps directly, the
//     rest by uniformly partitioned overlap-save in blocks of 64 (Gardner's
//     scheme).
//
// Threads: prepare() allocates; everything else no allocation, no locks.

#include "engine/dsp/Fft.h"
#include "engine/dsp/FilterBand.h"

#include <array>
#include <complex>
#include <vector>

namespace encore::spike
{

using Cd = std::complex<double>;

/** One second-order (or first-order) section of an analog prototype,
    normalised to the band's frequency: (n0 s^2 + n1 s + n2) / (d0 s^2 + d1 s + d2). */
struct AnalogSection
{
    std::array<double, 3> num { 0.0, 0.0, 1.0 }, den { 0.0, 0.0, 1.0 };
    Cd at (double ratio) const noexcept;   // H(j ratio), ratio = f / fc
};

/** A band's analog prototype: the same sections as dsp::FilterBandDesign::make. */
struct AnalogBand
{
    std::array<AnalogSection, 8> sections {};
    int numSections = 0;
    double fc = 1000.0;

    static AnalogBand make (const dsp::FilterSettings& settings, double sampleRate) noexcept;
    Cd at (double frequency) const noexcept;
};

/** The matched-Z image of a band, and what's needed for R root by root. */
struct MztBand
{
    struct Roots
    {
        std::array<Cd, 2> analog {}, mapped {};   // radians per sample
        std::array<Cd, 2> image {};               // e^mapped: the digital root
        int count = 0;
    };

    struct Section
    {
        Roots poles, zeros;
        Cd ratioScale { 1.0, 0.0 };   // makes ratioAt equal analog / digital
    };

    dsp::FilterBandDesign design;   // what the IIR plays
    AnalogBand analog;
    std::array<Section, 8> sections {};
    int numSections = 0;

    static MztBand make (const dsp::FilterSettings& settings, double sampleRate) noexcept;

    /** analog / digital at w (radians per sample). */
    Cd ratioAt (double w) const noexcept;

    /** The same, given z1 = e^(-jw) (cheaper: no exp). */
    Cd ratioAt (double w, Cd z1) const noexcept;

    /** The digital section's response (to check). */
    Cd digitalAt (double w) const noexcept;
};

/** The correction FIR's design and convolution for one stage (two channels,
    one kernel), with the work of a design spread over blocks. */
class Corrector
{
public:
    static constexpr int blockSize = 64;
    static constexpr int maxBands = 24;

    struct Sizes
    {
        int latency = 0;     // D
        int halfWidth = 0;   // K: taps D - K .. D + K
        int bins = 1024;     // M
    };

    static Sizes sizesFor (double sampleRate, double latencyMs = 3.0) noexcept;

    void prepare (double sampleRate, double latencyMs = 3.0);
    void reset() noexcept;

    /** The bands to correct (any thread that owns this; copies). */
    void setBands (const MztBand* bands, int count) noexcept;

    /** Designs the kernel now, all at once (tests, and the first kernel). */
    void designNow() noexcept;

    /** In place, 1 or 2 channels. Spreads a pending design over the blocks
        with `budget` work units per block of 64 (0: designs at once). */
    void process (float* const* channels, int numChannels, int numSamples) noexcept;

    int getLatency() const noexcept { return sizes.latency; }
    const std::vector<double>& getKernel() const noexcept { return kernel[(size_t) current]; }
    void setBudgetPerBlock (int units) noexcept { budget = units; }
    int getDesignsDone() const noexcept { return designsDone; }

    /** Work units of one whole design (for sizing a budget). */
    int unitsPerDesign() const noexcept;

private:
    // Design, in steps.
    enum class Phase { idle, bands, combine, transform, solve, partitions };
    bool stepDesign (int& units) noexcept;
    void finishSolve() noexcept;

    double sampleRate = 48000.0;
    Sizes sizes;
    int taps = 0, firstTap = 0, numPartitions = 0;

    std::array<MztBand, maxBands> bands {};
    int numBands = 0;
    bool pending = false;

    // Each band's R and |analog|^2 on the bins, kept until the band changes.
    std::vector<Cd> bandRatio;         // maxBands x (M/2 + 1)
    std::vector<double> bandPower;
    std::array<bool, maxBands> bandFresh {};
    std::vector<Cd> unitCircle;        // e^(-j w_k)
    std::array<float, blockSize> headReversed[2] {};

    Phase phase = Phase::idle;
    int phaseBand = 0, phaseBin = 0;
    std::vector<Cd> ratio, ratioAcc;          // M/2 + 1
    std::vector<double> powerAcc;             // |analog|^2
    std::vector<dsp::Fft::Complex> spectrum;  // M (packed weights and target)
    dsp::Fft fftBig, fftSmall;
    dsp::Fft::Job job;
    std::vector<double> col, rhs, solution, forward, backward, scratch;
    int levinsonStep = 0;
    double levinsonError = 0.0;

    // Kernels: two (playing, and the one being faded to).
    std::array<std::vector<double>, 2> kernel;
    std::array<std::vector<dsp::Fft::Complex>, 2> partitionSpectra;   // P x 128
    int current = 0;
    int fadePosition = blockSize;   // blockSize = not fading
    int designsDone = 0;
    int budget = 0;

    // Convolution state (two channels packed into one complex FFT).
    std::array<std::vector<float>, 2> history;     // the last 64 inputs, for the direct head
    int historyIndex = 0;
    std::vector<dsp::Fft::Complex> inputBlocks;    // spectra of past blocks (P of them, ring)
    int newestBlock = 0;
    std::array<float, blockSize * 2> previousBlock {};   // L then R
    std::array<float, blockSize * 2> currentBlock {};
    std::array<std::array<float, blockSize * 2>, 2> tailOut {};   // per kernel
    std::vector<dsp::Fft::Complex> work;          // 128
    int position = 0;                             // within the block

    void computeTails() noexcept;
};

} // namespace encore::spike
