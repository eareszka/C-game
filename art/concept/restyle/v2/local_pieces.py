"""Style-sheet pieces made by exact colour changes (no generation): ground cells, room 0,
the Treesqueak, and a mock-up of the new menu window. Writes PNGs beside this file.

    python art/concept/restyle/v2/local_pieces.py
"""
import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..', '..'))


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def swap(im, table):
    im = im.convert('RGBA')
    t = {rgb(a): rgb(b) for a, b in table.items()}
    im.putdata([t.get(p[:3], p[:3]) + (p[3],) for p in im.get_flattened_data()])
    return im


GROUND = {'4edc4a': '2cb844', '00881b': '003000', '5c94fc': '0050f8'}
ROOM = {'e8e0c0': 'f8c8a0', 'c18a39': 'b04800', '94703d': '685800',     # wall, floor, floor lines
        'b6433d': 'f8c8a0', '792727': 'f8c8a0',                        # the brick wall goes plain
        '375a94': '0050f8', '84a7e9': 'fcfcfc', '815423': 'b04800', '3c2412': '685800',
        '4fa667': '2cb844', '2c6c44': '107030', 'a4aaba': 'a0a0a0'}
TREESQUEAK = {'785830': 'b04800', 'cebe82': 'f8d088', '3c2412': '685800', '4fa667': '2cb844'}


def panel(d, x, y, w, h):
    """The new window: black, a white line, a blue line inside it, stepped corners."""
    W, B, K = rgb('fcfcfc'), rgb('0050f8'), (0, 0, 0)
    d.rectangle((x - 2, y - 2, x + w + 1, y + h + 1), fill=K)
    d.rectangle((x + 2, y, x + w - 3, y + h - 1), fill=W)
    d.rectangle((x, y + 2, x + w - 1, y + h - 3), fill=W)
    d.rectangle((x + 4, y + 2, x + w - 5, y + h - 3), fill=B)
    d.rectangle((x + 2, y + 4, x + w - 3, y + h - 5), fill=B)
    d.rectangle((x + 6, y + 4, x + w - 7, y + h - 5), fill=W)
    d.rectangle((x + 4, y + 6, x + w - 5, y + h - 7), fill=W)
    d.rectangle((x + 8, y + 6, x + w - 9, y + h - 7), fill=K)
    d.rectangle((x + 6, y + 8, x + w - 7, y + h - 9), fill=K)


if __name__ == '__main__':
    sheet = Image.open(os.path.join(ROOT, 'assets', 'tileset.png'))
    for name, (cx, cy, w, h) in {'grass': (18, 2, 3, 2), 'water': (14, 0, 1, 1)}.items():
        swap(sheet.crop((cx * 16, cy * 16, (cx + w) * 16, (cy + h) * 16)), GROUND).save(os.path.join(HERE, name + '.png'))
    swap(Image.open(os.path.join(ROOT, 'assets', 'interiors', 'room_0.png')), ROOM).save(os.path.join(HERE, 'room_0.png'))
    swap(Image.open(os.path.join(ROOT, 'assets', 'enemies', '02_treesqueak.png')), TREESQUEAK).save(os.path.join(HERE, '02_treesqueak.png'))

    m = Image.new('RGB', (640, 240), rgb('2cb844'))
    d = ImageDraw.Draw(m)
    try:
        f = ImageFont.truetype(os.path.join(ROOT, 'art', 'fonts', 'Pixuf.ttf'), 16)
    except Exception:
        f = ImageFont.load_default()
    panel(d, 16, 16, 220, 120)
    for i, t in enumerate(('ITEMS', 'CRAFT', 'MAP', 'SAVE')):
        d.text((56, 34 + i * 22), t, fill=rgb('fcfcfc'), font=f)
    d.polygon([(38, 38), (38, 50), (46, 44)], fill=rgb('fcfcfc'))
    panel(d, 16, 152, 608, 76)
    d.text((40, 172), 'The door is locked.', fill=rgb('fcfcfc'), font=f)
    d.text((40, 194), 'Someone is moving inside.', fill=rgb('fcfcfc'), font=f)
    panel(d, 420, 16, 204, 56)
    d.text((444, 34), 'HP  12 / 12', fill=rgb('fcfcfc'), font=f)
    m.save(os.path.join(HERE, 'menu_mock.png'))
    print('ok')
