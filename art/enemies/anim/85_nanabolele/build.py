"""Nanabolele, front only, 260 ms a pose, two sheets. Main (the walk): 0 left foot up, 1 down -- STOMP, 2 right foot up,
3 down -- STOMP; the still's own legs lifted (PixelLab's walk grew a tail and kept the feet down), the body rising a pixel
and leaning over the planted foot. Alt (the blaze): 0 rearing up, 1 JAWS WIDE, spikes blazing (the rings and jaws), from PixelLab
(blaze-a 3 and 5, 2026-12-15; 2 generations spent in all), colours snapped to the still's, the throat red to the darkest green.
Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, CLEAR, OX, OY = 80, (0, 0, 0, 0), 18, 13
S = Image.open(os.path.join(HERE, 'still_45x63.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
LEGS = ((7, 17), (28, 38))                                    # the still's legs, x ranges, from row FOOT_Y down
FOOT_Y = 57
def step(lift):
    """lift = 0: the left foot up, 1: the right; the other planted, the body up a pixel."""
    o = Image.new('RGBA', (W, W), CLEAR)
    x0, x1 = LEGS[1 - lift]; l0, l1 = LEGS[lift]
    for y in range(S.height):
        for x in range(S.width):
            c = S.getpixel((x, y))
            if not c[3]: continue
            planted = y >= FOOT_Y and x0 <= x < x1
            lifted = y >= FOOT_Y and l0 <= x < l1
            if not planted: o.putpixel((OX + x + (1 if lift else -1) * (not lifted), OY + y - (4 if lifted else 1)), c)   # the body leaning over the planted foot
    for y in range(S.height):                                   # the planted leg drawn last, as it stands
        for x in range(x0, x1):
            c = S.getpixel((x, y))
            if y >= FOOT_Y and c[3]: o.putpixel((OX + x, OY + y), c)
    for x in range(OX + l0, OX + l1):                           # the lifted foot's sole gets its outline
        ys = [y for y in range(W) if o.getpixel((x, y))[3]]
        if ys and o.getpixel((x, ys[-1]))[:3] != (0, 0, 0) and ys[-1] + 1 < W: o.putpixel((x, ys[-1] + 1), (0, 0, 0, 255))
    return o
rest = Image.new('RGBA', (W, W), CLEAR); rest.paste(S, (OX, OY))
def snap(c):
    if c[0] > c[1] + 60 and c[0] > c[2] + 60 and c[0] < 200: return (35, 84, 54)               # its throat: the darkest green, not a hole
    return min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3])))
def load(run, i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-15-' + run, 'f-%02d.png' % i)).convert('RGBA')
    im.putdata([CLEAR if c[3] < 128 else snap(c) + (255,) for c in im.get_flattened_data()])
    seen, best = set(), []
    for s in [(x, y) for y in range(W) for x in range(W)]:
        if s in seen or not im.getpixel(s)[3]: continue
        comp, stack = [], [s]; seen.add(s)
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for q in ((x + a, y + b) for a in (-1, 0, 1) for b in (-1, 0, 1)):
                if 0 <= q[0] < W and 0 <= q[1] < W and q not in seen and im.getpixel(q)[3]: seen.add(q); stack.append(q)
        if len(comp) > len(best): best = comp
    o = Image.new('RGBA', (W, W), CLEAR)
    for p in best: o.putpixel(p, im.getpixel(p))
    return o
main = [step(0), rest, step(1), rest]
alt = [load('blaze-a', 3), load('blaze-a', 5)]
allf = main + alt
b = [f.getbbox() for f in allf]; mid = OX + 22.5; half = int(max(max(mid - q[0], q[2] - mid) for q in b) + 0.5)
BOX = (int(mid + 0.5) - half - 1, min(q[1] for q in b), int(mid + 0.5) + half, max(q[3] for q in b))
main = [f.crop(BOX) for f in main]; alt = [f.crop(BOX) for f in alt]; w, h = main[0].size
print('box', BOX, 'size', w, h)
for nm, fr in (('walk', main), ('blaze', alt)):
    for i, f in enumerate(fr): print(nm, i, st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', '%s_%d.png' % (nm, i)))
def sheet(fr, path):
    o = Image.new('RGBA', (w * len(fr) * 8, h), CLEAR)
    for k in range(len(fr) * 8): o.paste(fr[k % len(fr)], (k * w, 0))
    o.save(os.path.join(HERE, path))
sheet(main, '85_nanabolele.png'); sheet(alt, '85_nanabolele_blaze.png')
Z = 5
def big(f): o = Image.new('RGB', (w * Z, h * Z)); g = f.resize((w * Z, h * Z), 0); o.paste(g, (0, 0), g); return o
o = Image.new('RGB', ((w * Z + 10) * 6 - 10, h * Z), (90, 90, 110))
for i, f in enumerate(main + alt): o.paste(big(f), (i * (w * Z + 10), 0))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(f) for f in main * 2 + alt + [alt[1]]]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
