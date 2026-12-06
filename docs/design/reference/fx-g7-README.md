# G7 (Pedal EQ): the U1 design package

Made 3 Dec 2026 for `claude/PROMPT-DESIGN-FXUNITS.md` (U1), from `claude/PROMPT-EQ-DESIGN.md` A1 and the engine as built (B1, decision 0065, main at 45b1c10). **Revised the same day** after the modules chat's audit: user presets, the preset field in the show, Remove capture in the show, the expression menu, the off state, more interaction states. Every decision below is Adrian's unless marked **Proposed**. The plan is `claude/EQ-PLAN.md` §3 (decisions of 3 Dec: §3.1d).

**Boards:** the modules canvas "Encore — native modules (mockups)", page **"G7 · U1 handover (3 Dec)"**:
- **G7Edit** is the approved `PedalEq` board with every state as a state prop.
- **G7Parts** has the chain tiles, the Stage stomp, the Add block menu and A / B.

The shared **Pedal** component (kind `geq`) has four changes:
- the HOT LED;
- the LEDs as rendered images;
- a `pressed` prop;
- the tile-only treadle print (and no tooltip in a static face).

**The approved `PedalEq` board itself wasn't edited, but it draws through the shared Pedal component, so it now shows the HOT LED's bezel (unlit) and the rendered LEDs too.** The S2 and every other board render as before.

**What wins:** the engine and the plans. Where the board and the code differed, the board now follows the code:
- "Live", not "Live (2×)";
- "Pad -6 dB";
- the type line "FX Unit · Pedal EQ · G7";
- no CPU text when the block is off.

## What's in the zip (`fx-g7.zip`, laid out as the repo)

| Folder | What |
|---|---|
| `docs/design/reference/target/` | 46 targets, 1x and @2x PNG |
| `docs/design/reference/geometry/` | one JSON per target (the v3.2 format: CSS px at 1x, relative to the picture), plus **`fx-g7-face.json`**: every hit area and live element on the face (C3) |
| `docs/design/reference/fx-g7-README.md` | this file |
| `Resources/ui/fx/g7/` | the runtime art (C2), 16 files |
| `docs/design/textures/` | `render_pedal_geq.py`, `render_pedal_geq_layers.py`, `PEDAL-EQ-LAYERS.md` |
| `docs/design/tools/dcrender.py` | the board renderer the layers script needs |
| `docs/design/boards/fx/Pedal.dc.html` | the Pedal component the layers are rendered from |
| `Source/ui/theme/EncoreFxTheme.h` | new: the FX Units' tokens (C4). `EncoreTheme.h` gets a one-line pointer, as for `EncoreAmpTheme.h` |
| `docs/design/DESIGN-SYSTEM.md`, `docs/design/SCREENS.md` | main's files with a new **FX Units** section at the end (kit pieces, screen) |

## 1. Targets (C1)

All are 1440 × 900 in the v3.2 Edit frame unless marked. Board G7Edit, with the state named.

