"""The tree places of batch 2, built on the game's own tree (art/structures/trees/), not drawn
anew: the user, 2026-12-15, "the sprite doesnt fit the tree one used". The same 16x32 tree
the forest is made of, with only what makes the place added, at most 4 colours in a cell.

    python art/structures/pois/tree_pieces.py    # -> rope_swing_f<n>.png, key_tree.png, kite_tree.png, tree_mock.png
"""
import os
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
TREES = os.path.join(HERE, '..', 'trees')
rgb = lambda h: tuple(int(h[i:i + 2], 16) for i in (0, 2, 4)) + (255,)
K, CLEAR = rgb('000000'), (0, 0, 0, 0)
ROPE, ROPE_D = rgb('e8e0c0'), rgb('b2966a')            # bone: rope
SEAT = rgb('967448')                                    # wood: the plank
KEY, KEY_D = rgb('f4ce80'), rgb('b29e5c')               # sandstone: brass
RED = [rgb('ec8476'), rgb('b70000'), rgb('7c0a1b')]     # the kite
G_MID = rgb('058f3a')

tree = lambda n='tree_clumps': Image.open(os.path.join(TREES, n + '.png')).convert('RGBA')


def put(im, pts, c):
    p = im.load()
    for x, y in pts:
        if 0 <= x < im.width and 0 <= y < im.height:
            p[x, y] = c


def rope_swing(swing):
    """Two trees, a cell between, a rope swing hung from a line tied crown to crown.
    swing: the seat's sway in px, -2..2 (the ambient beat's three frames)."""
    im = Image.new('RGBA', (48, 32), CLEAR)
    im.alpha_composite(tree('tree_clumps'), (0, 0))
    im.alpha_composite(tree('tree_three_lobe'), (32, 0))
    put(im, [(x, 9) for x in range(16, 32)], K)                     # the line, crown to crown
    put(im, [(x, 10) for x in range(16, 32)], ROPE_D)
    top, seat_y = 11, 25
    for side in (19, 28):                                            # two ropes down to the plank
        for y in range(top, seat_y):
            x = side + round(swing * (y - top) / (seat_y - top))
            put(im, [(x, y)], ROPE)
    sx = 18 + swing
    put(im, [(x, seat_y) for x in range(sx, sx + 12)], K)            # the plank, outlined
    put(im, [(x, seat_y + 1) for x in range(sx, sx + 12)], SEAT)
    put(im, [(x, seat_y + 2) for x in range(sx, sx + 12)], K)
    put(im, [(sx - 1, seat_y + 1), (sx + 12, seat_y + 1)], K)
    return im


# keys on strings tied to the crown's edge, hanging out into cells of their own either side:
# (x of the string, the crown's edge it is tied to, how far down the key hangs)
KEY_AT = [(14, 16, 9), (12, 16, 17), (14, 16, 22), (33, 31, 7), (35, 31, 14), (33, 31, 21)]


def key_tree():
    """The forest's own tree, untouched, a cell either side of it hung with brass keys on strings
    from the crown, so no cell has more than its four colours."""
    im = Image.new('RGBA', (48, 32), CLEAR)
    im.alpha_composite(tree('tree_three_lobe'), (16, 0))
    for x, edge, y in KEY_AT:
        top = y - 3
        put(im, [(xx, top) for xx in range(min(x, edge), max(x, edge) + 1)], K)     # tied to the crown
        put(im, [(x, yy) for yy in range(top, y)], K)                               # the string
        # the key: a round bow, then the shaft and its bit, outlined
        put(im, [(x - 1, y), (x, y), (x + 1, y), (x - 2, y + 1), (x + 2, y + 1), (x - 2, y + 2), (x + 2, y + 2),
                 (x - 1, y + 3), (x + 1, y + 3), (x - 1, y + 4), (x + 1, y + 4), (x - 1, y + 5), (x + 1, y + 5),
                 (x - 1, y + 6), (x, y + 7), (x + 2, y + 5), (x + 2, y + 6), (x + 1, y + 7)], K)
        put(im, [(x - 1, y + 1), (x, y + 1), (x + 1, y + 1), (x - 1, y + 2), (x + 1, y + 2)], KEY)
        put(im, [(x, y + 2)], CLEAR)
        put(im, [(x, y + 3), (x, y + 4), (x, y + 5), (x, y + 6), (x + 1, y + 6)], KEY_D)
    return im


