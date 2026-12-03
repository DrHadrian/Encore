# Natural phase for the Studio EQ: research spike (R1a)

Stage R1a (`claude/PROMPT-BUILD-R1.md`; EQ-PLAN §2.3). This report measures the gap between today's Zero latency and the analog prototypes, tries three approaches to close it, and recommends one.

R1a's prototype was test-only (`Tests/spike/` in PR #32). R1b built approach C into the engine (`dsp/MatchedZ`, `dsp/NaturalCorrector`, the Studio EQ's Natural path; decision 0070) and removed the prototype. `Tools/NaturalPhaseSpike/` keeps the Python scripts behind the charts and tables.

## Summary

- **Approach C closes the gap.** Each band plays as IIR sections whose poles and zeros are exactly the analog prototype's (matched-Z), and one short FIR per stage corrects what is left. That FIR is designed by weighted least squares.
- **At 1 ms of fixed latency, every shape and slope meets the bar** (0.1 dB, 5°, 20 Hz–20 kHz, at 44.1, 48 and 96 kHz), with **one exception**: the 96 dB/oct band pass set near 18 kHz with a high Q is up to **0.22 dB** off. At 3 ms that case meets the bar too.
- **CPU** for the Studio EQ's 8 benchmark bands, stereo, 48 kHz / 64 samples, Windows CI Release:
  - Natural at 1 ms: **0.95 %** average (worst callback 3.2 %), against Zero latency's 0.52 %;
  - each band moving all the time adds about **0.33 %** on top of what it costs in Zero latency.
- **The other approaches miss the bar widely, at any latency we tried:**
  - **A**, today's bands plus a correction FIR, fails on the cuts, notches, band passes, all passes and resonant shelves;
  - **B**, the bands oversampled 2× or 4× (with ideal resampling), also fails.
- **Recommendation:** build C at **1 ms**, with the bar as proposed and one stated exception for the 96 dB/oct band pass. The question card asks Adrian: 1 ms, or 3 ms with no exception at the cost of more CPU while bands move.

## 1. The bar and how it's measured

The bar, as the prompt proposes it:
- **Magnitude** within 0.1 dB of the analog prototype, and **phase** within 5° once the fixed latency is taken off;
- from 20 Hz to 20 kHz, at 44.1 and 48 kHz (96 kHz is reported too);
- for every shape and slope Zero latency offers, with the band anywhere from 20 Hz to 18 kHz, at gains up to ±18 dB (±30 dB reported separately).

**The prototypes** are the analog sections that `dsp/FilterDesign` already matches against:
- the RBJ-form bell and shelves;
- Butterworth shelves of 2/N of the gain per pole pair;
- Butterworth cuts;
- notches, band passes and all passes per pole pair, as `FilterBandDesign::make` builds them.

`Tools/NaturalPhaseSpike/model.py` ports the C++ designs. `verify.py` checks the port against the real C++ code, within 5 × 10⁻⁴ relative over 243 random settings.

**The grid:**
- 36 band frequencies from 20 Hz to 18 kHz;
- gains ±3, ±6, ±12, ±18 dB (and ±24, ±30 dB);
- Q 0.3, 0.707, 1, 2, 4, 10 where Q applies;
- every slope from 6 to 96 dB/oct.

**The error** is |20 log₁₀ |H_d / H_a|| and |∠(H_d / H_a)|, from 20 Hz to 20 kHz, counted only where the analog curve is above **−40 dB**. Deep in a cut's or a notch's stopband, a 0.1 dB difference is neither audible nor meaningful.

## 2. The baseline: Zero latency today

![Zero latency against the prototype, 48 kHz](natural-phase/baseline-48k.png)

