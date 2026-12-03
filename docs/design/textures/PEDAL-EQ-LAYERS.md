# Encore — Pedal EQ (G7) layers

Pre-rendered parts for the Pedal EQ, made 26 Nov 2026 after Adrian found the CSS-drawn pedal "PNG junk" next to the amps. Same method and light as `TEXTURES.md` and `AMP-BUILDER-LAYERS.md`: procedural Python (numpy + Pillow + scipy), one key light from the top-left (−0.42, −0.62, 0.66), viewer straight on. Never delete or overwrite a texture without keeping the previous one.

## How they are made
1. `python3 -I render_pedal_geq.py OUTDIR` (this folder), about 4 s: body, treadle renders, caps, slide switches, LEDs (and the unused toggles).
2. `render_pedal_geq_layers.py` (U1 package, 3 Dec), in headless Chrome from the Pedal component itself, so the runtime art is exactly what the approved board draws: the print layer, the treadle frames, the chain tile's treadle and the cast shadow. Usage is in the script's header (it needs `docs/design/tools/dcrender.py`, `docs/design/boards/fx/Pedal.dc.html`, Playwright with Chrome and Inter).

**Pixel density (U1):** 4x of the face's CSS px. The rule is the amp parts' (`AMP-BUILDER-LAYERS.md`): 2 device px per drawn px at the size the block stage draws it. The G7 is drawn at 1.8, so 3.6x is needed, rounded up to 4x. PNG, because every layer has alpha.

