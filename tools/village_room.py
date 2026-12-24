"""The villages' rooms (art/interiors_nes/villages/<pool>_<n>_design.py): the town
rooms' oblique shell (tools/interior_room.py -- the back wall square on, the side
walls and the floor's boards running back at 45 degrees) sized to the house it is the
inside of, in that house's own outside material, and PixelLab's furniture in it.

Size. A house 4, 5 or 6 tiles wide outside has a back wall 80, 112 or 144 px across
inside; the side walls run back from its corners at 45 degrees to the floor's front
row as in the town rooms, so the floor is as deep in all three. The town rooms are the
middle size. Everything is shifted by whole tiles (16 px), so the four-colours-a-tile
rule falls on the same grid. The door stands in the left wall 38 px out from the back
corner, as the town rooms' does, and the doormat cells (IR.EXIT) move with it.

The walls. back(x, up) gives the back wall's tone `up` pixels above its foot (3 and
up; under that the foot's black line and the band in m, as every room). The side
walls are plain m, the outside's shade, a step darker than the back wall.

PixelLab, one piece at a time:
  furn()  a floor piece: a box in the oblique view (IR.Room.obox) for its place, its
          feet and its floor rows, then PixelLab's repaint of that box at its exact
          size (the edit route), put where it stood -- as piece() does in the town rooms;
  stand() something free-standing with no box shape (an easel, a cage on a stand):
          a PixelLab sprite standing on a floor row, its feet a parallelogram under it;
  wall()  a drawing on the back wall, behind everyone;
  flat()  a drawing lying on the floor, in the room's layer.
A piece PixelLab has not drawn yet is written to the queue
(art/interiors_nes/villages/queue.json; a furn's box as a PNG beside it) and the room
is built without it -- the coded box stays for a furn -- so a design runs before and
after. `python tools/village_pixellab.py` draws the queue.
"""
import glob, json, os
from PIL import Image
from interior_nes import *          # noqa: F401,F403
import interior_nes as NES
import interior_room as IR
from village_pieces import *       # noqa: F401,F403  the pieces, drawn with their parts

VIL = os.path.join(ROOT, 'art', 'interiors_nes', 'villages')
QUEUE = os.path.join(VIL, 'queue.json')
GEOM = {4: (88, 167), 5: (72, 183), 6: (56, 199)}     # the back wall's corners by the house's width
DOOR_OUT = 38                                          # the door's first column, out from the back corner

EDIT_STYLE = ('Repaint this exact drawing as NES 8-bit furniture in the style of Mother 1 (EarthBound '
              'Beginnings): keep the exact same shape, outline, parts and the 45 degree oblique top and right '
              'side, front face square on; flat colours, black outline, few colours, no gradients, no shading '
              'beyond one light and one dark tone: ')
HOLD = 0.8                      # a repaint must cover this share of its box, and its box of it (fit())
SPRITE_STYLE = 'NES 8-bit Mother game style, simple flat colors, black outline, no ground, no shadow, '


def setup(w):
    """The shell's measures for a house w tiles wide (IR's globals, read by its parts)."""
    bx0, bx1 = GEOM[w]
    IR.BX0, IR.BX1 = bx0, bx1
    IR.EDGE0, IR.EDGE1 = bx0 - (IR.FRONT - IR.BACK), bx1 + (IR.FRONT - IR.BACK)
    s = (bx0 - 72) // 16
    IR.EXIT = [(4 + s, 9), (5 + s, 9)]


def door_x():
    return IR.BX0 - DOOR_OUT


def shell(r, back):
    for y in range(IR.FRONT + 1):
        for x in range(IR.EDGE0, IR.EDGE1 + 1):
            p = IR.part(x, y)
            if p is None:
                continue
            if p == 'floor':
                r.put(x, y, IR.floor_tone(x, y), y)
                continue
            f = IR.foot_of(x)
            up = f - 1 - y
            if up == 0:
                c = 'K'
            elif up <= 2 or p != 'back':
                c = 'm'
            else:
                c = back(x, up)
            r.put(x, y, c, f)
    for y in range(IR.BACK):
        r.put(IR.BX0, y, 'K', IR.BACK)
        r.put(IR.BX1, y, 'K', IR.BACK)