| Shape | 44.1 kHz: worst | meets for bands up to | 48 kHz: worst | meets up to | 96 kHz: worst | meets up to |
|---|---|---|---|---|---|---|
| Bell | 2.5 dB, 42° | 250 Hz | 1.9 dB, 36° | 304 Hz | 0.37 dB, 12° | 975 Hz |
| Low / high shelf, tilt | 12 dB, 119° | 206 Hz | 12 dB, 93° | 250 Hz | 9.6 dB, 46° | 448 Hz |
| Low cut | 79 dB, 180° | 206 Hz | 55 dB, 179° | 250 Hz | 8 dB, 40° | 975 Hz |
| High cut | 130 dB, 180° | 24 Hz | 80 dB, 178° | 24 Hz | 9.8 dB, 38° | 53 Hz |
| Notch | 37 dB, 180° | 78 Hz | 34 dB, 180° | 95 Hz | 11 dB, 63° | 369 Hz |
| Band pass | 100 dB, 180° | — | 67 dB, 180° | — | 11 dB, 60° | — |
| All pass | 0 dB, 180° | 36 Hz | 0 dB, 180° | 44 Hz | 0 dB, 125° | 206 Hz |

"Meets for bands up to" is the highest band frequency below which every setting of that shape (every slope, gain and Q) meets the bar everywhere from 20 Hz to 20 kHz. Per slope at 48 kHz:
- shelves at 18–96 dB/oct meet up to 1.7 kHz;
- 6 dB/oct shelves meet up to 975 Hz;
- 12 dB/oct shelves meet only up to 250 Hz, because of Q 10;
- low cuts meet up to 2.6 kHz at 6 dB/oct, falling to 250 Hz at 96;
- high cuts meet only up to 24 Hz at 6 dB/oct, rising to 800 Hz at 96.

**Where it misses:**
- **Phase near Nyquist, for every shape.** A real IIR filter's response must be real at Nyquist, so its phase returns to 0° or 180° there. The prototype's phase doesn't: a bell +9 dB at 8 kHz is 20° off at 20 kHz.
- **The bilinear cuts, notches, band passes and all passes.** Their frequency axis is squeezed towards Nyquist ("cramping"), so their skirts and widths are wrong. At 44.1 and 48 kHz a high cut's stopband is tens of dB too deep above about 15 kHz.
- **Resonant 12 dB/oct shelves.** The matched designs fit DC, the corner and Nyquist, not the resonant peak. At Q 10 the peak is off by up to 12 dB.

**Where it already meets the bar:** bells and shelves set below about 250–300 Hz at 44.1 and 48 kHz, and low cuts at gentle slopes below about 1–2 kHz. In practice it meets the bar only below a few hundred Hz.

From 20 Hz to Nyquist, at three rates:

![Zero latency to Nyquist](natural-phase/baseline-to-nyquist.png)

## 3. The approaches

![Each approach, 48 kHz](natural-phase/approaches-48k.png)

Worst error over every setting at 48 kHz. **Bold** meets the bar.

| Shape | Zero latency | A, 3 ms | B, 2× | B, 4× | C, 1 ms | C, 3 ms |
|---|---|---|---|---|---|---|
| Bell | 1.9 dB / 36° | **0.013 dB / 0.063°** | 0.37 dB / 12° | **0.097 dB / 5°** | **0.0054 dB / 0.042°** | **0.0071 dB / 0.053°** |
| Low shelf | 12 dB / 93° | 0.84 dB / 4.6° | 9.6 dB / 46° | 5.3 dB / 25° | **0.01 dB / 0.082°** | **0.013 dB / 0.11°** |
| High shelf | 12 dB / 93° | 0.84 dB / 4.6° | 9.6 dB / 46° | 5.3 dB / 25° | **0.01 dB / 0.082°** | **0.013 dB / 0.11°** |
| Tilt | 12 dB / 93° | 0.84 dB / 4.6° | 9.6 dB / 46° | 5.3 dB / 25° | **0.01 dB / 0.082°** | **0.013 dB / 0.11°** |
| Low cut | 55 dB / 180° | 26 dB / 2.5° | 8 dB / 40° | 1.8 dB / 9.5° | **0.0056 dB / 0.038°** | **0.0099 dB / 0.057°** |
| High cut | 80 dB / 180° | 76 dB / 27° | 9.8 dB / 38° | 2.2 dB / 8.9° | **0.0066 dB / 0.026°** | **0.0083 dB / 0.035°** |
| Notch | 34 dB / 180° | 5.1 dB / 19° | 11 dB / 63° | 2.9 dB / 15° | **0.017 dB / 0.25°** | **0.014 dB / 0.07°** |
| Band pass | 67 dB / 180° | 48 dB / 13° | 11 dB / 60° | 2.5 dB / 14° | 0.22 dB / 1° | **0.026 dB / 0.69°** |
| All pass | 0 dB / 180° | 22 dB / 170° | 0 dB / 130° | 0 dB / 30° | **0.0091 dB / 0.054°** | **0.01 dB / 0.066°** |

