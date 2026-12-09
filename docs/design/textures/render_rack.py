"""Encore racks: one renderer for every rack unit (RACK-GUIDELINE.md, Adrian 26 Nov: every rack looks consistent).
Shared by every unit (the guideline's SHARED list): the 6U frame (864 x 477, ears with six slots), the engraved key
strip and the engraved column for the dedicated big encoder, the screen bezel and well, the key caps (9-slice), the
chain tile's frame (151 x 84). Each unit's own: faceplate colour, encoder caps, the big encoder's ring colour.
Built on the pedal pipeline's helpers (render_pedal_geq.py: one top-left key light, height field -> normals -> shading).
Layers (OUT dir), per unit U in UNITS:
  U_face.png      864x477 @2x   the face
  U_tile.png      151x84  @4x   the chain tile (117x65 design scaled 1.2923) with the unit's encoder caps
  U_fold.png      236x96  @2x   only for units with a fold-out panel (Q24's OUTPUT): the panel plate
  rack_key_up.png / rack_key_down.png  40x24 @4x  the shared key caps (9-slice: border-image-slice 24 20 fill)
Usage: python3 -I render_rack.py OUTDIR
"""


import sys, os
import numpy as np
from PIL import Image
from scipy.ndimage import gaussian_filter

OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)

L = np.array([-0.42, -0.62, 0.66]); L /= np.linalg.norm(L)
V = np.array([0.0, 0.0, 1.0])
HV = L + V; HV /= np.linalg.norm(HV)


def pnoise(h, w, sy, sx, seed):
    r = np.random.default_rng(seed).standard_normal((h, w))
    fy = np.fft.fftfreq(h)[:, None]; fx = np.fft.fftfreq(w)[None, :]
    g = np.exp(-((fy * sy) ** 2 + (fx * sx) ** 2) * 2 * np.pi ** 2)
    n = np.real(np.fft.ifft2(np.fft.fft2(r) * g)); n -= n.mean()
    return n / (np.abs(n).max() + 1e-9)


def sd_rrect(X, Y, x0, y0, x1, y1, r):
    cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    bx, by = (x1 - x0) / 2, (y1 - y0) / 2
    qx = np.abs(X - cx) - bx + r
    qy = np.abs(Y - cy) - by + r
    out = np.hypot(np.maximum(qx, 0), np.maximum(qy, 0))
    return out + np.minimum(np.maximum(qx, qy), 0) - r


def round_profile(d, R):
    t = np.clip(d / R, 0, 1)
    return np.sqrt(1 - (1 - t) ** 2)


def shade(h, alb, ks, shin, S, Wc, Hc, chrome=None, ao_k=(0.09, 0.05), sparkle=None):
    hs = gaussian_filter(h, 0.5 * S)
    dy, dx = np.gradient(hs)
    n = np.dstack([-dx * S, -dy * S, np.ones_like(hs)]); n /= np.linalg.norm(n, axis=2, keepdims=True)
    diff = np.clip((n * L).sum(2), 0, 1)
    spec = np.clip((n * HV).sum(2), 0, 1) ** shin
    ao = np.clip(1 - ao_k[0] * (gaussian_filter(h, 3 * S) - h), 0.35, 1.08)
    ao2 = np.clip(1 - ao_k[1] * (gaussian_filter(h, 10 * S) - h), 0.5, 1.05)
    Y, X = np.mgrid[0:h.shape[0], 0:h.shape[1]] / S
    key = 1.14 - 0.22 * (X / Wc) - 0.30 * (Y / Hc)
    key += 0.10 * np.exp(-(((X - Wc * 0.3) / (Wc * 0.5)) ** 2 + ((Y - Hc * 0.2) / (Hc * 0.5)) ** 2))
    col = alb * (0.34 + 0.76 * diff)[..., None] * (ao * ao2 * key)[..., None] + (255 * ks * spec * key)[..., None]
    if sparkle is not None:
        col += (sparkle * spec ** 0.35 * key * 60)[..., None]
    return np.clip(col, 0, 255)


def save(name, col, alpha):
    rgba = np.dstack([col, np.clip(alpha, 0, 1) * 255]).astype(np.uint8)
    Image.fromarray(rgba, 'RGBA').save(os.path.join(OUT, name), optimize=True)
    print(name, rgba.shape[1], 'x', rgba.shape[0])