def door(r):
    """The town rooms' front door (IR.door) at this room's place in the left wall."""
    x0 = door_x()
    IR.slant(r, range(x0, x0 + IR.DOOR[0]), IR.foot_of)


def room(w, back, windows):
    """The shell for a house w tiles wide, its back wall back(x, up), windows at the
    columns given (multiples of 16, so each fills a tile), the door."""
    setup(w)
    r = NES.NesRoom()
    shell(r, back)
    for x in windows:
        IR.window(r, x, 15)
    door(r)
    return r


# ---- the plains' (and the forest's) timber frame -----------------------------

def timber(post=16, beams=(30,), brace=None, wainscot=0, offset=0):
    """White plaster (W) between timbers (Z), as the grass set's cottages outside
    (house_shapes.timber_tone): posts 2 wide every `post` px from the back corner
    (+offset), beams 2 deep at the heights given, a plate under the ceiling; brace
    'up' or 'down' runs a 2 px timber corner to corner across every other bay under
    the first beam; wainscot: boards to that height, in the timber's tone with
    black seams."""
    def tone(x, up):
        u = x - IR.BX0 - offset
        if up >= IR.BACK - 3:
            return 'Z'                                         # the plate under the ceiling
        if wainscot and up < wainscot:
            return 'K' if up == wainscot - 1 or u % 8 == 0 else 'Z'
        if u % post < 2:
            return 'Z'
        if any(b <= up < b + 2 for b in beams):
            return 'Z'
        if brace and up < beams[0] and (u // post) % 2 == 0:
            lo = max(3, wainscot)
            t = (up - lo) / max(1, beams[0] - lo)               # how far up the bay, 0 to 1
            along = t if brace == 'up' else 1 - t
            if abs((u % post - 2) - along * (post - 3)) <= 1:
                return 'Z'
        return 'W'
    return tone


def clapboard(board=4, trim=2):
    """The meadow's houses (art/structures/villages/meadow_design.py): painted boards
    (W) laid `board` high, the shadow (Z) along each one's bottom row, as
    house_shapes.clapboard_tone; white trim (Y) up the back corners and along the
    ceiling."""
    def tone(x, up):
        if up >= IR.BACK - 3 or x - IR.BX0 < trim or IR.BX1 - x < trim:
            return 'Y'
        return 'Z' if up % board == board - 1 else 'W'
    return tone


# ---- PixelLab pieces ------------------------------------------------------------

def _queue():
    return json.load(open(QUEUE)) if os.path.exists(QUEUE) else {}


def _enqueue(name, spec):
    q = _queue()
    if q.get(name) != spec:
        q[name] = spec
        json.dump(q, open(QUEUE, 'w'), indent=1, sort_keys=True)


def have(name):
    return bool(glob.glob(os.path.join(NES.PIX, '*', name.replace('_', '-') + '.png')))


def _bbox(qs):
    return min(x for x, _ in qs), min(y for _, y in qs), max(x for x, _ in qs), max(y for _, y in qs)


def against_left(fy):
    """x0 for a box whose front row is fy, its left side flush with the left wall."""
    return IR.BX0 - (fy - IR.BACK) + 1


def against_right(w, dep, fy):
    """x0 for a box w wide and dep deep, front row fy, its right side flush with the right wall."""
    return IR.BX1 + (fy - dep - IR.BACK) - (w - 1) - dep - 1


def flicker(im, frame):
    """A fire's frames on the ambient beat (core.h): its warm tones -- red to yellow --
    passed round one step a frame, the shapes kept."""
    if not frame:
        return im
    p = im.load()
    warm = sorted({p[x, y][:3] for y in range(im.height) for x in range(im.width)
                   if p[x, y][3] >= 128 and p[x, y][0] > 180 and p[x, y][2] < 110},
                  key=lambda c: 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2])
    assert len(warm) >= 2, 'nothing warm to flicker'
    to = {c: warm[(i + frame) % len(warm)] for i, c in enumerate(warm)}
    out = im.copy()
    o = out.load()
    for y in range(im.height):
        for x in range(im.width):
            if o[x, y][3] >= 128 and o[x, y][:3] in to:
                o[x, y] = to[o[x, y][:3]] + (255,)
    return out


