"""The starting town's other buildings in the first house's design (the user, 2026-12-22: "match the
first houses door/window/exterior design exactly", each keeping its own colours and size).

    python tools/first_house_style.py            # write art/concept/restyle/v4/fit/ and a board
    python tools/first_house_style.py --install  # and put them in the masters and the tileset

PixelLab laid each one out from the first house (v4/pixellab/: the corner boards, the siding, the
windows, no canopy). This fits those layouts inside the old silhouettes, so collision and depth
hold (three of them a tile taller by a porch, tools/porch.py), with the first house's own pixels, read from v4/before/house0.png: its door, its window, its
side window; and its patterns: shingles, siding, corner boards, the side wall's slanting boards.
"""
import os, sys
from PIL import Image

import gable as roofs
import interior_room as IR
import porch

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
V4 = os.path.join(ROOT, 'art', 'concept', 'restyle', 'v4')
HOUSES = os.path.join(ROOT, 'art', 'structures', 'houses')
SHEET = os.path.join(ROOT, 'assets', 'tileset.png')
KEY = (255, 0, 0)


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


K, W, GREY = rgb('000000'), rgb('fcfcfc'), rgb('a0a0a0')
# name: sheet cell; the front wall's top row; the roof, the siding, the line under each board, the
# side wall; the side wall's tone as it was; the door's left edge; the windows (left, top)
STYLE = {
    'house2':   ((103, 35), 80, '107030', 'fce4a0', 'c0a850', 'c0a850', 'c0a850', 16, [(44, 96), (60, 96)]),
    'house3':   ((110, 35), 80, '595965', 'b6433d', '792727', '792727', '792727', 16, [(44, 96)]),
    'bookshop': ((116, 35), 32, 'a0a0a0', 'f8d088', 'c18a39', '815423', '815423', 48,
                 [(9, 80), (20, 80), (31, 80), (76, 80), (100, 80)]),
    'house6':   ((125, 35), 64, 'a0a0a0', 'b6433d', '792727', '792727', '792727', 16,
                 [(20, 72), (44, 72), (44, 112)]),
    'house4':   ((131, 35), 64, '0050f8', 'fcfcfc', 'a0a0a0', 'a0a0a0', 'a0a0a0', 16, [(44, 80)]),
    'house5':   ((137, 35), 64, 'b70000', 'b04800', '764c20', '764c20', '764c20', 16, [(44, 80)]),
}


# roofs that keep their old outline and gable triangle (not the first house's open edges)
OLD_EDGE = {'house3': '792727', 'house5': '815423'}     # name: its old gable's tone


def first_house():
    """(door 16x16, window 8x13, {(x, y): colour} of the near side window)."""
    im = Image.open(os.path.join(V4, 'before', 'house0.png')).convert('RGBA')
    p = im.load()
    diff = {}
    for x in range(72, 78):                      # where the side wall is not its plain slanting boards
        ys = [y for y in range(66, 84) if (p[x, y][:3] == K) != ((x + y) % 4 == 3)]
        for y in range(min(ys), max(ys) + 1) if ys else ():
            diff[(x, y)] = p[x, y][:3]
    return im.crop((32, 80, 48, 96)), im.crop((16, 80, 24, 93)), diff


def gabled(name):
    """A house with the first house's whole roof (tools/gable.py) and porch (tools/porch.py)."""
    _, _, roof, wall, line, side, _, door_x, below = STYLE[name]
    roof, wall, line, side = map(rgb, (roof, wall, line, side))
    door, window, _ = first_house()
    at = roofs.size(name)
    x0, xc, foot, base = at
    w = Image.open(os.path.join(V4, 'before', name + '.png')).width
    im = Image.new('RGBA', (w, foot + 17), (0, 0, 0, 0))
    p = im.load()
    tone = {'K': K, 'W': W, 'R': roof, 'B': wall, 'L': line, 'S': side}
    for (x, y), c in roofs.chimney(*at).items():
        p[x, y] = c + (255,)
    for (x, y), c in {**roofs.roof(*at), **roofs.side_windows(*at)}.items():
        p[x, y] = tone[c] + (255,)
    for y in range(base + 1, foot + 1):              # the front wall
        for x in range(x0, xc + 1):
            d = min(x - x0, xc - x)
            p[x, y] = (K if d in (0, 3) else W if d < 3 else line if y % 4 == 0 else wall) + (255,)
    im.paste(door, (door_x, foot - 15))
    for x, y in below + roofs.windows(*at):
        im.paste(window, (x, y))
    bottom = {x: foot - max(0, x - xc) for x in range(x0, xc + roofs.DEEP + 1)}
    for x, y in porch.band(name, bottom):
        p[x, y] = K + (255,)
    tone = {'K': K, 'g': GREY, 'B': rgb('b6433d'), 'R': roof, 'L': line}
    for (x, y), c in porch.parts(name)[0].items():
        if c != 'L' or p[x, y][:3] == wall:
            p[x, y] = tone[c] + (255,)
    return im


