"""The giant chessboard in the houses' oblique projection (the user, 2026-12-15: "chess board
should be oblique projected"): the board a sandstone slab, its front edge square on, its ranks
going back up and to the right, half a square's depth each (as the houses' depth reads), the
pieces stood on their squares. One block a state, and <name>_feet.png the pieces alone (what
is solid; the board is walked on).

    python art/structures/pois/chess_oblique.py   # -> chess_board.png, chess_board_solved.png (+ _feet_<n>, a piece each), chess_mock.png
"""
import os
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
rgb = lambda h: tuple(int(h[i:i + 2], 16) for i in (0, 2, 4)) + (255,)
K, CLEAR = rgb('000000'), (0, 0, 0, 0)
LIGHT, DARK, EDGE = rgb('b29e5c'), rgb('785830'), rgb('493712')
S, R, T = 16, 8, 4                 # a square's width, a rank's depth on screen, the slab's thickness
W, H = 208, 112
X0, BASE = 2, H - 3                # the board's front left corner, on the ground


def at(f, rf, u=0.5, v=0.5):
    """Screen point of square (file f, rank rf counted from the front), u across it, v back."""
    d = (rf + v) * R
    return X0 + (f + u) * S + d, BASE - T - d


def board():
    im = Image.new('RGBA', (W, H), CLEAR)
    p = im.load()
    for rf in range(8):
        for f in range(8):
            c = LIGHT if (f + (7 - rf)) % 2 == 0 else DARK     # a8 light, as the old board had it
            for d in range(rf * R, (rf + 1) * R):
                for x in range(f * S, (f + 1) * S):
                    p[X0 + x + d, BASE - T - d] = c
    for x in range(8 * S):                                     # its front edge
        for z in range(T):
            p[X0 + x, BASE - z] = EDGE
    for d in range(8 * R):                                     # and its right side, in shade
        for z in range(T):
            p[X0 + 8 * S - 1 + d, BASE - z - d] = EDGE
    return im


def outline(im):
    p = im.load()
    ink = [(x, y) for y in range(H) for x in range(W) if p[x, y][3] and p[x, y] != K]
    for x, y in ink:
        for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            q, r = x + dx, y + dy
            if 0 <= q < W and 0 <= r < H and not p[q, r][3]:
                p[q, r] = K
    return im


def keep4(im):
    """A cell over four colours gives up its least-used, to the nearest colour left in it."""
    p = im.load()
    for cy in range(0, H, 16):
        for cx in range(0, W, 16):
            while True:
                n = {}
                for y in range(cy, cy + 16):
                    for x in range(cx, cx + 16):
                        if p[x, y][3]:
                            n[p[x, y]] = n.get(p[x, y], 0) + 1
                if len(n) <= 4:
                    break
                lo = min(n, key=n.get)
                to = min((c for c in n if c != lo), key=lambda c: sum((a - b) ** 2 for a, b in zip(c[:3], lo[:3])))
                for y in range(cy, cy + 16):
                    for x in range(cx, cx + 16):
                        if p[x, y] == lo:
                            p[x, y] = to
    return im


def piece_img(name):
    im = Image.open(os.path.join(HERE, name + '_feet.png')).convert('RGBA')
    return im.crop(im.getbbox())


# (piece, file, rank from a8's row: 0 the far rank) -- the old board's squares (poi_layout.inc)
OPEN = [('king_b_edge', 0, 0), ('king_w', 1, 2), ('knight_b', 4, 3), ('knight_w', 3, 5), ('rook_w', 7, 7)]
SOLVED = [('king_w', 1, 2), ('knight_b', 4, 3), ('knight_w', 3, 5), ('rook_w_edge', 7, 0)]


def state(pieces):
    b = outline(board())
    feet = []
    for name, f, r in sorted(pieces, key=lambda t: t[2]):     # far ranks first
        pc = piece_img(name)
        x, y = at(f, 7 - r)
        pos = (round(x - pc.width / 2), round(y + 2 - pc.height))
        b.alpha_composite(pc, pos)
        one = Image.new('RGBA', (W, H), CLEAR)
        one.alpha_composite(pc, pos)
        feet.append(one)
    return keep4(b), feet


if __name__ == '__main__':
    out = {}
    for name, pieces in (('chess_board', OPEN), ('chess_board_solved', SOLVED)):
        b, feet = state(pieces)
        b.save(os.path.join(HERE, name + '.png'))
        for i, f in enumerate(feet):                           # nearer pieces later: they win where they overlap
            f.save(os.path.join(HERE, '%s_feet_%d.png' % (name, i)))
        out[name] = b
        cells = [len({c for c in b.crop((cx, cy, cx + 16, cy + 16)).getdata() if c[3]}) for cy in range(0, H, 16) for cx in range(0, W, 16)]
        print(name, b.size, 'most colours in a cell:', max(cells))
    # the mock: old board and new, the player and a desert house, 3x
    ST = os.path.join(HERE, '..')
    player = Image.open(os.path.join(HERE, '..', '..', '..', 'assets', 'npcs', 'farmer.png')).convert('RGBA').crop((0, 0, 14, 20))
    house = Image.open(os.path.join(ST, 'houses', 'house4.png')).convert('RGBA')
    old = Image.new('RGBA', (128, 160), CLEAR)
    for r in range(8):
        for f in range(8):
            sq = Image.open(os.path.join(HERE, 'square_light.png' if (f + r) % 2 == 0 else 'square_dark.png')).convert('RGBA')
            old.alpha_composite(sq, (f * 16, 32 + r * 16))
    for name, f, r in OPEN:
        pc = piece_img(name)
        old.alpha_composite(pc, (f * 16 + 8 - pc.width // 2, 32 + r * 16 + 15 - pc.height))
    items = [player, house, old, out['chess_board'], out['chess_board_solved']]
    m = Image.new('RGBA', (sum(i.width + 10 for i in items) + 10, 170), rgb('f0e880'))
    x = 10
    for i in items:
        m.alpha_composite(i, (x, 165 - i.height)); x += i.width + 10
    m.resize((m.width * 2, m.height * 2), Image.NEAREST).save(os.path.join(HERE, 'chess_mock.png'))
