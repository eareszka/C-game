"""The 54 new landmarks (list approved by the user 2026-12-20), drawn at game size.

    python art/structures/landmarks/lm_set.py              # every drawn design -> <name>.png + its _design.py stub
    python art/structures/landmarks/lm_set.py shrine ...   # some
    python art/structures/landmarks/lm_set.py --board grass   # the ground's board, art/structures/landmarks/board_<ground>.png

Shapes from the PixelLab drafts (drafts.py -> pixellab-out/landmark-*), drawn by the
overworld's rules as the unique places' pieces are (art/structures/pois/poi_design*.py): a
black line round, three tones and black from a material, flat, lit upper left, made things in
the houses' projection, no 16px cell with more than four colours. Sizes from what stands in
the game: a person 14x20, a house door 14x24, the well 32x30.

Each design is a scene `cells` wide and tall (drafts.py DESIGNS) with one column more on its
right, the chest's: the chest stands in that column's bottom cell, as the well's does. The
scene stands on its bottom rows (landmark_shapes.obj's rule), so the feet go round it.
gen_entrance_art.py reads each through a two-line <name>_design.py this writes.
"""
import importlib.util, math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ST = os.path.join(HERE, '..')
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ST, 'pois'))
from landmark_shapes import Grid, stand, export, CELL                       # noqa: E402
from poi_design import PAL as POI_PAL, Scene, box, dome, blank, outline, stroke, ellipse, write, piece, keep4   # noqa: E402

PAL = dict(POI_PAL)
PAL['c'] = 'fcfcfc'          # paper, enamel, lit white
PAL['T'], PAL['t'] = '876a1f', 'c9a433'      # straw: thatch dark, straw lit

_spec = importlib.util.spec_from_file_location('lm_drafts', os.path.join(HERE, 'drafts.py'))
_drafts = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(_drafts)
CELLS = {d[0]: d[2] for d in _drafts.DESIGNS}
GROUND = {d[0]: d[1] for d in _drafts.DESIGNS}

DRAW = {}           # name -> function giving the scene's grid, cells[0]*16 by cells[1]*16


def drawn(f):
    DRAW[f.__name__] = f
    return f


def scene(sc):
    return [list(r) for r in sc.render().g]


def lay(g, part):
    """A part laid over without a line between (tones of one thing)."""
    for y, row in enumerate(part):
        for x, c in enumerate(row):
            if c != '.':
                g[y][x] = c
    return g


def fill(g, test, c):
    for y in range(len(g)):
        for x in range(len(g[0])):
            if test(x, y):
                g[y][x] = c
    return g


def piece(g, part):
    """A part laid over what is drawn, a black line round it first (so a nearer part is parted
    from the one behind by a line). Unlike snow_design.piece, the line goes round the part's
    colour only: a part that already has its line (sprite's) does not get a second one."""
    h, w = len(g), len(g[0])
    for y in range(h):
        for x in range(w):
            if part[y][x] in '.K':
                continue
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                q, r = x + dx, y + dy
                if 0 <= q < w and 0 <= r < h and part[r][q] == '.':
                    g[r][q] = 'K'
    for y in range(h):
        for x in range(w):
            if part[y][x] != '.':
                g[y][x] = part[y][x]
    return g


def sprite(rows, W, H, x=None, lift=1, g=None):
    """Fills written out ('.' nothing, 'K' a line inside), laid in a W x H grid standing `lift`
    rows above its bottom, centred unless x is given, the black line drawn round it (piece:
    a part laid over another keeps a line between them)."""
    w = max(len(r) for r in rows)
    part = blank(W, H)
    ox = (W - w) // 2 if x is None else x
    oy = H - lift - 1 - len(rows)
    for j, r in enumerate(rows):
        for i, c in enumerate(r):
            if c != '.':
                part[oy + j][ox + i] = c
    if g is None:
        g = blank(W, H)
    piece(g, part)
    return g


def ring(cx, cy, rx, ry):
    return lambda x, y: ((x + 0.5 - cx) / rx) ** 2 + ((y + 0.5 - cy) / ry) ** 2 <= 1


def recolour(g, table):
    return [[table.get(c, c) for c in r] for r in g]


# ================================================================ grass
@drawn
def shrine():
    """A wayside shrine on a post, a little red roof, an offering bowl in its dark."""
    return sprite([
        "......rrrrrrrrrr......",
        "....rrrrrrrrrrrrrr....",
        "..RRRRRRRRRRRRRRRRRR..",
        "RRRRRRRRRRRRRRRRRRRRRR",
        "...MMMMMMMMMMMMMMMM...",
        "...MKKKKKKKKKKKKKKM...",
        "...MKKKKKKKKKKKKKKM...",
        "...MKKKKKrrrrKKKKKM...",
        "...MKKKKrrrrrrKKKKM...",
        "...MMMMMMMMMMMMMMMM...",
        "...DDDDDDDDDDDDDDDD...",
        ".........MMMD.........",
        ".........MMMD.........",
        ".........MMMD.........",
        ".........MMMD.........",
        ".........MMMD.........",
        ".........MMMD.........",
        ".........MMMD.........",
        ".........MMMD.........",
        ".........MMMD.........",
        ".........MMMD.........",
        ".......MMMMMMDD.......",
        ".......DDDDDDDD.......",
    ], 32, 32)


@drawn
def dovecote():
    """A dovecote on a tall post: two tiers of holes, white doves on its ledges and ridge."""
    return sprite([
        "........cc........",
        ".......DccD.......",
        "......DLLLLD......",
        "....DDLLLLLLDD....",
        "..DDLLLLLLLLLLDD..",
        "DDDDDDDDDDDDDDDDDD",
        "..MMMMMMMMMMMMMM..",
        "..MMKKMMKKMMKKMM..",
        "..MMKKMMKKMMKKMM..",
        "..MMMMMMMMMMMMMM..",
        "..MMMMMMMMMMMMcc..",
        "..DDDDDDDDDDDDDD..",
        "..MMMMMMMMMMMMMM..",
        "..MMKKMMKKMMKKMM..",
        "..MMKKMMKKMMKKMM..",
        "..MccMMMMMMMMMMM..",
        "..DDDDDDDDDDDDDD..",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".......MMD........",
        ".....MMMMMDD......",
        ".....DDDDDDD......",
    ], 32, 48)


@drawn
def fallen_bell():
    """A bronze bell as tall as a person come down into the grass, crown up, a crack in its
    side, the beam it hung from lying broken behind it. (Tipped on its side it read as a horn.)"""
    W = H = 32
    g = sprite([
        "66666666666",
        "6K66666K666",
        "66666666666",
    ], W, H, x=19, lift=2)
    rows = ["..........55..........", ".........5..5........."]
    for y in range(20):                                  # the profile: a round crown, straight
        t = y / 19                                       # sides, flaring hard at the lip
        hw = 4.5 + 2.5 * t + (4 * (t - 0.7) / 0.3) ** 2 * (t > 0.7) * 0.6 if y else 3
        hw = min(10.5, hw)
        r = ''
        for x in range(22):
            u = (x + 0.5 - 11) / hw
            r += '.' if abs(u) > 1 else '4' if u < -0.35 else '6' if u > 0.4 else '5'
        rows.append(r)
    rows[9] = rows[9][:12] + 'K' + rows[9][13:]          # the crack down its side
    rows[10] = rows[10][:11] + 'K' + rows[10][12:]
    rows[11] = rows[11][:12] + 'K' + rows[11][13:]
    rows[12] = rows[12][:13] + 'K' + rows[12][14:]
    rows += ["6" * 22, "5" * 22]
    bell = sprite(rows, W, H, x=2, lift=1)
    piece(g, bell)
    return g


@drawn
def sundial():
    """A stone pillar, its round dial seen a little from above with hour marks round it, the
    brass gnomon standing up out of its middle."""
    return sprite([
        "........4.........",
        "........44........",
        ".....1114441......",
        "...1K11144411K1...",
        "..1K111144441112..",
        "..11111111111122..",
        "...2K11111111K2...",
        ".....22222222.....",
        "....1122222233....",
        ".....12222233.....",
        ".....12222233.....",
        ".....12222233.....",
        ".....12222233.....",
        ".....12222233.....",
        ".....12222233.....",
        ".....12222233.....",
        "....1122222233....",
        "...112222222233...",
        "...333333333333...",
    ], 32, 32)


