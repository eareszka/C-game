"""Every barn in the world its own inside (the user, 2026-12-21): "every barn in the overworld
has a unique interior design whether that be placement of furniture/chest etc. but it must
follow rules so everything is still traversable by the player".

Each barn type (a..h, art/structures/props/plains/barn_design.py) keeps its shell -- its
paint, windows, doors and storeys (art/interiors_nes/barn_common.py) -- and gets VARIANTS
layouts: which of its pool's pieces stand inside, how many, where, and which room holds its
chest (every barn has one). A world lays about 41 barns of a type, each taking the next
variant (src/tilemap.cpp), so no two barns in a world are alike.

A layout is kept only if it follows the rules:
- every floor piece an oblique box (barn_common: the box, then PixelLab's edit of it);
- pieces never overlap, nor a wall piece's place; the chest is the game's own (chest_design.py);
- nothing stands before a door, the stairs' doors or the chest;
- the player's own feet (src/collision.h HB_*, src/interior.cpp's doors and arrivals) can
  walk from the way in to every other door and to the chest's front.
Otherwise it is laid again.

    python tools/barn_variants.py [TYPE ...]      # default: every type with a pool
writes assets/interiors/room_<id>* for every room of every variant, src/barn_rooms.inc
(each type's first room id, rooms a variant, variants), assets/interiors/barn_chest_open.png
and art/interiors_nes/barn_variants_<type>.png (every variant's rooms, for review).
"""
import os, random, sys
from collections import deque

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..')
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, 'art', 'interiors_nes'))
import interior_nes as N
import interior_room as IR
import barn_common as B
from interior_sizes import DOOR
from PIL import Image

OUT = os.path.join(ROOT, 'assets', 'interiors')
BASE_ID = 128                    # past the town and village rooms; to 1279 (src/interior.cpp MAX_NES_ROOMS)
VARIANTS = 48                    # a type's layouts: more than a world lays of it (about 41)
TYPE_ORDER = 'abcdefgh'          # the props' order, barn_a .. barn_h

# The shell measures the rooms below share; stairwell() changes them, so each room starts
# from these (reset()).
_SHELL = {k: getattr(IR, k) for k in ('part', 'foot_of', 'EDGE0', 'EDGE1', 'FRONT', 'BACK')}


def reset():
    for k, v in _SHELL.items():
        setattr(IR, k, v)


# ---- the pools: each type's rooms, and what may stand in each ----------------------------
# floor: (art, box drawing, where: 'back' against the back wall or 'any', most of it)
# wall:  (art, most)
A_GROUND = dict(windows=((80, 15), (160, 15)), n=(3, 5), nw=(1, 3),
                floor=[('ba_stall_o', B.stall, 'back', 2), ('ba_trough_o', B.trough, 'any', 1),
                       ('ba_bales_o', B.bales, 'any', 2), ('ba_hay_o', B.hay_heap, 'any', 1),
                       ('ba_crates_o', B.crates, 'any', 1)],
                wall=[('ba_fork', 1), ('ba_lantern', 2), ('ba_rope', 1)])
A_LOFT = dict(windows=((120, 15),), n=(2, 4), nw=(0, 2),
              floor=[('ba_bales_o', B.bales, 'any', 2), ('ba_hay_o', B.hay_heap, 'any', 2),
                     ('ba_crates_o', B.crates, 'any', 1)],
              wall=[('ba_rope', 1), ('ba_lantern', 1)])

# g, the tall red gambrel with a cupola and a hay hood: a wagon's barn, feed and grain
G_GROUND = dict(windows=((96, 15), (144, 15)), n=(3, 5), nw=(1, 3),
                floor=[('bg_wagon_o', B.wagon, 'any', 1), ('bg_sacks_o', B.sacks, 'any', 2),
                       ('bg_bin_o', B.grain_bin, 'any', 1), ('bg_barrels_o', B.barrels, 'any', 2),
                       ('ba_stall_o', B.stall, 'back', 1)],
                wall=[('bg_saddle', 1), ('bg_shoes', 1), ('ba_lantern', 1)])
