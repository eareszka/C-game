"""Lagopus fly sheet, legs tucked (PixelLab, 2026-12-03): tucked_key_c.png = mid_hang.png edited by edit_image_pixen;
wings-up from run f (last-frame-pinned), mid/down/mid from run e (animate_image of the key). Snapped to the still's colours.
Not installed: awaiting the user's approval. Run: python -B build_fly2.py"""
import os
from PIL import Image
import build as b
P = os.path.join(b.HERE, 'pixellab'); rv = os.path.join(b.HERE, 'review')
SRC = ['2026-12-03-tucked-key-c-fly-f/ff-02.png', '2026-12-03-tucked-key-c-fly-e/fe-03.png',
       '2026-12-03-tucked-key-c-fly-e/fe-05.png', '2026-12-03-tucked-key-c-fly-e/fe-08.png']   # up, mid, down, mid
full = [b.snap(Image.open(os.path.join(P, s)).convert('RGBA')) for s in SRC]
for f in full:                                                  # line the bodies up: comb bottom row equal, column centre equal
    pass
def head(f):
    red = [(x, y) for y in range(f.height) for x in range(f.width) if f.getpixel((x, y))[3] and f.getpixel((x, y))[0] > 100 and f.getpixel((x, y))[1] < 90 and f.getpixel((x, y))[2] < 90]
    return sum(x for x, _ in red) / len(red), min(y for _, y in red)
hx, hy = head(full[1])
al = []
for f in full:
    x, y = head(f); g = Image.new('RGBA', f.size, (0, 0, 0, 0)); g.paste(f, (round(hx - x), round(hy - y))); al.append(g)
bb = [min(g.getbbox()[0] for g in al), min(g.getbbox()[1] for g in al), max(g.getbbox()[2] for g in al), max(g.getbbox()[3] for g in al)]
fr = [g.crop(tuple(bb)) for g in al]
for k, f in enumerate(fr):
    (_, bad), nes = b.st.check(f), b.st.check_nes(f)
    print('fly2', k, f.size, f.getbbox(), 'check', bad or 'clean', 'nes', nes or 'clean')
w, h = fr[0].size
sheet = Image.new('RGBA', (w * 32, h), (0, 0, 0, 0))
for d in range(8):
    for k, f in enumerate(fr): sheet.paste(f, ((d * 4 + k) * w, 0))
sheet.save(os.path.join(b.HERE, '67_lagopus_fly2.png'))
b.gif(fr, os.path.join(rv, 'fly2_260.gif'), z=4)
board = Image.new('RGBA', (4 * w * 4 + 24, h * 4), (0, 0, 0, 255))
for k, f in enumerate(fr): board.alpha_composite(f.resize((w * 4, h * 4), 0), (k * (w * 4 + 8), 0))
board.save(os.path.join(rv, 'fly2_board.png'))
