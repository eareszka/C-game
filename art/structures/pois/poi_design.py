"""The unique places' objects at game size, one function each (batch 1).

    python art/structures/pois/poi_design.py            # every piece, -> art/structures/pois/<name>.png
    python art/structures/pois/poi_design.py pulpit     # one

Shapes from the PixelLab drafts (pixellab-out/poi-*), sizes from what already stands in the
game (size_reference.png): a person is 14x20, a house door 14x24, a wagon 46x30, a fence
post 15 tall, a trough 26x12. Objects keep the objects' rule of OVERWORLD_STYLE.md (a black
line round, three tones and black, flat, lit upper left); the made things are in the houses'
projection. No 16px cell holds more than four colours. People are poi_npcs.py.
"""
import math, os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
ST = os.path.join(HERE, '..')
for p in (os.path.join(ST, '..', '..', 'tools'), os.path.join(ST, 'props', 'forest'), os.path.join(ST, 'props', 'snow')):
    sys.path.insert(0, p)
from entrance_shapes import Scene
from forest_design import blank, outline, stroke, ellipse, write
from snow_design import piece, keep4

# tools/overworld_style.py MATERIALS, lit to dark
PAL = {'K': '000000',
       'L': '967448', 'M': '785830', 'D': '493712',       # wood
       'l': '605028', 'm': '463422', 'd': '2d230c',       # bark
       '1': 'c6ccda', '2': '9797aa', '3': '595965',       # stone
       '7': '9797aa', '8': '595965', '9': '34343e',       # waste stone
       '4': 'f4ce80', '5': 'b29e5c', '6': '785830',       # sandstone
       'g': '05c43a', 'G': '058f3a', 'h': '235436',       # foliage
       'r': 'b70000', 'R': '7c0a1b', 'p': 'ec8476',       # red
       'w': 'fcfcfc', 's': 'dcf0ff', 'S': 'a4aaba',       # snowpack
       'i': 'dcf0ff', 'I': '84a7e9', 'j': '3e91cc',       # ice
       'b': 'e8e0c0', 'B': 'b2966a', 'y': 'fae488',       # bone, lamplight
       'a': '5c94fc',                                     # water
       'v': '2c0c47', 'V': '301b5a', 'x': 'b69cee', 'X': '664b95'}     # void, its light


def read(path, names):
    """An existing drawing as a grid, its colours named."""
    im = Image.open(os.path.join(ST, path)).convert('RGBA')
    return [['.' if im.getpixel((x, y))[3] < 128 else names['%02x%02x%02x' % im.getpixel((x, y))[:3]]
             for x in range(im.width)] for y in range(im.height)]


def box(sc, pid, x0, x1, d0, d1, z0, z1, tones, top=None):
    """A block in the houses' projection: top lit, front its mid tone, east side in shade."""
    l, m, d = tones
    pts = [(x, d0, z, m) for x in range(x0, x1 + 1) for z in range(z0, z1 + 1)]
    pts += [(x1, dd, z, d) for dd in range(d0 + 1, d1 + 1) for z in range(z0, z1 + 1)]
    pts += [(x, dd, z1, top or l) for dd in range(d0, d1 + 1) for x in range(x0, x1)]
    sc.points(pid, pts)


def dome(W, H, cx, base, rx, ry, tones, lit=-0.95, dark=0.55):
    g = blank(W, H)
    for y in range(H):
        for x in range(W):
            u, v = (x + 0.5 - cx) / rx, (y + 0.5 - base) / ry
            if y <= base and u * u + v * v <= 1:
                g[y][x] = tones[0] if u + v < lit else tones[2] if u + (v + 1) * 0.35 > dark else tones[1]
    return g


# ---------------------------------------------------------------- forest
def charcoal_mound():
    """A hut-high earth dome over stacked logs, a black smoke hole on top, embers at its vent."""
    W = H = 48
    g = dome(W, H, 23.5, 39, 18.5, 28, 'lmd')
    g = piece(blank(W, H), g)
    for y in range(12, 16):                                     # the smoke hole
        for x in range(W):
            if ellipse(23.5, 14, 5.5, 2)(x, y):
                g[y][x] = 'K'
    for k, x0 in enumerate(range(3, 43, 5)):                    # the stakes leant round its foot
        part = blank(W, H)
        top = 34 - round(2.5 * (1 - abs(x0 + 2 - 23.5) / 20))
        for y in range(top, 45):
            for x in range(x0, x0 + 4):
                part[y][x] = 'l' if x == x0 else 'd' if x == x0 + 3 else 'm'
        piece(g, part)
    for y in range(36, 45):                                     # the vent, embers in it
        for x in range(18, 29):
            if y > 37 or 19 < x < 27:
                g[y][x] = 'K'
    for x, y in ((20, 43), (21, 42), (22, 43), (23, 41), (23, 42), (24, 43), (25, 42), (26, 43), (22, 42), (24, 42), (21, 43), (23, 43), (25, 43)):
        g[y][x] = 'r'
    for y in range(32, 48):                                     # room for the embers in that cell
        for x in range(16, 32):
            if g[y][x] == 'l':
                g[y][x] = 'm'
    return outline(g)


