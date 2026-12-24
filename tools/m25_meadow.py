"""The meadow's ground cells (cols 21-23, rows 2-3 of the sheet; COVER_MEADOW in src/tilemap.cpp)
lighter, and with fewer flowers (the user, 2026-12-23: "meadows grass is too dark and blue flowers
in meadows is too common").

    python tools/m25_meadow.py

- The green: the grass's 2cb844 becomes the NES palette's light green 58d854.
- The flowers: only the clump pair (cols 21-22, row 2) keeps them, one flower instead of three. The tuft drawn on 16% of
  meadow tiles (col 23, row 2) becomes the grass's matching tuft, so flowers come in clumps only.
The result is kept as art/concept/restyle/m25/meadow.png (the cells as they are on the sheet).
Run once from the sheet as it was; a second run changes nothing.
"""
import os
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SHEET = os.path.join(ROOT, 'assets', 'tileset.png')
GRASS, LIGHT = (0x2c, 0xb8, 0x44), (0x58, 0xd8, 0x54)


def main():
    im = Image.open(SHEET).convert('RGBA')
    # the flowered tuft -> the grass block's tuft in the same role (col 20, row 2)
    im.paste(im.crop((20 * 16, 32, 21 * 16, 48)), (23 * 16, 32))
    # the clump's flowers: one left of three -- the clump's right half (col 22) is the grass's
    # (col 19) with the top-left flower of the old cell, rows 3-7 and columns 1-5, put back on it
    flower = im.crop((22 * 16 + 1, 32 + 3, 22 * 16 + 6, 32 + 8))
    im.paste(im.crop((19 * 16, 32, 20 * 16, 48)), (22 * 16, 32))
    im.paste(flower, (22 * 16 + 1, 32 + 3))
    px = im.load()
    for y in range(32, 64):
        for x in range(21 * 16, 24 * 16):
            if px[x, y][:3] == GRASS:
                px[x, y] = LIGHT + (255,)
    im.save(SHEET)
    out = os.path.join(ROOT, 'art', 'concept', 'restyle', 'm25', 'meadow.png')
    os.makedirs(os.path.dirname(out), exist_ok=True)
    im.crop((21 * 16, 32, 24 * 16, 64)).save(out)
    print('meadow cells written; kept', os.path.relpath(out, ROOT))


if __name__ == '__main__':
    main()
