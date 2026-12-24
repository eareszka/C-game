"""The coastal town's buildings by the starting town's house rules, a variant for every house placed
(the user, 2026-12-24: "coastal town buildings should be with the rules from town 0's buildings ...
more of variety ... the same window style and doors and some have the porch some dont some have the
new roof designs").

    python tools/m25_coast.py            # art/concept/restyle/m25/coast_town/: the variants and a board
    python tools/m25_coast.py --install  # and the sheet, the variant files, the table and town_1

Two kinds of variant, both in town 0's colours (a scheme each: walls, the line under each board, the
side wall, the roof) with the first house's door and window (tools/first_house_style.first_house):
  restyled  the building's own outline, kept to the pixel (and so its collision): its slate is the
            first house's shingles, its white boards siding with corner boards, its gable ends the
            slanting side boards, its shutters and doors the first house's window and door. The
            chimney, signs, awning, clock and steeple stay as drawn.
  porch     the first house's whole roof and raised porch (tools/gable.py, tools/porch.py) on a
            two-storey wall as wide as the building's block; one tile taller at the front, where the
            house stood a row back from its street with a path to its door.
The lighthouse, the gazebo and the park are left as they are. Neighbours on a street never share a
scheme. Variants go in rows 138-175 of the sheet (below Xuelin's band, which ends at 137); each is
coast/<name>.png with coast/<name>_design.py, listed in tools/coast_variants.py, which
tools/overworld_style.py adds to COAST.
"""
import os, re, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import first_house_style as FH
import gable
import porch
import m25_fit

COAST_DIR = os.path.join(ROOT, 'art', 'structures', 'coast')
OUT = os.path.join(ROOT, 'art', 'concept', 'restyle', 'm25', 'coast_town')
SHEET = os.path.join(ROOT, 'assets', 'tileset.png')
TOWNS = os.path.join(ROOT, 'include', 'towns.h')
KEY = (255, 0, 0)
hx = lambda h: tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))
K, W = hx('000000'), hx('fcfcfc')

# town 0's schemes (tools/first_house_style.py STYLE and the first house): walls, line, side, roof
SCHEMES = [('fcfcfc', 'a0a0a0', 'a0a0a0', 'a0a0a0'),     # white, grey roof: the first house
           ('fce4a0', 'c0a850', 'c0a850', '107030'),     # cream, green roof
           ('b6433d', '792727', '792727', 'a0a0a0'),     # red, grey roof
           ('fcfcfc', 'a0a0a0', 'a0a0a0', '0050f8'),     # white, blue roof
           ('b04800', '764c20', '764c20', 'b70000'),     # brown, red roof
           ('f8d088', 'c18a39', '815423', 'a0a0a0')]     # yellow, grey roof: the bookshop
SLATE = {hx('595965'), hx('474751')}
WHITE = {hx('fcfcfc'), hx('c6ccda'), hx('9797aa')}
PAINT = {hx('235436'), hx('34343e'), hx('2850a0'), hx('7c0a1b'), hx('b70000')}
ROOF_PAINT = {'captain': {hx('34343e')}}                 # the captain's roof is black paint, its shutters navy
LEFT_ALONE = {'lighthouse', 'gazebo', 'park'}
PORCH_TYPES = {'captain', 'winged'}
BAND = (138, 175)
STREETS = (96, 68, 44, 126, 76, 80)        # tools/town1_layout.py: the streets across, by top row
COAST_H = {}
LAID = {}             # (type, x, y) -> the variant block laid there now


# ---- where the buildings stand ------------------------------------------------------------------
def town_grid():
    src = open(TOWNS).read()
    i = src.index('static const int town_1[156][156]')
    j = src.index('\n};', i)
    return [[int(v) for v in m.split(',') if v.strip()] for m in re.findall(r'\{([\d,\s]+)\}', src[i:j])], (i, j)