def stump_throne():
    """A stump wide enough to sit in, its back left standing, moss for a cushion."""
    W = H = 32
    g, back = blank(W, H), blank(W, H)
    top = [6, 5, 3, 3, 4, 2, 2, 3, 5, 4, 6, 7, 9]
    for k, t in enumerate(top):
        for y in range(t, 22):
            back[y][9 + k] = 'd' if k > 9 or k == 5 and y > 7 else 'm'
    piece(g, back)
    seat = blank(W, H)
    for y in range(19, 30):
        f = max(0, y - 26)
        for x in range(5 - f, 27 + f):
            seat[y][x] = 'd' if x > 20 or (x in (11, 16) and y > 22) else 'm'
    for y in range(16, 24):
        for x in range(W):
            if ellipse(15.5, 19.5, 11, 3.2)(x, y):
                seat[y][x] = 'G'
    for x, y in ((7, 21), (7, 22), (8, 22), (13, 22), (13, 23), (14, 23), (19, 22)):
        seat[y][x] = 'G'
    piece(g, seat)
    return outline(g)


def tall_mushroom():
    """The little mushrooms' own red cap and white spots, grown taller than a person."""
    W, H = 16, 32
    g, stem, cap = blank(W, H), blank(W, H), blank(W, H)
    for y in range(13, 30):
        for x in range(6, 10) if y < 26 else range(5, 11):
            stem[y][x] = 'w'
    piece(g, stem)
    for y in range(4, 15):
        for x in range(W):
            if ellipse(8, 11.5, 6.2, 7.5)(x, y) and y < 14:
                cap[y][x] = 'R' if y >= 12 or x >= 12 else 'r'
    for x, y in ((5, 7), (6, 7), (5, 8), (6, 8), (9, 6), (10, 6), (9, 9), (10, 9), (10, 10), (3, 11), (4, 11)):
        cap[y][x] = 'w'
    piece(g, cap)
    return outline(g)


# ---------------------------------------------------------------- plains
def weapon_rack():
    """Three old swords stood point down in a plank trough."""
    W = H = 32
    g = blank(W, H)
    for x, top in ((6, 6), (13, 2), (20, 6)):
        s = blank(W, H)
        for y in range(top + 6, 16):
            s[y][x], s[y][x + 1] = '1', '2'
        for q in range(x - 2, x + 4):
            s[top + 5][q] = '2'
        for y in range(top, top + 5):
            s[y][x] = s[y][x + 1] = 'M'
        piece(g, s)
    sc = Scene(W, H, 26)
    box(sc, 0, 3, 23, 0, 4, 0, 5, 'LMD')
    t = sc.render()
    for y in range(H):                                          # the swords stand in its far half
        for x in range(W):
            if t.g[y][x] != '.' and not (y < 17 and g[y][x] not in '.K'):
                g[y][x] = t.g[y][x]
    return outline(g)


def rope_post():
    """A ring post, a fence post's height, a rope hitched round its middle and trailing off."""
    W, H = 16, 32
    g, p = blank(W, H), blank(W, H)
    for y in range(14, 30):
        for x in range(4, 9):
            p[y][x] = 'D' if x >= 7 else 'M'
    piece(g, p)
    for y in (19, 21):                                            # two turns of it, the post dark between
        for x in range(4, 9):
            g[y][x] = 'b'
    for x in range(4, 9):
        g[20][x] = 'D'
    r = blank(W, H)
    for x, y in ((9, 21), (10, 22), (11, 23), (11, 24), (12, 25), (12, 26), (12, 27), (13, 28), (12, 29), (11, 29)):
        r[y][x] = 'b'
    for y in range(H):
        for x in range(W):
            if r[y][x] != '.':
                g[y][x] = 'b'
    return outline(g)


