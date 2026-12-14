"""Grootslang, front only (all 8 views), 260 ms a pose. Main sheet, 5 poses: rest; its head sinks and rises on its coils, ears fanning,
trunk swaying, rattle shaking. Trunk sheet (alt), 5 poses in the game's clock order: 0 trunk coming down, 1 trunk coming up,
2-4 TRUNK CURLED UP, its open tip at the player (the diamonds; drawn by hand). The fight's clock is not touched: the two sheets only show it.
All of it is the approved still, cut into parts and moved; only the moving trunks are PixelLab's (trunk-b, 2026-12-13; 4 generations
spent, the rest in pixellab/ not used: they lift the head off its coils). Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, CLEAR, BOX = 80, (0, 0, 0, 0), (6, 17, 73, 76)          # BOX: the still's own 67x59
S = Image.open(os.path.join(HERE, 'pixellab', 'start_80.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
BONE = {(232, 224, 192), (178, 150, 106)}
def new(): return Image.new('RGBA', (W, W), CLEAR)
def load(i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-13-trunk-b', 'f-%02d.png' % i)).convert('RGBA')
    for y in range(W):
        for x in range(W):
            c = im.getpixel((x, y))
            im.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,) if c[3] >= 128 else CLEAR)
    return im
def is_trunk(x, y): return y >= 41 and (30 <= x <= 38 if y < 60 else 28 <= x <= 38 if y <= 64 else False)
def is_tusk(x, y):
    return 35 <= y <= 50 and 24 <= x <= 44 and any(S.getpixel((x + i, y + j))[:3] in BONE for i, j in ((0, 0), (1, 0), (-1, 0), (0, 1), (0, -1)))
def is_rattle(x, y): return x >= 58 and y <= 30
BODY, HEAD, TRUNK, RATTLE = new(), new(), new(), new()
for y in range(W):
    for x in range(W):
        c = S.getpixel((x, y))
        if is_rattle(x, y): RATTLE.putpixel((x, y), c)
        elif is_trunk(x, y): TRUNK.putpixel((x, y), c)
        elif is_tusk(x, y) or (y <= 41 and x < 58): HEAD.putpixel((x, y), c)
        else: BODY.putpixel((x, y), c)
for y in range(42, 66):                                    # the coils behind the head and trunk: their own pattern, 6 px a tick, carried on
    for x in range(24, 45):
        if not BODY.getpixel((x, y))[3]: BODY.putpixel((x, y), S.getpixel((45 + (x - 45) % 6, y)))
def put(im, part, dx, dy):
    for y in range(W):
        for x in range(W):
            c = part.getpixel((x, y))
            if c[3] and 0 <= x + dx < W and 0 <= y + dy < W: im.putpixel((x + dx, y + dy), c)
def fanned(e):                                             # the ears' outer halves e px out, the gap filled with the ear
    h = HEAD.copy()
    if e:
        for y in range(18, 42):
            for x in range(W):
                if x <= 19: h.putpixel((x, y), HEAD.getpixel((x + e, y)) if x + e <= 19 else HEAD.getpixel((19, y)))
                if 50 <= x < 58: h.putpixel((x, y), HEAD.getpixel((x - e, y)) if x - e >= 50 else HEAD.getpixel((50, y)))
    return h
def cut(i, dy, rows):                                      # a PixelLab trunk, by its rows' ends, set on the still's face
    src, t = load(i), new()
    for y0, y1, a, b in rows:
        for y in range(y0, y1 + 1):
            for x in range(a, b + 1): t.putpixel((x, y + dy), src.getpixel((x, y)))
    return t
def swayed(s):
    t = new()
    for y in range(W):
        for x in range(W):
            c = TRUNK.getpixel((x, y))
            if c[3]: t.putpixel((x + (s if y >= 55 else 0), y), c)
    return t
UP = cut(2, 3, [(38, 53, 30, 37), (54, 54, 30, 38), (55, 56, 31, 39), (57, 57, 32, 39), (58, 58, 33, 39), (59, 59, 34, 38), (60, 60, 35, 37)])
TIP = """
.KLLMMMMDK.
.KLKKKKKDK.
.KLLMMMMDK.
KKKKKKKKKKK
KLLLLLLMMDK
KLLKKKKKMDK
KLKKKKKKKMK
KLKKKKKKKMK
KLLKKKKKMDK
KLLLLMMMDDK
.KMMMMDDDK.
..KKKKKKK..""".strip().split('\n')                        # the curled trunk end on, drawn by hand (PixelLab's, trunk-b 7, was too small to read)
OUT = new()
for j, r in enumerate(TIP):
    for i, c in enumerate(r):
        if c != '.': OUT.putpixel((29 + i, 41 + j), {'K': (0, 0, 0), 'L': (188, 190, 202), 'M': (151, 151, 170), 'D': (89, 89, 101)}[c] + (255,))
DOWN = cut(8, 1, [(40, 56, 29, 37), (57, 57, 30, 38), (58, 58, 30, 40), (59, 59, 31, 42), (60, 62, 31, 42), (63, 63, 32, 42), (64, 64, 34, 41), (65, 65, 36, 40)])
def pose(sink, ears, trunk, shake, push=0):
    im = BODY.copy(); put(im, RATTLE, shake, 0); put(im, trunk, 0, sink + push); put(im, fanned(ears), 0, sink); return im
main = [pose(0, 0, TRUNK, 0), pose(1, 1, swayed(1), 1), pose(2, 2, swayed(1), -1), pose(1, 1, swayed(-1), 1), pose(0, 0, swayed(-1), -1)]
trunk = [pose(0, 0, DOWN, 0), pose(0, 1, UP, 1), pose(1, 2, OUT, -1), pose(0, 2, OUT, 1, 1), pose(1, 1, OUT, -1)]
assert main[0].tobytes() == S.tobytes(), 'the rest pose is the still'
def out(name, fr):
    fr = [f.crop(BOX) for f in fr]; w, h = fr[0].size; n = len(fr); print(name, w, h)
    for i, f in enumerate(fr): print(i, f.getbbox(), st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', '%s_%d.png' % (name, i)))
    sheet = Image.new('RGBA', (w * n * 8, h), CLEAR)
    for d in range(8):
        for i, f in enumerate(fr): sheet.paste(f, ((d * n + i) * w, 0))
    sheet.save(os.path.join(HERE, '27_grootslang%s.png' % ('' if name == 'main' else '_' + name))); return fr
main, trunk = out('main', main), out('trunk', trunk)
Z = 5; cw, ch = main[0].size
def big(f): bg = Image.new('RGB', (cw * Z, ch * Z)); g = f.resize((cw * Z, ch * Z), 0); bg.paste(g, (0, 0), g); return bg
o = Image.new('RGB', (cw * Z * 5 + 40, ch * Z * 2 + 10), (90, 90, 110))
for r, fs in enumerate((main, trunk[1:] + trunk[:1])):     # shown in the order it plays
    for i, f in enumerate(fs): o.paste(big(f), (i * (cw * Z + 10), r * (ch * Z + 10)))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(f) for f in main + main[:1] + trunk[1:] + trunk[:1] + main[1:]]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