def placements(g, coast):
    """[(type, x, y)]: each coastal building in town_1, by its block's top left (a variant's, already
    laid by an earlier --install, read back as the building it stands for)."""
    import overworld_style as ow
    allb = dict(ow.COAST)
    base = {n: b for n, (b, _) in getattr(ow, 'VARIANTS', {}).items()}
    found = []
    for name, ((c0, r0, w, h), _) in allb.items():
        if name not in base:
            continue
        for y in range(len(g)):
            for x in range(len(g[0])):
                v = g[y][x] - 6
                if v >= 0 and c0 <= v % 256 < c0 + w and r0 <= v // 256 < r0 + h:
                    ox, oy = x - (v % 256 - c0), y - (v // 256 - r0)
                    t = base[name]
                    porch_ = h > coast[t][0][3] and t in PORCH_TYPES
                    by = oy + h - 1 - (1 if porch_ else 0) - coast[t][0][3] + 1
                    at = (t, ox, by)
                    if at not in found:
                        found.append(at)
                        LAID[(t, ox, by)] = (name, ox, oy, w, h, c0, r0)
    for y in range(len(g)):
        for x in range(len(g[0])):
            v = g[y][x] - 6
            if v < 0:
                continue
            c, r = v % 256, v // 256
            for name, ((c0, r0, w, h), _) in coast.items():
                if c0 <= c < c0 + w and r0 <= r < r0 + h:
                    at = (name, x - (c - c0), y - (r - r0))
                    if at not in found:
                        found.append(at)
    return sorted(found, key=lambda t: (t[2], t[1]))


# ---- the restyled kind ---------------------------------------------------------------------------
def regions(p, w, h, cls):
    """4-connected groups of pixels of one class: [(set of pixels)]."""
    seen, out = set(), []
    for y in range(h):
        for x in range(w):
            if (x, y) in seen or not cls(x, y):
                continue
            grp, stack = set(), [(x, y)]
            seen.add((x, y))
            while stack:
                q = stack.pop()
                grp.add(q)
                for d in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    n = (q[0] + d[0], q[1] + d[1])
                    if 0 <= n[0] < w and 0 <= n[1] < h and n not in seen and cls(*n):
                        seen.add(n)
                        stack.append(n)
            out.append(grp)
    return out


def restyle(name, old, scheme):
    wall, line, side, roof = map(hx, scheme)
    door, window, _ = FH.first_house()
    old = old.convert('RGBA')
    w, h = old.size
    o = old.load()
    on = lambda x, y: 0 <= x < w and 0 <= y < h and o[x, y][3] > 0
    col = lambda x, y: o[x, y][:3]
    roofs = SLATE | ROOF_PAINT.get(name, set())
    small_slate = set()
    paint = PAINT - ROOF_PAINT.get(name, set())
    # an awning: rows of many short paint stripes, kept as drawn with the fringe under them
    def stripes(y):
        st = [x for x in range(1, w) if on(x, y) and col(x, y) in paint and not (on(x - 1, y) and col(x - 1, y) in paint)]
        return len(st) >= 10 and len({b - a for a, b in zip(st, st[1:])}) == 1     # evenly spaced
    awn = [y for y in range(h) if stripes(y)]
    kept = set()
    if awn:
        xs = [x for y in awn for x in range(w) if on(x, y) and col(x, y) in paint]
        kept = {(x, y) for y in range(min(awn), max(awn) + 3) for x in range(min(xs) - 4, max(xs) + 5)}
    keptrows = {y for _, y in kept}
    # the shutters, windows and doors: paint in clusters (pieces less than 4 px apart), each widened
    # to its black frame; large ones (shop windows) stay as drawn
    rects = []
    # slate windows and doors (the shack): small slate pieces, merged, with wall either side
    pieces = [g_ for g_ in regions(o, w, h, lambda x, y: on(x, y) and col(x, y) in SLATE) if len(g_) < 300]
    cand = [[min(q[0] for q in g_), min(q[1] for q in g_), max(q[0] for q in g_), max(q[1] for q in g_), set(g_)]
            for g_ in pieces]
    joined = True
    while joined:
        joined = False
        for i in range(len(cand)):
            for j in range(i + 1, len(cand)):
                r, t = cand[i], cand[j]
                if r[0] - 3 < t[2] and t[0] - 3 < r[2] and r[1] - 3 < t[3] and t[1] - 3 < r[3]:
                    cand[i] = [min(r[0], t[0]), min(r[1], t[1]), max(r[2], t[2]), max(r[3], t[3]), r[4] | t[4]]
                    del cand[j]
                    joined = True
                    break
            if joined:
                break
    for x0, y0, x1, y1, grp in cand:
        cy = (y0 + y1) // 2
        wl = lambda xx: on(xx, cy) and col(xx, cy) in WHITE
        if x1 - x0 < 20 and y1 - y0 < 28 and (wl(x0 - 2) or wl(x0 - 3)) and (wl(x1 + 2) or wl(x1 + 3)):
            rects.append([x0, y0, x1, y1])
            small_slate.update(grp)
    for grp in regions(o, w, h, lambda x, y: on(x, y) and col(x, y) in paint and (x, y) not in kept):
        xs, ys = [q[0] for q in grp], [q[1] for q in grp]
        rects.append([min(xs), min(ys), max(xs), max(ys)])
    merged = True
    while merged:
        merged = False
        for i in range(len(rects)):
            for j in range(i + 1, len(rects)):
                r, t = rects[i], rects[j]
                if r[0] - 4 < t[2] and t[0] - 4 < r[2] and r[1] - 4 < t[3] and t[1] - 4 < r[3]:
                    rects[i] = [min(r[0], t[0]), min(r[1], t[1]), max(r[2], t[2]), max(r[3], t[3])]
                    del rects[j]
                    merged = True
                    break
            if merged:
                break
    blk = lambda x, y: on(x, y) and col(x, y) == K
    boxes = []
    for x0, y0, x1, y1 in rects:
        for _ in range(2):
            if all(blk(x0 - 1, y) for y in range(y0, y1 + 1)): x0 -= 1
            if all(blk(x1 + 1, y) for y in range(y0, y1 + 1)): x1 += 1
            if all(blk(x, y0 - 1) for x in range(x0, x1 + 1)): y0 -= 1
        bw, bh = x1 - x0 + 1, y1 - y0 + 1
        if bw <= (20 if name == 'store' else 40) and 8 <= bh <= 28:
            boxes.append((x0, y0, x1, y1, 'door' if bh >= 18 else 'window'))
    inb = lambda x, y, m: any(b[0] - m <= x <= b[2] + m and b[1] - m <= y <= b[3] + m for b in boxes)
    inbox = lambda x, y: inb(x, y, 0) or (on(x, y) and col(x, y) == K and inb(x, y, 1))
    # the walls: white boards, and the boxes, which become wall before the window goes on
    is_wall = lambda x, y: on(x, y) and (x, y) not in kept and (col(x, y) in WHITE or inbox(x, y))
    front, sidew = set(), set()
    for grp in regions(o, w, h, is_wall):
        lit = sum(1 for q in grp if col(*q) == W and not inbox(*q))
        (front if lit * 3 >= sum(1 for q in grp if not inbox(*q)) else sidew).update(grp)
    # a row's line: the old board line (c6ccda across the run) or, in a box, the row's line elsewhere
    line_rows = {}
    for x, y in front:
        if not inbox(x, y):
            line_rows.setdefault(y, []).append(col(x, y) != W)
    is_line = {y: sum(v) * 2 > len(v) for y, v in line_rows.items()}
    im = old.copy()
    p = im.load()
    for y in range(h):
        run = [x for x in range(w) if (x, y) in front]
        runs, cur = [], []
        for x in run:
            if cur and x != cur[-1] + 1:
                runs.append(cur)
                cur = []
            cur.append(x)
        if cur:
            runs.append(cur)
        for r in runs:
            a, b = r[0] - 1, r[-1] + 1                   # the outline either side
            for x in r:
                d = min(x - a, b - x)
                c = K if d == 3 and len(r) > 12 else W if d < 3 and len(r) > 12 else line if is_line.get(y) else wall
                p[x, y] = c + (255,)
    for x, y in sidew:
        p[x, y] = (K if (x + y) % 4 == 3 else side) + (255,)
    # the roof: the first house's shingles inside the old outline
    is_roof = lambda x, y: on(x, y) and col(x, y) in roofs and (x, y) not in small_slate
    near_roof = lambda x, y: any(is_roof(x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1))
    for y in range(h):
        for x in range(w):
            if is_roof(x, y) or (on(x, y) and col(x, y) == K and near_roof(x, y)
                                 and all(on(x + i, y + j) and (is_roof(x + i, y + j) or col(x + i, y + j) == K)
                                         for i in (-1, 0, 1) for j in (-1, 0, 1))):
                if all(is_roof(x + i, y + j) or (on(x + i, y + j) and col(x + i, y + j) == K)
                       for i in (-1, 0, 1) for j in (-1, 0, 1)):
                    p[x, y] = (K if gable.shingle(x, y) else roof) + (255,)
                elif is_roof(x, y):
                    p[x, y] = roof + (255,)
    # the first house's door and window, in the boxes
    for x0, y0, x1, y1, kind in boxes:
        spr = door if kind == 'door' else window
        bw = x1 - x0 + 1
        n = max(1, round(bw / (17 if kind == 'door' else 16)))
        sy = y1 - spr.height + 1 if kind == 'door' else y0 + (y1 - y0 + 1 - spr.height) // 2
        for i in range(n):
            cx = x0 + bw * (2 * i + 1) // (2 * n)
            im.alpha_composite(spr, (cx - spr.width // 2, sy))
    assert all((p[x, y][3] > 0) == on(x, y) for x in range(w) for y in range(h)), name
    return im


# ---- the porch kind ------------------------------------------------------------------------------
def porch_house(name, cells_w, scheme):
    """(image, {porch}, {gable}): the first house's roof and porch on a two-storey wall."""
    wall, line, side, roof = map(hx, scheme)
    door, window, _ = FH.first_house()
    W_px = cells_w * 16
    x0 = 6
    xc = W_px - gable.DEEP - 3
    half = (xc - x0) // 2
    rise = gable.EAVE + half + gable.DEEP + 64           # the roof's point above the wall's foot
    rows = -(-(rise + 1) // 16)
    foot = rows * 16 - 1
    base = foot - 64
    door_x = 16
    porch.PORCH[name] = (x0, xc, foot, door_x, foot - 31)
    gable.GABLE[name] = base
    im = Image.new('RGBA', (W_px, foot + 17), (0, 0, 0, 0))
    p = im.load()
    at = (x0, xc, foot, base)
    tone = {'K': K, 'W': W, 'R': roof, 'B': wall, 'L': line, 'S': side}
    for (x, y), c in gable.chimney(*at).items():
        p[x, y] = c + (255,)
    for (x, y), c in {**gable.roof(*at), **gable.side_windows(*at)}.items():
        p[x, y] = tone[c] + (255,)
    for y in range(base + 1, foot + 1):
        for x in range(x0, xc + 1):
            d = min(x - x0, xc - x)
            p[x, y] = (K if d in (0, 3) else W if d < 3 else line if y % 4 == 0 else wall) + (255,)
    im.paste(door, (door_x, foot - 15))
    ups = list(range(x0 + 14, xc - 14 - 7 + 1, 24))
    for x in ups:
        im.paste(window, (x, foot - 55))
    for x in range(door_x + 28, xc - 12 - 7 + 1, 20):
        im.paste(window, (x, foot - 15))
    for x, y in gable.windows(*at):
        im.paste(window, (x, y))
    bottom = {x: foot - max(0, x - xc) for x in range(x0, xc + gable.DEEP + 1)}
    for x, y in porch.band(name, bottom):
        if 0 <= x < W_px:
            p[x, y] = K + (255,)
    tone = {'K': K, 'g': hx('a0a0a0'), 'B': hx('b6433d'), 'R': roof, 'L': line}
    for (x, y), c in porch.parts(name)[0].items():
        if 0 <= x < W_px and (c != 'L' or p[x, y][:3] == wall):
            p[x, y] = tone[c] + (255,)
    return im, porch.PORCH[name], base


# ---- the variety -----------------------------------------------------------------------------
def plan(places, g):
    """[(variant name, type, x, y, kind, scheme index)]: a scheme for each, never a neighbour's on its
    street; the porch kind for captains and winged houses a row back from the street with a path."""
    out, last = [], {}
    used = {}
    for t, x, y in places:
        if t in LEFT_ALONE:
            continue
        street = y // 8
        prev = last.get(street)
        n = used.get(t, 0)
        k = (n * 2 + len(out)) % len(SCHEMES)
        for i in range(len(SCHEMES)):
            if (k + i) % len(SCHEMES) not in (prev, last.get(street - 1)):
                k = (k + i) % len(SCHEMES)
                break
        last[street] = k
        used[t] = n + 1
        h0 = COAST_H[t]
        kind = 'porch' if t in PORCH_TYPES and y + h0 + 1 in STREETS else 'restyled'   # a row back, a path to it
        out.append(('%s_%d' % (t, n + 1), t, x, y, kind, k))
    return out


def main():
    import overworld_style as ow
    coast = {n: v for n, v in ow.COAST.items() if '_' not in n}
    COAST_H.update({n: v[0][3] for n, v in coast.items()})
    g, _ = town_grid()
    places = placements(g, coast)
    before = Image.open(os.path.join(os.environ.get('TEMP', '/tmp'), 'm25', 'mine_pre_ent', 'tileset.png')).convert('RGBA')
    os.makedirs(OUT, exist_ok=True)
    made = []
    for vname, t, x, y, kind, k in plan(places, g):
        (c0, r0, cw, ch), _ = coast[t]
        old = before.crop((c0 * 16, r0 * 16, (c0 + cw) * 16, (r0 + ch) * 16))
        op = old.load()
        for yy in range(old.height):
            for xx in range(old.width):
                if op[xx, yy][:3] == KEY:
                    op[xx, yy] = (0, 0, 0, 0)
        if kind == 'porch':
            im, _, _ = porch_house(vname, cw, SCHEMES[k])
        else:
            im = restyle(t, old, SCHEMES[k])
        swap, pal = m25_fit.SWAP, list(m25_fit.M25_PAL)
        m25_fit.SWAP = {}                              # town 0's colours as they are: its houses keep their red
        m25_fit.M25_PAL[:] = pal + [hx(c) for sc in SCHEMES for c in sc if hx(c) not in pal]
        im = m25_fit.fit(im, 'built')                  # 4 colours to a cell, as town 0's are (tools/m25_fit.py)
        m25_fit.SWAP, m25_fit.M25_PAL[:] = swap, pal
        im.save(os.path.join(OUT, vname + '.png'))
        made.append((vname, t, x, y, kind, k, old, im))
        print(vname, kind, 'scheme', k, im.size)
    # the board: each old above its variant
    S, pad = 2, 8
    widths = [max(m[6].width, m[7].width) * S + pad for m in made]
    per = 6
    rows = [made[i:i + per] for i in range(0, len(made), per)]
    rh = [max(m[6].height + m[7].height for m in r) * S + 3 * pad for r in rows]
    board = Image.new('RGBA', (max(sum(max(m[6].width, m[7].width) * S + pad for m in r) for r in rows) + pad, sum(rh)),
                      (0x2c, 0xb8, 0x44, 255))
    yy = 0
    for r, hgt in zip(rows, rh):
        xx = pad
        for m in r:
            o2 = m[6].resize((m[6].width * S, m[6].height * S), Image.NEAREST)
            n2 = m[7].resize((m[7].width * S, m[7].height * S), Image.NEAREST)
            board.alpha_composite(o2, (xx, yy + pad))
            board.alpha_composite(n2, (xx, yy + pad * 2 + o2.height))
            xx += max(o2.width, n2.width) + pad
        yy += hgt
    board.save(os.path.join(OUT, 'board.png'))
    print('board', os.path.relpath(os.path.join(OUT, 'board.png'), ROOT))
    return made


RESTYLED_DESIGN = """\"\"\"The coastal town's {base}, restyled by tools/m25_coast.py ({vname}.png): its outline, collision
and depth those of the {base} (coast/{base}_design.py).\"\"\"
import os, runpy


def design():
    return runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), '{base}_design.py'))['design']()
"""
PORCH_DESIGN = """\"\"\"A coastal {base} as the first house: its roof and raised porch (tools/gable.py, tools/porch.py),
drawn by tools/m25_coast.py ({vname}.png); the collision and depth those of town 0's porch houses.\"\"\"
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
import gable, porch

NAME, PORCH, BASE, W = {vname!r}, {porch!r}, {gbase!r}, {w!r}


def design():
    porch.PORCH[NAME], gable.GABLE[NAME] = PORCH, BASE
    d = {{'view_w': W, 'order': ['house'], 'views': {{}}, 'pal': {{}}, 'door': [PORCH[3] // 16, PORCH[2] // 16, 1]}}
    return porch.raise_design(NAME, gable.ground(NAME, d))
"""


def pack(made):
    """{vname: (col, row)}: shelves across rows BAND."""
    at, col, row, shelf = {}, 0, BAND[0], 0
    for m in sorted(made, key=lambda m: -m[7].height):
        w, h = m[7].width // 16, m[7].height // 16
        if col + w > 256:
            col, row, shelf = 0, row + shelf, 0
        assert row + h - 1 <= BAND[1], 'the variants run past row %d' % BAND[1]
        at[m[0]] = (col, row)
        col, shelf = col + w + 1, max(shelf, h)
    return at


def install(made):
    import overworld_style as ow
    coast = {n: v for n, v in ow.COAST.items() if '_' not in n}
    at = pack(made)
    sheet = Image.open(SHEET).convert('RGBA')
    sp = sheet.load()
    for y in range(BAND[0] * 16, (BAND[1] + 1) * 16):          # the band starts empty: any old variants go
        for x in range(4096):
            sp[x, y] = KEY + (255,)
    entries = []
    for vname, t, x, y, kind, k, old, im in made:
        c, r = at[vname]
        flat = Image.new('RGBA', im.size, KEY + (255,))
        flat.alpha_composite(im)
        sheet.paste(flat, (c * 16, r * 16))
        im.save(os.path.join(COAST_DIR, vname + '.png'))
        if kind == 'porch':
            src = PORCH_DESIGN.format(base=t, vname=vname, porch=tuple(porch.PORCH[vname]), gbase=gable.GABLE[vname], w=im.width)
        else:
            src = RESTYLED_DESIGN.format(base=t, vname=vname)
        open(os.path.join(COAST_DIR, vname + '_design.py'), 'w', newline='\n').write(src)
        entries.append((vname, t, (c, r, im.width // 16, im.height // 16)))
    sheet.save(SHEET)
    with open(os.path.join(ROOT, 'tools', 'coast_variants.py'), 'w', newline='\n') as f:
        f.write('"""The coastal town\'s variants, a building each (tools/m25_coast.py writes this):\n'
                'name -> (the building it is a variant of, its block on the sheet). tools/overworld_style.py\n'
                'adds them to COAST."""\nVARIANTS = {\n')
        for vname, t, blk in entries:
            f.write('    %r: (%r, %r),\n' % (vname, t, blk))
        f.write('}\n')
    regrid(made, at, coast)


def regrid(made, at, coast):
    """town_1: each placement's cells to its variant's block; a porch house a row lower (its steps
    on its old path) and as high as it needs, over nothing but grass, trees and its own path."""
    g, (i, j) = town_grid()
    GRASS, TREE = 1, 5
    code = lambda c, r: 6 + c + 256 * r
    sheet = Image.open(SHEET).convert('RGB')
    inked = lambda c, r: any(sheet.getpixel((c * 16 + a, r * 16 + b)) != KEY for a in range(16) for b in range(16))
    for vname, t, x, y, kind, k, old, im in made:
        c0, r0, w0, h0 = coast[t][0]
        lx, ly, lw, lh, lc, lr = (x, y, w0, h0, c0, r0) if (t, x, y) not in LAID else LAID[(t, x, y)][1:]
        mine = {(lx + a, ly + b) for a in range(lw) for b in range(lh)
                if g[ly + b][lx + a] >= 6 and (g[ly + b][lx + a] - 6) % 256 - lc == a and (g[ly + b][lx + a] - 6) // 256 - lr == b}
        c, r = at[vname]
        w, h = im.width // 16, im.height // 16
        bottom = y + h0 - 1 + (1 if kind == 'porch' else 0)
        top = bottom - h + 1
        for q in mine:
            g[q[1]][q[0]] = GRASS
        for b in range(h):
            for a in range(w):
                if not inked(c + a, r + b):
                    continue
                tx, ty = x + a, top + b
                v = g[ty][tx]
                ok = (tx, ty) in mine or v in (GRASS, TREE) or (kind == 'porch' and ty == bottom)
                assert ok, '%s at %d,%d: cell %d,%d holds %d' % (vname, x, top, tx, ty, v)
                g[ty][tx] = code(c + a, r + b)
    src = open(TOWNS).read()
    body = src[i:j]
    head = body[:body.index('{', body.index('=')) + 1]
    rows = ''.join('    {' + ','.join(map(str, row)) + '},\n' for row in g).rstrip('\n')
    new = head + '\n' + rows
    open(TOWNS, 'w', newline='\n').write(src[:i] + new + src[j:])
    print('town_1: %d buildings set to their variants' % len(made))


if __name__ == '__main__':
    made = main()
    if '--install' in sys.argv:
        install(made)