def scarecrow_wrong():
    """The farms' own scarecrow, its head fallen right over onto its shoulder, hat and all."""
    s = read('props/plains/scarecrow.png', {'000000': 'K', '876a1f': 'T', 'c9a433': 't', 'b70000': 'r'})
    g = blank(16, 32)
    for y in range(11, 32):
        g[y] = list(s[y])
    head = blank(16, 32)                                         # its own head and hat, a quarter turned
    for y in range(3, 10):
        for x in range(3, 13):
            if s[y][x] != '.' and (s[y][x] != 'K' or 5 < x < 10 and y > 6):
                nx, ny = 11 - (y - 3) + 1, x - 1
                if 0 <= nx < 15 and 1 <= ny < 31:
                    head[ny][nx] = s[y][x]
    for x, y in ((7, 10), (6, 10)):                               # the neck it hangs by
        head[y][x] = 't'
    return outline(piece(g, head))


def long_table():
    """A feast for thirty: six cells of plank table at a trough's height, laid."""
    W, H = 96, 32
    sc = Scene(W, H, 28)
    for k, x in enumerate((6, 43, 79)):
        box(sc, 10 + k, x, x + 3, 1, 2, 0, 7, 'MMM')
    box(sc, 0, 3, 84, 0, 8, 7, 9, 'LMM')
    g = [list(r) for r in sc.render().g]
    for k, x in enumerate(range(10, 88, 11)):                    # plates, and between them jugs and loaves
        p = blank(W, H)
        for i in range(5):
            p[15][x + i] = 'b'
            if 0 < i < 4:
                p[14][x + i] = p[16][x + i] = 'b'
        p[15][x + 2] = 'M'
        piece(g, p)
        if k == 7:
            continue
        j = blank(W, H)
        if k % 2:
            for y in range(13, 16):
                for i in range(7 if y == 13 else 6, 9 if y == 13 else 10):
                    j[y][x + i] = 'M'
        else:
            for y in range(9, 16):
                for i in (7, 8) if y in (10, 11) else (6, 7, 8, 9) if y > 11 else (6, 7, 8):
                    j[y][x + i] = 'b' if y < 12 or i < 8 else 'M'
        piece(g, j)
    return outline(g)


def chair():
    """A plain chair, its seat at a person's knee."""
    rows = ['.KKKKKKK....', 'KLLLLLLMK...', 'KLKKKKKMK...', 'KLLLLLLMK...', 'KLKKKKKMK...', 'KLKKKKKMKK..',
            'KLLLLLLLLLK.', 'KLLLLLLLLDK.', 'KMMMMMMMDDK.', 'KMKKKKKMKDK.', 'KMK...KMKDK.', 'KMK...KMKKK.', 'KMK...KMK...', 'KKK...KKK...']
    g = blank(16, 32)
    for j, r in enumerate(rows):
        for i, c in enumerate(r):
            g[16 + j][2 + i] = c
    return g


# ---------------------------------------------------------------- desert
def wagon_burnt():
    """The burnt wagon that stood in the wasteland, the charred stubs of its hoops over it."""
    s = read('landmarks/wagon.png', {'000000': 'K', '2d230c': 'd', '605028': 'l', '463422': 'm'})
    W, H = 48, 32
    g = blank(W, H)
    for far, near in (((19, 12, 5), (14, 13, 7)), ((27, 12, 3), (22, 13, 3)), ((35, 12, 7), (30, 13, 5))):
        for x, foot, top in (far, near):                          # an upright each side, broken at its own height
            p = blank(W, H)
            for y in range(top, foot + 1):
                for q in (x, x + 1):
                    if y > top or q == x:
                        p[y][q] = 'm' if q == x else 'd'
            piece(g, p)
    arch = blank(W, H)                                            # one hoop still whole
    for x, y in ((23, 3), (24, 2), (25, 2), (26, 2), (27, 3), (24, 3), (25, 3), (26, 3)):
        arch[y][x] = 'm'
    piece(g, arch)
    for y in range(H):
        for x in range(W):
            if s[y][x] != '.':
                g[y][x] = s[y][x]
    return outline(g)


def wheel(W, H, cx, cy, r, rim='M', gap='D'):
    p = blank(W, H)
    for y in range(H):
        for x in range(W):
            u, v = x + 0.5 - cx, y + 0.5 - cy
            q = math.hypot(u, v)
            if q <= r:
                p[y][x] = rim if q > r - 1.8 or q < 1.3 or min(abs(u), abs(v)) < 0.8 else gap
    return p


