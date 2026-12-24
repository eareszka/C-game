"""What every barn's rooms share (art/interiors_nes/barn_*_design.py): the town rooms'
oblique shell (tools/interior_nes.py new_room), its back wall in upright boards of the
barn's own paint with a beam across them, the side walls in its trim, as the gable end
is outside (art/structures/props/plains/barn_design.py); the floor the rooms' boards.

The user, 2026-12-21: barns a, g, h have two storeys (a stairwell screen between the
ground room and the loft); c and e two rooms on one floor; b, d, f one room. Farm
things inside, no animals. Room ids 80-95 (src/tilemap.cpp BARN_ROOM).
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
from interior_nes import *
import interior_room as IR

# Each barn's paint (W the boards, Z their joints) and its trim (m: the side walls, the
# band over the floor) -- the exterior's MATERIALS tones (tools/overworld_style.py).
PAINT = {
    'a': {'W': 'b70000', 'Z': '7c0a1b', 'm': 'fcfcfc'},          # red paint, white trim
    'b': {'W': 'fcfcfc', 'Z': 'c6ccda', 'm': 'b70000'},          # white paint, red trim
    'c': {'W': '967448', 'Z': '785830', 'm': '493712'},          # weathered bare wood, no trim
    'd': {'W': '2c6c44', 'Z': '235436', 'm': 'fcfcfc'},          # barn green, white trim
    'e': {'W': 'b70000', 'Z': '7c0a1b', 'm': 'fcfcfc'},          # red upright boards
    'f': {'W': 'fae488', 'Z': 'f0bc3c', 'm': 'fcfcfc'},          # yellow paint
    'g': {'W': 'b70000', 'Z': '7c0a1b', 'm': 'fcfcfc'},          # tall red gambrel
    'h': {'W': '967448', 'Z': '785830', 'm': '493712'},          # the loft's wood
    'h_stone': {'W': 'c6ccda', 'Z': '9797aa', 'm': '595965'},    # the bank barn's stone storey
}
BOARD_W = 6                     # an upright board's width: the exterior's (boards_tone)
BEAM_UP = (25, 28)              # the beam across the back wall: its rows, up from the wall's foot


def board_wall(r, stone=False):
    """The back wall over the shell's brick: upright boards BOARD_W across, the joint at
    each one's right in Z, a beam (black-edged, in the trim) across at BEAM_UP; or,
    stone, blocks in courses as the exterior's stone_tone. Windows and doors are
    drawn after it (barn_room)."""
    for (x, y), c in list(r.c.items()):
        if IR.part(x, y) != 'back' or c not in ('W', 'Z', 'm'):
            continue
        up = IR.foot_of(x) - 1 - y
        if up <= 2:
            continue                                     # the foot line and the band over it
        if stone:
            rr, lx = (up - 3) % 5, (x + ((up - 3) // 5) % 2 * 4) % 8
            t = 'K' if rr == 4 or lx == 0 else 'Z' if rr == 3 or lx == 7 else 'W'
        elif BEAM_UP[0] <= up <= BEAM_UP[1]:
            t = 'K' if up in BEAM_UP else 'm'
        else:
            t = 'Z' if (x - IR.BX0) % BOARD_W == BOARD_W - 1 else 'W'
        r.c[(x, y)] = t


def floor_retone(r, tone):
    """The floor's boards in another letter (the stable's packed earth): every 'T'."""
    for q, c in list(r.c.items()):
        if c == 'T' and IR.part(*q) == 'floor':
            r.c[q] = tone


def barn_room(windows=((80, 15), (160, 15)), door=True, stone=False):
    """new_room(), its back wall boards (or stone) before the windows and door go in."""
    r = NesRoom()
    IR.shell(r)
    board_wall(r, stone=stone)
    for x, y in windows:
        IR.window(r, x, y)
    if door:
        IR.barn_door(r)
    return r


# ---- floor pieces: oblique boxes (the user, 2026-12-21) -----------------------
#
# Everything that stands on the floor follows the oblique projection, as Mother 1's
# furniture does (the user's references: the Podunk hotel's rooms, Ninten's house): a
# front face square on, its top and right side running back up and to the right at 45
# degrees. Only what hangs on a wall may be flat. So each piece is drawn here as its box
# first -- the shape and the parts that matter, in plain tones -- and PixelLab's edit
# gives that drawing its look and keeps its shape (box_png, then `pixellab-cli edit`), as
# the town rooms' bed and bench were made.

BOX_TONES = {'K': '000000', 'F': '94703d', 'P': 'd7a175', 'T': 'c18a39', 'D': '5c4226',
             'U': '84a7e9', 'N': '474751', 'h': 'fae488', 'g': 'c9a433',
             'L': 'c6ccda', 'S': '9797aa',                      # stone, lit and base
             'R': 'b70000', 'r': '7c0a1b'}                      # apples


def stall(r, x0, fy):
    """A stall against the back wall: plank sides and a front of planks with a half door,
    its top the tops of its walls round the dark inside."""
    w, dep, high = 28, 8, 24
    def front(a, z):
        if a in (1, 2, w - 3, w - 2):
            return 'D'                                      # the posts
        if 6 <= a <= w - 7:
            if z > 12:
                return 'N'                                  # over the half door: the dark inside
            return 'K' if z == 12 or a in (6, w - 7) or (a - 6) % 4 == 0 else 'T'
        return 'K' if z % 5 == 0 else 'F'
    top = lambda a, k: 'P' if a <= 1 or a >= w - 2 or k == 1 else 'N'
    side = lambda k, z: 'K' if z % 5 == 0 else 'D'
    r.obox(x0, fy, w, dep, high, front, top, side)


def trough(r, x0, fy):
    """A long low water trough: plank sides, its open top water inside a rim."""
    w, dep, high = 26, 6, 7
    front = lambda a, z: 'K' if z == 3 else 'F'
    top = lambda a, k: 'P' if a <= 1 or a >= w - 2 or k <= 1 or k >= dep - 1 else 'U'
    side = lambda k, z: 'D'
    r.obox(x0, fy, w, dep, high, front, top, side)


def bale(r, x0, fy, w=12, dep=6, high=6):
    """A hay bale: a box of straw, two strings round it."""
    tie = lambda a: a in (w // 4, w - 1 - w // 4)
    r.obox(x0, fy, w, dep, high, lambda a, z: 'g' if tie(a) else 'h',
           lambda a, k: 'g' if tie(a) else 'h', lambda k, z: 'g')


def bales(r, x0, fy):
    """Bales stepped: two high at the back, one row in front, so the lower row's top shows."""
    for i in range(2):
        r.obox(x0 + 6 + i * 12, fy - 6, 12, 6, 12,
               lambda a, z: 'g' if a in (3, 8) or z == 6 else 'h',
               lambda a, k: 'g' if a in (3, 8) else 'h', lambda k, z: 'g')
    for i in range(2):
        bale(r, x0 + i * 12, fy)