G_LOFT = dict(windows=((120, 15),), n=(2, 4), nw=(0, 2),
              floor=[('bg_bales_tall_o', B.bales_tall, 'any', 1), ('ba_hay_o', B.hay_heap, 'any', 2),
                     ('bg_sacks_o', B.sacks, 'any', 1), ('bg_barrels_o', B.barrels, 'any', 1)],
              wall=[('ba_rope', 1), ('ba_lantern', 1)])

# h, the bank barn: a stable storey of stone (stone walls, flagstones, no windows, as its
# front has none) under a wooden loft with two windows
H_GROUND = dict(windows=(), stone=True, paint='h_stone', floor_tone='9797aa', n=(3, 5), nw=(1, 2),
                floor=[('bh_stall_o', B.stone_stall, 'back', 2), ('bh_milk_o', B.milk_cans, 'any', 2),
                       ('bh_manger_o', B.manger, 'any', 1), ('bh_bucket_o', B.bucket, 'any', 2)],
                wall=[('ba_fork', 1), ('ba_lantern', 2)])
H_LOFT = dict(windows=((80, 15), (160, 15)), n=(2, 4), nw=(0, 2),
              floor=[('ba_bales_o', B.bales, 'any', 2), ('ba_hay_o', B.hay_heap, 'any', 1),
                     ('bg_barrels_o', B.barrels, 'any', 1), ('bh_bucket_o', B.bucket, 'any', 1)],
              wall=[('ba_rope', 1), ('ba_lantern', 1)])

# c, weathered bare wood, no trim: a workshop barn, two rooms on one floor -- the main room
# and a back room through a door in its right wall
C_MAIN = dict(windows=((80, 15), (160, 15)), n=(3, 5), nw=(1, 3),
              floor=[('bc_bench_o', B.workbench, 'any', 1), ('bc_sawhorse_o', B.sawhorse, 'any', 2),
                     ('bc_barrow_o', B.wheelbarrow, 'any', 1), ('bc_lumber_o', B.lumber, 'any', 1),
                     ('ba_bales_o', B.bales, 'any', 1)],
              wall=[('ba_fork', 1), ('ba_lantern', 2), ('ba_rope', 1)])
C_BACK = dict(windows=((120, 15),), n=(2, 4), nw=(0, 2),
              floor=[('bc_firewood_o', B.firewood, 'any', 2), ('bc_lumber_o', B.lumber, 'any', 1),
                     ('bc_sawhorse_o', B.sawhorse, 'any', 1), ('bg_barrels_o', B.barrels, 'any', 1)],
              wall=[('ba_lantern', 1), ('ba_rope', 1)])

# e, long and low, red upright boards, a lean-to on its east side: the main barn of stalls and
# feed, and the lean-to's shed of pots and cans through the door in its right wall
E_MAIN = dict(windows=((80, 15), (160, 15)), n=(3, 5), nw=(1, 3),
              floor=[('be_trough_o', B.long_trough, 'any', 1), ('ba_stall_o', B.stall, 'back', 2),
                     ('be_sacks_o', B.sack_pile, 'any', 1), ('ba_bales_o', B.bales, 'any', 1),
                     ('ba_hay_o', B.hay_heap, 'any', 1)],
              wall=[('ba_fork', 1), ('ba_lantern', 2)])
E_SHED = dict(windows=((120, 15),), n=(2, 4), nw=(0, 2),
              floor=[('be_shelves_o', B.potting_shelves, 'back', 2), ('be_cans_o', B.watering_cans, 'any', 1),
                     ('bc_barrow_o', B.wheelbarrow, 'any', 1), ('bg_sacks_o', B.sacks, 'any', 1)],
              wall=[('ba_lantern', 1), ('ba_rope', 1)])