def furn(r, name, draw, prompt, pal, choices=None, n=4, frame=0, bob=False, over=False):
    """A floor piece: draw() lays its box (place, feet, floor rows); PixelLab's repaint
    of the box at its exact size goes where it stood. Until it is drawn, the box.
    The same name again reuses the drawing (a row of the same desk). frame: the
    piece is the room's moving thing, its fire flickering (flicker()); with bob,
    breathing (breathe()). over: the piece stands on another (a hen on its nesting
    boxes) -- every cell it draws is its own, even over the other's, and only
    those are replaced."""
    before = set(r.fc)
    if over:
        touched = set()
        class Track(dict):
            def __setitem__(self, k, v):
                touched.add(k)
                dict.__setitem__(self, k, v)
        r.fc = Track(r.fc)
        draw()
        r.fc = dict(r.fc)
        mine = sorted(touched)
    else:
        draw()
        mine = [q for q in r.fc if q not in before]
    box = _bbox(mine)
    # the edit route takes sides in multiples of 4: the box at the bottom left of a
    # canvas padded up to them, and the repaint put back by that canvas
    w, h = box[2] - box[0] + 1, box[3] - box[1] + 1
    W, H = max(16, -(-w // 4) * 4), max(16, -(-h // 4) * 4)          # and at least 16 x 16
    top = H - h
    tones = {k: NES.snap(v) for k, v in dict(IR.BASE, **pal, **r.tones).items()}
    if have(name):
        im = flicker(NES.art(name), frame) if frame and not bob else NES.art(name)
        cells = {(x - box[0], y - box[1] + top): NES.rgb(tones[r.fc[(x, y)]]) for (x, y) in mine}
        held, score = fit(im, cells, W, H)
        assert score >= HOLD, '%s: the repaint keeps %.2f of its box (%.2f needed): redraw it' % (name, score, HOLD)
        if over:
            rows = {q: r.ffy[q] for q in mine}
            for q in mine:
                del r.fc[q], r.ffy[q]
                r.near.pop(q, None)
        else:
            rows = NES.clear_furniture(r, box)
        up = 0
        if bob and frame % 2:
            held, up = breathe(held), 1                 # a hen's breath, every other beat
        bb = held.getbbox()
        NES.sprite_rich(r, held, box[0] + bb[0], box[1] - top + bb[1] - up, box[3], rows=rows,
                        choices=choices or NES.colours_of(NES.art(name), n))   # every frame the same tones
        return box
    im = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    for (x, y) in mine:
        im.putpixel((x - box[0], y - box[1] + top), NES.rgb(tones[r.fc[(x, y)]]) + (255,))
    os.makedirs(os.path.join(VIL, 'in'), exist_ok=True)
    path = os.path.join(VIL, 'in', name + '.png')
    im.save(path)
    _enqueue(name, {'kind': 'edit', 'input': os.path.relpath(path, ROOT).replace(os.sep, '/'),
                    'prompt': EDIT_STYLE + prompt})
    return box


def breathe(im, keep=3):
    """A drawing one pixel taller: its bottom `keep` rows where they were, the rest a
    row higher, the row between them doubled -- a breath, with no gap opening under it.
    Returned a row taller, to be placed a row higher."""
    bb = im.getbbox()
    cut = bb[3] - keep
    out = Image.new('RGBA', (im.width, im.height + 1), (0, 0, 0, 0))
    out.paste(im.crop((0, 0, im.width, cut + 1)), (0, 0))
    out.paste(im.crop((0, cut, im.width, im.height)), (0, cut + 1))
    return out


def fit(im, cells, W, H):
    """The repaint held to its box: moved by up to two pixels to where it best covers
    the box, then cut to the box's outline -- every pixel outside it dropped, every
    pixel of the box it left bare given the box's own tone -- so the piece keeps the
    oblique box it was drawn as to the pixel. Returns it and how well it fitted
    (the share of box and repaint that overlap, of either)."""
    a = im.load()
    best = None
    for dx in range(-2, 3):
        for dy in range(-2, 3):
            got = sum(1 for (x, y) in cells if 0 <= x - dx < im.width and 0 <= y - dy < im.height
                      and a[x - dx, y - dy][3] >= 128)
            if best is None or got > best[0]:
                best = (got, dx, dy)
    got, dx, dy = best
    drawn = sum(1 for p in im.getdata() if p[3] >= 128)
    score = got / max(len(cells), drawn)
    out = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    for (x, y), c in cells.items():
        sx, sy = x - dx, y - dy
        p = a[sx, sy] if 0 <= sx < im.width and 0 <= sy < im.height else (0, 0, 0, 0)
        out.putpixel((x, y), p if p[3] >= 128 else c + (255,))
    return out, score


def whole(im, share=0.2):
    """The drawing less what is not joined to it: every piece smaller than `share` of
    its largest -- PixelLab's loose specks, a bee, a puff -- goes."""
    p = im.load()
    ink = {(x, y) for y in range(im.height) for x in range(im.width) if p[x, y][3] >= 128}
    parts = []
    while ink:
        seen, todo = set(), [ink.pop()]
        while todo:
            q = todo.pop()
            seen.add(q)
            for d in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)):
                n = (q[0] + d[0], q[1] + d[1])
                if n in ink:
                    ink.discard(n)
                    todo.append(n)
        parts.append(seen)
    big = max(map(len, parts)) if parts else 0
    out = im.copy()
    o = out.load()
    for part in parts:
        if len(part) < share * big:
            for q in part:
                o[q] = (0, 0, 0, 0)
    for y in range(im.height):                                  # half-clear pixels: clear
        for x in range(im.width):
            if o[x, y][3] < 128:
                o[x, y] = (0, 0, 0, 0)
    return out


