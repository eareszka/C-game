"""PixelLab art in a room: the NES-style interiors (art/interiors_nes/).

A room is still laid out by tools/interior_room.py -- its shell, its door,
the boxes its furniture stands in, so the feet meet it as before -- and then
PixelLab's drawings are put over it: textures filling a surface, furniture
drawn over its box, decorations on the walls and the floor. Each drawing is
snapped to a few of the room's tones (K and two more for a sprite, as the NES
draws one), so the four-colours-a-tile rule of finish() still holds.

The room no longer goes into the tile sheet: export() writes
assets/interiors/room_<n>.png (the room, and beside it the furniture's layer,
at 320x240 each) and room_<n>_depth.png (per pixel: R the room's drop to its
floor row, G the furniture's, 255 for nothing; B bit 0 the room's ground,
bit 1 the furniture's), and room_<n>.txt (the 20x15 cells: ' ' outside,
'#' solid, '.' some floor, 'E' the way out), read by src/interior.cpp.

    python tools/interior_nes.py N art/interiors_nes/<name>_design.py
"""
import glob, importlib.util, os, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
sys.path.insert(0, HERE)
from interior_room import *          # noqa: F401,F403 -- the room's parts, for the designs
import interior_room as IR

PIX = os.path.join(ROOT, 'art', 'interiors_nes', 'pixellab')
IR.FURNITURE_TONES = 4      # the user, 2026-11-06: three a tile cut PixelLab's furniture in half; four, as the room's


def game_palette():
    out = []
    for line in open(os.path.join(ROOT, 'art', 'direction', 'game_palette.gpl')):
        p = line.split()
        if len(p) >= 3 and all(v.isdigit() for v in p[:3]):
            out.append(tuple(int(v) for v in p[:3]))
    return out


PALETTE = game_palette()


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def snap(h):
    """The game palette's colour nearest h."""
    c = rgb(h)
    best = min(PALETTE, key=lambda p: sum((a - b) ** 2 for a, b in zip(p, c)))
    return '%02x%02x%02x' % best


def art(name):
    """A PixelLab drawing by its --name (the CLI writes it as name with '-')."""
    hits = glob.glob(os.path.join(PIX, '*', name.replace('_', '-') + '.png'))
    assert hits, 'no PixelLab drawing named ' + name
    return Image.open(sorted(hits)[-1]).convert('RGBA')


def to_tones(im, tones, force=None):
    """Each pixel of im -- clear below half alpha -- as the letter of tones
    {letter: hex} nearest it, by brightness first so light stays light;
    force {source hex: letter} where the nearest is the wrong part (a grey
    mortar joint nearer the brick's red than the mortar's cream)."""
    force = {rgb(k): v for k, v in (force or {}).items()}
    cols = {k: rgb(v) for k, v in tones.items()}
    lum = lambda c: 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]
    def near(c):
        return min(cols, key=lambda k: 2 * (lum(cols[k]) - lum(c)) ** 2 + sum((a - b) ** 2 for a, b in zip(cols[k], c)))
    p, out = im.load(), {}
    memo = {}
    for y in range(im.height):
        for x in range(im.width):
            q = p[x, y]
            if q[3] < 128:
                continue
            out[(x, y)] = force.get(q[:3]) or memo.setdefault(q[:3], near(q[:3]))
    return out


class NesRoom(IR.Room):
    def __init__(self):
        super().__init__()
        self.tones = {}

    def keep(self, tones):
        for k, v in tones.items():
            assert self.tones.get(k, v) == v, 'tone %s given two colours' % k
            self.tones[k] = v


def new_room(windows=((80, 15), (160, 15)), door=True):
    """door=False: an upstairs, whose way out is its stairs."""
    r = NesRoom()
    IR.shell(r)
    for x, y in windows:
        IR.window(r, x, y)
    if door:
        IR.door(r)
    return r


# A round room's measures (room pixels): its middle column, half its width, its wall's
# height, the floor oval's half height and the row of its middle.
ROUND_MID, ROUND_R, ROUND_WALL, ROUND_RY, ROUND_FYC = 128, 50, 80, 20, 111   # taller than wide, as the reference


