"""Concept only: a sample scene in the proposed look, beside the game as it is.
Nothing here is stamped into the sheet.

    python art/concept/restyle/sample_board.py

Writes sample_scene.png (the proposed look, 2x) and board.png (now / proposed
/ palette changes) next to this file. current_town.png is a shot.exe render.
"""
import math, os, random
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..', '..')


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


K = rgb('000000'); W = rgb('fcfcfc')
G = rgb('4edc4a'); G2 = rgb('058f3a'); G3 = rgb('235436')      # grass, foliage, deep foliage
LB = rgb('84a7e9'); B = rgb('0070ec'); DB = rgb('2850a0'); SK = rgb('5c94fc')
Y = rgb('f0bc3c'); O = rgb('d89830')                           # path, its edge; the door
BR = rgb('887000'); DBR = rgb('493712'); WOOD = rgb('c18a39')
R = rgb('b70000'); BRICK = rgb('b6433d'); BRICK_S = rgb('792727')

NW, NH = 640, 416
img = Image.new('RGB', (NW, NH), G)
d = ImageDraw.Draw(img)
px = img.load()
rnd = random.Random(7)


def put(x, y, c):
    if 0 <= x < NW and 0 <= y < NH:
        px[x, y] = c


# ---- ground ---------------------------------------------------------------
def tuft(x, y):
    for dx, dy in ((0, 0), (1, 1), (2, 2), (3, 1), (4, 0), (2, 1)):
        put(x + dx, y + dy, G2)


for _ in range(260):
    tuft(rnd.randrange(NW), rnd.randrange(NH))


def path(points, r=11):
    """A sandy path: discs along a line, so its edge is stepped, not ruled."""
    spots = []
    for (x0, y0), (x1, y1) in zip(points, points[1:]):
        n = int(max(abs(x1 - x0), abs(y1 - y0)) / 4) + 1
        for i in range(n + 1):
            t = i / n
            spots.append((x0 + (x1 - x0) * t, y0 + (y1 - y0) * t))
    for i, (x, y) in enumerate(spots):
        rr = r + (1 if i % 5 == 0 else 0)
        d.ellipse((x - rr, y - rr * 0.8, x + rr, y + rr * 0.8), fill=Y)
    for x, y in spots[::6]:                                    # a few pebbles of the edge tone
        put(int(x) + rnd.randrange(-6, 7), int(y) + rnd.randrange(-5, 6), O)


path([(320, 214), (320, 262), (300, 286), (190, 300), (120, 322), (0, 334)])
path([(300, 286), (420, 296), (520, 276), (640, 268)])


def flowers(x0, y0, w, h, n):
    for _ in range(n):
        x, y = x0 + rnd.randrange(w), y0 + rnd.randrange(h)
        for dx, dy in ((0, -1), (-1, 0), (1, 0), (0, 1), (0, -2), (-2, 0), (2, 0), (0, 2), (-1, -1), (1, -1), (-1, 1), (1, 1)):
            put(x + dx, y + dy, B if abs(dx) + abs(dy) == 2 and dx and dy else SK)
        put(x, y, W); put(x, y + 3, G2)


flowers(180, 208, 80, 28, 22)

# ---- cliff ----------------------------------------------------------------
def cliff(x0, x1, y, h):
    for x in range(x0, x1):
        lip = y + int(2.5 * math.sin(x / 5.0) + 1.5 * math.sin(x / 2.3))
        for yy in range(lip, y + h):
            t = yy - lip
            c = BR
            col = x // 6
            if x % 6 == (col * 5) % 3 and (t + col * 7) % 13 < 9 and t > 1:   # cracks down the face
                c = K
            elif t > h - 9 and (x + yy) % 2 == 0:              # dithered foot
                c = K
            elif x % 6 == ((col * 5) % 3 + 1) % 6 and t > 1:   # each crack's shaded side
                c = DBR
            put(x, yy, c)
        put(x, lip, K); put(x, lip - 1, G2)
        put(x, y + h, K)
    for yy in range(y - 2, y + h + 1):
        put(x0, yy, K); put(x1 - 1, yy, K)


cliff(430, 640, 352, 30)
cliff(0, 150, 372, 26)

