# Natural phase spike (R1a): research scripts

Research code for `docs/research/natural-phase.md`. It is not part of the app. R1a's C++ prototype became the engine's `dsp/MatchedZ` and `dsp/NaturalCorrector` in R1b; their checks are `Tests/MatchedZTests.cpp`, `Tests/NaturalCorrectorTests.cpp` and `Tests/StudioEqNaturalTests.cpp`.

Python 3 with numpy, scipy and matplotlib. Run the scripts from this folder.

| Script | What it does |
|---|---|
| `model.py` | The Studio EQ's band designs (a port of `FilterDesign.cpp` / `FilterBand.cpp`) and their analog prototypes |
| `verify.py` + `dump.cpp` | Checks `model.py` against the real C++ designs. Build first: `g++ -std=c++20 -O2 -I../../Source dump.cpp ../../Source/engine/dsp/FilterDesign.cpp ../../Source/engine/dsp/FilterBand.cpp -o dump` |
| `mzt.py` | Approach C's matched-Z sections, and the analog/digital ratio worked out root by root |
| `corr.py` | Correction FIR designs: windowed frequency sampling (`design_fir`) and weighted least squares (`design_wls`, the one recommended) |
| `grid.py` | The settings grid and the error measure (20 Hz–20 kHz, where the analog curve is above −40 dB) |
| `baseline.py` | Zero latency against the prototypes, written to `baseline.json` |
| `sweep.py` | Every shape and slope through an approach, at given latencies (ms) and rates |
| `approach_b.py` | Approach B: the bands designed at 2× and 4× the rate, assuming ideal resampling |
| `multi.py` | Random sets of 8 bands |
| `plots.py`, `plot_nyq.py` | The report's charts |

## Commands for the report's numbers

```
python3 baseline.py
python3 sweep.py 3 48000 18 1024                                                              # A (today's bands, windowed FIR)
DFLOOR=-46 WMIN=1e-3 WLS=1 python3 sweep.py 1,3 44100,48000,96000 18 1024                     # A with the WLS FIR
python3 approach_b.py                                                                         # B
DFLOOR=-46 WMIN=1e-3 WLS=1 BASE=mzt python3 sweep.py 0.5,1,2,3 44100,48000,96000 18 1024      # C
DFLOOR=-46 WMIN=1e-3 WLS=1 BASE=mzt python3 sweep.py 1,3 44100,48000 30 1024                  # C at ±30 dB
KMODE=block DFLOOR=-46 WMIN=1e-3 WLS=1 BASE=mzt python3 sweep.py 2,2.5,3 44100,48000,96000,192000 18 1024
AFTER=2 DFLOOR=-46 WMIN=1e-3 WLS=1 BASE=mzt python3 sweep.py 1 44100,48000,96000 18 1024        # C at 1 ms, longer after the peak
python3 plots.py && python3 plot_nyq.py
```
