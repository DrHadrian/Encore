// Encore — live guitar rig host
// Copyright (C) 2026 the Encore contributors. Licensed under the GNU AGPLv3 (see LICENSE.md).

#pragma once

#include "engine/dsp/FilterBand.h"

#include <array>
#include <complex>

namespace encore::dsp
{

/** The analog prototypes of the Studio EQ's bands, and their matched-Z
    images: the base of Natural phase (R1, decision 0070;
    docs/research/natural-phase.md).

    **Analog prototypes.** The same sections dsp::FilterBandDesign::make
    builds, as analog transfer functions normalised to the band's frequency:
    the RBJ-form bell and shelves, Butterworth shelves of 2/N of the gain per
    pole pair (plus a first-order one), Butterworth cuts, notches, band passes
    and all passes per pole pair. They are "the analog curve" Zero latency
    is matched to in magnitude and Natural phase follows in magnitude and
    phase.

    **Matched-Z images** (the matched pole-zero method; Franklin, Powell and
    Workman, Digital Control of Dynamic Systems): each section's poles and
    zeros mapped by z = e^(sT); a root whose image would be above Nyquist is
    held at 0.9 pi with its damping kept (as the matched sections hold their
    poles); one gain matched to the prototype where the section is largest
    (DC, its frequency or a quarter of the rate, near Nyquist). Resonances,
    notches, all-pass turns and skirts land exactly where the analog ones
    are, so what is left (analog over digital, R) is smooth: a short FIR
    corrects it (NaturalCorrector). The sections play on the TPT
    state-variable filters (FilterBand), gliding as any design does.

    **R, root by root.** analog / digital = product over roots of
    (jw - r) / (1 - e^(r') z^-1): smooth everywhere, its limit 1 where the two
    meet (a notch's zeros, a cut's zeros at DC). Dividing the responses
    instead is ill-conditioned near zeros.

    Plain maths: no allocation, any thread.
*/
using Complex = std::complex<double>;

/** One analog section, normalised to the band's frequency:
    (n0 s^2 + n1 s + n2) / (d0 s^2 + d1 s + d2). */
struct AnalogSection
{
    std::array<double, 3> num { 0.0, 0.0, 1.0 }, den { 0.0, 0.0, 1.0 };

    /** H(j ratio), ratio = f / fc. */
    Complex at (double ratio) const noexcept;
};

/** A band's analog prototype. */
struct AnalogBand
{
    std::array<AnalogSection, FilterBandDesign::maxSections> sections {};
    int numSections = 0;
    double fc = 1000.0;   // Hz (clamped below Nyquist, as the digital design)

    static AnalogBand make (const FilterSettings& settings, double sampleRate) noexcept;

    /** The response at a frequency in Hz. */
    Complex at (double frequency) const noexcept;
};

/** A band as matched-Z sections, with what R needs. */
struct MatchedZBand
{
    struct Roots
    {
        std::array<Complex, 2> analog {};   // radians per sample
        std::array<Complex, 2> image {};    // the digital root, e^(mapped)
        int count = 0;
    };

    struct Section
    {
        Roots poles, zeros;
        Complex ratioScale { 1.0, 0.0 };    // makes ratioAt exactly analog / digital
    };

    FilterBandDesign design;                // what the IIR plays
    AnalogBand analog;
    std::array<Section, FilterBandDesign::maxSections> sections {};
    int numSections = 0;

    static MatchedZBand make (const FilterSettings& settings, double sampleRate) noexcept;

    /** analog / digital at w (radians per sample), given z1 = e^(-jw). */
    Complex ratioAt (double w, Complex z1) const noexcept;
    Complex ratioAt (double w) const noexcept { return ratioAt (w, std::polar (1.0, -w)); }

    /** The digital response (what the sections play). */
    Complex digitalAt (double w) const noexcept { return digitalAt (std::polar (1.0, -w)); }
    Complex digitalAt (Complex z1) const noexcept;   // z1 = e^-jw
};

} // namespace encore::dsp
