"""A landmark draft (pixellab-out/landmark-<name>) brought to game size, as the start of its
drawing in lm_set.py: shrunk to its cells, each pixel the commonest colour of its block,
snapped to its materials' tones (drafts.py), its dark lines kept as the black line, the line
round it drawn again, and specks of one pixel taken back into what is round them.

The result is a grid of PAL letters; lm_set.py lays fixes over it per design (a missing line,
a tone moved), so what is drawn stays in code.
"""
import glob, os
from collections import Counter
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..', '..'))

# drafts.py's materials as PAL letters, lit to dark (poi_design.PAL)
MATS = {'wood': 'LMD', 'bark': 'lmd', 'stone': '123', 'waste': '789', 'sandstone': '456',
        'foliage': 'gGh', 'red': 'prR', 'ice': 'iIj', 'bone': 'bBy', 'void': 'xXV', 'char': '39d',
        'snow': 'wsS'}


def draft_path(name):
    fs = sorted(glob.glob(os.path.join(ROOT, 'pixellab-out', 'landmark-' + name.replace('_', '-'), 'sprites', '*', '*.png')))
    return fs[-1] if fs else None


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def trace(name, W, H, mats, pal, scale=0.5, foot=1, dark=60, path=None):
    """The draft as a W x H grid of pal letters (K the line), standing `foot` rows above the bottom."""
    im = Image.open(path or draft_path(name)).convert('RGBA')
    bb = im.getbbox()
    im = im.crop(bb)
    s = min(scale, (W - 2) / im.width, (H - 1 - foot) / im.height)
    w, h = max(1, round(im.width * s)), max(1, round(im.height * s))
    px = im.load()
    letters = sorted({c for m in mats.split() for c in MATS[m]})
    cand = [(c, rgb(pal[c])) for c in letters]
    g = [['.'] * W for _ in range(H)]
    ox, oy = (W - w) // 2, H - foot - h
    for ty in range(h):
        for tx in range(w):
            x0, x1 = int(tx / s), max(int(tx / s) + 1, int((tx + 1) / s))
            y0, y1 = int(ty / s), max(int(ty / s) + 1, int((ty + 1) / s))
            blk = [px[x, y] for y in range(y0, min(y1, im.height)) for x in range(x0, min(x1, im.width))]
            solid = [p for p in blk if p[3] >= 128]
            if len(solid) * 2 < len(blk):
                continue
            # a dark pixel in the block counts as line only if most are dark; else the commonest colour
            darks = [p for p in solid if sum(p[:3]) < dark * 3]
            if len(darks) * 2 > len(solid):
                g[oy + ty][ox + tx] = 'K'
                continue
            col = Counter(p[:3] for p in solid if sum(p[:3]) >= dark * 3).most_common(1)[0][0]
            g[oy + ty][ox + tx] = min(cand, key=lambda c: sum((a - b) ** 2 for a, b in zip(col, c[1])))[0]
    # specks: a lone pixel unlike all four of its neighbours takes their commonest
    for _ in range(2):
        for y in range(1, H - 1):
            for x in range(1, W - 1):
                c = g[y][x]
                if c in '.K':
                    continue
                n = [g[y + j][x + i] for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1))]
                if c not in n:
                    m = Counter(q for q in n if q not in '.K').most_common(1)
                    if m:
                        g[y][x] = m[0][0]
    # the line round: every empty pixel beside colour is black; black with no colour beside it goes
    for y in range(H):
        for x in range(W):
            if g[y][x] == '.' and any(0 <= x + i < W and 0 <= y + j < H and g[y + j][x + i] not in '.K'
                                      for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                g[y][x] = 'K'
    for y in range(H):
        for x in range(W):
            if g[y][x] == 'K' and not any(0 <= x + i < W and 0 <= y + j < H and g[y + j][x + i] not in '.K'
                                          for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1))):
                g[y][x] = '.'
    return g