def wagon_tipped():
    """A wagon overturned for cover: its plank bed upside down, axles across it, wheels in the air."""
    W, H = 48, 32
    g = blank(W, H)
    for cx in (17, 37):                                           # the far pair
        piece(g, wheel(W, H, cx, 8, 5.5))
    sc = Scene(W, H, 29)
    box(sc, 0, 4, 35, 0, 7, 0, 7, 'LMD')
    t = sc.render()
    for y in range(H):
        for x in range(W):
            if t.g[y][x] != '.':
                g[y][x] = t.g[y][x]
    for x in range(4, 36):
        g[26][x] = 'D'                                            # its planks
    for cx in (10, 30):                                           # the near pair, in their axle blocks
        b = blank(W, H)
        for y in range(18, 23):
            for x in range(cx - 2, cx + 2):
                b[y][x] = 'D'
        piece(g, b)
        piece(g, wheel(W, H, cx, 13, 6.5))
    return outline(g)


def cactus_man():
    """The desert's own saguaro in somebody's hat and long coat, the coat open down its front."""
    g = read('props/desert/saguaro_tall.png', {'000000': 'K', '058f3a': 'G', '05c43a': 'g', '235436': 'h'})
    W, H = 32, 48
    for y in range(0, 6):
        g[y] = ['.'] * W
    for y in range(16, 44):                                       # sleeves up both its arms, its front left open
        for x in range(W):
            if g[y][x] not in '.K':
                g[y][x] = 'G' if x in (13, 14, 15, 16) else 'D' if g[y][x] == 'h' and x > 16 else 'M'
    coat = blank(W, H)
    for y in range(28, 43):                                       # its skirts
        f = (y - 25) // 6
        for x in range(10 - f, 13):
            coat[y][x] = 'M'
        for x in range(17, 21 + f):
            coat[y][x] = 'D' if x >= 19 + f else 'M'
    for y in range(28, 43):
        for x in range(W):
            if coat[y][x] != '.':
                g[y][x] = coat[y][x]
    for y in range(16, 43):
        g[y][12] = g[y][17] = 'K'                                 # the two front edges
    for y in range(43, 46):
        for x in range(W):
            if g[y][x] not in '.K':
                g[y][x] = 'G'
    for y in (31, 35, 39):
        g[y][10] = 'D'                                            # buttons
    hat = blank(W, H)
    for y in range(2, 7):
        for x in range(10, 20):
            if not (y == 2 and x in (10, 14, 15, 19)):
                hat[y][x] = 'D' if y == 6 or x > 17 else 'M'
    for x in range(6, 24):
        hat[7][x] = 'M' if x < 20 else 'D'
    for x in range(8, 22):
        hat[8][x] = 'D'
    hat[6][6] = hat[6][23] = 'M'
    piece(g, hat)
    for y in range(H):                                            # three tones: the green kept flat
        for x in range(W):
            if g[y][x] in 'gh':
                g[y][x] = 'G'
    return outline(g)