def round_room(wall=None, door='plank', windows=True):
    """A small round one-room place, as the user's reference draws one (2026-12-20: Mother 2's
    Saturn Valley house, saturnatm.png; "the outline should be exactly like a spherical
    room"): a cylinder seen from above and in front, alone in the black in the middle of the
    screen, a third of it across and taller than wide -- its wall's top edge curved, its sides straight down,
    its floor an oval, the front of the wall cut away and its cut edge a rim along the
    floor's front. The Giant's Boot and the lighthouse.

    The door is in the middle of the back wall, a window either side above it, the town
    rooms' sizes (interior_sizes DOOR_FRONT -- their side-wall DOOR seen square on -- and WINDOW). wall(x, up) -> tone: the wall's own material,
    up pixels above its foot (which follows the floor's back arc, so courses curve round with
    it); the outer fifth each side is turned away, in the side tone m. door: 'plank' the town
    rooms' door square on, in a plain panel of the wall's base tone; 'hole' a dark arch the
    same size. The game leaves it by its doormat cells (ROUND_EXIT).

    IR's shell functions are pointed at the round shape (part, foot_of, the edges, FRONT,
    BACK) so IR.finish works on it unchanged."""
    import math
    mid, R, Hh, ry, fyc = ROUND_MID, ROUND_R, ROUND_WALL, ROUND_RY, ROUND_FYC
    parts, feet = {}, {}
    def arc(x):
        dx = (x + 0.5 - mid) / R
        return math.sqrt(max(0.0, 1 - dx * dx)), abs(dx)
    r = NesRoom()
    for x in range(mid - R, mid + R):
        sx, adx = arc(x)
        top, foot, bot = round(fyc - Hh - ry * sx), round(fyc - ry * sx), round(fyc + ry * sx)
        feet[x] = foot
        for y in range(top, foot):
            up = foot - 1 - y
            if up == 0:
                c = 'K'                                     # the line at the wall's foot
            elif adx > 0.8 or up <= 2:
                c = 'm'                                     # turned away; the band over the foot
            else:
                c = wall(x, up) if wall else 'W'
            r.put(x, y, c, foot)
            parts[(x, y)] = 'back'
        for y in range(foot, bot + 1):
            rim = bot - y
            c = 'W' if rim < 2 else 'K' if rim == 2 else IR.floor_tone(x, y)
            r.put(x, y, c, y)
            parts[(x, y)] = 'floor' if rim > 2 else 'rim'
    IR.part = lambda x, y: parts.get((x, y))
    IR.foot_of = lambda x: feet.get(x, fyc)
    IR.EDGE0, IR.EDGE1, IR.FRONT, IR.BACK = mid - R, mid + R - 1, fyc + ry, feet[mid]
    from interior_sizes import DOOR_FRONT
    dw, dh = DOOR_FRONT                                # the side wall's door seen square on: the player's width
    x0, y1 = mid - dw // 2, feet[mid] - 1             # the door's foot on the wall's foot line
    if door == 'plank':
        for y in range(y1 - dh - 2, y1):              # its panel: the door's two tiles of wall
            for x in range(mid - 16, mid + 16):
                if parts.get((x, y)) == 'back':
                    r.c[(x, y)] = 'W'
    for x in range(x0, x0 + dw) if door == 'hole' else ():   # door=None: an upstairs, left by its ladder
        for y in range(y1 - dh + 1, y1 + 1):
            if door == 'hole':
                a, i = abs(x - (x0 + dw / 2 - 0.5)), y - (y1 - dh + 1)   # the arch: rounded over its top 3 rows
                if i < 3 and a > dw / 2 - (2.5, 1.5, 1.0)[i]:
                    continue
                r.c[(x, y)] = 'K'
    if door == 'plank':
        plank_door(r, x0, y1)
    if windows:
        for wx in (mid - 32, mid + 16):               # on whole tiles, either side above the door
            IR.window(r, wx, 47)
    return r


