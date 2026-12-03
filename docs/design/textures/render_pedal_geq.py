"""Pre-rendered Pedal EQ (G7) parts for Encore, on the same light as render_amp.py.
Usage: python3 -I render_pedal_geq.py OUTDIR

Geometry is in the Pedal component's CSS px (the shared 160 x 210 pedal box); rendering at S x.
Parts (all RGBA PNG):
  geq_body.png         160x210 @4x  die-cast enclosure, textured silver powder coat, recessed black slider plate with 8 slots,
                                     LED bezel, HOT LED bezel (U1 package, 3 Dec), the dark floor and the body's lip at the treadle
                                     (pass 9; the treadle was baked in at passes 7-8, a footswitch boss until pass 6);
  geq_treadle.png      160x210 @4x  pass 9: the treadle as its own layer (transparent elsewhere), resting
  geq_treadle_down.png 160x210 @4x  the same, pressed: pivoted down on the hinge (front lower), darker (pass 10)
  print and moving parts are overlays (print: render_pedal_geq_layers.py)
  geq_cap_white.png     13x10  @4x  black fader cap, white index line
  geq_cap_amber.png     13x10  @4x  same, amber line (Level)
  geq_cap_blue.png      13x10  @4x  same, blue line (slider on an expression pedal)
  geq_toggle_{up,mid,down}.png 12x21 @4x the amp's bat-handle toggle (render_toggle.py), plus a centre position (kept, not used: Adrian prefers the slide switches)
  geq_slide_{up,mid,down}.png   9x15  @4x mini slide switch: steel bezel, black slot, knurled nub (Q: up/down, Input: up/mid/down)
  geq_led_{red,amber}_{on,off}.png  @4x LED lenses (U1 package, 3 Dec): red = power (lens 5.2 px), amber = HOT (lens 3.6 px);
                                     lit ones carry their glow, so the image is bigger than the lens (see PEDAL-EQ-LAYERS.md)
Light: key from the top-left (-0.42, -0.62, 0.66), viewer straight on (TEXTURES.md).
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

# Face layout (CSS px) shared with the Pedal component (keep in sync):
BOX = (0, 0, 160, 210, 10)                  # enclosure outline, corner radius
WIN = (15, 42, 145, 128, 3)                 # slider plate recess (pass 3: 15 px margins both sides for the dB scale)
SLOT_X0, SLOT_DX = 25.75, 15.5              # slot centres: 25.75 + 15.5 k, k = 0..7
SLOT_Y = (48.0, 122.0)                      # slot travel (cap centres move inside)
LED = (80.0, 17.0, 4.2)                     # LED bezel centre and outer radius
HOT = (104.0, 14.0, 3.0)                    # U1 (Adrian, 3 Dec: "Amber LED on the face"): HOT clip LED bezel, HOT printed under it
# FOOT = (80.0, 185.0, 19.0)                # pass 6 footswitch boss (replaced in pass 7)
# TREADLE = (5.0, 134.0, 155.0, 206.0, 6.0) # pass 7: flush, read as an inlay
TREADLE = (0.6, 133.0, 159.4, 209.6, 9.6)   # pass 8 (Adrian, 26 Nov: "more like an insert"): runs to the pedal's outer edges (it IS the front of the pedal), stands proud, casts a shadow; the body only shows above the hinge
TREADLE_UP = 3.4                            # how far the treadle stands above the body (CSS px)
HINGE_GAP = 1.3                             # pass 9: the gap between body and treadle; the body's own lip rounds down into it
LIP = 1.8                                   # radius of the body's lip at the gap
FLOOR = 2.5                                 # the dark floor seen through the gap (the inside of the enclosure)
TREADLE_TILT = 0.06                         # its top rises towards the player (front edge higher), so it catches more of the top light
SEAM = 0.9                                  # gap round the treadle
RUBBER = (14.0, 168.0, 146.0, 199.0, 3.0)   # black rubber pad on the treadle; the name stack sits above it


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


def chrome_env(n):
    R = np.dstack([2 * n[..., 2] * n[..., 0], 2 * n[..., 2] * n[..., 1], 2 * n[..., 2] ** 2 - 1])
    up = -R[..., 1] - 0.35 * R[..., 0]
    e = np.interp(up, [-1, -0.25, -0.05, 0.08, 0.3, 1], [110, 90, 30, 150, 245, 255])
    return np.dstack([e * 0.97, e * 0.99, e * 1.03])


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
    if chrome is not None:
        ch = chrome_env(n) * (ao * (0.85 + 0.25 * key))[..., None]
        col = np.where(chrome[..., None], ch, col)
    return np.clip(col, 0, 255)


def save(name, col, alpha):
    rgba = np.dstack([col, np.clip(alpha, 0, 1) * 255]).astype(np.uint8)
    Image.fromarray(rgba, 'RGBA').save(os.path.join(OUT, name), optimize=True)
    print(name, rgba.shape[1], 'x', rgba.shape[0])


def bezel(X, Y, h, alb, ks, shin, sparkle, chrome, spec):
    """A chrome LED ring standing 1.2 px proud with a dark well in the middle (the LED itself is an overlay)."""
    lx, ly, lr = spec
    d = np.hypot(X - lx, Y - ly)
    ring = (d < lr) & (d > lr - 1.6)
    well = d <= lr - 1.6
    h = np.where(ring, 10.0 + 1.2 * np.sqrt(np.clip(1 - ((d - (lr - 0.8)) / 0.8) ** 2, 0, 1)), h)
    h = np.where(well, 9.4, h)
    chrome |= ring
    alb[well] = [20, 8, 8]; ks[well] = 0.5; shin[well] = 40; sparkle[well | ring] = 0
    return h


def body(S=4, seed=31):
    Wc, Hc = 160, 210
    W, H = Wc * S, Hc * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S
    sdb = sd_rrect(X, Y, *BOX)
    inb = sdb < 0
    alpha = np.clip(-sdb * S + 0.5, 0, 1)                     # anti-aliased outline
    # die-cast: a big rounded edge (7 px) into the flat top
    h = 10.0 * round_profile(-sdb, 7.0)
    # textured powder coat: orange peel (two scales) + a little long-wave waviness
    peel = 0.035 * pnoise(H, W, 0.55 * S, 0.55 * S, seed) + 0.02 * pnoise(H, W, 0.25 * S, 0.25 * S, seed + 1) + 0.03 * pnoise(H, W, 30 * S, 30 * S, seed + 2)
    h = h + np.where(inb, peel, 0)
    alb = np.zeros((H, W, 3)); alb[:] = [178, 182, 188]       # silver powder coat
    alb *= (1 + 0.025 * pnoise(H, W, 12 * S, 12 * S, seed + 3))[..., None]
    ks = np.full((H, W), 0.30); shin = np.full((H, W), 14.0)   # satin
    flake = np.random.default_rng(seed + 4).random((H, W))
    sparkle = np.where(flake > 0.985, (flake - 0.985) / 0.015, 0.0) * inb   # fine metallic fleck in silver powder

    # slider plate: recessed 1.6 px, black anodized, fine vertical brushing; 8 slots cut into it
    sdw = sd_rrect(X, Y, *WIN)
    wm = sdw < 0
    lip = round_profile(-sdw, 1.2)
    h = np.where(wm, 10.0 - 1.6 + 0.0 * lip, h)
    # a soft chamfer from the coat down to the plate
    ch = (sdw >= 0) & (sdw < 1.4)
    h = np.where(ch, 10.0 - 1.6 * (1 - sdw / 1.4) + np.where(inb, peel, 0) * (sdw / 1.4), h)
    brush = 0.6 * pnoise(H, W, 60 * S, 0.25 * S, seed + 5)
    alb[wm] = (np.array([58, 60, 65])[None, :] * (1 + 0.10 * brush[wm])[:, None])   # pass 4: dark-grey anodized, so the black caps stand out
    ks[wm] = 0.28; shin[wm] = 22; sparkle[wm] = 0
    h = np.where(wm, h + 0.04 * brush, h)
    for k in range(8):
        cx = SLOT_X0 + SLOT_DX * k
        sds = sd_rrect(X, Y, cx - 0.8, SLOT_Y[0] - 2.5, cx + 0.8, SLOT_Y[1] + 2.5, 0.8)   # pass 5: slots end inside the plate
        sm = sds < 0
        h = np.where(sm, 10.0 - 1.6 - 0.5, h)
        alb[sm] = [8, 8, 9]; ks[sm] = 0.0

    # pass 5: inner shadow cast by the plate's raised surround (top-left light -> shadow on the top and left inner edges)
    wall = (~wm).astype(float)
    wall_s = np.roll(np.roll(wall, int(4.0 * S), 0), int(2.8 * S), 1)
    plate_shadow = gaussian_filter(np.maximum(wall, wall_s), 2.6 * S)
    # and a soft occlusion all round the edge (the plate sits 1.6 px down)
    plate_ao = gaussian_filter(wall, 3.0 * S)
    shade_k = np.clip(1 - 0.85 * plate_shadow - 0.35 * plate_ao, 0.12, 1)
    alb[wm] = alb[wm] * shade_k[wm][:, None]
    # LED bezels: power (pass 1) and HOT (U1, 3 Dec)
    chrome = np.zeros((H, W), bool)
    h = bezel(X, Y, h, alb, ks, shin, sparkle, chrome, LED)
    h = bezel(X, Y, h, alb, ks, shin, sparkle, chrome, HOT)

    # pass 9: the treadle is its own layer (treadle()); the body under it is the enclosure's dark floor,
    # and the body's own edge rounds down into the hinge gap, so two separate parts meet there
    sdt = sd_rrect(X, Y, *TREADLE)
    sde = sdt - HINGE_GAP                      # body edge = treadle outline grown by the gap
    tm = sde < 0
    h = np.where(tm, FLOOR, h)
    alb[tm] = [16, 16, 18]; ks[tm] = 0.02; sparkle[tm] = 0
    lip = (sde >= 0) & (sde < LIP) & inb
    h = np.where(lip, FLOOR + (h - FLOOR) * round_profile(sde, LIP), h)

    col = shade(h, alb, ks, shin, S, Wc, Hc, chrome=chrome, sparkle=sparkle)
    save('geq_body.png', col, alpha)


def smoothstep(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def treadle(name, pressed=False, S=4, seed=31):
    """pass 9: the treadle as a separate 160 x 210 layer (transparent outside it), resting or pressed.
    A die-cast slab: crisp 1.6 px bevel on the top and sides, a deeper front face (3.4 px) towards the player,
    a slight rise towards the front, the ribbed rubber pad. Pressed: lower, level, a touch darker."""
    Wc, Hc = 160, 210
    W, H = Wc * S, Hc * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S
    sdt = sd_rrect(X, Y, *TREADLE)
    tm = sdt < 0
    alpha = np.clip(-sdt * S + 0.5, 0, 1)
    peel = 0.035 * pnoise(H, W, 0.55 * S, 0.55 * S, seed) + 0.02 * pnoise(H, W, 0.25 * S, 0.25 * S, seed + 1) + 0.03 * pnoise(H, W, 30 * S, 30 * S, seed + 2)
    # pass 10 (Adrian: "make it move way more"): pressed = pivoted down on the hinge: front lower than the back,
    # so the plate faces away from the top light and goes darker; the front face almost disappears
    up = TREADLE_UP - (1.6 if pressed else 0.0)
    tilt = (-0.05 if pressed else TREADLE_TILT) * (Y - TREADLE[1])
    edge = 1.6 + (1.8 if not pressed else 0.4) * smoothstep(Y, TREADLE[3] - 9, TREADLE[3] - 2)   # deeper front face at rest
    h = 10.0 + (up + tilt) * round_profile(-sdt, edge) + peel
    alb = np.zeros((H, W, 3)); alb[:] = [178, 182, 188]
    alb *= (1 + 0.025 * pnoise(H, W, 12 * S, 12 * S, seed + 3))[..., None]
    if pressed:
        alb *= 0.86
    ks = np.full((H, W), 0.34); shin = np.full((H, W), 16.0)
    flake = np.random.default_rng(seed + 4).random((H, W))
    sparkle = np.where(flake > 0.985, (flake - 0.985) / 0.015, 0.0) * tm
    sdr = sd_rrect(X, Y, *RUBBER)
    rm = sdr < 0
    ribs = 0.45 * np.clip(np.sin((Y - RUBBER[1] - 1.1) * 2 * np.pi / 2.2), 0, 1) ** 0.6
    grain = 0.03 * pnoise(H, W, 0.3 * S, 0.3 * S, seed + 6)
    top = 10.0 + up + tilt
    h = np.where(rm, top + 0.8 * round_profile(-sdr, 1.2) + ribs * round_profile(-sdr, 2.0) + grain, h)
    alb[rm] = [34, 34, 36]; ks[rm] = 0.10; shin[rm] = 8; sparkle[rm] = 0
    # the slab's outer edge meets air, not body: keep the height falling to the floor so the bevel shades fully
    h = np.where(tm, h, FLOOR)
    col = shade(h, alb, ks, shin, S, Wc, Hc, sparkle=sparkle, ao_k=(0.04, 0.02))
    save(name, col, alpha)


def cap(name, line_rgb, S=4, seed=41):
    Wc, Hc = 13, 10
    pad = 3                                                 # room for the cast shadow
    W, H = (Wc + 2 * pad) * S, (Hc + 2 * pad) * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S - pad
    sd = sd_rrect(X, Y, 0, 0, Wc, Hc, 1.6)
    m = sd < 0
    h = np.where(m, 5.0 * round_profile(-sd, 2.2), 0)
    # finger dip across the top, like a real fader cap
    h = h - np.where(m, 0.9 * np.exp(-((Y - Hc / 2) / 2.2) ** 2), 0)
    alb = np.zeros((H, W, 3)); alb[:] = [26, 26, 29]
    ks = np.full((H, W), 0.34); shin = np.full((H, W), 22.0)
    tex = 0.05 * pnoise(H, W, 0.6 * S, 0.6 * S, seed)
    h = h + np.where(m, tex, 0)
    # index line: inlaid, a hair proud
    lm = m & (np.abs(Y - Hc / 2) < 0.65) & (X > 1.4) & (X < Wc - 1.4)
    alb[lm] = line_rgb; ks[lm] = 0.15; h = np.where(lm, h + 0.15, h)
    col = shade(h, alb, ks, shin, S, Wc, Hc, ao_k=(0.05, 0.02))
    alpha = np.clip(-sd * S + 0.5, 0, 1)
    # soft cast shadow down-right
    sh = gaussian_filter(np.roll(np.roll((sd < 0).astype(float), int(1.4 * S), 0), int(0.9 * S), 1), 1.2 * S) * 0.9
    a = np.maximum(alpha, sh)
    col = col * (alpha / np.maximum(a, 1e-6))[..., None]
    save(name, col, a)


def toggle(name, pos, out_w=48, out_h=84):
    """The amp's chrome bat-handle toggle (render_toggle.py geometry), with a third, centre position
    (lever pointing at the viewer) for 3-way switches. Rendered at 80 x 140, saved at out_w x out_h
    (4x of the 12 x 21 CSS px it is shown at on the pedal)."""
    W, H, SS = 80, 140, 4
    K = W / 64.0
    def chrome(n, bright=1.0):
        R = np.dstack([2 * n[..., 2] * n[..., 0], 2 * n[..., 2] * n[..., 1], 2 * n[..., 2] ** 2 - 1])
        up = -R[..., 1] - 0.35 * R[..., 0]
        e = np.interp(up, [-1, -0.3, -0.05, 0.08, 0.3, 1], [105, 85, 28, 150, 245, 255]) * bright
        return np.dstack([e * 0.97, e * 0.99, e * 1.03])
    w, h = W * SS, H * SS
    y, x = np.mgrid[0:h, 0:w].astype(float) + 0.5
    x = (x / SS - W / 2) / K; y = y / SS / K
    cy = H / 2 / K
    hgt = np.zeros((h, w)); mat = np.zeros((h, w), int)
    ang = [0, np.pi / 3, 2 * np.pi / 3]
    hexr = np.max(np.stack([np.abs((x) * np.cos(a) + (y - cy) * np.sin(a)) for a in ang]), 0)
    nut = hexr < 14
    hgt[nut] = 4 + 1.5 * np.clip((14 - hexr[nut]) / 1.5, 0, 1); mat[nut] = 1
    r = np.hypot(x, y - cy)
    bush = r < 8.5
    hgt[bush] = 6.5 + 1.2 * np.cos(r[bush] * 2.2) * 0.3 + 2.5 * np.sqrt(np.clip(1 - (r[bush] / 8.5) ** 2, 0, 1)); mat[bush] = 2
    if pos in ('up', 'down'):
        dirn = -1 if pos == 'up' else 1
        t = (y - cy) * dirn
        length = 44
        tt = np.clip(t / length, 0, 1)
        halfw = 2.6 + 2.4 * tt ** 1.6
        lev = (t >= 0) & (t <= length) & (np.abs(x) < halfw)
        tip = np.hypot(x, t - length) < 5.0
        lever = lev | ((t > length - 1) & tip)
        prof = np.sqrt(np.clip(1 - (x / np.maximum(halfw, 1e-3)) ** 2, 0, 1))
        tipprof = np.sqrt(np.clip(1 - (np.hypot(x, t - length) / 5.0) ** 2, 0, 1))
        lh = np.where(lev, 10 + 3.5 * prof + 2.0 * tt, 0)
        lh = np.where(tip & (t > length - 1), np.maximum(lh, 12 + 4.5 * tipprof), lh)
    else:   # centre: the lever points at the viewer, only its round end shows over the bushing
        rt = np.hypot(x, y - cy)
        lever = rt < 6.0
        lh = np.where(lever, 16 + 6.0 * np.sqrt(np.clip(1 - (rt / 6.0) ** 2, 0, 1)), 0)
    hgt = np.where(lever, np.maximum(hgt, lh), hgt)
    mat = np.where(lever, 3, mat)
    hs = gaussian_filter(hgt, 0.5 * SS)
    dy, dx = np.gradient(hs)
    n = np.dstack([-dx * SS, -dy * SS, np.ones_like(hs)]); n /= np.linalg.norm(n, axis=2, keepdims=True)
    diff = np.clip((n * L).sum(2), 0, 1)
    col = np.zeros((h, w, 3))
    steel = np.dstack([np.full_like(diff, 158), np.full_like(diff, 162), np.full_like(diff, 168)]) * (0.45 + 0.7 * diff)[..., None]
    spec = np.clip((n * HV).sum(2), 0, 1) ** 30 * 120
    steel += spec[..., None]
    col = np.where((mat == 1)[..., None], steel, col)
    col = np.where((mat == 2)[..., None], chrome(n, 0.85), col)
    col = np.where((mat == 3)[..., None], chrome(n, 1.0), col)
    ao = np.clip(1 - 0.06 * (gaussian_filter(hgt, 3 * SS) - hgt), 0.45, 1.0)
    col *= ao[..., None]
    alpha = (mat > 0).astype(float)
    img = Image.fromarray(np.dstack([np.clip(col, 0, 255), alpha * 255]).astype(np.uint8), 'RGBA').resize((out_w, out_h), Image.LANCZOS)
    img.save(os.path.join(OUT, name), optimize=True)
    print(name, img.size)


def slide(name, pos, S=4, seed=61):
    """Mini slide switch (the kind on the first Pedal EQ face, now rendered): a black slot set in a small
    satin-steel bezel, with a knurled metal nub at the top, centre or bottom. 9 x 15 CSS px."""
    Wc, Hc = 9, 15
    W, H = Wc * S, Hc * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S
    sdo = sd_rrect(X, Y, 0, 0, Wc, Hc, 2.0)          # bezel plate
    m = sdo < 0
    h = np.where(m, 1.2 * round_profile(-sdo, 1.0), 0)
    alb = np.zeros((H, W, 3)); alb[:] = [120, 123, 128]
    ks = np.full((H, W), 0.35); shin = np.full((H, W), 26.0)
    sds = sd_rrect(X, Y, 2.2, 2.0, Wc - 2.2, Hc - 2.0, 1.2)   # the slot
    sm = sds < 0
    h = np.where(sm, 0.2, h); alb[sm] = [10, 10, 11]; ks[sm] = 0.05
    ny = {'up': 4.6, 'mid': Hc / 2, 'down': Hc - 4.6}[pos]
    sdn = sd_rrect(X, Y, 2.6, ny - 2.4, Wc - 2.6, ny + 2.4, 0.9)   # nub
    nm = sdn < 0
    knurl = 0.12 * np.sign(np.sin((Y - ny) * np.pi / 0.45))
    h = np.where(nm, 2.4 + 0.8 * round_profile(-sdn, 0.8) + knurl, h)
    alb[nm] = [205, 208, 212]; ks[nm] = 0.5; shin[nm] = 40
    col = shade(h, alb, ks, shin, S, Wc, Hc, ao_k=(0.10, 0.03))
    alpha = np.clip(-sdo * S + 0.5, 0, 1)
    save(name, col, alpha)


# LED lenses (U1 package, 3 Dec). Replaces the mockup's CSS dot + box-shadow glow with rendered images, same colours:
#   red   lit: core #FFD2CC -> #FF3B30 -> #A3140C, glow #FF3B30 (the mockup's 0 0 10px / 0 0 18px 50 %)
#   amber lit: core #FFF1D6 -> #FFB340 -> #A8620A, glow #FFB340 (the S2's OPEN LED: 0 0 8px / 0 0 14px 50 %)
#   unlit: the mockup's dark gradients (#6A2A24 -> #3A0F0B red, #4A3A22 -> #1E160B amber)
LEDS = {
    'red':   dict(r=2.6, hi=(255, 210, 204), mid=(255, 59, 48), lo=(163, 20, 12), off_hi=(106, 42, 36), off_lo=(58, 15, 11), glow=(255, 59, 48), g1=10.0, g2=18.0, box=46),
    'amber': dict(r=1.8, hi=(255, 241, 214), mid=(255, 179, 64), lo=(168, 98, 10), off_hi=(74, 58, 34), off_lo=(30, 22, 11), glow=(255, 179, 64), g1=8.0, g2=14.0, box=36),
}


def led(colour, lit, S=4):
    """A domed LED lens, centred in a box (CSS px `box` square) so its glow fits. Draw it centred on the bezel's centre."""
    p = LEDS[colour]
    B = p['box']; W = H = B * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S - B / 2
    d = np.hypot(X, Y); r = p['r']
    lens = np.clip((r - d) * S + 0.5, 0, 1)
    # the mockup's radial gradient: circle at 40 % 35 %, hi -> mid at 45 % -> lo
    gx, gy = -0.2 * r, -0.3 * r
    t = np.clip(np.hypot(X - gx, Y - gy) / (r * 1.15), 0, 1)
    def ramp(a, b, c):
        a, b, c = np.array(a, float), np.array(b, float), np.array(c, float)
        k1 = np.clip(t / 0.45, 0, 1)[..., None]; k2 = np.clip((t - 0.45) / 0.55, 0, 1)[..., None]
        return np.where((t < 0.45)[..., None], a + (b - a) * k1, b + (c - b) * k2)
    if lit:
        col = ramp(p['hi'], p['mid'], p['lo'])
    else:
        col = ramp(p['off_hi'], p['off_hi'], p['off_lo'])
    # a small specular dot on the dome from the key light
    nz = np.sqrt(np.clip(1 - (d / r) ** 2, 0, 1))
    n = np.dstack([X / r, Y / r, nz]); n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
    spec = np.clip((n * HV).sum(2), 0, 1) ** 60
    col = np.clip(col + (255 * (0.55 if lit else 0.35) * spec)[..., None], 0, 255)
    alpha = lens.copy()
    if lit:
        # two gaussian halos (the mockup's two box-shadows: blur g1 full, g2 at 50 %), added under the lens
        disc = (d < r).astype(float)
        h1 = gaussian_filter(disc, p['g1'] / 2 * S); h2 = gaussian_filter(disc, p['g2'] / 2 * S)
        h1 /= h1.max(); h2 /= h2.max()
        glow = np.clip(0.85 * h1 + 0.5 * h2, 0, 1)
        a = np.maximum(alpha, glow)
        gcol = np.array(p['glow'], float)
        col = (col * alpha[..., None] + gcol * (glow * (1 - alpha))[..., None]) / np.maximum(a, 1e-6)[..., None]
        alpha = a
    save('geq_led_%s_%s.png' % (colour, 'on' if lit else 'off'), col, alpha)


body()
treadle('geq_treadle.png')
treadle('geq_treadle_down.png', pressed=True)
cap('geq_cap_white.png', [236, 236, 232])
cap('geq_cap_amber.png', [232, 168, 64])
cap('geq_cap_blue.png', [74, 150, 245])
for pos in ('up', 'mid', 'down'):
    toggle('geq_toggle_%s.png' % pos, pos)        # kept (first pass 2 render), no longer on the face
    slide('geq_slide_%s.png' % pos, pos)
for c in ('red', 'amber'):
    for lit in (True, False):
        led(c, lit)
