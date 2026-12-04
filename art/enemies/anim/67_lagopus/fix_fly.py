"""Hand fixes to the fly draft (67_lagopus_fly_draft1.png, kept): the wings-down pose's tail moved to the left like
the other poses, and the idle's belly marks put on all four. Writes 67_lagopus_fly_fixed.png and review/fly_*_fixed.*.
Not installed: awaiting the user's approval.  Run: python -B fix_fly.py"""
import os, sys
from PIL import Image
import build as b                                   # its gif() and the style checker
H = b.HERE; rv = os.path.join(H, 'review')
src = Image.open(os.path.join(H, '67_lagopus_fly_draft1.png')).convert('RGBA')
fr = [src.crop((k * 52, 0, k * 52 + 52, 43)) for k in range(4)]
E_ = (198, 204, 218, 255); W = (252, 252, 252, 255); NO = (0, 0, 0, 0)
# the right-hand tail of the wings-down pose, taken off (row: first col, last col)
for y, (x0, x1) in {30: (35, 35), 31: (34, 36), 32: (34, 37), 33: (33, 40), 34: (32, 40), 35: (32, 40)}.items():
    for x in range(x0, x1 + 1): fr[2].putpixel((x, y), NO)
# pose 1's tail, behind the body and the wing
for y in range(29, 36):
    for x in range(9, 20):
        c = fr[1].getpixel((x, y))
        if c[3] and not fr[2].getpixel((x, y))[3]: fr[2].putpixel((x, y), c)
# belly marks, the idle's shallow U: (left col, row, width)
for f in fr:
    for x, y in ((19, 22), (25, 22), (22, 25)):
        for dx, dy in ((0, 0), (4, 0), (1, 1), (2, 1), (3, 1)):
            if f.getpixel((x + dx, y + dy)) == W: f.putpixel((x + dx, y + dy), E_)
for k, f in enumerate(fr):
    (_, bad), nes = b.st.check(f), b.st.check_nes(f)
    print('fly', k, f.getbbox(), 'check', bad or 'clean', 'nes', nes or 'clean')
sheet = Image.new('RGBA', (52 * 32, 43), NO)
for d in range(8):
    for k, f in enumerate(fr): sheet.paste(f, ((d * 4 + k) * 52, 0))
sheet.save(os.path.join(H, '67_lagopus_fly_fixed.png'))
b.gif(fr, os.path.join(rv, 'fly_260_fixed.gif'))
board = Image.new('RGBA', (4 * 52 * 4 + 24, 43 * 4), (0, 0, 0, 255))
for k, f in enumerate(fr): board.alpha_composite(f.resize((208, 172), 0), (k * 216, 0))
board.save(os.path.join(rv, 'fly_board_fixed.png'))