def _sprite(name, prompt, size, drop=()):
    """PixelLab's sprite, cleaned (whole()); drop: colours (hex) to take out of it,
    near enough, before -- a stray grey PixelLab left in."""
    if have(name):
        im = NES.art(name)
        if drop:
            im = im.copy()
            p = im.load()
            cs = [NES.rgb(h) for h in drop]
            for y in range(im.height):
                for x in range(im.width):
                    if any(sum(abs(a - b) for a, b in zip(p[x, y][:3], c)) < 24 for c in cs):
                        p[x, y] = (0, 0, 0, 0)
        return whole(im)
    _enqueue(name, {'kind': 'sprite', 'size': size, 'prompt': SPRITE_STYLE + prompt})
    return None


def _wh(im):
    bb = im.getbbox()
    return bb[2] - bb[0], bb[3] - bb[1]


def stand(r, name, prompt, size, x0, fy, dep, n=4, flip=False):
    """Free-standing, its bottom on floor row fy from column x0, its feet the
    parallelogram dep deep running back from its front, up and to the right."""
    im = _sprite(name, prompt, size)
    if im is None:
        return
    if flip:
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    w, h = _wh(im)
    foot = [(x0 + a + k, fy - k) for a in range(w) for k in range(dep + 1)]
    NES.sprite_rich(r, im, x0, fy - h + 1, fy, foot=foot, choices=NES.colours_of(im, n))


