"""The unique places' people, on the approved townsperson body (art/npcs/cast30_design.py):
14x20, the player's own body, black + skin + hair + cloth and nothing else.

    python art/structures/pois/poi_npcs.py     # -> npcs/<name>.png (42x80 atlas) and npcs_review.png

The PixelLab drafts of them were rejected by the user (2026-12-13: "dont match the artstyle
at all"): people are never prompted from scratch, they are built here.
"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'art', 'npcs'))
import cast30_design as cast
from cast30_design import config, frames_for
import fcremap

# name, label, head, outfit, face, hair, cloth, skin -- as cast30_design.DESIGNS
PEOPLE = [
    ('hermit', 'Hermit', 'hood', 'tunic', 'beard', '9797aa', '605028', 'd7a175'),
    ('swordsman', 'Swordsman', 'topknot', 'scarf', 'stubble', '474751', 'b70000', 'f0b890'),
    ('sculptor', 'Ice sculptor', 'beanie', 'coat', 'beard', 'fcfcfc', '785830', 'f0b890'),
    ('bather', 'Bather', 'headwrap', 'tunic', 'plain', '9797aa', 'fcfcfc', 'f0b890'),
]
DIRS = ['down'] * 3 + ['up'] * 3 + ['left'] * 3 + ['right'] * 3


def extras(name, g, d, off):
    def put(x, y, c, over=True):
        if over and g.get((x, y + off)) not in (None, 'K'):
            g[x, y + off] = c
    if name == 'hermit' and d != 'up':           # the beard hangs down onto the chest
        for x, y in {'down': [(6, 14), (7, 14), (8, 14), (7, 15)], 'left': [(5, 14), (6, 14)], 'right': [(8, 14), (9, 14)]}[d]:
            put(x, y, 'H')
    if name == 'bather':                          # in the water to the shoulders, eyes shut
        for q in [q for q in g if q[1] > 14 + off]:
            del g[q]
        for x, y in [q for q in g if q[1] == 14 + off and g[q] == 'C' or q[1] == 14 + off and g[q] == 'H']:
            g[x, y] = 'S'
        eyes = {'down': (5, 9), 'left': (5,), 'right': (9,), 'up': ()}[d]
        for x in eyes:
            for y in (10, 11, 12):
                put(x, y, 'S') if g.get((x, y + off)) != 'K' else g.__setitem__((x, y + off), 'S')
            for dx in ((-1, 0) if x == 5 else (0, 1)):
                g[x + dx + (1 if x == 5 and d == 'down' else 0) - (1 if x == 9 and d == 'down' else 0), 11 + off] = 'K'


def main():
    player = Image.open(os.path.join(ROOT, 'assets', 'player_small.png')).convert('RGBA')
    os.makedirs(os.path.join(HERE, 'npcs'), exist_ok=True)
    sheets = []
    for row in PEOPLE:
        n = config(row)
        assert all(tuple(bytes.fromhex(c)) in fcremap.PALETTE for c in n['palette'].values()), row
        sheet = Image.new('RGBA', (42, 80))
        for i, g in enumerate(frames_for(n, player)):
            if i in (8, 11):                      # a side row has two drawings; the third cell is clear
                continue
            extras(row[0], g, DIRS[i], -1 if i % 3 == 0 else 0)
            for (x, y), c in g.items():
                sheet.putpixel((i % 3 * 14 + x, i // 3 * 20 + y), tuple(bytes.fromhex(n['palette'][c])) + (255,))
        sheet.save(os.path.join(HERE, 'npcs', row[0] + '.png'))
        sheets.append(sheet)
    old = [Image.open(os.path.join(ROOT, 'assets', 'npcs', n + '.png')).convert('RGBA') for n in ('farmer', 'elder', 'woodcutter', 'watchman')]
    Z = 8
    board = Image.new('RGB', (8 * 20 * Z, 3 * 24 * Z), '#4edc4a')
    for i, s in enumerate(old + sheets):
        for r, y in enumerate((0, 60, 20)):
            f = s.crop((0, y, 14, y + 20)).resize((14 * Z, 20 * Z), Image.NEAREST)
            board.paste(f, ((i * 20 + 3) * Z, (r * 24 + 2) * Z), f)
    board.save(os.path.join(HERE, 'npcs_review.png'))


if __name__ == '__main__':
    main()