def hay_heap(r, x0, fy, w=26, dep=8, high=13):
    """Loose hay in a heap: slices of a mound laid back up and to the right at 45 degrees,
    the far ones first, black round its outline."""
    import math
    put = {}
    for k in range(dep, -1, -1):
        bulge = math.sin(math.pi * (k + 0.5) / (dep + 1))   # the heap is highest in the middle
        for a in range(w):
            t = (a + 0.5) / w
            h = int(round(high * bulge * math.sin(math.pi * t))) + 1
            for z in range(h):
                q = (x0 + a + k, fy - k - z)
                put[q] = ('h' if (a + z + k) % 5 else 'g', fy - k)
    for (x, y), (c, f) in put.items():
        edge = any((x + dx, y + dy) not in put for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
        if f >= r.near.get((x, y), -1):
            r.near[(x, y)] = f
            r.fc[(x, y)], r.ffy[(x, y)] = ('K' if edge else c), f
    r.foot |= {(x0 + a + k, fy - k) for a in range(w) for k in range(dep + 1)}


def crates(r, x0, fy):
    """A tall crate and a short one before it to its right: slatted boxes."""
    slat = lambda a, z: 'K' if z % 5 == 0 or a in (2, 13) else 'P'
    r.obox(x0, fy - 4, 16, 6, 14, slat, lambda a, k: 'T', lambda k, z: 'F')
    r.obox(x0 + 12, fy, 12, 5, 8, lambda a, z: 'K' if z == 4 else 'P', lambda a, k: 'T', lambda k, z: 'F')


def wagon(r, x0, fy):
    """A hay wagon: a plank bed on two big wheels, a load of hay on it."""
    w, dep, high = 30, 10, 12
    def front(a, z):
        for c in (6, w - 7):                               # the wheels, round on the front face
            d = (a - c) ** 2 + (z - 4) ** 2
            if d <= 16:
                return 'K' if d >= 9 or d <= 1 else 'D'
        return 'F' if z >= 6 else None
    top = lambda a, k: 'g' if (a + k) % 4 == 0 else 'h'
    side = lambda k, z: 'F' if z >= 6 else None
    r.obox(x0, fy, w, dep, high, front, top, side)


def sacks(r, x0, fy):
    """Three feed sacks in a row, each tied at its top."""
    for i in range(3):
        r.obox(x0 + i * 10, fy, 9, 5, 10, lambda a, z: 'g' if z >= 9 else 'P',
               lambda a, k: 'F' if a == 4 and k in (2, 3) else 'P', lambda k, z: 'T')


def grain_bin(r, x0, fy):
    """A wooden grain bin, open at its top, full of grain."""
    w, dep, high = 18, 10, 16
    r.obox(x0, fy, w, dep, high, lambda a, z: 'K' if a % 4 == 0 else 'F',
           lambda a, k: 'P' if a <= 1 or a >= w - 2 or k <= 1 or k >= dep - 1 else 'h',
           lambda k, z: 'D')


def bales_tall(r, x0, fy):
    """Bales in three steps, the back row three high: a stack to climb with the eyes."""
    for step, h in ((2, 18), (1, 12), (0, 6)):
        r.obox(x0 + step * 6, fy - step * 6, 24, 6, h,
               lambda a, z: 'g' if a in (3, 8, 15, 20) or (z % 6 == 0 and z) or a == 12 else 'h',
               lambda a, k: 'g' if a in (3, 8, 15, 20) or a == 12 else 'h', lambda k, z: 'g')


def barrels(r, x0, fy):
    """Two barrels side by side, iron hoops round them."""
    for i in range(2):
        r.obox(x0 + i * 12, fy, 10, 5, 13, lambda a, z: 'N' if z in (3, 10) else 'F',
               lambda a, k: 'T', lambda k, z: 'N' if z in (3, 10) else 'D')


def stone_stall(r, x0, fy):
    """The bank barn's stable stall: low stone walls, a dark doorway in its front."""
    w, dep, high = 28, 8, 18
    def front(a, z):
        if 8 <= a <= w - 9 and z <= 13:
            return 'N' if z < 13 else 'K'                   # the doorway, dark
        return 'K' if z % 5 == 0 or (a + (z // 5) * 3) % 7 == 0 else 'L'
    r.obox(x0, fy, w, dep, high, front, lambda a, k: 'L' if a <= 1 or a >= w - 2 or k == 1 else 'N',
           lambda k, z: 'K' if z % 5 == 0 else 'S')


def milk_cans(r, x0, fy):
    """Two tall milk cans with their lids on."""
    for i in range(2):
        r.obox(x0 + i * 9, fy, 7, 4, 12, lambda a, z: 'N' if z in (4, 10) else 'L',
               lambda a, k: 'S', lambda k, z: 'S')


def manger(r, x0, fy):
    """A wooden manger, a slatted rack full of hay."""
    w, dep, high = 26, 6, 11
    r.obox(x0, fy, w, dep, high, lambda a, z: 'K' if z > 5 and a % 4 == 0 else 'F',
           lambda a, k: 'P' if a <= 1 or a >= w - 2 or k in (1, dep - 1) else 'h', lambda k, z: 'D')


def bucket(r, x0, fy):
    """A wooden feed bucket with grain in it."""
    r.obox(x0, fy, 9, 5, 7, lambda a, z: 'N' if z == 4 else 'F',
           lambda a, k: 'P' if a in (0, 1, 7, 8) or k in (1, 4) else 'h', lambda k, z: 'D')


def tool_rack(r, x0, fy):
    """A standing rack of threshing flails and rakes, its tools leaning in it."""
    w, dep, high = 20, 4, 22
    def front(a, z):
        if a in (1, 2, w - 3, w - 2) or z in (2, 3):
            return 'D'                                      # its frame
        if a % 5 == 0:
            return 'F'                                      # a handle
        return 'N' if z > 18 and a % 5 in (1, 4) else None
    r.obox(x0, fy, w, dep, high, front, lambda a, k: 'D', lambda k, z: 'D')


def workbench(r, x0, fy):
    """A heavy workbench on four legs, a vise at its end, tools on its top."""
    w, dep, high = 28, 8, 12
    def front(a, z):
        if z >= 8:
            return 'K' if z == 8 else 'T'                   # the top's thick edge
        return 'D' if a in (1, 2, w - 3, w - 2) else None    # legs, the floor between them
    top = lambda a, k: 'N' if (a, k) in ((6, 3), (7, 3), (8, 3), (18, 5), (19, 5)) else 'P'
    side = lambda k, z: ('T' if z >= 8 else 'D' if k in (1, dep - 1) else None)
    r.obox(x0, fy, w, dep, high, front, top, side)


def sawhorse(r, x0, fy):
    """A sawhorse: a beam on splayed legs, a plank across it."""
    w, dep, high = 22, 5, 10
    front = lambda a, z: 'T' if z >= 7 else ('D' if a in (2, 3, w - 4, w - 3) else None)
    side = lambda k, z: 'T' if z >= 7 else ('D' if k in (1, dep - 1) else None)
    r.obox(x0, fy, w, dep, high, front, lambda a, k: 'P', side)


def wheelbarrow(r, x0, fy):
    """A wooden wheelbarrow: its tub, a wheel at the front, its handles behind."""
    w, dep, high = 22, 7, 9
    def front(a, z):
        if (a - 4) ** 2 + (z - 3) ** 2 <= 9:
            return 'K' if (a - 4) ** 2 + (z - 3) ** 2 >= 5 else 'N'   # the wheel
        return 'F' if z >= 4 else None
    top = lambda a, k: 'P' if a <= 1 or a >= w - 2 or k in (1, dep - 1) else 'D'
    side = lambda k, z: 'F' if z >= 4 else None
    r.obox(x0, fy, w, dep, high, front, top, side)


def firewood(r, x0, fy):
    """Split firewood stacked between two posts: the log ends on its front."""
    w, dep, high = 26, 8, 14
    def front(a, z):
        if a in (0, 1, w - 2, w - 1):
            return 'D'
        cx, cz = (a - 2) % 5, (z - 1) % 5
        return 'K' if cx == 4 or cz == 4 else 'P' if (cx, cz) == (2, 2) else 'T'
    r.obox(x0, fy, w, dep, high, front, lambda a, k: 'F', lambda k, z: 'F')


def lumber(r, x0, fy):
    """A stack of planks, their ends showing on the front, laid long into the room."""
    w, dep, high = 14, 14, 8
    r.obox(x0, fy, w, dep, high, lambda a, z: 'K' if z % 2 == 0 or a % 7 == 0 else 'P',
           lambda a, k: 'K' if a % 7 == 0 else 'T', lambda k, z: 'K' if z % 2 == 0 else 'F')


def long_trough(r, x0, fy):
    """A long feed trough on short legs, hay along it."""
    w, dep, high = 40, 5, 7
    front = lambda a, z: ('F' if z >= 3 else 'D' if a in (2, 3, w - 4, w - 3) else None)
    top = lambda a, k: 'P' if a <= 1 or a >= w - 2 or k in (1, dep - 1) else ('g' if a % 3 == 0 else 'h')
    side = lambda k, z: 'F' if z >= 3 else None
    r.obox(x0, fy, w, dep, high, front, top, side)


def potting_shelves(r, x0, fy):
    """Shelves of clay pots against the back wall: three boards, pots standing on them."""
    w, dep, high = 22, 5, 22
    def front(a, z):
        if a in (0, 1, w - 2, w - 1) or z in (0, 1, 8, 15, 22):
            return 'D'                                       # the frame and the boards
        if (z % 7) in (3, 4, 5) and (a - 3) % 6 in (0, 1, 2, 3):
            return 'T' if (z % 7) != 5 else 'F'              # a pot on the shelf
        return 'N'                                           # the dark behind
    r.obox(x0, fy, w, dep, high, front, lambda a, k: 'D', lambda k, z: 'D')


def watering_cans(r, x0, fy):
    """Two tin watering cans side by side."""
    for i in range(2):
        r.obox(x0 + i * 10, fy, 8, 4, 8, lambda a, z: 'N' if z == 6 else 'S',
               lambda a, k: 'L', lambda k, z: 'N')


def sack_pile(r, x0, fy):
    """Feed sacks piled in two steps, the back row two high."""
    for step, h in ((1, 16), (0, 8)):
        r.obox(x0 + step * 5, fy - step * 5, 27, 5, h,
               lambda a, z: 'K' if a % 9 == 0 or (z % 8 == 0 and z) else 'P',
               lambda a, k: 'F' if a % 9 == 4 and k == 2 else 'P', lambda k, z: 'T')


def churn(r, x0, fy):
    """A tall butter churn, hooped, its dasher standing out of its lid."""
    r.obox(x0, fy, 9, 5, 14, lambda a, z: 'N' if z in (3, 11) else 'F',
           lambda a, k: 'D' if (a, k) == (4, 3) else 'T', lambda k, z: 'N' if z in (3, 11) else 'D')


def grain_scale(r, x0, fy):
    """A platform scale: a low iron-edged platform, its beam post at the back."""
    w, dep = 20, 8
    r.obox(x0 + dep - 2, fy - dep + 2, 4, 2, 20, lambda a, z: 'N' if z > 16 else 'S',
           lambda a, k: 'N', lambda k, z: 'N')               # the post, at the back
    r.obox(x0, fy, w, dep, 4, lambda a, z: 'N', lambda a, k: 'F' if a % 4 else 'D', lambda k, z: 'N')


def cider_press(r, x0, fy):
    """A cider press: a slatted tub under a wooden frame with an iron screw."""
    w, dep, high = 18, 8, 20
    def front(a, z):
        if a in (0, 1, w - 2, w - 1) or z in (19, 20):
            return 'D'                                       # the frame
        if z <= 8:
            return 'K' if a % 3 == 0 else 'F'                # the slatted tub
        return 'S' if a in (8, 9) else None                  # the screw
    side = lambda k, z: 'D' if k in (1, dep - 1) or z in (19, 20) or z <= 8 else None
    r.obox(x0, fy, w, dep, high, front, lambda a, k: 'D', side)


def apple_crates(r, x0, fy):
    """Two open crates heaped with red apples."""
    for i in range(2):
        r.obox(x0 + i * 15, fy, 13, 6, 8, lambda a, z: 'K' if z == 4 else 'P',
               lambda a, k: 'P' if a in (0, 12) or k in (1, 5) else ('R' if (a + k) % 3 else 'r'),
               lambda k, z: 'T')


CHEST_PNG = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'structures', 'landmarks', 'chest.png')
CHEST_FOOT = 4                  # the chest's footprint: rows back from its front


def chest_cell(open_=False):
    """The game's own chest (art/structures/landmarks/chest_design.py: every cache's one
    drawing, the user: "chest should use already existing chest sprite"), its 16x16 cell,
    shut or open."""
    from PIL import Image
    return Image.open(CHEST_PNG).convert('RGBA').crop((16, 0, 32, 16) if open_ else (0, 0, 16, 16))


def chest_origin(x0, fy):
    """The cell's top left for a chest whose front stands on floor row fy at column x0."""
    b = chest_cell().getbbox()
    return x0, fy - (b[3] - 1)


def chest(r, x0, fy):
    """Every barn's chest (the user, 2026-12-21), shut: the cache chest standing on row fy,
    solid over its footprint. The game draws the open cell over it once opened."""
    im = chest_cell()
    b = im.getbbox()
    ox, oy = chest_origin(x0, fy)
    foot = {(ox + x, fy - k) for x in range(b[0], b[2]) for k in range(CHEST_FOOT)}
    sprite_rich(r, im, ox + b[0], oy + b[1], fy, foot=foot,
                choices=['785830', '493712', '9797aa'])                 # chest_design.py's wood, its shade, the iron


BOX_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'boxes')


def box_png(name, draw):
    """The piece's box alone, as PixelLab's edit takes it: cropped to its drawing, padded
    to sides of fours (16 at the least) -> art/interiors_nes/boxes/<name>.png."""
    from PIL import Image
    r = NesRoom()
    draw(r, 40, 100)
    xs = [x for x, _ in r.fc]; ys = [y for _, y in r.fc]
    bx0, by0 = min(xs), min(ys)
    bw, bh = max(xs) - bx0 + 1, max(ys) - by0 + 1
    W = max(16, -(-bw // 4) * 4); H = max(16, -(-bh // 4) * 4)
    im = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    ox, oy = (W - bw) // 2, (H - bh) // 2
    for (x, y), c in r.fc.items():
        im.putpixel((x - bx0 + ox, y - by0 + oy), rgb(BOX_TONES[c]) + (255,))
    os.makedirs(BOX_DIR, exist_ok=True)
    im.save(os.path.join(BOX_DIR, name + '.png'))
    return im


def on_floor(r, name, draw, x0, fy, choices=None):
    """A floor piece: its box drawn (draw(r, x0, fy): the feet meet its footprint), then
    PixelLab's edit of that box (art(name)) put over it. The edit must keep the box's
    shape: a drawing more than a pixel off its box's size stops the build."""
    im = art(name)
    def check():
        before = set(r.fc)
        draw(r, x0, fy)
        mine = [q for q in r.fc if q not in before]
        bw = max(x for x, _ in mine) - min(x for x, _ in mine) + 1
        bh = max(y for _, y in mine) - min(y for _, y in mine) + 1
        b = im.getbbox()
        assert abs(b[2] - b[0] - bw) <= 1 and abs(b[3] - b[1] - bh) <= 1, \
            '%s: drawing %dx%d, its box %dx%d' % (name, b[2] - b[0], b[3] - b[1], bw, bh)
    return piece(r, check, im, choices=choices)


def on_wall(r, im, x0, y0, choices, cut=None):
    """A PixelLab piece hung on the back wall, behind everyone."""
    sprite_rich(r, im, x0, y0, IR.BACK, cut=cut, choices=choices)


def barn_finish(r, name, kind, extra=None):
    pal = dict(PAINT[kind], **(extra or {}))
    return finish(r, name, pal)