def wall(r, name, prompt, size, x0, bottom, n=4, flip=False, drop=()):
    """On the back wall, its bottom on row `bottom`, behind everyone."""
    im = _sprite(name, prompt, size, drop)
    if im is None:
        return
    if flip:
        im = im.transpose(Image.FLIP_LEFT_RIGHT)
    w, h = _wh(im)
    NES.sprite_rich(r, im, x0, bottom - h + 1, IR.BACK, choices=NES.colours_of(im, n))


def flat(r, name, prompt, size, x0, y0, n=3):
    """Lying on the floor, in the room's layer (walked over)."""
    im = _sprite(name, prompt, size)
    if im is None:
        return
    w, h = _wh(im)
    NES.sprite_rich(r, im, x0, y0, y0, choices=NES.colours_of(im, n), room=True,
                    rows={(x0 + i, y0 + j): y0 + j for i in range(w) for j in range(h)})


# ---- the way through ---------------------------------------------------------------

def unreached(r):
    """The share of the floor the feet cannot get to from the door: the floor less
    what the furniture stands on, walked by a 10x4 foot (the player's, near enough)."""
    floor = {(x, y) for (x, y) in r.c if IR.part(x, y) == 'floor'}
    free = floor - r.foot
    ok = lambda x, y: all((x + i, y + j) in free for i in range(-5, 5) for j in range(-2, 2))
    start = getattr(r, 'start', None) or (door_x() + 12, IR.foot_of(door_x() + 5) + 6)
    if not ok(*start):
        return 1.0
    seen, todo = {start}, [start]
    while todo:
        x, y = todo.pop()
        for dx, dy in ((2, 0), (-2, 0), (0, 2), (0, -2)):
            q = (x + dx, y + dy)
            if q not in seen and ok(*q):
                seen.add(q)
                todo.append(q)
    cells = {(x, y) for (x, y) in free if x % 2 == start[0] % 2 and y % 2 == start[1] % 2 and ok(x, y)}
    return 1 - len(cells & seen) / max(1, len(cells))


def done(r, name, pal):
    lost = unreached(r)
    assert lost < 0.03, '%s: %.0f%% of the floor cannot be walked to from the door' % (name, 100 * lost)
    if getattr(r, 'start', None):                        # a round room: everything stands on its floor
        out = [q for q in r.foot if IR.part(*q) != 'floor']
        assert not out, '%s: furniture off the floor at %s' % (name, sorted(out)[:4])
        out = [(x, f) for (x, y), f in r.ffy.items() if f > IR.BACK + 1 and IR.part(x, f) != 'floor']
        assert not out, '%s: a piece standing off the floor at %s' % (name, sorted(out)[:4])
    d = NES.finish(r, name, pal)
    d['exit'] = IR.EXIT
    return d


# ---- round rooms: the desert's domed houses --------------------------------------
#
# The sand villages' houses are round under domes (art/structures/villages/sand_design.py),
# so their rooms are round_room()'s cylinder (the Saturn Valley rule,
# [[small-symmetrical-rooms]]): its door in the middle of the back wall, a window either
# side. Each is sized to its house -- the floor oval wider and deeper for a bigger one.

ROUND_SIZE = {4: (44, 22), 5: (52, 26), 6: (60, 30)}     # the house's width: the oval's half width, half depth


def round_shell(w, wall, floor):
    """The round room for a house w tiles wide: its wall wall(x, up), its floor
    floor(x, y) on every floor pixel, a sandstone step down from the door, the doormat
    cells before the door (IR.EXIT)."""
    R, ry = ROUND_SIZE[w]
    NES.ROUND_R, NES.ROUND_RY, NES.ROUND_WALL = R, ry, 72
    r = NES.round_room(wall=wall, door='plank')
    for (x, y) in list(r.c):
        if IR.part(x, y) == 'floor':
            r.c[(x, y)] = floor(x, y)
    mid = NES.ROUND_MID
    r.obox(mid - 9, IR.BACK + 4, 18, 3, 2, 'Z', 'W', 'Z', room=True)        # the step down
    dr = (NES.ROUND_FYC - ry + 1 + IR.OY) // 16
    IR.EXIT = [(c, rr) for rr in (dr, dr + 1) for c in (9, 10)]
    r.start = (mid, IR.BACK + 9)
    return r


