# Rack layers (all units), 26 Nov 2026

`design/textures/render_rack.py` renders every rack unit with the shared parts (`design/RACK-GUIDELINE.md`). It replaces `render_rack_gate.py`, which is kept for the record; the X4 renders are byte-identical from both scripts.

Run: `python3 -I render_rack.py OUTDIR [UNIT,...]` (numpy, Pillow, scipy). The optional second argument renders only the units named (3 Dec: `x4` for the U2 package); the renders are unchanged.

| File | Render size | Shown at | What | Canvas asset |
|---|---|---|---|---|
| q24_face.png | 1728 × 954 | 864 × 477 | Q24 face, dark anodized [50, 52, 57]: slots, engraving, bezel and well, encoder shadows | /_blob/9856bf52848297f4435beff1b7d1c8fd |
| q24_tile.png | 604 × 336 | 151 × 84 | Q24 chain tile: black encoder caps, one LED housing (ON) | /_blob/c61674b470e55df0405caa5437693eff (first upload, with two housings: /_blob/c3b8e5dff74ae318375836d419fb97b4) |
| q24_fold.png | 472 × 192 | 236 × 96 | The Q24's OUTPUT fold-out plate, rounded on the left (it joins the LEVEL column) | /_blob/a37f7832b6dded482704eb43742cab05 |
| x4_face.png | 1728 × 954 | 864 × 477 | X4 face, deep blue-grey [56, 76, 104] | /_blob/01055cf52e0f95ffb638c7456b7edc8a |
| x4_tile.png | 604 × 336 | 151 × 84 | X4 chain tile: white caps, two LED housings (OPEN, ON) | /_blob/7905875afd11f8b7c1104d43b2e9b613 |
| rack_key_up.png / rack_key_down.png | 160 × 96 | 40 × 24 | The shared key caps (9-slice) | /_blob/03cf9446833ba06a739b614ceb6ce20e, /_blob/e97c7a7b815bc81ac94c9fbfc6e8e06d (the same files first uploaded as x4_key_*) |

**Encoder pictures (shared renders, not made here):**
- **Q24:** `knob_black.png`, canvas `/_blob/fcedbb37cd77ecddf6fd327767cb9fc9`.
- **X4:** `knob_silver.png`, canvas `/_blob/46b88817c59f483d826623fe4a514d3d`.

Both are in the repo as `Resources/ui/amp_sprites/knob_black.png` and `knob_silver.png` (160 × 160, pixel-identical to the canvas assets, checked 3 Dec).

`/_blob/abac315b…` is a black knob, despite having once been listed as "knobsilver".

## The X4 in the app (U2 package, 3 Dec)
`Resources/ui/fx/x4/` holds `x4_face.png`, `x4_tile.png`, `rack_key_up.png` and `rack_key_down.png`, pixel-identical to the canvas assets above (checked 3 Dec).
- **Face:** 2 device px per drawn px at 1.0.
- **Tile:** 4x.
- **Key caps:** drawn as a 9-slice: 24 / 20 art px slices, 6 / 5 CSS px borders.

Everything else on the rack is live UI: the print, the LED rings, the key LEDs, the readouts, the screen and the GR ladder. The geometry is in `docs/design/reference/geometry/fx-x4-rack-face.json`, the tokens in `theme::fx::x4`.