# the one-room barns (the user, 2026-12-21): b white dairy barn, d green grain barn by its silo,
# f yellow thatched orchard barn
B_ROOM = dict(windows=((80, 15), (160, 15)), n=(4, 6), nw=(1, 3),
              floor=[('bb_churn_o', B.churn, 'any', 2), ('bh_milk_o', B.milk_cans, 'any', 2),
                     ('ba_stall_o', B.stall, 'back', 2), ('ba_bales_o', B.bales, 'any', 1),
                     ('bh_bucket_o', B.bucket, 'any', 1), ('ba_hay_o', B.hay_heap, 'any', 1)],
              wall=[('ba_fork', 1), ('ba_lantern', 2), ('ba_rope', 1)])
D_ROOM = dict(windows=((80, 15), (160, 15)), n=(4, 6), nw=(1, 3),
              floor=[('bd_scale_o', B.grain_scale, 'any', 1), ('bg_sacks_o', B.sacks, 'any', 2),
                     ('bg_bin_o', B.grain_bin, 'any', 1), ('bg_barrels_o', B.barrels, 'any', 2),
                     ('be_sacks_o', B.sack_pile, 'any', 1), ('bc_barrow_o', B.wheelbarrow, 'any', 1)],
              wall=[('ba_fork', 1), ('ba_lantern', 2), ('bg_shoes', 1)])
F_ROOM = dict(windows=((80, 15), (160, 15)), n=(4, 6), nw=(1, 3),
              floor=[('bf_press_o', B.cider_press, 'any', 1), ('bf_apples_o', B.apple_crates, 'any', 2),
                     ('bg_barrels_o', B.barrels, 'any', 2), ('ba_crates_o', B.crates, 'any', 1),
                     ('ba_bales_o', B.bales, 'any', 1)],
              wall=[('bf_broom', 1), ('ba_lantern', 2), ('ba_rope', 1)])

TYPES = {
    # two storeys: the ground room, its stairwell, the loft (the user, 2026-12-21)
    'a': dict(paint='a', layout='storeys', rooms=(A_GROUND, None, A_LOFT)),
    'g': dict(paint='g', layout='storeys', rooms=(G_GROUND, None, G_LOFT)),
    'h': dict(paint='h', layout='storeys', rooms=(H_GROUND, None, H_LOFT)),
    # two rooms on one floor
    'c': dict(paint='c', layout='pair', rooms=(C_MAIN, C_BACK)),
    'e': dict(paint='e', layout='pair', rooms=(E_MAIN, E_SHED)),
    # one room
    'b': dict(paint='b', layout='single', rooms=(B_ROOM,)),
    'd': dict(paint='d', layout='single', rooms=(D_ROOM,)),
    'f': dict(paint='f', layout='single', rooms=(F_ROOM,)),
}


# ---- the engine's doors, in screen pixels (src/interior.cpp) ------------------------------
DOOR_REACH = 24
FRONT_DOOR = (2 * (32 + 34), 2 * (32 + 44), 2 * (32 + 49 + 63 + 72))    # DOOR_X0, X1, DOOR_WALL


def warp_screen(entry):
    """A STAIRS entry (to, wall, x0, x1, c) in art pixels -> screen, as interior_nes's main."""
    t, k, x0, x1, c = entry
    sx = lambda v: 2 * (v + IR.OX)
    cs = {'L': 2 * (c + IR.OX + IR.OY), 'R': 2 * (c + IR.OY - IR.OX), 'B': 2 * (c + IR.OY)}[k]
    return t, k, sx(x0), sx(x1) + 1, cs


def arrival(kind, x0, x1, c):
    """warp_before(): where the feet stand coming in by a door, in screen pixels."""
    m, d = (x0 + x1) * 0.5, DOOR_REACH + 1
    if kind == 'L':
        return m + d, c - m
    if kind == 'R':
        return m - d, c + m
    return m, c + d


def front_arrival():
    x0, x1, wall = FRONT_DOOR
    return arrival('L', x0, x1, wall)


