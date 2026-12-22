"""Leucrocotta, two sheets, from the approved still (41x60) and PixelLab (2026-12-18, 6 generations: the turnaround 1,
the call 1, the gallops right and left 2 each).
Main (front, 260 ms a pose, one call a loop): 0 a step (the diagonal pair hind-left + front-right lifted), 1 a step (the
other pair) with its jaws parting, 2 JAWS GAPING (the voice), 3 jaws CLACKED shut (the bone bars) -- call-a 0, 1, 4, 7,
the steps the still's own legs lifted. Alt (the gallop, 130 ms a pose): right from gallop-east-a 4-7, left from
gallop-west-a 4-7, both drawn (the user, 2026-12-18: left and right running). Colours snapped to the still's; the
red of its open mouth to the still's dark grey (the gape) and mid brown (the tongue).
Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
CLEAR = (0, 0, 0, 0)
S = Image.open(os.path.join(HERE, 'still_41x60.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
OX, OY = 20, 10                                               # the still in the call run's 80 px canvas
PAIRS = (((7, 14), (26, 34)), ((14, 21), (34, 41)))           # the legs, x ranges in the still: hind-left + front-right, front-left + hind-right
KNEE_Y = 50                                                   # lifted from here down

def snap(c):
    r, g, b = c[:3]
    if g < 0.5 * r and b < 0.6 * r and r > 90:               # the red of its open mouth (gold keeps g > 0.6 r)
        return (52, 52, 62) if r < 170 else (129, 84, 35)
    return min(KEYS, key=lambda k: sum((a - q) ** 2 for a, q in zip(k, c[:3])))

def load(run, i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-18-' + run, 'f-%02d.png' % i)).convert('RGBA')
    W, H = im.size
    im.putdata([CLEAR if c[3] < 128 or (c[:3] == (128, 128, 128)) else snap(c) + (255,) for c in im.get_flattened_data()])
    seen, best = set(), []
    for s in [(x, y) for y in range(H) for x in range(W)]:
        if s in seen or not im.getpixel(s)[3]: continue
        comp, stack = [], [s]; seen.add(s)
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for q in ((x + a, y + b) for a in (-1, 0, 1) for b in (-1, 0, 1)):
                if 0 <= q[0] < W and 0 <= q[1] < H and q not in seen and im.getpixel(q)[3]: seen.add(q); stack.append(q)
        if len(comp) > len(best): best = comp
    o = Image.new('RGBA', (W, H), CLEAR)
    for p in best: o.putpixel(p, im.getpixel(p))
    return o

def step(f, k):
    """f: an 80 px call frame; k: which diagonal pair lifts (3 px, the body up 1)."""
    W = f.width; o = Image.new('RGBA', (W, W), CLEAR)
    lifted = lambda x, y: y - OY >= KNEE_Y and any(a <= x - OX < b for a, b in PAIRS[k])
    planted = lambda x, y: y - OY >= KNEE_Y and not lifted(x, y)
    for y in range(W):
        for x in range(W):
            c = f.getpixel((x, y))
            if c[3] and not planted(x, y): o.putpixel((x, y - (3 if lifted(x, y) else 1)), c)
    for y in range(W):                                        # the planted legs as they stand, drawn last
        for x in range(W):
            c = f.getpixel((x, y))
            if c[3] and planted(x, y): o.putpixel((x, y), c)
    for a, b in PAIRS[k]:                                     # each lifted hoof's sole gets its outline
        for x in range(OX + a, OX + b):
            ys = [y for y in range(W) if o.getpixel((x, y))[3]]
            if ys and o.getpixel((x, ys[-1]))[:3] != (0, 0, 0) and ys[-1] + 1 < W: o.putpixel((x, ys[-1] + 1), (0, 0, 0, 255))
    return o

def box(frames, mid=None):
    b = [f.getbbox() for f in frames]
    if mid is None: return (min(q[0] for q in b), min(q[1] for q in b), max(q[2] for q in b), max(q[3] for q in b))
    half = int(max(max(mid - q[0], q[2] - mid) for q in b) + 0.999)
    return (int(mid) - half, min(q[1] for q in b), int(mid) + half + 1, max(q[3] for q in b))

call = [load('call-a', i) for i in (0, 1, 4, 7)]
main = [step(call[0], 0), step(call[1], 1), call[2], call[3]]
BM = box(main, OX + 20)                                       # centred on the still's middle column
main = [f.crop(BM) for f in main]
right = [load('gallop-east-a', i) for i in (4, 5, 6, 7)]
left = [load('gallop-west-a', i) for i in (4, 5, 6, 7)]
BG = box(right + left)
right = [f.crop(BG) for f in right]; left = [f.crop(BG) for f in left]
w, h = main[0].size; gw, gh = right[0].size
print('main box', BM, 'size', w, h, '| gallop box', BG, 'size', gw, gh)
for nm, fr in (('call', main), ('right', right), ('left', left)):
    for i, f in enumerate(fr): print(nm, i, st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', '%s_%d.png' % (nm, i)))

def sheet(dirs, path):
    """dirs: 8 lists of frames, D DR R UR U UL L DL."""
    fw, fh = dirs[0][0].size; n = len(dirs[0])
    o = Image.new('RGBA', (fw * n * 8, fh), CLEAR)
    for d, fr in enumerate(dirs):
        for k, f in enumerate(fr): o.paste(f, ((d * n + k) * fw, 0))
    o.save(os.path.join(HERE, path))
sheet([main] * 8, '86_leucrocotta.png')
sheet([right, right, right, right, left, left, left, left], '86_leucrocotta_gallop.png')   # D DR R UR (right) U UL L DL (left)

Z = 4
def big(f): o = Image.new('RGB', (f.width * Z, f.height * Z)); g = f.resize((f.width * Z, f.height * Z), 0); o.paste(g, (0, 0), g); return o
rows = [main, right, left]
o = Image.new('RGB', ((gw * Z + 10) * 4, (gh * Z + 10) * 3), (90, 90, 110))
for r, fr in enumerate(rows):
    for i, f in enumerate(fr): o.paste(big(f), (i * (gw * Z + 10) + (gw - f.width) * Z // 2, r * (gh * Z + 10) + (gh - f.height) * Z))
o.save(os.path.join(HERE, 'review', 'board.png'))
def frame(f):
    c = Image.new('RGB', (gw * Z, gh * Z), (0, 0, 0)); c.paste(big(f), ((gw - f.width) * Z // 2, (gh - f.height) * Z)); return c
seq = [frame(f) for f in main * 3] ; seq[0].save(os.path.join(HERE, 'review', 'preview_call_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0)
seq = [frame(f) for f in right * 3 + left * 3]; seq[0].save(os.path.join(HERE, 'review', 'preview_gallop_130.gif'), save_all=True, append_images=seq[1:], duration=130, loop=0)
