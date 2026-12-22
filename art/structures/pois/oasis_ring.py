"""The ring of stones round an oasis's pool, after the hot spring's (poi_design.hot_spring).

    python art/structures/pois/oasis_ring.py [out.png]

The user, 2026-12-17: the oasis "pool" should use the hot spring's rocks, kept
the size it is. The pool is still the game's own water -- pond tiles, the field
outline the game rounds them to, the water to every rule -- and this is only
the stones, laid on its shore over that outline: a circle of radius ~41 px
round the pool's middle (stamp_dungeon_surround: R 2.5 tiles about
(ex + 0.5, ey - 2.5)), which the drawn shore follows to a pixel or so.

112 x 112, seven cells by seven, the middle of the pool at (56, 56): cell
(0, 0) is the tile (ex - 3, ey - 6). Open at the bottom, where the ladder
stands on the shore. Transparent everywhere else.
"""
import math, os, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from poi_design import PAL, blank, ellipse, piece, outline  # noqa: E402

W = H = 112
CX = CY = 56
R = 41.0          # the drawn shore, measured off the game (seed 1755, 1494,360)
GAP = 0.32        # radians either side of straight down left open for the ladder


def oasis_ring():
    g = blank(W, H)
    n = 30
    stones = []
    for k in range(n):
        t = 2 * math.pi * k / n + math.pi / n
        if abs(((t - math.pi / 2) + math.pi) % (2 * math.pi) - math.pi) < GAP:
            continue
        stones.append((CX + R * math.cos(t), CY + R * math.sin(t), k))
    for cx, cy, k in sorted(stones, key=lambda s: s[1]):       # the nearer row over the farther
        rx, ry = 4.6 + (k * 7 % 3) * 0.5, 3.9 + (k * 5 % 3) * 0.5
        p = blank(W, H)
        for y in range(H):
            for x in range(W):
                if ellipse(cx, cy, rx, ry)(x, y):
                    u, v = (x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry
                    p[y][x] = '1' if u + v < -0.45 else '3' if u + v > 0.6 else '2'
        piece(g, p)
    return outline(g)


def image(g):
    im = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    for y, row in enumerate(g):
        for x, c in enumerate(row):
            if c != '.':
                h = PAL[c]
                im.putpixel((x, y), (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), 255))
    return im


if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, 'oasis_ring.png')
    image(oasis_ring()).save(out)
    print(out)
