# Pedal Gate "S2": rendered layers (26 Nov 2026; runtime art for U2, 3 Dec 2026)

The S2 is rendered with the G7's pipeline:
- `design/textures/render_pedal_gate.py` renders the body, the treadle (resting and pressed) and the two LEDs (numpy, Pillow, scipy).
- `design/textures/render_pedal_gate_layers.py` renders the print, the treadle frames, the tile treadle and the cast shadow in headless Chrome, from the Pedal component itself (kind `pgate`). So the runtime art is exactly what the approved board draws.

Both share the G7's top-left key light, its die-cast body (160 × 210, corner radius 10, 7 px rounded edge) and its full-width treadle. Decisions: `claude/GATE-PLAN.md` 12, 18, 27 and §12 (3 Dec).

Run:
```
python3 -I render_pedal_gate.py ART
python3 design/tools/dcrender.py <canvas project dir> Pedal.dc.html /tmp/s2.html '{"kind":"pgate"}'
python3 design/tools/dcrender.py <canvas project dir> Pedal.dc.html /tmp/s2_tile.html '{"kind":"pgate","static":true}'
python3 -I render_pedal_gate_layers.py /tmp/s2.html /tmp/s2_tile.html ART
```

**Checked (3 Dec):** the body and both treadle renders are pixel-identical to the canvas assets of 26 Nov. The red LED is identical to the G7's power LED. Body + print + LEDs + frame 2, composed, match Chrome drawing the face.

## Runtime art: `Resources/ui/fx/s2/`
All RGBA PNG at **4x of the face's CSS px** (the G7's rule: 2 device px per drawn px at 1.8, rounded up). Layer order, bottom to top; positions in face px (160 × 210):

| File | Size (CSS) | At | State | Above |
|---|---|---|---|---|
| `pgate_shadow.png` | 224 × 274 | (−32, −32) | always: the pedal's cast shadow on the block stage | the stage |
| `pgate_body.png` | 160 × 210 | (0, 0) | always: dark green coat [38, 78, 56], two chrome LED bezels with dark wells at (68, 17) and (92, 17), r 4.2; soft shadows under the knobs; the dark floor and lip at the treadle | shadow |
| `pgate_print.png` | 160 × 210 | (0, 0) | always: INPUT / DETECT / GUITAR, HARD / MODE / SOFT, ON, OPEN, THRESHOLD, DECAY, the two dot scales (11 dots at r 23.5 over 270°, 0, 5 and 10 larger) with 0 and 10. White Inter caps #E9ECE6 | body |
| `pgate_slide_up.png` / `_down.png` | 9 × 15 | Detect (15, 9), Mode (136, 9) | Detect: up Input, down Guitar · Mode: up Hard, down Soft (the G7's slide renders) | print |
| `pgate_led_red_on.png` / `_off.png` | 46 × 46 | (45, −6), centred on (68, 17) | ON: lit while the block is on | print |
| `pgate_led_amber_on.png` / `_off.png` | 46 × 46 | (69, −6), centred on (92, 17) | OPEN: lit while the gate is open (`GateBlock::isOpen()`) | print |
| `knob_black.png` (shared: `Resources/ui/amp_sprites/`) | 38 × 38 | (29, 65) and (93, 65) | Threshold, Decay. The image never turns; the pointer is drawn live (below) | print |
| `pgate_treadle_strip.png` | 160 × 84 per frame, 21 frames stacked | (0, 128) | the resting treadle with its name stack (wordmark, S2, NOISE GATE) and drop shadow; from release on | everything |
| `pgate_treadle_down_strip.png` | the same | (0, 128) | pressed render and its shorter shadow; while held | everything |
| `pgate_treadle_tile.png` | 160 × 84 | (0, 128) | the chain tile only: flat, **S2 alone at 17 px** (the G7's tile rule, decision 9: the wordmark and NOISE GATE would be 2 px lines at 64 × 84) | everything |

- **The knob pointer** (live): a 1.6 px line from 8.4 to 17.4 px out from the knob's centre, rounded ends, #F2F2EE, **#5AA2FF on an expression pedal** (decision 34). Angle −135° + 27° × value (value 0 … 10).
- **A follower's Threshold knob** (its Threshold comes from the leader): the knob and pointer at 45 % (`theme::fx::s2::dimmedAlpha`). **Proposed.**
- **Off:** every layer but the shadow at brightness 0.55 and saturation 0.7; the LEDs use their `_off` files; the pointers stay white.
- **Treadle frames:** frame k is at **+1.0 − 0.5 k degrees** (k = 0 … 20; frame 2 is flat, frame 20 is −9°). They are Chrome's own render of the board's `perspective(220px) rotateX()` from the hinge at y 131. The timings are the G7's: down 55 ms ease-in, back 160 ms `cubic-bezier(0.3, 1.6, 0.5, 1)` with the overshoot to +1.0° at 78 ms.
- **The chain tile:** the same layers at 0.4 with `pgate_treadle_tile.png`. Static: no hit areas, no tooltips. The tile is one button with its own tooltip.
- **Hit areas, keys, the display above the pedal:** `docs/design/reference/geometry/fx-s2-face.json`.

## First pass (26 Nov), for the record
The first renders were named `gate_body.png`, `gate_treadle.png` and `gate_treadle_down.png` (canvas assets `/_blob/21355448…`, `/_blob/16b503ae…`, `/_blob/f4fa154b…`). They are the same pictures as `pgate_*`. The LEDs were CSS until 3 Dec. The new canvas assets are `/_blob/21046e8d4c7ce85b83ca24e30c074d60` (amber on) and `/_blob/ca84749dbf2748ad4eaa652413326bcc` (amber off); red uses the G7's.
