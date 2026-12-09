# S2 (Pedal Gate) and X4 (Studio Gate): the U2 design package

Made 3–4 Dec 2026 for `claude/PROMPT-DESIGN-FXUNITS.md` (U2), from `claude/PROMPT-GATE-DESIGN.md` and the engines as built (B2, decision 0066, main at 45b1c10). Every decision below is Adrian's unless it is marked **Proposed**. The plan is `claude/GATE-PLAN.md` (decisions 1–42; those of 3 Dec are §12). **Corrected 6 Dec** with the U2 build prompt (`claude/PROMPT-BUILD-U2.md`): keys only after a click, Hysteresis live in every mode, the latency limit, block names, the key menu's inputs (§11). The text below is corrected, and so is the zip of 6 Dec (`fx-gates.zip`): 70 targets, the four Hysteresis targets re-rendered, the four focus targets for switches and keys removed, the face files' keys fixed.

**What every FX Unit shares is in the G7 package and is not repeated here** (`docs/design/reference/fx-g7-README.md`):
- A | B (§9, target `fx-ab`);
- the preset menu, its four dialogs and "(edited)" (§5);
- the knob menu for expression pedals (§6);
- no CPU text when off;
- no tooltips on gear inside a chain tile;
- the undo name pattern;
- the FX UNITS family headers in the Add block menu.

The gates use the same pieces with their own words; this package draws each of them once per gate.

**Boards:** on the modules canvas "Encore — native modules (mockups)", page **"Gates · U2 handover (3 Dec)"**:
- **S2Edit:** the approved `PedalGate` board with every state as a state prop.
- **X4Edit:** the approved `StudioGate` board (look Display) with every state.
- **X4Rack:** the approved `StudioGateRack` board (look Rack) with every state.
- **GateParts:** the approved `GateStates` board brought up to date, with the chain tiles, the Stage stomps, the Add block menu at U2, Linked to ▾ and the display states.

The approved boards themselves weren't edited. They draw the S2 through the shared **Pedal** component, which has three changes:
- the S2's two LEDs are rendered images;
- the tile treadle prints S2 alone;
- a `thr-dim` prop greys a follower's Threshold knob.

So the approved boards show the rendered LEDs now too. The G7 boards render as before.

**What wins:** the engine and the plans. Where a board and the code differed, the board now follows the code:
- the presets: both gates' lists and values in the code's order (the boards had four made-up X4 presets);
- Detect and Key read **Input** / **Guitar** (not "Guitar (clean input)", "Its own input");
- the X4's default is the code's: Threshold −60.0 dB, key filter off, "Preset: —";
- values in the code's formats: "−60.0 dB", "0.50 ms", "1:4.0", "10.0 ms", "120 Hz", "5.0 kHz", "Off";
- look-ahead is an On switch plus a continuous 0.5–5 ms time, not four steps;
- the key filter is continuous (its ends read Off), not a list of steps;
- blocks are named by their type ("Pedal Gate 1", "Cab"), not "Gate 1 · before the amp";
- "Learning frozen · tuner open";
- no CPU text when off;
- the type lines "FX Unit · Pedal Gate · S2" and "FX Unit · Studio Gate · X4".

## What's in the zip (`fx-gates.zip`, laid out as the repo)

| Folder | What |
|---|---|
| `docs/design/reference/target/` | 70 targets (`fx-s2-*`, `fx-x4-display-*`, `fx-x4-rack-*`, `fx-x4-tile-*`, `fx-gate-*`, `fx-add-block-menu-u2`), 1x and @2x PNG |
| `docs/design/reference/geometry/` | one JSON per target (the v3.2 format), plus **`fx-s2-face.json`** and **`fx-x4-rack-face.json`**: every hit area and live element on the two faces (C3) |
| `docs/design/reference/fx-gates-README.md` | this file |
| `Resources/ui/fx/s2/` | the S2's runtime art, 12 files |
| `Resources/ui/fx/x4/` | the X4's runtime art: `x4_face.png`, `x4_tile.png`, `rack_key_up.png`, `rack_key_down.png` |
| `docs/design/textures/` | `render_pedal_gate.py`, `render_pedal_gate_layers.py`, `PEDAL-GATE-LAYERS.md`, `render_rack.py`, `RACK-LAYERS.md` |
| `docs/design/boards/fx/Pedal.dc.html` | the Pedal component the S2's layers are rendered from |
| `Source/ui/theme/EncoreFxTheme.h` | the G7's file plus `theme::fx::gate`, `s2` and `x4` (C4) |
| `docs/design/DESIGN-SYSTEM.md`, `docs/design/SCREENS.md` | the FX Units sections with the gates added |