def plank_door(r, x0, y1, fy=None):
    """The town rooms' plank door seen square on (interior_sizes DOOR_FRONT, the player's
    width): F planks with black seams every 4 px, black round it, a black knob; x0 its left
    column, y1 its foot's row. Into the room's layer, standing on row fy (its foot)."""
    from interior_sizes import DOOR_FRONT
    dw, dh = DOOR_FRONT
    fy = y1 if fy is None else fy
    for x in range(x0, x0 + dw):
        for y in range(y1 - dh + 1, y1 + 1):
            edge = x in (x0, x0 + dw - 1) or y in (y1 - dh + 1, y1)
            r.put(x, y, 'K' if edge or (x - x0) % 4 == 0 else 'F', fy)
    r.put(x0 + dw - 3, y1 - dh // 2, 'K', fy)          # the knob


def slant_door(r, cols, base_of, knob='m'):
    """The town rooms' plank door (IR.door's drawing) standing in a 45-degree wall: over
    the columns cols (DOOR[0] of them, left to right), each column's foot on row
    base_of(x), DOOR[1] tall -- K round it and between its planks every 4 px, F planks,
    a knob. Into the room's layer, each column standing on its own foot."""
    from interior_sizes import DOOR
    cols = list(cols)
    tall = DOOR[1] - 1
    for i, x in enumerate(cols):
        f = base_of(x)
        for y in range(f - tall, f + 1):
            edge = i in (0, len(cols) - 1) or y in (f - tall, f)
            r.put(x, y, 'K' if edge or i % 4 == 0 else 'F', f)
    kx = cols[-3] if base_of(cols[0]) > base_of(cols[-1]) else cols[2]   # by the door's far edge
    r.put(kx, base_of(kx) - tall // 2, knob, base_of(kx))


def side_door(r, x0):
    """A plank door in a room's left or right wall, its first column x0, slanting with
    the wall (IR.foot_of): the way to a stairwell (the user's reference: the rooms reach
    their stairs by a door in a side wall, 2026-12-20)."""
    from interior_sizes import DOOR
    slant_door(r, range(x0, x0 + DOOR[0]), IR.foot_of)


def wall_warp(to, x0):
    """STAIRS entry for a side_door at x0: the door to room `to`, in the left wall or the
    right (by which side of the back wall it is), along its wall's slant."""
    from interior_sizes import DOOR
    x1 = x0 + DOOR[0] - 1
    if x0 < IR.BX0:
        return (to, 'L', x0, x1, x0 + IR.foot_of(x0))
    return (to, 'R', x0, x1, IR.foot_of(x0) - x0)


def mirror_x(x0, w):
    """The first column of something w wide mirrored across the room (the walls' middle):
    a door straight across from another (the user, 2026-12-20)."""
    return IR.EDGE0 + IR.EDGE1 - (x0 + w - 1)


# ---- a stairwell: the way between two floors --------------------------------
#
# The user's reference (2026-12-20): Mother 1's Rosemary's House map. A room's door to
# the stairs opens onto a screen of its own, a staircase alone in the black. Studied
# close (the user: "the way in should be a door on a 45 degree angle"):
# - the landings are flat, no face, their depth running down and to the right at 45
#   degrees -- a parallelogram, as deep as a door is wide; floored in the house's own
#   boards, turned to that depth (the user: "the stairs texture matches the floor while
#   still being stairs");
# - the flight is treads with black between, each tread one board running back at that
#   same 45 degrees, stepping up a few pixels a tread;
# - each door stands at 45 degrees on its landing's outer end, the end cut along it:
#   the lower left one slants as a room's left wall, the upper right one as its right.

WELL_DEEP = 10                  # the landings' and the flight's depth: a door's width
WELL_LOW = (20, 80, 118)        # the lower landing's top edge: first and last columns, row
WELL_HIGH = (176, 236, 22)      # the upper landing's (the flight rises a row a column between)
                                # -- the same length, the whole, doors and all, centred on the
                                # rooms' middle (128): each door straight across from the other
WELL_TREAD = (2, 4)             # a tread's cream columns, and its pitch


def _well_edge(u):
    """The top edge's row over column u (before the depth's shift)."""
    lo1, lot = WELL_LOW[1], WELL_LOW[2]
    hi0, hit = WELL_HIGH[0], WELL_HIGH[2]
    return lot if u <= lo1 else hit if u >= hi0 else lot - (u - lo1)


def well_floor(x, y):
    """The landings' boards: the house's floor (IR.floor_tone -- honey boards, a black
    seam between, their ends a board's length apart), turned to run back as the
    stairwell's depth does, down and to the right (along a board x - y is fixed)."""
    along = (x - y) % IR.BOARD
    board = (x - y) // IR.BOARD
    if along == 0 or (y + board * 13) % IR.BOARD_LEN == 0:
        return 'K'
    return 'T'


def stairwell(windows=(80, 160)):
    """The stairwell screen (see above), in the room frame like every room. The feet walk
    the landings and the flight -- the gaps between treads too. The design marks the room
    SLOPE so left and right climb (src/interior.cpp); the doors are its ways out, by
    well_triggers(); it has no doormat. windows: their columns, as a room's."""
    r = NesRoom()
    a, lt = WELL_LOW[0], WELL_LOW[2]
    b = WELL_HIGH[1]
    lo1, hi0 = WELL_LOW[1], WELL_HIGH[0]
    cream, pitch = WELL_TREAD
    cols = {}
    where = {}                                         # pixel -> the top edge's column it hangs from
    for u in range(a - 2 * WELL_DEEP, b + 1):
        for k in range(WELL_DEEP):
            x, y = u + k, _well_edge(u) + k
            if u < a and x + (y - lt) < a:             # the lower door's end, cut along it ("/")
                continue
            for xx in (x, x + 1) if lo1 < u < hi0 else (x,):   # a flight's 45-degree run leaves no holes
                if xx > b + (y - _well_edge(min(u, b))) and u >= hi0:
                    continue
                where.setdefault((xx, y), u)
                cols.setdefault(xx, []).append(y)
    parts = {}
    for x, ys in cols.items():                          # the walked area: each column's span
        for y in range(min(ys), max(ys) + 1):
            parts[(x, y)] = 'floor'
            u = where.get((x, y))
            if u is None:                              # inside a span: from the nearest edge row
                u = min(where[(x, q)] for q in ys if abs(q - y) == min(abs(q2 - y) for q2 in ys))
            if lo1 < u < hi0:                          # a tread: one board, black between
                c = 'K' if (u - lo1) % pitch >= cream else 'T'
            else:
                c = well_floor(x, y)
            r.put(x, y, c, y)
    # windows: the rooms' (IR.window: 16x16, columns 80 and 160, the user: "same spacing
    # and amount as a regular room"), each as high over the stairs below it as a room's
    # is over its floor, on whole tiles as theirs are -- behind everyone
    wy = 15 - IR.BACK                                 # a room's window top, from its floor line
    r.windows = []                                    # (column, top row): for a design's curtains
    for wx in windows:
        y0 = _well_edge(wx + IR.WINDOW[0] // 2) + wy
        y0 -= (y0 - 15) % 16                           # up onto a whole tile
        w0 = len(r.c)
        IR.window(r, wx, y0)
        r.windows.append((wx, y0))
        for (x, y) in [q for q in r.c if r.fy.get(q) == IR.BACK and wx <= q[0] < wx + IR.WINDOW[0]
                       and y0 <= q[1] < y0 + IR.WINDOW[1]]:
            r.fy[(x, y)] = y0                          # stands behind the feet everywhere
    # the doors, standing on the landings' outer ends
    slant_door(r, range(a - WELL_DEEP, a), lambda x: lt + (a - 1 - x))
    ht = WELL_HIGH[2]
    slant_door(r, range(b + 1, b + 1 + WELL_DEEP), lambda x: ht + (x - b - 1))
    IR.part = lambda x, y: parts.get((x, y))
    IR.foot_of = lambda x: min(cols.get(x, [lt]))
    IR.EDGE0, IR.EDGE1 = min(cols), max(cols)
    IR.FRONT = max(y for _, y in parts)
    return r


def well_triggers(low_to, high_to):
    """The stairwell's STAIRS: the lower door (its end cut as a left wall's slant) -> room
    low_to, the upper (a right wall's) -> high_to. Where the feet arrive by each is the
    engine's, the same for every door (src/interior.cpp warp_before)."""
    a, lt = WELL_LOW[0], WELL_LOW[2]
    b, ht = WELL_HIGH[1], WELL_HIGH[2]
    D = WELL_DEEP
    return [(low_to, 'L', a - D, a - 1, lt + a - 1),
            (high_to, 'R', b + 1, b + D, ht - b - 1)]


def round_foot(x):
    """A round room's floor row at the foot of its back wall over column x (the floor
    oval's back arc), as round_room() lays it."""
    import math
    dx = (x + 0.5 - ROUND_MID) / ROUND_R
    return round(ROUND_FYC - ROUND_RY * math.sqrt(max(0.0, 1 - dx * dx)))


def round_floor_radius(x, y):
    """How far out on a round room's floor (x, y) is: 0 its middle, 1 its edge."""
    import math
    return math.hypot((x + 0.5 - ROUND_MID) / ROUND_R, (y - ROUND_FYC) / ROUND_RY)


LADDER_W = 14                                     # a ladder's width: the player's, as a door's


def round_ladder(r, x0, up=True):
    """A wooden ladder against a round room's back wall, x0 its left column, on the
    furniture's layer behind everyone: up, standing on the floor and climbing to the wall's
    top edge, rails and rungs; down (the room above), only its top showing, its rails
    sinking into a dark slot in the wall's foot -- as the user's stairs down sink under the
    floor line, so it is plain which way it goes."""
    x1 = x0 + LADDER_W - 1
    for x in range(x0, x1 + 1):
        foot = IR.foot_of(x)
        top = min(y for (q, y) in r.c if q == x) if up else foot - 12
        if not up:
            for y in range(top, foot):                       # the slot it goes down through
                r.c[(x, y)] = 'K'
        rail = x in (x0, x0 + 1, x1 - 1, x1)
        for y in range(top, foot):
            rung = (foot - y) % 7 == 3
            if rail:
                c = 'K' if x in (x0, x1) else 'F'
            elif rung:
                c = 'P'
            elif (foot - y) % 7 in (2, 4):
                c = 'K'                                      # the rung's edges
            else:
                continue
            r.fc[(x, y)], r.ffy[(x, y)] = c, foot
            r.near[(x, y)] = foot


def ladder_trigger(to, x0, arrive_x0=None):
    """STAIRS entry for a round_ladder at x0: a door in the back wall over its columns, its
    line the highest of the floor's back arc there. Whoever climbs to the other room stands
    before that room's ladder (src/interior.cpp warp_before)."""
    x1 = x0 + LADDER_W - 1
    return (to, 'B', x0, x1, min(round_foot(x) for x in range(x0, x1 + 1)))


# The floor's cells before a round room's door (the 20x15 grid of room_<n>.txt): the two
# cell rows under the door's foot, the two columns either side of the middle.
_DOOR_ROW = (ROUND_FYC - ROUND_RY + 1 + IR.OY) // 16
ROUND_EXIT = [(c, r) for r in (_DOOR_ROW, _DOOR_ROW + 1) for c in (9, 10)]


def texture(r, im, tones, where, ox=0, oy=0, force=None):
    """Fill the room's pixels for which where(x, y) holds with im tiled, its
    colours as tones. The floor row of each stays the room's."""
    r.keep(tones)
    t = to_tones(im, tones, force)
    w, h = im.size
    for (x, y) in list(r.c):
        if where(x, y):
            c = t.get(((x - ox) % w, (y - oy) % h))
            if c:
                r.c[(x, y)] = c


def clear_furniture(r, box):
    """Take off the furniture's layer what lies in box (x0, y0, x1, y1), keeping
    the floor rows it stood on, for a drawing to go in its place."""
    x0, y0, x1, y1 = box
    rows = {}
    for q in [q for q in r.fc if x0 <= q[0] <= x1 and y0 <= q[1] <= y1]:
        rows[q] = r.ffy[q]
        del r.fc[q], r.ffy[q]
        r.near.pop(q, None)
    return rows


def sprite(r, im, x0, y0, tones, fy, rows=None, foot=None, cut=None):
    """A drawing on the furniture's layer, its top left at (x0, y0): each
    pixel stands on floor row fy, or the row rows gives that pixel (what
    stood there before); foot a list of (x, y) of ground it covers; cut a
    function (x, y) of the drawing's own pixels to leave out."""
    r.keep(tones)
    rows = rows or {}
    bb = im.getbbox()
    for (x, y), c in to_tones(im, tones).items():
        if cut and cut(x, y):
            continue
        q = (x0 + x - bb[0], y0 + y - bb[1])
        r.fc[q], r.ffy[q] = c, rows.get(q, fy)
        r.near[q] = r.ffy[q]
    if foot:
        r.foot |= set(foot)


STAIRS_W = 12                                     # a staircase slot's width along its wall
STAIRS_RIGHT, STAIRS_LEFT = 222, 22               # its first column: far right (downstairs), far left (upstairs), each 39-50 px out from its back corner


def stairs_slot(r, x0, up=True, w=STAIRS_W):
    """A staircase as Mother 1 draws one (the user's reference, 982.png): a
    tall slot in a side wall from the ceiling to the floor line, black jambs,
    the steps at its foot. Which way is plain from two things at once:
      up   -- the steps climb into the wall, higher at each step back, lit
              treads striped cream and black; light falls in from the floor
              above, the slot's top a lit grey (I) over the dark (N);
      down -- the steps start low at the front and drop below the floor line
              going back, dim treads; the slot darkens to a black pit (K) at
              its foot.
    x0: its first column; the wall (left or right) follows from x0. In the
    room's layer, part of the wall, as the door is."""
    right = x0 > IR.BX1
    front = x0 + w - 1 if right else x0                     # the column nearest the room
    f0 = IR.foot_of(front)
    SINK = 10                                               # down: how far the notch drops under the floor line
    for i in range(w):
        x = x0 + i
        a = (w - 1 - i) if right else i                         # columns back from the slot's front edge
        f = IR.foot_of(x)
        k = a // 3                                              # the step: four, 3 columns each
        if up:
            # each tread flat across its step, 7 px higher at each step back
            tread = f0 - 4 - 7 * k
            for y in range(0, f + 1):
                if i in (0, w - 1) or y == f:
                    c = 'K'                                     # the jambs, the foot
                elif y < tread - 1:
                    c = 'I' if y < f * 2 // 5 else 'N'          # light from upstairs over the dark
                elif y == tread - 1:
                    c = 'K'                                     # the step's nosing
                elif y == tread:
                    c = 'm'                                     # the tread, lit
                elif a % 3 == 0:
                    c = 'K'                                     # the riser
                else:
                    c = 'K' if (x + y) % 3 == 0 else 'm'        # striped as Mother's
                r.put(x, y, c, f)
            continue
        # down: the slot dark to the floor, and on through it -- a notch at the
        # wall's foot where the steps go under the floor line: the first tread
        # level with the floor, each after it 3 px lower and darker, then black
        tread = f + 3 * k if k else f
        for y in range(0, f + SINK + 1):
            if i in (0, w - 1) or y == f + SINK:
                c = 'K'                                         # the jambs, the notch's edge
            elif y < tread - 1:
                c = 'N' if y < f - 6 else 'K'                   # the slot, black near the floor
            elif y == tread - 1:
                c = 'K'                                         # the step's nosing
            elif y == tread:
                c = ('m', 'I', 'N', 'K')[k]                     # lit, dim, dark, gone
            elif a % 3 == 0:
                c = 'K'                                         # the riser
            elif k == 0:
                c = 'K' if (x + y) % 3 == 0 else 'm'
            else:
                c = 'K' if (x + y) % 2 == 0 or k > 1 else 'N'
            r.put(x, y, c, f if y <= f else y)                  # the notch lies on the floor: its own row


STAIRS_PAD = 8                                    # the sprite's margin round the slot, room to widen it


def stairs_sprite_origin(x0, w=STAIRS_W):
    return x0 - STAIRS_PAD, 0


def stairs_from_sprite(r, path, x0, w=STAIRS_W):
    """A staircase drawn by hand (the user's, in Aseprite): the PNG saved by
    save_stairs_sprite, its top left at stairs_sprite_origin(x0). Transparent
    leaves the wall; every other pixel keeps the user's own colour (on the
    game palette), on the furniture's layer -- four colours a tile there, all
    the user's -- standing on its wall's floor row (or below the wall's foot,
    the notch, on its own), so behind anyone before it. Returns the slot's
    columns (first, width) as drawn, for its trigger."""
    im = Image.open(path).convert('RGBA')
    ox, oy = stairs_sprite_origin(x0, w)
    letter = {v: k for k, v in r.tones.items()}
    def name(h):
        if h not in letter:
            k = next(l for l in LETTERS if l not in r.tones and l not in IR.BASE)
            r.tones[k] = h
            letter[h] = k
        return letter[h]
    p = im.load()
    for y in range(im.height):
        for x in range(im.width):
            c = p[x, y]
            if c[3] < 128:
                continue
            h = snap('%02x%02x%02x' % c[:3])
            k = 'K' if h == '000000' else name(h)
            X, Y = ox + x, oy + y
            f = IR.foot_of(X)
            q = (X, Y)
            r.fc[q], r.ffy[q] = k, (f if Y <= f else Y)
            r.near[q] = r.ffy[q]
    bb = im.getbbox()
    return ox + bb[0], bb[2] - bb[0]


def stairs_cols(name, x0, w=STAIRS_W):
    """The slot's columns (first, width) as the user drew it in
    art/interiors_nes/<name>.png, placed for a slot at x0."""
    im = Image.open(os.path.join(ROOT, 'art', 'interiors_nes', name + '.png')).convert('RGBA')
    bb = im.getbbox()
    ox, _ = stairs_sprite_origin(x0, w)
    return ox + bb[0], bb[2] - bb[0]


def save_stairs_sprite(path, x0, up, pal, w=STAIRS_W):
    """The coded staircase written out as a PNG for hand editing."""
    r = NesRoom()
    stairs_slot(r, x0, up=up, w=w)
    ox, oy = stairs_sprite_origin(x0, w)
    W = w + 2 * STAIRS_PAD
    H = max(y for _, y in r.c) + 1 + STAIRS_PAD
    im = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    for (x, y), k in r.c.items():
        im.putpixel((x - ox, y - oy), rgb(pal[k]) + (255,))
    im.save(path)


def stairs_trigger(to, x0, arrive_x0, w=STAIRS_W, arrive_w=STAIRS_W):
    """STAIRS entry for a slot at x0: the feet before it, against its wall,
    and where they arrive in room `to` -- out from that room's slot at
    arrive_x0, a step clear of it."""
    def box(x0):
        x1 = x0 + w - 1
        if x0 > IR.BX1:                                         # the right wall: the floor runs down to the right
            return x0 - 4, IR.foot_of(x0), x1, IR.foot_of(x1) + 3
        return x0, IR.foot_of(x1), x1 + 4, IR.foot_of(x0) + 3
    def arrive(x0):
        mid = x0 + (arrive_w - 1) / 2
        out = -14 if x0 > IR.BX1 else 14                        # out from the wall, at 45 degrees
        return mid + out, IR.foot_of(mid) + 14
    return (to,) + box(x0) + arrive(arrive_x0)


LETTERS = '0123456789ABDEGHJLMOQSVXY!@$%&*+=?'       # the rich sprites' own; designs name theirs in lower case and K F P T U N I W Z R C


def sprite_rich(r, im, x0, y0, fy, rows=None, foot=None, cut=None, keep_black=True, most=4, choices=None, room=False):
    """sprite(), but each 16x16 tile of the screen it falls on picks its own
    two colours (and the black) from the drawing -- the pair, from the game
    palette, that loses the least -- so a piece keeps its shading where a
    tone set for the whole piece would flatten it."""
    rows = rows or {}
    bb = im.getbbox()
    p = im.load()
    def pal_of(c):
        return min(PALETTE, key=lambda q: sum((a - b) ** 2 for a, b in zip(q, c)))
    dist = lambda a, b: sum((u - v) ** 2 for u, v in zip(a, b))
    lum = lambda c: 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]
    tiles = {}
    for y in range(bb[1], bb[3]):
        for x in range(bb[0], bb[2]):
            q = p[x, y]
            if q[3] < 128 or (cut and cut(x, y)):
                continue
            fx, fyy = x0 + x - bb[0], y0 + y - bb[1]
            t = ((fx + IR.OX) // 16, (fyy + IR.OY) // 16)
            tiles.setdefault(t, []).append((fx, fyy, q[:3]))
    letter = {v: k for k, v in r.tones.items()}
    def name(c):
        h = '%02x%02x%02x' % c
        if h not in letter:
            k = next(l for l in LETTERS if l not in r.tones and l not in IR.BASE)
            r.tones[k] = h
            letter[h] = k
        return letter[h]
    pick = [rgb(h) for h in choices] if choices else None
    for t, px in tiles.items():
        ink = [c for _, _, c in px if not (keep_black and lum(c) < 40)]
        from collections import Counter
        if pick:
            # one mapping for the whole piece, so its tiles agree; a tile with
            # too many merges its rarest into the nearest it keeps
            near = {c: min(pick, key=lambda b: dist(c, b)) for c in set(ink)}
            count = Counter(near[c] for c in ink)
            keep = [c for c, _ in count.most_common()]
            while len(keep) > most - 1:
                gone = keep.pop()
                for c in near:
                    if near[c] == gone:
                        near[c] = min(keep, key=lambda b: dist(gone, b))
            best = None
        else:
            from itertools import combinations_with_replacement
            cand = [c for c, _ in Counter(pal_of(c) for c in ink).most_common(8)]
            best, err = (), None
            for pair in combinations_with_replacement(cand, most - 1):
                e = sum(min(dist(c, b) for b in pair) for c in ink)
                if err is None or e < err:
                    best, err = pair, e
        for fx, fyy, c in px:
            if keep_black and lum(c) < 40 or (not pick and not best):
                k = 'K'
            else:
                k = name(near[c] if pick else min(best, key=lambda b: dist(c, b)))
            q = (fx, fyy)
            if room:                                 # into the room's layer: shelves built into a wall
                r.put(fx, fyy, k, rows.get(q, fy))
                continue
            r.fc[q], r.ffy[q] = k, rows.get(q, fy)
            r.near[q] = r.ffy[q]
    if foot:
        r.foot |= set(foot)


def colours_of(im, n=5, drop_dark=True):
    """The n colours a drawing uses most, on the game palette: a piece's own
    set for sprite_rich(choices=...)."""
    from collections import Counter
    lum = lambda c: 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]
    cnt = Counter(snap('%02x%02x%02x' % q[:3]) for q in im.getdata()
                  if q[3] >= 128 and not (drop_dark and lum(q[:3]) < 40))
    return [h for h, _ in cnt.most_common(n)]


def piece(r, draw, im, choices=None, n=5):
    """An old box drawn for its place, its feet and its floor rows -- so the
    feet meet it exactly as before -- then PixelLab's drawing of it put where
    it stood, every tile from the piece's own colours."""
    before = set(r.fc)
    draw()
    mine = [q for q in r.fc if q not in before]
    box = (min(x for x, _ in mine), min(y for _, y in mine), max(x for x, _ in mine), max(y for _, y in mine))
    rows = clear_furniture(r, box)
    sprite_rich(r, im, box[0], box[1], box[3], rows=rows, choices=choices or colours_of(im, n))
    return box


def fit_tiles(r, pal):
    """Where pieces laid one over another leave a tile with more colours than
    its layer may have (4 the room's, IR.FURNITURE_TONES the furniture's),
    its rarest colour goes to the nearest it keeps; black always stays."""
    from collections import Counter
    for cells, most in ((r.c, 4), (r.fc, IR.FURNITURE_TONES)):
        tiles = {}
        for (x, y), k in cells.items():
            tiles.setdefault(((x + IR.OX) // 16, (y + IR.OY) // 16), []).append((x, y))
        for qs in tiles.values():
            while True:
                cnt = Counter(cells[q] for q in qs)
                if len(cnt) <= most:
                    break
                gone = min((k for k in cnt if k != 'K'), key=lambda k: cnt[k])
                to = min((k for k in cnt if k not in (gone, 'K')),
                         key=lambda k: sum((a - b) ** 2 for a, b in zip(rgb(pal[k]), rgb(pal[gone]))))
                for q in qs:
                    if cells[q] == gone:
                        cells[q] = to


def finish(r, name, pal):
    pal = dict(pal, **r.tones)
    fit_tiles(r, dict(IR.BASE, **pal))
    return IR.finish(r, name, {k: snap(v) for k, v in dict(IR.BASE, **pal).items()})


# ---- the export the game reads ------------------------------------------

def export(n, design, out=os.path.join(ROOT, 'assets', 'interiors')):
    os.makedirs(out, exist_ok=True)
    pal, W, H = design['pal'], IR.W, IR.H
    img = Image.new('RGBA', (2 * W, H), (0, 0, 0, 0))
    p = img.load()
    for i, key in enumerate(design['order']):
        for y, row in enumerate(design['views'][key]):
            for x, c in enumerate(row):
                if c != '.':
                    p[i * W + x, y] = rgb(pal[c]) + (255,)
    img.save(os.path.join(out, 'room_%d.png' % n))
    d = design['depth']
    dep = Image.new('RGB', (W, H), (255, 255, 0))
    q = dep.load()
    for y in range(H):
        for x in range(W):
            drops, bits = [], 0
            for i in range(2):
                fy = d['footy'][y][i * W + x]
                drops.append(255 if fy < 0 or not p[i * W + x, y][3] else min(254, max(0, fy - y)))
                if d['foot'][y][i * W + x] == '#':
                    bits |= 1 << i
            q[x, y] = (drops[0], drops[1], bits)
    dep.save(os.path.join(out, 'room_%d_depth.png' % n))
    exits = {tuple(e) for e in design.get('exit', [])}
    coll = []
    for cy in range(H // 16):
        row = ''
        for cx in range(W // 16):
            cell = [(x, y) for y in range(cy * 16, cy * 16 + 16) for x in range(cx * 16, cx * 16 + 16)]
            ink = any(p[x, y][3] for x, y in cell)
            row += (' ' if not ink else 'E' if (cx, cy) in exits
                    else '.' if any(d['foot'][y][x] != '#' for x, y in cell) else '#')
        coll.append(row)
    open(os.path.join(out, 'room_%d.txt' % n), 'w').write('\n'.join(coll) + '\n')
    return img


def export_anim(n, designs, png, txt):
    """A room with something on its wall that moves (a fire): the region where
    its frames differ, every frame side by side, which layer and where. The
    game shows them on the world's ambient beat (core.h: AMBIENT_FRAMES of
    AMBIENT_FRAME_MS each), over that layer. Only one layer may move, and
    what moves must stand behind everyone (at the back wall)."""
    W, H = IR.W, IR.H
    def layer(d, i):
        pal, rows = d['pal'], d['views'][d['order'][i]]
        return [[None if c == '.' else rgb(pal[c]) for c in row[:W]] for row in rows]
    lays = [[layer(d, i) for i in range(2)] for d in designs]
    moving = [i for i in range(2) if any(l[i] != lays[0][i] for l in lays)]
    assert len(moving) == 1, 'frames must differ in exactly one layer'
    li = moving[0]
    lay = [l[li] for l in lays]
    diff = [(x, y) for y in range(H) for x in range(W) if any(l[y][x] != lay[0][y][x] for l in lay)]
    x0, y0 = min(x for x, _ in diff), min(y for _, y in diff)
    x1, y1 = max(x for x, _ in diff) + 1, max(y for _, y in diff) + 1
    w, h = x1 - x0, y1 - y0
    img = Image.new('RGBA', (w * len(lay), h), (0, 0, 0, 0))
    p = img.load()
    for i, l in enumerate(lay):
        for y in range(h):
            for x in range(w):
                c = l[y0 + y][x0 + x]
                if c:
                    p[i * w + x, y] = c + (255,)
    img.save(png)
    open(txt, 'w').write(' '.join(map(str, (li, x0, y0, w, h, len(lay)))) + chr(10))


if __name__ == '__main__':
    n, path = int(sys.argv[1]), sys.argv[2]
    spec = importlib.util.spec_from_file_location('design', path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    stairs = os.path.join(ROOT, 'assets', 'interiors', 'room_%d_stairs.txt' % n)
    if getattr(mod, 'STAIRS', None):
        # (to, wall, x0, x1, c): a door to room `to` in a left (L: x + y = c along it), right
        # (R: y - x = c) or back (B: y = c) wall over columns x0..x1, in the room's art
        # pixels -> screen pixels. src/interior.cpp takes the feet by it as by the front
        # door, and stands whoever comes in by it before its middle, as the front door does.
        sx = lambda v: 2 * (v + IR.OX)
        cs = {'L': lambda c: 2 * (c + IR.OX + IR.OY), 'R': lambda c: 2 * (c + IR.OY - IR.OX), 'B': lambda c: 2 * (c + IR.OY)}
        open(stairs, 'w').write(''.join('%d %s %g %g %g' % (t, k, sx(x0), sx(x1) + 1, cs[k](c)) + chr(10)
                                        for t, k, x0, x1, c in mod.STAIRS))
    elif os.path.exists(stairs):
        os.remove(stairs)
    slope = os.path.join(ROOT, 'assets', 'interiors', 'room_%d_slope.txt' % n)
    if getattr(mod, 'SLOPE', False):
        open(slope, 'w').write('45' + chr(10))        # a stairwell: sideways moves climb at 45 degrees
    elif os.path.exists(slope):
        os.remove(slope)
    frames = getattr(mod, 'FRAMES', 1)
    base = mod.design(frame=0) if frames > 1 else mod.design()
    export(n, base)
    anim_png = os.path.join(ROOT, 'assets', 'interiors', 'room_%d_anim.png' % n)
    anim_txt = anim_png[:-3] + 'txt'
    if frames > 1:
        export_anim(n, [base] + [mod.design(frame=f) for f in range(1, frames)], anim_png, anim_txt)
    else:
        for f in (anim_png, anim_txt):
            if os.path.exists(f):
                os.remove(f)
    print('room %d written' % n)
