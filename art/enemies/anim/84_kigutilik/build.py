"""Kigutilik, front only, one loop of 5 poses at 260 ms: 0 rest (the approved still), 1 JAWS WIDE head up, 2 JAWS WIDE head down,
3 JAWS WIDE head up -- "ah - ah - ah!" (phase 1 roars on 1 and 3, phase 2 on all three) -- 4 jaws closing. 1-4 are PixelLab's,
animating the still (roar-a 4, 6, 5, 7; 2026-12-14, 1 generation), colours snapped to the still's, its red throat the mid violet,
the still's fringe of hair laid back on. Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, CLEAR, OX, OY = 80, (0, 0, 0, 0), 25, 12
S = Image.open(os.path.join(HERE, 'still_29x62.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
rest = Image.new('RGBA', (W, W), CLEAR); rest.paste(S, (OX, OY))
def snap(c):
    if c[0] > c[1] + 60 and c[0] > c[2] + 20: return (102, 75, 149)                       # its throat: the mid violet, not brown
    return min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3])))
def load(i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-14-roar-a', 'f-%02d.png' % i)).convert('RGBA')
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
fr = [rest] + [load(i) for i in (4, 6, 5, 7)]
HAIR = {(92, 70, 22), (148, 112, 61)}
for f in fr[1:]:                                                                  # its fringe of hair, back over its shoulders as drawn
    for y in range(S.height):
        for x in range(S.width):
            c = S.getpixel((x, y))
            if c[3] and c[:3] in HAIR and f.getpixel((OX + x, OY + y))[3] and y > 18: f.putpixel((OX + x, OY + y), c)
b = [f.getbbox() for f in fr]; mid = OX + 14.5; half = int(max(max(mid - q[0], q[2] - mid) for q in b) + 0.5)
BOX = (int(mid) - half, min(q[1] for q in b), int(mid) + half + 1, max(q[3] for q in b)); fr = [f.crop(BOX) for f in fr]; w, h = fr[0].size
print('box', BOX, 'size', w, h)
for i, f in enumerate(fr): print(i, f.getbbox(), st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', 'pose_%d.png' % i))
sheet = Image.new('RGBA', (w * 5 * 8, h), CLEAR)
for k in range(40): sheet.paste(fr[k % 5], (k * w, 0))
sheet.save(os.path.join(HERE, '84_kigutilik.png'))
Z = 6
def big(f): o = Image.new('RGB', (w * Z, h * Z)); g = f.resize((w * Z, h * Z), 0); o.paste(g, (0, 0), g); return o
o = Image.new('RGB', ((w * Z + 10) * 5 - 10, h * Z), (90, 90, 110))
for i, f in enumerate(fr): o.paste(big(f), (i * (w * Z + 10), 0))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(f) for f in fr]; seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