| File | State |
|---|---|
| `fx-g7-on` | On, curve shown, DSP only, preset Mid push, 800 Hz on EXP 2 (blue cap line, blue point, EXP 2 chip). Capture level greyed (no capture). A plays. |
| `fx-g7-off` | Off (asleep): face at brightness 0.55 / saturation 0.7, LEDs unlit, header dot grey + OFF chip, **no CPU text** (as `BlockPanel` and the inspector today), curve at 45 %, tile with OFF chip |
| `fx-g7-pressed` | Treadle held: pressed strip, last frame (−9°) |
| `fx-g7-extremes` | 100 Hz at +15 (top of travel), 6.4 kHz at −15 (bottom); Classic Q narrows; preset "(edited)" |
| `fx-g7-q-wide` | Q on Wide (nub down): constant Q 1.07, wider bells on the curve |
| `fx-g7-input-pad`, `fx-g7-input-boost` | Input Pad (nub down) / Boost (nub up); the curve moves −6 / +6 dB |
| `fx-g7-curve-hidden` | The Curve button released: the pedal alone |
| `fx-g7-hot` | HOT: amber LED on the face lit, HOT chip next to Level in the inspector |
| `fx-g7-capture-loaded` | A capture: header names it; Character = `getLoadedFileInfo()`; Capture level enabled (Level-matched); Real pedal clipping On; the Remove button |
| `fx-g7-capture-missing` | The show's capture isn't on this computer: amber NOT HERE chip, amber Character text |
| `fx-g7-drag` | 800 Hz being dragged: column 6 % lighter, readout "800 Hz · +7.5 dB · EXP 2" on the curve |
| `fx-g7-preset-menu` | The preset menu: FACTORY (six, the picked one ticked), YOUR PRESETS, Save as new preset… |
| `fx-g7-preset-menu-none` | Before any user preset: "No presets saved yet" (disabled) |
| `fx-g7-preset-menu-edited` | A factory preset, edited: Save as new preset… (highlighted), Back to “Mid push” |
| `fx-g7-preset-menu-user` | A user preset, edited: Save changes to “My lead”, Save as new preset…, Back to “My lead”, Rename “My lead”…, Delete “My lead”… |
| `fx-g7-preset-menu-show` | A preset only in this show: IN THIS SHOW section, Keep “Tour clean” on this computer |
| `fx-g7-save-preset` | Save preset dialog (name field focused, prefilled “Mid push 2”) |
| `fx-g7-replace-preset` | Saving under an existing name: Replace “My lead”? |
| `fx-g7-rename-preset`, `fx-g7-rename-taken` | Rename preset dialog; a name that exists: amber error, Rename disabled |
| `fx-g7-delete-preset` | Delete “My lead” from this computer? |
| `fx-g7-exp-menu-fader`, `fx-g7-exp-menu-point` | Right-click on the 800 Hz fader / curve point: the app's expression menu |
| `fx-g7-b`, `fx-g7-ab-menu` | B plays; right-click on A or B: Copy A to B / Copy B to A |
| `fx-g7-focus-fader`, `fx-g7-focus-point` | A fader or curve point selected by a click: 2 px #4C8DF6 ring (fader column; 3 px outside a curve point) |
| `fx-g7-focus-remove` | Keyboard focus on Remove |

