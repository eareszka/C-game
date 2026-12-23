"""The right-hand (shaded) wall of every start-town building but the starting home, redrawn the
way the starting home's is: one flat shade tone of the wall, and a narrow black checker along the far edge.
Reads v2/fit/<name>.png, writes v3/houses/<name>.png and sides_board.png; installs nothing.

    python art/concept/restyle/v3/houses/clean_sides.py
"""
import os
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
FIT = os.path.join(HERE, "..", "..", "v2", "fit_pass1")     # the pass-1 pieces; v2/fit now holds this script's results
K = (0, 0, 0)
# name: (the side's tone, the roof's first and last shingle scanline or None, the roof's fill)
SIDE = {'bookshop': ('815423', None, 'a0a0a0'), 'house2': ('c0a850', (46, 73), '107030'),
        'house3': ('792727', (37, 76), '595965'), 'house4': ('a0a0a0', (26, 61), '0050f8'),
        'house5': ('764c20', (34, 60), 'b70000'), 'house6': ('792727', (25, 59), 'a0a0a0')}
ORDER = ('house0', 'bookshop', 'house2', 'house3', 'house4', 'house5', 'house6')
GRASS = (0x2c, 0xb8, 0x44, 255)


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def clean(im, tone, rows, roof):
    w, h = im.size
    px = im.load()
    xc = max(x for x in range(w) if px[x, h - 1][3])          # the front wall's right edge
    roofc = {rgb(roof)}
    if rows:
        for y in range(rows[0], rows[1] + 1):
            for x in range(xc):
                if px[x, y][3]:
                    roofc.add(px[x, y][:3])
    roofc.discard(K)
    side = set()
    for y in range(h):
        for x in range(xc + 1, w):
            p = px[x, y]
            if p[3] and p[:3] != K and p[:3] not in roofc:
                side.add((x, y))
    xs, ys = {}, {}                                           # the dither's black: wall on all four sides of it
    for x, y in side:
        xs.setdefault(y, []).append(x); ys.setdefault(x, []).append(y)
    for y in range(h):
        for x in range(xc + 1, w):
            if px[x, y][3] and px[x, y][:3] == K and y in xs and x in ys \
                    and min(xs[y]) < x < max(xs[y]) and min(ys[x]) < y < max(ys[x]):
                side.add((x, y))
    out = im.copy()
    op = out.load()
    right = {}
    for x, y in side:
        right[y] = max(right.get(y, 0), x)
    for x, y in side:                                         # the starting home's way: flat, and a
        edge = right[y] - x < 4 and (x + y) % 2               # four-pixel black checker along the far edge
        op[x, y] = (K if edge else rgb(tone)) + (255,)
    return out


def main():
    old = {n: Image.open(os.path.join(FIT, n + '.png')).convert('RGBA') for n in ORDER}
    new = {n: (clean(old[n], *SIDE[n]) if n in SIDE else old[n]) for n in ORDER}
    for n in SIDE:
        new[n].save(os.path.join(HERE, n + '.png'))
    w = sum(i.width + 6 for i in old.values()) + 6
    hh = max(i.height for i in old.values()) - 8
    b = Image.new('RGBA', (w, hh * 2), GRASS)
    for r, s in enumerate((old, new)):
        x = 6
        for n in ORDER:
            b.alpha_composite(s[n], (x, (r + 1) * hh - 4 - s[n].height))
            x += s[n].width + 6
    b.resize((w * 2, hh * 4), Image.NEAREST).save(os.path.join(HERE, 'sides_board.png'))
    print(w * 2, hh * 4)


if __name__ == '__main__':
    main()
