"""Village floor pieces drawn as Mother 1 draws furniture (the user, 2026-12-21, with the
Podunk hotel room and Ninten's house as the references): every piece standing on the
floor is a box or a shape pushed back into the room -- its front square on, its top and
right side running back up and to the right at 45 degrees, as the floorboards do --
black on its edges. Only what hangs on a wall is flat.

Each piece is drawn here with its parts in plain tones (legs, drawers, a clock's face, a
loom's warp) so PixelLab's edit, which keeps a drawing's shape, only gives it its look
(tools/village_room.py furn()). A blank block let PixelLab draw whatever front view it
liked; the parts are what hold it to the projection.

    extrude(r, x0, fy, w, high, dep, front)   a front outline pushed back dep rows
    table, chair, stool, clock, loom, ...      the pieces, each (r, x0, fy, ...)
"""
import interior_room as IR

# tones beyond IR.BASE's wood (F lit P, dark D), iron (I, N) and glass (U); the room's
# own W (white), m (grey) and R (its cloth) are its PAL's
TONES = {'D': '5c4226', 'g': 'c9a433', 'h': 'fae488', 'G': '2c6c44', 'Q': 'b70000', 'C': '967448'}


def _keep(r):
    r.keep(TONES)


def extrude(r, x0, fy, w, high, dep, front, side='D', top='P', base=0, solid=None, ridge=True):
    """A shape pushed back into the room: front(a, z) its front face -- a across, z up,
    a tone or None for nothing -- standing on floor row fy from column x0 (base: z of
    its foot above the floor, a thing on a table), repeated dep rows back, each a
    column right and a row up. What shows of the layers behind is its top (where
    nothing is over it) in `top` and its right side in `side`. solid(a, z): which of
    the front's pixels go back (the rest only on the front face: threads, a sheet).
    Black round the whole and round the front face; a black ridge where top meets side."""
    _keep(r)
    shape = {}
    for a in range(w):
        for z in range(high + 1):
            t = front(a, z)
            if t is not None:
                shape[(a, z)] = t
    deep = {q for q in shape if solid is None or solid(*q)}
    cells = {}                                                  # (x, y): (tone, floor row)
    thin = set()
    for k in range(dep, -1, -1):                                # the far layers first
        for (a, z), t in shape.items():
            if k and (a, z) not in deep:
                continue
            x, y = x0 + a + k, fy - z - base - k
            if k == 0:
                c = t
                if (a, z) not in deep:
                    thin.add((x, y))                            # a thread, a candle: no outline
                elif any((a + da, z + dz) not in shape for da, dz in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                    c = 'K'                                     # round the front face
            else:
                up = (a, z + 1) not in deep
                c = top if up else side
                if ridge and up and (a + 1, z) not in deep:
                    c = 'K'                                     # the corner running back
                if k == dep:
                    c = 'K'                                     # the back edge
            cells[(x, y)] = (c, fy - k)
    for (x, y), (c, f) in list(cells.items()):
        if (x, y) not in thin and any((x + dx, y + dy) not in cells for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
            cells[(x, y)] = ('K', f)                            # round the whole
    for (x, y), (c, f) in cells.items():
        if f >= r.near.get((x, y), -1):
            r.near[(x, y)] = f
            r.fc[(x, y)], r.ffy[(x, y)] = c, f
    if base == 0 and high >= IR.STEP:
        r.foot |= {(x0 + a + k, fy - k) for a in range(w) for k in range(dep + 1)}


def _legs(a, w, z, lift, leg='D'):
    return leg if z < lift and (a in (0, 1, w - 2, w - 1)) else None


def table(r, x0, fy, w, dep, high=10, lift=6, top='P', apron='F'):
    """Four legs and a top: the apron across the front under a lit top."""
    extrude(r, x0, fy, w, high, dep,
            lambda a, z: apron if z >= lift else _legs(a, w, z, lift), top=top)


def chair(r, x0, fy, w=10, dep=6, seat=6, back=16, cushion=None, rocker=False):
    """A back (a panel of slats on two posts) one row in from the seat's back edge, the
    seat on four legs before it; rocker: a runner under the legs."""
    bx, bf = x0 + dep - 2, fy - (dep - 2)
    def back_front(a, z):
        if z < seat:
            return 'D' if a in (0, 1, w - 2, w - 1) or (rocker and z < 2) else None
        if a in (0, 1, w - 2, w - 1) or z >= back - 2:
            return 'F'
        return 'P' if a % 3 == 1 else None                      # the slats
    extrude(r, bx, bf, w, back, 1, back_front)
    def seat_front(a, z):
        if rocker and z < 2:
            return 'D'
        return 'F' if z >= seat - 2 else _legs(a, w, z, seat - 2)
    extrude(r, x0, fy, w, seat, dep - 2, seat_front, top=cushion or 'P')


def stool(r, x0, fy, w=10, dep=5, high=7):
    extrude(r, x0, fy, w, high, dep, lambda a, z: 'F' if z >= high - 2 else _legs(a, w, z, high - 2))


def on_top(r, x0, fy, base, w, high, dep, tone, top=None):
    """A small thing standing on a table whose top is `base` up: a jar, a loaf."""
    extrude(r, x0, fy, w, high, dep, lambda a, z: tone, top=top or tone, side=tone, base=base)


def clock(r, x0, fy, w=14, dep=6, high=34):
    """A tall case clock: a crown, a round white face with its hands, a glass door
    over the brass pendulum, a plinth."""
    cx, cz = (w - 1) / 2, high - 8
    def front(a, z):
        if z < 5:
            return 'D'
        if z >= high - 2:
            return 'D'
        if (a - cx) ** 2 + (z - cz) ** 2 <= 3.6 ** 2:
            if (a == int(cx) and cz <= z <= cz + 3) or (z == int(cz) and cx <= a <= cx + 2):
                return 'K'                                      # the hands
            return 'W'
        if 7 <= z <= high - 14 and 3 <= a <= w - 4:
            if a in (int(cx), int(cx) + 1) and z >= 10:
                return 'g'                                      # the pendulum's rod
            if 8 <= z <= 10 and int(cx) - 1 <= a <= int(cx) + 2:
                return 'g'                                      # its bob
            return 'U'
        return 'F'
    extrude(r, x0, fy, w, high, dep, front)


def frame(r, x0, fy, w, high, dep, front, post, beam):
    """An open frame: the end posts go back dep rows (the sides), the top beam is at
    the front and again at the back, and what hangs between is on the front only."""
    extrude(r, x0 + dep, fy - dep, w, high, 0, lambda a, z: 'D' if z >= high - beam else None)
    extrude(r, x0, fy, w, high, dep, front, solid=lambda a, z: a < post or a >= w - post)


def loom(r, x0, fy, w=32, dep=10, high=24):
    """A floor loom: posts at either end and beams across, the warp threads strung
    between the top beam and the cloth already woven (striped, R and U)."""
    def front(a, z):
        post = a < 3 or a >= w - 3
        if post or z >= high - 2 or 7 <= z <= 8:
            return 'D'
        if 9 <= z <= 15:
            return 'R' if (z // 2) % 2 else 'U'                 # the cloth, striped
        if 16 <= z < high - 2:
            return 'W' if a % 2 == 0 else None                  # the warp
        return None
    frame(r, x0, fy, w, high, dep, front, 3, 2)


def candle_rack(r, x0, fy, w=30, dep=8, high=24):
    """A drying rack: two posts, a bar along the top, white candles hanging from it by
    their wicks in pairs, longer and shorter."""
    def front(a, z):
        if a < 2 or a >= w - 2 or z >= high - 2:
            return 'D'
        if a % 4 in (1, 2):
            length = 8 + (a * 5) % 6
            if high - 2 - length <= z < high - 2:
                return 'K' if z == high - 3 else 'W'
        return None
    frame(r, x0, fy, w, high, dep, front, 2, 2)


def stove(r, x0, fy, w=16, dep=8, high=10, pot='h'):
    """A small iron stove, its fire door glowing, a pot of melted wax on it."""
    def front(a, z):
        if 2 <= z <= 6 and 4 <= a <= w - 5:
            return 'Q' if z <= 4 else 'h'                       # the fire behind the door
        return 'N'
    extrude(r, x0, fy, w, high, dep, front, top='I', side='N')
    extrude(r, x0 + 4, fy - 2, 8, 5, 4, lambda a, z: 'I', top=pot, side='N', base=high)


def wheel(r, x0, fy):
    """A potter's kick wheel: a low wooden bench, the round grey wheel head on it with a
    clay pot, and a stool beside it."""
    w, dep, high = 20, 10, 6
    def top(a, k):
        if (a - 9) ** 2 / 36 + (k - 5) ** 2 / 9 <= 1:
            return 'C' if (a - 9) ** 2 / 9 + (k - 5) ** 2 / 2.5 <= 1 else 'I'
        return 'P'
    _keep(r)
    r.obox(x0, fy, w, dep, high, 'F', top, 'D')
    extrude(r, x0 + 9, fy - 5, 5, 4, 3, lambda a, z: 'C', top='C', side='C', base=high)
    stool(r, x0 + w + 2, fy + 4, w=8, dep=4, high=6)


def armour_stand(r, x0, fy):
    """An armour stand: a plinth, its post, a breastplate on the shoulders of a crossbar
    and a helmet on top."""
    w, high = 12, 29
    def front(a, z):
        if z < 3:
            return 'D'
        if z < 9:
            return 'D' if a in (5, 6) else None
        if z <= 20:
            if z >= 18 or 2 <= a <= w - 3:
                return 'N' if a in (5, 6) and z < 17 else 'I'
            return None
        if z <= 22:
            return 'D' if a in (5, 6) else None
        if 3 <= a <= 8:
            return 'N' if z == 25 and 4 <= a <= 7 else 'I'     # the helmet, its visor slit
        return None
    extrude(r, x0, fy, w, high, 5, front, side='N', top='I')


def music_stand(r, x0, fy):
    """A music stand: feet, a thin post, the tilted rest with a sheet of music on it."""
    w, high = 10, 20
    def front(a, z):
        if z == 0:
            return 'N' if a in (1, 2, 7, 8) else None
        if z < 12:
            return 'N' if a in (4, 5) else None
        if 2 <= a <= 7 and 13 <= z <= 18:
            return 'K' if z % 2 == 0 and 3 <= a <= 6 else 'W'   # the staves
        return 'N'
    extrude(r, x0, fy, w, high, 2, front, side='N', top='N', solid=lambda a, z: not (2 <= a <= 7 and 13 <= z <= 18))


def bird_stand(r, x0, fy):
    """A tall stand: a foot, a thin post, a round-topped brass cage with a blue bird."""
    w = 12
    extrude(r, x0, fy, w, 13, 2, lambda a, z: ('D' if 2 <= a <= 9 else None) if z < 2
            else ('D' if a in (5, 6) else None))
    def cage(a, z):
        if z <= 1:
            return 'g'                                          # the tray
        if z >= 10:
            return 'g' if abs(a - 5.5) <= 6 - (z - 9) * 1.8 else None   # the dome
        if 3 <= z <= 6 and 4 <= a <= 7:
            return 'U'                                          # the bird
        return 'g' if a % 3 == 1 or a in (0, w - 1) else None   # the bars
    extrude(r, x0 - 2, fy + 2, w, 13, 4, cage, top='g', side='g', base=14,
            solid=lambda a, z: z <= 1 or z >= 10 or a in (0, w - 1))


def rocking_horse(r, x0, fy):
    """A wooden rocking horse: curved rockers, four legs, a white body with a red
    saddle, its head up at the right, a dark mane and tail."""
    w, high = 24, 17
    def front(a, z):
        if z <= 1:
            lo = 3 if z == 0 else 1
            return 'D' if lo <= a <= w - 1 - lo else None
        if z <= 6:
            return 'W' if a in (5, 6, 16, 17) else None
        if z <= 11:
            if 3 <= a <= 18:
                return 'Q' if z >= 10 and 8 <= a <= 13 else 'W'
            if a in (1, 2) and z >= 8:
                return 'D'                                      # the tail
            return None
        if 15 <= a <= 21 and z <= 16:
            if a == 15 or (a == 16 and z >= 14):
                return 'D'                                      # the mane
            if z <= 13 and a > 18:
                return None
            return 'K' if (a, z) == (19, 15) else 'W'           # the head, its eye
        return None
    extrude(r, x0, fy, w, high, 4, front, side='m', top='W')


def chest(r, x0, fy, w=18, dep=8, high=10, paint='Q'):
    """A wooden toy chest painted, its lid's seam, iron bands and a brass clasp."""
    def front(a, z):
        if z == high - 3:
            return 'K'
        if a in (3, w - 4):
            return 'I'
        if a in (w // 2 - 1, w // 2) and high - 6 <= z <= high - 4:
            return 'g'
        return paint
    _keep(r)
    r.obox(x0, fy, w, dep, high, front, lambda a, k: 'I' if a in (3, w - 4) else paint, 'D')


def sacks(r, x0, fy, cloth='W', shade='m'):
    """Three plump flour sacks, tied at the neck, two in front of one."""
    def sack(a, z):
        if z <= 8:
            return cloth if 0 <= a <= 7 else None
        if z == 9:
            return 'F' if 2 <= a <= 5 else None                 # the string
        return cloth if 3 <= a <= 4 else None                   # the neck
    for dx, dy in ((5, -4), (0, 0), (9, 0)):
        extrude(r, x0 + dx, fy + dy, 8, 11, 4, sack, side=shade, top=cloth)


def side_table(r, x0, fy):
    """A small table on four legs, a blue jug of red flowers on it."""
    table(r, x0, fy, 12, 6, high=10, lift=7)
    def vase(a, z):
        if z <= 3:
            return 'U'
        return ('Q' if (a + z) % 2 else 'G') if 4 <= z <= 6 else None
    extrude(r, x0 + 5, fy - 3, 4, 6, 2, vase, side='U', top='Q', base=10)


def easel(r, x0, fy):
    """A painter's easel: three legs, a ledge, a canvas of a village on it, the mast
    over its top."""
    w, high = 18, 28
    def front(a, z):
        if z < 9:
            return 'D' if a in (1, 2, w // 2, w - 3, w - 2) else None
        if z == 9:
            return 'D'                                          # the ledge
        if z <= 22:
            if a in (0, w - 1):
                return None
            if z <= 13:
                return 'G' if (a + z) % 5 else 'C'              # fields, a roof
            return 'U' if z >= 18 else ('C' if (a // 3) % 2 and z <= 16 else 'G')
        return 'D' if a in (w // 2 - 1, w // 2) else None
    extrude(r, x0, fy, w, high, 3, front)


# ---- the forest's pieces --------------------------------------------------------

def pelt_frame(r, x0, fy, w=20, high=24, dep=3, hide='C'):
    """A stretching frame: two posts and beams top and bottom, a pelt laced inside it
    (spread legs at its corners), the lacing in cream."""
    cx, cz = (w - 1) / 2, high / 2 + 1
    def front(a, z):
        if a < 2 or a >= w - 2 or z >= high - 1 or 3 <= z <= 4:
            return 'D'
        if z < 3:
            return None
        u, v = abs(a - cx) / (w / 2 - 3), abs(z - cz) / (high / 2 - 4)
        if u * u + v * v <= 1 or (u > 0.6 and v > 0.6 and u + v < 2.1):
            return 'P' if (a + z) % 7 == 0 else hide            # the pelt, its legs at the corners
        if a in (2, w - 3) and z % 3 == 0:
            return 'W'                                          # the lacing
        return None
    frame(r, x0, fy, w, high, dep, front, 2, 1)


def mushroom_rack(r, x0, fy, w=24, high=24, dep=6):
    """A drying rack: strings of mushrooms (pale caps, brown ones) from its top bar."""
    def front(a, z):
        if a < 2 or a >= w - 2 or z >= high - 2:
            return 'D'
        if a % 5 == 2:
            return 'W' if high - 16 <= z < high - 2 else None   # the string
        if a % 5 in (1, 3) and high - 16 <= z < high - 2 and (z - (a // 5)) % 4 in (0, 1):
            return 'h' if (a // 5) % 2 else 'C'                 # a mushroom on it
        return None
    frame(r, x0, fy, w, high, dep, front, 2, 2)


def bear_statue(r, x0, fy):
    """A bear being carved from a log: the rough log below, the bear sitting up out
    of it, its round ears, snout and paws."""
    w, high = 16, 26
    def front(a, z):
        if z < 7:
            return 'D' if z % 3 == 0 and a % 4 == 1 else 'F'    # the log, uncut
        if z < 18:
            return 'C' if 2 <= a <= w - 3 else None             # the body
        if z < 24:
            if 4 <= a <= w - 5:
                return 'K' if (z == 21 and a in (6, 9)) else ('P' if z <= 19 and 6 <= a <= 9 else 'C')
            return None
        return 'C' if a in (4, 5, w - 6, w - 5) else None       # the ears
    extrude(r, x0, fy, w, high, 5, front, side='D', top='P')


def quiver_stand(r, x0, fy):
    """A stand: a foot, a post, a leather quiver full of arrows hung on it."""
    w, high = 10, 24
    def front(a, z):
        if z < 2:
            return 'D' if 1 <= a <= 8 else None
        if z < 10:
            return 'D' if a in (4, 5) else None
        if z < 20:
            return 'C' if 2 <= a <= 7 else None                 # the quiver
        return ('W' if z >= 22 else 'F') if a in (3, 5, 7) else None   # the arrows' shafts, fletching
    extrude(r, x0, fy, w, high, 3, front, side='D', top='C', solid=lambda a, z: z < 20)


def barrel(r, x0, fy, w=12, high=14, dep=6, inside='h', ladle=False):
    """A barrel: staves, two iron hoops, open, what's in it on its top; ladle: one
    standing in it."""
    def front(a, z):
        if z in (3, high - 3):
            return 'I'
        return 'D' if a % 4 == 0 else 'C'
    extrude(r, x0, fy, w, high, dep, front, side='D', top=inside)
    if ladle:
        extrude(r, x0 + w // 2 + 2, fy - dep // 2, 2, 7, 1, lambda a, z: 'I', top='I', side='I', base=high)


def pots(r, x0, fy, n=4):
    """Clay pots of resin in a row along a wall, each a little different."""
    for i in range(n):
        h = 6 + (i * 3) % 4
        extrude(r, x0 + i * 9, fy, 7, h, 4, lambda a, z: 'h' if z >= h - 1 else 'C', side='F', top='h')


def owl_perch(r, x0, fy):
    """A branch perch: a foot, a post, a crossbranch and a brown owl on it, its pale face."""
    w, high = 14, 30
    def front(a, z):
        if z < 2:
            return 'D' if 2 <= a <= 11 else None
        if z < 16:
            return 'D' if a in (6, 7) else None
        if z < 18:
            return 'D'                                          # the branch
        if z < 28 and 3 <= a <= 10:
            if 22 <= z <= 26 and 4 <= a <= 9:
                return 'K' if z == 24 and a in (5, 8) else 'W'  # the face, its eyes
            return 'C'
        return 'C' if z >= 28 and a in (3, 10) else None        # the ear tufts
    extrude(r, x0, fy, w, high, 3, front, side='D', top='C')


def book_piles(r, x0, fy):
    """Piles of books on the floor: boxes of different cloths stacked, stepped back."""
    tones = ['R', 'U', 'G', 'Q', 'C']
    for i, (dx, h) in enumerate(((0, 9), (11, 5), (6, 3))):
        t = tones[i % len(tones)]
        r.obox(x0 + dx, fy - (4 if i == 2 else 0), 9, 5, h,
               lambda a, z, t=t: 'W' if z % 3 == 0 else t, lambda a, k, t=t: t, 'W')
    _keep(r)


def vat(r, x0, fy, w=28, high=14, dep=10):
    """A big tanning vat of staves and hoops, the dark liquor inside, a stirring paddle
    leaning in it."""
    extrude(r, x0, fy, w, high, dep, lambda a, z: 'I' if z in (3, high - 3) else ('D' if a % 5 == 0 else 'C'),
            side='D', top='N')
    extrude(r, x0 + w - 8, fy - dep // 2, 2, 10, 1, lambda a, z: 'P', top='P', side='F', base=high)


def cauldron(r, x0, fy):
    """A black cauldron hanging from a tripod of poles over glowing coals."""
    w, high = 22, 26
    def front(a, z):
        if z <= 2 and 5 <= a <= w - 6:
            return 'Q' if (a + z) % 3 else 'h'                  # the coals
        if 4 <= z <= 13 and 4 <= a <= w - 5:
            if abs(a - (w - 1) / 2) <= 8 - max(0, 7 - z) * 0.9:
                return 'G' if z == 13 else 'N'                  # the pot, its brew at the rim
        lean = (high - z) * 0.3
        if abs(a - lean) < 1.2 or abs(a - (w - 1 - lean)) < 1.2 or (z >= high - 2 and 9 <= a <= 12):
            return 'D'                                          # the poles
        if 13 < z < high - 2 and a in (10, 11):
            return 'I'                                          # the chain
        return None
    extrude(r, x0, fy, w, high, 6, front, side='N', top='G',
            solid=lambda a, z: 4 <= z <= 13 or z <= 2)


def jar_shelves(r, x0, fy, w=26, dep=6, high=26):
    """Shelves against the wall: boards every 8 rows, jars of herbs on each in greens,
    ambers and blues."""
    def front(a, z):
        if z % 8 == 0 or a in (1, w - 2):
            return 'F'
        if z % 8 >= 6:
            return 'D'
        return ('G', 'h', 'U', 'C')[(a // 4 + z // 8) % 4] if a % 4 else 'D'
    _keep(r)
    r.obox(x0, fy, w, dep, high, front, 'P', 'D')


def bunks(r, x0, fy, w=30, dep=8, high=24):
    """Bunk beds: four posts, two decks with green blankets and white pillows at the
    left, a ladder at the right end."""
    def front(a, z):
        post = a < 2 or a >= w - 2
        if post:
            return 'D'
        if z in (3, 4, 15, 16):
            return 'F'                                          # the decks' rails
        if z in (5, 6, 17, 18):
            return 'W' if a < 8 else 'R'                        # pillow, blanket
        if a in (w - 6, w - 4) and z < 15 or (w - 6 <= a <= w - 4 and z % 4 == 0 and z < 15):
            return 'D'                                          # the ladder
        return None
    solid = lambda a, z: a < 2 or a >= w - 2 or 3 <= z <= 6 or 15 <= z <= 18
    extrude(r, x0, fy, w, high, dep, front, solid=solid, top='R')


def bench(r, x0, fy, w, dep=4, high=6):
    """A plain plank bench on legs."""
    extrude(r, x0, fy, w, high, dep, lambda a, z: 'F' if z >= high - 2 else _legs(a, w, z, high - 2))


def planter(r, x0, fy, w=24, dep=6, high=6, plants='G'):
    """A long plank planter, ferns growing out of its earth."""
    _keep(r)
    r.obox(x0, fy, w, dep, high, lambda a, z: 'D' if z == 3 else 'F', lambda a, k: plants if (a + k) % 3 else 'D', 'D')
    for i in range(w // 7):
        def frond(a, z, i=i):
            return 'G' if abs(a - 3) <= z * 0.6 + (1 if z == 4 else 0) and z <= 5 else None
        extrude(r, x0 + 1 + i * 7, fy - 2 - (i % 2) * 2, 7, 5, 1, frond, top='G', side='G', base=high)


def tall_fern(r, x0, fy):
    """A fern as tall as the player in a clay pot: fronds arching out both ways."""
    w, high = 24, 30
    def front(a, z):
        if z < 7:
            return 'C' if 7 <= a <= 16 else None                # the pot
        c = (w - 1) / 2
        for s in (-1, 1):
            for t in range(0, 12):
                fx, fz = c + s * t, 7 + 22 - (t * t) / 6.5 - t * 0.2
                if abs(a - fx) <= 1 and 0 <= fz - z <= 2 + (t % 3 == 0) * 2:
                    return 'G'
        return 'G' if abs(a - c) <= 1.5 and z <= 29 else None
    extrude(r, x0, fy, w, high, 4, front, side='D', top='G', solid=lambda a, z: z < 7)


def armchair(r, x0, fy, w=16, dep=8, cloth='R'):
    """A deep armchair in cloth: a high back, arms either side, a cushion, short legs."""
    bx, bf = x0 + dep - 3, fy - (dep - 3)
    extrude(r, bx, bf, w, 18, 2, lambda a, z: 'D' if z < 2 and a in (0, 1, w - 2, w - 1) else (cloth if z >= 2 else None))
    def front(a, z):
        if z < 2:
            return 'D' if a in (0, 1, w - 2, w - 1) else None
        if a < 3 or a >= w - 3:
            return cloth if z <= 10 else None                   # the arms
        return cloth if z <= 7 else None
    extrude(r, x0, fy, w, 10, dep - 3, front, top='W' if cloth != 'W' else 'm', side=cloth)


def fireplace(r, x0, fy, w=30, dep=6, high=26):
    """A stone fireplace against the back wall: a mantel across its top, the arched
    opening with logs burning in it."""
    def front(a, z):
        if z >= high - 4:
            return 'D' if z >= high - 2 else 'F'                # the mantel
        o = (w - 1) / 2
        if abs(a - o) <= 8 and z <= 14 - max(0, abs(a - o) - 5) * 1.5:
            if z <= 2:
                return 'C' if (a % 4) else 'D'                  # the logs
            return 'Q' if (a + z) % 3 else 'h' if z < 9 else 'N'
        return 'K' if (z % 5 == 0 or (a + (z // 5) * 4) % 8 == 0) else 'm'   # the stones
    _keep(r)
    r.obox(x0, fy, w, dep, high, front, 'D', 'I')


def two_man_saw_bench(r, x0, fy):
    """A sawhorse with a log across it, sawn halfway through."""
    w, high = 26, 12
    def front(a, z):
        if z < 6:
            return 'D' if a in (3, 4, w - 5, w - 4) else None   # the sawhorse's legs
        if z <= 11:
            return 'P' if a in (0, w - 1) or a == 13 else 'C'   # the log, its cut
        return None
    extrude(r, x0, fy, w, high, 6, front, side='F', top='C')


# ---- the meadow's pieces --------------------------------------------------------

def churn(r, x0, fy):
    """A butter churn: a tall wooden tub narrowing to its lid, iron hoops, the dasher's
    handle up out of the lid."""
    w, high = 10, 22
    def front(a, z):
        if z >= 16:
            return 'P' if a in (4, 5) else None                 # the dasher
        if abs(a - 4.5) > 5 - z / 8:
            return None
        return 'I' if z in (3, 12) else ('D' if a % 3 == 0 else 'C')
    extrude(r, x0, fy, w, high, 5, front, side='D', top='C', solid=lambda a, z: z < 16)


def pails(r, x0, fy, n=2):
    for i in range(n):
        barrel(r, x0 + i * 9, fy + (i % 2) * 2, w=7, high=6, dep=4, inside='W')


def seed_cabinet(r, x0, fy, w=40, dep=6, high=22):
    """A cabinet of little seed drawers, rows and rows, each with a brass knob and a
    paper label."""
    def front(a, z):
        if a in (0, 1, w - 2, w - 1) or z < 2 or z >= high - 1:
            return 'F'
        if (z - 2) % 5 == 0 or (a - 2) % 6 == 0:
            return 'D'
        if (a - 2) % 6 == 3 and (z - 2) % 5 == 2:
            return 'g'
        return 'W' if (z - 2) % 5 == 4 and 2 <= (a - 2) % 6 <= 4 else 'P'
    _keep(r)
    r.obox(x0, fy, w, dep, high, front, 'P', 'D')


def apple_crates(r, x0, fy):
    """Slatted crates heaped with red apples: two in front, one stacked behind."""
    def crate(a, z):
        return 'D' if z % 4 == 0 or a in (1, 10) else 'P'
    apples = lambda a, k: 'Q' if (a + k) % 3 else 'G'
    _keep(r)
    r.obox(x0 + 6, fy - 6, 12, 6, 14, crate, apples, 'F')
    for i in range(2):
        r.obox(x0 + i * 13, fy, 12, 6, 8, crate, apples, 'F')


def cider_press(r, x0, fy):
    """A cider press: two posts and a beam, the iron screw down from it to the pressing
    board, the slatted tub below with the juice spout."""
    w, high = 20, 24
    def front(a, z):
        if a < 2 or a >= w - 2 or z >= high - 3:
            return 'D'
        if z < 8:
            return 'D' if a % 3 == 0 else 'C'                   # the slatted tub
        if z < 10:
            return 'F'                                          # the pressing board
        if a in (9, 10):
            return 'I' if z % 2 else 'N'                        # the screw
        return None
    extrude(r, x0, fy, w, high, 8, front, solid=lambda a, z: a < 2 or a >= w - 2 or z >= high - 3 or z < 10, top='C')


def nest_boxes(r, x0, fy, n=4, cell=10, dep=8, high=12):
    """A row of nesting boxes: wooden cubbies, straw in each."""
    w = n * cell + 2
    def front(a, z):
        if a % cell in (0, 1) or z < 2 or z >= high - 1:
            return 'F'
        return 'h' if z <= 4 else 'D'                           # the straw, the dark inside
    _keep(r)
    r.obox(x0, fy, w, dep, high, front, 'P', 'D')


def hen(r, x0, fy, base):
    """A plump hen sitting, side on, facing right: a round white body, a short tail up
    at the left, a small round head low on the body with a red comb and a yellow beak."""
    w, high = 14, 9
    def front(a, z):
        if z <= 5:
            return 'Y' if abs(a - 6.5) <= 6.5 - max(0, 2 - z) * 0.7 else None   # the body
        if a <= 2 and z <= 7:
            return 'Y'                                          # the tail
        if 8 <= a <= 12 and z <= 8:
            if z == 8:
                return 'Q' if 9 <= a <= 11 else None            # the comb
            if a == 12:
                return 'h' if z == 6 else None                  # the beak
            return 'K' if (a, z) == (11, 7) else 'Y'
        return None
    extrude(r, x0, fy, w, high, 2, front, side='m', top='Y', base=base)


# ---- the desert's pieces ----------------------------------------------------------

def vase(w, high, band='Q', clay='C', neck=0.35):
    """An amphora's outline: a narrow foot, a round belly, a neck and a lip; a painted
    band round the belly."""
    c = (w - 1) / 2
    def front(a, z):
        t = z / max(1, high)
        if t > 0.92:
            half = w * neck / 2 + 1                             # the lip
        elif t > 0.75:
            half = w * neck / 2                                 # the neck
        else:
            half = 1.5 + (w / 2 - 1.5) * (1 - ((t - 0.42) / 0.42) ** 2) ** 0.5 if abs(t - 0.42) < 0.42 else 1.5
        if abs(a - c) > half:
            return None
        return band if abs(t - 0.5) < 0.07 else clay
    return front


def amphora(r, x0, fy, w=8, high=12, band='Q', base=0):
    extrude(r, x0, fy, w, high, 3, vase(w, high, band), side='D', top='C', base=base)


def mat_bed(r, x0, fy, w=26, dep=9, cloth='R'):
    """A sleeping mat on the floor: a woven mat, its stripes, a rolled pillow at the left."""
    def top(a, k):
        if a < 6:
            return 'W'
        return 'h' if a % 6 == 0 else cloth
    _keep(r)
    r.obox(x0, fy, w, dep, 2, cloth, top, cloth)


def rug_pile(r, x0, fy, w=22, dep=8):
    """Woven rugs folded and piled, each a different colour, each one smaller and set on
    the one below."""
    for i, t in enumerate(('Q', 'U', 'h', 'G')):
        extrude(r, x0 + i, fy - i, w - 2 * i, 2, dep - 2 * i,
                lambda a, z, t=t: 'W' if a % 5 == 0 else t, side=t, top=t, base=3 * i)
    r.foot |= {(x0 + a + k, fy - k) for a in range(w) for k in range(dep + 1)}


def cushions_table(r, x0, fy, cloths=('Q', 'U', 'G'), spots=((-12, -2), (24, -2), (6, 8))):
    """A low round-cornered table with cushions round it."""
    for i, (dx, dy) in enumerate(spots):
        t = cloths[i % len(cloths)]
        _keep(r)
        r.obox(x0 + dx, fy + dy, 10, 6, 3, t, lambda a, k, t=t: 'h' if (a + k) % 4 == 0 else t, t)
    table(r, x0, fy, 20, 8, high=6, lift=3, top='F', apron='D')


def telescope(r, x0, fy):
    """A brass telescope on a wooden tripod, its tube angled up at the window."""
    w, high = 20, 24
    def front(a, z):
        if z < 12:
            spread = (12 - z) * 0.5
            if abs(a - (8 - spread)) < 1 or abs(a - (8 + spread)) < 1 or a == 8:
                return 'D'
            return None
        t = (a - 2) / 16
        if 0 <= t <= 1 and abs(z - (12 + t * 11)) <= (1.6 if t > 0.2 else 1.0):
            return 'K' if abs(t - 0.5) < 0.04 else 'g'
        return None
    extrude(r, x0, fy, w, high, 2, front, side='C', top='g')


def saddle_stand(r, x0, fy):
    """A camel saddle on a wooden stand: two A-frames and a beam, the saddle's red
    blanket, its horns front and back, tassels hanging."""
    w, high = 22, 16
    def front(a, z):
        if z < 8:
            return 'D' if a in (2, 3, w - 4, w - 3) else None
        if z < 10:
            return 'D'
        if z < 13:
            if (a % 4 == 1) and z == 10:
                return 'h'                                      # the tassels
            return 'Q'
        if a in (3, 4, w - 5, w - 4):
            return 'C'                                          # the horns
        return None
    extrude(r, x0, fy, w, high, 7, front, top='Q', side='D')


def furnace(r, x0, fy, w=20, dep=8, high=18):
    """A glassblower's small furnace of clay brick, its round mouth glowing, a chimney."""
    def front(a, z):
        if (a - (w - 1) / 2) ** 2 / 16 + (z - 7) ** 2 / 9 <= 1:
            return 'h' if (a - (w - 1) / 2) ** 2 / 6 + (z - 7) ** 2 / 4 <= 1 else 'Q'
        return 'D' if z % 4 == 0 or (a + (z // 4) * 3) % 6 == 0 else 'C'
    _keep(r)
    r.obox(x0, fy, w, dep, high, front, 'C', 'D')


def date_palm(r, x0, fy):
    """A date palm in a clay pot: a ringed trunk, fronds arching from its top, a bunch of
    dates under them."""
    w, high = 24, 30
    c = (w - 1) / 2
    def front(a, z):
        if z < 6:
            return 'C' if 7 <= a <= 16 else None
        if z < 21:
            return ('D' if z % 3 == 0 else 'F') if abs(a - c) <= 1.5 else None
        if 21 <= z <= 22 and abs(a - c) <= 3:
            return 'Q'                                          # the dates
        for s in (-1, 1):
            for t in range(0, 12):
                fx, fz = c + s * t, 24 + 5 - (t * t) / 9
                if abs(a - fx) <= 1 and 0 <= fz - z <= 2:
                    return 'G'
        return None
    extrude(r, x0, fy, w, high, 4, front, side='D', top='G', solid=lambda a, z: z < 6)


def snake(r, x0, fy, base):
    """A cobra risen from its basket: its body in an S, the hood spread, a pale belly."""
    w, high = 10, 14
    def front(a, z):
        if z <= 5:
            cx = 5 + 2 * ((z // 3) % 2 * 2 - 1)
            return ('h' if a == round(cx) else 'G') if abs(a - cx) <= 1.5 else None
        if z <= 9:
            return 'G' if abs(a - 5) <= 1.5 else None
        if z <= 13:
            half = 3.5 if z <= 12 else 2
            if abs(a - 5) <= half:
                return 'K' if z == 12 and a in (4, 6) else ('h' if abs(a - 5) <= 0.5 else 'G')
        return None
    extrude(r, x0, fy, w, high, 2, front, side='G', top='G', base=base)


def winch(r, x0, fy):
    """A well digger's winch: two posts, a drum with rope coiled round it, an iron crank."""
    w, high = 22, 18
    def front(a, z):
        if a < 2 or a >= w - 2:
            return 'D' if z < high - 2 else None
        if 9 <= z <= 14:
            return 'h' if (a + z) % 2 else 'C'                  # the rope on the drum
        if z >= 15 and a in (w - 4, w - 3):
            return 'I'                                          # the crank
        return None
    extrude(r, x0, fy, w, high, 6, front, side='D', top='h',
            solid=lambda a, z: a < 2 or a >= w - 2 or 9 <= z <= 14)


def kiln(r, x0, fy, w=26, dep=10, high=22):
    """A domed clay kiln: brick courses, the arched mouth dark with a red glow inside."""
    c = (w - 1) / 2
    def front(a, z):
        if z > high - 8 and abs(a - c) > (w / 2) * (1 - ((z - (high - 8)) / 9) ** 2) ** 0.5:
            return None
        if abs(a - c) <= 4 and z <= 9 - max(0, abs(a - c) - 2):
            return 'Q' if z <= 3 else 'N'
        return 'D' if z % 4 == 0 else 'C'
    extrude(r, x0, fy, w, high, dep, front, side='D', top='C')


def amphora_stand(r, x0, fy):
    """A low wooden stand with three painted amphorae on it."""
    table(r, x0, fy, 30, 6, high=5, lift=3, top='P')
    for i, band in enumerate(('Q', 'U', 'G')):
        amphora(r, x0 + 2 + i * 9, fy - 2, w=7, high=12, band=band, base=5)


def hammock(r, x0, fy, w=40, dep=6):
    """A hammock strung between two posts, sagging, striped cloth."""
    high = 16
    def front(a, z):
        if a < 2 or a >= w - 2:
            return 'D'
        sag = 9 - 6 * (1 - ((a - (w - 1) / 2) / (w / 2)) ** 2)
        if sag - 2 <= z <= sag:
            return 'Q' if (a // 4) % 2 else 'h'
        if z > sag and (a in (3, 4, w - 5, w - 4)) and z < high - 2 and abs(z - (sag + (high - sag) * 0.5)) < 4:
            return 'W'                                          # the ropes
        return None
    extrude(r, x0, fy, w, high, dep, front, side='D', top='Q')


def spice_sacks(r, x0, fy):
    """Open sacks of spice, their mouths rolled down: red, gold and brown heaps."""
    for i, (dx, dy, t) in enumerate(((0, 0, 'Q'), (10, 0, 'h'), (5, -5, 'C'))):
        def sack(a, z):
            return 'P' if z == 7 else ('W' if z < 7 else None)
        extrude(r, x0 + dx, fy + dy, 9, 7, 5, sack, side='m', top=t)


# ---- the snow's pieces ------------------------------------------------------------

def coat_rack(r, x0, fy):
    """A standing coat rack: a foot, a post, pegs at the top, heavy coats and a fur hat
    hung on it."""
    w, high = 14, 28
    def front(a, z):
        if z < 2:
            return 'D' if 2 <= a <= 11 else None
        if z >= 26:
            return 'D' if a in (3, 6, 7, 10) else None          # the pegs
        if 8 <= z <= 25 and (1 <= a <= 5 or 8 <= a <= 12):
            return ('R' if a <= 5 else 'C') if z < 24 else ('W' if a <= 5 else None)   # two coats, a fur collar
        return 'D' if a in (6, 7) else None
    extrude(r, x0, fy, w, high, 3, front, side='D', top='R')


def coat_stand(r, x0, fy):
    """A white fur coat on a dressmaker's stand: its round foot, the coat to the knee,
    the collar's dark trim."""
    w, high = 14, 28
    def front(a, z):
        if z < 2:
            return 'D' if 3 <= a <= 10 else None
        if z < 6:
            return 'D' if a in (6, 7) else None
        if z <= 25:
            half = 6 - abs(z - 18) / 4 if z > 18 else 4 + (18 - z) / 6
            if abs(a - 6.5) <= half:
                return 'C' if z >= 23 or a in (6, 7) and z > 8 else 'W'
        return None
    extrude(r, x0, fy, w, high, 4, front, side='m', top='W')


def sled_trestles(r, x0, fy):
    """A sled half built, up on two trestles: its slats, the runners curling up at the front."""
    w, high = 36, 13
    def front(a, z):
        if z < 7:
            return 'D' if a in (4, 5, 9, 10, w - 11, w - 10, w - 6, w - 5) else None   # the trestles' legs
        if z == 7:
            return 'D'
        if z <= 9:
            return 'P' if a % 5 else 'F'                         # the slats
        if z <= 12:
            return 'C' if a >= w - 4 - (z - 10) else None       # the runner's curl
        return None
    extrude(r, x0, fy, w, high, 10, front, top='P', side='F')


def ski_rack(r, x0, fy):
    """A rack of skis and poles stood upright, their tips curled, in red, blue and wood."""
    w, high = 20, 30
    def front(a, z):
        if z < 3:
            return 'D'
        i = a // 3
        if a % 3 == 2 or z > high - (i % 2) * 3:
            return None
        if z >= high - 4 - (i % 2) * 3:
            return 'K' if a % 3 == 0 and z == high - 4 - (i % 2) * 3 else ('Q', 'U', 'C')[i % 3]
        return ('Q', 'U', 'C')[i % 3] if 3 <= z else None
    extrude(r, x0, fy, w, high, 3, front, side='D', top='D', solid=lambda a, z: z < 3)


def chandelier(r, x0, fy, base=40):
    """An antler chandelier on an iron chain over a table: a ring of antlers, candles."""
    w = 24
    def front(a, z):
        if z <= 1:
            return 'W'                                          # the ring of antler
        if z <= 4 and (a % 6 in (0, 1)):
            return 'W' if z < 4 else 'h'                        # tines, a candle's flame
        if a in (11, 12):
            return 'I'                                          # the chain
        return None
    extrude(r, x0, fy, w, 26, 4, front, side='m', top='W', base=base, solid=lambda a, z: z <= 4)


def counter(r, x0, fy, w=40, dep=8, high=12):
    """A shop counter: a lit top over a front of panels."""
    def front(a, z):
        if z >= high - 2:
            return 'P'
        return 'D' if a % 10 in (0, 1) or z in (1, high - 3) else 'F'
    _keep(r)
    r.obox(x0, fy, w, dep, high, front, 'P', 'D')


def crates(r, x0, fy):
    """Slatted crates: a tall one at the back, two small ones before it."""
    slat = lambda a, z: 'D' if z % 4 == 0 or a in (1, 10) else 'P'
    _keep(r)
    r.obox(x0 + 5, fy - 6, 12, 6, 14, slat, 'F', 'D')
    for i in range(2):
        r.obox(x0 + i * 13, fy, 12, 6, 8, slat, 'F', 'D')


def totem(r, x0, fy):
    """A carved totem post: faces stacked, painted red, blue and black, wings at the top."""
    w, high = 12, 34
    def front(a, z):
        if z >= high - 4:
            return 'U' if True else None                        # the wings
        if not 2 <= a <= 9:
            return None
        band = z // 9
        rz = z % 9
        if rz in (5, 6) and a in (4, 7):
            return 'K'                                          # a face's eyes
        if rz == 2 and 4 <= a <= 7:
            return 'Q'                                          # its mouth
        return ('C', 'Q', 'U', 'C')[band % 4]
    extrude(r, x0, fy, w, high, 4, front, side='D', top='U')


def sauna_benches(r, x0, fy, w=60):
    """Two tiers of slatted sauna benches along the back wall, the upper behind."""
    _keep(r)
    r.obox(x0 + 6, fy - 6, w, 5, 14, lambda a, z: 'D' if z % 4 == 0 else 'P', lambda a, k: 'D' if a % 4 == 0 else 'P', 'F')
    r.obox(x0, fy, w, 6, 7, lambda a, z: 'D' if z % 4 == 0 else 'P', lambda a, k: 'D' if a % 4 == 0 else 'P', 'F')


def stone_stove(r, x0, fy):
    """A sauna stove: an iron box heaped with grey stones, a wooden bucket and ladle by it."""
    _keep(r)
    r.obox(x0, fy, 16, 8, 10, lambda a, z: 'Q' if 3 <= z <= 5 and 4 <= a <= 11 else 'N', lambda a, k: 'm' if (a + k) % 3 else 'I', 'N')
    extrude(r, x0 + 4, fy - 3, 8, 4, 4, lambda a, z: 'm' if (a + z) % 3 else 'I', side='I', top='m', base=10)
    barrel(r, x0 + 20, fy + 2, w=8, high=6, dep=4, inside='U', ladle=True)


def scarf(r, x0, fy, length=60):
    """A huge half-knitted scarf trailing over the floor from a chair: a striped band
    lying flat, wandering forward and to the right, in the room's layer (walked over)."""
    import math
    for i in range(length):
        x = x0 + i
        y = fy + int(6 * math.sin(i / 9.0)) + i // 6
        for k in range(4):
            q = (x + k, y - k)
            if IR.part(*q) == 'floor':
                r.c[q] = 'K' if k in (0, 3) else ('R' if (i // 4) % 2 else 'W')


def frost_window(r, x0, y0):
    """A window with frost grown in from its corners and a lit candle on its sill."""
    _keep(r)
    for (x, y), c in list(r.c.items()):
        if x0 < x < x0 + 15 and y0 < y < y0 + 15 and c == 'U':
            corner = min(x - x0, x0 + 15 - x) + min(y - y0, y0 + 15 - y)
            if corner <= 3:
                r.c[(x, y)] = 'W'
    cx = x0 + 6
    for dy, c in ((0, 'W'), (1, 'W'), (2, 'W'), (3, 'h'), (4, 'h')):
        for dx in (0, 1):
            if c == 'h' and dy == 4 and dx == 1:
                continue
            r.put(cx + dx, y0 + 14 - dy, c, IR.BACK)


# ---- the wasteland's pieces -------------------------------------------------------

def scrap_heap(r, x0, fy, w=28, dep=9, high=14):
    """A heap of scrap: a mound of mismatched gears, rods and plates, slices laid back up
    and to the right at 45 degrees as the barns' hay heap is, black round its outline."""
    import math
    put = {}
    for k in range(dep, -1, -1):
        bulge = math.sin(math.pi * (k + 0.5) / (dep + 1))
        for a in range(w):
            h = int(round(high * bulge * math.sin(math.pi * (a + 0.5) / w))) + 1
            for z in range(h):
                gx, gz = (a + 3 * k) % 9 - 4, (z + k) % 9 - 4
                ring = 2.2 <= math.hypot(gx, gz) <= 3.6
                c = 'C' if ring and (a + k) % 2 else 'I' if ring else ('N' if (a * 7 + z * 3 + k) % 5 else 'm')
                put[(x0 + a + k, fy - k - z)] = (c, fy - k)
    _keep(r)
    for (x, y), (c, f) in put.items():
        edge = any((x + dx, y + dy) not in put for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
        if f >= r.near.get((x, y), -1):
            r.near[(x, y)] = f
            r.fc[(x, y)], r.ffy[(x, y)] = ('K' if edge else c), f
    r.foot |= {(x0 + a + k, fy - k) for a in range(w) for k in range(dep + 1)}


def chair_away(r, x0, fy, w=10, dep=6, seat=6, back=16):
    """A chair turned to face the back wall: its seat behind, its back towards us."""
    def seat_front(a, z):
        return 'F' if z >= seat - 2 else _legs(a, w, z, seat - 2)
    extrude(r, x0 + 1, fy - 1, w, seat, dep - 2, seat_front)
    def back_front(a, z):
        if z < seat:
            return 'D' if a in (0, 1, w - 2, w - 1) else None
        if a in (0, 1, w - 2, w - 1) or z >= back - 2:
            return 'F'
        return 'P' if a % 3 == 1 else 'F'
    extrude(r, x0, fy, w, back, 1, back_front)


def lamp(r, x0, fy, shade='h'):
    """A standing lamp: a foot, a thin post, a lit shade."""
    w, high = 10, 24
    def front(a, z):
        if z < 2:
            return 'N' if 2 <= a <= 7 else None
        if z < 16:
            return 'N' if a in (4, 5) else None
        return shade if abs(a - 4.5) <= 2 + (23 - z) * 0.4 else None
    extrude(r, x0, fy, w, high, 3, front, side='N', top=shade)


def rug_hole(r, x0, fy, w=40, dep=14):
    """A rug flat on the floor with a black hole drawn in its middle: a pale border, a
    dull cloth, the round black hole -- only drawn, the floor goes on under it."""
    import math
    _keep(r)
    def top(a, k):
        u, v = (a - (w - 1) / 2) / (w * 0.22), (k - dep / 2) / (dep * 0.28)
        if math.hypot(u, v) <= 1:
            return 'K'
        if a in (2, w - 3) or k in (2, dep - 2):
            return 'm'
        return 'R'
    r.obox(x0, fy, w, dep, 0, 'K', top, 'K', room=True)


def doll_shelves(r, x0, fy, w=40, dep=6, high=26):
    """Shelves of little dolls, all turned the same way: boards every 9 rows, on each a
    row of small figures -- a pale face, a dress."""
    def front(a, z):
        if z % 9 == 0 or a in (0, 1, w - 2, w - 1):
            return 'F'
        rz, ra = z % 9, (a - 2) % 6
        if ra in (1, 2, 3):
            if rz in (6, 7):
                return 'W'                                      # a face
            if 1 <= rz <= 5:
                return ('Q', 'U', 'R', 'h')[((a - 2) // 6 + z // 9) % 4]   # a dress
        return 'D'
    _keep(r)
    r.obox(x0, fy, w, dep, high, front, 'P', 'D')


def radio(r, x0, fy):
    """A table with an old valve radio on it: a cloth grille, a glowing dial, two knobs."""
    table(r, x0, fy, 24, 8, high=9, lift=5)
    def front(a, z):
        if 2 <= a <= 7 and 2 <= z <= 8:
            return 'C' if (a + z) % 2 else 'F'                  # the grille
        if 9 <= a <= 13 and 5 <= z <= 7:
            return 'Q' if a < 11 else 'h'                       # the dial's glow
        if z == 2 and a in (10, 13):
            return 'K'                                          # the knobs
        return 'D'
    extrude(r, x0 + 4, fy - 3, 16, 10, 5, front, side='D', top='F', base=9)