**The knob and encoder pictures are already in the repo:** `Resources/ui/amp_sprites/knob_black.png` (the S2, at 38 face px) and `knob_silver.png` (the X4, 46 and 54 px). Both are the same files the boards use, checked pixel for pixel.

## 1. Targets (C1)
All are 1440 × 900 in the v3.2 Edit frame unless marked. Each target's JSON note says what it shows.

**S2 (board S2Edit):**

| File | State |
|---|---|
| `fx-s2-on` | On. It is Pedal Gate 1, the leader of the Gate pair (link mark 1). Preset High gain; Threshold on EXP 1 (blue pointer, EXP 1 chip). The display above the pedal. A plays. |
| `fx-s2-off` | Off: face at 0.55 / 0.7, both LEDs unlit, OFF, no CPU text, display at 45 % |
| `fx-s2-pressed` | Treadle held (pressed strip, −9°) |
| `fx-s2-detect-input`, `fx-s2-mode-soft` | The switches' other positions |
| `fx-s2-closed` | The gate closed: OPEN unlit, the open strip ends, gain reduction full |
| `fx-s2-exp-menu` | Right-click on Threshold: the app's knob menu |
| `fx-s2-drag` | Threshold turning, with the readout on the display |
| `fx-s2-focus-knob` | The Threshold knob holding the keys after a click (2 px #4C8DF6). Switches and the treadle are mouse-only, so they have no focus target (§11) |
| `fx-s2-hover-switch` | Mouse over a switch: its hit area 6 % lighter |
| `fx-s2-display-hidden` | Display released |
| `fx-s2-frozen` | The tuner open: "Learning frozen · tuner open" |
| `fx-s2-follower`, `fx-s2-leader-off` | Pedal Gate 2, the follower: the Threshold knob greyed; then its leader off |
| `fx-s2-preset-menu` | The preset menu with the S2's four presets |
| `fx-s2-small` | 1180 × 720: the pedal at 0.82 |
| `fx-s2-long-names` | A long preset name |

**X4, look Display (board X4Edit):** `fx-x4-display-`:
- `on` (a new X4, the code's defaults), `expander`, `ducker`, `smart`, `smart-expander`;
- `key-audio`, `key-block`, `key-missing`, `key-menu`, `key-filter`, `listen`;
- `lookahead`, `lookahead-over`, `stereo-independent`;
- `follower`, `leader-off`, `frozen`;
- `drag-threshold`, `focus-knob` (held after a click), `hover-knob` (`focus-key` is dropped, §11);
- `off`, `preset-menu`, `small`, `long-names`.

**X4, look Rack (board X4Rack):** `fx-x4-rack-`:
- `on`, `expander`, `ducker`, `smart`, `smart-expander`;
- `key-page`, `key-menu`, `transfer-off`, `listen`, `lookahead`, `follower`;
- `focus-encoder`, `focus-threshold` (held after a click), `turn` (`focus-key` is dropped, §11);
- `off`, `small` (the rack at 0.62).

**Parts (board GateParts):**
- the S2's chain tiles: `fx-s2-tile-on`, `-selected`, `-off`, `-leader`, `-leader-off`;
- the X4's: `fx-x4-tile-on`, `-selected`, `-off`, `-linked`;
- `fx-gate-pair`: the Gate pair in the chain;
- `fx-gate-stomps`: the Stage stomps, open, closed and off;
- `fx-add-block-menu-u2`;
- `fx-gate-linked-menu`.

**Disabled looks:**
- A control that doesn't apply now is at 40 % (a rack key or encoder at 55 %, its ring all unlit). Its tooltip says why (§5).
- The X4's Ratio is greyed outside Expander and Smart-Expander.
- Hysteresis is live in every mode (it decides when a ducker lets go, and the Expander's OPEN light); it is greyed only on a follower. The Expander and Ducker targets show it live (§11).
- The look-ahead time is greyed while Look-ahead is off.
- A follower greys everything the leader decides.

**Pressed:** the treadle; the Display button; Look-ahead and Listen while active; the rack's lit keys (the key-down cap); the preset button while its menu is open.

## 2. Runtime art (C2)
- **S2:** `design/textures/PEDAL-GATE-LAYERS.md` has every file, its size, position, state and layer order. RGBA PNG at 4x of the face's px, the G7's rule.
- **X4:** `design/textures/RACK-LAYERS.md`. `x4_face.png` is 864 × 477 at 2x (the rack is drawn at 1.0, so 2 device px per drawn px); `x4_tile.png` is 151 × 84 at 4x; the shared key caps are a 9-slice at 4x. All four are pixel-identical to the canvas assets the approved boards use.
- **Live, not rendered:** the S2's knob pointers; the X4's print, LED rings, key LEDs, readouts, the screen's content, the GR ladder; both displays. That is the guideline's split (`design/RACK-GUIDELINE.md` §4).

## 3. Geometry (C3)
- `fx-s2-face.json`: the layers; both knobs (centre, hit circle, pointer geometry and angle, dot scale, keys); both switches (image, hit area, positions, keys); the LEDs; the treadle (hit area, hinge, plate, press timings); the display above the pedal.
- `fx-x4-rack-face.json`:
  - the top row and the key strip;
  - the screen (history, the seven label cells, soft keys, Transfer inset, dB scale);
  - each encoder: centre, size, its two page functions, its 15 ring dots, its label cell;
  - THRESHOLD with its ring and the GR ladder;
  - the focus rings;
  - the key-cap 9-slice;
  - the tile's LEDs and mini history.
- The Display look is kit layout (mode row, well, knob row): the targets' JSON has every element.

## 4. The block stage and the smallest window
- **S2:** the display (600 × 112) above the pedal, 10 px apart, bottom-aligned. The pedal at 1.8, or min(1.8, (stage content − 122) / 210) to fit: **0.82 at 1180 × 720**. The hit areas scale with it.
- **X4 Display:** a row of keys and fields; the history well (grows; at least 96 px); the knob row.
  - In a narrow stage the row wraps (Look-ahead goes to a second line).
  - At 720 px tall the mode's help line under Stereo is hidden.
- **X4 Rack:** 864 × 477 at 1.0, centred, or scaled to fit: **0.62 at 1180 × 720**.

**The displays draw the engine's feed** (`GateBlock::popDisplayFrame`, one frame every 5 ms: input, key and output peaks, gain reduction, open). They draw 4 s of it on the 30 Hz timer, and only while the display is on screen (`setDisplayActive`).
- The y axis is 0 dB at the top and −90 dB at the bottom, with grid lines at −24 / −48 / −72.
- Input: grey line and 15 % fill. Output: white. The key: blue, only when the key isn't the gate's own input.
- Spans where the gate turns down more than 3 dB are shaded black at 42 %. Gain reduction hangs red from the top.
- The threshold is amber dashed; the close line is amber at 50 %, dotted. The learned floor is blue, dotted (Smart and the S2). The S2 has the amber open strip.
- **Labels:** "Threshold −66 dB · 12 dB above the noise floor" (S2) or "Threshold −66 dB (floor −78 dB + 12)" (X4 Smart); "Closes below −72 dB"; "Noise floor −78 dB · learned"; a follower's "· from Pedal Gate 1".

## 5. Behaviour the build needs from the boards
**Linking** (decisions 2, 9, 22, 40):
- "Linked to ▾" in the inspector lists None, then EARLIER GATES. Later gates are not listed (`Link: that gate isn't before this one` if a show has one anyway).
- A follower shares the leader's detector and Threshold, so it **greys** what that decides:
  - S2: the Threshold knob, at 45 % (**Proposed**), its tooltip "Threshold comes from Pedal Gate 1 while this gate follows it";
  - X4: Threshold, Hysteresis, Detector time, Detector, Key, the key filter and Listen ("The detector is Pedal Gate 1's while this gate follows it");
  - X4: Look-ahead, "While this gate follows Pedal Gate 1 it uses the leader's timing: its own look-ahead is off". The engine ignores a follower's own look-ahead.
- The inspector says Shared: "Detector and Threshold"; Own: "Mode (Hard), Decay" (S2) or "Mode, Range, Attack, Hold, Release" (X4).
- **Link: leader off:** the code's words. An amber chip in the block header and the inspector with "Pedal Gate 1 is off, so this gate uses its own detector with the last shared Threshold." The follower's tile link mark turns amber. Its tooltip is the code's `getLinkInfo()`.

**Keys** (X4; decisions 8, 10, 40):
- The key menu: Input, Guitar · AUDIO INPUTS (the show's inputs as `keyInput` stores them, with the device's channel name in brackets where it differs: "Input 2 (Mic/Inst)") · EARLIER BLOCKS (only blocks before this one, by type, numbered when repeated).
- `getKeyInfo()` lines show as an amber chip on the display and under Key in the inspector:
  - "Key: Input 2 (Mic/Inst) isn't on this computer";
  - "Key: no input picked, so it listens to its own input";
  - "Key: that block isn't before this gate";
  - "Key: no block picked, so it listens to its own input".
- **Listen** is held (pointer down to up). The chip reads "Listening to the key · Guitar"; Edit only.

**Smart** (decision 37): the Smart curve pair **Gate | Expander** shows only in Smart. On the Display look it sits beside the mode keys; on the Rack it is two soft keys on the screen after Transfer; in the inspector it is "Smart curve". With Expander, Ratio is live. THRESH and THRESHOLD turn `smartOffset` ("Threshold (Smart)"), shown as "12.0 dB".

**Learning frozen** (decision 38): while the tuner is open, muted or not (`isLearningFrozen()`), show:
- the display chip "Learning frozen · tuner open" (blue);
- the floor label "· learning frozen";
- the inspector's Noise floor "−78.0 dB · learning frozen", with "The tuner is open, so tuning notes aren't taken for noise."

**Look-ahead over the limit:** the header chip "Look-ahead · 5.0 ms" turns amber when it is over this computer's limit (the default 10 ms keeps any look-ahead normal; the target `fx-x4-display-lookahead-over` was drawn when the default was going to be 5 ms, and its test sets a lower limit) (tooltip: over this computer's limit, Settings › Audio). The status bar's latency turns amber too, as does the pre-show check (MODULES-PLAN §3.5). The limit is built in U2 (§11): "Latency limit for blocks: 5 ms" in Settings › Audio (**Proposed**).

**The Gate pair** (decision 21): "Gate pair (before + after amp)…" in the Add block menu. `ShowSession::addGatePair()` is one undo step, "Add gate pair (Crunch)". With no amp in the patch the item is disabled. Its tooltip "Add an amp first: the pair goes around it" is **Proposed**: the code just refuses.

## 6. Every word (C5)
The code's words where the code has them; otherwise the board's (approved) or **Proposed**.

| Where | Text | Tooltip | Keys |
|---|---|---|---|
| S2 header | ● Pedal Gate · S2 · OFF · Link: leader off | OFF: as the G7's (Proposed) | |
| S2 header | Preset: High gain ▾ · A · B · Display · 0.1% CPU (nothing when off) | Display: Show the gate display (**Proposed**) | |
| S2 presets | Clean / light hiss · Single coils · High gain · Djent tight (the code's) | | |
| S2 display legend | last 4 s · input grey · output white · open amber strip · gain reduction red bar | | |
| S2 display | Threshold −66 dB · 12 dB above the noise floor / · from Pedal Gate 1 · Noise floor −78 dB · learned / · learning frozen · Learning frozen · tuner open | Learning frozen: "Learning freezes while the tuner is open, so tuning notes aren't taken for noise" | |
| S2 readout | Threshold 5.5 · −62 dB, 17 dB above the noise floor · EXP 1 · Decay 3.0 · about 60 ms, follows the note | | |
| S2 face print | INPUT · DETECT · GUITAR · HARD · MODE · SOFT · ON · OPEN · THRESHOLD · DECAY · 0 · 10 · (wordmark) · S2 · NOISE GATE | | |
| S2 knobs | (accessible name) Threshold 4.0, on expression pedal 1 · Decay 3.0 | Drag up or down · double-click resets · after a click ↑ ↓ 0.5, Shift 0.1. Right-click to assign an expression pedal | after a click: ↑ ↓, Shift; Esc or a click elsewhere hands the keys back |
| S2 switches | Detect: Guitar · Mode: Hard | Detect: listen to the input, or to the clean guitar · Mode: Hard mutes, Soft turns the noise down gently | none (mouse; a screen reader's press) |
| S2 treadle | (accessible name) S2 on/off | S2 on/off | none (click or touch; a screen reader's press; the stomp switch) |
| S2 inspector | FX Unit · Pedal Gate · S2 · Preset · Detect (Input / Guitar) · Mode (Hard / Soft) · Linked to (None / Pedal Gate 1) · Followers: LINK 1 Pedal Gate 2, "Follows this gate's detector and Threshold." · Shared · Own · Link · Noise floor "−78.0 dB · learned", "Learns while you aren't playing; kept for this patch." · Stomp switch | Linked to: Share an earlier gate's detector and Threshold | |
| S2 parameters | Threshold 4.0 · −66 dB (EXP 1 / LINK 1 chip) · Decay 3.0 · ~60 ms | | |
| X4 header | ● Studio Gate · X4 · Gate · OFF · Look-ahead · 1.0 ms · Link: leader off · Preset ▾ · Display \| Rack · A · B · 0.2% CPU | Look-ahead chip: adds this much latency; amber only over the limit. Look: Display or Rack; Encore remembers the last one on this computer | |
| X4 presets | Clean / light hiss · Single coils · High gain · Djent tight · Ducking delay · Ducking reverb · Soft cleanup · Ambient swell cleanup (the code's) | | |
| X4 modes | Gate · Expander · Ducker · Smart | Below the threshold it turns down by Range · Quiet parts get quieter by the Ratio, down to Range · Turns down while the key is loud · Adapts by itself, like the Pedal Gate: the threshold follows the noise floor, the release follows the note | |
| X4 Smart curve | Gate · Expander | How Smart turns the noise down: Gate mutes by Range, Expander turns it down by the Ratio | |
| X4 key | Key: Input · Guitar · Input 2 (Mic/Inst) · Overdrive · From Pedal Gate 1 (follower) | What the gate listens to: its own input, the clean guitar, another input of the interface, or a block earlier in the chain | |
| X4 key menu | Input · Guitar · AUDIO INPUTS · EARLIER BLOCKS | Input: Its own input: what reaches this block · Guitar: The clean guitar, before the chain | |
| X4 key filter | HP Off / HP 120 Hz · LP Off / LP 5.0 kHz (the code's formats) | Key high-pass: what the detector hears. Drag up or down, or type; the bottom of the range reads Off (LP: the top) | typing in the field |
| X4 Listen | Listen · Listening to the key · Guitar | Hold to hear what the detector hears (Edit only, not saved) | |
| X4 Look-ahead | Look-ahead · 1.0 ms | Opens just before the attack; adds this much latency · Look-ahead time, 0.5 to 5 ms: drag up or down, or type · Switch Look-ahead on first | |
| X4 knobs | THRESH · RANGE · RATIO · ATTACK · HOLD · RELEASE · HYST · DET TIME, values in the code's formats | <name> · drag up or down, double-click resets · after a click ↑ ↓, Shift for fine steps. Right-click to assign an expression pedal. HYST: "Hysteresis: how far below the threshold the level must fall before the gate closes (or a ducker lets go)"; greyed: Ratio is used in Expander mode / when the Smart curve is Expander | after a click: ↑ ↓, Shift |
| X4 Detector / Stereo | Peak · RMS · Linked · Independent | Fast: follows every peak · Smoother: follows loudness | |
| X4 display | Threshold −60 dB · Threshold −66 dB (floor −78 dB + 12) · Closes below −66 dB · in → out, −90…0 dB · TRANSFER · GR · 0 dB | Drag the threshold line up or down | after a click on the line: ↑ ↓, Shift |
| X4 rack keys | GATE · EXPANDER · DUCKER · SMART · LOOK-AHEAD · ON · SOURCE ▸ · LISTEN · MAIN · KEY · PEAK · RMS · LINK L/R | ON: On: the gate is processing. Off: bypassed (asleep) · SOURCE ▸: Pick what the gate listens to… · MAIN: The encoders set Range, Ratio, Attack, Hold, Release, Hysteresis · KEY: The encoders set the key high-pass and low-pass, detector time, look-ahead time, detector and stereo · LINK L/R: Stereo: both sides open together (lit) or each side on its own | none (mouse) |
| X4 rack cells | RANGE · RATIO · ATTACK · HOLD · RELEASE · HYST (MAIN) · KEY HP · KEY LP · DET TIME · LOOK-AHEAD (OFF when off) · DETECTOR · STEREO (KEY) · THRESHOLD | <name> · turn to change · push to reset (HYST: the Hysteresis line above) | after a click: ↑ ↓, Shift |
| X4 rack soft keys | Transfer · Smart curve: Gate · Expander | | |
| X4 inspector | FX Unit · Studio Gate · X4 · Preset · Mode · Smart curve · Key · Key filter (HP … · LP …) · Look-ahead (Off / On · 1.0 ms (adds latency) / Off (linked)) · Stereo · Linked to · Shared · Own · Link · Noise floor · Stomp switch | | |
| X4 parameters | Threshold / Threshold (Smart) · Range · Ratio · Attack · Hold · Release · Hysteresis · Detector time (the code's names) | | |
| Chain tiles (accessible names) | Pedal Gate 1, on, linked: leader · Pedal Gate 2, on. Link: leader off · Studio Gate block, X4, rack, on, selected | link mark: Linked: leader / Linked to Pedal Gate 1 / Link: leader off | |
| Stage stomps | PEDAL GATE · STUDIO GATE · ON / OFF · OPEN · Stomp n | | |
| Add block menu | AMP & CAB · Amp (NAM) · Cab (IR) · EQ · Delay · FX UNITS · Dynamics · Pedal Gate S2 · Studio Gate X4 · Gate pair (before + after amp)… · Filter & EQ · Pedal EQ G7 · Plugin ▸ | Pedal Gate: FX Unit · noise gate pedal that adapts to your playing: Threshold and Decay, Detect and Mode switches · Studio Gate: FX Unit · studio gate: Gate, Expander, Ducker or Smart, with key sources, key filter and look-ahead (both **Proposed**) | |
| Gate pair note | Adds two Pedal Gates around the amp, already linked: before the amp Soft, after the amp Hard and listening to the clean guitar. Each stays its own block. Needs an amp in the patch. | | |
| Link messages (the code's) | Link: leader off · Link: that gate isn't in this patch · Link: that block isn't a gate · Link: that gate isn't before this one | | |
| Key messages (the code's) | Key: <input> isn't on this computer · Key: no input picked, so it listens to its own input · Key: that block isn't before this gate · Key: no block picked, so it listens to its own input | | |

**Undo step names** (decision 42; the G7's pattern). The patch is "Crunch":
- Turn Threshold (Crunch · S2) · Turn Decay (Crunch · S2)
- Set Detect to Guitar (Crunch · S2) · Set Mode to Soft (Crunch · S2)
- Set mode to Ducker (Crunch · X4) · Set Smart curve to Expander (Crunch · X4)
- Turn Range (Crunch · X4), and so on for every knob and encoder; dragging the threshold line is "Turn Threshold"
- Set key to Guitar (Crunch · X4) · Set key block to Delay (Crunch · X4)
- Set Look-ahead to On (Crunch · X4) · Set Stereo to Independent (Crunch · X4) · Set Detector to RMS (Crunch · X4)
- Link to Pedal Gate 1 (Crunch · S2) · Unlink (Crunch · S2)
- Add gate pair (Crunch)
- Pick preset “High gain” (Crunch · S2), and the preset, A/B and on/off steps of the G7 README §7

**Not steps** (UNDO-PLAN, FX Units):
- Listen;
- the learned floor;
- changing the Look (Display | Rack), which is per computer;
- the Display button, which is per computer (**Proposed**, as the G7's Curve).

## 7. Motion (C6)
- **The S2's treadle** is the only animation: the G7's frames and timings (55 ms down, 160 ms back with the overshoot), driven by the same `VBlankAttachment` only while it moves.
- **The displays, the X4's rings, the GR meters and ladder, the OPEN LED and the tile's LEDs and mini history** update on the existing 30 Hz timer, repainting only what changed. No tweens: a ring or meter jumps to the value each tick.
- **Everything else repaints on change:** page changes (MAIN / KEY), Transfer, the Smart curve, menus and the Look switch. The rack's page change has no animation.

## 8. Kit pieces and tokens (C4)
In `DESIGN-SYSTEM.md` and `SCREENS.md` (FX Units) and `EncoreFxTheme.h`:
- `Pedal` kind `pgate`.
- The **gate display**: history, lines, GR band, key trace, open strip, dB scale.
- The **transfer curve**.
- The **GR LED ladder**: 8 LEDs, 6 px, at 3, 6, 10, 15, 20, 30, 45 and 60 dB.
- **`RackFace`** (the guideline's grammar) and **`RackTile`** model `x4`.
- The **link mark** chip on chain tiles: 10 px link icon + the link number. Blue (`chipExp`), or amber when the leader is off.
- The **Linked to** inspector field and its menu.
- The **key menu**.
- The **Smart curve pair**.

Colours are in `theme::fx::gate::colour` (the colour roles, decision 32) and `theme::fx::x4::colour` (print, rings, key LEDs).

## 9. Decided on 3 Dec (written into `claude/GATE-PLAN.md` §12)
36. The S2 shows open both ways: the display's amber strip and the OPEN LED (✅ Claude).
37. The Smart curve is a Gate | Expander pair next to the mode keys, only in Smart.
38. "Learning frozen · tuner open".
39. The built values stand: Decay 20–800 ms, offset 0 to +30 dB, a continuous 0.5–5 ms look-ahead, the 4 s history.
40. Blocks are named by type, numbered when repeated.
41. The Add block menu at U2: Noise gate leaves the plain items; FX UNITS › Dynamics has Pedal Gate S2, Studio Gate X4 and Gate pair.
42. The undo names.

## 10. Open (not decided; the build asks or keeps to the Proposed)
- **Proposed tooltips:** OFF, Display, the Add block menu items, the disabled Gate pair.
- **A follower's Threshold knob at 45 %.**
- **Hover on the S2's knobs:** no mark, only the ns-resize cursor (the switches lighten their hit area).
- **The Display button is per computer**, as the G7's Curve.
- **The S2's inspector values add the dB** ("4.0 · −66 dB", "3.0 · ~60 ms"), from the engine's formulas (3 dB per step; 20 × 40^(knob/10) ms). The approved board had them; the parameter's own display is "4.0".
- **The rack's encoder cell lights while it turns** (#2A2B30); the Display look shows no readout for knobs (only for the threshold line).
- **The Gate pair's disabled tooltip** with no amp.
- **Old shows:** a show's old `gate` opens as an X4 through `convertOldGate` (decision 11). The package draws no special state for it.

## 11. Corrections of 6 Dec (the U2 build prompt, `claude/PROMPT-BUILD-U2.md`)
The zip of 6 Dec and the canvas boards carry corrections 1 and 2; corrections 3–5 are build work.
1. **Keys: the G7's rule** (✅ Adrian, 6 Dec). Only the S2's knobs, the X4's knobs and encoders, THRESHOLD and the Display look's threshold line take the keys, **by a click** (`kit::clickFocus`); Esc or a click elsewhere hands them back; never by Tab. The switches, the treadle, the rack keys, the key field, the mode keys and the menus are mouse-only. Removed targets: `fx-s2-focus-switch`, `fx-s2-focus-treadle`, `fx-x4-display-focus-key`, `fx-x4-rack-focus-key`. `fx-s2-face.json` and `fx-x4-rack-face.json` say so too.
2. **Hysteresis is live in every mode** (the engine, `dsp/Detector.h`): in Ducker it decides when the ducking stops; in Expander the OPEN light and what a follower takes. Greyed only on a follower, with the tooltip "Hysteresis: how far below the threshold the level must fall before the gate closes (or a ducker lets go)". The Expander and Ducker targets (Display and Rack) are re-rendered with it live.
3. **The latency limit** (MODULES-PLAN §3.5) doesn't exist yet: U2 builds it for every block, per computer in Settings › Audio, default **10 ms** (✅ Adrian, 9 Dec: Natural phase, Linear Low and the look-ahead stay normal; Linear Medium and up show amber): "Latency limit for blocks: 10 ms", tooltip "Blocks that add more latency than this are shown amber (the Studio Gate's look-ahead, the Studio EQ's Linear phase)".
4. **Block names by type** (decision 40) come from one shared function, in chain order, numbered only when a type repeats; used for the key menu, Linked to, link marks, "· from Pedal Gate 1", the follower texts and the tiles' accessible names.
5. **AUDIO INPUTS** list the show's inputs as `keyInput` stores them, with the device's channel name in brackets where it differs; the show's name is stored, never the device's.
