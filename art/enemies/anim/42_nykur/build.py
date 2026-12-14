"""Nykur, side on: the right-hand views as drawn, the left-hand ones mirrored (front and back take the right), 260 ms a pose, 8 poses
in one sheet. 0-3 the run, one stride: gathering, forelegs up, MANE TOSSED (2: its drops), down. 4-7 at the wall: head up, NEIGHING
(5: the beckon), head down, MANE SWUNG (7: the drops, or phase 2's glue). All PixelLab's, animating the approved still (run-a, wall-a;
2026-12-14, 2 generations); colours snapped to the still's, its red mouth black. Run: python -B build.py"""
import os, sys
from PIL import Image, ImageOps
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, MID, CLEAR = 80, 40, (0, 0, 0, 0)
S = Image.open(os.path.join(HERE, 'still_28x59.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
def load(run, i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-14-' + run, 'f-%02d.png' % i)).convert('RGBA')
    for y in range(W):
        for x in range(W):
            c = im.getpixel((x, y)); red = c[0] > c[1] + 60 and c[0] > c[2] + 60
            im.putpixel((x, y), CLEAR if c[3] < 128 else (0, 0, 0, 255) if red else min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,))
    seen, best = set(), []
    for s in [(x, y) for y in range(W) for x in range(W)]:
        if s in seen or not im.getpixel(s)[3]: continue
        comp, stack = [], [s]; seen.add(s)
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for q in ((x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1)):
                if 0 <= q[0] < W and 0 <= q[1] < W and q not in seen and im.getpixel(q)[3]: seen.add(q); stack.append(q)
        if len(comp) > len(best): best = comp
    o = Image.new('RGBA', (W, W), CLEAR)
    for p in best: o.putpixel(p, im.getpixel(p))
    return o
DARK = min(KEYS[1:], key=lambda k: abs(k[0] - 71) + abs(k[2] - 81))
def mend(im, top=50):
    """Below the chest: far legs broken by 1-3 px black gaps are joined in the dark grey, loose dots go black."""
    grey = lambda x, y: 0 <= x < W and 0 <= y < W and im.getpixel((x, y))[3] and im.getpixel((x, y))[0] > 60
    for x in range(W):
        for y in range(top, W):
            if grey(x, y) or not im.getpixel((x, y))[3] or not any(grey(x + i, y - 1) for i in (-1, 0, 1)): continue
            for g in (1, 2, 3):
                if any(grey(x + i, y + g) for i in ((0,) if g > 1 else (-1, 0, 1))) and grey(x, y - 1):
                    if any(grey(x + i, y + k) for k in range(g) for i in (-1, 1)): break     # a line between two parts, not a gap in a leg
                    for k in range(g):
                        if im.getpixel((x, y + k))[3]: im.putpixel((x, y + k), DARK + (255,))
                    break
    lit = {(x, y) for x in range(W) for y in range(W) if im.getpixel((x, y))[3] and im.getpixel((x, y))[:3] != (0, 0, 0)}
    while lit:
        comp, stack = [], [lit.pop()]
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for q in [(x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1)]:
                if q in lit: lit.remove(q); stack.append(q)
        if len(comp) < 7 and min(c[1] for c in comp) >= 30:
            for c in comp: im.putpixel(c, (0, 0, 0, 255))
    # nothing black hanging free: drop black with no colour beside it, unless it is inside the body
    out = im.copy()
    for x in range(W):
        for y in range(top, W):
            if im.getpixel((x, y)) == (0, 0, 0, 255) and not any(0 <= x + i < W and 0 <= y + j < W and im.getpixel((x + i, y + j))[3] and im.getpixel((x + i, y + j))[:3] != (0, 0, 0) for i in (-1, 0, 1) for j in (-1, 0, 1)): out.putpixel((x, y), CLEAR)
    return out
fr = [load('run-a', i) for i in (2, 4, 6, 8)] + [load('wall-a', i) for i in (2, 4, 5, 7)]
fr = [mend(f) for f in fr]; b = [f.getbbox() for f in fr]; half = max(max(MID - q[0], q[2] - MID) for q in b)
BOX = (MID - half, min(q[1] for q in b), MID + half, max(q[3] for q in b)); fr = [f.crop(BOX) for f in fr]; w, h = fr[0].size; n = len(fr)
print('box', BOX, 'size', w, h)
for i, f in enumerate(fr): print(i, f.getbbox(), st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', 'pose_%d.png' % i))
sheet = Image.new('RGBA', (w * n * 8, h), CLEAR)
for d in range(8):
    for i, f in enumerate(fr): sheet.paste(ImageOps.mirror(f) if d >= 5 else f, ((d * n + i) * w, 0))
sheet.save(os.path.join(HERE, '42_nykur.png'))
Z = 5
def big(f): o = Image.new('RGB', (w * Z, h * Z)); g = f.resize((w * Z, h * Z), 0); o.paste(g, (0, 0), g); return o
o = Image.new('RGB', (w * Z * 4 + 30, h * Z * 2 + 10), (90, 90, 110))
for i, f in enumerate(fr): o.paste(big(f), (i % 4 * (w * Z + 10), i // 4 * (h * Z + 10)))
o.save(os.path.join(HERE, 'review', 'board.png'))
m = [ImageOps.mirror(f) for f in fr]; seq = [big(f) for f in fr[:4] * 2 + m[4:] + m[:4] * 2 + fr[4:]]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