**Look (Adrian, 26 Nov):**
- textured **silver powder coat**;
- **black silkscreen print in Inter caps** (the amp-face rule: Inter caps only, no mono or novelty fonts);
- **black fader caps with a white index line**;
- rendered **mini slide switches** for Q and Input (Adrian, 26 Nov: the slide switches of the first face were better than the amp's bat toggles, which were tried first and dropped).

**Layout** (the Pedal component's 160 × 210 CSS px; the renders and the component must agree):

| Part | Where |
|---|---|
| Enclosure | (0, 0)–(160, 210), corner radius 10, a 7 px die-cast rounded edge |
| Slider plate (recessed 1.6 px, dark-grey anodized, fine vertical brushing) | (15, 42)–(145, 128), radius 3. The 15 px margins on both sides hold the dB scale (pass 3, 26 Nov: Adrian found the 3.8 px scale too small and cramped) |
| Slots (8) | x = 25.75 + 15.5 k, k = 0…7; travel y 48–122; the slot itself runs y 45.5–124.5 with rounded ends |
| Cap positions | centre x as the slot; y = 85 − dB / 15 × 32.56 (0 dB at y 85, ±15 dB = ±32.56 px). Cap image 19 × 16 CSS px, drawn at (cx − 9.5, cy − 8) |
| Power LED | chrome bezel centre (80, 17), outer radius 4.2. U1: the LED is the rendered `geq_led_red_on/off.png` (46 × 46, drawn at (57, −6)); it was a CSS dot with a glow |
| **HOT LED (U1, 3 Dec)** | Adrian: "Amber LED on the face". Chrome bezel centre (104, 14), outer radius 3.0, rendered into the body. LED `geq_led_amber_on/off.png` (36 × 36, drawn at (86, −4)). HOT printed under it (4 px, ExtraBold, tracked 0.08 em, top 18.4) |
| Slide switches | Q at (15, 9), Input at (136, 9), 9 × 15 CSS px; nub up / centre / down |
| Treadle | See "The treadle's passes" below. Pass 9 is current: its own layer, (0.6, 133)–(159.4, 209.6), radius 9.6, hinge at y 131. Black ribbed rubber pad (14, 168)–(146, 199), radius 3. No footswitch image; the other pedals keep the shared `footswitch.png` until their modules are reworked |
| Print (Inter caps, #1B1C1F, text-shadow 0 0.3 px white 25 %) | See "Print" below. U1: it's the rendered `geq_print.png` for the face, and inside the treadle frames for the treadle |

**The treadle's passes** (✅ Adrian 26 Nov: "Full-width treadle", G7 only for now):
- **Pass 7:** a flush plate (5, 134)–(155, 206) inside a frame of body metal.
- **Pass 8** (Adrian: pass 7 "feels more like an insert"):
  - the plate runs to the pedal's outer edges, so it is the front of the pedal and the body only shows above the hinge;
  - it stands 3.4 px proud and rises a little towards the player (tilt 0.06);
  - a crisp 1.6 px bevel, a 1 px hinge gap along its top edge, a thin contact line elsewhere;
  - a soft shadow down and to the right.
- **Pass 9** (Adrian: "better but still not quite it"):
  - the treadle is **its own layer and a real button**: it dips while held and toggles on/off on release; Enter or Space toggles too;
  - the body rounds down into a real hinge gap, with the enclosure's dark floor showing;
  - the treadle has a deeper front face, so two separate parts meet at the hinge.

**Print:**
- toggle labels CLASSIC / Q / WIDE and BOOST / INPUT / PAD;
- **HOT** (U1);
- band labels 100 … 6.4K, LEVEL at y 34;
- the scale +15 / 0 / −15 at 5.4 px, **left of the plate only** (centred at x 7.5; Adrian, 26 Nov: no second scale on the right);
- **dB marks between the slots** at x = 18 + 15.5 k: 0 dB 5 px wide at 60 % white, ±5 / ±10 / ±15 dB 2.6 px at 28 % (Adrian, 26 Nov: more visual guidance);
- a **centred name stack** on the treadle, above the rubber pad (✅ Adrian, 26 Nov):
  - the Encore wordmark, an inlined SVG at a fixed 37.6 × 6.5 px, top 138 (the shared Logo component drew it larger on the pedal face and it overlapped G7, so the face carries its own copy of the paths);
  - **G7**, 11 px ExtraBold, top 146;
  - GRAPHIC EQUALIZER, 5.4 px Bold, tracked 0.22 em, top 158.5;
- **chain tile only (U1, Adrian, 3 Dec):** the treadle shows **G7 alone at 17 px** (top 141). At 64 × 84 the wordmark and GRAPHIC EQUALIZER were 2 px grey lines.

## The files
| File | Size | Show at (CSS) | What | Asset URL in the modules canvas |
|---|---|---|---|---|
| **geq_body.png (U1, current)** | 640 × 840 | 160 × 210 | Pass 9 plus the **HOT LED bezel** at (104, 14). Bit for bit pass 9 elsewhere | /_blob/aa640bb6168ac0885a5258c3c300887b |
| **geq_print.png (U1)** | 640 × 840 | 160 × 210 | The face print, transparent elsewhere (Chrome render of the component's print) | (runtime only; the board draws it as text) |
| **geq_led_red_on.png / _off.png (U1)** | 184 × 184 | 46 × 46 | Power LED, lens r 2.6: lit = core #FFD2CC → #FF3B30 → #A3140C with the board's glow (two halos, 10 px and 18 px at 50 %); unlit = #6A2A24 → #3A0F0B. Specular dot from the key light | /_blob/9dfe3ade62d201edc70e3d1f484a007a · /_blob/861fa0a0a9db4db5e63ac2566ba1cbd4 |
| **geq_led_amber_on.png / _off.png (U1)** | 144 × 144 | 36 × 36 | HOT LED, lens r 1.8: lit = #FFF1D6 → #FFB340 → #A8620A, glow 8 px and 14 px at 50 % (as the S2's OPEN LED); unlit #4A3A22 → #1E160B | /_blob/eef4ede7a877b0335139ddf23973b864 · /_blob/0705d183817fac0882de13b386bf60d7 |
| **geq_treadle_strip.png (U1)** | 640 × 7056 | 160 × 84 per frame | 21 frames of the resting treadle with its print and drop shadow (0 1.8 px 1.4 px, 60 %), tilted on the hinge (y 131) at +1.0 − 0.5 k degrees, perspective 220 px. Frame rows are face y 128–212 | (runtime only) |
| **geq_treadle_down_strip.png (U1)** | 640 × 7056 | 160 × 84 per frame | The same with the pressed render and the pressed shadow (0 0.2 px 0.3 px, 60 %) | (runtime only) |
| **geq_treadle_tile.png (U1)** | 640 × 336 | 160 × 84 | The chain tile's treadle: flat, resting shadow, G7 alone at 17 px | (runtime only; the board draws it as the Pedal's static treadle) |
| **geq_shadow.png (U1)** | 896 × 1096 | 224 × 274, at (−32, −32) | The pedal's cast shadow on the block stage: the board's drop-shadow(0 10px 9px 60 %) drop-shadow(0 2px 2px 50 %) of the body and treadle outline, the pedal cut out | (runtime only) |
| geq_body.png (pass 9, kept as geq_body_pass9.png) | 640 × 840 | 160 × 210 | The body only: under the treadle the enclosure's dark floor, and the body's own edge rounds down (lip, radius 1.8) into a 1.3 px hinge gap | /_blob/a6fdbd01622a3cc545de095ac6d50b4c |
| geq_treadle.png (pass 9) | 640 × 840 | 160 × 210 | The treadle as its own layer, transparent elsewhere: 3.4 px proud, rising towards the player, 1.6 px bevel on top and sides, a deeper front face (3.4 px), ribbed rubber pad. Since U1 it's the source of the strips, not a runtime file | /_blob/0b3c90c67111ae32e96bc9e35a62ab06 |
| geq_treadle_down.png (pass 10) | 640 × 840 | 160 × 210 | Pressed, pivoted down on the hinge (Adrian: "make it move way more"): 1.8 px proud at the hinge, the front lower (tilt −0.05), front face almost gone, 14 % darker. The board (pass 11; Adrian: the squash "is just shrinking, not going up and down") tilts it with perspective(220px) rotateX(−9deg) from the hinge, shadow down to 0.2 px; down in 55 ms, back in 160 ms with a slight overshoot. Since U1 it's the source of the pressed strip | /_blob/ec927344d1044deaa6da140ddce11b10 |
| geq_treadle_down.png (pass 9, kept as geq_treadle_down_pass9.png) | 640 × 840 | 160 × 210 | Pressed: 2.5 px proud, level, shallower front face, 5 % darker | /_blob/8c3def2d8ab0d3f395f508c61cdda54d |
| geq_body.png (pass 8, kept as geq_body_pass8.png; treadle baked in) | 640 × 840 | 160 × 210 | Treadle raised and run out to the edges | /_blob/1a46bdde0a23ff26af65ad4e305d3751 |
| geq_body.png (pass 7, kept as geq_body_pass7.png) | 640 × 840 | 160 × 210 | Footswitch replaced by a full-width treadle with a ribbed rubber pad (Adrian, 26 Nov: the footswitch "looks and feels weird") | /_blob/ed5bcc7879e1420b0199f76a4e81f855 |
| geq_body.png (pass 6, kept as geq_body_pass6.png) | 640 × 840 | 160 × 210 | As pass 5, with the footswitch boss lower and smaller (centre (80, 185), radius 19) to make room for the centred name stack | /_blob/66fe4cb450abb421ac05cc58a0177d6d |
| geq_body.png (pass 5, kept) | 640 × 840 | 160 × 210 | As pass 4, plus a soft **inner shadow** along the plate's top and left edges and slots that **end inside the plate** | /_blob/d0c825120b3110e8330b4fb467281af5 |
| geq_body.png (pass 4, kept) | 640 × 840 | 160 × 210 | Silver powder coat, rounded die-cast edge, recessed **dark-grey anodized** slider plate with 8 slots, LED bezel, footswitch boss (Adrian: "can't really see the faders" on the near-black plate) | /_blob/a64ba92fc55bd333b6c4710c7e486a4d |
| geq_body.png (pass 3, kept) | 640 × 840 | 160 × 210 | Same with a near-black plate | /_blob/9662158a59ad4a4a0861c6e261d30e11 |
| geq_body.png (pass 2, kept) | 640 × 840 | 160 × 210 | Same, plate 9–151 with slots at 20.5 + 17 k | /_blob/8158818dc63c96655a278e1cb46193ef |
| geq_cap_white.png (pass 3, current) | 76 × 64 | 19 × 16 | Black fader cap with finger dip, crisper lit bevel, white index line, baked cast shadow | /_blob/99088608f821ba62aee61cdc92127332 |
| geq_cap_white.png (pass 2, kept) | 76 × 64 | 19 × 16 | Earlier cap, softer bevel and shadow | /_blob/8c73e54a3e3d39545dc473c5c8cacea5 |
| geq_cap_amber.png (current) | 76 × 64 | 19 × 16 | Same, amber line (the Level slider) | /_blob/18949e5a1dfb417f1fee4c0a2cf078fa |
| geq_cap_amber.png (pass 2, kept) | 76 × 64 | 19 × 16 | | /_blob/c80f86568a9c3d0bbee2c718b675b69f |
| geq_cap_blue.png (current) | 76 × 64 | 19 × 16 | Same, blue line (a slider on an expression pedal) | /_blob/bbcaf54330511d350c3a6343a4e0755c |
| geq_cap_blue.png (pass 2, kept) | 76 × 64 | 19 × 16 | | /_blob/cf59b85792fff6ea1b6628a11a6a39a7 |
| geq_slide_up.png | 36 × 60 | 9 × 15 | Mini slide switch: satin-steel bezel, black slot, knurled metal nub at the top | /_blob/7cb02201d7aba2f99105a799ac30414b |
| geq_slide_mid.png | 36 × 60 | 9 × 15 | Same, nub in the centre (3-way Input: Normal) | /_blob/d6fca47b43d1b04d30025689761aa80f |
| geq_slide_down.png | 36 × 60 | 9 × 15 | Same, nub at the bottom | /_blob/89cd43f0e6d805e02e7e031ae4a03612 |
| geq_toggle_up / _mid / _down.png | 48 × 84 | 12 × 21 | Kept, not used: the amp's bat-handle toggle | /_blob/b7937e030a29b2c73963400fd6e05b87 · /_blob/b96bb04ffa4bb8883e93489eb36ab1b9 · /_blob/aa97fb50e2f0a55693180d469d694923 |

**Checked (3 Dec):**
- The script reproduces the canvas's pass 9/10/3 parts bit for bit, except the body around the new HOT bezel (x 100–108, y 10–18).
- Body + print + treadle frame 2 (0°) match Chrome drawing the board within 19/255; the difference is only in the last 7 px of the treadle's shadow.

Asset URLs belong to the canvas "Encore — native modules (mockups)" (https://claude.ai/artifact/P3DH2ffxoXaarTQM9YNgEY).

**For the app:** the runtime set is in `Resources/ui/fx/g7/`:
- body, print, shadow;
- the three caps and the three slide switches;
- the four LEDs;
- the two treadle strips and the tile treadle.

The layer order and every position are in `docs/design/reference/geometry/fx-g7-face.json` and `fx-g7-README.md` §2.

## Next
The other pedals (Gate, Delay, Drive, Boost, Chorus, Reverb, Compressor) are still the older CSS-drawn faces. Proposed: each gets the same treatment when its module is redone. The S2 (Pedal Gate) already has its renders (`PEDAL-GATE-LAYERS.md`) and gets its runtime set with U2.
