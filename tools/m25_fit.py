"""Put an overworld piece in the restyle's style, keeping its drawing (art/direction/MOTHER25_STYLE.md).

    python tools/m25_fit.py board props            # before/after under art/concept/restyle/m25/props/
    python tools/m25_fit.py apply props            # fit the masters in place (old ones kept in %TEMP%/m25/masters)
    python tools/m25_fit.py file <png> object|built [x y w h]   # one master, or one box of it

The rules, from the reference and the NES guides (a sprite palette is three colours and clear; a
background shares four colours across a 16x16 area; shading is dither, never another tone):
  object  the whole sprite in at most three colours and black, its outline black
  built   at most three colours and black in every 16x16 cell
Colours come from M25_PAL: the restyle block measured from the reference, then the NES palette the
guides use. The approved material swaps come first (stone to the cave's greys, the graveyard's wood
and brick), so a stone stays the same grey everywhere. A tone with no near colour is the nearest
colour checkered with black. Alpha is never touched: feet, depth and collision stay the same.
"""
import os, shutil, sys
from collections import Counter
from itertools import combinations
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
hx = lambda h: tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))
K = (0, 0, 0)
lum = lambda c: 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]
dist = lambda a, b: 3 * (a[0] - b[0]) ** 2 + 4 * (a[1] - b[1]) ** 2 + 2 * (a[2] - b[2]) ** 2

# The restyle's block (game_palette.gpl), the start town's door and red brick.
RESTYLE = ['2cb844', '003000', '107030', 'e8d880', 'c0a850', '0050f8', '685800', 'f8c8a0', 'b04800',
           'f8d088', 'a0a0a0', '606060', 'fcfcfc', '88582b', 'b70000']
# The NES (2C02) palette the guides publish, without its greys (the restyle's greys stand for them)
# and without its near-white (fcfcfc is the game's white).
NES = ['0000fc', '0000bc', '4428bc', '940084', 'a80020', 'a81000', '881400', '503000', '007800', '006800',
       '005800', '004058', '0078f8', '0058f8', '6844fc', 'd800cc', 'e40058', 'f83800', 'e45c10', 'ac7c00',
       '00b800', '00a800', '00a844', '008888', '3cbcfc', '6888fc', '9878f8', 'f878f8', 'f85898', 'f87858',
       'fca044', 'f8b800', 'b8f818', '58d854', '58f898', '00e8d8', 'a4e4fc', 'b8b8f8', 'd8b8f8', 'f8b8f8',
       'f8a4c0', 'f0d0b0', 'fce0a8', 'f8d878', 'd8f878', 'b8f8b8', 'b8f8d8', '00fcfc', 'f8d8f8']
M25_PAL = [hx(h) for h in RESTYLE + NES]

# Swaps the user approved on 2026-12-23: every stone the cave's greys, wood and brick the graveyard's.
SWAP = {**{hx(a): hx(b) for a, b in {
    'c6ccda': 'fcfcfc', 'bcbeca': 'fcfcfc', '9797aa': 'a0a0a0', '848694': 'a0a0a0', '595965': '606060',
    '474751': '606060', '59596a': '606060',
    '967448': 'c0a850', '785830': '88582b', '493712': '685800',
    'b6433d': 'b04800', '792727': 'b70000', '5d1e1f': 'b70000', '531b1c': '000000'}.items()}}

# Colours a piece keeps exactly: The Blank's missing-texture magenta (game_palette.gpl).
EXACT = {hx('f800f8')}

# The desert's sandstone (interior_style MATERIALS): pale gold, its shade, and wood's light as its dark.
SANDSTONE = {hx('f4ce80'): hx('f8d088'), hx('b29e5c'): hx('c0a850')}


