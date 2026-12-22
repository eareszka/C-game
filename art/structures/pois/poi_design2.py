"""The unique places' objects at game size, batch 2 (approved by the user 2026-12-15).

    python art/structures/pois/poi_design2.py            # every piece, -> art/structures/pois/<name>.png
    python art/structures/pois/poi_design2.py piano      # one

Same rules and helpers as batch 1 (poi_design.py): shapes from the PixelLab drafts
(pixellab-out/poi-*), sizes from what already stands in the game -- a person 14x20, a house
door 14x24, a trough 26x12, a house 96x112 with its eaves about 60 up. A black line round,
three tones and black, flat, lit upper left; made things in the houses' projection; no 16px
cell with more than four colours (keep4).
"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from poi_design import PAL, Scene, box, dome, blank, outline, stroke, ellipse, write, piece, keep4

PAL = dict(PAL)
PAL['c'] = 'fcfcfc'          # enamel and paper, lit
PAL['n'] = '9797aa'          # the Blank's old grey
PAL['P'] = 'f800f8'          # the Blank's missing-texture magenta (art/direction/fcremap.py ACCENTS)


def lay(g, part):
    """A part laid over without a line between (tones of one thing)."""
    for y, row in enumerate(part):
        for x, c in enumerate(row):
            if c != '.':
                g[y][x] = c
    return g


def scene(sc):
    return [list(r) for r in sc.render().g]


# ---------------------------------------------------------------- forest
def piano():
    """An upright piano a little shorter than a person, lid up on its keys, moss on its top."""
    W = H = 32
    sc = Scene(W, H, 30)
    box(sc, 0, 3, 24, 0, 5, 0, 7, 'mmd')          # the case's foot, where the knees go, in the keys' shadow
    box(sc, 1, 3, 24, 2, 5, 8, 22, 'lld')         # the tall back, its front in the light
    box(sc, 2, 3, 24, 0, 2, 8, 9, 'lmd', top='b') # the keyboard shelf, keys on top
    g = scene(sc)
    for x in range(4, 24, 3):                     # the black keys between the white
        for y in (19, 20):
            if g[y][x] == 'b':
                g[y][x] = 'K'
    for x in range(5, 24):                        # moss over its top, hanging on the front
        for y in range(4, 8):
            if g[y][x] in 'lm' and x > 13 and (y < 6 and x % 5 < 3 or y >= 6 and (x * 7 % 5) < 2):
                g[y][x] = 'G'
    for y in range(12, 17):                       # the panel in its front
        for x in (8, 17):
            if g[y][x] in 'lmd':
                g[y][x] = 'd'
    return outline(g)


def bathtub():
    """A clawfoot tub the length of two people lying down, rainwater to its rim, two frogs on it."""
    W, H = 48, 32
    g = blank(W, H)
    for fx in (11, 33):                            # claw feet
        f = blank(W, H)
        for y in range(26, 30):
            for x in range(fx, fx + 3):
                f[y][x] = 'M'
        piece(g, f)
    tub = blank(W, H)
    for y in range(13, 27):
        for x in range(W):
            t = (y - 13) / 14
            half = 18 - 4 * t * t
            if abs(x + 0.5 - 23.5) <= half:
                u = (x + 0.5 - 23.5) / half
                tub[y][x] = 'c' if u < -0.35 and t < 0.7 else 'S' if u > 0.5 or t > 0.82 else 's'
    piece(g, tub)
    rim = blank(W, H)
    for y in range(10, 16):
        for x in range(W):
            if ellipse(23.5, 13, 20, 3.4)(x, y):
                rim[y][x] = 'c'
    for y in range(11, 15):
        for x in range(W):
            if ellipse(23.5, 13, 17, 2)(x, y):
                rim[y][x] = 'a'
    piece(g, rim)
    for x0 in (8, 34):                              # the frogs, sat on the rim
        fr = blank(W, H)
        for x, y in ((x0, 9), (x0 + 1, 8), (x0 + 2, 8), (x0 + 3, 9), (x0, 10), (x0 + 1, 10), (x0 + 2, 10), (x0 + 3, 10), (x0 + 1, 9), (x0 + 2, 9)):
            fr[y][x] = 'g'
        fr[10][x0 + 3] = fr[10][x0] = 'G'
        piece(g, fr)
        g[8][x0 + 1] = 'K'
    return outline(g)


def laundry_line(frame=0):
    """Two posts taller than a person, two lines between them, washing pegged on: a shirt, a long
    coat, a sheet, a red shirt. Frames: the wind lifting it on the world's beat."""
    W, H = 128, 48
    g = blank(W, H)
    for px in (6, 118):
        p = blank(W, H)
        for y in range(8, 45):
            for x in (px, px + 1, px + 2):
                p[y][x] = 'L' if x == px else 'D' if x == px + 2 else 'M'
        for x in range(px - 2, px + 5):
            p[8][x] = p[9][x] = 'M'
        piece(g, p)
    sag = lambda x, top: top + round(3 * math.sin(math.pi * (x - 9) / 109))
    for top in (10, 18):
        for x in range(9, 118):
            g[sag(x, top)][x] = 'K'
    lift = (0, 1, 2)[frame]
    # (x, width, line top, length, tone, shade): hung from a line, swung at the hem by lift
    wash = [(16, 12, 10, 12, 'b', 'B'), (36, 14, 10, 22, 'M', 'D'), (60, 22, 18, 18, 'c', 'b'), (90, 12, 10, 12, 'r', 'R')]
    for x0, w, top, ln, lit, dark in wash:
        part = blank(W, H)
        y0 = sag(x0 + w // 2, top) + 1
        for j in range(ln):
            shift = round(lift * j / ln)
            sleeve = lit in 'brM' and j < 4
            for i in range(-3 if sleeve and lit != 'M' else 0, w + (3 if sleeve and lit != 'M' else 0)):
                x = x0 + i + shift
                if 0 < x < W - 1 and y0 + j < H - 1:
                    part[y0 + j][x] = dark if i >= w - 3 or j >= ln - 2 else lit
        piece(g, part)
        for i in (1, w - 2):                            # pegs
            g[y0][x0 + i] = 'D'
    return outline(g)


# ---------------------------------------------------------------- plains
def bandstand():
    """A round bandstand about a house front wide: a raised floor up two steps, six white posts,
    a pointed roof, three music stands inside."""
    W, H = 80, 64
    sc = Scene(W, H, 60)
    box(sc, 0, 8, 63, 0, 10, 0, 5, '123')                        # the floor
    box(sc, 1, 30, 41, -3, 0, 0, 2, '123')                       # the steps
    for k, (x, d) in enumerate(((10, 1), (35, 1), (61, 1), (10, 9), (35, 9), (61, 9))):
        box(sc, 10 + k, x, x + 1, d, d, 6, 30, 'bbB')            # posts
    pts = []
    for d2 in range(-2, 25):                                      # the roof: four slopes to a point
        for x2 in range(4, 136):
            x, d = x2 / 2, d2 / 2
            u, v = abs(x - 36) / 29, abs(d - 5) / 7
            m = max(u, v)
            if m <= 1:
                pts.append((x, d, 31 + (1 - m) * 14, 'L' if x < 36 and u >= v else 'D' if x >= 36 and u >= v else 'M'))
    sc.points(20, pts)
    g = scene(sc)
    for x0 in (22, 34, 46):                                      # music stands
        st = blank(W, H)
        for y in range(43, 53):
            st[y][x0 + 2] = 'K'
        for y in range(40, 44):
            for x in range(x0, x0 + 5):
                st[y][x] = 'K'
        lay(g, st)
    return outline(g)


def giant_boot():
    """A walking boot a cottage long and lower than a house's eaves, laces trailing, a hole worn
    through its heel big enough to crawl in."""
    W, H = 80, 64
    g = blank(W, H)
    sole = blank(W, H)
    for y in range(52, 59):
        for x in range(4, 74):
            if not (x > 66 and y < 52 + (x - 66) // 2):
                sole[y][x] = 'm' if y < 56 else 'd'
    piece(g, sole)
    up = blank(W, H)
    for y in range(8, 53):
        for x in range(W):
            shaft = 6 <= x < 34 and y >= 8
            toe = 6 <= x < 72 and y >= 30 + max(0, (x - 40)) * 0 and ellipse(40, 56, 34, 26)(x, y)
            if shaft or toe:
                up[y][x] = 'l' if x < 12 or (y < 34 and x < 18) else 'd' if (x > 28 and y < 30) or y > 49 else 'm'
    piece(g, up)
    for y in range(8, 12):                                         # the cuff, rolled
        for x in range(5, 35):
            g[y][x] = 'l' if y < 11 else 'K'
    for k in range(6):                                              # eyelets and laces up the front
        y = 14 + k * 6
        g[y][30] = g[y][33] = 'K'
        for x in range(30, 34):
            g[y + 1][x] = 'l'
    lace = blank(W, H)
    for x, y in ((34, 15), (36, 16), (38, 18), (40, 21), (41, 24), (42, 27), (44, 30), (36, 17), (39, 20), (43, 29), (45, 31), (46, 31), (47, 32)):
        lace[y][x] = 'l'
    lay(g, lace)
    for y in range(34, 51):                                         # the worn hole in the heel
        for x in range(W):
            if ellipse(14, 47, 6, 9)(x, y) and y < 51:
                g[y][x] = 'K'
    for y in range(36, 51):
        for x in (60, 61):
            pass
    for x in range(44, 68, 6):                                      # stitching over the toe
        g[44 + (x - 44) // 8][x] = 'd'
    return outline(g)


def fallen_balloon():
    """A balloon come down: its striped cloth draped over the grass as long as a wagon and a half,
    the tipped basket at its mouth, ropes between."""
    W, H = 96, 48
    g = blank(W, H)
    cloth = blank(W, H)
    for y in range(H):
        for x in range(W):
            top = 37 - 15 * math.sqrt(max(0.0, 1 - ((x + 0.5 - 54) / 38) ** 2)) + 2.2 * abs(math.sin(x / 4.0))
            if 16 <= x < 92 and top <= y < 44 - (x > 86) * (x - 86):
                stripe = int((x - 16) / 9) % 2
                low = y > 38 or x > 82
                lit = y < top + 3 and x < 70
                cloth[y][x] = ('p' if lit else 'R' if low else 'r') if stripe == 0 else ('c' if lit else 'B' if low else 'b')
    for y in range(H):                                              # its mouth, open at the basket
        for x in range(W):
            if ellipse(19, 37, 3.5, 6)(x, y) and cloth[y][x] != '.':
                cloth[y][x] = 'K'
    piece(g, cloth)
    for y in range(H):                                              # folds lying across it
        for x in range(W):
            if cloth[y][x] != '.' and (x - 2 * (y - 24)) % 23 == 0 and y > 25:
                g[y][x] = 'K'
    for k, (x0, y0) in enumerate(((17, 30), (17, 38))):            # ropes to the basket
        for t in range(10):
            g[y0 + t // 4][x0 - t] = 'K'
    basket = Scene(W, H, 44)
    box(basket, 0, 2, 10, 0, 5, 0, 9, 'LMD')                      # lying on its side, mouth to the cloth
    b = scene(basket)
    for y in range(H):
        for x in range(17):
            if b[y][x] != '.':
                g[y][x] = b[y][x]
    for y in range(30, 44, 2):                                      # the weave
        for x in range(2, 11):
            if g[y][x] in 'LMD':
                g[y][x] = 'D'
    return outline(g)


def birdhouse_pole():
    """A post as high as a house's eaves, five little birdhouses nailed up it either side."""
    W, H = 32, 64
    g = blank(W, H)
    pole = blank(W, H)
    for y in range(4, 62):
        for x in (14, 15, 16):
            pole[y][x] = 'L' if x == 14 else 'D' if x == 16 else 'M'
    piece(g, pole)
    for k, (x0, y0) in enumerate(((17, 6), (5, 15), (18, 25), (4, 35), (17, 45))):
        h = blank(W, H)
        for y in range(y0 + 4, y0 + 11):                             # the box
            for x in range(x0, x0 + 9):
                h[y][x] = 'L' if x < x0 + 2 else 'D' if x > x0 + 6 else 'M'
        for j in range(5):                                            # the pointed roof
            for x in range(x0 - 1 + j, x0 + 10 - j):
                h[y0 + 4 - j][x] = 'p' if x < x0 + 4 else 'R' if x > x0 + 5 else 'r'
        piece(g, h)
        g[y0 + 7][x0 + 4] = g[y0 + 7][x0 + 3] = g[y0 + 6][x0 + 4] = g[y0 + 6][x0 + 3] = 'K'   # its hole
        g[y0 + 9][x0 + 3] = g[y0 + 9][x0 + 4] = 'D'                                         # the perch
    for x, y in ((25, 13), (3, 32)):                                # two birds sat out
        bd = blank(W, H)
        for q, r in ((x, y), (x + 1, y), (x + 1, y - 1), (x + 2, y), (x - 1, y)):
            bd[r][q] = 'B'
        piece(g, bd)
    return outline(g)


# ---------------------------------------------------------------- desert
def hourglass(frame=0):
    """An hourglass two people tall, sunk to its lower frame in a drift, sand running."""
    W, H = 32, 48
    g = blank(W, H)
    glass = blank(W, H)
    for y in range(7, 39):
        t = abs(y - 23) / 16
        half = 1.5 + 9 * t ** 0.8
        for x in range(W):
            if abs(x + 0.5 - 16) <= half:
                glass[y][x] = 'i' if x < 14 else 'I'
    left = (0, 1, 2)[frame]
    for y in range(9 + left, 21):                                   # sand above, running out
        for x in range(W):
            if glass[y][x] != '.' and abs(x + 0.5 - 16) <= 1.5 + 9 * (abs(y - 23) / 16) ** 0.8 - 1:
                glass[y][x] = '4' if x < 16 else '5'
    for y in range(21, 33):
        glass[y][15] = glass[y][16] = '4' if y % 2 == frame % 2 else '5'
    for y in range(31 - left, 39):                                  # and heaped below
        for x in range(W):
            if glass[y][x] != '.':
                glass[y][x] = '4' if x < 16 else '5'
    piece(g, glass)
    for y0 in (3, 39):                                              # the frame's ends
        f = blank(W, H)
        for y in range(y0, y0 + 4):
            for x in range(3, 29):
                f[y][x] = 'L' if y == y0 else 'D' if y == y0 + 3 else 'M'
        piece(g, f)
    for x0 in (4, 26):                                              # and its turned uprights
        f = blank(W, H)
        for y in range(7, 39):
            f[y][x0] = 'M'
            f[y][x0 + 1] = 'D'
        piece(g, f)
    drift = blank(W, H)                                             # the dune it is sunk in
    for y in range(37, 47):
        for x in range(W):
            if ellipse(16, 47, 13.5, 8)(x, y):
                drift[y][x] = '4' if x < 12 and y < 43 else '6' if x > 22 else '5'
    piece(g, drift)
    return outline(g)


def rain_cloud(frame=0):
    """One small cloud, a tile and a half above the sand, raining on a patch of flowers. The
    rain falls on the world's beat."""
    W, H = 48, 48
    g = blank(W, H)
    cl = blank(W, H)
    for cx, cy, rx, ry in ((14, 12, 8, 6), (24, 9, 9, 7), (34, 12, 8, 6), (24, 15, 17, 4)):
        for y in range(H):
            for x in range(W):
                if ellipse(cx, cy, rx, ry)(x, y):
                    cl[y][x] = '1' if y < 10 and x < 26 else '3' if y > 15 else '2'
    piece(g, cl)
    for i, x in enumerate(range(10, 40, 4)):                        # the rain
        for k in range(3):
            y0 = 21 + ((i * 5 + frame * 4 + k * 8) % 20)
            for y in (y0, y0 + 1, y0 + 2):
                if y < 44:
                    g[y][x] = 'a'
    for x, y, c in ((12, 44, 'p'), (19, 45, 'r'), (27, 44, 'p'), (34, 45, 'r'), (16, 42, 'r'), (31, 42, 'p'), (23, 43, 'p')):
        fl = blank(W, H)
        fl[y][x] = c; fl[y][x + 1] = c; fl[y - 1][x] = c
        fl[y + 1][x] = 'G'
        piece(g, fl)
    return outline(g)


def glass_patch():
    """Sand fused into dark green glass, flat and smooth, a patch as big as a house's yard:
    ground, walked on (no feet). Its edge runs in and out; glints where it catches the light."""
    W, H = 96, 64
    g = blank(W, H)
    for y in range(2, H - 2):
        for x in range(2, W - 2):
            a = math.atan2((y + 0.5 - 32) / 28, (x + 0.5 - 48) / 44)
            r = 1 + 0.06 * math.sin(5 * a) + 0.04 * math.sin(9 * a + 2)
            if ((x + 0.5 - 48) / 44) ** 2 + ((y + 0.5 - 32) / 28) ** 2 <= r * r:
                g[y][x] = 'G'
    for y in range(H):
        for x in range(W):
            if g[y][x] == 'G' and ((x + y * 2) % 37 < 3 and (x - y) % 11 < 6):
                g[y][x] = 'h'
    for y in range(H):                                                  # the sky's shine on it, in bands
        for x in range(W):
            if g[y][x] != '.' and (x + y) % 29 in (0, 1, 2, 3) and (x - y) % 47 < 30:
                g[y][x] = 'i' if (x + y) % 29 < 2 else g[y][x]
            if g[y][x] != '.' and (x + y) % 29 == 0 and (x - y) % 47 < 18:
                g[y][x] = 'i'
    return outline(g)


# ---------------------------------------------------------------- snow
def snow_door():
    """A front door, a house door's size, in its frame and nothing else, snow on its lintel."""
    W, H = 32, 32
    g = blank(W, H)
    fr = blank(W, H)
    for y in range(4, 30):
        for x in range(7, 25):
            fr[y][x] = 'L' if x < 9 else 'D'
    piece(g, fr)
    dr = blank(W, H)
    for y in range(6, 30):
        for x in range(9, 23):
            dr[y][x] = 'M' if x < 21 else 'D'
    piece(g, dr)
    for y in range(8, 29, 10):                                        # its panels
        for x in range(11, 21):
            g[y][x] = 'D'
    for y in range(8, 29):
        g[y][15] = 'D'
    g[18][20] = 'L'; g[19][20] = 'K'                                   # knob and keyhole
    snow = blank(W, H)
    for y in range(2, 5):
        for x in range(6, 27):
            if ellipse(16, 5, 11, 3.5)(x, y):
                snow[y][x] = 'w' if x < 20 else 's'
    piece(g, snow)
    return outline(g)


def fishing_hole():
    """A round hole in the pond's ice, a stool beside it, a rod over it with its line in."""
    W, H = 48, 32
    g = blank(W, H)
    ice = blank(W, H)
    for y in range(H):
        for x in range(W):
            if ellipse(24, 20, 22, 10)(x, y):
                ice[y][x] = 'i' if (x - y) % 13 > 1 else 'I'
    piece(g, ice)
    for y in range(H):
        for x in range(W):
            if ellipse(26, 21, 7, 3.6)(x, y):
                g[y][x] = 'j'
    for y in range(H):
        for x in range(W):
            if g[y][x] == 'j' and any(g[y + dy][x + dx] in 'iI' for dx, dy in ((0, -1), (-1, 0), (1, 0))):
                g[y][x] = 'K'
    st = Scene(W, H, 27)                                              # the stool
    for k, x in enumerate((8, 13)):
        box(st, 10 + k, x, x, 0, 0, 0, 4, 'MMD')
    box(st, 0, 7, 14, 0, 2, 5, 6, 'LMD')
    s = scene(st)
    for y in range(H):
        for x in range(W):
            if s[y][x] != '.':
                g[y][x] = s[y][x]
    for t in range(20):                                              # the rod, propped on the stool, out over the hole
        g[22 - t // 2][12 + t] = 'D' if t < 8 else 'M'
    for y in range(13, 21):                                          # its line down into the water
        g[y][32] = 'B'
    return outline(g)


def snow_globe(frame=0):
    """A glass globe about a house wide on a wooden foot, a tiny village of three houses and
    two pines inside under its own snow. The snow falls on the world's beat."""
    W, H = 96, 80
    g = blank(W, H)
    base = Scene(W, H, 78)
    box(base, 0, 8, 79, 0, 6, 0, 10, 'LMD')
    b = scene(base)
    inside = ellipse(46, 40, 37, 36)
    for y in range(H):
        for x in range(W):
            if inside(x, y) and y < 68:
                g[y][x] = 's'
    for y in range(58, 68):                                          # its snow floor
        for x in range(W):
            if inside(x, y):
                g[y][x] = 'w'
    for x0, w, h in ((22, 14, 10), (42, 12, 13), (60, 14, 9)):       # the little houses
        hs = blank(W, H)
        for y in range(62 - h, 62):
            for x in range(x0, x0 + w):
                hs[y][x] = 'M' if x < x0 + w - 3 else 'D'
        for j in range(5):
            for x in range(x0 - 1 + j, x0 + w + 1 - j):
                hs[62 - h - 1 - j][x] = 'r' if x < x0 + w // 2 else 'R'
        piece(g, hs)
        g[62 - h // 2][x0 + 3] = 'y'; g[62 - h // 2][x0 + 4] = 'y'
    for cx in (36, 76):                                              # pines
        pn = blank(W, H)
        for j in range(16):
            for x in range(cx - j // 3, cx + j // 3 + 1):
                pn[46 + j][x] = 'h'
        piece(g, pn)
    for y in range(H):                                               # its snowfall
        for x in range(W):
            if g[y][x] == 's' and (x * 7 + (y - frame * 5) * 13) % 89 == 0:
                g[y][x] = 'w'
    rim = blank(W, H)                                                # the glass's own line and shine
    for y in range(H):
        for x in range(W):
            if inside(x, y) and y < 68 and not ellipse(46, 40, 35.5, 34.5)(x, y):
                rim[y][x] = 'S'
    lay(g, rim)
    for k in range(10):
        a = math.radians(200 + k * 5)
        g[int(40 + 31 * math.sin(a))][int(46 + 32 * math.cos(a))] = 'w'
    for y in range(H):
        for x in range(W):
            if b[y][x] != '.' and y >= 64:
                g[y][x] = b[y][x]
    return outline(g)


# ---------------------------------------------------------------- wasteland
def staircase():
    """Stone steps in a straight flight, climbing two storeys into nothing and stopping."""
    W, H = 64, 80
    sc = Scene(W, H, 77)
    for k in range(10):
        box(sc, k, 6, 37, k * 2, k * 2 + 1, 0, 5 + k * 5, '789')
    return outline(scene(sc))


def blank_cell():
    """The Blank: a missing texture, magenta and black squares of 8 (the user, 2026-12-20)."""
    return [['P' if (x // 8 + y // 8) % 2 == 0 else 'K' for x in range(16)] for y in range(16)]


# ---------------------------------------------------------------- coast
def bottle(letter=False, turn=0):
    """A green glass bottle lying in the grass: body, shoulder, neck. With a note (every bottle
    till it is read, the user 2026-12-20) a cream scroll rolled inside, its end stopping the
    neck; read, it is empty and open."""
    rows = ['...ggggg........',     # 6  the lit top of the glass
            '..GGGGGGGG......',     # 7
            '..GGGGGGGGG.....',     # 8  the shoulder
            '..GGGGGGGGGGGb..',     # 9  the neck, stopped
            '..GGGGGGGGGGGb..',     # 10
            '..GGGGGGGGG.....',     # 11
            '...GGGGGGG......']     # 12
    g = blank(16, 16)
    for j, r in enumerate(rows):
        for i, c in enumerate(r):
            if c != '.':
                g[6 + j][i] = c
    if letter:
        for y in (9, 10):
            for x in range(4, 11):
                g[y][x] = 'b'       # the scroll, rolled, its end up the neck
    else:
        g[9][13] = g[10][13] = '.'  # no note: open
    if turn:
        g = [row[::-1] for row in g]
    return outline(g)


def armchair():
    """An old armchair, its back a person's height, red cloth gone pale on top."""
    rows = ['....KKKKKKK.....', '...KpprrrrRK....', '...KprrrrrRK....', '...KprrrrrRK....', '...KprrrrrRK....',
            '.KKKprrrrrRKKK..', 'KppKprrrrrRKRRK.', 'KprKKKKKKKKKrRK.', 'KprKpppprrRKrRK.', 'KprKrrrrrrRKrRK.',
            'KprKKKKKKKKKrRK.', 'KrrrrrrrrrrrrRK.', 'KRRRRRRRRRRRRRK.', 'KKKKKKKKKKKKKKK.', '.KRK.......KRK..', '.KKK.......KKK..']
    g = blank(16, 32)
    for j, r in enumerate(rows):
        for i, c in enumerate(r):
            g[14 + j][i] = c
    return g


PIECES = [(f.__name__, biome, f) for biome, fs in (
    ('forest', (piano, bathtub)),
    ('plains', (bandstand, giant_boot, fallen_balloon, birdhouse_pole)),
    ('desert', (glass_patch,)),
    ('snow', (snow_door, fishing_hole)),
    ('wasteland', (staircase,)),
    ('coast', (armchair,))) for f in fs]
for n in range(3):
    PIECES += [(f'laundry_line_f{n}', 'forest', lambda n=n: laundry_line(n)), (f'hourglass_f{n}', 'desert', lambda n=n: hourglass(n)),
               (f'rain_cloud_f{n}', 'desert', lambda n=n: rain_cloud(n)), (f'snow_globe_f{n}', 'snow', lambda n=n: snow_globe(n))]
PIECES += [('blank_cell', 'wasteland', blank_cell), ('bottle_a', 'coast', bottle), ('bottle_b', 'coast', lambda: bottle(turn=1)),
           ('bottle_letter', 'coast', lambda: bottle(True))]


if __name__ == '__main__':
    for name, biome, make in PIECES:
        if sys.argv[1:] and not any(name.startswith(a) for a in sys.argv[1:]):
            continue
        im = write(keep4([list(r) for r in make()], PAL), PAL, os.path.join(HERE, name + '.png'))
        print(f'{name:18} {biome:10} {im.size}')