# ---- objects, drawn far to near -------------------------------------------
def tree(cx, cy):
    """A round, bushy tree: its foot at (cx, cy)."""
    top = cy - 24
    lobes = [(0, 0, 11)] + [(int(9 * math.cos(a)), int(8 * math.sin(a)), 6)
                           for a in [i * math.pi / 4 for i in range(8)]]
    for yy in range(cy - 2, cy + 3):                           # shadow on the grass
        for xx in range(cx - 10, cx + 12):
            if (xx + yy) % 2 == 0 and ((xx - cx) / 11.0) ** 2 + ((yy - cy) / 2.5) ** 2 <= 1:
                put(xx, yy, G2)
    d.rectangle((cx - 3, cy - 10, cx + 3, cy), fill=K)         # trunk
    d.rectangle((cx - 2, cy - 10, cx + 1, cy - 1), fill=BR)
    d.line((cx + 1, cy - 10, cx + 1, cy - 1), fill=DBR)
    for ox, oy, r in lobes:
        d.ellipse((cx + ox - r - 1, top + oy - r - 1, cx + ox + r + 1, top + oy + r + 1), fill=K)
    for ox, oy, r in lobes:
        d.ellipse((cx + ox - r, top + oy - r, cx + ox + r, top + oy + r), fill=G2)
    for yy in range(top - 17, top + 17):                       # shade low and right, dithered
        for xx in range(cx - 17, cx + 17):
            if px[xx, yy] != G2 if 0 <= xx < NW and 0 <= yy < NH else True:
                continue
            s = (xx - cx) + (yy - top) * 1.3
            if s > 13 or (s > 5 and (xx + yy) % 2 == 0):
                put(xx, yy, K if s > 13 and (xx + yy) % 2 else G3)
    for ox, oy in ((-7, -8), (-1, -11), (-10, -1), (-3, -3), (4, -6), (-6, 5)):   # leaf clumps, lit
        for dx, dy in ((0, 1), (1, 0), (2, 0), (3, 1), (4, 2)):
            put(cx + ox + dx, top + oy + dy, G)


def fence(x0, x1, y):
    for x in range(x0, x1):
        for ry in (y - 8, y - 4):
            put(x, ry, BR); put(x, ry + 1, K)
    for x in range(x0, x1 + 1, 8):
        d.rectangle((x - 1, y - 12, x + 2, y), fill=K)
        d.rectangle((x, y - 11, x + 1, y - 1), fill=BR)
        put(x + 1, y - 11, DBR)


def mailbox(x, y):
    d.rectangle((x, y - 12, x + 2, y), fill=K)
    put(x + 1, y - 3, BR); put(x + 1, y - 5, BR)
    d.rectangle((x - 4, y - 20, x + 7, y - 12), fill=K)
    d.rectangle((x - 3, y - 19, x + 6, y - 13), fill=R)
    d.line((x - 3, y - 19, x + 6, y - 19), fill=rgb('ec8476'))
    d.rectangle((x + 8, y - 22, x + 9, y - 14), fill=K)
    d.rectangle((x + 8, y - 22, x + 11, y - 20), fill=W)


