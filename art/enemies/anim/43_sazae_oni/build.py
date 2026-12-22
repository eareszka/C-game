"""Sazae-oni, front only, one loop of 5 poses at 260 ms: 0 rest (the approved still), 1 SPINES BRISTLED (the spikes; the still's own spines
drawn out longer), 2 drawing back with a breath, 3 JAWS WIDE (the bite), 4 SHRUNK INTO ITS SHELL (the ring), its face sunk back (the user, 2026-12-14: not the dark face).
2-4 are PixelLab's, animating the still (hide-a 2, bite-a 4, hide-a 8; 2026-12-14, 2 generations), colours snapped to the still's.
Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, CLEAR, OX, OY = 80, (0, 0, 0, 0), 11, 17
S = Image.open(os.path.join(HERE, 'still_57x57.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
RED, BROWN = (182, 67, 61), (120, 88, 48)
rest = Image.new('RGBA', (W, W), CLEAR); rest.paste(S, (OX, OY))
def snap(c):
    if c[0] > 200 and c[1] < 40 and c[2] < 40: return RED                                   # its glowing eyes
    if max(c[:3]) < 110 and c[0] > 40 and c[1] > c[0] * 0.45: return BROWN                  # its tusks, in the dark
    return min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3])))
def load(run, i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-14-' + run, 'f-%02d.png' % i)).convert('RGBA')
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
def bristle():
    """Each spine swept outward up to 5 px along itself: (box in the still, direction)."""
    o = rest.copy()
    for (x0, y0, x1, y1), (dx, dy) in (((0, 11, 10, 21), (-1, -1)), ((47, 11, 57, 21), (1, -1)), ((0, 28, 5, 34), (-1, 0)), ((52, 28, 57, 34), (1, 0)),
                                       ((0, 39, 5, 45), (-1, 0)), ((52, 39, 57, 45), (1, 0)), ((24, 0, 33, 5), (0, -1)), ((15, 8, 20, 13), (-1, 0)), ((37, 8, 42, 13), (1, 0))):
        p = S.crop((x0, y0, x1, y1))
        for k in range(1, 6): o.paste(p, (OX + x0 + dx * k, OY + y0 + dy * k), p)
    return o
fr = [rest, bristle(), load('hide-a', 2), load('bite-a', 4), load('hide-a', 8)]
for p in ((18, 29), (18, 28), (60, 27), (60, 28), (60, 29), (60, 26)): fr[3].putpixel(p, (232, 224, 192, 255))          # its horns' tips, joined up
for x, y in [(x, y) for y in range(22, 32) for x in (*range(14, 24), *range(54, 66))]:                               # and their outline
    if not fr[3].getpixel((x, y))[3] and any(fr[3].getpixel((x + a, y + b))[:3] not in ((0, 0, 0),) and fr[3].getpixel((x + a, y + b))[3] for a, b in ((1, 0), (-1, 0), (0, 1), (0, -1))): fr[3].putpixel((x, y), (0, 0, 0, 255))
b = [f.getbbox() for f in fr]; mid = OX + 28.5; half = int(max(max(mid - q[0], q[2] - mid) for q in b) + 0.5)
BOX = (int(mid + 0.5) - half - 1, min(q[1] for q in b), int(mid + 0.5) + half, max(q[3] for q in b)); fr = [f.crop(BOX) for f in fr]; w, h = fr[0].size
print('box', BOX, 'size', w, h)
for i, f in enumerate(fr): print(i, f.getbbox(), st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', 'pose_%d.png' % i))
sheet = Image.new('RGBA', (w * 5 * 8, h), CLEAR)
for k in range(40): sheet.paste(fr[k % 5], (k * w, 0))
sheet.save(os.path.join(HERE, '43_sazae_oni.png'))
Z = 5
def big(f): o = Image.new('RGB', (w * Z, h * Z)); g = f.resize((w * Z, h * Z), 0); o.paste(g, (0, 0), g); return o
o = Image.new('RGB', ((w * Z + 10) * 5 - 10, h * Z), (90, 90, 110))
for i, f in enumerate(fr): o.paste(big(f), (i * (w * Z + 10), 0))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(f) for f in fr]; seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
