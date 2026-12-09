"""The S2's print layer, treadle frames, tile treadle and cast shadow, rendered in headless Chrome from the Pedal
component itself (kind pgate), so the runtime art is exactly what the approved board draws (U2 package, 3 Dec 2026).
The G7's script (render_pedal_geq_layers.py) with the S2's names; the knob pointers are live, so the print hides them.

Usage:
  python3 design/tools/dcrender.py <canvas project dir> Pedal.dc.html /tmp/s2.html '{"kind":"pgate"}'
  python3 design/tools/dcrender.py <canvas project dir> Pedal.dc.html /tmp/s2_tile.html '{"kind":"pgate","static":true}'
  python3 -I render_pedal_gate_layers.py /tmp/s2.html /tmp/s2_tile.html ART_DIR
ART_DIR must already hold render_pedal_gate.py's output (pgate_body.png, pgate_treadle.png, pgate_treadle_down.png).
Needs Playwright with Chrome, and Inter installed (the print is Inter caps, white #E9ECE6).

Writes (4x of the component's CSS px, RGBA PNG):
  pgate_print.png              160 x 210  the face print: INPUT / DETECT / GUITAR, HARD / MODE / SOFT, ON, OPEN,
                                          THRESHOLD, DECAY, the two dot scales with 0 and 10. Above pgate_body.png,
                                          below the switches, LEDs and knobs.
  pgate_treadle_strip.png      160 x 84 per frame, 21 frames: the resting treadle with its name stack (wordmark, S2,
                                          NOISE GATE) and drop shadow, at +1.0, +0.5 ... -9.0 degrees on the hinge
                                          (perspective 220 px, hinge y 131). Frame k: component y 128..212, angle +1.0 - 0.5 k.
  pgate_treadle_down_strip.png the same with the pressed render and the pressed shadow.
  pgate_treadle_tile.png       160 x 84   the chain tile's treadle: flat, S2 alone at 17 px (as the G7's tile).
  pgate_shadow.png             224 x 274  the pedal's cast shadow on the block stage (component at x 32, y 32).
"""
import sys, os, pathlib
from playwright.sync_api import sync_playwright

SRC, TILE, ART = sys.argv[1], sys.argv[2], pathlib.Path(sys.argv[3])
S = 4
ANGLES = [1.0 - 0.5 * k for k in range(21)]          # +1.0 ... -9.0
Y0, FH = 128, 84                                      # frame rows in component px
REST_SHADOW = 'drop-shadow(0 1.8px 1.4px rgba(0,0,0,0.6))'
DOWN_SHADOW = 'drop-shadow(0 0.2px 0.3px rgba(0,0,0,0.6))'

PREP = """() => {
  document.body.style.background = 'transparent';
  const pedal = [...document.querySelectorAll('img')].find(i => i.style.width === '160px' && i.style.height === '210px').parentElement;
  pedal.id = 'geq';
  const host = document.createElement('div');
  host.style.cssText = 'position:absolute; left:0; top:0; width:160px; height:260px';
  const styles = [...document.querySelectorAll('style, link[rel=stylesheet]')];
  host.appendChild(pedal); document.body.innerHTML = ''; styles.forEach(st => document.head.appendChild(st)); document.body.appendChild(host);
  document.body.style.margin = '0';
}"""