@drawn
def market_stall():
    """An empty stall: a striped awning on two poles, scalloped along its front, a bare counter."""
    rows = [
        "...bbbrrrbbbrrrbbbrrrbbbrrrbbbrrrbbbr...",
        "..bbbrrrbbbrrrbbbrrrbbbrrrbbbrrrbbbrrr..",
        ".bbbrrrbbbrrrbbbrrrbbbrrrbbbrrrbbbrrrbb.",
        "bbbrrrbbbrrrbbbrrrbbbrrrbbbrrrbbbrrrbbbr",
        "bbbRRRbbbRRRbbbRRRbbbRRRbbbRRRbbbRRRbbbR",
        ".b..R..b..R..b..R..b..R..b..R..b..R..b..",
        ".M..................................M...",
        ".M..................................M...",
        ".M..................................M...",
        ".M..................................M...",
        "LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL",
        "MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMD",
        "MDMMMMDMMMMDMMMMDMMMMDMMMMDMMMMDMMMMDMMD",
        "MDMMMMDMMMMDMMMMDMMMMDMMMMDMMMMDMMMMDMMD",
        "MDMMMMDMMMMDMMMMDMMMMDMMMMDMMMMDMMMMDMMD",
        "MDMMMMDMMMMDMMMMDMMMMDMMMMDMMMMDMMMMDMMD",
        "DDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDD",
    ]
    return sprite(rows, 48, 32)


@drawn
def bread_oven():
    """A domed clay oven on a low stone footing, its arched mouth black, a chimney on its
    back, the baker's peel leaning on its right."""
    W, H = 48, 32
    g = blank(W, H)
    chim = sprite(["5566", "5566", "5566", "5566"], W, H, x=24, lift=20)
    lay(g, chim)
    ov = dome(W, H, 20, 27, 16, 15, '456')
    for y in range(H):                                   # the arched mouth
        for x in range(W):
            if ov[y][x] != '.' and abs(x + 0.5 - 20) <= 5 and y >= 19 and ((x + 0.5 - 20) / 5) ** 2 + ((y + 0.5 - 22) / 4) ** 2 <= 1 or \
               ov[y][x] != '.' and abs(x + 0.5 - 20) <= 5 and y >= 22:
                ov[y][x] = 'K'
    piece(g, ov)
    foot = sprite(["1111111111111111111111111111111111", "2222222222222222222222222222222223"], W, H, x=3, lift=1)
    for y in range(H):
        for x in range(W):
            if foot[y][x] != '.' and g[y][x] in '.K':
                g[y][x] = foot[y][x]
    peel = blank(W, H)
    stroke(peel, [(43, 6, 2), (38, 26, 2)], '6')
    for y in range(22, 30):
        for x in range(34, 41):
            if ring(37.5, 27, 3, 3.2)(x, y):
                peel[y][x] = '5'
    piece(g, peel)
    return g