def _opts(keep):
    """each kept colour flat, or checkered with black (the style's only shading)."""
    return [(b, False, b) for b in keep] + [(b, True, tuple(v // 2 for v in b)) for b in keep]


def _score(o, c):
    return 2 * (lum(o[2]) - lum(c)) ** 2 + dist(o[2], c)


def _choose(ink, most, pool=None):
    """the `most` colours of pool (default M25_PAL) that draw ink with the least error."""
    pool = pool or M25_PAL
    uniq = Counter(ink)
    near = Counter()
    for c, n in uniq.items():
        near[min(pool, key=lambda q: dist(q, c))] += n
    cand = [c for c, _ in near.most_common(9) if c != K]
    if len(cand) <= most:
        return cand
    best, err = cand[:most], None
    for combo in combinations(cand, most):
        e = sum(n * min(_score((b, False, b), c) for b in combo) for c, n in uniq.items())
        if err is None or e < err:
            best, err = list(combo), e
    return best


def fit(im, kind):
    """im (RGBA) fitted; alpha kept exactly."""
    im = im.convert('RGBA')
    w, h = im.size
    p = im.load()
    mask = {(x, y) for y in range(h) for x in range(w) if p[x, y][3]}
    if not mask:
        return im.copy()
    edge = {q for q in mask if any((q[0] + dx, q[1] + dy) not in mask for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))}
    swap = SWAP
    if any(p[c][:3] in SANDSTONE for c in mask):     # sandstone's dark is wood's light: here it is the dark
        swap = {**SWAP, **SANDSTONE, hx('967448'): hx('88582b')}
    src = {q: swap.get(p[q][:3], p[q][:3]) for q in mask}
    dark = lambda c: lum(c) < 40
    # an object's silhouette is outlined black -- unless the drawing has no line (steam, a glow):
    # then its edge keeps its colour
    outline = kind == 'object' and sum(dark(src[q]) for q in edge) >= len(edge) // 2
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    q = out.load()

    def paint(cells, keep):
        memo, opts = {}, _opts(keep)
        for x, y in cells:
            c, a = src[(x, y)], p[x, y][3]
            if c in EXACT:                                  # drawn only as itself
                q[x, y] = c + (a,)
                continue
            if dark(c) or not keep or (outline and (x, y) in edge):
                q[x, y] = K + (a,)
                continue
            b, dith, _ = memo.setdefault(c, min(opts, key=lambda o: _score(o, c)))
            q[x, y] = (K if dith and (x + y) % 2 else b) + (a,)

    ink = [src[c] for c in mask if not dark(src[c]) and src[c] not in EXACT]
    if kind == 'object':
        paint(mask, _choose(ink, 3))
    else:
        pool = _choose(ink, 8)           # the piece's colours, so neighbouring cells agree
        cells = {}
        for c in mask:
            cells.setdefault((c[0] // 16, c[1] // 16), []).append(c)
        for cell in cells.values():
            paint(cell, _choose([src[c] for c in cell if not dark(src[c]) and src[c] not in EXACT], 3, pool))
    return out


def components(im, gap=1):
    """bounding boxes (x, y, w, h) of im's separate things: 8-connected opaque pixels, joined
    when they come within gap pixels of each other."""
    a = im.getchannel('A').load()
    w, h = im.size
    seen, out = set(), []
    for y0 in range(h):
        for x0 in range(w):
            if not a[x0, y0] or (x0, y0) in seen:
                continue
            stack, xs, ys = [(x0, y0)], [], []
            seen.add((x0, y0))
            while stack:
                x, y = stack.pop()
                xs.append(x); ys.append(y)
                for dy in range(-1 - gap, 2 + gap):
                    for dx in range(-1 - gap, 2 + gap):
                        q = (x + dx, y + dy)
                        if 0 <= q[0] < w and 0 <= q[1] < h and q not in seen and a[q]:
                            seen.add(q); stack.append(q)
            out.append((min(xs), min(ys), max(xs) - min(xs) + 1, max(ys) - min(ys) + 1))
    return out


def auto_boxes(im):
    """[(box, kind)]: each thing in im, an object if under six cells' area, else built. A built
    thing's box is snapped out to the 16-px grid so its cells are the sheet's cells."""
    out = []
    for x, y, w, h in components(im):
        if w * h < 6 * 256:
            out.append(((x, y, w, h), 'object'))
        else:
            x0, y0 = x // 16 * 16, y // 16 * 16
            out.append(((x0, y0, min(im.width, -(-(x + w) // 16) * 16) - x0, min(im.height, -(-(y + h) // 16) * 16) - y0), 'built'))
    return out


def fit_file(path, kind, boxes=None, out=None):
    """Fit boxes [(x, y, w, h)] of the master at path (default: the whole image); write to out
    (default: path). Returns the fitted image."""
    im = Image.open(path).convert('RGBA')
    res = im.copy()
    jobs = auto_boxes(im) if kind == 'auto' else [(b, kind) for b in boxes or [(0, 0, im.width, im.height)]]
    for (x, y, w, h), k in jobs:
        piece = fit(im.crop((x, y, x + w, y + h)), k)
        res.paste(piece, (x, y), piece.getchannel('A').point(lambda v: 255 if v else 0))
    assert list(res.getchannel('A').getdata()) == list(im.getchannel('A').getdata()), path
    res.save(out or path)
    return res


# ---- families -------------------------------------------------------------------------------
def props_family():
    """[(master path, kind, [boxes])] for every biome prop (art/structures/props/props.py)."""
    sys.path.insert(0, os.path.join(ROOT, 'art', 'structures', 'props'))
    import props as pt
    by = {}
    for name, path, x, w, h, frames, *_rest in pt.PROPS:
        stand = _rest[5]
        kind = 'built' if stand == 'built' or w * h >= 6 else 'object'
        f = os.path.join(ROOT, 'art', 'structures', 'props', path)
        by.setdefault(f, ['object', []])
        if kind == 'built':
            by[f][0] = 'built'
        by[f][1] += [(x + i * w * 16, 0, w * 16, h * 16) for i in range(frames)]
    return [(f, k, b) for f, (k, b) in by.items()]


def _gea():
    sys.path.insert(0, os.path.join(ROOT, 'art', 'structures'))
    argv, sys.argv = sys.argv, ['gen_entrance_art']
    import gen_entrance_art as g
    sys.argv = argv
    return g


def placed_family(name):
    """[(master path, col, row)] of a band whose masters are laid whole at a cell."""
    g = _gea()
    here = os.path.join(ROOT, 'art', 'structures')
    if name == 'landmarks':
        return [(os.path.join(here, p), c, r) for _, _, p, c, r in g.LANDMARKS] + \
               [(os.path.join(here, p), c, r) for p, c, r in (g.CHEST, g.NODES)]
    if name == 'pois':
        return [(os.path.join(here, 'pois', n + '.png'), c, r) for n, _, _, _, c, r in g.poi_blocks()]
    if name == 'villages':
        return [(os.path.join(here, p), c, r) for _, p, c, r in g.VILLAGES]
    if name == 'xuelin':
        return [(os.path.join(here, p), c, r) for p, c, r in g.XUELIN]
    raise KeyError(name)


# Already approved this session, so left as they are: the graveyard's mausoleum.
SHEET_SKIP = {'DUNGEON_ENT_GRAVEYARD_LG'}


def sheet_regions(name):
    """[(master path, mx, my, w, h, col, row)]: art whose sheet cells are written by no band of
    their own -- the dungeon entrances (written only by --stamp, the whole band) and the coastal
    town (edited on the sheet by hand)."""
    g = _gea()
    here = os.path.join(ROOT, 'art', 'structures')
    if name == 'entrances':
        bl = g.blocks()
        return [(os.path.join(here, path), x, y, w, h, b[3], b[4])
                for (t, size, biome, path, x, y, w, h), b in zip(g.ART, bl) if t not in SHEET_SKIP]
    if name == 'coast':
        out = []
        for path, c, r in g.COAST:
            im = Image.open(os.path.join(here, path))
            out.append((os.path.join(here, path), 0, 0, im.width, im.height, c, r))
        return out
    raise KeyError(name)


def sheet_fit(regions, write=True):
    """Fit each region where it lies on the sheet (the sheet is the art), and put the result in
    its master too where the master's clear agrees. Returns [(old, new)] for a board."""
    path = os.path.join(ROOT, 'assets', 'tileset.png')
    sheet = Image.open(path).convert('RGBA')
    pics = []
    for mpath, mx, my, w, h, col, row in regions:
        box = (col * 16, row * 16, col * 16 + w, row * 16 + h)
        cut = sheet.crop(box)
        old = Image.new('RGBA', cut.size, (0, 0, 0, 0))
        cp, op = cut.load(), old.load()
        for y in range(h):
            for x in range(w):
                if cp[x, y][:3] != (255, 0, 0):
                    op[x, y] = cp[x, y][:3] + (255,)
        new = old.copy()
        for (x, y, bw, bh), k in auto_boxes(old):
            piece = fit(old.crop((x, y, x + bw, y + bh)), k)
            new.paste(piece, (x, y), piece.getchannel('A').point(lambda v: 255 if v else 0))
        pics.append((old, new))
        if not write:
            continue
        keyed = Image.new('RGBA', new.size, (255, 0, 0, 255))
        keyed.alpha_composite(new)
        sheet.paste(keyed, box[:2])
        m = Image.open(mpath).convert('RGBA')
        mp, np_ = m.load(), new.load()
        if all((mp[mx + x, my + y][3] > 0) == (np_[x, y][3] > 0) for y in range(h) for x in range(w)):
            for y in range(h):
                for x in range(w):
                    if np_[x, y][3]:
                        mp[mx + x, my + y] = np_[x, y][:3] + (mp[mx + x, my + y][3],)
            m.save(mpath)
        else:
            print('  master not updated (its clear differs from the sheet):', os.path.relpath(mpath, ROOT))
    if write:
        sheet.save(path)
    return pics


def sync(entries):
    """Copy the sheet's pixels into each master laid at (col, row), where the sheet was recoloured
    and the master was not. Clear and drawn must agree; a master that does not is left alone."""
    sheet = Image.open(os.path.join(ROOT, 'assets', 'tileset.png')).convert('RGB')
    total = 0
    for path, col, row in entries:
        m = Image.open(path).convert('RGBA')
        cell = sheet.crop((col * 16, row * 16, col * 16 + m.width, row * 16 + m.height)).load()
        mp, n, bad = m.load(), 0, 0
        for y in range(m.height):
            for x in range(m.width):
                a, c = mp[x, y], cell[x, y]
                if (a[3] > 0) != (c != (255, 0, 0)):
                    bad += 1
                elif a[3] and a[:3] != c:
                    mp[x, y] = c + (a[3],); n += 1
        if bad:
            print('  not synced (clear differs at %d px):' % bad, os.path.relpath(path, ROOT))
        elif n:
            m.save(path); total += n
    print('synced', total, 'px from the sheet')


FAMILIES = {'props': props_family,
            'landmarks': lambda: [(f, 'auto', None) for f, _, _ in placed_family('landmarks')],
            'pois': lambda: [(f, 'auto', None) for f, _, _ in placed_family('pois')],
            'villages': lambda: [(f, 'auto', None) for f, _, _ in placed_family('villages')],
            'xuelin': lambda: [(f, 'auto', None) for f, _, _ in placed_family('xuelin')]}


def board(rows, out, pics=None):
    """old above new, each piece at 3x, on the grass."""
    S, pad = 3, 6
    pics = list(pics or [])
    for f, kind, boxes in rows:
        old = Image.open(f).convert('RGBA')
        if kind == 'auto':
            tmp = os.path.join(os.environ.get('TEMP', '/tmp'), 'm25', '_board.png')
            pics.append((old, fit_file(f, 'auto', out=tmp)))
            continue
        for x, y, w, h in boxes[:1]:
            o = old.crop((x, y, x + w, y + h))
            pics.append((o, fit(o, kind)))
    width = 1400
    x = y = pad
    rowh = 0
    placed = []
    for o, n in pics:
        w, h = o.width * S, o.height * S * 2 + 2
        if x + w > width:
            x, y, rowh = pad, y + rowh + pad, 0
        placed.append((o, n, x, y))
        x += w + pad
        rowh = max(rowh, h)
    sheet = Image.new('RGBA', (width, y + rowh + pad), hx('2cb844') + (255,))
    for o, n, x, y in placed:
        for im, dy in ((o, 0), (n, o.height * S + 2)):
            big = im.resize((im.width * S, im.height * S), Image.NEAREST)
            sheet.alpha_composite(big, (x, y + dy))
    os.makedirs(os.path.dirname(out), exist_ok=True)
    sheet.save(out)
    print('wrote', os.path.relpath(out, ROOT), len(pics), 'pieces')


def main():
    cmd, rest = sys.argv[1], sys.argv[2:]
    if cmd == 'file':
        boxes = [tuple(map(int, rest[2:6]))] if len(rest) >= 6 else None
        fit_file(rest[0], rest[1], boxes)
        return
    if rest[0] in ('entrances', 'coast'):
        out = os.path.join(ROOT, 'art', 'concept', 'restyle', 'm25', rest[0], 'board.png')
        pics = sheet_fit(sheet_regions(rest[0]), write=(cmd == 'apply'))
        if cmd == 'board':
            board([], out, pics)
        else:
            print('fitted', len(pics), 'regions on the sheet')
        return
    if cmd == 'sync':
        sync(placed_family(rest[0]))
        return
    rows = FAMILIES[rest[0]]()
    if cmd == 'board':
        board(rows, os.path.join(ROOT, 'art', 'concept', 'restyle', 'm25', rest[0], 'board.png'))
    elif cmd == 'apply':
        keep = os.path.join(os.environ.get('TEMP', '/tmp'), 'm25', 'masters')
        for f, kind, boxes in rows:
            dst = os.path.join(keep, os.path.relpath(f, ROOT))
            if not os.path.exists(dst):              # the very first master is the one kept
                os.makedirs(os.path.dirname(dst), exist_ok=True)
                shutil.copy(f, dst)
            fit_file(dst, kind, boxes, out=f)        # always from the kept original: re-running is safe
        print('fitted', len(rows), 'masters')


if __name__ == '__main__':
    main()
