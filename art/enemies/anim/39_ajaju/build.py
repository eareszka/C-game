"""Ajaju, front only (all 8 views), 260 ms a pose. Main sheet, 5 poses: rest, rising, TONGUES FLUNG (2: the sickles), tail flicking,
MOUTH WIDE (4: wa-o). Lick sheet (alt), 7 poses: 0-2 the lick: tongues coiled up, SHOT OUT (1), reeled in; 3-6 the stilt walk: one
side's stilt up, down, the other side's up, down. PixelLab animating the approved still (idle-a, lick-a; 2026-12-13, 3 generations;
walk-a bent its legs like arms -- they have no knees -- so the walk is the still's own parts, moved). White puffs taken out, the
crest set back on its head, colours snapped to the still's. Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, GROUND, CLEAR = 80, 76, (0, 0, 0, 0)
S = Image.open(os.path.join(HERE, 'pixellab', 'start_80.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
FLAME = {(252, 152, 56)}
GREEN = {(44, 108, 68), (79, 166, 103), (168, 240, 188)}
LEG = {(244, 206, 128), (201, 164, 51), (148, 112, 61)}
CREST = [(x, y) for y in range(22) for x in range(W) if S.getpixel((x, y))[3] and S.getpixel((x, y))[:3] in FLAME | {(182, 67, 61)}]
def parts(im):
    seen, out = set(), []
    for s in [(x, y) for y in range(W) for x in range(W)]:
        if s in seen or not im.getpixel(s)[3]: continue
        comp, stack = [], [s]; seen.add(s)
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for q in ((x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1)):
                if 0 <= q[0] < W and 0 <= q[1] < W and q not in seen and im.getpixel(q)[3]: seen.add(q); stack.append(q)
        out.append(comp)
    return sorted(out, key=len, reverse=True)
def load(run, i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-13-' + run, 'f-%02d.png' % i)).convert('RGBA')
    for y in range(W):
        for x in range(W):
            c = im.getpixel((x, y))
            white = min(c[:3]) > 225
            im.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,) if c[3] >= 128 and not white else CLEAR)
    black = (0, 0, 0)
    flame = {(x, y) for y in range(30) for x in range(W) if im.getpixel((x, y))[:3] in FLAME | {(182, 67, 61)} and im.getpixel((x, y))[3]}
    for y in range(30):                                    # the crest lifted out, with its outline
        for x in range(W):
            if (x, y) in flame or im.getpixel((x, y))[:3] == black and any((x + i, y + j) in flame for i in (-1, 0, 1) for j in (-1, 0, 1)): im.putpixel((x, y), CLEAR)
    ps = parts(im); out = Image.new('RGBA', (W, W), CLEAR)
    for p in ps[0]: out.putpixel(p, im.getpixel(p))
    for y in range(W):                                     # lone specks of colour take the outline's black or go
        for x in range(W):
            c = out.getpixel((x, y))
            if c[3] and c[:3] != black:
                n = [out.getpixel((x + i, y + j)) for i in (-1, 0, 1) for j in (-1, 0, 1) if (i or j) and x + i < W and y + j < W]
                kin = GREEN if c[:3] in GREEN else LEG if c[:3] in LEG else None
                if not any(q[3] and q[:3] != black and (not kin or q[:3] in kin) for q in n): out.putpixel((x, y), (0, 0, 0, 255) if sum(1 for q in n if q[3]) > 5 else CLEAR)
    x0, x1, yb = min(p[0] for p in CREST), max(p[0] for p in CREST), max(p[1] for p in CREST)
    col = [y for y in range(W) for x in range(x0, x1 + 1) if out.getpixel((x, y))[:3] not in (black,) and out.getpixel((x, y))[3]]
    dy = min(col) - 2 - yb                                 # the still's own crest, set on its head as the still has it
    ring = {(x + i, y + j) for x, y in CREST for i in (-1, 0, 1) for j in (-1, 0, 1)}
    for p in ring:
        if not out.getpixel((p[0], p[1] + dy))[3]: out.putpixel((p[0], p[1] + dy), (0, 0, 0, 255))
    for p in CREST: out.putpixel((p[0], p[1] + dy), S.getpixel(p))
    g = Image.new('RGBA', (W, W), CLEAR); g.paste(out, (0, GROUND - out.getbbox()[3])); return g
LEG = {(244, 206, 128), (201, 164, 51), (148, 112, 61)}
def stilt(x, y):                                           # which of the still's four stilts a px is on: 0 1 | 2 3, left to right
    fx, fy = x - 8, y - 5
    if fy < 34 or S.getpixel((x, y))[:3] not in LEG or not S.getpixel((x, y))[3]: return -1
    if fx < 30: return 0 if fx < 17.5 - (fy - 36) * 5.5 / 33 else 1
    if fy < 48 and S.getpixel((x, y))[:3] == (244, 206, 128): return 3     # only the near stilts are the light colour
    return 3 if fx > 40.0 + (fy - 38) * 6.5 / 31 else 2
def walk(up, lean):                                        # `up`: lifted stilts, stiff, no knees: -1 the far left and near right, 1 the others
    if not up: return S.copy()
    lifts = {0: 6, 2: 4} if up < 0 else {3: 6, 1: 4}
    body = S.copy(); legs = Image.new('RGBA', (W, W), CLEAR)
    where = {(x, y): stilt(x, y) for y in range(W) for x in range(W)}
    for p, k in where.items():
        if k in lifts: body.putpixel(p, CLEAR)
    for y in range(39, W):                                 # ...and their own outline with them
        for x in range(W):
            if 0 <= y - 9 < 40 and x - 8 > 36 and body.getpixel((x, y))[:3] in LEG and where.get((x, y), -1) < 0: body.putpixel((x, y), (0, 0, 0, 255)); continue
            if body.getpixel((x, y))[:3] == (0, 0, 0) and body.getpixel((x, y))[3]:
                n = {where.get((x + i, y + j), -1) for i in (-1, 0, 1) for j in (-1, 0, 1)} - {-1}
                if n and n <= set(lifts): body.putpixel((x, y), CLEAR)
    for k, lift in lifts.items():
        px = {p for p, q in where.items() if q == k}; top = min(p[1] for p in px)
        ring = {(x + i, y + j) for x, y in px for i in (-1, 0, 1) for j in (-1, 0, 1)} - px
        for p in ring:
            if p[1] - lift >= top: legs.putpixel((p[0], p[1] - lift), (0, 0, 0, 255))
        for p in px:
            if p[1] - lift >= top: legs.putpixel((p[0], p[1] - lift), S.getpixel(p))
    legs.alpha_composite(body); o = Image.new('RGBA', (W, W), CLEAR)
    for y in range(W):                                     # the weight goes over to the side it stands on
        dx = lean if y < 42 else round(lean * (GROUND - y) / (GROUND - 42))
        for x in range(W):
            if 0 <= x - dx < W and legs.getpixel((x - dx, y))[3]: o.putpixel((x, y), legs.getpixel((x - dx, y)))
    return o
main = [S, load('idle-a', 2), load('lick-a', 6), load('idle-a', 7), load('lick-a', 5)]
lick = [load('lick-a', 8), load('lick-a', 4), load('lick-a', 7), walk(-1, 2), walk(0, 0), walk(1, -2), walk(0, 0)]
allf = [f.getbbox() for f in main + lick]
CX = 10 + 29.5                                             # the old sheet's middle: it stands where it stood
half = int(max(max(CX - b[0], b[2] - CX) for b in allf) + .5); BOX = (int(CX - half + .5), min(b[1] for b in allf), int(CX + half + .5), GROUND)
print('box', BOX)
def out(name, fr):
    fr = [f.crop(BOX) for f in fr]; w, h = fr[0].size; n = len(fr); print(name, w, h)
    for i, f in enumerate(fr): print(i, f.getbbox(), st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', '%s_%d.png' % (name, i)))
    sheet = Image.new('RGBA', (w * n * 8, h), CLEAR)
    for d in range(8):
        for i, f in enumerate(fr): sheet.paste(f, ((d * n + i) * w, 0))
    sheet.save(os.path.join(HERE, '39_ajaju%s.png' % ('' if name == 'main' else '_' + name))); return fr
main, lick = out('main', main), out('lick', lick)
Z = 5; cw, ch = main[0].size
def big(f): bg = Image.new('RGB', (cw * Z, ch * Z)); g = f.resize((cw * Z, ch * Z), 0); bg.paste(g, (0, 0), g); return bg
o = Image.new('RGB', (cw * Z * 5 + 40, ch * Z * 3 + 20), (90, 90, 110))
for r, fs in enumerate((main, lick[:3], lick[3:])):
    for i, f in enumerate(fs): o.paste(big(f), (i * (cw * Z + 10), r * (ch * Z + 10)))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(f) for f in main * 2 + lick[:3] + lick[3:] * 2]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