@drawn
def chimney():
    """The chimney of a house that is gone: a stone stack on a broad hearth, the hearth black."""
    W, H = 32, 48
    sc = Scene(W, H, 45)
    box(sc, 0, 4, 22, 0, 3, 0, 14, '123')               # the hearth's breast
    box(sc, 1, 9, 18, 0, 3, 14, 36, "123")              # the stack
    box(sc, 2, 8, 19, 0, 3, 36, 38, "123")              # its cap
    g = scene(sc)
    for y in range(H):                                   # the hearth's mouth
        for x in range(W):
            if 9 <= x <= 17 and 36 <= y <= 44 and g[y][x] != '.' and (y >= 39 or abs(x - 13) <= 3):
                g[y][x] = 'K'
    for y in range(8, 44, 4):                            # the courses
        for x in range(W):
            if g[y][x] == '2':
                g[y][x] = '3'
    for y in range(8, 44):
        for x in range(W):
            if g[y][x] == '2' and (x + (y // 4) * 3) % 6 == 0 and y % 4:
                g[y][x] = '3'
    return outline(g)


@drawn
def stocks():
    """Village stocks: a plank on two posts, three holes along its middle, a rail on top."""
    return sprite([
        "LLLLLLLLLLLLLLLLLLLLLLLL",
        "MMMMMMMMMMMMMMMMMMMMMMMD",
        "MM..................MMD.",
        "MM..................MMD.",
        "LLLLLLLLLLLLLLLLLLLLLLLL",
        "MMMMMMMMMMMMMMMMMMMMMMMD",
        "MMM..MMMMMM....MMMMM..MD",
        "MM....MMMM......MMM....D",
        "KKKKKKKKKKKKKKKKKKKKKKKK",
        "MM....MMMM......MMM....D",
        "MMM..MMMMMM....MMMMM..MD",
        "MMMMMMMMMMMMMMMMMMMMMMMD",
        "DDDDDDDDDDDDDDDDDDDDDDDD",
        "MM..................MMD.",
        "MM..................MMD.",
        "MM..................MMD.",
        "MM..................MMD.",
        "MMD.................MMD.",
        "DDD.................DDD.",
    ], 32, 32)


@drawn
def archery_target():
    """A straw target on an easel: red and pale rings, three arrows in it, legs behind."""
    W = H = 32
    g = blank(W, H)
    legs = blank(W, H)
    stroke(legs, [(10, 12, 2), (6, 30, 2)], 'M')
    stroke(legs, [(22, 12, 2), (26, 30, 2)], 'M')
    stroke(legs, [(16, 14, 2), (17, 29, 2)], 'D')
    piece(g, legs)
    t = blank(W, H)
    for y in range(H):
        for x in range(W):
            d = ((x + 0.5 - 16) ** 2 + (y + 0.5 - 14) ** 2) ** 0.5
            if d <= 10:
                t[y][x] = 'b' if d > 8 else 'r' if d > 6 else 'b' if d > 4 else 'r' if d > 2 else 'b'
    piece(g, t)
    for ax, ay, dx in ((13, 11, -1), (19, 15, 1), (16, 9, 0)):     # arrows: shaft out, red fletch
        for k in range(1, 5):
            x, y = ax + dx * k, ay - k
            g[y][x] = 'M'
        fx, fy = ax + dx * 5, ay - 5
        g[fy][fx] = 'r'
        if 0 <= fx + 1 < W:
            g[fy][fx + 1] = 'r'
    return outline(g)


@drawn
def toll_gate():
    """A little booth with a window, its red and white barrier lowered across to a post."""
    W, H = 48, 32
    g = sprite([
        "..DDDDDDDDD..",
        ".DLLLLLLLLLD.",
        "DLLLLLLLLLLLD",
        "DDDDDDDDDDDDD",
        ".MMMMMMMMMMD.",
        ".MKKKKKKKKMD.",
        ".MKKKKKKKKMD.",
        ".MKKKKKKKKMD.",
        ".MMMMMMMMMMD.",
        ".MMMMMMMMMMD.",
        ".MMMMMMMMMMD.",
        ".MMMMMMMMMMD.",
        ".MMMMMMMMMMD.",
        ".MMMMMMMMMMD.",
        ".MMMMMMMMMMD.",
        ".DDDDDDDDDDD.",
    ], W, H, x=1)
    arm = sprite(["bbbrrrrbbbbrrrrbbbbrrrrbbbbrrrrbb", "bbbRRRRbbbbRRRRbbbbRRRRbbbbRRRRbb"], W, H, x=13, lift=11)
    piece(g, arm)
    post = sprite(["MD", "MD", "MD", "MD", "MD", "MD", "MD", "MD", "DD"], W, H, x=42, lift=1)
    piece(g, post)
    return g


@drawn
def beehives():
    """Three straw skeps on a low bench, coiled, a black door at the foot of each, bees about."""
    W, H = 48, 32
    g = blank(W, H)
    bench = sprite([
        "TTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTTT",
        "DDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDD",
        ".DD..................................DD...",
        ".DD..................................DD...",
        ".DD..................................DD...",
        ".DD..................................DD...",
    ], W, H)
    piece(g, bench)
    for cx in (10.5, 24, 37.5):
        sk = dome(W, H, cx, 24, 7, 13, 'tTD', lit=-0.8, dark=0.65)
        for y in range(H):
            for x in range(W):
                if sk[y][x] == 't' and y % 3 == 0:
                    sk[y][x] = 'T'
                if sk[y][x] != '.' and y >= 21 and abs(x + 0.5 - cx) <= 1.5:
                    sk[y][x] = 'K'
        piece(g, sk)
    for bx, by in ((5, 6), (20, 3), (31, 7), (44, 5), (40, 10)):
        g[by][bx] = 'K'
    return g


@drawn
def cannon():
    """An iron cannon on its wooden carriage, a big spoked wheel, a stack of balls beside it."""
    W, H = 48, 32
    g = blank(W, H)
    car = sprite([
        "........MMMMMMMMMMMMMMMMM.",
        ".....MMMMMMMMMMMMMMMMMMMM.",
        "..MMMMMMMMMMMMMMMMMMMMMMM.",
        "MMMMMMMMMMMMMMMMMMMMMMMMM.",
        "KKKKKKKKKKKKKKKKKKKKKKKKK.",
    ], W, H, x=2, lift=4)
    piece(g, car)
    barrel = blank(W, H)
    stroke(barrel, [(4, 21, 5), (25, 14, 7)], '3')
    for y in range(H):
        for x in range(W):
            if barrel[y][x] == '3' and (y - 21) + (x - 4) * 7 / 21 < -1.2:
                barrel[y][x] = '2'
    for y in range(11, 18):
        for x in range(26, 29):
            if ring(27, 14, 1.6, 3.6)(x, y):
                barrel[y][x] = '3'
    piece(g, barrel)
    wheel = blank(W, H)
    for y in range(H):
        for x in range(W):
            d = ((x + 0.5 - 17) ** 2 + (y + 0.5 - 23) ** 2) ** 0.5
            if d <= 7:
                wheel[y][x] = 'M' if d > 5.5 or d < 1.5 or abs(x + 0.5 - 17) < 0.8 or abs(y + 0.5 - 23) < 0.8 else 'K'
    piece(g, wheel)
    balls = blank(W, H)
    for cx, cy in ((35, 27), (41, 27), (38, 22)):
        for y in range(H):
            for x in range(W):
                if ring(cx, cy, 2.8, 2.8)(x, y):
                    balls[y][x] = '1' if (x - cx) + (y - cy) < -2.5 else '2' if (x - cx) + (y - cy) < 1 else '3'
        piece(g, balls)
        balls = blank(W, H)
    return g


@drawn
def notice_board():
    """A village notice board under a little roof on two posts, paper notices pinned over it.
    (In the maypole's place: the user, 2026-12-20, "no rusty pole".)"""
    return sprite([
        "........DDDDDD........",
        "......DDLLLLLLDD......",
        "....DDLLLLLLLLLLDD....",
        "..DDLLLLLLLLLLLLLLDD..",
        "DDDDDDDDDDDDDDDDDDDDDD",
        "..MMMMMMMMMMMMMMMMMM..",
        "..MbbbbMMbbbMMMbbbbM..",
        "..MbKKbMMbbbMbbMbKbM..",
        "..MbbbbMMbKbMbbMbbbM..",
        "..MbKKbMMbbbMbKMbKbM..",
        "..MbbbbMMMMMMbbMbbbM..",
        "..MMMMMbbbbbMMMMMMMM..",
        "..MbbbMbKKbbMbbbbbMM..",
        "..MbKbMbbbbbMbKKbbMM..",
        "..MbbbMMMMMMMbbbbbMM..",
        "..DDDDDDDDDDDDDDDDDD..",
        "...MD............MD...",
        "...MD............MD...",
        "...MD............MD...",
        "...MD............MD...",
        "...MD............MD...",
        "..MMDD..........MMDD..",
    ], 32, 32)


@drawn
def sword_stone():
    """A grey boulder, a sword in it point down, its brass hilt standing out of the top."""
    W = H = 32
    g = blank(W, H)
    rock = blank(W, H)
    for y in range(H):
        for x in range(W):
            if ring(16, 23, 12, 7.5)(x, y) and y <= 29:
                u, v = (x + 0.5 - 16) / 12, (y + 0.5 - 23) / 7.5
                rock[y][x] = '1' if u + v < -0.7 else '3' if u + v > 0.55 else '2'
    piece(g, rock)
    sw = sprite([
        "...44...",
        "...45...",
        "...45...",
        "44444555",
        "...11...",
        "...12...",
        "...12...",
        "...12...",
        "...12...",
        "...12...",
    ], W, H, x=12, lift=14)
    piece(g, sw)
    return g


# ================================================================ forest
@drawn
def hunters_blind():
    """A hunter's hide on four tall legs, branches tied over its roof, a slit to watch from,
    a ladder up to its floor."""
    W, H = 32, 48
    g = blank(W, H)
    legs = sprite(["MD" + "." * 14 + "MD"] * 22, W, H, x=6, lift=1)
    piece(g, legs)
    lad = sprite(["M....M", "MMMMMM", "M....M", "M....M", "MMMMMM", "M....M", "M....M", "MMMMMM",
                  "M....M", "M....M", "MMMMMM", "M....M", "M....M", "MMMMMM", "M....M", "M....M",
                  "MMMMMM", "M....M", "M....M", "MMMMMM", "M....M"], W, H, x=13, lift=1)
    piece(g, lad)
    box_ = sprite([
        "...GG..hG...GG.Gh.....",
        ".GGhGGGGhGGGGhGGGGG...",
        "GGGGhGGGGGGhGGGGhGGGG.",
        "hGGGGGGhGGGGGGGGGGhGGG",
        "..MMMMMMMMMMMMMMMMMD..",
        "..MMMMMMMMMMMMMMMMMD..",
        "..MKKKKKKKKKKKKKKKMD..",
        "..MMMMMMMMMMMMMMMMMD..",
        "..MDMMMDMMMDMMMDMMMD..",
        "..MDMMMDMMMDMMMDMMMD..",
        "..MDMMMDMMMDMMMDMMMD..",
        "..DDDDDDDDDDDDDDDDDD..",
    ], W, H, x=4, lift=22)
    piece(g, box_)
    return g


@drawn
def slumped_armour():
    """An empty suit of armour sat slumped against a mossy rock, its helm bowed, a vine over it."""
    W = H = 32
    g = blank(W, H)
    rock = blank(W, H)
    for y in range(H):
        for x in range(W):
            if ring(16, 22, 14, 12)(x, y) and y <= 29:
                rock[y][x] = 'G' if y < 13 or (y < 17 and (x * 3 + y) % 7 < 3) else '3'
    piece(g, rock)
    arm = sprite([
        "...1111...",
        "..111111..",
        "..1KKKK1..",
        "..111111..",
        "...1K11...",
        ".11111111.",
        "111K11K111",
        "11.1111.11",
        "11.1111.11",
        "1..11K1..1",
        "...1..1...",
        ".1111.1111",
        "1111K.K111",
    ], W, H, x=11, lift=2)
    piece(g, arm)
    for y in range(13, 22):                              # the vine over its shoulder
        x = 12 + (y - 13) // 2
        if g[y][x] == '1':
            g[y][x] = 'G'
    return g


@drawn
def hammock():
    """A pale cloth hammock slung between two posts, an open red book left in its hollow."""
    W, H = 48, 32
    g = blank(W, H)
    posts = sprite(["MM" + "." * 34 + "MM"] * 25, W, H, x=4, lift=1)
    piece(g, posts)
    cloth = blank(W, H)
    for x in range(8, 40):
        t = (x - 23.5) / 16
        top = 12 + 9 * (1 - t * t)                      # its upper edge sags, the lower more
        bot = 14 + 12 * (1 - t * t)
        for y in range(int(top), int(bot) + 1):
            cloth[y][x] = 'B' if y >= bot - 1.5 else 'B' if x % 6 == 0 else 'b'
    for x in range(6, 9):                                # its ropes to the posts
        cloth[11 + (x - 6) // 2][x] = 'B'
    for x in range(39, 42):
        cloth[11 + (41 - x) // 2][x] = 'B'
    piece(g, cloth)
    book = sprite(["rr.rr", "rrrrr"], W, H, x=21, lift=12)
    piece(g, book)
    return g


@drawn
def millstone():
    """An old millstone lying flat in the grass, seen from above, its square hole black, grass
    grown up through the hole and round its edge."""
    return sprite([
        "......1111111111111.....",
        "...11111111111111111....",
        ".1111111111111111111113.",
        "111111111KKKKK111111113.",
        "11111111KGGKKK111111133.",
        "111111111KGKK1111111133.",
        ".1111111111111111111333.",
        "3311111111111111111333..",
        ".33333333333333333333...",
        "..G333333333333333.G....",
    ], 32, 16)


@drawn
def carved_bench():
    """A long bench, its back and ends carved with leaves, legs like stumps."""
    return sprite([
        "LL..................................LL",
        "LMDMMDMMMDMMDMMMDMMDMMMDMMDMMMDMMDMMLM",
        "LMMDMMMDMMMDMMMDMMMDMMMDMMMDMMMDMMMDLM",
        "LMDMMDMMMDMMDMMMDMMDMMMDMMDMMMDMMDMMLM",
        "LMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMLM",
        "LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLM",
        "MMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMMD",
        "MDMMMDMMMDMMMDMMMDMMMDMMMDMMMDMMMDMMMD",
        "DDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDD",
        "MMMD..........................MMMD....",
        "MMMD..........................MMMD....",
        "MMMD..........................MMMD....",
        "MMMMD........................MMMMMD...",
    ], 48, 32)


@drawn
def giant_pinecone():
    """A pine cone as big as a person lying on the forest floor, its point to the right, scales
    in rows, each lit on its top and dark under."""
    W = H = 32
    g = blank(W, H)
    cone = blank(W, H)
    for y in range(H):
        for x in range(W):
            u, v = (x + 0.5 - 15) / 13, (y + 0.5 - 20) / 8
            u2 = u if u < 0 else u * (1 + 0.5 * u)          # blunt at its base, tapering to its tip
            if u2 * u2 + v * v <= 1:
                a_, b_ = (x + y) % 6, (x - y) % 6            # the scales: a diamond lattice
                if a_ == 0 or b_ == 0:
                    cone[y][x] = 'd'
                elif a_ == 1 or b_ == 1:
                    cone[y][x] = 'l' if v < 0.3 else 'm'
                else:
                    cone[y][x] = 'm' if v < 0.5 else 'd'
    for y in range(18, 23):                              # the stalk at its base
        for x in (1, 2):
            cone[y][x] = 'm' if y < 21 else 'd'
    piece(g, cone)
    return g


@drawn
def rocking_horse():
    """A wooden rocking horse, its red saddle faded, standing on curved rockers in the moss."""
    return sprite([
        "..DD..................",
        ".DMMM.................",
        "DMMKMM................",
        "MMMMMMD...............",
        "MM.MMMD...............",
        "....MMMD.......D......",
        "....MMMMMrrrrMMMDD....",
        "....MMMMrrrrrrMMMMD...",
        ".....MMMMrrrrMMMMMD...",
        ".....MMMMMMMMMMMMM....",
        "......M..M....M..M....",
        "......M..M....M..M....",
        ".....M...M....M...M...",
        ".....M...M....M...M...",
        "DD..DDDDDDDDDDDDDDD..DD",
        ".DDDDDDDDDDDDDDDDDDDDD.",
    ], 32, 32, x=4)


@drawn
def pulley_frame():
    """A tall wooden A-frame, a pulley wheel in its top, a rope down from it to a bucket."""
    W, H = 32, 48
    g = blank(W, H)
    legs = blank(W, H)
    stroke(legs, [(15, 9, 2), (5, 45, 2)], 'M')
    stroke(legs, [(17, 9, 2), (27, 45, 2)], 'M')
    stroke(legs, [(16, 10, 2), (17, 44, 2)], 'D')
    for x in range(9, 24):                               # a crossbar
        legs[30][x] = 'M'
    piece(g, legs)
    wheel = blank(W, H)
    for y in range(H):
        for x in range(W):
            d = ((x + 0.5 - 16) ** 2 + (y + 0.5 - 6) ** 2) ** 0.5
            if d <= 4:
                wheel[y][x] = 'D' if d > 2.8 or d < 1 else 'K'
    piece(g, wheel)
    for y in range(9, 33):                               # the rope
        g[y][20] = 'b'
    bucket = sprite(["MMMMMM", "MDDDDM", "MMMMMM", ".MDDM.", ".MMMM."], W, H, x=17, lift=10)
    piece(g, bucket)
    return g


@drawn
def easel():
    """A painter's easel with a landscape half painted on its canvas, a stool beside it."""
    W = H = 32
    g = blank(W, H)
    legs = blank(W, H)
    stroke(legs, [(12, 4, 2), (8, 29, 2)], 'M')
    stroke(legs, [(16, 4, 2), (20, 29, 2)], 'M')
    stroke(legs, [(14, 8, 2), (15, 28, 2)], 'D')
    piece(g, legs)
    canvas = sprite([
        "bbbbbbbbbbbb",
        "bbbbbbbbbbbb",
        "bbbbbbbbbbbb",
        "bbbbbbbGGbbb",
        "bbbbbGGGGGbb",
        "bbGGGGGGGGGb",
        "GGGGGGGGGbbb",
        "GGGGGGGbbbbb",
        "bbbbbbbbbbbb",
        "MMMMMMMMMMMM",
    ], W, H, x=8, lift=13)
    piece(g, canvas)
    stool = sprite(["MMMMMM", "DDDDDD", "D....D", "D....D", "D....D"], W, H, x=22, lift=2)
    piece(g, stool)
    return g


@drawn
def birdbath():
    """A mossy stone birdbath full of water, two small birds on its rim."""
    W = H = 32
    g = sprite([
        "...111111111111111...",
        ".11aaaaaaaaaaaaaaa22.",
        "11aaaaaaaaaaaaaaaaa22",
        ".11aaaaaaaaaaaaaaa22.",
        "...222222222222222...",
        "......22222223.......",
        ".......222223........",
        ".......2G2223........",
        ".......2GG223........",
        ".......222223........",
        ".......22G223........",
        "......2222G233.......",
        "....222222222333.....",
        "....GG3333333333.....",
    ], W, H, x=5)
    for bx in (8, 22):                                   # birds on the rim: black, small
        for x, y in ((bx, 13), (bx + 1, 13), (bx + 1, 12), (bx + 2, 13)):
            g[y][x] = 'K'
    return g


# ================================================================ desert
@drawn
def canopy_rug():
    """A red rug laid on the sand under a pale cloth canopy on four red poles, a brass teapot
    left on it."""
    W, H = 48, 32
    g = blank(W, H)
    rug = sprite([
        "....rrrrrrrrrrrrrrrrrrrrrrrrrrrrrr",
        "...rRRRRRRRRRRRRRRRRRRRRRRRRRRRRr.",
        "..rRrrrrrrrrrrrrrrrrrrrrrrrrrrRr..",
        ".rRrrRrrrRrrrRrrrRrrrRrrrRrrrRr...",
        "rRrrrrrrrrrrrrrrrrrrrrrrrrrrRr....",
        "RRRRRRRRRRRRRRRRRRRRRRRRRRRRR.....",
    ], W, H, x=4, lift=2)
    piece(g, rug)
    back = sprite(["RR" + "." * 33 + "RR"] * 14, W, H, x=6, lift=8)
    lay(g, outline(back))
    front = sprite(["RR" + "." * 27 + "RR"] * 18, W, H, x=2, lift=2)
    piece(g, front)
    top = sprite([
        "......bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb..",
        "....bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbB...",
        "..bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbB.....",
        "BBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBBB......",
        "B.BB.BB.BB.BB.BB.BB.BB.BB.BB.BB.B.......",
    ], W, H, x=1, lift=19)
    piece(g, top)
    pot = sprite([".BB.", "BBBB", "BBBB"], W, H, x=20, lift=4)
    piece(g, pot)
    return g


@drawn
def dry_fountain():
    """A round stone fountain gone dry, sand drifted into its basin, a cracked stub of a
    column in its middle."""
    W, H = 48, 32
    g = blank(W, H)
    basin = blank(W, H)
    for y in range(H):
        for x in range(W):
            outer = ring(23.5, 19, 21, 8.5)(x, y)
            inner = ring(23.5, 18.5, 17, 6)(x, y)
            wall = ring(23.5, 23, 21, 6.5)(x, y) and y >= 19
            if inner:
                basin[y][x] = '2' if y < 15 else '4'        # its far wall's inside in shade, sand drifted in
            elif outer:
                basin[y][x] = '1'
            elif wall:
                basin[y][x] = '2'
    for x, y in ((9, 24), (10, 25), (10, 26), (33, 23), (34, 24), (34, 25), (35, 26)):
        basin[y][x] = 'K'                                  # cracks in its wall
    piece(g, basin)
    col = sprite(["1112", "1K12", "1122", "11K2", "1122", "1122", "1122", "1122"], W, H, x=22, lift=11)
    piece(g, col)
    return g


@drawn
def rocker_box():
    """A gold-panner's rocker: a wooden box with a riffled chute on legs, its handle up, a
    pan and a shovel left beside it."""
    W = H = 32
    g = blank(W, H)
    box_ = sprite([
        "................L.",
        "................M.",
        "..LLLLLLLLLL....M.",
        ".LLLLLLLLLLLL...M.",
        "MMMMMMMMMMMMMD..M.",
        "MKKKKKKKKKKKMD.MM.",
        "MKMKMKMKMKMKMDMM..",
        "MMMMMMMMMMMMMMM...",
        "DDDDDDDDDDDDDDD...",
        "..DD.......DD.....",
        "..DD.......DD.....",
        ".DDDDDDDDDDDDD....",
        "DD...........DD...",
    ], W, H, x=1, lift=4)
    piece(g, box_)
    pan = sprite(["..DDDDDD..", ".DK4KK4KD.", "DDDDDDDDDD"], W, H, x=20, lift=1)
    piece(g, pan)
    return g


@drawn
def camel_saddle():
    """A camel saddle set down on the sand: a wooden frame, bright red saddlebags hanging from
    it, a rope halter coiled beside. (No camel: an animal reads as a monster.)"""
    return sprite([
        "...MM...........MM....",
        "...MM...........MM....",
        "...MMrrrrrrrrrrrMM....",
        "...MrrrrrrrrrrrrrM....",
        "..RRRRRRRRRRRRRRRRR...",
        "..rrr.DDDDDDDDD.rrr...",
        "..rrr.D.......D.rrr...",
        "..rRr.D.......D.rRr...",
        "..rrr.D.......D.rrr...",
        "..R.R.D.......D.R.R...",
        "......D.......D.......",
        ".....DD.......DD......",
    ], 32, 32)


@drawn
def water_tower():
    """A wooden water tank on four tall stilts, hooped in iron, a ladder up its side, a spout
    with a drip under it."""
    W, H = 32, 48
    g = blank(W, H)
    st = sprite(["DD" + "." * 6 + "DD" + "." * 6 + "DD"] * 22, W, H, x=6, lift=1)
    piece(g, st)
    for y, x0 in ((32, 8), (40, 8)):                    # cross braces
        for x in range(x0, 24):
            g[y][x] = 'D'
    tank = sprite([
        "....LLLLLLLLLL....",
        "..LLLLLLLLLLLLLL..",
        ".MMMMMMMMMMMMMMMD.",
        "KKKKKKKKKKKKKKKKKK",
        "LMMMMMMMMMMMMMMMMD",
        "LMMMMMMMMMMMMMMMMD",
        "LMMMMMMMMMMMMMMMMD",
        "KKKKKKKKKKKKKKKKKK",
        "LMMMMMMMMMMMMMMMMD",
        "LMMMMMMMMMMMMMMMMD",
        "LMMMMMMMMMMMMMMMMD",
        "KKKKKKKKKKKKKKKKKK",
        ".DDDDDDDDDDDDDDDD.",
    ], W, H, x=6, lift=23)
    piece(g, tank)
    spout = sprite(["MMMM", "...M"], W, H, x=24, lift=27)
    piece(g, spout)
    g[22][27] = 'a'
    g[24][27] = 'a'
    return g


@drawn
def prayer_flags():
    """A line of small flags strung between two leaning poles in the sand, each a colour."""
    W, H = 48, 32
    g = blank(W, H)
    poles = blank(W, H)
    stroke(poles, [(5, 6, 2), (7, 29, 2)], 'M')
    stroke(poles, [(42, 7, 2), (40, 29, 2)], 'M')
    piece(g, poles)
    pts = [(x, round(8 + 5 * (1 - ((x - 23.5) / 18) ** 2))) for x in range(6, 42)]
    for x, y in pts:
        g[y][x] = 'K'
    # colours a cell at a time: no 16px cell more than three tones with the poles
    cols = ['r', 'I', 'r', 'I', 't', 'c', 't', 'c', 'G', 'r', 'G']
    for k, fx in enumerate(range(9, 40, 3)):
        y = dict(pts)[fx]
        f = blank(W, H)
        for j in range(1, 5):
            for i in range(2):
                f[y + j][fx + i] = cols[k]
        piece(g, f)
    return g


@drawn
def snake_basket():
    """A snake charmer's round basket with its lid off, a green cobra risen out of it with its
    hood spread, the flute left lying beside."""
    W = H = 32
    g = blank(W, H)
    lid = sprite(["..tttttt..", ".tTTTTTTt.", "tttttttttt"], W, H, x=1, lift=1)
    piece(g, lid)
    snake = sprite([
        "..GGG..",
        ".GGGGG.",
        "GGKGKGG",
        "GGGGGGG",
        ".GGGGG.",
        "..GGG..",
        "...GG..",
        "...GG..",
        "..GG...",
    ], W, H, x=13, lift=13)
    piece(g, snake)
    bk = sprite([
        "..TTTTTTTTTTTT..",
        ".TKKKKKKKKKKKKT.",
        "..TTTTTTTTTTTT..",
        ".ttttttttttttTT.",
        "tttttttttttttTTT",
        "TTTTTTTTTTTTTTTT",
        "tttttttttttttTTT",
        "tttttttttttttTTT",
        "TTTTTTTTTTTTTTTT",
        ".ttttttttttttTT.",
        "..TTTTTTTTTTTT..",
    ], W, H, x=8, lift=1)
    piece(g, bk)
    fl = sprite(["MMMMMMM", ".K.K.K."], W, H, x=24, lift=1)
    piece(g, fl)
    return g


@drawn
def armillary():
    """A brass armillary sphere of crossed rings on a sandstone plinth half sunk in the sand."""
    W = H = 32
    g = blank(W, H)
    plinth = sprite(["...55555555...", "...56666666...", "....565666....", "....565666....",
                     "...5555666666.", "..55555566666.", "66666666666666"], W, H, x=9, lift=1)
    piece(g, plinth)
    rings = blank(W, H)
    for y in range(H):
        for x in range(W):
            u, v = x + 0.5 - 16, y + 0.5 - 12
            d = (u * u + v * v) ** 0.5
            e1 = ((u / 9) ** 2 + (v / 3.5) ** 2) ** 0.5           # the equator, seen tilted
            e2 = ((u / 3.5) ** 2 + (v / 9) ** 2) ** 0.5           # the meridian, edge on
            if abs(d - 8.5) < 0.8 or abs(e1 - 1) < 0.12 or abs(e2 - 1) < 0.12:
                rings[y][x] = '4' if u + v < 0 else '5'
    rings[12][16] = '6'
    piece(g, rings)
    return g


# ================================================================ snow
@drawn
def igloo():
    """A small igloo of ice blocks, its low entrance tunnel black at the front."""
    W, H = 48, 32
    g = blank(W, H)
    dm = dome(W, H, 26, 29, 16, 17, 'iIj', lit=-0.6, dark=0.7)
    for y in range(H):
        for x in range(W):
            if dm[y][x] != '.':
                if (y - 29) % 5 == 0 or (x + ((29 - y) // 5) * 4) % 8 == 0:
                    dm[y][x] = 'I' if dm[y][x] == 'i' else 'j'
    piece(g, dm)
    tun = sprite(["..iiiiii...", ".iiiiiiiI..", "iiKKKKKiII.", "iKKKKKKKII.", "iKKKKKKKII.", "iKKKKKKKII."], W, H, x=3, lift=2)
    piece(g, tun)
    return g


@drawn
def snow_fort():
    """A low wall of packed snow bricks, a pyramid of snowballs behind it, a red flag on a stick."""
    W, H = 48, 32
    g = blank(W, H)
    flag = sprite(["rrrrM", "rrrrM", "rrrrM", "...M.", "...M.", "...M.", "...M.", "...M.", "...M."], W, H, x=32, lift=11)
    piece(g, flag)
    balls = blank(W, H)
    for cx, cy in ((14, 16), (19, 16), (16.5, 12)):
        b_ = blank(W, H)
        for y in range(H):
            for x in range(W):
                if ring(cx, cy, 2.6, 2.6)(x, y):
                    b_[y][x] = 'w' if (x - cx) + (y - cy) < 0.5 else 's'
        piece(balls, b_)
    lay(g, balls)
    wall = sprite([
        "wwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwwww",
        "ssssssssssssssssssssssssssssssssssssssss",
        "sSssssssSssssssSssssssSssssssSssssssSsss",
        "SSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSS",
        "ssssSssssssSssssssSssssssSssssssSssssssS",
        "ssssSssssssSssssssSssssssSssssssSssssssS",
        "SSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSS",
    ], W, H, lift=2)
    piece(g, wall)
    return g


@drawn
def lookout():
    """A small wooden lookout on four legs, snow on its roof, a ladder up to its floor."""
    W, H = 32, 48
    g = blank(W, H)
    legs = sprite(["MD" + "." * 12 + "MD"] * 22, W, H, x=7, lift=1)
    piece(g, legs)
    for y, a, b_ in ((34, 9, 21), (40, 9, 21)):
        for x in range(a, b_):
            g[y][x] = 'D'
    lad = sprite(["M...M", "MMMMM", "M...M", "M...M", "MMMMM", "M...M", "M...M", "MMMMM", "M...M", "M...M",
                  "MMMMM", "M...M", "M...M", "MMMMM", "M...M", "M...M", "MMMMM", "M...M"], W, H, x=24, lift=1)
    piece(g, lad)
    hut = sprite([
        "....wwwwwwwwwwww....",
        "..wwwwwwwwwwwwwwww..",
        "wwwwwwwwwwwwwwwwwwww",
        "DDDDDDDDDDDDDDDDDDDD",
        "..M..............M..",
        "..M..............M..",
        "..M..............M..",
        "LLLLLLLLLLLLLLLLLLLL",
        "MMMMMMMMMMMMMMMMMMMD",
        "MDMMMDMMMDMMMDMMMDMD",
        "MMMMMMMMMMMMMMMMMMMD",
        "DDDDDDDDDDDDDDDDDDDD",
    ], W, H, x=5, lift=22)
    piece(g, hut)
    return g


@drawn
def weather_station():
    """A weather station: a white slatted box on legs, and a tall pole with spinning wind cups."""
    W, H = 32, 48
    g = blank(W, H)
    pole = sprite(["2"] * 38, W, H, x=23, lift=1)
    piece(g, pole)
    cups = sprite(["22.....22", "22.....22", ".2222222.", "....2....", "22..2..22", "22.....22"], W, H, x=19, lift=37)
    piece(g, cups)
    box_ = sprite([
        "wwwwwwwwwwwwww",
        "cccccccccccccS",
        "cKcKcKcKcKcKcS",
        "cccccccccccccS",
        "cKcKcKcKcKcKcS",
        "cccccccccccccS",
        "cKcKcKcKcKcKcS",
        "cccccccccccccS",
        "SSSSSSSSSSSSSS",
        ".M..........M.",
        ".M..........M.",
        ".M..........M.",
        ".M..........M.",
        ".M..........M.",
        ".M..........M.",
        "MM.........MM.",
    ], W, H, x=3, lift=1)
    piece(g, box_)
    return g


@drawn
def telescope():
    """A big brass telescope on a wooden tripod, pointed up at the sky, standing in the snow."""
    W = H = 32
    g = blank(W, H)
    legs = blank(W, H)
    stroke(legs, [(15, 15, 2), (7, 30, 2)], 'M')
    stroke(legs, [(17, 15, 2), (24, 30, 2)], 'M')
    stroke(legs, [(16, 16, 2), (16, 29, 2)], 'M')
    piece(g, legs)
    tube = blank(W, H)
    stroke(tube, [(7, 20, 3), (25, 6, 5)], '5')
    for y in range(H):
        for x in range(W):
            if tube[y][x] == '5' and (y - 20) + (x - 7) * 14 / 18 < -1.5:
                tube[y][x] = '4'
    for x, y in ((16, 13), (17, 12), (16, 12), (17, 13)):
        tube[y][x] = 'K'                                 # a band round it
    piece(g, tube)
    return g


@drawn
def icicle_chimes():
    """A wooden frame hung with long icicles, a row of them like chimes."""
    W = H = 32
    g = blank(W, H)
    frame = sprite(["LLLLLLLLLLLLLLLLLLLLLLLL", "DDDDDDDDDDDDDDDDDDDDDDDD"] + ["MD" + "." * 20 + "MD"] * 20, W, H, x=4, lift=1)
    piece(g, frame)
    for k, x in enumerate(range(8, 26, 3)):
        n = (5, 9, 7, 11, 6, 8)[k]
        ic = blank(W, H)
        for j in range(n):
            ic[11 + j][x] = 'i' if j < n - 2 else 'I'
            if j < n // 2:
                ic[11 + j][x + 1] = 'I'
        piece(g, ic)
    return g


@drawn
def kennels():
    """Two little dog kennels, snow on their roofs, black doors, a red bowl in front, no dogs."""
    W, H = 48, 32
    g = blank(W, H)
    for x0 in (3, 22):
        k = sprite([
            ".....ww.....",
            "....wwww....",
            "...wwwwww...",
            "..wwwwwwww..",
            ".wwwwwwwwww.",
            "wwwwwwwwwwww",
            ".MMMMMMMMMM.",
            ".MMMMKKMMMM.",
            ".MMMKKKKMMM.",
            ".MMMKKKKMMM.",
            ".MMMKKKKMMM.",
            ".MMMKKKKMMM.",
        ], W, H, x=x0, lift=4 if x0 == 3 else 6)
        piece(g, k)
    bowl = sprite(["rrrrr", ".rrr."], W, H, x=37, lift=1)
    piece(g, bowl)
    return g


@drawn
def hockey_goal():
    """A red-framed hockey goal on a small patch of ice, its net black, a stick and puck in front."""
    W = H = 32
    g = blank(W, H)
    ice = blank(W, H)
    for y in range(H):
        for x in range(W):
            if ring(16, 25, 15, 5)(x, y):
                ice[y][x] = 'i'
    piece(g, ice)
    goal = sprite(["rrrrrrrrrrrrrrrr"] + ["r" + "." * 14 + "r"] * 8, W, H, x=8, lift=7)
    piece(g, goal)
    for y in range(17, 24):                              # the net: grey strings, the snow through it
        for x in range(10, 23):
            if g[y][x] == '.' and (x % 3 == 0 or y % 3 == 0):
                g[y][x] = 'S'

    stick = blank(W, H)
    stroke(stick, [(20, 22, 1.5), (26, 28, 1.5), (29, 28, 1.5)], 'M')
    piece(g, stick)
    g[27][13] = g[27][14] = 'K'
    return g


# ================================================================ wasteland
# The Yume Nikki direction (art/concept/wasteland/): things of a town stood alone on the
# brown earth, no road, no town -- machines and signs, never furniture (the piano, bathtub
# and armchair places have that).
@drawn
def vending_machines():
    """Two drinks machines side by side, alone on the earth, their fronts lit lilac."""
    W = H = 32
    g = sprite([
        "rrrrrrrrrrr",
        "rxxxxxxxxRR",
        "rxXxXxXxxRR",
        "rxxxxxxxxRR",
        "rxXxXxXxxRR",
        "rxxxxxxxxRR",
        "rrrrrrrrrRR",
        "rrrKKKrrrRR",
        "rrrrrrrrrRR",
        "rrrrrrrrrRR",
        "rrKKKKKrrRR",
        "rrrrrrrrrRR",
        "RRRRRRRRRRR",
    ], W, H, x=3, lift=2)
    m2 = sprite([
        "77777777777",
        "7xxxxxxxx88",
        "7xXxXxXxx88",
        "7xxxxxxxx88",
        "7xXxXxXxx88",
        "7xxxxxxxx88",
        "77777777788",
        "777KKK77788",
        "77777777788",
        "77777777788",
        "77KKKKK7788",
        "77777777788",
        "88888888888",
    ], W, H, x=17, lift=3)
    piece(g, m2)
    return g


@drawn
def television():
    """An old box television sat on the earth, its screen alive with static, rabbit ears up."""
    W = H = 32
    g = blank(W, H)
    ant = blank(W, H)
    stroke(ant, [(15, 12, 1), (9, 3, 1)], '8')
    stroke(ant, [(17, 12, 1), (23, 4, 1)], '8')
    piece(g, ant)
    tv = sprite([
        "777777777777777777",
        "7KKKKKKKKKKKKK7788",
        "7KxXxxXxxXxxxK7788",
        "7KxxXxxxXxxXxK7788",
        "7KXxxXxxxxXxxK7K88",
        "7KxxxxXxXxxxXK7788",
        "7KxXxxxxxXxxxK7K88",
        "7KKKKKKKKKKKKK7788",
        "777777777777777788",
        "888888888888888888",
        ".99............99.",
    ], W, H, x=7, lift=2)
    piece(g, tv)
    return g


@drawn
def phone_booth():
    """A lone red telephone booth on the bare earth, its glass dark, the receiver hanging off
    its hook on its cord."""
    return sprite([
        "....rrrrrrrrrr....",
        "..rrrrrrrrrrrrRR..",
        "..rccccccccccccR..",
        "..rrrrrrrrrrrrRR..",
        "..rKKKrKKKrKKKrR..",
        "..rKKKrKKKrKKKrR..",
        "..rKKKrKKKrKKKrR..",
        "..rrrrrrrrrrrrrR..",
        "..rKKKrKKKrKKKrR..",
        "..rKKKrKKKrKKKrR..",
        "..rKKKrKKKrKKKrR..",
        "..rrrrrrrrrrrrrR..",
        "..rKKKrKKKrKKKrR..",
        "..rKKKrKKKrKKKrR..",
        "..rKKKrKKKrKKKrR..",
        "..rrrrrrrrrrrrrR..",
        "..rKKKrKKKrKKKrR..",
        "..rKKKrKKKrKKKrR..",
        "..rKKKrKKKrKKKrR..",
        "..rrrrrrrrrrrrrR..",
        "..rrrrrrrrrrrrrR..",
        "..rrrrrrrrrrrrrR..",
        "..rrrrrrrrrrrrrR..",
        "..RRRRRRRRRRRRRR..",
        ".RRRRRRRRRRRRRRRR.",
    ], 32, 48, lift=2)


@drawn
def bus_stop():
    """A bus stop shelter with its bench and its sign on a pole, out on the earth with no road."""
    W, H = 48, 32
    g = blank(W, H)
    shelter = sprite([
        "777777777777777777777777777",
        "888888888888888888888888888",
        "7.......................78.",
        "7.xxxxxxxxxxxxxxxxxxxxx.78.",
        "7.xXXXXXxxxxxxxxxxXXXXx.78.",
        "7.xxxxxxxxxxxxxxxxxxxxx.78.",
        "7.......................78.",
        "7.......................78.",
        "7.88888888888888888888..78.",
        "7.99999999999999999999..78.",
        "7..9................9...78.",
        "7..9................9...78.",
        "88.....................888.",
    ], W, H, x=2, lift=2)
    piece(g, shelter)
    sign = sprite([".rrrr.", "rrccrr", "rrccrr", ".rrrr.", "..8...", "..8...", "..8...", "..8...", "..8...",
                   "..8...", "..8...", "..8...", "..8...", "..8...", "..8...", "..8...", ".888.."], W, H, x=35, lift=1)
    piece(g, sign)
    return g


@drawn
def traffic_light():
    """A traffic light on a tall pole showing red over a few white crossing stripes on the
    bare earth, and no road."""
    W, H = 32, 48
    g = blank(W, H)
    stripes = blank(W, H)
    for y0 in (38, 42):
        for x in range(3, 29):
            if x % 6 < 4:
                stripes[y0][x] = stripes[y0 + 1][x] = 'c'
    piece(g, stripes)
    lt = sprite([
        "999999",
        "9rrrr9",
        "9rrrr9",
        "999999",
        "9KKKK9",
        "9KKKK9",
        "999999",
        "9KKKK9",
        "9KKKK9",
        "999999",
        "..88..",
    ] + ["..88.."] * 24 + [".8888."], W, H, x=16, lift=6)
    piece(g, lt)
    return g


@drawn
def stone_hand():
    """A giant grey stone hand reaching up out of the earth, its fingers open."""
    return sprite([
        "......7...7...........",
        "...7..7...7...7.......",
        "...7..77..77..7.......",
        "...77.77..77..78......",
        "...77.77..77..78......",
        "...77.77..778.78......",
        "...777777777887888.78.",
        "...777777777788888778.",
        "...77777777778888788..",
        "...7777777777888888...",
        "....777777777888888...",
        "....77777777788888....",
        ".....7777777788888....",
        ".....777777778888.....",
        ".....777777778888.....",
        "....77777777788889....",
        "..99999999999999999...",
    ], 32, 32)


@drawn
def birdcage():
    """A giant empty domed birdcage standing on the earth, brass bars, its little door open."""
    W = H = 32
    g = blank(W, H)
    base = sprite(["5555555555555555555555", "6666666666666666666666"], W, H, x=5, lift=1)
    piece(g, base)
    bars = blank(W, H)
    for x in range(7, 26, 3):                            # the bars, up to the dome
        u = (x + 0.5 - 16) / 10
        top = round(10 - 7 * (1 - u * u) ** 0.5) if abs(u) < 1 else 10
        for y in range(top, 28):
            bars[y][x] = '4' if x < 16 else '5'
    for x in range(6, 27):                               # the dome's rim and a hoop low down
        u = (x + 0.5 - 16) / 10.5
        if abs(u) <= 1:
            bars[round(10 - 7 * (1 - u * u) ** 0.5)][x] = '5'
        bars[20][x] = '5'
    bars[2][16] = bars[1][16] = '5'                       # its ring
    for y in range(21, 28):                               # the door, swung open on the right
        bars[y][19] = bars[y][22] = '.'
        bars[y][27] = '4'
    piece(g, outline_thin(bars))
    return g


def outline_thin(g):
    """Bars need no line of their own: they stand bare, the earth through them."""
    return g


@drawn
def fallen_clock():
    """A huge round clock face lying tilted on the earth, its hands stopped, its glass cracked."""
    W = H = 32
    g = blank(W, H)
    c = blank(W, H)
    for y in range(H):
        for x in range(W):
            u, v = (x + 0.5 - 16) / 14, (y + 0.5 - 20) / 8
            if u * u + v * v <= 1:
                c[y][x] = 'b' if u * u + v * v <= 0.72 else '8'
            elif ((x + 0.5 - 16) / 14) ** 2 + ((y - 1.5 - 20) / 8) ** 2 <= 1 and y > 20:
                c[y][x] = '9'                            # its rim's thickness under it
    for k in range(12):                                  # the hours
        a = k * math.pi / 6
        c[round(20 + 6.2 * math.sin(a))][round(16 + 11 * math.cos(a))] = 'K'
    for t in range(1, 8):                                # the hands
        c[20][16 + t] = 'K'
    for t in range(1, 5):
        c[20 - t][16 - t // 2] = 'K'
    for x, y in ((8, 16), (9, 17), (10, 17), (11, 18), (12, 18)):
        c[y][x] = 'B'                                    # the crack across its glass
    piece(g, c)
    return g


# ================================================================ coast
@drawn
def anchor():
    """A big ship's anchor stuck slantwise in the sand, a length of chain run out from its ring."""
    W = H = 32
    g = blank(W, H)
    chain = blank(W, H)
    for k, (x, y) in enumerate(((20, 7), (23, 9), (25, 12), (27, 15))):
        for j in range(3):
            for i in range(3):
                if (i, j) != (1, 1):
                    chain[y + j][x + i] = '3'
    piece(g, chain)
    a = blank(W, H)
    stroke(a, [(17, 6, 3), (12, 25, 3)], '2')            # the shank
    stroke(a, [(9, 12, 2), (21, 15, 2)], '2')            # the stock
    stroke(a, [(4, 22, 3), (12, 27, 3), (21, 22, 3)], '3')   # the arms, half in the sand
    for y in range(4, 9):
        for x in range(15, 21):
            if ring(18, 6, 2.6, 2.6)(x, y) and not ring(18, 6, 1.2, 1.2)(x, y):
                a[y][x] = '2'
    for y in range(H):
        for x in range(W):
            if a[y][x] == '2' and x + y < 20:
                a[y][x] = '1'
    piece(g, a)
    return g


@drawn
def lobster_pots():
    """Wooden lobster pots stacked two and one, slatted, a coil of rope beside them."""
    W = H = 32
    g = blank(W, H)
    rope = blank(W, H)
    for y in range(H):
        for x in range(W):
            d = ((x + 0.5 - 25) / 5.5) ** 2 + ((y + 0.5 - 26) / 3.2) ** 2
            if d <= 1:
                rope[y][x] = 'K' if 0.3 < d < 0.42 or d < 0.08 else 'b' if y < 26 else 'B'
    piece(g, rope)
    pot = ["MMMMMMMMMM", "MKMKMKMKMD", "MKMKMKMKMD", "MKMKMKMKMD", "MKMKMKMKMD", "DDDDDDDDDD"]
    for x0, lift in ((2, 1), (11, 1), (6, 7)):
        piece(g, sprite(pot, W, H, x=x0, lift=lift))
    return g


@drawn
def net_rack():
    """A wooden frame with fishing nets hung over it to dry, a few red floats in the mesh."""
    W, H = 48, 32
    g = blank(W, H)
    frame = sprite(["LLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLLL", "DDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDDD"]
                   + ["MD" + "." * 16 + "MD" + "." * 16 + "MD"] * 20, W, H, x=2, lift=1)
    piece(g, frame)
    for y in range(11, 26):                              # the net, hanging in two swags
        for x in range(5, 42):
            sag = 22 + 3 * math.sin((x - 5) / 18.5 * math.pi * 2) ** 2
            if y <= sag and g[y][x] == '.' and ((x + y) % 3 == 0 or (x - y) % 3 == 0):
                g[y][x] = 'D'
    for x, y in ((9, 20), (16, 23), (27, 19), (35, 23)):
        g[y][x] = g[y][x + 1] = g[y + 1][x] = g[y + 1][x + 1] = 'r'
    return g


@drawn
def ship_wheel():
    """A ship's wheel half buried upright in the sand, its spokes and handles standing out.
    (In the figurehead's place: lying on the sand it read as a body.)"""
    W = H = 32
    g = blank(W, H)
    w = blank(W, H)
    cx, cy = 16, 18
    for y in range(H):
        for x in range(W):
            u, v = x + 0.5 - cx, y + 0.5 - cy
            d = (u * u + v * v) ** 0.5
            ang = math.atan2(v, u)
            spoke = min(abs(((ang / (math.pi / 4)) % 1) - 0) , abs(((ang / (math.pi / 4)) % 1) - 1)) * d < 0.9
            if 7.5 <= d <= 10 or d <= 2.2 or (d < 7.5 and spoke):
                w[y][x] = 'L' if u + v < -3 else 'M' if u + v < 4 else 'D'
            elif 10 < d <= 13.5 and spoke:
                w[y][x] = 'M'                            # the handles
    for y in range(26, H):                               # its foot under the sand
        for x in range(W):
            w[y][x] = '.'
    piece(g, w)
    return g


@drawn
def buoy():
    """A big red and white banded buoy washed up on its side, a chain trailing from it."""
    W = H = 32
    g = blank(W, H)
    for k, (x, y) in enumerate(((22, 24), (25, 25), (28, 26))):
        ch = blank(W, H)
        for j in range(2):
            for i in range(3):
                ch[y + j][x + i] = '3'
        piece(g, ch)
    b = blank(W, H)
    for y in range(H):
        for x in range(W):
            u, v = (x + 0.5 - 13) / 10, (y + 0.5 - 20) / 7
            if u * u + v * v <= 1:
                band = int((x - 3) / 4) % 2
                b[y][x] = ('c' if band else 'r') if v < 0.4 else ('b' if band else 'R')
    piece(g, b)
    return g


@drawn
def sandcastle():
    """A big sandcastle, towers and a wall between, a red flag on top, a red bucket by it."""
    W = H = 32
    g = blank(W, H)
    cast = sprite([
        "........r.........",
        "........rr........",
        "........5.........",
        ".......444........",
        "4.4...44455..4.4..",
        "44455.44455..44455",
        "44455.44455..44455",
        "444554444555444455",
        "444554444555444455",
        "444554K44555444455",
        "44455KKK4555444455",
        "555555555555555555",
    ], W, H, x=1, lift=2)
    piece(g, cast)
    buck = sprite(["rrrrr", ".rrR.", ".rrR."], W, H, x=22, lift=1)
    piece(g, buck)
    return g


# ================================================================ export
def design_for(name):
    """The design dict gen_entrance_art.py reads for one landmark."""
    cw, ch = CELLS[name]
    W, H = cw * CELL, ch * CELL
    g = keep4([list(r) for r in DRAW[name]()], PAL)
    assert len(g) == H and len(g[0]) == W, '%s: drawn %dx%d, wants %dx%d' % (name, len(g[0]), len(g), W, H)
    grid = Grid(W, H)
    grid.g = g
    bottom = max(y for y in range(H) if any(c != '.' for c in g[y]))
    foot = set()
    for y in range(max(0, bottom - 2), bottom + 1):
        xs = [x for x in range(W) if g[y][x] != '.']
        if xs:
            foot |= {(x, y) for x in range(min(xs), max(xs) + 1)}
    stand(grid, lambda x, y: bottom, foot)
    return export(name, PAL, cw + 1, ch, [(0, 0, grid)], (cw, ch - 1), cw + 1)


STUB = '''"""The {name} landmark ({ground}): drawn in lm_set.py, this is what gen_entrance_art.py reads."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from lm_set import design_for
from landmark_shapes import main


def design():
    return design_for('{name}')


if __name__ == '__main__':
    main(design)
'''


def build(name):
    d = design_for(name)
    rows = d['views'][name]
    g = [list(r) for r in rows]
    im = write(g, d['pal'], os.path.join(HERE, name + '.png'))
    with open(os.path.join(HERE, name + '_design.py'), 'w', encoding='utf-8') as f:
        f.write(STUB.format(name=name, ground=GROUND[name]))
    return im


def board(ground, out):
    """Every drawn design of a ground on its own ground colour, at 1x and 4x, the chest in."""
    from PIL import Image, ImageDraw
    BG = {'grass': (56, 152, 56), 'forest': (40, 120, 48), 'desert': (232, 208, 136), 'snow': (236, 240, 248),
          'wasteland': (86, 52, 24), 'coast': (232, 208, 136)}[ground]
    chest = Image.open(os.path.join(HERE, 'chest.png')).convert('RGBA').crop((0, 0, 16, 16))
    names = [n for n in DRAW if GROUND[n] == ground]
    ims = []
    for n in names:
        im = Image.open(os.path.join(HERE, n + '.png')).convert('RGBA')
        cw, ch = CELLS[n]
        im.alpha_composite(chest, (cw * CELL, (ch - 1) * CELL))
        ims.append((n, im))
    S, PAD = 4, 16
    per = 4
    lines = [ims[i:i + per] for i in range(0, len(ims), per)]
    W = max(sum(i.width * S for _, i in l) + PAD * (len(l) + 1) for l in lines)
    H = sum(max(i.height * S for _, i in l) + 20 for l in lines) + PAD
    sheet = Image.new('RGBA', (W, H), BG + (255,))
    dr = ImageDraw.Draw(sheet)
    y = PAD
    for l in lines:
        x = PAD
        for n, i in l:
            dr.text((x, y), n, fill=(0, 0, 0, 255))
            sheet.alpha_composite(i.resize((i.width * S, i.height * S), Image.NEAREST), (x, y + 14))
            x += i.width * S + PAD
        y += max(i.height * S for _, i in l) + 20
    sheet.save(out)
    return sheet


if __name__ == '__main__':
    args = sys.argv[1:]
    if args[:1] == ['--board']:
        board(args[1], os.path.join(HERE, 'board_%s.png' % args[1]))
        sys.exit()
    for n in [n for n in DRAW if not args or n in args]:
        im = build(n)
        bb = im.getbbox()
        print(f'{n:18} {im.size}  drawn {bb[2] - bb[0]}x{bb[3] - bb[1]}')