with sync_playwright() as p:
    b = p.chromium.launch(executable_path='/usr/bin/google-chrome', args=['--allow-file-access-from-files', '--font-render-hinting=none'])
    pg = b.new_page(viewport={'width': 160, 'height': 260}, device_scale_factor=S)
    pg.goto('file://' + os.path.abspath(SRC)); pg.wait_for_timeout(800)
    pg.evaluate(PREP)

    # 1. print layer: everything but images and the treadle, no shadow filter
    pg.evaluate("""() => { const g = document.getElementById('geq'); g.style.filter = 'none';
      g.querySelectorAll('img').forEach(i => { i.style.visibility = 'hidden'; if (i.parentElement.style.width === '38px') i.parentElement.style.visibility = 'hidden'; });
      const t = g.querySelector('[aria-label="S2 on/off"]'); if (t) t.style.visibility = 'hidden'; }""")
    pg.wait_for_timeout(200)
    pg.screenshot(path=str(ART / 'pgate_print.png'), clip={'x': 0, 'y': 0, 'width': 160, 'height': 210}, omit_background=True)
    print('pgate_print.png')

    # 2. treadle frames: only the treadle button, tilted on its hinge
    pg.evaluate("""() => { const g = document.getElementById('geq');
      g.querySelectorAll('*').forEach(e => e.style.visibility = 'hidden');
      const t = g.querySelector('[aria-label="S2 on/off"]');
      t.style.visibility = 'visible'; t.querySelectorAll('*').forEach(e => e.style.visibility = 'visible');
      t.style.transition = 'none'; window._t = t; window._img = t.querySelector('img'); }""")
    from PIL import Image
    for name, img, shadow in (('pgate_treadle_strip.png', 'pgate_treadle.png', REST_SHADOW), ('pgate_treadle_down_strip.png', 'pgate_treadle_down.png', DOWN_SHADOW)):
        pg.evaluate("([src, sh]) => { window._img.src = src; window._img.style.filter = sh; }", ['file://' + str((ART / img).resolve()), shadow])
        pg.wait_for_timeout(300)
        frames = []
        for a in ANGLES:
            pg.evaluate("(a) => { window._t.style.transform = 'perspective(220px) rotateX(' + a + 'deg)'; }", a)
            pg.wait_for_timeout(60)
            f = '/tmp/_tf.png'
            pg.screenshot(path=f, clip={'x': 0, 'y': Y0, 'width': 160, 'height': FH}, omit_background=True)
            frames.append(Image.open(f).copy())
        strip = Image.new('RGBA', (160 * S, FH * S * len(frames)))
        for k, fr in enumerate(frames):
            strip.paste(fr, (0, k * FH * S))
        strip.save(str(ART / name), optimize=True)
        print(name, strip.size, len(frames), 'frames')
    # 3. the chain tile's treadle: the static treadle span of the tile version of the face
    pg.goto('file://' + os.path.abspath(TILE)); pg.wait_for_timeout(800)
    pg.evaluate(PREP)
    pg.evaluate("""() => { const g = document.getElementById('geq'); g.style.filter = 'none';
      g.querySelectorAll('*').forEach(e => e.style.visibility = 'hidden');
      const t = [...g.querySelectorAll('span[aria-hidden="true"]')].find(e => e.style.top === '131px');
      t.style.visibility = 'visible'; t.querySelectorAll('*').forEach(e => e.style.visibility = 'visible'); }""")
    pg.wait_for_timeout(200)
    pg.screenshot(path=str(ART / 'pgate_treadle_tile.png'), clip={'x': 0, 'y': Y0, 'width': 160, 'height': FH}, omit_background=True)
    print('pgate_treadle_tile.png')
    b.close()

# 4. the pedal's cast shadow, from the body's and treadle's outline (numpy, the board's two drop-shadows)
import numpy as np
from scipy.ndimage import gaussian_filter
body = np.asarray(Image.open(ART / 'pgate_body.png').convert('RGBA'))[..., 3] / 255.0
tread = np.asarray(Image.open(ART / 'pgate_treadle.png').convert('RGBA'))[..., 3] / 255.0
sil = np.maximum(body, tread)
P = 32 * S
canvas = np.zeros((sil.shape[0] + 2 * P, sil.shape[1] + 2 * P))
def drop(dy, blur, a):
    c = np.zeros_like(canvas); c[P + dy * S:P + dy * S + sil.shape[0], P:P + sil.shape[1]] = sil
    return gaussian_filter(c, blur / 2 * S) * a
sh = 1 - (1 - drop(10, 9, 0.6)) * (1 - drop(2, 2, 0.5))
cut = np.zeros_like(canvas); cut[P:P + sil.shape[0], P:P + sil.shape[1]] = sil
sh = sh * (1 - cut)
Image.fromarray(np.dstack([np.zeros(canvas.shape + (3,)), sh * 255]).astype(np.uint8), 'RGBA').save(str(ART / 'pgate_shadow.png'), optimize=True)
print('pgate_shadow.png', canvas.shape[1], 'x', canvas.shape[0])
