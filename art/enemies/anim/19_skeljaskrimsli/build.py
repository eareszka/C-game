"""Skeljaskrimsli, front only (all 8 views), 260 ms a pose, 5 poses: rest, plates BRISTLING (pose 1: the rattle), settling, MOUTH WIDE
with its glow lit (pose 3), jaw shut. A spiky monster with NO TAIL (the user, 2026-12-13; the tail slam is in rejected/).
PixelLab (2026-12-13, 4 generations, 2 of them the dropped tail): the plates and jaws are roar-a's. Colours snapped to the still's.
Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, OX, OY, GROUND, CLEAR, BLACK = 96, 16, 41, 92, (0, 0, 0, 0), (0, 0, 0, 255)
S = Image.open(os.path.join(HERE, 'still_63x51.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
STILL = Image.new('RGBA', (W, W), CLEAR); STILL.paste(S, (OX, OY))
GREEN = max(KEYS, key=lambda k: k[1] - k[0]) + (255,)
GREYS = [k + (255,) for k in KEYS if k != (0, 0, 0) and k + (255,) != GREEN]        # dark to light
def load(run, i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-13-' + run, 'f-%02d.png' % i)).convert('RGBA')
    for y in range(W):
        for x in range(W):
            c = im.getpixel((x, y))
            im.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,) if c[3] >= 128 else CLEAR)
    return im
def biggest(im):                                 # the one body, without the plates thrown off it
    seen, best = set(), []
    for s in [(x, y) for y in range(W) for x in range(W)]:
        if s in seen or not im.getpixel(s)[3]: continue
        comp, stack = [], [s]; seen.add(s)
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for q in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if 0 <= q[0] < W and 0 <= q[1] < W and q not in seen and im.getpixel(q)[3]: seen.add(q); stack.append(q)
        if len(comp) > len(best): best = comp
    out = Image.new('RGBA', (W, W), CLEAR)
    for p in best: out.putpixel(p, im.getpixel(p))
    return out
def ground(im):
    out = Image.new('RGBA', (W, W), CLEAR); out.paste(im, (0, GROUND - im.getbbox()[3])); return out
def lit(im):                                     # a core of glow deep in the open mouth, dark between it and the teeth
    g = [(x, y) for y in range(W) for x in range(W) if im.getpixel((x, y)) == GREEN]
    x1, y0, y1 = max(p[0] for p in g), min(p[1] for p in g), max(p[1] for p in g)
    cx, cy, rx, ry = x1 - 6, (y0 + y1) / 2, 4.6, (y1 - y0) / 2 - 4.2
    out = im.copy()
    for y in range(W):
        for x in range(W):
            if ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1 and im.getpixel((x, y)) != GREEN: out.putpixel((x, y), GREEN)
    return out
main = [STILL, ground(biggest(load('roar-a', 2))), ground(biggest(load('roar-a', 4))), None, ground(biggest(load('roar-a', 8)))]
main[3] = lit(main[2]); main[2] = ground(biggest(load('roar-a', 1)))
def out(name, fr):
    b = [f.getbbox() for f in fr]; half = max(max(47.5 - q[0], q[2] - 47.5) for q in b)
    box = (int(47.5 - half), min(q[1] for q in b), int(47.5 + half), GROUND); fr = [f.crop(box) for f in fr]; w, h = fr[0].size; n = len(fr)
    print(name, 'box', box, 'size', w, h)
    for i, f in enumerate(fr): print(i, f.getbbox(), st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', '%s_%d.png' % (name, i)))
    sheet = Image.new('RGBA', (w * n * 8, h), CLEAR)
    for d in range(8):
        for i, f in enumerate(fr): sheet.paste(f, ((d * n + i) * w, 0))
    sheet.save(os.path.join(HERE, '19_skeljaskrimsli%s.png' % ('' if name == 'main' else '_' + name))); return fr
main = out('main', main)
Z = 6; cw, ch = main[0].size
def big(f):
    bg = Image.new('RGB', (cw * Z, ch * Z)); g = f.resize((cw * Z, ch * Z), 0); bg.paste(g, (0, 0), g); return bg
o = Image.new('RGB', (cw * Z * 5, ch * Z))
for i, f in enumerate(main): o.paste(big(f), (i * cw * Z, 0))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(f) for f in main]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