UNITS = {
    # unit: faceplate albedo, tile encoder cap albedo, big-encoder ring colour (tile), fold-out panel?
    'q24': {'base': [50, 52, 57], 'cap': [24, 25, 28], 'cap_ks': 0.35, 'cap_shin': 30, 'ring': [142, 145, 151], 'fold': True, 'leds': 1},    # dark anodized, black knurled encoders
    'x4':  {'base': [56, 76, 104], 'cap': [232, 234, 238], 'cap_ks': 0.45, 'cap_shin': 26, 'ring': [201, 160, 96], 'fold': False, 'leds': 2}, # deep blue-grey, white silver encoders
}
FACE = (0, 0, 864, 477, 3)
STRIP = (44, 54, 820, 94, 4)    # engraved box round the key strip
TCOL = (709, 370, 820, 469, 4)  # engraved column of the dedicated big encoder (open at the top)
SCREEN = (44, 104, 820, 370, 5)
EAR_SLOTS = [(8, y) for y in (26, 228, 430)] + [(840, y) for y in (26, 228, 430)]
ENCS = [(44 + 665 / 6 * (i + 0.5), 417, 23) for i in range(6)] + [(764.5, 407, 27)]
FOLD = (0, 0, 236, 96)          # the fold-out panel (rounded on the left only)


def engrave(X, Y, box, open_top=False):
    sd = sd_rrect(X, Y, *box)
    g = np.abs(sd) < 0.55
    if open_top:
        g &= Y > box[1] + 1.5
    return g


def plate(H, W, S, X, Y, base, seed):
    brush = pnoise(H, W, 0.18 * S, 60 * S, seed) + 0.5 * pnoise(H, W, 0.4 * S, 120 * S, seed + 1)
    alb = np.zeros((H, W, 3)); alb[:] = base
    alb *= (1 + 0.035 * brush + 0.02 * pnoise(H, W, 30 * S, 30 * S, seed + 2))[..., None]
    return brush, alb


def face(unit, S=2, seed=71):
    u = UNITS[unit]
    Wc, Hc = 864, 477
    W, H = Wc * S, Hc * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S
    sdf = sd_rrect(X, Y, *FACE)
    inb = sdf < 0
    alpha = np.clip(-sdf * S + 0.5, 0, 1)
    h = 6.0 * round_profile(-sdf, 2.5)
    brush, alb = plate(H, W, S, X, Y, u['base'], seed)
    h = h + np.where(inb, 0.012 * brush, 0)
    ks = np.full((H, W), 0.32); shin = np.full((H, W), 18.0)
    for x, y in EAR_SLOTS:
        sds = sd_rrect(X, Y, x, y, x + 16, y + 9, 4.5)
        m = sds < 0
        h = np.where(m, 0.5, h); alb[m] = [10, 11, 13]; ks[m] = 0
        rim = (sds >= 0) & (sds < 1.0)
        h = np.where(rim, 0.5 + 5.5 * (sds / 1.0), h)
    for box, ot in ((STRIP, False), (TCOL, True)):
        g = engrave(X, Y, box, ot)
        h = np.where(g, h - 0.6, h); alb[g] = alb[g] * 0.45
    sds = sd_rrect(X, Y, *SCREEN)
    well = sds < 0
    bez = (sds >= 0) & (sds < 3.5)
    h = np.where(bez, 1.5 + 4.5 * (sds / 3.5), h)
    h = np.where(well, 1.0, h)
    alb[bez] = alb[bez] * 0.55; alb[well] = [8, 9, 10]; ks[well] = 0.1
    sh = np.zeros((H, W))
    for cx, cy, r in ENCS:
        sh = np.maximum(sh, (np.hypot(X - cx - 2.5, Y - cy - 3.5) < r).astype(float))
    sh = gaussian_filter(sh, 3.0 * S)
    alb = alb * (1 - 0.5 * sh)[..., None]
    col = shade(h, alb, ks, shin, S, Wc, Hc)
    save(unit + '_face.png', col, alpha)


def fold(unit, S=2, seed=75):
    u = UNITS[unit]
    Wc, Hc = 236, 96
    W, H = Wc * S, Hc * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S
    sdf = sd_rrect(X, Y, 0, 0, Wc + 8, Hc, 4)
    sdf = np.maximum(sdf, X - Wc)
    alpha = np.clip(-sdf * S + 0.5, 0, 1)
    h = 4.0 * round_profile(-sd_rrect(X, Y, 0, 0, Wc + 8, Hc, 4), 2.0)
    brush, alb = plate(H, W, S, X, Y, u['base'], seed)
    h = h + 0.012 * brush
    ks = np.full((H, W), 0.32); shin = np.full((H, W), 18.0)
    col = shade(h, alb, ks, shin, S, Wc, Hc)
    save(unit + '_fold.png', col, alpha)


