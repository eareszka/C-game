"""Installs the restyled starting-island art (art/concept/restyle/v2) into the game.

    python tools/restyle_install.py            # everything below
    python tools/restyle_install.py --check    # say what would change, write nothing

Each piece is pasted over the exact sheet cells it already occupies, on the palette, with the
sheet's red key where it is transparent. No row is cleared and no table is written: the houses
keep their old silhouettes, so src/town_houses.inc and src/entrance_art.inc still hold.
The house and tree masters in art/structures/ are replaced too, so the sheet and its sources
agree. Run tools/palette_pass.py --write afterwards.
"""
import os, re, shutil, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
V2 = os.path.join(ROOT, 'art', 'concept', 'restyle', 'v2')
sys.path.insert(0, os.path.join(ROOT, 'art', 'direction'))
import fcremap

KEY = (255, 0, 0)
SHEET = os.path.join(ROOT, 'assets', 'tileset.png')
# interior id -> the house's master
HOUSE = {0: 'house0', 1: 'bookshop', 2: 'house2', 3: 'house3', 4: 'house4', 5: 'house5', 6: 'house6'}
# sheet col: (new, master). tree_a and tree_b, the first pair, were narrow and pointed: a wood
# shows only each tree's top half over the one behind, and theirs made stripes of it.
# Col 16 is the small round tree the sheet had at b75ebbb9 (the user, 2026-12-22: "the trees i had
# at the previous commit"), recoloured; it has no master of its own, and tree_three_lobe.png, the
# tall column, is no longer stamped. Col 17 is the old clumps tree in the new tones.
TREES = {16: ('tree_small', None), 17: ('tree_h', 'tree_clumps')}
# The town's street cells (cols 0-14, rows 6-10) are masks read by their two tones, and the
# game takes grass's track tones from them (build_track_textures): old tone -> new.
STREET = {(0xd7, 0xa1, 0x75): (0xe8, 0xd8, 0x80), (0x8d, 0x6b, 0x4f): (0xc0, 0xa8, 0x50)}
CELLS = {'grass': (18, 2), 'water': (14, 0)}                                   # v2/<name>.png at col,row


def town_houses():
    src = open(os.path.join(ROOT, 'src', 'town_houses.inc')).read()
    out = {}
    for m in re.finditer(r'\{\s*(\d+),\s*(\d+),\s*(\d+),\s*(\d+),[^}]*?(\d+)\s*\}', src):
        col, row, w, h, interior = (int(g) for g in m.groups())
        out[interior] = (col, row, w, h)
    return out


def paste(sheet, im, col, row):
    im = im.convert('RGBA')
    assert im.width % 16 == 0 and im.height % 16 == 0, im.size
    px, sp = im.load(), sheet.load()
    n = 0
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            c = KEY if a < 128 else ((r, g, b) if (r, g, b) in fcremap.PALETTE else tuple(fcremap.nearest((r, g, b))))
            X, Y = col * 16 + x, row * 16 + y
            if sp[X, Y][:3] != c:
                n += 1
            sp[X, Y] = c + (255,)
    return n


def main():
    check = '--check' in sys.argv
    sheet = Image.open(SHEET).convert('RGBA')
    for name, (col, row) in CELLS.items():
        print(name, paste(sheet, Image.open(os.path.join(V2, name + '.png')), col, row), 'pixels')
    sp, n = sheet.load(), 0
    for y in range(6 * 16, 11 * 16):
        for x in range(0, 15 * 16):
            if sp[x, y][:3] in STREET:
                sp[x, y] = STREET[sp[x, y][:3]] + (255,); n += 1
    print('street', n, 'pixels')
    for col, (new, master) in TREES.items():
        im = Image.open(os.path.join(V2, 'fit', new + '.png'))
        print(new, paste(sheet, im, col, 0), 'pixels')
        if not check and master:
            im.save(os.path.join(ROOT, 'art', 'structures', 'trees', master + '.png'))
    for interior, (col, row, w, h) in sorted(town_houses().items()):
        name = HOUSE[interior]
        im = Image.open(os.path.join(V2, 'fit', name + '.png'))
        assert im.size == (w * 16, h * 16), (name, im.size, w, h)
        old = Image.open(os.path.join(ROOT, 'art', 'structures', 'houses', name + '.png')).convert('RGBA')
        same = all((a[3] > 0) == (b[3] > 0) for a, b in zip(im.convert('RGBA').get_flattened_data(), old.get_flattened_data()))
        assert same, name + ': silhouette changed'
        print(name, paste(sheet, im, col, row), 'pixels')
        if not check:
            shutil.copy(os.path.join(V2, 'fit', name + '.png'), os.path.join(ROOT, 'art', 'structures', 'houses', name + '.png'))
    if not check:
        sheet.save(SHEET)
        print('wrote assets/tileset.png')


if __name__ == '__main__':
    main()