def back_row(x0, w, dep):
    """The front row for a box w wide and dep deep from column x0 whose back edge sits
    on a round room's back arc."""
    return max(NES.round_foot(x) for x in range(x0, x0 + w + dep + 1)) + dep + 1


def sunlight(r, x0, fy, w, dep, tone='h'):
    """A patch of sun on the floor from a window, a parallelogram running back at 45
    degrees, in the room's layer (walked over)."""
    for k in range(dep):
        for a in range(w):
            q = (x0 + a + k, fy - k)
            if IR.part(*q) == 'floor' and r.c.get(q) != 'K':
                r.c[q] = tone


def steam(r, x, y, frame, fy):
    """Steam rising from a spout at (x, y): white wisps that drift up and sway a
    pixel each beat (the room's moving thing, at the back wall)."""
    for i, (dx, dy) in enumerate(((0, 0), (1, -2), (0, -4), (-1, -6))):
        sway = (frame + i) % 3 - 1
        for q in ((x + dx + sway, y + dy), (x + dx + sway + 1, y + dy)):
            r.fc[q], r.ffy[q] = 'W', fy
            r.near[q] = fy


def sandstone(course=6, block=12):
    """The pyramid's sandstone inside a round house (sand_design.py's pyramid_tone): blocks
    in courses, a joint (Z) along each course's foot and between blocks, offset by half."""
    def tone(x, up):
        c = up // course
        if up % course == course - 1 or (x + (c % 2) * (block // 2)) % block == 0:
            return 'Z'
        return 'W'
    return tone


def flagstones(size=10):
    """Sandstone slabs on the floor in the oblique view: joints across the rows and
    running back at 45 degrees, offset course by course."""
    def tone(x, y):
        c = y // (size // 2)
        if y % (size // 2) == 0 or (x + y + (c % 2) * (size // 2)) % size == 0:
            return 'K'
        return 'T'
    return tone


def place(x0, fy, w, dep, margin=2):
    """Where a box w wide and dep deep wanted at (x0, fy) fits a round room's floor: moved
    a pixel at a time toward the floor's middle until all its footprint (and `margin`
    round it) is floor."""
    mid, cy = NES.ROUND_MID, NES.ROUND_FYC
    def ok(x, f):
        return all(IR.part(x + a + k, f - k) == 'floor'
                   for a in range(-margin, w + margin) for k in range(-margin, dep + margin + 1))
    for _ in range(80):
        if ok(x0, fy):
            return x0, fy
        cx, cf = x0 + (w + dep) // 2, fy - dep // 2
        x0 += (cx < mid) - (cx > mid)
        fy += (cf < cy) - (cf > cy)
    raise AssertionError('no room on the floor for a %dx%d piece near %d,%d' % (w, dep, x0, fy))


def logs(course=6):
    """The snow's log cabins (snow_design.py, house_shapes.log_tone): logs laid one on
    the next, each lit along its top (Y) and dark beneath (Z)."""
    def tone(x, up):
        c = up % course
        return 'Y' if c == course - 1 else 'Z' if c == 0 else 'W'
    return tone


def dark_brick(course=4, brick=10, seed=7):
    """The wasteland's ruined huts (waste_design.py): dark stone in the brick's courses,
    the joints (Z) between, now and then a crack (K) running down a few courses."""
    def tone(x, up):
        c = up // course
        if up % course == course - 1 or (x + (c % 2) * (brick // 2)) % brick == 0:
            return 'Z'
        if (x * 13 + c * 7 + seed) % 37 == 0 and up % course in (0, 1):
            return 'K'
        return 'W'
    return tone