def kite_tree():
    """The forest's tree with a kite caught at its top: the kite in a cell of its own above the
    crown (black and its three reds), its string a black line down the tree's side to the ground."""
    im = Image.new('RGBA', (16, 48), CLEAR)
    im.alpha_composite(tree('tree_clumps'), (0, 16))
    cx, cy = 9, 7                                                   # the kite: a diamond, cross spars
    for dy in range(-6, 7):
        w = 5 - abs(dy) * 5 // 6
        for dx in range(-w, w + 1):
            edge = abs(dx) == w or abs(dy) == 6
            c = K if edge else (RED[0] if dx < 0 and dy < 0 else RED[2] if dx > 0 and dy > 0 else RED[1])
            put(im, [(cx + dx, cy + dy)], c)
    put(im, [(cx, cy + d) for d in range(-5, 6)], RED[2])
    put(im, [(cx + d, cy) for d in range(-4, 5)], RED[2])
    # the tail: bows down the left in the kite's own cell
    for i, (x, y) in enumerate([(4, 12), (2, 14)]):
        put(im, [(x, y), (x + 1, y + 1), (x - 1, y + 1), (x, y + 1)], K)
        put(im, [(x, y + 1)], RED[1])
    # the string: from the kite's foot down the tree's right side to the ground
    put(im, [(cx + 1, cy + 7), (cx + 2, cy + 8)], K)
    put(im, [(15, y) for y in range(18, 47)], K)
    put(im, [(cx + 3, 15), (cx + 4, 16), (cx + 5, 17), (14, 18)], K)
    return im


def cells_ok(im, name):
    bad = []
    for cy in range(0, im.height, 16):
        for cx in range(0, im.width, 16):
            cols = {c for c in im.crop((cx, cy, cx + 16, cy + 16)).getdata() if c[3]}
            if len(cols) > 4: bad.append((cx // 16, cy // 16, len(cols)))
    print(f'{name:14} {im.size}  ' + ('ok' if not bad else f'TOO MANY COLOURS {bad}'))


if __name__ == '__main__':
    out = {}
    for i, s in enumerate((-2, 0, 2)):
        out[f'rope_swing_f{i}'] = rope_swing(s)
    out['key_tree'] = key_tree()
    out['kite_tree'] = kite_tree()
    for n, im in out.items():
        cells_ok(im, n); im.save(os.path.join(HERE, n + '.png'))
    # a mock-up: each among the forest's own trees, beside the player, 4x
    player = Image.open(os.path.join(HERE, '..', '..', '..', 'assets', 'npcs', 'farmer.png')).convert('RGBA').crop((0, 0, 14, 20))
    scenes = [('4edc4a', [tree(), out['rope_swing_f0'], tree('tree_three_lobe'), out['rope_swing_f2']]),
              ('4edc4a', [tree('tree_three_lobe'), tree(), out['key_tree'], tree(), tree('tree_three_lobe')]),
              ('a8f0bc', [tree(), out['kite_tree'], tree('tree_three_lobe')])]
    rows = []
    for g, items in scenes:
        items = [player] + items
        r = Image.new('RGBA', (sum(i.width + 6 for i in items) + 6, 54), rgb(g))
        x = 6
        for i in items:
            r.alpha_composite(i, (x, 52 - i.height)); x += i.width + 6
        rows.append(r)
    W = max(r.width for r in rows)
    m = Image.new('RGBA', (W, sum(r.height for r in rows)), rgb('404040'))
    y = 0
    for r in rows:
        m.alpha_composite(r, (0, y)); y += r.height
    m.resize((m.width * 5, m.height * 5), Image.NEAREST).save(os.path.join(HERE, 'tree_mock.png'))