def key(name, down=False, S=4):
    Wc, Hc = 40, 24
    W, H = Wc * S, Hc * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S
    cap = (1.0, 1.0, Wc - 2.0, Hc - 2.5, 3.0) if not down else (1.0, 1.6, Wc - 2.0, Hc - 1.9, 3.0)
    sd = sd_rrect(X, Y, *cap)
    m = sd < 0
    top = 2.4 if not down else 1.3
    h = np.where(m, top * round_profile(-sd, 1.6) + 0.15 * round_profile(-sd, 6.0), 0)
    alb = np.zeros((H, W, 3)); alb[:] = [44, 46, 50] if not down else [34, 35, 38]
    ks = np.full((H, W), 0.30); shin = np.full((H, W), 20.0)
    col = shade(h, alb, ks, shin, S, Wc, Hc, ao_k=(0.06, 0.02))
    shad = gaussian_filter(np.roll(np.roll(m.astype(float), int((1.6 if not down else 0.6) * S), 0), int(0.8 * S), 1), 1.2 * S)
    a_cap = np.clip(-sd * S + 0.5, 0, 1)
    a = np.maximum(a_cap, 0.55 * shad * (1 - a_cap))
    col = (col * a_cap[..., None]).astype(np.uint8)
    save(name, col, a)


def tile(unit, S=4, seed=73):
    u = UNITS[unit]
    k = 1.2923
    Wc, Hc = 151, 84
    W, H = Wc * S, Hc * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S
    uu, vv = X / k, Y / k
    sdf = sd_rrect(uu, vv, 0, 0, 117, 65, 2) * k
    inb = sdf < 0
    alpha = np.clip(-sdf * S + 0.5, 0, 1)
    h = 4.0 * round_profile(-sdf, 1.6)
    brush = pnoise(H, W, 0.15 * S, 30 * S, seed)
    h = h + np.where(inb, 0.01 * brush, 0)
    alb = np.zeros((H, W, 3)); alb[:] = u['base']
    alb *= (1 + 0.035 * brush)[..., None]
    ks = np.full((H, W), 0.32); shin = np.full((H, W), 18.0)
    for x, y in ((1.5, 5), (1.5, 57), (111.5, 5), (111.5, 57)):
        m = sd_rrect(uu, vv, x, y, x + 4, y + 2.5, 1.2) < 0
        h = np.where(m, 0.3, h); alb[m] = [10, 11, 13]; ks[m] = 0
    sds = sd_rrect(uu, vv, 7, 13, 110, 46, 1.5) * k
    well = sds < 0; bez = (sds >= 0) & (sds < 1.6)
    h = np.where(bez, 1.0 + 3.0 * sds / 1.6, h); h = np.where(well, 0.8, h)
    alb[bez] = alb[bez] * 0.55; alb[well] = [8, 9, 10]; ks[well] = 0.1
    for x in (101, 89)[:u['leds']]:   # LED housings, 9 x 5: ON (right), and the unit's own second indicator (X4: OPEN)
        m = sd_rrect(uu, vv, x, 5, x + 9, 10, 1) < 0
        h = np.where(m, 3.6, h); alb[m] = [36, 37, 40]
    for i in range(7):             # encoder caps, the last (the dedicated big encoder) larger with its ring colour
        cx, cy, r = 7 + 103 / 7 * (i + 0.5), 55, (4.0 if i == 6 else 3.25)
        d = np.hypot(uu - cx, vv - cy)
        m = d < r
        h = np.where(m, 4.0 + 2.2 * np.sqrt(np.clip(1 - (d / r) ** 2, 0, 1)), h)
        alb[m] = u['cap']; ks[m] = u['cap_ks']; shin[m] = u['cap_shin']
        if i == 6:
            ring = (d >= r) & (d < r + 0.5)
            alb[ring] = u['ring']
    col = shade(h, alb, ks, shin, S, Wc, Hc)
    save(unit + '_tile.png', col, alpha)


ONLY = sys.argv[2].split(',') if len(sys.argv) > 2 else list(UNITS)
for unit in ONLY:
    face(unit)
    tile(unit)
    if UNITS[unit]['fold']:
        fold(unit)
key('rack_key_up.png')
key('rack_key_down.png', down=True)
