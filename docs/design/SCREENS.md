# Encore screens (design v3.2) — what to build, screen by screen

> v3.2 (`V3.2-CHANGES.md`): the toolbars' LCD is a status bar, one **Settings…** button, the bottom row with its mixer view, menus, layout-editor drag and drop, and the amp builder (§4.6). The sections below say so where they changed.

Each section names the target image(s) in `reference/target/`, the exact geometry source in `reference/geometry/`, the existing code it replaces or restyles, and every string it shows. Coordinates are at the 1440 × 900 reference size; §2 says how screens adapt to other sizes. Component looks are in `DESIGN-SYSTEM.md`; this file is about layout, content and behaviour.

**Repository state this was written against:** `drhadrian/encore` main @ 49983b4 (milestone 9) plus PR #11 / branch `milestone-8` @ f3be14a (theatre cue lists, "Set list / Cue list"). If milestone 8 isn't merged yet when you start, merge or rebase on it first: the Edit sidebar, full list, go-to and Stage titles depend on it.

---

## 0. Reading the boards

- **Data on the boards is example data** (song names, "Phantom — tour 2027", "Focusrite USB ASIO", CPU 7 %). Real screens show the real show and device.
- **The Stage boards show one possible layout.** Stage content is data: the widgets and their grid positions come from the show's `StageLayout` (24 × 16 grid, `makeDefaultStageLayout()` for new shows). Build every widget type as specified in §3.3 and let the layout place them. (The reference "default" arrangement differs slightly from `makeDefaultStageLayout()` — Patch and Cue note side by side, Back/Next buttons added. Don't change the model's default to match the picture.)
- **Not in the app, do not build** (they're proposals that slipped onto a board): the search field and drag-to-canvas in the layout editor's widget panel; the "Big monitor · cue 3 only" layout is only example data for the per-cue layout feature (which *does* exist). Everything else on the v3 boards exists in code.
- **Nothing may be lost.** Every control, menu item, key, tooltip and message the app has today must still exist after the conversion (the parity map, §12, lists where each one goes). Where a board doesn't show something the app has (block status lights, "Loading…", problem text under the chain, file choosers, small dialogs), style it with the kit and put it where §12 says.

---

## 1. Words: Set list or Cue list

One running order; `ShowSession::getWords()` (`ShowModel.h`, `wordsFor()`) gives the words for the show's kind (Show → Kind of show):

| Kind (`ShowTemplate`) | `list` | `item` / `items` | new section |
|---|---|---|---|
| band, worship, solo | Set list | song / songs | set ("New set") |
| musical | Cue list | cue / cues | scene ("New scene") |

Use them for: the sidebar title, "+ Song" / "+ Cue", the full list's title and item column header, menu items ("Go to this song", "MIDI out when this cue starts…"), the Stage current-item title ("SONG 3", "CUE 5"), LCD labels ("SONG"/"CUE"), the go-to prompt ("Go to cue 8_"). Keep "Cue" where the code says Cue regardless of kind: the Edit chain line "Cue 3 of 12: …", the widget type names ("Current cue", "Next cue", "Cue note and bar", "Set list"), the full list's tooltips. Re-read the words on every refresh (the kind can change while a screen is open).

---

## 2. Window and frame

- `MainWindow` keeps the native title bar (`setUsingNativeTitleBar (true)`), background `window` #161618 (currently #121417 — change it).
- **Edit view** (`MainComponent`): designed at 1440 × 900; works from 1180 × 720 (`theme::size::minEditWidth/Height`). Columns: sidebar 250 fixed, inspector 272 fixed, centre flexible; bottom row 104 fixed; the centre block area takes the remaining height. Below the minimum the existing `ScrollingContent` viewport scrolls (keep it; style its scrollbar). Keep `setResizeLimits (640, 480, …)` — small windows scroll, they don't break.
- **Stage view** (`StageView`): fills the window at any size (it already does); the widget grid scales, toolbar and footer keep their heights.
- **High DPI:** all sizes are logical px; JUCE scales them. Never multiply by the display scale yourself. Images (icons, logo) are vectors; cached images are rendered at `Graphics::getInternalContext().getPhysicalPixelScaleFactor()`.
- **Dialogs** (Audio/MIDI settings, pre-show check) are `DialogWindow`s today; they become frameless child windows drawn with `DialogFrame` over a dimmer, centred on the main window, same sizes as the boards (Settings 1040 × 760, Pre-show 840 × 780; shrink to the window minus 40 px when smaller). Keep them modeless where they are modeless today (they are opened with `launchAsync` and the app keeps running), keep Escape = close, keep the SafePointers that close them before the things they edit go away.

---

## 3. Stage

Targets: `stage.png`, `stage-musical-goto.png`, `stage-interface-lost.png` (+ `@2x`). Geometry: `stage.json`, `stage-musical-goto.json`, `stage-interface-lost.json`. Code: `ui/StageView.*`, `StageSnapshot`, `MainComponent::setStageVisible/timerCallback`.

### 3.1 Toolbar (48 px + line) — replaces the 30 px top strip
Left → right, 12 px gaps, 12 px padding:
1. Logo wordmark (98 × 17).
2. Mode switch **Stage | Edit | Layout** (segments 72 × 30, Stage selected). Edit = `onLeave` (today's "Edit view" button), Layout = `setEditingLayout (true)` (today's "Edit layout"). Tooltips from today's buttons.
3. "Layout “Default”" — 11 px #85858C, the layout being shown (`current.name`).
4. Flexible space, **status bar** (v3.2, the LCD's place; 38 px high, 16 / 600 values): item number with label `SONG`/`CUE` (16 / 600 value, 9 / 600 label) and item name with label = section path in caps (e.g. "SET 1", "ACT 1 / REHEARSAL"; `getSectionPath`) — min 140 px wide. Flexible space.
5. Mini meters (80 px wide): `CPU` with % and a 4 px bar (green #30C25A), `DROPOUTS` with the count.
6. **Lock** (not on the board, required for parity): when the layout has no Lock widget, a 36 px icon button with `icons/lock.svg` sits here; when locked it becomes the wide "LOCKED: hold to unlock" button (today's `lockStripButton`, same text and hold-progress text) and every other toolbar control is disabled.
7. **Tuner** button (36 high, padding 14).
8. **Mute / Muted** (36 high, min 84): "Mute" in #FF8A80 on the default button when live; "Muted" on the MUTED gradient when muted.

### 3.2 Strips under the toolbar (stacked, in this order, only while active)
- **Lost banner** (34): "AUDIO INTERFACE LOST - reconnecting to <device>..." + spinner; right: "Staying on cue n · retrying every second · check the cable". Text = `snapshot.audioProblem`.
- **Notice strip** (34, amber): `snapshot.notice` (crash-restart text, "Audio interface reconnected", go-to prompt "Go to cue 8_   (Enter to go, Esc to cancel)", "There's no cue 14"). Hidden when empty.
- **Muted bar** (28): "Output muted — click to go live"; click = unmute.

### 3.3 Widget grid
Area below the strips and above the footer, padding 8, gap 8 (today 4 — change `gap`), 24 × 16 cells from `StageLayout`. Each widget = `WidgetFrame` (DESIGN-SYSTEM §5.11) + content. Content sizes below are at the reference size and scale with the widget height and its `textScale` (Small 0.7, Normal 1.0, Large 1.4, Huge 2.0, Biggest 3.0 — the values already in `StageView`). Text that doesn't fit shrinks to fit (keep today's fit-to-width logic), never ellipsises mid-word on Stage except list rows.

| Widget (tag) | Content |
|---|---|
| Current cue | title `ITEM n   SECTION / PATH` (13 / 700 caps #6E7480, at 22,34); name 800 weight, as large as fits (168 px at 947 × 300), left 18, bottom 22. Before the first cue: "Ready"; no cues: chain label or "No cues". |
| Next cue | title "NEXT"; main "n  Name" (44 / 800) and the patch name after it (18 #8E8E95) on one baseline; "End" after the last. |
| Patch | title "PATCH"; patch name 40 / 800; right-aligned at the bottom (15 in, 18 up) the input it plays: jack icon 15 + name 13 #8E8E95, amber when the patch's own input isn't on this computer (M11). |
| Cue note and bar | title = bar mark (or "NOTE"); note 18 / 600; |
| Set list | window of the running order around the current item (starts one row above it, plus its heading if that's directly above; cut items left out — today's logic): headings 30 px rows, 13 / 800 caps amber 85 %, bottom-aligned; items 48 px rows radius 4: number 13 (#7A7A80; white when current), name 20 / 700, patch 15 right (#85858C; #D3E1FA when current); current row #2E62C4; played rows text #7A7A80. Tap an item = go to it. |
| Stomp switches | the playing patch's stomps as pedal placeholders (DESIGN-SYSTEM §8), 22 px apart, bottom-aligned, on the chain-board fill; tap toggles (`toggleStomp`), LED shows state. |
| Expression pedals | one vertical bar per pedal (track #2A2D33, fill #6EA5FA → #3A7AE6), label "EXP 1 · 72%" 11 px #8E8E95 under it. |
| Level meters | IN and OUT vertical bars (green to 50 %, yellow above, track #2A2D33), labels 11 px. |
| Clock | "23:31" 52 / 800 tabular, centred at the bottom. |
| System health | "CPU 7 %" 30 / 800 and "OK · 0 dropouts · 5.3 ms" 12 / 700 #30C25A; "DROPOUT!" / "ON BATTERY" in amber on warning; **AUDIO LOST**: whole widget on the panic gradient, title "System", main "AUDIO LOST" white, sub "reconnecting…" #FFD3CE (no glow). |
| Lock button | lock icon 34, "LOCK" 26 / 800, hint "click to lock · hold 1 s to unlock" 11 #8E8E95; locked: shows the hold progress text. |
| Panic button | panic gradient, "PANIC" 50 / 800 white, "silence & reset all" 13 #F3C4C0. |
| Next button | primary gradient, "NEXT ▸" 30 / 800 white. |
| Previous button | default widget, "◂ Back" 26 / 700 #C4C4C9. |
| Tuner | the tuner display (§3.5) inside the widget. |
| Outputs (`outputs`, M11) | a column per output of this computer (padding 15, gap 14): name 15 / 700 + channels 11 #6E7480 at 35; two 8 px bars (3 apart, track #2A2D33, green → yellow above half way) from 62 down to 8 above the button, "live" 12 #8E8E95 / "muted" #FF8A80 28 px right of the bars; **Mute / MUTED** (`kit::MuteButton` stage style: 52 high, radius 6, 15 / 800, MUTED gradient when muted) 21 from the bottom. A click mutes that output only (as the bottom row's M, kept in this computer's routing); locked: nothing. Not in the default layout; Layout → Monitor adds it. Target `m11-stage-outputs.png`. |
| Text | the widget's text, centred, 600, as large as fits. |

### 3.4 Footer (22 px)
Fill #1B1B1E, top line #0A0A0B, 11 px #85858C, 12 px padding, 16 px gaps: device line ("ASIO · 48 kHz · 64 samples · 5.3 ms round trip"; while lost, the red lost text), footswitch status ("Footswitch connected"), flexible space, "Lock: Ctrl+L · hold the lock 1 s to unlock · F11 full screen".

### 3.5 Tuner overlay (no tuner widget on the layout)
Full grid area, fill #0E0E10 at 97 %, centred LCD-styled panel: big note, cents bar (21 ticks, centre tick taller, in-tune tick #30C25A), Hz, "A = 440 Hz", **Done** button (also T, Esc, click). Restyle `TunerDisplay`; keep its logic and readability rules.

### 3.6 Layout edit mode
See §6 (it's the Layout editor screen).

### 3.7 Keys (unchanged)
Space / → / ↓ next, ← / ↑ previous, digits + Enter go to, T tuner, Ctrl+L lock, F11 full screen, F5 Stage ↔ Edit, Esc closes the tuner.

---

## 4. Edit

Targets: `edit.png`, `edit-recovered-show-menu.png`. Geometry: `edit.json`, `edit-recovered-show-menu.json`. Code: `MainComponent` (layout, toolbar, status), `SetList`, `PatchList`, `ChainStrip`, `BlockPanel`, `LevelMeter`.

### 4.1 Toolbar (44 + line), left → right (10 px gaps, padding 10)
Logo · **Show ▾** (opens §10.1; pressed look while open) · show name (12.5 / 600) over save state (10.5 #85858C: "Saved 23:28" or "Unsaved changes (autosaves)" — today's strings, today shows seconds: keep `%H:%M:%S`) · mode switch **Stage | Edit | Layout** (64 × 26, Edit selected; Stage = `setStageVisible (true)`, Layout = stage + `setEditingLayout (true)`) · flexible · **status bar** (v3.2, the LCD's place; 34 high): `n / N` + `SONG`/`CUE`; current item name + `PATCH <NAME>`; round trip ms + `ROUND TRIP`; rate "48.0k" + `RATE` · flexible · **Tuner** · **Settings…** (v3.2: gear icon; one button for "MIDI…" and "Audio…": it opens Audio | MIDI | Plugins on the tab used last, remembered on this computer; tooltip "Settings: Audio, MIDI and Plugins (opens on the tab you used last)"; every shortcut that opened a tab still opens it) · `Out` label + volume slider (70 × 4 track, 12 px thumb, value field 66 wide "−12.0 dB") · **PANIC** (#FF8A80, 700) · **MUTED/LIVE** (74 wide).

### 4.2 Notice bar (30, only while a notice is showing)
`showNotice()` text (crash restart, reconnected, go-to prompt, "There's no …"), "!" badge, right note optional. Today the notice goes into the `warning` label: move it here; the ASIO warning stays in the health pane.

### 4.3 Main grid (padding 8, gap 8): sidebar 250 | centre | inspector 272

**Sidebar, top half: running order** (`SetList`), pane with header:
- header label = `words.list` ("Set list"); right: **Full list** small button (tooltip "The full list: sections, bar marks, notes, cut items, fast typing (F6)"), then icon buttons + − ↑ ↓ = today's "+ Add" (tooltip "New song after the playing one"), "Remove", "Up", "Down" (same enable rules).
- rows 26 px (today 38): playing bar 3 × 16 (#30C25A on the playing row), number 18 px #7A7A80, name (12.5, 600 on the current row), right: "PC n  " / "OUT  " + patch name (11 px #85858C; "(patch missing)" in amber); current row #2E62C4.
- section headings 22 px, amber caps; cut items hidden.
- click = go to; double-click = rename (section → open full list); right-click = today's menu (§10.3).
- keep today's tooltip text.

**Sidebar, bottom half: Patches** (`PatchList`): header "PATCHES", icon buttons + (New), duplicate, trash (Delete; disabled with one patch). Rows 26: 9 px colour square (patch colour), name (600 when selected), selected row #2B2B30. Footer note 11 px #85858C: "A patch can be used by several cues. Editing it changes every cue that uses it." Double-click rename, right-click menu §10.4, tooltip unchanged.

**Centre:**
1. Header line (28): "Cue 1 of 8: Clean" (14 / 600; `chainLabel`'s first part), arrow-right icon, patch picker field "Patch: Clean ▾" (130 wide; opens the patch list as a menu → `setCuePatch`). "(loading patches…)" appears after it in #85858C while building. Problems text (`problemsLabel`, amber 11.5) right-aligned on this line when present. Right: **Routing** (112 wide, route icon, key cap F7; pressed while the Routing view shows, §4.5).
2. **Signal chain** pane: header "SIGNAL CHAIN" + right text "Click a block to edit it · right-click to move, insert, remove or give it a stomp switch" (with a split: "…right-click to move it between paths A and B, insert, remove or give it a stomp switch"; 0 tracking, 500). Body: chain board (#19191B, inset shadow), padding 14 × 12, tiles bottom-aligned with 6 px gaps (§8 of DESIGN-SYSTEM: amp 117 × 84, cab 64 × 84, other blocks 64 × 84, + 48 × 84). Off (bypassed) blocks: LED off. Selected: blue outline. Click/right-click as today (`ChainStrip`).
   - **M11:** an **IN** jack tile (64; jack icon, caption, the input's name; "not here" + the saved name in amber when this computer hasn't it) first, and an **OUT** tile (104, right-aligned 10 in) listing up to three outputs with a small send bar each, then "+ N more". With a split (target `m11-edit-split-merge.png`) the pane grows to 235 and paths A and B are two rows (98 high, 96 apart, radius 9, #FFFFFF 3.5 % with a 5 % border, a 16 px A / B badge) between the **SPLIT** ("A + B" / "A only") and **MERGE** ("stereo") utility tiles; path B dims and shows an OFF chip on its top edge (17 in from the right) while the split sends to A only. Block menu adds *Move to path B / A*, *Split into paths A and B here*, *Remove split (path B's blocks go)*.
3. **Block stage** pane (fills the rest): header with a 7 px green dot (block on) or grey (off), "AMP · <model name>" (caps; block type + loaded file's name), right: "6.9% CPU" and **Load amp…** / **Load cab IR…** small button (the block's `FileSlot` button text). Body: radial-lit background (radial #3A3A3E → #1C1C1F → #141416 from 45 % / 25 %), the selected block's **gear placeholder panel** centred at the bottom (amp 600 × 430 + cab 230 × 300 beside it when the selected block is the amp and a cab follows; other blocks: their own placeholder panel 600 × 300 with the same control strip), knobs and switches built from the block's parameter list (as `BlockPanel` does today), group labels for the amp (PREAMP: Input · EQ: Bass, Mid, Treble · OUTPUT: Level match, Output, power LED). Status light (e.g. gate open) = a small LED + label on the strip. Knob drag, double-click reset, right-click "Expression pedal (heel = min, toe = max) ▸" exactly as today.
   - While the tuner is open in Edit (`editTuner`), it covers this centre column (today it covers the body), styled as §3.5.
   - **IN selected** (`JackStage`, target `m11-edit-in-missing.png`): header "IN · INPUT OF “<patch>”", right "input n playing"; an intro line, then a 200 × 132 card per input of this computer (jack icon, name 18 / 700, "input n · <interface channel>", a level bar), the patch's saved name first when it isn't here (amber 2 px border, SAVED · NOT HERE), the one playing instead marked PLAYING INSTEAD (the patch's own: PLAYING, accent border); a click picks the patch's input, live. Under them, when the name is missing, the amber note "“Mic” isn't an input on this computer, so … plays Guitar (input 1) instead. …".
   - **OUT selected** (`JackStage`, target `m11-edit-out-sends.png`): header "OUT · SENDS OF “<patch>”", right "N outputs ·" and **Routing…** (F7). A box (radius 10) with a 92 px strip per output (this computer's, then the patch's names that aren't here): name 12 / 600, "1/2 · stereo" or a chip (OUTPUT MUTED / NOT HERE), **● On** (48 × 20), a vertical `kit::Fader` on the send law beside the output's stereo meter, the level (double-click to type). Under the box: "Patch ends **stereo** (merge) · Outputs not listed get this patch at 0 dB · Tails keep their own sends". Live, without a rebuild.
   - **MERGE selected** (target `m11-edit-split-merge.png`): header "MERGE · PATHS A + B"; a 562 × 302 box hung 40 under the header (no power LED: the merge is never off): PATH A and PATH B groups (Level, Pan each, two 74 px columns, 34 apart) on the strip, each group's summary under it ("A: 0.0 dB · L 100"), label "MERGE · PATHS A + B" 42 from the bottom.

**Inspector (right, 272):** pane "INSPECTOR · AMP" + "6.9% CPU" (block CPU). Sections with pane-header-style subheaders (transparent background, line above):
- **BLOCK**: two-column grid (74 px labels 11.5 #8E8E95, values 12): Type ("Amp (NAM capture)"), Model (field with the file name, ellipsised; "(none)" / "Loading…"), Format (the file info text, e.g. "48.0 kHz · standard · ~12% CPU"), Stomp switch (popup: None, Stomp 1–8 → same action as ChainStrip's "Stomp switch" menu), on/off parameters as checkboxes (e.g. "Level match ☑ On").
- **PARAMETERS** (right: "value · pedal"): one 26 px row per continuous parameter: name 60 px #C4C4C9, 4 px value bar (#8E8E95; #6EA5FA when a pedal moves it), value 54 px right-aligned tabular, 44 px chip "EXP n" (#1B2C45 / #7FC4FF) or empty. Read-only mirror of the knobs (exact values live here).
- **ASSIGNMENTS** (right: "right-click a knob or block"): "Stomp n → <block> on/off" ("Split: path B on/off" for the split), "EXP n → <parameter> · heel <min>, toe <max>" for the selected patch; the selected block's own first.
- **M11:** the merge's BLOCK rows add Paths ("A: Plexi + 4×12" / "B: …"), Output (Stereo / Mono), Latency ("Lined up", or "B delayed 0.4 ms to line up"). The IN and OUT tiles show read-only sections (`kit::InfoList`, header "INSPECTOR · INPUT" / "· OUTPUT", right "this patch"): Input (Type, Saved, Playing, Tuner) and Inputs (this computer); Sends, Signal (Input, At the end, Paths) and Outputs (this computer), each with **Open routing** (route icon, F7).

### 4.4 Bottom row (v3.2: 104 collapsed, 196 with the mixer view)
Boards `BBottomRow` (collapsed) and the mixer view (`V3.2-CHANGES.md` §3); snapshots `v32-bottom-row*.png`, `v32-mixer-view-*.png`. Code: `ui/BottomRow.*`, `MainComponent::layoutBottomRow`.
- **Columns:** input (250; the mixer view: its strip's width) | outputs (rest) | health (116), gap 8.
- **Input pane:** "Input" (11.5 #A3A3AA), the input picker (`PopupField`: "**Guitar** · 1 · Input 1 (Mic/Inst)"; tooltip "Input of the playing patch. Pick another to change it for that patch."; a menu of this computer's inputs; the pick is the playing patch's input from now on, saved with the show), an 8 px meter with its peak mark. A name the patch asks for that isn't here: the one playing instead, caption "instead of “Mic”", amber.
- **Outputs pane** (tooltip "Outputs on this computer. M mutes one."): an `OutputStrip` per output, sharing the width (M: "Mute <name>"; the level always shown). Gone in v3.2: the Compact | Full toggle, the OUTPUTS header, the "muted" word and the "playing patch" caption.
- **Mixer view:** the `PaneTab` on the outputs pane ("Open the mixer view: vertical meters, peaks and level faders" / "Close the mixer view"; remembered on this computer) opens it; the patch area gives up 92 px. An `InputStrip`, then a `MixerStrip` per output, each keeping its width (a row wider than the pane scrolls sideways with the wheel). The fader drives the output's level live and saves it with this computer's routing when let go; a click on the peak resets it and the output's clip count.
- **Health:** `HealthStatus` in its column (centred; at the bottom in the mixer view): "Healthy" or "N things to check" (the warning line's problems: interface lost, a device or input problem, not ASIO, muted outputs, a Windows / power problem), "CPU 9% · 5.3 ms"; its tooltip puts the problems first, then "Click for system health details (CPU, dropouts, device, latency).". A click opens **System health** (a `DialogFrame`, Edit only): today's health lines (CPU and counters, latency, device, then each problem in amber) with **Reset counters** and **Done**.

### 4.6 Amp builder (F8, v3.2)
Board `BAmpBuilder`; snapshots `v32-amp-builder*.png`; spec `AMP-BUILDER.md`. Code: `ui/AmpBuilderView.*`, `MainComponent::setAmpBuilderVisible`. Over the whole area under the toolbar; F8 or **Back to patches** returns.
- **Sub-toolbar (40):** amp icon + "Amp builder" · the amp picker (210; "The amp you are building. Pick another amp of this show or the library."; menu: AMPS IN THIS SHOW, *New amp from a template…*, *Add from the library…*) · chip IN THIS SHOW · IN LIBRARY (once saved) · "Used by <patches>" · **Undo** (Ctrl+Z) · **Save amp** (blocked while a knob is NOT SET; its tooltip says why) · **Back to patches** (key cap F8).
- **Parts (220):** "Parts" / "drag onto the amp"; Controls, Lights, Panel, Front; a grip on each row; drag onto the face (drop box), or click / Enter to add at its centre. The note under the list.
- **Face (600 × 430 at 1:1):** dot grid; drag to move (2 px grid), smart guides (magenta), equal spacing, shift / ctrl-click for several; NOT SET knobs outlined amber; selection dashed blue with handles and the binding chip ("→ Treble", "FIXED 6", "NOT SET"). Footer: "12 parts · 5 turnable knobs · 0 fixed · template: British gold" and "Rendered to images when saved, so it costs nothing on stage".
- **Inspector (300):** a part's options (knob: Drives, Fixed at, Knob, Size, Label, Scale; switch: Switch, Drives, Fixed, Top label; light: Style, Lights, Colour; Symbol; Style; Shape; Material; Colour; Text; Position; Size; Duplicate / Remove), **Arrange** for several, the amp's look with nothing selected (Template, Body, Tolex, Piping, Panel, Grille, Corners, Studs); then **Sound**: NAM capture, its format line, **Load capture…**.
- **Keys:** Tab / Shift+Tab, arrows (2 px; Shift 10), Delete, Ctrl+D, Ctrl+Z / Ctrl+Y, Esc.

### 4.5 Routing view (F7, milestone 11)
Targets: `m11-routing-inputs-outputs.png`, `m11-routing-sends.png` (geometry same names). Code: `ui/RoutingView.*`, `MainComponent::setRoutingVisible`. Opened by **Routing** in the centre header, **F7**, the IN / OUT inspectors' **Open routing** and the pre-show check's **Routing…**; it covers the centre and inspector columns (the sidebar stays). Changes apply at once, after the click that made them (decision 0054).
- Sub-toolbar: segmented **Inputs & outputs** | **Sends**, a chip THIS COMPUTER (plain) / THIS SHOW (blue), a summary line, **Back to patches** (key cap F7).
- **Inputs & outputs** (this computer): groups *Inputs* (a row each: name field, channel popup with the interface's channel names, level bars, ✕; **+ Add input**), *Interface* (device, rate, buffer, round trip, **Audio settings…**), *Names this show uses* (every input and output name the show's patches use; those missing here in amber with **+ Add input** / **+ Add output**), *Outputs* (a row each: name, channels popup, level fader + dB, M, meter, EQ thumbnail (`kit::EqCurve`), delay "12.0 ms ≈ 4.12 m"; a channel the interface hasn't: amber "⚠ needs output 5"; **+ Add output**), and the selected output's *<name> · EQ, delay and safety*: the curve, six `kit::SmallKnob`s (low cut, high cut, bass, mid, mid freq, treble), the delay with − / +, the safety limiter (idle, or how deep it pulls).
- **Sends** (this show): a `ListBox` of patches × outputs (the library's patches, then cues with their own patch, "Song 4 · …" from `getWords`): each patch's input and how it ends (mono / stereo), a cell per output with the send level ("0 dB", "−6", "off"), outputs that aren't here in amber.
- Footer: "Inputs and outputs belong to this computer (%APPDATA%\Encore). Shows use the names: …" / "Sends belong to the patches, so they travel with the show. …".

---

## 5. Full list (F6)

Targets: `full-list-typing.png`, `full-list-item-menu.png`. Geometry: same names. Code: `ui/CueListEditor.*`, `CueDialogs`.

Covers the whole main grid (sidebar + centre + inspector: x 8–1432, y 53–780 at the reference size); toolbar, notice bar and bottom row stay. One pane:
- **Toolbar** (40, sub-toolbar gradient, line below): title `words.list` (14 / 700, 98 wide) · **+ Cue/+ Song** (70) · **+ Section** (90) · **Cut**/**Restore** (70; disabled on sections) · **Delete** · **Up** · **Down** · **Go to** (70 each, 6 px gaps) · summary right-aligned 12 #8E8E95 ("10 cues, 1 cut, 6 sections") · **Back to patches** + key cap "F6" (130). Tooltips: today's.
- **Column header** (24): `#` (right-aligned) · item word caps · BAR · NOTE · PATCH · MIDI. Widths: 64 · 45 % of (width − 494) · 150 · rest · 190 · 90 (today's `columnBounds`).
- **Rows** (28, 13.5 px): see DESIGN-SYSTEM §5.5 and §9. Section rows: kind caps amber 11 / 700 in a 70 px column, name 14 / 700 white, indent 18 × depth. Item rows: number right-aligned (white 70 %), name indented, bar mark amber, note white 75 %, patch white 60 % ("(own)", "(missing)"), MIDI 12 px "PC 5  OUT". Playing: 4 px green bar + bold. Selected: accent 35 %. Cut: "cut", 35 %, strike-through.
- **Typing:** in-place editor over the cell (DESIGN-SYSTEM §5.3 field, editing variant). Behaviour exactly as `CueListEditor` today (Enter/Tab/Shift+Tab/Esc, chaining, commit on focus loss).
- Menus §10.5/§10.6, delete confirmation §11.

---

## 6. Layout editor (Stage → Layout)

Target: `layout-editor.png` (`layout-editor.json`). Code: `StageView` edit mode (`setEditingLayout`, `Editor`, `showLayoutMenu`, `showAddWidgetMenu`, widget right-click menu).

- **Toolbar (44):** logo · mode switch (Layout selected) · **Layout: Default ▾** (150; opens the layouts menu §10.7; pressed while open) · **+ Widget** (opens the add-widget menu at the next free cell, as today) · hint 11.5 #85858C ("Drag to move, drag the edges to resize, right-click for options, double-click empty space to add") · flexible · **Inspector** toggle (sidebar-right icon; pressed when on; key I) · **Done** (primary, 70).
- **Left panel (220):** pane "+ WIDGET" / "drag onto the stage" (v3.2: each row has a 6-dot grip; tooltip "Drag onto the stage, or click to add it at the first free place"; dragged onto the artboard, a drop box "Drop: <widget>" shows where a 4 × 2 widget lands, snapped to the grid; let go, it's added and selected. Moving a widget shows "Move: <widget>" with the original at 35 %. A drop onto taken cells goes to the nearest free space of the same size; with none the box turns amber and nothing changes.) Groups (10 / 700 caps #6E6E75): Show (Current cue, Next cue, Patch, Cue note and bar, Set list, Text), Play (Next button, Previous button, Stomp switches, Expression pedals), Monitor (Level meters, System health, Clock, Tuner), Safety (Panic button, Lock button). Rows 30: 22 × 18 icon chip (#2A2D34, border #3A3E47, 9 / 700 #B9BEC9: CC, NC, P, N, SL, TX, ▸, ◂, SW, EX, LM, SH, CL, TU, !, LK), name 12.5 #E1E1E5, hover #2A2A2F. Click = add that widget at the first place it fits (the first free cell when nothing fits). Every new widget is 4 × 2, however it's added (drop, click or the + Widget menu; decided 19 Nov). Off the stage, a picture of the dragged row (60 %) follows the pointer; over the stage the drop box stands for it. (No search field.)
- **Centre:** pane "STAGE LAYOUT · 60%" (the preview scale) + the app's hint on the right. The stage grid drawn as an artboard (aspect of the window), centred, widgets as on Stage at preview scale, cell grid lines faint (#FFFFFF 4 %). Selected widget: blue border + halo + handles (right, bottom, corner). Drag/resize/snap/double-click empty to add, right-click menu §10.8 — all as today.
- **Right panel, widget inspector (280):** shows while a widget is selected and the Inspector toggle is on (remember the toggle per computer in `AppSettings`). Pane "WIDGET · <type>" + "selected" (#4C8DF6). Text size segmented (Small, Normal, Large, Huge, Biggest); **Edit text…** (enabled for Text widgets only); **Duplicate** / **Bring to front**; **Remove** (#FF8A80 text). Notes 11 #8E8E95: "Widgets snap to the 24 × 16 grid and scale with the window, so one layout works on a laptop and on a big monitor." and "Same options as the right-click menu. Shows while a widget is selected; hide it with Inspector (I) in the top bar." Off or nothing selected → the centre takes the full width.
- **Status bar (22):** "14 widgets · 24 × 16 grid", "Selected: Current cue", right: "Changes save with the show" (11 #85858C).

---

## 7. Settings: Audio, MIDI and Plugins (one window, a tab each)

Targets: `settings-audio.png`, `settings-midi.png` (geometry same names). Code: `MainComponent::openAudioSettings` (`AudioDeviceSelectorComponent`), `MidiSettings`, `system::TuningReport`. Opened by **Settings…** (the tab used last); the pre-show check's fix buttons open the matching tab.

Frame: `DialogFrame` 1040 × 760 ("Settings — Audio" / "Settings — MIDI"), tabs Audio | MIDI (78 × 54) under the title, footer: help text left, **Cancel** and **Done** (84). Today these dialogs apply changes immediately: keep that; **Done** and **Cancel** both close (Cancel does not undo — the footer text says changes apply immediately). Escape closes.

Where a board's wording differs from the code's ("…" vs "...", shortened labels), the code's string wins unless this file names the change (e.g. "Audio…").

**Audio tab** (left column 664 wide, right 320, group boxes):
- DEVICE group: label column 130 right-aligned 12 #A9A9AF. Driver type: a popup (devicePopupW) of the device types JUCE offers ("Windows Audio", "Windows Audio (Exclusive Mode)", "Windows Audio (Low Latency Mode)", "ASIO"; the board's segmented control didn't fit four long names). Device: popup (340) + **Control panel** button (sliders icon) shown only if `device->hasControlPanel()`; it calls `showControlPanel()` then refreshes. Sample rate popup (140). Buffer size: segmented of the sizes the device offers (show at most the 5 common ones 32/64/128/256/480 plus the current if different; more in a popup). Latency: bar (in / out) + text "In 2.6 ms + Out 2.7 ms = 5.3 ms round trip · shown in the main window", round trip 700 #30C25A.
- ACTIVE CHANNELS group: Inputs / Outputs checklists; note "Which input is the guitar is chosen under Guitar input in the main window."
- WINDOWS LIVE TUNING · AUTOMATIC group (read-only ✓ / ✕ from `TuningReport` and `isAudioThreadProAudio()`): Power throttling off, High process priority, Pro Audio audio thread, Computer and screen kept awake; "Encore always starts muted, and a safety limiter protects the output."
- STATUS group (right): ✓ badge + driver + "device · 48 kHz · 64 samples"; key/value rows CPU, Overruns, Driver dropouts, Limiter, Memory, Latency (data from today's health line); **Reset counters**.
- TIP group: "Use 64 samples for the stage. If you hear clicks, go up one step — Encore shows dropouts here and in the System health widget on stage."
- Footer: "Changes apply immediately; audio restarts for less than a second when you change the device."

Implementation note: don't embed JUCE's stock `AudioDeviceSelectorComponent` look. Build the tab from the `AudioDeviceManager` API (types, devices, rates, buffer sizes, channels; `setAudioDeviceSetup`) so it looks like the board, keeping exactly what today's selector lets you change.

**MIDI tab** (`MidiSettings` restyled; columns 335 / 335 / 300):
- LISTEN TO: input checkboxes (unavailable devices #8E8E95).
- SEND CUE MESSAGES TO: output popup + help "Program and control changes each cue sends — to other gear. Set them per cue in Edit."
- MAPPINGS (full width of the first two columns): "This show has its own mappings (instead of this computer's)" checkbox on the header line; table header "Does" / "Footswitch / pedal" (10.5 / 700 #6E6E75); rows 31 px: action popup (200; menu as in `MidiSettings::makeActionMenu`: Next cue, Previous cue, Program recall, Stomp switch ▸ 1–8, Expression pedal ▸ 1–4, Mute, **Mute output ▸** this computer's outputs (M11; the row reads "Mute output: In-ear"; a name that isn't here tints the row amber 8 % and appends "· no output “Monitor wedge” here" in amber, target `m11-settings-midi-mute-output.png`), Tuner, Panic — the code still appends " (from milestone 7)" to Tuner and Panic; that suffix is stale and may be dropped), trigger text 12.5 #D5D5DA ("CC 64, any channel"), **Learn** (76) / **Cancel** (primary) while learning, with "Press the control now…" in amber, ✕ remove (22). Bottom: **+ Add mapping**, **Reset to defaults**, "Last received" + value field.
- HOW MAPPINGS WORK and DEFAULTS help groups (right column, text from the board).
- Footer: "Mappings save automatically to this computer (%APPDATA%\Encore), never into the show — unless you choose “This show”."

**Plugins tab** (milestone 10; `PluginSettings`, snapshot `settings-plugins.png`, no reference board yet: built per EXTENDING.md from the MIDI tab's pieces; tab icon `plug`). Opened from the tab strip, Add block → *Plugin* → *Find plugins…*, and the pre-show check's **Plugin settings…**:
- PLUGINS (where the MIDI tab has MAPPINGS, full height): table header "Name" / "Maker" / "Version" (column heads as MAPPINGS), 28 px rows, alternate rows `mappingRowAlt`; empty: "No plugins yet. Scan looks in the folders on the right." Bar: **Scan** (**Stop** while scanning), **Scan all again**, then the status ("Scanning 3 of 40: Shimmer.vst3", "Scan stopped", "12 plugins, 1 blocked").
- FOLDERS (right column, 320): one 26 px row per folder (click to select), bar: **+ Add folder…**, **Remove**, **Defaults**.
- BLOCKED (right, fills the rest): 44 px rows: file name, reason in amber caption ("Crashed while being scanned", "Didn't finish loading within 60 s while being scanned"), **Try again**; empty: "Nothing blocked".
- Footer: "Plugins belong to this computer. Each new one is tried in a separate process first, so a crash can't take Encore down."

Plugin blocks in Edit (§4.3): chain tile kind "Plugin"; block stage header "PLUGIN · <name>" with **Open plugin window…** in place of the file button, dot amber when not loaded or switched off by the crash guard; the gear placeholder ("Plugin · VST3") shows the first 8 parameters as knobs. Inspector BLOCK rows: Type "Plugin", Plugin (name · maker), Format ("VST3 · maker · v1.2"), Status ("Running", the load error, or the crash guard's reason in amber) with **Turn back on** / **Load again** when it applies, **Open plugin window…**; PARAMETERS lists the first 48 (values not typed; the plugin's own text), then "+ N more in the plugin window". Add block menu: a *Plugin* submenu by maker, "No plugins found" when empty, *Find plugins…*. The plugin's own window is a native window titled "<plugin> — <patch>" around the plugin's editor (a plain parameter list if it has none).

---

## 8. Pre-show check (F9, Show → Pre-show check…)

Target: `preshow-check.png`. Code: `PreShowCheckView`, `PreShowCheck`. `DialogFrame` 840 × 780 titled "Pre-show check".
- Summary band (≈ 80): 44 px status badge, summary 20 / 700 ("N problem(s) to fix before the show" / "Ready, with N thing(s) to look at" / "Ready for the show"), sub line 12 #A9A9AF ("1 problem · 4 to look at · 3 fine · checks again every second, so you can fix things and watch them turn green"), right: green "Live" dot + "F9". Band tint follows the worst status (red: #2A1E1E → #241C1D; amber and green equivalents at the same darkness).
- Rows grouped under "PROBLEMS" / "TO LOOK AT" / "FINE" (10 / 700 caps, red/amber/green): min 46 px, 22 px badge, title 13 / 600 (problems #FF8A80), detail 12 #A9A9AF, fix button right (primary on problems): Audio settings…, MIDI settings…, Plugin settings…, **Routing…** (closes the check, opens the Routing view), Save now, Reset counters, Unmute (master, or one output). Milestone 11 lines (target `m11-preshow-check.png`): an input or output name this computer hasn't, an output's channel the interface hasn't, a muted output, a patch that sends to nothing, outputs sharing a channel, paths that can't be lined up, and (all fine, more than the defaults) "Routing: 2 inputs, 3 outputs, all on this interface".
- Footer (48): "Worst first. Lines with a button can be fixed from here. The log is in Show → Open log folder."
- Re-checks every second (existing timer); rows update in place without rebuilding components when nothing changed.

---

## 9. Notices, banners, recovery

- Crash restart: notice "Encore restarted after an unexpected exit - back at cue <n name>" (+ ". MUTED: it happened again soon after, check before unmuting.") for 30 s; target `edit-recovered-show-menu.png` shows the bar.
- Reconnected: "Audio interface reconnected", 10 s.
- Interface lost: Stage §3.2 banner + health widget; Edit: red device line in the health pane.
- Go to: digits anywhere → notice "Go to cue 8_   (Enter to go, Esc to cancel)"; "There's no cue 14" for 4 s.

---

## 10. Menus (all `PopupMenu`, styled by the LookAndFeel; texts exactly as in code)

Use `PopupMenu::Item::shortcutKeyDescription` for shortcuts the code writes in brackets ("Save now (Ctrl+S)" → "Save now" + shortcut "Ctrl+S"; same for F9, G, Enter, Ctrl+Up/Down). Ticks are drawn by the LookAndFeel.

1. **Show**: New show… · Open show… | Save now (Ctrl+S) · Save a copy to… (USB stick, backup) | Show folder in Explorer · Kind of show ▸ (Band  (Set list) · Musical / theatre  (Cue list) · Worship  (Set list) · Solo  (Set list)) | Pre-show check… (F9) · Open log folder | Stage settings (this show) ▸ (Tuner mutes the output · Concert pitch ▸ A = 415 … 446 Hz · Panic ▸ Silence, clear tails, then come back by itself / Silence until panic is pressed again) | Open backups folder.
2. **Patch picker** (centre header): the show's patches, current ticked.
3. **Running order row (sidebar)**: Go to this song · Rename… · Patch ▸ · If the previous song uses the same patch ▸ (Keep playing as it is / Reset to its saved settings) | Recall with a program change… · MIDI out when this song starts… | Remove.
4. **Patch row**: Rename… · Duplicate · Fade in when switched to (20 ms) ▸ · Amp ring-out when switched away (150 ms) ▸ · Then let ring out ▸ (Delay and reverb ring out (lighter on CPU) / The whole patch rings out) | Delete… (disabled with one patch).
5. **Full list, item**: Go to this cue (G) · Rename (Enter) · Bar mark · Note · Patch… | Recall with a program change… · MIDI out when this cue starts… | Cut (skip in the show) / Restore (uncut) | Move up (Ctrl+Up) · Move down (Ctrl+Down) · Delete…
6. **Full list, section**: Rename · Kind ▸ (Act, Scene, Set, Song, Number, Section) · New cue at the start of this section | Move up (Ctrl+Up) · Move down (Ctrl+Down) · Delete…
7. **Layouts** (Layout: … ▾): section header (today "Edit layout"; design "Layouts in this show") · the show's layouts (current ticked; design adds "show's default" / "cue n only" notes right-aligned) | New layout (copy of this one)… · Rename… · Use as the show's default · Use for cue <n “name”> only / Cue <n>: back to the default layout | Delete this layout (danger; disabled when only one) · Reset to the built-in layout.
8. **Widget (right-click)**: section header = widget type · Text size ▸ (Small … Biggest) · Edit text… (Text only) · Duplicate · Bring to front · Remove.
9. **Add widget**: the 16 widget types (`describe (type)`).
10. **Chain block**: Move left · Move right | Stomp switch ▸ (None, Stomp 1–8) | Insert before ▸ · Insert after ▸ (block types) | Remove. **+ tile**: block types.
11. **Knob**: Expression pedal (heel = min, toe = max) ▸ (None, Expression 1–4).

---

## 11. Small dialogs (AlertWindow)

Rename (song/patch/layout/text), New show ("Name of the show (band, production, set…):", Create / Cancel), delete confirmations ("Delete \"Clean\"?" + "The patch is removed from this show. A backup of the show is kept."; "Delete cue 5 \"Title Song\"?"; "Delete the section \"Rooftop\" (its cues stay)?"), program change, MIDI out, errors ("Couldn't create the show", "Couldn't load <file>", "MIDI out not changed"). Keep them as `AlertWindow`s but drawn by the LookAndFeel (`drawAlertBox`, `getAlertWindowButtonHeight` 24, fonts, fields per DESIGN-SYSTEM): `DialogFrame` look at a compact size (min 360 wide), title in the title bar, message 12.5, text editors as inset fields, buttons right-aligned (the confirming button primary; destructive "Delete" uses danger text). File choosers stay native.

---

## 12. Parity map (today's control → where it is in the design)

| Today (`MainComponent` unless noted) | Design |
|---|---|
| `title` label "Encore" | logo in the toolbar |
| `showButton` "Show" | Show ▾ |
| `showName`, `saveState` | toolbar, after Show |
| `stageButton` "Stage" | mode switch: Stage |
| `tunerButton` | Tuner (Edit toolbar, Stage toolbar) |
| `panicButton` | PANIC (Edit toolbar); Panic widget on Stage |
| `midiSettingsButton` | Settings… (v3.2; opens the tab used last), MIDI tab |
| `audioSettingsButton` | Settings… (v3.2), Audio tab |
| `volume` slider | Out slider + dB field |
| `muteButton` MUTED/LIVE | MUTED/LIVE (Edit), Mute/Muted (Stage) |
| `setList` (+ Add, Remove, Up, Down, Full list) | sidebar running order pane |
| `patchList` (+ New, Duplicate, Delete) | sidebar Patches pane |
| `chainLabel` | centre header line + LCD |
| `problemsLabel` | centre header line, right, amber |
| `chainStrip` | Signal chain pane |
| `blockPanel` (title, power, cpu, file row, knobs, switches, status light) | Block stage pane header (title, CPU, Load…), gear placeholder (knobs, switches, LED, status light), inspector (type, model, format, stomp switch, parameters) |
| `editTuner` | tuner over the centre column |
| `cueEditor` | Full list |
| `inputLabel`, `inputChoice` | bottom-left pane (M11: the playing patch's input; picking it moved to the IN tile and the Routing view) |
| `inputMeter`, `outputMeter` | bottom-centre pane (M11: the input's bar on the left, a strip per output with M) |
| `routingButton` (M11) | centre header, Routing F7 → Routing view |
| chain IN / OUT tiles, split / merge (M11) | Signal chain pane; their stages `JackStage` and the merge plate in the block stage |
| `outputsPane` M (M11) | bottom-centre strips; Stage Outputs widget; MIDI "Mute output ▸" |
| `resetCountersButton` | health pane (and Settings → Audio status) |
| `healthStatus`, `deviceStatus`, `latencyStatus`, `systemStatus`, `warning` | health pane lines (+ tooltips with the full text); notices → notice bar |
| StageView `editViewButton`, `editLayoutButton` | mode switch Edit / Layout |
| StageView `lockStripButton` | toolbar lock button / LOCKED button (§3.1) and the Lock widget |
| StageView `noticeLabel` | stage strips (§3.2) |
| StageView `layoutsButton`, `addWidgetButton`, `hint`, `doneButton` | layout editor toolbar |
| StageView widget right-click | widget menu + widget inspector |
| `PreShowCheckView` | Pre-show check dialog |
| `MidiSettings` | Settings, MIDI tab |
| Audio `DialogWindow` with `AudioDeviceSelectorComponent` | Settings, Audio tab |
| `TunerDisplay` | tuner overlay / widget / Edit tuner |


## FX Units in Edit (added 3 Dec 2026, U1)

Each FX Unit has its package README with every target, word and state: `reference/fx-g7-README.md` (G7, Pedal EQ; U1), `reference/fx-gates-README.md` (S2 and X4; U2). The Studio EQ (U3) follows.

**G7 (Pedal EQ), block selected in Edit** (targets `fx-g7-*`):
- **Block header:** ● Pedal EQ · G7 · DSP only (or the capture's name; NOT HERE chip when it isn't on this computer; OFF chip when off) · Preset: <name> ▾ ("(edited)") · A | B · Curve · <n>% CPU · Load capture…
- **Block stage:** the curve (when shown) above the pedal, bottom-aligned, both centred; the pedal at 1.8, or min(1.8, (stage content height − 20 − 116 with the curve) / 210) to fit (1180 × 720: 0.96).
- **Inspector · Pedal EQ:** BLOCK: type line "FX Unit · Pedal EQ · G7", Preset, Q, Input, Character (+ Load capture…, Remove ×), Capture level (greyed when DSP only), Real pedal clipping, Supply (greyed while the clip isn't in the path), Quality, Stomp switch (label column 106) · PARAMETERS (value · pedal): 100 Hz … 6.4 kHz, Level with bars and EXP n / HOT chips · ASSIGNMENTS.
- **Chain tile:** 64 × 84, the static pedal at 0.4 with the tile treadle (G7 alone); selected outline, OFF chip.
- **Stage:** the stomp widget with the mini curve.
- **Add block menu:** today's effects as plain items, then FX UNITS with families (see DESIGN-SYSTEM, FX Units).
- **Presets:** the preset menu and its dialogs, user presets on this computer with a copy in the show (README §5).
- **Expression pedals:** right-click a fader or a curve point: the app's assign menu (README §6).
- **Keys** (decision 0071, an exception to 0025): a click on a fader or curve point gives it the keys (ring shown): ↑ ↓ 0.5 dB, Shift 0.1 dB, Page up/down 3 dB, Delete 0 dB, ← → the neighbour; Esc or a click elsewhere hands them back to the show. Never by Tab; the treadle and switches never take the keys.
- **Stage:** a G7 alone on its stomp draws the stomp widget 25 px taller with the mini curve.
- **Undo** (Edit history): "Move 800 Hz (Crunch · G7)", "Set Q to Wide (Crunch · G7)", "Pick preset “Scoop” (Crunch · G7)", "Switch to B (Crunch · G7)", "Copy A to B (Crunch · G7)", "Load capture “Buffer 9V” (Crunch · G7)", the full list in the README §7.

**S2 (Pedal Gate), block selected in Edit** (targets `fx-s2-*`):
- **Block header:** ● Pedal Gate · S2 (OFF; Link: leader off) · Preset ▾ · A | B · Display · <n>% CPU.
- **Block stage:** the gate display (600 × 112) above the pedal, 10 px apart, bottom-aligned; the pedal at 1.8, or min(1.8, (stage content height − 122) / 210) to fit (1180 × 720: 0.82).
- **Inspector · Pedal Gate:** BLOCK: type line "FX Unit · Pedal Gate · S2", Preset, Detect, Mode, Linked to (Followers on a leader; Shared, Own, Link on a follower), Noise floor, Stomp switch · PARAMETERS: Threshold, Decay (EXP n / LINK n chips) · ASSIGNMENTS.
- **Chain tile:** 64 × 84, static, the tile treadle (S2 alone); link mark; OFF. **Stage:** the stomp widget with the amber OPEN light.
- **Keys** (the G7's rule, decision 0071): a click on a knob gives it the keys (↑ ↓ 0.5, Shift 0.1); Esc or a click elsewhere hands them back. Never by Tab; the switches and the treadle never take the keys.

**X4 (Studio Gate), block selected in Edit** (targets `fx-x4-display-*`, `fx-x4-rack-*`):
- **Block header:** ● Studio Gate · X4 · <mode> (OFF; Look-ahead · 1.0 ms, amber over the limit; Link: leader off) · Preset ▾ · Look: Display | Rack (per computer) · A | B · <n>% CPU.
- **Display look:** a row of mode keys, the Smart curve pair (Smart), Key ▾ (the key menu), HP and LP fields, Listen (held), Look-ahead and its time; the history well with the transfer curve and GR meter beside it; the knob row (THRESH, RANGE, RATIO, ATTACK, HOLD, RELEASE, HYST, DET TIME) with Detector and Stereo. In a narrow stage the row wraps; at 720 px tall the mode's help line is hidden.
- **Rack look:** the 6U face at 1.0, scaled to fit (1180 × 720: 0.62).
- **Inspector · Studio Gate:** type line "FX Unit · Studio Gate · X4", Preset, Mode, Smart curve (Smart), Key (and the key's info line), Key filter, Look-ahead, Stereo, Linked to (Shared, Own, Link), Noise floor (Smart), Stomp switch · PARAMETERS (the code's names).
- **Chain tile:** RackTile `x4`, 151 × 84; link mark; OFF. **Stage:** the stomp widget with the OPEN light.
- **Keys** (the G7's rule): the knobs, the encoders, THRESHOLD and the Display look's threshold line take the keys from a click (↑ ↓, Shift for fine steps); Esc or a click elsewhere hands them back. Never by Tab; the rack keys, the mode keys, the key field and the menus are mouse-only.

**Add block menu at U2:** AMP & CAB · EQ, Delay (plain) · FX UNITS › Dynamics: Pedal Gate S2, Studio Gate X4, Gate pair (before + after amp)… · Filter & EQ: Pedal EQ G7 · Plugin ▸.