def house(x0, base):
    """The hero house: white clapboard, blue shingles, in the houses' oblique
    view -- a point x across, dd back, z up lands at (x + dd, base - z - dd)."""
    wide, wall, deep, rise = 88, 44, 30, 20
    x1 = x0 + wide

    def P(x, dd, z):
        return (int(x + dd), int(base - z - dd))

    ridge_l, ridge_r = P(x0 - 3, deep / 2, wall + rise), P(x1 + 3, deep / 2, wall + rise)
    eave_l, eave_r = (x0 - 4, base - wall + 3), (x1 + 4, base - wall + 3)

    # side wall and its gable
    side = [P(x1, 0, 0), P(x1, deep, 0), P(x1, deep, wall), P(x1, deep / 2, wall + rise), P(x1, 0, wall)]
    d.polygon(side, fill=LB)
    for z in range(0, wall + rise, 4):                         # boards run back at 45 degrees
        a, b = P(x1, 0, z), P(x1, deep, z)
        for i in range(deep + 1):
            xx, yy = a[0] + i, a[1] - i
            if px[xx, yy] == LB:
                put(xx, yy, DB)
    for yy in range(base - wall - deep - rise, base + 1):      # the side is in shade: dithered
        for xx in range(x1, x1 + deep + 1):
            if px[xx, yy] == LB and (xx + yy) % 2 == 0:
                put(xx, yy, SK)
    sw = [P(x1, 11, 14), P(x1, 21, 14), P(x1, 21, 30), P(x1, 11, 30)]      # side window
    d.polygon(sw, fill=K)
    d.polygon([P(x1, 13, 16), P(x1, 19, 16), P(x1, 19, 28), P(x1, 13, 28)], fill=DB)
    d.line(side + [side[0]], fill=K)

    # front wall
    d.rectangle((x0, base - wall, x1, base), fill=W)
    for yy in range(base - wall + 3, base, 4):
        d.line((x0 + 1, yy, x1 - 1, yy), fill=LB)
    d.rectangle((x0, base - wall, x1, base), outline=K)
    d.line((x0 + 3, base - wall, x0 + 3, base), fill=LB)       # corner boards
    d.line((x1 - 3, base - wall, x1 - 3, base), fill=LB)

    def window(wx, wy):
        d.rectangle((wx - 5, wy - 1, wx + 18, wy + 16), fill=K)            # shutters and frame
        d.rectangle((wx - 4, wy, wx - 1, wy + 15), fill=B)
        d.rectangle((wx + 14, wy, wx + 17, wy + 15), fill=B)
        for sy in range(wy + 2, wy + 15, 3):
            d.line((wx - 4, sy, wx - 1, sy), fill=K); d.line((wx + 14, sy, wx + 17, sy), fill=K)
        d.rectangle((wx + 1, wy + 1, wx + 12, wy + 14), fill=SK)
        d.line((wx + 6, wy + 1, wx + 7, wy + 14), fill=K, width=2)
        d.line((wx + 1, wy + 7, wx + 12, wy + 7), fill=K)
        d.line((wx + 2, wy + 2, wx + 4, wy + 2), fill=W); put(wx + 2, wy + 3, W)
        d.rectangle((wx - 1, wy + 16, wx + 14, wy + 17), fill=K)           # sill
        d.line((wx, wy + 16, wx + 13, wy + 16), fill=W)

    window(x0 + 11, base - 34)
    window(x1 - 24, base - 34)

    dx = x0 + wide // 2 - 7                                     # door
    d.rectangle((dx - 2, base - 27, dx + 15, base), fill=K)
    d.rectangle((dx, base - 25, dx + 13, base - 1), fill=Y)
    for py0 in (base - 23, base - 12):
        d.rectangle((dx + 2, py0, dx + 5, py0 + 8), outline=O)
        d.rectangle((dx + 8, py0, dx + 11, py0 + 8), outline=O)
    put(dx + 11, base - 13, K); put(dx + 12, base - 13, K)

    # porch and step, standing out in front
    d.rectangle((dx - 12, base, dx + 25, base + 9), fill=K)
    d.rectangle((dx - 11, base + 1, dx + 24, base + 5), fill=WOOD)
    for sx in range(dx - 7, dx + 24, 6):
        d.line((sx, base + 1, sx, base + 5), fill=BR)
    d.rectangle((dx - 11, base + 6, dx + 24, base + 8), fill=BR)
    d.rectangle((dx - 2, base + 9, dx + 15, base + 13), fill=K)
    d.rectangle((dx - 1, base + 10, dx + 14, base + 11), fill=WOOD)
    put(dx - 1, base + 12, BR)
    d.line((dx - 1, base + 12, dx + 14, base + 12), fill=BR)

    # chimney, behind the ridge
    cx = x1 - 22
    cb = ridge_l[1] + 6
    d.rectangle((cx + ridge_l[0] - x0, cb - 22, cx + ridge_l[0] - x0 + 13, cb), fill=K)
    d.rectangle((cx + ridge_l[0] - x0 + 1, cb - 21, cx + ridge_l[0] - x0 + 9, cb), fill=BRICK)
    d.rectangle((cx + ridge_l[0] - x0 + 10, cb - 21, cx + ridge_l[0] - x0 + 12, cb), fill=BRICK_S)
    for yy in range(cb - 18, cb, 4):
        d.line((cx + ridge_l[0] - x0 + 1, yy, cx + ridge_l[0] - x0 + 9, yy), fill=BRICK_S)

    # roof: the front slope in rows of shingles
    roof = [eave_l, eave_r, ridge_r, ridge_l]
    d.polygon(roof, fill=B)
    rows = eave_l[1] - ridge_l[1]
    for yy in range(ridge_l[1], eave_l[1] + 1):
        t = (eave_l[1] - yy) / rows
        xl = int(round(eave_l[0] + (ridge_l[0] - eave_l[0]) * t))
        xr = int(round(eave_r[0] + (ridge_r[0] - eave_r[0]) * t))
        r = yy - ridge_l[1]
        for xx in range(xl, xr + 1):
            c = B
            if r % 6 == 0:
                c = K
            elif (xx - xl + (r // 6) % 2 * 5) % 10 == 0:
                c = K
            elif r % 6 == 1 and (xx - xl + (r // 6) % 2 * 5) % 10 < 4:
                c = SK                                           # a glint on each shingle
            elif xx > xr - 14 - r // 3 and (xx + yy) % 2 == 0:
                c = K                                           # the roof's far end in shade
            put(xx, yy, c)
        put(xl, yy, K); put(xr, yy, K)
    d.line((eave_l, eave_r), fill=K)
    d.line((eave_l[0], eave_l[1] + 1, eave_r[0], eave_r[1] + 1), fill=K)
    d.line((ridge_l, ridge_r), fill=K)
    back = P(x1 + 3, deep, wall - 2)                            # the far slope's edge
    d.line((ridge_r, back), fill=K)
    d.line((ridge_r[0], ridge_r[1] + 1, back[0], back[1] + 1), fill=K)


things = []
for x in range(20, 640, 34):                                   # woods along the top
    for row, y in enumerate((52, 78, 104)):
        if rnd.random() < 0.88:
            things.append((y, 'tree', (x + row * 16 + rnd.randrange(-3, 4), y + rnd.randrange(-3, 4))))
for y in range(140, 270, 28):
    things.append((y, 'tree', (28 + rnd.randrange(-4, 5), y)))
    things.append((y + 6, 'tree', (70 + rnd.randrange(-4, 5), y + 6)))
    things.append((y, 'tree', (600 + rnd.randrange(-4, 5), y)))
    things.append((y + 8, 'tree', (560 + rnd.randrange(-4, 5), y + 8)))
for x, y in ((470, 330), (520, 338), (250, 370), (300, 384), (360, 372), (200, 392)):
    things.append((y, 'tree', (x, y)))
things.append((206, 'house', (276, 206)))
things.append((246, 'fence', (150, 290, 246)))
things.append((246, 'fence', (350, 500, 246)))
things.append((250, 'mailbox', (346, 250)))
for _, kind, a in sorted(things, key=lambda t: t[0]):
    {'tree': tree, 'house': house, 'fence': fence, 'mailbox': mailbox}[kind](*a)

# the player, for scale (the game's own sprite)
try:
    pl = Image.open(os.path.join(ROOT, 'assets', 'player_small.png')).convert('RGBA').crop((0, 0, 14, 20))
    key = pl.getpixel((0, 0))
    pl.putdata([(r, g, b, 0) if (r, g, b, a) == key or a == 0 else (r, g, b, 255) for r, g, b, a in pl.getdata()])
    img.paste(pl, (296, 262), pl)
except Exception as e:
    print('no player sprite:', e)

scene = img.resize((NW * 2, NH * 2), Image.NEAREST)
scene.save(os.path.join(HERE, 'sample_scene.png'))

# ---- the board ------------------------------------------------------------
now = Image.open(os.path.join(HERE, 'current_town.png')).convert('RGB')
try:
    font = ImageFont.truetype('consolab.ttf', 22)
    small = ImageFont.truetype('consola.ttf', 16)
except Exception:
    font = small = ImageFont.load_default()
BAR, PALH = 40, 150
board = Image.new('RGB', (1280, BAR * 2 + now.height + scene.height + PALH), (24, 24, 28))
bd = ImageDraw.Draw(board)
bd.text((12, 8), 'NOW  (the game as it is, start town)', fill=W, font=font)
board.paste(now, (0, BAR))
y = BAR + now.height
bd.text((12, y + 8), 'PROPOSED  (concept only, nothing installed)', fill=W, font=font)
board.paste(scene, (0, y + BAR))
y += BAR + scene.height
swaps = [('roof blue', None, '0070ec'), ('path', 'd7a175', 'f0bc3c'), ('path edge', '8d6b4f', 'd89830'),
         ('tree light', '05c43a', '4edc4a'), ('wall board', 'c6ccda', '84a7e9'), ('cliff', '887000', '887000')]
x = 12
bd.text((12, y + 8), 'PALETTE: old -> new', fill=W, font=small)
for name, old, new in swaps:
    if old:
        bd.rectangle((x, y + 36, x + 56, y + 92), fill=rgb(old), outline=K)
    else:
        bd.text((x + 6, y + 56), '(new)', fill=W, font=small)
    bd.rectangle((x + 64, y + 36, x + 120, y + 92), fill=rgb(new), outline=K)
    bd.text((x, y + 98), name, fill=W, font=small)
    bd.text((x, y + 118), ('%s > ' % old if old else '') + new, fill=(170, 170, 180), font=small)
    x += 208
board.save(os.path.join(HERE, 'board.png'))
print('wrote sample_scene.png and board.png')