def fit(name, old=None, style=None, chimney_tones=()):
    """old, style: another building's picture and its STYLE row (tools/m25_houses.py); chimney_tones:
    the old colours of its chimney, kept as a chimney in the first house's bricks."""
    if old is None and name in porch.PORCH:
        return gabled(name)
    cell, top, roof, wall, line, side, was, door_x, windows = style or STYLE[name]
    roof, wall, line, side, was = map(rgb, (roof, wall, line, side, was))
    door, window, side_window = first_house()
    old = old or Image.open(os.path.join(V4, 'before', name + '.png')).convert('RGBA')
    w, h = old.size
    o = old.load()
    im = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    p = im.load()
    on = lambda x, y: 0 <= x < w and 0 <= y < h and o[x, y][3] > 0
    B = h - 1
    front = [x for x in range(w) if on(x, B)]
    x0, xc = front[0], front[-1]                 # the front wall, its corner with the side
    chimney = {(x, y) for y in range(17, 32) for x in range(27, 40) if on(x, y)} if name == 'house5' else set()
    bricks = {(x, y) for y in range(h) for x in range(w) if on(x, y) and o[x, y][:3] in map(rgb, chimney_tones)}
    if bricks:                                   # a chimney: its bricks and the outline round them, down to the roof's line
        cx0, cx1 = min(x for x, _ in bricks) - 1, max(x for x, _ in bricks) + 1
        cy0, cy1 = min(y for _, y in bricks) - 1, max(y for _, y in bricks)
        chimney = {(x, y) for y in range(cy0, cy1 + 1) for x in range(cx0, cx1 + 1) if on(x, y)}
    flat = name == 'bookshop'

    gable, left = set(), xc + 2                  # the side wall, inside its outline: up from the ground, its
    for y in range(h - 1, -1, -1):               # front edge only ever leaning back (the old roofs' dither
        tones = [x for x in range(left, w) if on(x, y) and o[x, y][:3] == was]     # held its tone too)
        if not tones:
            if gable:
                break
            continue
        if y < top:                              # (under the eave it is the wall's corner)
            left = left + 1 if flat else min(tones[0], left + 2)
        right = max(x for x in range(w) if on(x, y))
        gable |= {(x, y) for x in range(left, right)
                  if on(x, y + 1) and on(x + 1, y) and on(x, y - 1)}
    for y in range(h):
        for x in range(w):
            if not on(x, y):
                continue
            edge = not (on(x - 1, y) and on(x + 1, y) and on(x, y - 1) and on(x, y + 1))
            c = K
            if (x, y) in chimney and bricks:     # the first house's chimney bricks
                r = (y - cy0) % 8
                c = K if edge or x in (cx0, cx1) or y == cy0 or (y - cy0) % 4 == 0 or (x - cx0) % 8 == (3 if r < 4 else 7) \
                    else rgb('b6433d')
            elif (x, y) in chimney:
                c = o[x, y][:3]
                if y >= 21:                      # the first house's chimney bricks, in its own colour
                    r = y % 8
                    c = K if edge or y % 4 == 0 or (x - 27) % 8 == (3 if r < 4 else 7) else wall
                    if x >= 37:
                        c = K
            elif (x, y) in gable:
                c = K if (x + y) % 4 == 3 else side
            elif y >= top and x <= xc:
                d = min(x - x0, xc - x)
                c = K if d in (0, 3) or y == B else W if d < 3 else line if y % 4 == 0 else wall
            elif y < top and any((x - i, y + j) in gable for i, j in ((1, 0), (0, 1), (1, 1), (2, 0), (2, 1))) \
                    and not any((i, y) in gable for i in range(x, w)):
                c = K if (x + y) % 4 == 3 else side  # the side's boards run out to its edge
            elif y < top:                            # no outline: the shingles end in the open, as the first's
                near = [i for i in range(1, 5) if (x + i, y) in gable or (x + i, y + 1) in gable]
                c = (W if near[0] in (2, 3) else K) if near else K if roofs.shingle(x, y) else roof
            p[x, y] = c + (255,)

    def put(sprite, x, y):
        im.paste(sprite, (x, y))
    put(door, door_x, B - 15)
    for x, y in windows:
        put(window, x, y)
    dx, dy = xc - 71 + 4, B - 95 - 4
    dx += -(dx + dy) % 4                         # the boards run on through it
    for (x, y), c in side_window.items():
        x, y = x + dx, y + dy
        if (x, y) in gable:
            p[x, y] = (side if c == GREY else c) + (255,)
    if flat:
        for y in range(36, 45):                  # its sign, and its awning, over the first house's windows
            for x in range(30, 53):
                p[x, y] = o[x, y]
        for r in range(10):
            xl = 12 - r * 4 // 9
            for x in range(xl, xl + 32):
                edge = r in (0, 9) or x in (xl, xl + 31)
                p[x, 69 + r] = (K if edge else W if (x - xl) // 4 % 2 else rgb('b04800')) + (255,)
    if name in OLD_EDGE:                         # the roof's old outline and gable, in the new shingles
        # (the user, 2026-12-23: "fix top left area of entire roof"), read from the roof as it was
        # before the restyle (commit 4976409a), the same silhouette as v4/before without its dither
        o = Image.open(os.path.join(V4, 'old_roof', name + '.png')).convert('RGBA').load()
        was = rgb(OLD_EDGE[name])
        for y in range(top):
            for x in range(w):
                if not on(x, y) or (x, y) in chimney:
                    continue
                c = o[x, y][:3]
                near = [(x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1) if i or j]
                if c == K and any(not on(*q) or o[q][:3] == was for q in near):
                    v = K
                elif c == was:
                    v = K if (x + y) % 4 == 3 else side
                else:
                    v = K if roofs.shingle(x, y) else roof
                p[x, y] = v + (255,)
    # the silhouette is the old one, to the pixel
    assert all((p[x, y][3] > 0) == on(x, y) for x in range(w) for y in range(h)), name
    return im


ROOMS = ['room_0', 'room_0_intro', 'room_0_morning'] + ['room_%d' % i for i in range(1, 7)]
OLD_DOOR, OLD_FRAME, DOOR = rgb('94703d'), rgb('94703d'), rgb('88582b')


def room(name):
    """A room with the first house's window and door: the window drawn to the rooms' 16 pixels (its
    black surround, thick on the left, white frame, two black panes, deep sill), the door's four
    panels on the slant of the side wall (IR.door_tone), over the doorway that was there."""
    im = Image.open(os.path.join(V4, 'before', name + '.png')).convert('RGBA')
    p = im.load()
    for wx, wy in ((112, 64), (192, 64)):
        if any(p[wx + i, wy][:3] != OLD_FRAME or p[wx + i, wy + 15][:3] != OLD_FRAME for i in range(16)):
            continue
        for y in range(16):
            for x in range(16):
                white = 0 < y < 15 and x < 15 and (x == 3 or x > 3 and y in (1, 7, 13, 14) or x in (1, 2) and y == 14)
                p[wx + x, wy + y] = (W if white else K) + (255,)
    for flip in (False, True):
        at = lambda x: 318 - x if flip else x      # (a right wall's stands a pixel higher)
        if p[at(67), 135][:3] != OLD_DOOR or p[at(66), 135][:3] != K:
            continue
        for i in range(10):                      # the whole doorway (IR.door: 10 along the wall, 24 tall),
            x = 319 - (66 + i) if flip else 66 + i   # the rooms' front door in the exterior's style
            for v in range(24):
                p[x, 127 - i + v] = (K if IR.door_tone(i, v, 10, 24) == 'K' else DOOR) + (255,)
    return im


def main():
    os.makedirs(os.path.join(V4, 'fit'), exist_ok=True)
    out = {n: fit(n) for n in STYLE}
    for n, im in out.items():
        im.save(os.path.join(V4, 'fit', n + '.png'))
    show = [('house0', Image.open(os.path.join(V4, 'before', 'house0.png')).convert('RGBA'))] + list(out.items())
    board = Image.new('RGBA', (4 * 150, 2 * 150), (0x2c, 0xb8, 0x44, 255))
    for i, (n, im) in enumerate(show):
        board.alpha_composite(im, (i % 4 * 150 + 3, i // 4 * 150 + 147 - im.height))
    board.resize((board.width * 3, board.height * 3), 0).save(os.path.join(V4, 'board.png'))
    rooms = {n: room(n) for n in ROOMS}
    board = Image.new('RGB', (3 * 260, 3 * 150))
    for i, (n, im) in enumerate(rooms.items()):
        im.save(os.path.join(V4, 'fit', n + '.png'))
        seen = im.crop((0, 0, 320, 240))
        seen.alpha_composite(im.crop((320, 0, 640, 240)))
        board.paste(seen.convert('RGB').crop((32, 40, 288, 186)), (i % 3 * 260, i // 3 * 150))
    board.resize((board.width * 2, board.height * 2), 0).save(os.path.join(V4, 'rooms_board.png'))
    if '--install' not in sys.argv:
        return
    sheet = Image.open(SHEET).convert('RGBA')
    for n, im in out.items():
        col, row = STYLE[n][0]
        tile = Image.new('RGBA', im.size, KEY + (255,))
        tile.alpha_composite(im)
        sheet.paste(tile, (col * 16, row * 16))
        im.save(os.path.join(HOUSES, n + '.png'))
    sheet.save(SHEET)
    for n, im in rooms.items():
        im.save(os.path.join(ROOT, 'assets', 'interiors', n + '.png'))
    print('installed', len(out), 'buildings and', len(rooms), 'room pictures')


if __name__ == '__main__':
    main()
