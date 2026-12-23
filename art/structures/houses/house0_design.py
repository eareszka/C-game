"""Native-pixel spawn house. The PNG export supplies the art for the sheet and depth map."""
import json
import sys
from pathlib import Path

from PIL import Image

PAL = {'K': '000000', 'B': 'fcfcfc', 'S': '606060', 'M': 'e8e0c0',
       'R': 'a0a0a0', 'C': 'b6433d', 'D': '685018'}


def design():
    image = Image.open(Path(__file__).with_name('house0.png')).convert('RGBA')
    w, h = image.size
    letters = {bytes.fromhex(value): key for key, value in PAL.items()}
    rows, foot, depth = [], [], []
    for y in range(h):
        row, solid, ground = [], [], []
        for x in range(w):
            r, g, b, a = image.getpixel((x, y))
            # The porch is 64 pixels across, then recedes one row per column.
            front = h - 1 - max(0, x - 63)
            back = h - 1 - min(32, x)
            row.append(letters[bytes((r, g, b))] if a else '.')
            blocked = back <= y <= front
            wall_base = 95 - max(0, x - 71)
            draw_base = min(front, wall_base)
            if 96 <= y <= 103:
                # The planks run between the two diagonal rims of the deck.
                left = 103 - y
                if x == left:
                    blocked = True
                elif left < x < left + 64:
                    blocked = False
            elif 104 <= y <= 111:
                # Each tread is twelve pixels wide, offset left on the descent.
                left = 28 if y <= 106 else 26 if y <= 109 else 24
                # On some rows the stone comes a pixel further in on the right,
                # as the sheet (assets/tileset.png) draws it.
                blocked = x < left or x >= left + (11 if y in (105, 106) else 12)
            elif y == 95 and 8 <= x <= 71:
                # The front wall's foot, right to its left corner: the deck ends here.
                blocked = True
            solid.append('#' if a and blocked else '.')
            ground.append(max(y, draw_base) if a else -1)
        rows.append(''.join(row))
        foot.append(''.join(solid))
        depth.append(ground)
    return {'pal': PAL, 'view_w': w, 'order': ['house'], 'views': {'house': rows},
            'depth': {'footy': depth, 'foot': foot, 'way': ['.' * w for _ in range(h)]},
            'door': [2, 5, 1]}


if __name__ == '__main__':
    with open(sys.argv[1], 'w') as output:
        json.dump(design(), output)