### A. Today's bands plus a short correction FIR

The bands play as they do today. One FIR per stage plays R = analog / digital, delayed by D.

- **Result:** it meets the bar for bells and gentle shelves already at 1 ms. It fails at every latency up to 3 ms for:
  - the cuts, notches, band passes and all passes (bilinear);
  - resonant 12 dB/oct shelves.
- **Why:** a correction FIR of length 2D can only fix what is smooth in frequency, on a scale of about fs / 2D.
  - The bilinear designs differ from the prototype by a *frequency warp*. Near a sharp feature (a steep skirt, a narrow notch, an all pass's phase turn), a warp makes R sharp.
  - Near Nyquist, R goes to infinity where the bilinear cuts put their zeros.
  - The matched shelves miss a high-Q peak by a narrow, tall amount.
- The FIR design method doesn't matter much: the windowed frequency-sampling FIR (above) and the weighted-least-squares FIR used in C both fail. The base IIR is what decides it.
- **Latency:** D. **CPU:** as C's. **Verdict:** doesn't meet the bar.

### B. Oversampled IIR

The same band designs run at 2× or 4× the rate, so the cramping moves above the audio band. Resampling filters with a small fixed latency would bring the signal back down.

- **Result:** it fails even with *ideal* resampling, which the table assumes. At 4×:
  - bells just meet the bar (0.097 dB / 5.0°);
  - everything else misses: shelves 5.3 dB / 25° at Q 10, cuts 2.2 dB / 9.5°, notches and band passes 2.9 dB / 15°, all passes 30°.
  - The bilinear designs still warp, only less, and the matched shelves still miss resonant peaks.
- **Latency:** the resamplers alone. Linear-phase half-band filters flat to 0.1 dB up to 20 kHz at 44.1 kHz (a transition from 20 to 24 kHz at 88.2 kHz) need about 80 taps per stage: about 0.9 ms up and down at 2×, and a little more at 4×.
- **CPU:** the IIR runs 2 to 4 times as often: 8 bands, stereo, about 1–1.9 % before the resamplers, against Zero latency's 0.45 %.
- **Verdict:** doesn't meet the bar, costs more, and corrects nothing a short FIR wouldn't do better.

### C. Matched-Z bands plus a WLS correction FIR (recommended)

Approach A's idea, with a base IIR whose error *is* smooth. Three parts:

1. **Matched-Z bands** (the matched pole-zero method; Franklin, Powell and Workman):
   - Each analog section's poles and zeros are mapped by z = e^{sT}.
   - A root whose image would be above Nyquist is held at 0.9π with its damping kept, as the matched sections already do for their poles (`FilterDesign.cpp`).
   - One gain is matched to the prototype where the section is largest: DC, its frequency, or near Nyquist.
   - Resonances, notches, all-pass turns and skirts land exactly where the analog ones are. What's left is smooth and needs no warping.
   - The sections play on the same TPT state-variable filters (`SvfCoefficients::fromDesign` takes any stable section), so they glide every 16 samples as today.
2. **R, root by root.** analog / digital is a product of one term per root, (jω − r) / (1 − e^{r′}e^{−jω}), where r is the analog root and r′ its mapped image. Each term is smooth everywhere: where the two meet (a notch's zeros, a cut's zeros at DC) its limit is 1.
   - Dividing the two responses directly is ill-conditioned near zeros. That broke the first tries, and the root form avoids it.
   - R is exact to 3 × 10⁻¹⁰ (C++ test).
   - Each band's R is kept on the bins until the band changes, so a design multiplies only the moving bands again.
3. **The correction FIR, by weighted least squares.** 2K + 1 taps, centred on the latency D (K = min(D, 144) samples), fitted to R·e^{−jωD} on M bins (512 at 1 ms, 44.1/48 kHz):
   - weight 1 where the analog curve is above −46 dB and below 20 kHz, 10⁻³ elsewhere;
   - in those don't-care regions, R's size is capped at +18 dB, so a huge R in a stopband can't pull the fit;
   - the normal equations are Toeplitz, solved by Levinson's recursion in double (Golub and Van Loan, algorithm 4.7.2): about 4K² operations;
   - one inverse FFT gives both the weights' autocorrelation and the right-hand side (packed as real and imaginary parts).
   - A windowed frequency-sampling design (Kaiser) was tried first. It met the bar for single bands at 3 ms but missed on sets of bands (up to 0.4 dB): R's wild stopbands leak through the window. WLS ignores them.
   - **Playing it:** the first 64 taps directly, the rest by uniformly partitioned overlap-save in blocks of 64 (Gardner, 1995), with both channels packed in one complex FFT. This adds **no latency beyond D**, for any callback size. A new kernel crossfades over 64 samples.

**Accuracy against the latency** (every shape and slope; dotted: without the 96 dB/oct band pass):

![C against the latency](natural-phase/c-latency.png)

| Latency | 44.1 kHz | 48 kHz | 96 kHz | Misses |
|---|---|---|---|---|
| 0.5 ms | 0.80 dB / 12.6° | 0.11 dB / 3.3° | 0.011 dB / 0.09° | 44.1 kHz: 33 shape/slope pairs (shelves, others); 48 kHz: BP 96 |
| **1 ms** | **0.20 dB / 2.5°** | **0.22 dB / 1.0°** | **0.005 dB / 0.05°** | **only BP 96 dB/oct, near 18 kHz, Q 10** |
| 2 ms | 0.18 dB / 1.3° | 0.10 dB / 0.6° | 0.003 dB / 0.02° | only BP 96 |
| 3 ms | 0.096 dB / 0.7° | 0.026 dB / 0.7° | 0.002 dB / 0.01° | none |

At 1 ms, without the 96 dB/oct band pass, the worst is 0.07 dB / 2.5°.

**Also checked:**
- ±30 dB: the same worst cases as ±18 dB, because the band pass, which has no gain, is the limit.
- 192 kHz: at 2–3 ms, 0.001 dB / 0.01°.
- **Sets of 8 random bands**, random shapes, slopes, gains up to ±18 dB, Q 0.3–10, 120 sets per rate. At 1 ms: 0.022 dB / 0.14° (44.1 kHz) and 0.008 dB / 0.034° (48 kHz). At 3 ms: 0.004 dB / 0.019° and 0.010 dB / 0.047°.
- **Played, not just designed** (C++, R1a's `NaturalPhaseSpikeTests`): an impulse through the matched-Z IIR and the corrector, in odd chunks of 37 samples, against the prototype for the benchmark's 8 bands: **0.001 dB / 0.01°**, the same as designed.

An example where the difference shows:

![High shelf and bell](natural-phase/example-shelf-bell.png)

### C's CPU (48 kHz / 64 samples, stereo, the benchmark's 8 bands)

| Case | Windows CI Release: average · worst callback | Linux dev box (noisy) |
|---|---|---|
| Zero latency (matched IIR) | 0.52 % · 2.4 % | 0.45 % |
| **Natural 1 ms**, static | **0.95 % · 3.2 %** | 0.76 % |
| Natural 3 ms, static | 0.98 % · 3.0 % | 0.81 % |
| Zero latency, 2 bands moving | 0.71 % · 2.8 % | 0.57 % |
| **Natural 1 ms, 2 bands moving** | **1.80 % · 7.2 %** | 1.42 % |
| Natural 3 ms, 2 bands moving | 3.64 % · 12.2 % | 3.2 % |
| One whole design, all 8 bands at once | 1 ms: 0.039 ms · 3 ms: 0.205 ms | 0.036 / 0.20 ms |

"Moving" means a gain that follows a 2 Hz sine, redesigned every 16 samples (the IIR glide) with a new correction every frame. A design is spread over 8 blocks of 64 (10.7 ms at 48 kHz, about 94 corrections a second), with a fixed work budget per block, so no callback takes the whole design.

At 3 ms the design is about 7× the work (Levinson grows as K²), so moving bands cost too much at the same frame rate. That is another reason for 1 ms.

### How C handles the rest

- **Moving bands** (expression, scenes, Gain scale, dynamic bands):
  - the IIR moves every 16 samples, exactly as Zero latency;
  - the correction follows frame by frame, one frame behind, crossfaded;
  - the correction is small and smooth, so the lag doesn't show. A bell +9 dB, Q 2, swept 200 Hz → 4 kHz → 200 Hz in 2 s over a 440 Hz tone leaves **−145 dBFS** of energy above 6 kHz (Zero latency: −158 dBFS). There is no zipper noise.
- **Dynamic bands:** as moving bands. Each one adds its IIR glide (as in Zero latency) plus its share of the frame's redesign.
- **Spectral bands:**
  - **Sub-bands** are 16 narrow dynamic bells, so they are 16 more bands in the correction, each cached and redesigned only while it moves. That is the heaviest case: R1b must measure it and may need a slower frame rate for sub-bands.
  - **FFT spectral** stays a linear-phase stage after the bands, as in Zero latency, and adds its own latency (576 samples at Medium).
- **Placement:**
  - The IIR places bands as Zero latency does.
  - The correction is one 2 × 2 matrix per bin, C = (Π analog)(Π digital)⁻¹ taken in slot order across the L/R and M/S bands. This is exact, not an approximation of commuting stages, and it plays as four FIRs at the **same** latency.
  - Stereo, Left and Right bands alone need two FIRs; mono needs one.
  - Cost: up to twice the correction's convolution and design. **No extra latency**, unlike Linear phase, whose stages add up.
- **Rates:**
  - the latency is the same time at every rate (1 ms: 44 / 48 / 96 / 192 samples);
  - K is capped at 144 taps, so the cost doesn't grow with the rate beyond the bins.
- **New shared code:**
  - matched-Z sections and their R (about 300 lines);
  - the corrector: WLS design in steps, Levinson, and zero-latency partitioned convolution with a crossfade (about 450 lines);
  - it reuses `dsp::Fft`, `FilterBand` and B5's path switching.
- **Risks:**
  1. **CPU with many moving bands.** Sub-bands, or several dynamic bands, multiply the per-band R work. Bounded by the per-block budget, which makes frames longer, never callbacks heavier.
  2. **Levinson's conditioning.** Bounded by the 10⁻³ weight. Double precision is fine at these sizes, but R1b should test it with every band at its extremes.
  3. **The matched-Z IIR on its own is wrong near Nyquist** (that is the correction's job). The IIR's internal gain can differ from the prototype's by a few dB at high frequencies before the correction. The filters run in double, so this costs no headroom.
  4. **One kernel lag** behind fast moves. Measured above: inaudible.

## 4. Recommendation

**Build approach C (matched-Z bands plus a WLS correction FIR) at a fixed latency of 1 ms.**

**Proposed final bar:**
- magnitude within 0.1 dB and phase within 5°, from 20 Hz to 20 kHz, wherever the analog curve is above −40 dB;
- at 44.1, 48, 88.2, 96, 176.4 and 192 kHz;
- for every shape and slope, band from 20 Hz to 18 kHz, gain up to ±30 dB;
- **except the 96 dB/oct band pass, which is within 0.25 dB / 5°**;
- plus sets of 8 bands within the same bar.

**Latency:**
- 1 ms at every rate, whatever the bands do;
- plus the FFT spectral stage's latency when an FFT spectral band is in use (as in Zero latency).

**CPU target:**
- 8 bands, stereo ≤ 1.5 %, as proposed: 0.95 % measured;
- each moving band ≤ its Zero-latency cost + 0.4 % (0.33 % measured at about 94 corrections a second; halving the frame rate halves it, if the rig test allows).

**The alternative:** 3 ms with no exception. That costs 2 ms more latency and about 7× the design work while bands move.

## Decision (3 Dec 2026)

Adrian left the choice to Claude: "whatever is technically best, but more importantly best as a guitarist without losing the precision of the EQ". **Chosen: approach C at 1 ms** (✅ Claude). The reasons:

- **Latency is what a player feels.** 1 ms instead of 3 ms is 2 ms less between pick and ear, about 70 cm of distance from the amp, on top of the interface's own buffer. At 1 ms, Natural phase is close enough to Zero latency to leave on while playing.
- **No precision is lost where a guitar lives.** In the guitar's range the error is about 0.01 dB and 0.1°, the same at 1 and 3 ms. The only setting that misses the bar at 1 ms is a 96 dB/oct band pass set near 18 kHz with Q 10, by 0.22 dB, deep in its skirt: not a setting a guitar rig uses, and not audible.
- **Moving bands stay cheap.** Expression sweeps and dynamic bands are how guitarists use an EQ live. Two moving bands cost 1.80 % at 1 ms against 3.64 % at 3 ms.

**A refinement for R1b to try:** an FIR with D taps before its peak and 2D after (longer after the peak, which doesn't add latency). In the Python model this brings 48 kHz to zero exceptions, and leaves 44.1 kHz with one 0.11 dB miss (72 dB/oct band pass near 18 kHz). It costs about 1.5× the taps. R1b takes it if the benchmark stays within target.

## 5. What R1b would build, step by step

1. **`dsp/MatchedZ`**: the analog prototypes as sections (shared with the tests' reference), the matched-Z designs, and R root by root, with per-bin evaluation from a precomputed unit circle. Tests: R × digital = analog, and stability at every setting.
2. **`dsp/NaturalCorrector`, design:**
   - WLS on the bins, Levinson in double;
   - in steps with a fixed work budget per block of 64;
   - per-band caching of R and |analog|².
   - Tests: the bar at 44.1, 48 and 96 kHz (single bands, ±30 dB, sets of 8), and Levinson at the extremes.
3. **`dsp/NaturalCorrector`, play:**
   - the 64-tap direct head and partitioned overlap-save (blocks of 64, stereo packed);
   - a crossfade between kernels;
   - mono, two channels, and the 2 × 2 matrix for L/R + M/S.
   - Tests: an impulse in odd chunks, the matrix against slot-order algebra, and no allocation.
4. **`StudioEqBlock`, phase Natural:**
   - the IIR bands get matched-Z designs (gliding as today);
   - the corrector after them;
   - the latency reported (1 ms, fixed) and followed by split paths (0066);
   - switching modes with B5's quick dip (0069).
5. **Moving parts:** Gain scale, dynamic bands, and Sub-bands spectral (bands in the corrector, budgeted); FFT spectral as a stage after it.
6. **When CPU is tight:** a step "Natural phase as Zero latency" before "Quality to Live", only when it changes something (0068).
7. **Proof:**
   - the bar as automated tests, the fixed latency under every setting, zipper noise, dynamic and spectral bands, placement, the soak;
   - the benchmark line against the target;
   - renders comparing Natural, Zero latency and Linear phase on a pluck and a sweep (a high shelf at 8 kHz and a bell at 12 kHz);
   - decision 0070, the dsp README, EQ-PLAN §2.3.

## References

- M. Vicanek, *Matched Second Order Digital Filters*, 2016. The matched bells and shelves Zero latency plays (decision 0062).
- G. F. Franklin, J. D. Powell, M. L. Workman, *Digital Control of Dynamic Systems*, 3rd ed., Addison-Wesley, 1998. The matched pole-zero (matched-Z) method.
- L. B. Jackson, "A correction to impulse invariance", *IEEE Signal Processing Letters* 7(10), 2000. Why mapping roots alone leaves an error near Nyquist, and its size.
- S. J. Orfanidis, "Digital parametric equalizer design with prescribed Nyquist-frequency gain", *J. Audio Eng. Soc.* 45(6), 1997. The decramping idea, magnitude only.
- D. P. Berners and J. S. Abel, "Discrete-time shelf filter design for analog modeling", AES 115th Convention, 2003. Analog-matched shelves.
- G. H. Golub and C. F. Van Loan, *Matrix Computations*, 3rd ed., 1996, §4.7. Levinson's recursion for symmetric Toeplitz systems.
- W. G. Gardner, "Efficient convolution without input-output delay", *J. Audio Eng. Soc.* 43(3), 1995. The direct head with a partitioned tail.
- J. F. Kaiser, "Nonrecursive digital filter design using the I₀-sinh window function", *Proc. IEEE ISCAS*, 1974. The window of the first, windowed, try.

All code is our own, written from the maths above. FabFilter's method isn't published, and nothing here is taken from it.
