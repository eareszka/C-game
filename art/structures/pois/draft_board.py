"""One board of every PixelLab draft, 3x, named, with the try it came from.

    python art/structures/pois/draft_board.py      # -> art/structures/pois/draft_board.png
"""
import glob, os
from PIL import Image, ImageDraw
from drafts import HERE, PIECES, ROOT
Z, PAD, WIDE = 3, 10, 1500
GROUND = {3: '4edc4a', 7: '4edc4a', 15: 'a8f0bc', 16: 'a8f0bc', 17: 'a8f0bc', 23: 'f0e880', 26: 'f0e880', 27: 'f0e880',
          30: 'c6ccda', 31: 'c6ccda', 34: 'c6ccda', 36: '3e1c0e', 40: '3e1c0e'}
tiles = []
for name, place, *_ in PIECES:
    for f in sorted(glob.glob(os.path.join(ROOT, 'pixellab-out', 'poi-' + name.replace('_', '-'), 'sprites', 'v*', '*.png'))):
        im = Image.open(f).convert('RGBA')
        im = im.resize((im.width * Z, im.height * Z), Image.NEAREST)
        t = Image.new('RGBA', (max(im.width, 110), im.height + 14), '#202020')
        t.paste('#' + GROUND[place], (0, 14, t.width, t.height))
        t.alpha_composite(im, (0, 14))
        ImageDraw.Draw(t).text((2, 1), f'{place} {name} {os.path.basename(os.path.dirname(f))}', fill='white')
        tiles.append(t)
x = y = PAD; row = 0; at = []
for t in tiles:
    if x + t.width > WIDE:
        x, y, row = PAD, y + row + PAD, 0
    at.append((x, y)); x += t.width + PAD; row = max(row, t.height)
b = Image.new('RGB', (WIDE, y + row + PAD), '#404040')
for t, p in zip(tiles, at):
    b.paste(t.convert('RGB'), p)
b.save(os.path.join(HERE, 'draft_board.png')); print(len(tiles), b.size)