def to_art(p):
    """Screen pixels -> the room's art pixels (the frame without its offset)."""
    return p[0] / 2 - IR.OX, p[1] / 2 - IR.OY


# ---- laying a room -----------------------------------------------------------------------

def drawn(draw, x0, fy):
    """What a box drawing covers at (x0, fy): its pixels and its footprint."""
    t = N.NesRoom()
    draw(t, x0, fy)
    return set(t.fc), set(t.foot)


def bbox(pts, pad=0):
    xs = [x for x, _ in pts]; ys = [y for _, y in pts]
    return (min(xs) - pad, min(ys) - pad, max(xs) + pad, max(ys) + pad)


def meets(a, b):
    return not (a[2] < b[0] or b[2] < a[0] or a[3] < b[1] or b[3] < a[1])


def lay_room(spec, rng, doors, chest_here):
    """Choose the room's pieces and their places. doors: the art points before each way in
    or out (kept clear). -> (floor [(art, draw, x0, fy)], wall [(art, x, y)], chest (x0, fy)
    or None), or None if it found no room."""
    taken = []                                         # bboxes, padded
    floor, wall, chest_at = [], [], None
    def free_spot(draw, where):
        for _ in range(80):
            if where == 'back':
                dep = 100 - min(y for _, y in drawn(draw, 0, 100)[1])   # its depth: footprint rows behind fy
                fy = IR.BACK + dep + 1
                x0 = rng.randint(IR.BX0 + 1, IR.BX1 - 40)
            else:
                x0, fy = rng.randint(IR.EDGE0 + 4, IR.EDGE1 - 30), rng.randint(IR.BACK + 10, IR.FRONT - 2)
            px, foot = drawn(draw, x0, fy)
            if not px or not all(IR.part(x, y) == 'floor' for x, y in foot):
                continue
            b = bbox(px)
            if b[0] < IR.EDGE0 or b[2] > IR.EDGE1 or b[1] < 0 or b[3] > IR.FRONT:
                continue
            if any(meets(bbox(px, 3), t) for t in taken):
                continue
            if any(min(abs(x - dx) + abs(y - dy) for x, y in foot) < 22 for dx, dy in doors):
                continue                               # nothing before a door
            taken.append(bbox(px, 3))
            return x0, fy
        return None
    if chest_here:                                     # the chest first: it must find a place
        chest_at = free_spot(B.chest, 'any')
        if chest_at is None:
            return None
        cx, cfy = chest_at
        taken.append((cx - 4, cfy, cx + 24, cfy + 22))  # and its front stays open to stand at
    want = rng.randint(*spec['n'])
    used = {}
    pool = spec['floor']
    for _ in range(want * 4):
        if len(floor) >= want:
            break
        art, draw, where, most = rng.choice(pool)
        if used.get(art, 0) >= most:
            continue
        spot = free_spot(draw, where)
        if spot:
            floor.append((art, draw) + spot)
            used[art] = used.get(art, 0) + 1
    if not floor:
        return None
    # the wall's pieces: on the back wall under the beam (y 38 down to the wall's foot), or
    # over it between the windows -- clear of the windows, the floor pieces and each other
    wins = [(x - 2, y - 2, x + IR.WINDOW[0] + 1, y + IR.WINDOW[1] + 1) for x, y in spec['windows']]
    nw, wused = rng.randint(*spec['nw']), {}
    for _ in range(nw * 6):
        if len(wall) >= nw:
            break
        art, most = rng.choice(spec['wall'])
        if wused.get(art, 0) >= most:
            continue
        im = N.art(art)
        b0 = im.getbbox()
        w, h = b0[2] - b0[0], b0[3] - b0[1]
        x = rng.randint(IR.BX0 + 2, IR.BX1 - 2 - w)
        y = rng.choice([rng.randint(38, max(38, IR.BACK - 4 - h)), rng.randint(4, max(4, 30 - h))])
        if y + h > IR.BACK - 3 or (y < 34 and y + h > 30):
            continue                                   # not over the floor line, nor across the beam
        box = (x, y, x + w - 1, y + h - 1)
        if any(meets(box, t) for t in taken + wins):
            continue
        taken.append((x - 2, y - 2, x + w + 1, y + h + 1))
        wall.append((art, x, y))
        wused[art] = wused.get(art, 0) + 1
    return floor, wall, chest_at