(`fx-g7-focus-treadle`, `-focus-q` and `-focus-input` were dropped after the U1 audit, Adrian 5 Dec: the treadle and the switches never take the keys.)
| `fx-g7-hover-fader`, `fx-g7-hover-point` | Mouse over a fader (column 6 % lighter) / a curve point (dot white) |
| `fx-g7-hover-q`, `fx-g7-hover-input`, `fx-g7-hover-remove` | Mouse over a switch (its hit area 6 % lighter) / Remove (the kit's hover) |
| `fx-g7-small` | 1180 × 720, the smallest Edit window: the pedal scales to fit (0.96), see §4 |
| `fx-g7-long-names` | A long capture name: one line with an ellipsis in the header and the inspector, the full text in the tooltip |
| `fx-g7-tile-on`, `-tile-selected`, `-tile-off` | Board G7Parts: chain tile 64 × 84 (crop 80 × 100 with the outline) |
| `fx-g7-stomp-on`, `-stomp-off` | Board G7Parts: Stage stomp widget with the mini curve (crop 128 × 188) |
| `fx-add-block-menu` | Board G7Parts: the Add block menu at U1 (shared by every FX Unit) |
| `fx-ab` | Board G7Parts: A / B in every state: default, B plays, hover, keyboard focus, the copy menu (shared by every FX Unit) |

**Disabled:** Capture level is greyed in `fx-g7-on` (DSP only): label #6E6E75, field at 45 %. "No presets saved yet" and Rename with a taken name are the other disabled looks.

**Pressed:** the treadle (`fx-g7-pressed`), A / B (the playing one) and the Preset button while its menu is open are the pressed looks. Buttons and menus use the kit's own.

## 2. Runtime art (C2): `Resources/ui/fx/g7/`

All are RGBA PNG at **4x of the face's CSS px**. The rule is the amp parts': 2 device px per drawn px at the size the block stage draws them. The G7 is drawn at 1.8, so 3.6x is needed, rounded up to 4x. The amp parts are WebP; these are PNG because every layer has alpha.

Layer order, bottom to top, with positions in face px (160 × 210):

| File | Size (CSS) | At | State | Above |
|---|---|---|---|---|
| `geq_shadow.png` | 224 × 274 | (−32, −32) | always (the pedal's cast shadow on the block stage) | the stage |
| `geq_body.png` | 160 × 210 | (0, 0) | always | shadow |
| `geq_print.png` | 160 × 210 | (0, 0) | always (all face print, Inter caps #1B1C1F) | body |
| `geq_slide_up / _mid / _down.png` | 9 × 15 | Q (15, 9), Input (136, 9) | Q: up Classic, down Wide · Input: up Boost, mid Normal, down Pad | print |
| `geq_cap_white / _amber / _blue.png` | 19 × 16 | (x − 9.5, y − 8), see `fx-g7-face.json` | white = band, amber = Level, blue = on an expression pedal | print |
| `geq_led_red_on / _off.png` | 46 × 46 | (57, −6), centred on (80, 17) | power: on / off | caps |
| `geq_led_amber_on / _off.png` | 36 × 36 | (86, −4), centred on (104, 14) | HOT: lit / unlit | caps |
| `geq_treadle_strip.png` | 160 × 84 per frame, 21 frames stacked | (0, 128) | resting render; from release on | everything |
| `geq_treadle_down_strip.png` | the same | (0, 128) | pressed render; while held | everything |
| `geq_treadle_tile.png` | 160 × 84 | (0, 128) | the chain tile only: flat, G7 alone at 17 px | everything |

- **Off:** every layer but the shadow drawn at brightness 0.55, saturation 0.7 (`theme::fx::colour::offBrightness / offSaturation`); the LEDs use their `_off` files.
- **The chain tile:** the same layers scaled to 0.4 (the shadow too, as on the board), with `geq_treadle_tile.png` for the treadle. **JUCE draws no tooltip on gear inside a tile:** the tile is one button with its own tooltip and accessible name; the HOT LED's tooltip exists only in the block stage.
- **Knobs:** none on the G7.
- **Treadle frames:** frame k is at **+1.0 − 0.5 k degrees** (k = 0…20: frame 2 is flat, frame 20 is −9°). They are Chrome's own render of the board's `perspective(220px) rotateX()` from the hinge at y 131, with the treadle's print and drop shadow, so they match the mockup exactly.

How they're made: `render_pedal_geq.py` (body, treadle renders, caps, switches, LEDs), then `render_pedal_geq_layers.py` (print, frames, tile treadle, shadow) in headless Chrome from the Pedal component. Checked: the script reproduces the canvas's own G7 parts bit for bit, except the body where the new HOT bezel sits. The layers composed (body + print + frame 2) match Chrome drawing the board within 19/255, only in the last 7 px of the treadle's shadow.

## 3. Geometry (C3)

`fx-g7-face.json` has:
- the 8 faders: centre x, travel (+15 dB at y 52.44, 0 at 85, −15 at 117.56), slot, hit column 14.4 × 86, cap placement, labels;
- both switches with hit areas and click and key behaviour;
- both LEDs: centre, lens and bezel radius, image placement;
- the treadle: hit area, hinge line y 131, plate, rubber pad, frames, the press timing;
- the layer list;
- the curve: well 600 × 104, the x and y mapping, points, grid, readout.

## 4. Block stage, curve and smallest window

- **Layout:** the curve's well (600 × 104) above the pedal with a 12 px gap, both centred, bottom-aligned in the block stage (padding 6 12 14). The pedal is drawn at 1.8 (288 × 378).
- **Scale to fit** (the amp's rule of 19 Nov): scale = min(1.8, (stage content height − 20 − 116 when the curve shows) / 210). At 1180 × 720 that is 0.96 (`fx-g7-small`). The faders' hit areas, the switches and the treadle scale with it.
- **The curve draws what you hear:** Input (−6 / 0 / +6 dB) + the seven bands (`getBandDesigns()` with `dsp::responseDb`) + Level (Adrian, 3 Dec).
  - It doesn't draw the 9 V clip.
  - **It doesn't draw the capture's tone either:** a loaded capture colours the sound before the bands, but the curve is the EQ's own response.
- **Points:**
  - The dots sit at each band's gain + Level + Input.
  - They are 11 px, #C7CACD, white under the mouse or while dragged; EXP blue #6EA5FA (#A9CBFF active) on an expression pedal.
  - Grab area: 26 px for the mouse, **44 px for a touch press** (Adrian, 3 Dec).
  - Selected (a click takes the keys; arrows nudge; Esc or a click elsewhere hands them back to the show; never by Tab): a 2 px accent ring 3 px out, shown while it holds the keys.
- **Live:** an expression pedal or a scene moves the cap and the point on the 30 Hz timer.

## 5. Presets (user presets in U1)

Decided (MODULES-PLAN §3.1, and Adrian on 3 Dec):
- user presets come with U1;
- they're saved on this computer, in `%APPDATA%\Encore\presets\pedalEq\`, one file per preset;
- the show keeps a copy of each user preset a patch uses, as the amp builder does with amps.

**The menu** opens from the header's "Preset: <name> ▾" (the button looks pressed while it's open):

| Group | Items |
|---|---|
| FACTORY | Flat · Mid push · Scoop · Clean boost · Bright · Thicken (the code's names, `FactoryPresets`). The picked one is ticked |
| YOUR PRESETS | This computer's presets for the Pedal EQ, A–Z; "No presets saved yet" (disabled) when there are none |
| IN THIS SHOW | Only when the show carries presets this computer doesn't have; picking works as usual |
| Actions | See the next table; Rename and Delete come after a separator |

The actions depend on what's picked:

| Picked | Not edited | Edited |
|---|---|---|
| A factory preset | Save as new preset… | Save as new preset… (highlighted) · Back to “Mid push” |
| One of your presets | Save as new preset… · Rename “My lead”… · Delete “My lead”… | Save changes to “My lead” (highlighted) · Save as new preset… · Back to “My lead” · Rename “My lead”… · Delete “My lead”… |
| One that's only in this show | Save as new preset… · Keep “Tour clean” on this computer | the same, plus Back to “Tour clean” |

**Dialogs** (the kit's DialogFrame, 440 wide, as the Clear undo history dialog):
- **Save preset:** a Name field, focused and prefilled with the picked name plus a number when it's a factory preset ("Mid push 2"), or the preset's own name. "Saved on this computer for every Pedal EQ, and kept in this show while a patch uses it." Cancel · **Save** (primary). An empty name keeps Save disabled.
- **Replace preset** (saving under a name that exists): "Replace “My lead”?" "This show keeps one copy: its other patches that use it keep their sound and show (edited) until you pick it again." Cancel · **Replace** (danger). (Changed after the U1 audit, Adrian 5 Dec: the show keeps **one copy per preset name**, which follows the latest save. The target `fx-g7-replace-preset` still shows the first wording.)
- **Rename preset:** the Name field prefilled. "Renames it on this computer and in this show's patches that use it." Cancel · **Rename**. A taken name: "A preset with this name already exists" (amber), Rename disabled.
- **Delete preset:** "Delete “My lead” from this computer?" "Patches that use it keep their sound and its copy in the show." Cancel · **Delete** (danger).

**"(edited)":**
- The header shows "Preset: Mid push (edited)" while the block's preset parameters don't equal the preset's values.
- The preset parameters are the face: the seven bands, Level, Q, Input, and Supply (added in the build: the supply is the sound too). The setup isn't (Quality, Capture level, Real pedal clipping), as for the factory presets. A factory preset sets Supply back to 9 V.
- Equal means within half a step (0.05 dB for the faders; choices exactly). It's worked out from the values, never stored, so undoing a change back to the preset's value clears it.

**The show must store the picked preset; today it can't.** `BlockModel` holds only `params`, `expression`, `refs` and `compare`, so the build adds:
- **`BlockModel::preset`:** which preset set A was picked from. The source and id: `factory:midPush` or `user:My lead`; empty = none (shows "Preset: —").
- **`BlockModel::Compare::otherPreset`:** the same for the set that isn't playing, so A and B each keep their own preset name. When A and B switch, the two swap with the values.
- **The copies:** a show-level table of the user presets its patches use (`ShowModel::presets[type][name] = values`), like `ShowModel::amps`: **one copy per name**, following the latest save (Save changes, Replace, or picking a newer version from this computer). Other patches that use the name keep their values and show "(edited)" until it's picked again. A preset leaves the table when no block uses it any more.
- **Schema:** the fields come with schema 5, like the rest of the FX Units.

**Undo:**
- **Steps** (Edit history):
  - Pick preset “Scoop” (Crunch · G7)
  - Back to preset “Mid push” (Crunch · G7)
  - Save preset “My lead” (Crunch · G7): the block now uses “My lead”, and its copy goes into the show
  - Save changes to “My lead” (Crunch · G7)
  - Rename preset “My lead” to “Lead 2”: the show's blocks and copy
- **Not steps** (they change this computer's library, which is per computer, UNDO-PLAN decision 1):
  - the preset file written by Save;
  - Keep on this computer;
  - the file renamed;
  - Delete.

  Undoing "Save preset" puts the block back on its old preset but leaves the file. Delete asks first because it can't be undone.

## 6. Expression pedals

The G7 reuses the app's own assign menu (`BlockPanel::KnobMenu`):
- **Where:** right-click a fader (`fx-g7-exp-menu-fader`) or its curve point (`fx-g7-exp-menu-point`).
- **The menu:**
  - a section header with the parameter's name, "800 Hz";
  - "Expression pedal (heel = min, toe = max) ▸", with None · Expression 1 · Expression 2 · Expression 3 · Expression 4 (`maxExpressionPedals` = 4) and the current one ticked.
- **None removes the assignment** (as on today's knobs); there's no separate Remove item.
- **The fader's tooltip** gets the app's line: "800 Hz. Right-click to assign an expression pedal".
- **Heel and toe** are what the app sets today (the parameter's range), shown in ASSIGNMENTS. Editing heel and toe isn't in the app yet, so it isn't here.
- **Undo:** an assignment is one step, "Set 800 Hz to Expression 2 (Crunch · G7)" and "Set 800 Hz to no pedal (Crunch · G7)" (**Proposed**: the app has no undo yet, so there are no names to copy).

## 7. Every word (C5)

The code's words where the code has them; the others are the board's (approved) or **Proposed**.

| Where | Text | Tooltip | Keys |
|---|---|---|---|
| Header, left | ● Pedal EQ · G7 · DSP only (or · *capture name*) | `getLoadedFileInfo()` | |
| Header chip | NOT HERE (amber) | Capture not on this computer: DSP only | |
| Header chip | OFF | **Proposed:** This block is off (asleep): it passes the signal through and uses no CPU | |
| Header | Preset: Mid push ▾ · "(edited)" while the values differ · "Preset: —" when none | | |
| Preset menu | FACTORY · Flat · Mid push · Scoop · Clean boost · Bright · Thicken · YOUR PRESETS · No presets saved yet · IN THIS SHOW · Save as new preset… · Save changes to “X” · Back to “X” · Keep “X” on this computer · Rename “X”… · Delete “X”… | | |
| Preset dialogs | Save preset / Replace preset / Rename preset / Delete preset, with the texts in §5 · Name · Cancel · Save / Replace / Rename / Delete · A preset with this name already exists | | Enter = the primary button, Esc = Cancel |
| Header | A · B | Play A · right-click to copy A to B or B to A (and Play B …) | |
| A / B right-click menu | Copy A to B · Copy B to A | | |
| Header | Curve (toggle) | **Proposed:** Show the response curve | |
| Header | 0.6% CPU (nothing when off: the code shows no CPU for a disabled block) | | |
| Header | Load capture… (code: `FileSlot`) | Put a NAM capture of a real pedal's buffer/op-amp stage in front of the bands | |
| Curve | 100 · 200 · 400 · 800 · 1.6k · 3.2k · 6.4k · ±15 dB | Drag a point up or down · double-click for 0 dB | |
| Curve point (accessible name) | 800 Hz +6.0 dB, on expression pedal 2 | | |
| Curve readout | 800 Hz · +7.5 dB · EXP 2 | | |
| Expression menu | 800 Hz (header) · Expression pedal (heel = min, toe = max) ▸ · None · Expression 1 … 4 (the code's) | | |
| Face print | CLASSIC · Q · WIDE · BOOST · INPUT · PAD · HOT · 100 · 200 · 400 · 800 · 1.6K · 3.2K · 6.4K · LEVEL · +15 · 0 · −15 · (wordmark) · G7 · GRAPHIC EQUALIZER | | |
| Fader | (accessible name) 800 Hz slider, on expression pedal 2 | Drag (catches at 0 dB) · double-click for 0 dB · ↑ ↓ 0.5 dB, Shift 0.1 dB, Page up/down 3 dB, Delete 0 dB. Right-click to assign an expression pedal | after a click: ↑ ↓, Shift, Page up/down, Delete; ← → the next fader; Esc hands the keys back |
| Q switch | (print) | **Proposed:** Q: Classic narrows as you boost or cut, like real pedals; Wide stays broad | none (click; a screen reader's press) |
| Input switch | (print) | **Proposed:** Input: Pad −6 dB for hot pickups, Normal, or Boost +6 dB to push the amp | none (click; a screen reader's press) |
| HOT LED (block stage only) | | HOT: the pedal is clipping (more than 1 dB) | |
| Treadle | (accessible name) G7 on/off | G7 on/off | none (click or touch; a screen reader's press; the stomp switch) |
| Inspector header | Inspector · Pedal EQ · 0.6% CPU (nothing when off) | | |
| Inspector | BLOCK | | |
| Type line | FX Unit · Pedal EQ · G7 | Encore's own effect, made with the Encore Engine | |
| Inspector | Preset · Q (Classic / Wide) · Input (Pad -6 dB / Normal / Boost +6 dB: code, shown with "−", §11) | | |
| Inspector | Character: DSP only · "Buffer 9V, ~0.4 % CPU per side" · "…, 44.1 kHz (converted), …" · "Capture not on this computer: DSP only" (code: `getLoadedFileInfo()`) | the same, in full | |
| Inspector | Load capture… · Remove (icon ×) | Remove: back to DSP only | |
| Inspector | Capture level: As captured / Level-matched (greyed when DSP only) | As captured: the capture's own level. Level-matched: as loud out as in (measured with noise at −18 dBFS when it loads) | |
| Inspector | Real pedal clipping: Off / On | On: the 9 V clip is always in the path, so a hot input clips like a real pedal. Off: only when a slider is above 0 dB or Input is Boost | |
| Inspector | Supply: 18 V / 9 V / 9 V dying battery / Starved (added in the build, Adrian 5 Dec, tried in the rig test; under Real pedal clipping) | Where the 9 V clip bites: 18 V clean, 9 V as the pedal, 9 V dying battery breaks up 6 dB sooner, Starved 12 dB sooner. Only where the clip is in the path (Boost, a slider up, or Real pedal clipping On). Saved in presets. Greyed (with its label) while the clip isn't in the path: "Supply has no effect now: the clip is in the path only with Input on Boost, a slider above 0 dB, or Real pedal clipping On" | |
| Inspector | Quality: Live / High / Max (code) | Oversampling of the 9 V clip: Live 2×, High 4×, Max 8× | |
| Inspector | Stomp switch: None · Stomp 1 … 8 (code: ChainStrip) | | |
| Inspector | PARAMETERS · value · pedal; rows 100 Hz … 6.4 kHz, Level; values "+6.0 dB", "−1.0 dB", "0.0 dB" (sign, one decimal, U+2212) | | |
| Inspector chips | EXP 2 (On expression pedal 2) · HOT (The pedal is clipping: more than 1 dB of gain reduction) | | |
| Inspector | ASSIGNMENTS: Stomp 2 → Pedal EQ on/off · EXP 2 → 800 Hz · heel 0, toe +8 dB | | |
| Chain tile (accessible name) | Pedal EQ, on / bypassed, selected | | |
| Stage stomp | PEDAL EQ · ON / OFF · Stomp 2 | | |
| Add block menu | AMP & CAB · Amp (NAM) · Cab (IR) · Noise gate · EQ · Delay · FX UNITS · Filter & EQ · Pedal EQ G7 · Plugin ▸ | Pedal EQ: FX Unit · 7-band graphic EQ pedal: 100 Hz to 6.4 kHz, ±15 dB, Q and Input switches (**Proposed**) | |

**Undo step names** (Adrian, 3 Dec: the pattern with the model name). The patch is "Crunch":
- Move 800 Hz (Crunch · G7)
- Move Level (Crunch · G7)
- Set Q to Wide (Crunch · G7)
- Set Input to Boost +6 dB (Crunch · G7)
- Pick preset “Scoop” (Crunch · G7)
- Back to preset “Mid push” (Crunch · G7)
- Save preset “My lead” (Crunch · G7)
- Save changes to “My lead” (Crunch · G7)
- Rename preset “My lead” to “Lead 2”
- Switch to B (Crunch · G7)
- Switch to A (Crunch · G7)
- Copy A to B (Crunch · G7)
- Copy B to A (Crunch · G7)
- Load capture “Buffer 9V” (Crunch · G7)
- Remove capture (Crunch · G7)
- Set Capture level to Level-matched (Crunch · G7)
- Set Real pedal clipping to On (Crunch · G7)
- Set Supply to Starved (Crunch · G7)
- Set Quality to High (Crunch · G7)
- Set 800 Hz to Expression 2 (Crunch · G7) (Proposed)
- Turn off (Crunch · G7), and Turn on

Treadle presses in Edit are steps. On Stage the stomp is a live action, not a step (UNDO-PLAN decision 1).

**Remove capture** (✅ Adrian, 3 Dec) is one step that:
- clears the block's file in the show (`BlockModel::file` = "");
- unloads the capture (`unloadCapture()`, back to DSP only).

Without the first, the capture would come back when the show reloads. Undo puts the file back and loads it again.

## 8. Motion and redraw (C6)

- **The treadle** is the G7's only animation, and it runs only while it moves:
  - press: the pressed strip, angle 0 → −9° in **55 ms**, ease-in (cubic-bezier 0.42, 0, 1, 1);
  - release: the resting strip, −9° → 0 in **160 ms**, cubic-bezier(0.3, 1.6, 0.5, 1). It overshoots to +1.0° at 78 ms and settles at 160 ms;
  - it toggles on release (pointer up inside), or from a screen reader's press (the same animation). It never takes the keys (Space belongs to the show). Leaving while held plays the release without toggling;
  - pick the frame nearest the angle.
  - **For the build:** the 30 Hz UI timer is too coarse for 55 ms (two ticks). Drive it with a `juce::VBlankAttachment` that exists only while the treadle moves (about 215 ms), then is removed. That's this one exception to "no new timers", as the brief allowed. **Proposed** (the modules chat agreed).
- **Live values** (an expression pedal or a scene moving a fader; HOT on and off; the CPU text): on the existing 30 Hz timer, repainting only what changed.
  - Caps and points jump to the value each tick, no tween.
  - HOT is held 300 ms by the engine, so it never flickers.
- **Everything else** repaints on change, with no animation: menus, dialogs, A / B, the Curve toggle, the switches (they jump), presets.
- The boards animate only the treadle, as the app does.

## 9. Kit pieces and tokens (C4)

These are in `DESIGN-SYSTEM.md` and `SCREENS.md` (FX Units section) and `EncoreFxTheme.h`:
- `Pedal` kind `geq`: its layers and states, as above.
- The **pedal curve** (`EqCurve` at G7 scope: points, grab areas, readout, Input + bands + Level). The Q24's grown EqCurve comes with U3.
- The **mini-curve stomp:** the Stage stomp widget with a 92 × 30 curve.
- The Add block menu's **FX UNITS** header and **family sub-headers**. Today's effects stay plain items above it until their FX Unit replaces them. The build needs a family per FX Unit type, and today's menu is one flat list.
- **A / B** for every FX Unit: the header's 18 px small buttons, 22 wide, the playing one pressed, right-click for the copy menu. The decision card said 24 px; the header row is 24 high, so its buttons are the 18 px small ones.
- **The preset menu and its four dialogs** for every FX Unit (§5): kit menus with section headers, the kit DialogFrame.

Colours: the existing chips are reused (amber for NOT HERE and HOT, EXP, OFF), plus EXP blue #6EA5FA and the curve's colours in `theme::fx::colour`.

## 10. Decided on 3 Dec (written into `claude/EQ-PLAN.md` §3.1d)

1. Treadle in JUCE: **pre-rendered frames**.
2. HOT: **an amber LED on the face**, next to INPUT, printed HOT, plus the inspector chip.
3. Capture level and Real pedal clipping: **in the inspector under Character**.
4. Curve grab area: **44 px on touch only**, 26 px for the mouse, dot 11 px (the Q24 the same).
5. A / B: **an A | B pair; right-click copies**, the same on every FX Unit.
6. Undo names: **the pattern with the model name** ("Move 800 Hz (Crunch · G7)").
7. Add block menu: **an FX UNITS header with the families under it**; today's Noise gate, EQ and Delay stay **plain items above it, with no header**, until their FX Unit replaces them.
8. Stage stomp: **the stomp widget with the mini curve** (the treadle stays on the chain tile).
9. Chain tile: **the treadle shows G7 alone, larger** (17 px); no wordmark or GRAPHIC EQUALIZER at 64 × 84.
10. The curve shows **Input + bands + Level**.
11. **User presets come with U1** (§5).
12. **Rename and Delete act on the picked preset:** the menu ends with Rename “X”… and Delete “X”… when a user preset is picked.
13. **"(edited)" offers saving and going back:** Save changes to “X” (own presets), Save as new preset…, Back to “X”.
14. **Saving under an existing name asks to replace.**
15. **Presets only in this show get their own section "In this show"**, with Keep “X” on this computer.
16. **Deleting a preset leaves the patches' sound alone:** they keep their copy in the show.
17. **Remove capture is in:** it clears the file in the show and unloads; one undo step.

## 10a. Changed in the build (U1, 3–6 Dec; decision 0071)

What the app does where it differs from the targets and the words above. The targets weren't redrawn; the tests compare around the differences.

- **Supply** (Adrian, 5 Dec; the rig test kept it): a fourth clip setting in the inspector, under Real pedal clipping (words in §7). It scales the 9 V clip (`s · clip(x / s)`: +6, 0, −6, −12 dB), ramped over 10 ms, so the HOT threshold moves with it. It's a preset parameter; factory presets play on 9 V. Greyed while the clip isn't in the path (the U1 audit, Adrian 5 Dec). Every inspector target below the Supply row sits 28 px lower.
- **The 0 dB catch:** a drag crossing 0 dB holds there for **10 screen px** (`theme::fx::g7::catchPx`), faders and curve points alike (rig test 5 Dec: ±0.3 dB, `fx-g7-face.json` `catchAt0dB`, was too small to feel).
- **Keys** (Adrian, 5 Dec; an exception to decision 0025): a click on a fader or curve point selects it and gives it the keys: ↑ ↓ 0.5 dB, Shift 0.1 dB, Page up/down 3 dB, Delete 0 dB, ← → the neighbour. Esc or a click anywhere else hands the keys back to the show. Never by Tab. The treadle and the Q and Input switches never take the keys (Space belongs to the show); a screen reader's press works them. Targets `fx-g7-focus-treadle`, `-focus-q` and `-focus-input` were dropped.
- **The selection ring** (an exception to decision 0059): the ring round a selected fader or point shows from a click, not only after keyboard use (`paint::focusRingAt`, selected).
- **Presets, one copy per show** (Adrian, 5 Dec): the Replace dialog says "This show keeps one copy: its other patches that use it keep their sound and show (edited) until you pick it again." (the target shows the first wording). A name only this show keeps is taken for Save as new and Rename too; a factory name greys Save out with a note.
- **A | B:** 46 × 20 with its border (the package's 18 px small buttons measured 20 on the boards), letters 10.5 / 600 (`theme::setLetterButton`). The CPU text keeps a steady 49 px slot, so A | B doesn't move as the figure changes.
- **The header:** a capture that isn't on this computer reads DSP only with NOT HERE; a long capture name stops at 330 px with "…".
- **The Stage stomp:** a G7 alone on its stomp draws the stomp widget 25 px taller with the mini curve (78 of 92 px wide, ±15 dB to 4 px from the well's edges); a stomp shared with other blocks keeps the plain widget.
- **The CPU text** of a capture: "~0.4% CPU per side", without the space (§11).
- **Kit pieces added:** `DialogFrame::setCloseButtonShown` (no ✕ on small question dialogs), `DialogOverlay::setTopFor` (a dialog that grows an error line grows downwards; the preset dialogs' top at 340 in 1440 × 900), `kit::fxArt::halved` (art drawn small from 2 × 2-averaged copies, so the 0.4 tile doesn't alias), `kit::clickFocus`. Small buttons pad 7 px a side (`size::buttonSmallPadX`, Variant::small only). The inspector's section heads are 25 px (BLOCK) and a 1 px line + 25 (PARAMETERS, ASSIGNMENTS), as the boards.
- **Visible since 6 Dec 2026** (Adrian's rig test passed): FX UNITS › Filter & EQ › Pedal EQ G7 in every build.

## 11. Open (not decided; the build asks or keeps to the Proposed)

- **Proposed tooltips:** OFF, Curve, the Q and Input switches, the Pedal EQ item in the Add block menu.
- **"Pad -6 dB" / "Boost +6 dB":** keep the engine's choice names. Widen the inspector's existing display rule instead (`Inspector.cpp:31`, `display()`, which turns a leading "-" into "−") to choice names too, so any "-" before a digit shows as "−": "Pad −6 dB".
- **"~0.4 % CPU per side"** (`getLoadedFileInfo()`) has a space before %, but the header writes "0.6% CPU". The code should drop the space; this README quotes the code as it is.
- **Clicking the switches:** Q toggles; Input moves one step towards the half you click. Proposed: the board doesn't click them. (The modules chat agreed.)
- **The treadle's driver:** VBlankAttachment while moving (§8). Proposed (agreed).
- **Off chip on the tile vs. the header:** both show OFF, as on the approved boards (agreed).
- **Undo names for expression assignments** (§6): Proposed.
- **Editing heel and toe** isn't in the app; when it comes, it belongs in this menu.
