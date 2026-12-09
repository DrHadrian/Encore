"""Encore Pedal Gate "S2" (Adrian, 26 Nov 2026; GATE-PLAN decisions 12, 18): the G7's render pipeline
(render_pedal_geq.py: same top-left key light, same die-cast body and full-width treadle), in dark green
powder coat with white print. Layers (OUT dir), RGBA PNG at 4x of the component's CSS px:
  pgate_body.png              160x210  body: dark green coat, two LED bezels (ON, OPEN), soft shadows under the
                                       two knobs, the dark floor and lip at the treadle
  pgate_treadle.png           160x210  the treadle (its own layer), resting
  pgate_treadle_down.png      160x210  the treadle, pressed (pivoted down on the hinge)
  pgate_led_red_on/_off.png    46x46   the ON LED lens (5.2 px), centred on the bezel at (68, 17)   (U2 package, 3 Dec)
  pgate_led_amber_on/_off.png  46x46   the OPEN LED lens (5.2 px), centred on the bezel at (92, 17)  (U2 package, 3 Dec)
The knobs are the shared Resources/ui/amp_sprites/knob_black.png (only the pointer turns, drawn live); the mini
switches are the G7's slide renders (render_pedal_geq.py: geq_slide_up/down.png, copied as pgate_slide_*);
print, treadle frames, the tile treadle and the cast shadow come from render_pedal_gate_layers.py.
Usage: python3 -I render_pedal_gate.py OUTDIR
(26 Nov first pass wrote gate_body.png / gate_treadle*.png: the same pictures under their old names.)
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

BOX = (0, 0, 160, 210, 10)                  # enclosure outline, corner radius
LEDS = [(68.0, 17.0, 4.2), (92.0, 17.0, 4.2)]   # S2: ON (red) and OPEN (amber) bezels
KNOBS = [(48.0, 84.0, 19.0), (112.0, 84.0, 19.0)]  # S2: Threshold, Decay (knob_black at 38 px)
COAT = [38, 78, 56]                          # dark green powder coat (decision 18)
TREADLE = (0.6, 133.0, 159.4, 209.6, 9.6)   # the G7's full-width treadle
TREADLE_UP = 3.4
HINGE_GAP = 1.3
LIP = 1.8
FLOOR = 2.5
TREADLE_TILT = 0.06
RUBBER = (14.0, 168.0, 146.0, 199.0, 3.0)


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


def body(S=4, seed=31):
    Wc, Hc = 160, 210
    W, H = Wc * S, Hc * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S
    sdb = sd_rrect(X, Y, *BOX)
    inb = sdb < 0
    alpha = np.clip(-sdb * S + 0.5, 0, 1)
    h = 10.0 * round_profile(-sdb, 7.0)
    peel = 0.035 * pnoise(H, W, 0.55 * S, 0.55 * S, seed) + 0.02 * pnoise(H, W, 0.25 * S, 0.25 * S, seed + 1) + 0.03 * pnoise(H, W, 30 * S, 30 * S, seed + 2)
    h = h + np.where(inb, peel, 0)
    alb = np.zeros((H, W, 3)); alb[:] = COAT
    alb *= (1 + 0.03 * pnoise(H, W, 12 * S, 12 * S, seed + 3))[..., None]
    ks = np.full((H, W), 0.26); shin = np.full((H, W), 12.0)
    flake = np.random.default_rng(seed + 4).random((H, W))
    sparkle = np.where(flake > 0.994, (flake - 0.994) / 0.006, 0.0) * inb * 0.5
    ksh = np.zeros((H, W))
    for kx, ky, kr in KNOBS:
        ksh = np.maximum(ksh, (np.hypot(X - kx - 2.0, Y - ky - 3.0) < kr * 0.98).astype(float))
    ksh = gaussian_filter(ksh, 2.4 * S)
    alb = alb * (1 - 0.55 * ksh)[..., None]
    chrome = np.zeros((H, W), bool)
    for lx, ly, lr in LEDS:
        d = np.hypot(X - lx, Y - ly)
        ring = (d < lr) & (d > lr - 1.6)
        well = d <= lr - 1.6
        h = np.where(ring, 10.0 + 1.2 * np.sqrt(np.clip(1 - ((d - (lr - 0.8)) / 0.8) ** 2, 0, 1)), h)
        h = np.where(well, 9.4, h)
        chrome |= ring
        alb[well] = [12, 12, 12]; ks[well] = 0.5; shin[well] = 40; sparkle[well | ring] = 0
    sdt = sd_rrect(X, Y, *TREADLE)
    sde = sdt - HINGE_GAP
    tm = sde < 0
    h = np.where(tm, FLOOR, h)
    alb[tm] = [14, 15, 14]; ks[tm] = 0.02; sparkle[tm] = 0
    lip = (sde >= 0) & (sde < LIP) & inb
    h = np.where(lip, FLOOR + (h - FLOOR) * round_profile(sde, LIP), h)
    col = shade(h, alb, ks, shin, S, Wc, Hc, chrome=chrome, sparkle=sparkle)
    save('pgate_body.png', col, alpha)


def smoothstep(x, a, b):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def treadle(name, pressed=False, S=4, seed=31):
    Wc, Hc = 160, 210
    W, H = Wc * S, Hc * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S
    sdt = sd_rrect(X, Y, *TREADLE)
    tm = sdt < 0
    alpha = np.clip(-sdt * S + 0.5, 0, 1)
    peel = 0.035 * pnoise(H, W, 0.55 * S, 0.55 * S, seed) + 0.02 * pnoise(H, W, 0.25 * S, 0.25 * S, seed + 1) + 0.03 * pnoise(H, W, 30 * S, 30 * S, seed + 2)
    up = TREADLE_UP - (1.6 if pressed else 0.0)
    tilt = (-0.05 if pressed else TREADLE_TILT) * (Y - TREADLE[1])
    edge = 1.6 + (1.8 if not pressed else 0.4) * smoothstep(Y, TREADLE[3] - 9, TREADLE[3] - 2)
    h = 10.0 + (up + tilt) * round_profile(-sdt, edge) + peel
    alb = np.zeros((H, W, 3)); alb[:] = COAT
    alb *= (1 + 0.025 * pnoise(H, W, 12 * S, 12 * S, seed + 3))[..., None]
    if pressed:
        alb *= 0.86
    ks = np.full((H, W), 0.30); shin = np.full((H, W), 14.0)
    flake = np.random.default_rng(seed + 4).random((H, W))
    sparkle = np.where(flake > 0.994, (flake - 0.994) / 0.006, 0.0) * tm * 0.5
    sdr = sd_rrect(X, Y, *RUBBER)
    rm = sdr < 0
    ribs = 0.45 * np.clip(np.sin((Y - RUBBER[1] - 1.1) * 2 * np.pi / 2.2), 0, 1) ** 0.6
    grain = 0.03 * pnoise(H, W, 0.3 * S, 0.3 * S, seed + 6)
    top = 10.0 + up + tilt
    h = np.where(rm, top + 0.8 * round_profile(-sdr, 1.2) + ribs * round_profile(-sdr, 2.0) + grain, h)
    alb[rm] = [34, 34, 36]; ks[rm] = 0.10; shin[rm] = 8; sparkle[rm] = 0
    h = np.where(tm, h, FLOOR)
    col = shade(h, alb, ks, shin, S, Wc, Hc, sparkle=sparkle, ao_k=(0.04, 0.02))
    save(name, col, alpha)


# LED lenses (U2 package, 3 Dec): the G7's led() (render_pedal_geq.py), both at the S2's 5.2 px lens.
#   red lit:   #FFD2CC -> #FF3B30 -> #A3140C, glow #FF3B30 (0 0 10px / 0 0 18px 50 %)
#   amber lit: #FFF1D6 -> #FFB340 -> #A8620A, glow #FFB340 (0 0 8px / 0 0 14px 50 %): the OPEN LED (decision 27)
#   unlit: #6A2A24 -> #3A0F0B red, #4A3A22 -> #1E160B amber
LED_STYLE = {
    'red':   dict(r=2.6, hi=(255, 210, 204), mid=(255, 59, 48), lo=(163, 20, 12), off_hi=(106, 42, 36), off_lo=(58, 15, 11), glow=(255, 59, 48), g1=10.0, g2=18.0, box=46),
    'amber': dict(r=2.6, hi=(255, 241, 214), mid=(255, 179, 64), lo=(168, 98, 10), off_hi=(74, 58, 34), off_lo=(30, 22, 11), glow=(255, 179, 64), g1=8.0, g2=14.0, box=46),
}


def led(colour, lit, S=4):
    p = LED_STYLE[colour]
    B = p['box']; W = H = B * S
    Y, X = (np.mgrid[0:H, 0:W].astype(float) + 0.5) / S - B / 2
    d = np.hypot(X, Y); r = p['r']
    lens = np.clip((r - d) * S + 0.5, 0, 1)
    gx, gy = -0.2 * r, -0.3 * r
    t = np.clip(np.hypot(X - gx, Y - gy) / (r * 1.15), 0, 1)
    def ramp(a, b, c):
        a, b, c = np.array(a, float), np.array(b, float), np.array(c, float)
        k1 = np.clip(t / 0.45, 0, 1)[..., None]; k2 = np.clip((t - 0.45) / 0.55, 0, 1)[..., None]
        return np.where((t < 0.45)[..., None], a + (b - a) * k1, b + (c - b) * k2)
    col = ramp(p['hi'], p['mid'], p['lo']) if lit else ramp(p['off_hi'], p['off_hi'], p['off_lo'])
    nz = np.sqrt(np.clip(1 - (d / r) ** 2, 0, 1))
    n = np.dstack([X / r, Y / r, nz]); n /= np.maximum(np.linalg.norm(n, axis=2, keepdims=True), 1e-9)
    spec = np.clip((n * HV).sum(2), 0, 1) ** 60
    col = np.clip(col + (255 * (0.55 if lit else 0.35) * spec)[..., None], 0, 255)
    alpha = lens.copy()
    if lit:
        disc = (d < r).astype(float)
        h1 = gaussian_filter(disc, p['g1'] / 2 * S); h2 = gaussian_filter(disc, p['g2'] / 2 * S)
        h1 /= h1.max(); h2 /= h2.max()
        glow = np.clip(0.85 * h1 + 0.5 * h2, 0, 1)
        a = np.maximum(alpha, glow)
        gcol = np.array(p['glow'], float)
        col = (col * alpha[..., None] + gcol * (glow * (1 - alpha))[..., None]) / np.maximum(a, 1e-6)[..., None]
        alpha = a
    save('pgate_led_%s_%s.png' % (colour, 'on' if lit else 'off'), col, alpha)


body()
treadle('pgate_treadle.png')
treadle('pgate_treadle_down.png', pressed=True)
for c in ('red', 'amber'):
    for lit in (True, False):
        led(c, lit)
