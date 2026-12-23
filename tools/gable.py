"""The first house's whole roof for the starting town's houses with a porch (the user, 2026-12-23:
"every roof with the porch roof gets the same whole roof"): the front gable with its white trim, the
shingles running back from it to a point, the boards of the deep side wall, the chimney. Measured
off art/concept/restyle/v4/before/house0.png, and drawn from these rules for any front wall's width;

    python tools/gable.py      # draws the first house's by them and compares it with the picture

Used by tools/first_house_style.py for the pixels and by art/structures/houses/house*_design.py
for the collision and depth, as tools/porch.py is.
"""
import os
from PIL import Image

import porch

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEEP = 24                                       # the side wall's columns, and the ridge's run back
SOLID = 16                                      # how far behind the front wall the feet are stopped
EAVE = 8                                        # the trim's outer foot stands this far over the gable's base
WINDOW = 16                                     # the upstairs windows, in from the wall's edges and over the base
# name: the gable's base row, the last over the wall or the porch's roof
GABLE = {'house2': 79, 'house4': 63, 'house6': 63}
FIRST = (8, 71, 95, 63)                         # the first house: wall left and right, its foot, the gable's base


def shingle(x, y):
    return y % 4 == 3 or x % 4 == (2 if y % 4 == 2 else 3)


def first_house():
    return Image.open(os.path.join(ROOT, 'art', 'concept', 'restyle', 'v4', 'before', 'house0.png')).convert('RGBA')


def size(name):
    x0, xc, foot = porch.PORCH[name][:3]
    return x0, xc, foot, GABLE[name]


def roof(x0, xc, foot, base):
    """{(x, y): tone} of all of it but the windows and the chimney. Tones: K black, W the trim,
    R the shingles, B the siding, L the line under each board, S the side wall."""
    eave = base - EAVE
    half = (xc - x0) // 2                                            # the apex, in from either edge
    top = eave - half
    px = {}
    for y in range(top - DEEP, base + 1):                            # the shingles
        for x in range(x0, xc + DEEP + 1):
            if x0 + eave <= x + y <= xc + eave + 1 and x - y <= xc - half - top + 2 * DEEP:
                px[(x, y)] = 'K' if shingle(x, y) or x + y == xc + eave + 1 else 'R'
    for x in range(xc + 1, xc + DEEP + 1):                           # the side wall's slanting boards
        for y in range(xc + eave + 2 - x, foot - (x - xc) + 1):
            px[(x, y)] = 'K' if (x + y - xc - eave - 1) % 4 == 0 else 'S'     # in step with the eave
    for x in range(x0, xc + 1):                                      # the gable: rows down from its outer edge
        for y in range(top, base + 1):
            k = y - eave + min(x - x0, xc - x)
            if k < 0 or k == 0 and xc - x < x - x0:
                continue
            px[(x, y)] = 'K' if k in (0, 5) or 5 < k < 9 and y % 4 == 0 else 'W' if k < 5 \
                else 'L' if k < 9 or y % 4 == 0 else 'B'
    return px


def chimney(x0, xc, foot, base):
    """{(x, y): colour}: the first house's own pixels, standing on the trim as there."""
    p = first_house().load()
    dx, dy = x0 - FIRST[0], base - FIRST[3]
    return {(x + dx, y + dy): p[x, y][:3] for y in range(20, 48) for x in range(16, 39)
            if p[x, y][3] and x + y < FIRST[0] + FIRST[3] - EAVE}


def windows(x0, xc, foot, base):
    """The left top corners of the two upstairs."""
    return [(x0 + WINDOW, base - 15), (xc - WINDOW - 7, base - 15)]


def side_windows(x0, xc, foot, base):
    """{(x, y): tone} of the side wall's two windows, where they part from its boards."""
    p = first_house().load()
    dx, dy = xc - FIRST[1], foot - FIRST[2]
    dy += (dx + base - FIRST[3] - dx - dy + 1) % 4 - 1               # so the boards run on through them
    out = {}
    for x in range(FIRST[1] + 1, FIRST[1] + DEEP + 1):
        for y in range(FIRST[1] + FIRST[3] - EAVE + 2 - x, FIRST[2] - (x - FIRST[1]) + 1):
            k = p[x, y][:3] == (0, 0, 0)
            if k != ((x + y) % 4 == 3):
                out[(x + dx, y + dy)] = 'K' if k else 'S'
    return out


def ground(name, design):
    """A house's design with its collision and depth those of the gabled house: the front wall over
    its foot, the side wall over its own, running back; the feet stopped as deep as at the first."""
    x0, xc, foot, base = size(name)
    w, h = design['view_w'], foot + 1
    px = set(roof(x0, xc, foot, base)) | set(chimney(x0, xc, foot, base))
    px |= {(x, y) for y in range(base + 1, foot + 1) for x in range(x0, xc + 1)}
    footy = [[(foot - max(0, x - xc)) if (x, y) in px else -1 for x in range(w)] for y in range(h)]
    feet = [''.join('#' if (x, y) in px and foot - SOLID <= y and x0 <= x - (foot - y) <= xc else '.'
                    for x in range(w)) for y in range(h)]
    design['depth'] = {'footy': footy, 'foot': feet, 'way': ['.' * w] * h}
    return design


def check():
    tone = {'K': (0, 0, 0), 'W': (252, 252, 252), 'B': (252, 252, 252), 'L': (160, 160, 160)}
    tone['R'] = tone['S'] = tone['L']
    im = first_house()
    p = im.load()
    px = {at: tone[c] for at, c in roof(*FIRST).items()}
    px.update(chimney(*FIRST))
    px.update({at: tone[c] for at, c in side_windows(*FIRST).items()})
    pane = im.crop((16, 80, 24, 93)).load()
    for wx, wy in windows(*FIRST):
        px.update({(wx + x, wy + y): pane[x, y][:3] for x in range(8) for y in range(13)})
    bad = [at for at, c in px.items() if not p[at][3] or p[at][:3] != c]
    bad += [(x, y) for y in range(64) for x in range(96) if p[x, y][3] and (x, y) not in px]
    print('the first house by these rules:', len(px), 'pixels,', len(bad), 'differ', sorted(bad)[:20])
    return not bad


if __name__ == '__main__':
    raise SystemExit(not check())