def build_room(paint, spec, stairs, layout, front_door, name):
    """The room's design from its layout (lay_room's)."""
    reset()
    r = B.barn_room(windows=spec['windows'], door=front_door, stone=spec.get('stone', False))
    if spec.get('floor_tone'):                         # the floor in another tone (h's flagstones)
        B.floor_retone(r, 'e')
    for t, k, x0, x1, c in stairs:
        B.side_door(r, x0)
    floor, wall, chest_at = layout
    for art, draw, x0, fy in floor:
        B.on_floor(r, art, draw, x0, fy)
    if chest_at:
        B.chest(r, *chest_at)
    for art, x, y in wall:
        B.on_wall(r, N.art(art), x, y, None)
    d = B.barn_finish(r, name, spec.get('paint', paint), {'e': spec['floor_tone']} if spec.get('floor_tone') else None)
    if not front_door:
        d['exit'] = []
    return d


def write_room(n, design, stairs, slope=False):
    """As tools/interior_nes.py's main: the room's files."""
    path = os.path.join(OUT, 'room_%d_stairs.txt' % n)
    if stairs:
        open(path, 'w').write(''.join('%d %s %g %g %g\n' % warp_screen(s) for s in stairs))
    elif os.path.exists(path):
        os.remove(path)
    path = os.path.join(OUT, 'room_%d_slope.txt' % n)
    if slope:
        open(path, 'w').write('45\n')
    elif os.path.exists(path):
        os.remove(path)
    N.export(n, design)


# ---- the feet's check: every way in, out and the chest reachable --------------------------
HB = (6, 6)                       # half the feet box, screen pixels (collision.h: 8..20 x 28..40)


