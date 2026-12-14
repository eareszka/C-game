"""Sermilik, front only (all 8 views), 260 ms a pose. Main sheet, 5 poses: rest, back and spikes rising, MOUTH WIDE (pose 2: the
snowflakes), mouth closing, settling. Paw sheet (alt), 4 poses: paw off the ground, raised, SWIPED across (pose 2: the ice lumps),
down. All PixelLab's, animating the approved still (2026-12-13, 4 generations: breath-a, paw-a); flecks of ice thrown off its spikes
taken out; colours snapped to the still's. Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, GROUND, CLEAR = 96, 92, (0, 0, 0, 0)
S = Image.open(os.path.join(HERE, 'still_64x64.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
STILL = Image.new('RGBA', (W, W), CLEAR); STILL.paste(S, (16, 28))
GREYS = [(71, 71, 81), (89, 89, 101), (151, 151, 170), (164, 170, 186)]
def load(run, i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-13-' + run, 'f-%02d.png' % i)).convert('RGBA')
    for y in range(W):
        for x in range(W):
            c = im.getpixel((x, y))
            im.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,) if c[3] >= 128 else CLEAR)
    seen, best = set(), []                       # the one body, without loose flecks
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
    def near(p): return [out.getpixel((p[0] + i, p[1] + j)) for i in (-1, 0, 1) for j in (-1, 0, 1) if (i or j) and 0 <= p[0] + i < W and 0 <= p[1] + j < W]
    grey = lambda c: c[3] and c[:3] in GREYS
    for p in [q for q in best if grey(out.getpixel(q))]:      # greys on the outline are its black; a lone grey takes its neighbours' colour
        n = near(p)
        if any(not out.getpixel((p[0] + i, p[1] + j))[3] for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1)) if p[1] + j < W): out.putpixel(p, (0, 0, 0, 255))
        elif not any(grey(c) for c in n): c = [c for c in n if c[3] and c[:3] != (0, 0, 0)]; out.putpixel(p, max(set(c), key=c.count))
    g = Image.new('RGBA', (W, W), CLEAR); g.paste(out, (0, GROUND - out.getbbox()[3])); return g
main = [STILL] + [load('breath-a', i) for i in (2, 4, 7, 8)]
paw = [load('paw-a', i) for i in (2, 4, 5, 7)]
def out(name, fr):
    b = [f.getbbox() for f in fr]; half = max(max(48 - q[0], q[2] - 48) for q in b)
    box = (48 - half, min(q[1] for q in b), 48 + half, GROUND); fr = [f.crop(box) for f in fr]; w, h = fr[0].size; n = len(fr)
    print(name, 'box', box, 'size', w, h)
    for i, f in enumerate(fr): print(i, f.getbbox(), st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', '%s_%d.png' % (name, i)))
    sheet = Image.new('RGBA', (w * n * 8, h), CLEAR)
    for d in range(8):
        for i, f in enumerate(fr): sheet.paste(f, ((d * n + i) * w, 0))
    sheet.save(os.path.join(HERE, '20_sermilik%s.png' % ('' if name == 'main' else '_' + name))); return fr
main, paw = out('main', main), out('paw', paw)
Z = 5; cw, ch = max(main[0].width, paw[0].width), max(main[0].height, paw[0].height)
def big(f):
    bg = Image.new('RGB', (cw * Z, ch * Z)); g = f.resize((f.width * Z, f.height * Z), 0); bg.paste(g, ((cw - f.width) * Z // 2, (ch - f.height) * Z), g); return bg
o = Image.new('RGB', (cw * Z * 5, ch * Z * 2 + 8), (90, 90, 110))
for r, fs in enumerate((main, paw)):
    for i, f in enumerate(fs): o.paste(big(f), (i * cw * Z, r * (ch * Z + 8)))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(f) for f in main * 2 + paw]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