def turned(profile, base=30):
    """A chess piece turned on a lathe: each row's half width, top to foot."""
    W, H = 16, 32
    g = blank(W, H)
    y0 = base - len(profile)
    for j, w in enumerate(profile):
        for x in range(8 - w, 8 + w):
            g[y0 + j][x] = '4' if x < 8 - w + max(1, w // 2) else '6' if x >= 8 + w - max(1, w // 2) else '5'
    return g


def chess_king():
    g = turned([4, 5, 5, 4, 3, 5, 5, 3, 3, 3, 3, 3, 3, 4, 4, 5, 6, 6, 6])
    c = blank(16, 32)
    for x, y in ((7, 5), (8, 5), (7, 6), (8, 6), (5, 7), (6, 7), (7, 7), (8, 7), (9, 7), (10, 7), (5, 8), (6, 8), (7, 8), (8, 8), (9, 8), (10, 8), (7, 9), (8, 9), (7, 10), (8, 10)):
        c[y][x] = '4' if x < 8 else '5'
    out = piece(blank(16, 32), c)
    piece(out, g)
    for x in range(3, 13):
        if out[15][x] not in '.K' and out[27][x] != '.':
            out[27][x] = 'K'
    return outline(out)


def chess_rook():
    g = turned([6, 6, 6, 6, 5, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 6, 6, 6])
    for y in (12, 13):
        for x in (4, 5, 10, 11):
            g[y][x] = g[y][x]
        for x in (5, 6, 9, 10):
            g[y][x] = '.'
    for x in range(3, 13):
        g[17][x] = 'K' if g[17][x] != '.' else '.'
        g[27][x] = 'K'
    return outline(g)


def chess_knight():
    rows = ['......44....', '.....4454...', '....44455...', '...444455...', '..4K4445566.', '.4444445566.', '44444445566.', '445444.5566.',
            '.55.444.566.', '....4445566.', '...44445566.', '...44455566.', '...44455566.', '....445566..', '...44455566.', '..4444555666',
            'KKKKKKKKKKKK', '444445555666', '444445555666']
    g = blank(16, 32)
    for j, r in enumerate(rows):
        for i, c in enumerate(r):
            if c != '.':
                g[11 + j][2 + i] = c
    for y, x in ((18, 8), (19, 9)):
        g[y][x] = '5'
    return outline(g)


# ---------------------------------------------------------------- snow
def hot_spring():
    """A pool as wide as a house front, ringed with smooth stones, big enough for four."""
    W, H = 80, 64
    g, pool = blank(W, H), blank(W, H)
    inside = ellipse(40, 35, 31, 18.5)
    for y in range(H):
        for x in range(W):
            if inside(x, y):
                pool[y][x] = 'a'
    for y, a, b in ((27, 34, 40), (33, 50, 57), (36, 24, 31), (42, 40, 48), (29, 55, 58), (44, 28, 31)):
        for x in range(a, b):
            pool[y][x] = 'w'
    piece(g, pool)
    n = 24
    ring = sorted(((40 + 32 * math.cos(2 * math.pi * k / n), 35 + 20 * math.sin(2 * math.pi * k / n), k) for k in range(n)), key=lambda t: t[1])
    for cx, cy, k in ring:
        rx, ry = 4.6 + (k * 7 % 3) * 0.5, 3.7 + (k * 5 % 3) * 0.5
        p = blank(W, H)
        for y in range(H):
            for x in range(W):
                if ellipse(cx, cy, rx, ry)(x, y):
                    u, v = (x + 0.5 - cx) / rx, (y + 0.5 - cy) / ry
                    p[y][x] = '1' if u + v < -0.45 else '3' if u + v > 0.6 else '2'
        piece(g, p)
    return outline(g)


def ice_bench():
    """The sculptor's bench, a block of ice on it with one corner already cut away."""
    W = H = 32
    sc = Scene(W, H, 29)
    for k, x in enumerate((4, 19)):
        box(sc, 10 + k, x, x + 2, 0, 1, 0, 6, 'MMD')
    box(sc, 1, 3, 23, 0, 4, 6, 8, 'LMD')
    g = [list(r) for r in sc.render().g]
    ice = Scene(W, H, 19)
    box(ice, 0, 6, 15, 0, 3, 0, 5, 'iIj')
    box(ice, 0, 10, 15, 0, 3, 5, 10, 'iIj')
    t = ice.render()
    for y in range(H):
        for x in range(W):
            if t.g[y][x] != '.':
                g[y][x] = t.g[y][x]
    return outline(g)


def pedestal():
    """A low stone block to stand a statue on."""
    sc = Scene(32, 16, 14)
    box(sc, 0, 3, 23, 0, 4, 0, 2, '123')
    box(sc, 1, 5, 21, 1, 4, 3, 6, '123')
    return outline([list(r) for r in sc.render().g])


def snow_mound():
    """A drift over something buried."""
    W, H = 32, 16
    g = blank(W, H)
    for cx, rx, ry in ((8, 5.5, 4), (24, 5, 3.5), (16, 9, 9)):
        p = blank(W, H)
        for y in range(H):
            for x in range(W):
                u, v = (x + 0.5 - cx) / rx, (y + 0.5 - 14) / ry
                if y < 14 and u * u + v * v <= 1:
                    p[y][x] = 'S' if u > 0.55 else 's' if u + v > 0.05 else 'w'
        for y in range(H):
            for x in range(W):
                if p[y][x] != '.':
                    g[y][x] = p[y][x]
    return outline(g)


# ---------------------------------------------------------------- wasteland
def pulpit():
    """A pulpit of dark waste stone, a doorway's height, a slope for the book on top."""
    W, H = 32, 48
    sc = Scene(W, H, 45)
    box(sc, 0, 3, 21, 0, 7, 0, 3, '789')
    box(sc, 1, 5, 19, 1, 6, 4, 22, '789')
    box(sc, 2, 3, 21, 0, 7, 23, 26, '789')
    pts = []
    for x2 in range(12, 41):
        for k in range(0, 13):
            d = 1 + k * 0.5
            pts.append((x2 / 2, d, 27 + k * 0.55, '7'))
    for k in range(0, 13):
        for z2 in range(0, int(k * 0.55 * 2) + 1):
            pts.append((20.5, 1 + k * 0.5, 27 + z2 / 2, '9'))
    sc.points(3, pts)
    g = [list(r) for r in sc.render().g]
    for x in range(9, 18):                                         # the panel cut in its front
        for y in (26, 38):
            g[y][x] = 'K'
    for y in range(26, 39):
        for x in (9, 17):
            g[y][x] = 'K'
    for y in range(27, 38):
        for x in range(10, 17):
            g[y][x] = '9'
    for x, y in ((13, 29), (13, 30), (13, 31), (13, 32), (13, 33), (13, 34), (13, 35), (11, 31), (12, 31), (14, 31), (15, 31)):
        g[y][x] = '7'
    return outline(g)


def red_figure_turned():
    """The wasteland's red figure, its head turned to look at you over its shoulder."""
    g = read('props/wasteland/red_figure.png', {'000000': 'K', 'ec8476': 'p', 'b70000': 'r', '7c0a1b': 'R'})
    for y in range(0, 8):
        g[y] = ['.'] * 16
    rows = ['....KKKK........', '...KpprrK.......', '..KprrrrRK......', '..KrrrrrRK......', '..KKrrrrRK......', '...KrrrRK.......', '....KrrRKK......']
    for j, r in enumerate(rows):
        g[1 + j] = list(r)
    g[4][4] = g[4][6] = 'K'
    return outline(g)


def eye_pool(frame=0):
    """A void pool with an eye in it: open, half shut, shut."""
    W, H = 64, 48
    g = blank(W, H)
    for y in range(H):
        for x in range(W):
            a = math.atan2((y + 0.5 - 24) / 20, (x + 0.5 - 32) / 28)
            r = 1 + 0.035 * math.sin(5 * a + 1) + 0.03 * math.sin(8 * a)
            if ((x + 0.5 - 32) / 28) ** 2 + ((y + 0.5 - 24) / 20) ** 2 <= r * r:
                g[y][x] = 'v'
    lid = (1.0, 0.42, 0.0)[frame]
    for x in range(12, 52):
        t = 1 - ((x + 0.5 - 32) / 20) ** 2
        up, dn = 24 - 12 * t * lid + (1 - lid) * 5 * t, 24 + 11 * t
        if frame == 2:
            up = dn - 1
        for y in range(H):
            if up <= y + 0.5 <= dn:
                q = math.hypot(x + 0.5 - 32, y + 0.5 - 24)
                g[y][x] = 'X' if frame == 2 else 'K' if q < 3.6 else 'X' if q < 8.5 else 'x'
        for y in range(1, H - 1):                                  # the lids' line
            if g[y][x] in 'xX' and frame < 2 and (g[y - 1][x] == 'v' or g[y + 1][x] == 'v'):
                g[y][x] = 'X'
    if frame == 2:
        for x in (18, 25, 32, 39, 46):                             # its lashes
            y = int(24 + 11 * (1 - ((x + 0.5 - 32) / 20) ** 2)) + 1
            for k in range(3):
                g[y + k][x + (x > 32) * (k // 2) - (x < 32) * (k // 2)] = 'X'
    return outline(g)


PIECES = [(f.__name__, biome, f) for biome, fs in (
    ('forest', (charcoal_mound, stump_throne, tall_mushroom)),
    ('plains', (weapon_rack, rope_post, scarecrow_wrong, long_table, chair)),
    ('desert', (wagon_burnt, wagon_tipped, cactus_man, chess_king, chess_knight, chess_rook)),
    ('snow', (hot_spring, ice_bench, pedestal, snow_mound)),
    ('wasteland', (pulpit, red_figure_turned))) for f in fs]
PIECES += [('eye_pool', 'wasteland', eye_pool), ('eye_pool_half', 'wasteland', lambda: eye_pool(1)),
           ('eye_pool_shut', 'wasteland', lambda: eye_pool(2))]
PAL['T'], PAL['t'] = '876a1f', 'c9a433'                            # thatch, the scarecrow's straw


if __name__ == '__main__':
    for name, biome, make in PIECES:
        if sys.argv[1:] and name not in sys.argv[1:]:
            continue
        im = write(keep4([list(r) for r in make()], PAL), PAL, os.path.join(HERE, name + '.png'))
        bb = im.getbbox()
        print(f'{name:18} {im.size}  drawn {bb[2] - bb[0]}x{bb[3] - bb[1]}')