def walkable(n):
    """The room as the engine reads it: per art pixel of the frame, whether it is solid."""
    coll = open(os.path.join(OUT, 'room_%d.txt' % n)).read().split('\n')
    dep = Image.open(os.path.join(OUT, 'room_%d_depth.png' % n)).convert('RGB').load()
    W, H = IR.W, IR.H
    solid = [[True] * W for _ in range(H)]
    for y in range(H):
        row = coll[y // 16] if y // 16 < len(coll) else ''
        for x in range(W):
            c = row[x // 16] if x // 16 < len(row) else ' '
            solid[y][x] = c not in '#.E' or dep[x, y][2] != 0
    return solid


def fits(solid, ax, ay):
    """The feet centred at art pixel (ax, ay): their box clear (can_occupy, sampled as it)."""
    for y in range(ay - 3, ay + 4):
        for x in range(ax - 3, ax + 4):
            if not (0 <= x < IR.W and 0 <= y < IR.H) or solid[y][x]:
                return False
    return True


def reach(solid, start):
    seen, q = {start}, deque([start])
    while q:
        x, y = q.popleft()
        for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if (nx, ny) not in seen and fits(solid, nx, ny):
                seen.add((nx, ny))
                q.append((nx, ny))
    return seen


def near_fit(solid, p, r=2):
    """The nearest fitting art point to screen point p within r art pixels, or None."""
    ax, ay = int(round(p[0] / 2)), int(round(p[1] / 2))
    best = None
    for dy in range(-r, r + 1):
        for dx in range(-r, r + 1):
            if fits(solid, ax + dx, ay + dy) and (best is None or abs(dx) + abs(dy) < best[0]):
                best = (abs(dx) + abs(dy), (ax + dx, ay + dy))
    return best and best[1]


def traversable(n, points, chest_front):
    """Every arrival point fits and all are joined; the chest's front is reached."""
    solid = walkable(n)
    starts = [near_fit(solid, p) for p in points]
    if any(s is None for s in starts):
        return False
    seen = reach(solid, starts[0])
    if any(s not in seen for s in starts[1:]):
        return False
    if chest_front:
        cx, cy = chest_front[0] / 2, chest_front[1] / 2
        if not any((x - cx) ** 2 + (y - cy) ** 2 <= 12 ** 2 for x, y in seen):
            return False
    return True


# ---- a type's variants -------------------------------------------------------------------

def chest_front(chest_at):
    """The point before the chest's front, screen pixels (where its prompt is asked from)."""
    x0, fy = chest_at
    return 2 * (x0 + 8 + IR.OX), 2 * (fy + 6 + IR.OY)


def chest_record(n, chest_at):
    """room_<n>_chest.txt: where the open chest's cell goes (screen pixels), the floor row
    its front stands on, and the point its prompt is asked from."""
    ox, oy = B.chest_origin(*chest_at)
    f = chest_front(chest_at)
    open(os.path.join(OUT, 'room_%d_chest.txt' % n), 'w').write(
        '%d %d %d %d %d %d %d\n' % (2 * (ox + IR.OX), 2 * (oy + IR.OY), 32, 32,
                                    2 * (chest_at[1] + IR.OY), f[0], f[1]))


def no_chest(n):
    path = os.path.join(OUT, 'room_%d_chest.txt' % n)
    if os.path.exists(path):
        os.remove(path)


def open_chest_png():
    """assets/interiors/barn_chest_open.png: the game's chest open (chest_design.py's right cell)."""
    B.chest_cell(open_=True).save(os.path.join(OUT, 'barn_chest_open.png'))


def rooms_per(spec):
    return len(spec['rooms'])


def variant_rooms(spec, ids):
    """The variant's furnished rooms: (index, id, its spec, its doors to other rooms, whether
    the front door is in it). storeys: ground and loft, a stairwell between (built apart);
    pair: two rooms on one floor, the main room's right-wall door straight into the back
    room's left wall (the user, 2026-12-21: c and e); single: one room."""
    across = N.mirror_x(34, DOOR[0])                   # a right-wall door straight across from the front door
    if spec['layout'] == 'storeys':
        g, s, l = ids
        return [(0, g, spec['rooms'][0], [N.wall_warp(s, across)], True),
                (2, l, spec['rooms'][2], [N.wall_warp(s, 34)], False)]
    if spec['layout'] == 'pair':
        m, k = ids
        return [(0, m, spec['rooms'][0], [N.wall_warp(k, across)], True),
                (1, k, spec['rooms'][1], [N.wall_warp(m, 34)], False)]
    return [(0, ids[0], spec['rooms'][0], [], True)]


def make_type(t, base):
    spec = TYPES[t]
    per = rooms_per(spec)
    seen_layouts = set()
    previews = []
    for v in range(VARIANTS):
        rng = random.Random(ord(t) * 1000003 + v * 7919)
        ids = [base + v * per + i for i in range(per)]
        for attempt in range(200):
            reset()
            rooms = variant_rooms(spec, ids)
            chest_room = rng.choice([i for i, *_ in rooms])
            laid = []
            for i, rid, rs, st, front in rooms:
                reset()
                doors = [to_art(arrival(*warp_screen(e)[1:])) for e in st]
                if front:
                    doors.append(to_art(front_arrival()))
                lay = lay_room(rs, rng, doors, chest_room == i)
                if lay is None:
                    break
                laid.append((i, rid, rs, st, front, lay))
            if len(laid) < len(rooms):
                continue
            key = tuple((i, tuple((a, x, f) for a, _, x, f in lay[0]), lay[2]) for i, _, _, _, _, lay in laid)
            if key in seen_layouts:
                continue
            good = True
            for i, rid, rs, st, front, lay in laid:
                d = build_room(spec['paint'], rs, st, lay, front, 'barn %s v%d room %d' % (t, v, i))
                write_room(rid, d, st)
                pts = [arrival(*warp_screen(e)[1:]) for e in st]
                if front:
                    pts.append(front_arrival())
                cf = chest_front(lay[2]) if lay[2] else None
                if not traversable(rid, pts, cf):
                    good = False
                    break
                if lay[2]:
                    chest_record(rid, lay[2])
                else:
                    no_chest(rid)
            if not good:
                continue
            if spec['layout'] == 'storeys':
                g, s, l = ids
                reset()
                sd = N.stairwell()
                d = N.finish(sd, 'stairwell barn %s v%d' % (t, v), dict(B.PAINT[spec['paint']]))
                d['exit'] = []
                write_room(s, d, N.well_triggers(g, l), slope=True)
                no_chest(s)
                reset()
            seen_layouts.add(key)
            previews.append(ids)
            break
        else:
            raise SystemExit('barn %s variant %d: no layout passed in 200 tries' % (t, v))
        print('barn %s variant %d: rooms %s' % (t, v, ids))
    sheet(t, previews)
    return per


def composite(n):
    im = Image.open(os.path.join(OUT, 'room_%d.png' % n)).convert('RGBA')
    bg = Image.new('RGBA', (IR.W, IR.H), (0, 0, 0, 255))
    bg.alpha_composite(im.crop((0, 0, IR.W, IR.H)))
    bg.alpha_composite(im.crop((IR.W, 0, 2 * IR.W, IR.H)))
    return bg.crop((IR.OX, IR.OY - 4, IR.OX + 256, IR.OY + IR.FRONT + 2))


def sheet(t, previews):
    """Every variant's rooms with furniture side by side, a row each: for review."""
    shown = [[ids[0], ids[-1]] if len(ids) == 3 else ids for ids in previews]   # a stairwell is the same in all
    cw, ch = 256, IR.FRONT + 6
    cols = 4
    per_row = max(len(s) for s in shown)
    W = cols * (per_row * cw + 12)
    H = -(-len(shown) // cols) * (ch + 12)
    out = Image.new('RGBA', (W, H), (40, 40, 40, 255))
    for i, ids in enumerate(shown):
        x0 = (i % cols) * (per_row * cw + 12)
        y0 = (i // cols) * (ch + 12)
        for j, n in enumerate(ids):
            out.paste(composite(n), (x0 + j * cw, y0))
    out.save(os.path.join(ROOT, 'art', 'interiors_nes', 'barn_variants_%s.png' % t))


def write_inc(table):
    lines = ['// Generated by tools/barn_variants.py -- do not edit.',
             '// Each barn type\'s rooms (barn_a .. barn_h): its first room id, how many rooms a',
             '// variant has (ground, stairwell, loft; or main and back room; or one), and how',
             '// many variants; 0 variants: none drawn yet. A variant v\'s rooms are',
             '// base + v * per .. base + v * per + per - 1, its way in the first.',
             'struct BarnRooms { int base, per, variants; };',
             'static const BarnRooms BARN_ROOMS[8] = {']
    for t in TYPE_ORDER:
        b, p, v = table.get(t, (0, 0, 0))
        lines.append('    { %d, %d, %d },   // barn_%s' % (b, p, v, t))
    lines.append('};')
    open(os.path.join(ROOT, 'src', 'barn_rooms.inc'), 'w').write('\n'.join(lines) + '\n')


BLOCK = 3 * VARIANTS             # each type's own run of ids, whatever its rooms: a type added never moves another


def type_base(t):
    return BASE_ID + TYPE_ORDER.index(t) * BLOCK


if __name__ == '__main__':
    want = sys.argv[1:] or list(TYPES)
    table = {}
    for t in TYPE_ORDER:
        if t not in TYPES:
            continue
        per = rooms_per(TYPES[t])
        table[t] = (type_base(t), per, VARIANTS)
        if t in want:
            make_type(t, type_base(t))
    open_chest_png()
    write_inc(table)
    print('rooms %d..%d' % (BASE_ID, type_base(TYPE_ORDER[-1]) + BLOCK - 1))
