"""The unique places' pieces made from what the game already has, no PixelLab (batch 1):
the Same Tree's trees, the chessboard, the footprints and the ice sculptor's statues.

    python art/structures/pois/poi_extra.py          # -> art/structures/pois/<name>.png

A cell takes one overlay, so a chess piece is drawn with the square it stands on and the
square its head is over already under it. SOLID gives the pixels that stand on the ground:
the piece alone, never the squares (gen_entrance_art.py reads it from <name>_feet.png).
"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, '..', '..', '..')
rgb = lambda h: tuple(int(h[i:i + 2], 16) for i in (0, 2, 4)) + (255,)
K = rgb('000000')
LIGHT, DARK = rgb('b29e5c'), rgb('785830')           # the board's squares, the sandstone's two lower tones
ICE = [rgb('dcf0ff'), rgb('84a7e9'), rgb('3e91cc')]   # ice, lit to dark
SNOW_DENT, SNOW_DEEP = rgb('a4aaba'), rgb('84a7e9')

# the story's bosses in story order (include/story.h STORY_BOSSES; the swarm has no statue):
# enemy, idle sheet, frames across, and whether it has the eight view rows (enemy_sheet_info)
R = 'assets/enemies/redraws/'
BOSSES = [(6, R + '06_wakmangganchi_aragondi.png', 8, 1), (23, 'assets/enemies/23_olgoi_khorkhoi.png', 12, 1),
          (49, R + '49_physeter.png', 8, 1), (30, 'assets/enemies/30_dajna.png', 8, 1),
          (52, R + '52_sannaja.png', 8, 1), (44, R + '44_itqiirpak.png', 24, 0),
          (98, 'assets/enemies/98_boiuna.png', 12, 1), (34, R + '34_anaye.png', 9, 1)]


def save(im, name):
    im.save(os.path.join(HERE, name + '.png'))
    print(f'{name:20} {im.size}')


def trees():
    sheet = Image.open(os.path.join(ROOT, 'assets', 'tileset.png')).convert('RGBA')
    t = sheet.crop((17 * 16, 0, 18 * 16, 32))
    p = t.load()
    for y in range(32):
        for x in range(16):
            if p[x, y][:3] == (255, 0, 0):
                p[x, y] = (0, 0, 0, 0)
    save(t, 'same_tree')
    odd = t.copy()
    q = odd.load()
    # the same tree a season on: foliage to the thatch's and wood's tones
    swap = {rgb('05c43a'): rgb('c9a433'), rgb('058f3a'): rgb('876a1f'), rgb('235436'): rgb('493712')}
    for y in range(32):
        for x in range(16):
            q[x, y] = swap.get(q[x, y], q[x, y])
    save(odd, 'odd_tree')


def chess():
    # The game lays the oblique board now (chess_oblique.py, 2026-12-15), which stands these
    # pieces on it from their _feet images; the squares are no longer laid.
    for name, c in (('square_light', LIGHT), ('square_dark', DARK)):
        save(Image.new('RGBA', (16, 16), c), name)
    # the dark side: two tones of wood and black, so a square still fits the cell's four colours
    black = {rgb('f4ce80'): rgb('785830'), rgb('b29e5c'): rgb('493712'), rgb('785830'): rgb('493712')}
    # (piece, side, foot square, square behind the head or None off the board's top edge)
    for piece, side, foot, head in (('king', 'w', DARK, LIGHT), ('king', 'b', LIGHT, None), ('rook', 'w', LIGHT, DARK),
                                    ('rook', 'w', DARK, None), ('knight', 'w', LIGHT, DARK), ('knight', 'b', DARK, LIGHT)):
        im = Image.open(os.path.join(HERE, f'chess_{piece}.png')).convert('RGBA')
        if side == 'b':
            p = im.load()
            for y in range(im.height):
                for x in range(im.width):
                    p[x, y] = black.get(p[x, y], p[x, y])
        out = Image.new('RGBA', (16, 32), (0, 0, 0, 0))
        if head:
            out.paste(head, (0, 0, 16, 16))
        out.paste(foot, (0, 16, 16, 32))
        out.alpha_composite(im)
        name = f'{piece}_{side}' + ('_edge' if head is None else '')
        save(out, name)
        im.save(os.path.join(HERE, name + '_feet.png'))


def footprints():
    # a pair of boot prints to the cell, left foot then right, going east, north-east and north
    def prints(name, at, shape):
        im = Image.new('RGBA', (16, 16), (0, 0, 0, 0))
        p = im.load()
        for ox, oy in at:
            for y, row in enumerate(shape):
                for x, c in enumerate(row):
                    if c != '.':
                        p[ox + x, oy + y] = {'s': SNOW_DENT, 'd': SNOW_DEEP}[c]
        save(im, name)
    prints('prints_e', ((1, 9), (9, 5)), ('ss.ss', 'sd.sd'))
    prints('prints_n', ((4, 9), (9, 1)), ('ss', 'sd', '..', 'sd'))
    prints('prints_ne', ((2, 9), (9, 3)), ('..ss', '..sd', 's...', 'd...'))


def statues():
    for n, (bid, path, f, rows) in enumerate(BOSSES):
        im = Image.open(os.path.join(ROOT, path)).convert('RGBA')
        im = im.crop((0, 0, im.width // f, im.height // 8 if rows else im.height))
        im = im.crop(im.getchannel('A').point(lambda v: 255 if v > 127 else 0).getbbox())
        s = min(28 / im.width, 44 / im.height)
        w, h = max(1, round(im.width * s)), max(1, round(im.height * s))
        src = im.load()
        lum, ink = {}, []
        for y in range(h):
            for x in range(w):
                px = [src[i, j] for j in range(int(y / s), max(int(y / s) + 1, min(im.height, int((y + 1) / s))))
                      for i in range(int(x / s), max(int(x / s) + 1, min(im.width, int((x + 1) / s)))) if i < im.width and j < im.height]
                solid = [c for c in px if c[3] > 127]
                if len(solid) * 5 >= len(px) * 2 and solid:
                    lum[(x, y)] = sum(0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2] for c in solid) / len(solid)
        order = sorted(lum.values())
        lo, hi = order[len(order) * 30 // 100], order[len(order) * 70 // 100]
        out = Image.new('RGBA', (32, 64), (0, 0, 0, 0))
        p = out.load()
        ped = Image.open(os.path.join(HERE, 'pedestal.png')).convert('RGBA')
        tone = {rgb('c6ccda'): ICE[0], rgb('9797aa'): ICE[1], rgb('595965'): ICE[2]}
        q = ped.load()
        for y in range(16):
            for x in range(32):
                if q[x, y][3]:
                    p[x, 48 + y] = tone.get(q[x, y], K if q[x, y] == K else ICE[1])
        ox, oy = (32 - w) // 2, 54 - h
        for (x, y) in lum:                              # the line round it, then the ice
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                if (x + dx, y + dy) not in lum and 0 <= ox + x + dx < 32 and 0 <= oy + y + dy < 64:
                    p[ox + x + dx, oy + y + dy] = K
        for (x, y), v in lum.items():
            p[ox + x, oy + y] = ICE[0] if v > hi else ICE[1] if v > lo else ICE[2]
        save(out, f'statue_{n}')


if __name__ == '__main__':
    trees()
    chess()
    footprints()
    statues()
