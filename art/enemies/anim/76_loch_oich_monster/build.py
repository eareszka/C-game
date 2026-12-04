"""Loch Oich Monster, front only (all 8 views), 3 poses x 260 ms. PixelLab animate_image of the approved still
(pixellab/still_pad.png), 2026-12-03. Bark: rest, mouth open (pose 1), settle. Swim: the same beats, humps rolling.
Colours snapped to the still's. Not installed: awaiting the user's approval. Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
STILL = Image.open(os.path.join(HERE, 'still_53x51.png')).convert('RGBA')
KEYS = sorted({c[:3] for c in STILL.getdata() if c[3]})
P = '2026-12-03-'
SETS = {'bark': ['bark-a/f-00', 'bark-a/f-04', 'bark-a/f-07'], 'swim': ['swim-b/f-00', 'swim-c/f-02', 'swim-b/f-02']}
def snap(im):
    out = Image.new('RGBA', im.size, (0, 0, 0, 0))
    for y in range(im.height):
        for x in range(im.width):
            c = im.getpixel((x, y))
            if c[3] >= 128: out.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,))
    return out
full = {k: [snap(Image.open(os.path.join(HERE, 'pixellab', P + f + '.png')).convert('RGBA')) for f in v] for k, v in SETS.items()}
boxes = [f.getbbox() for v in full.values() for f in v]
box = (min(b[0] for b in boxes), min(b[1] for b in boxes), max(b[2] for b in boxes), max(b[3] for b in boxes))
print('frame box in the 64x60 canvas', box, 'size', box[2] - box[0], box[3] - box[1])
z = 5; rows = []
for k, v in full.items():
    fr = [f.crop(box) for f in v]; w, h = fr[0].size
    for i, f in enumerate(fr):
        (_, bad), nes = st.check(f), st.check_nes(f)
        print(k, i, f.getbbox(), 'check', bad or 'clean', 'nes', nes or 'clean')
    sheet = Image.new('RGBA', (w * 24, h), (0, 0, 0, 0))
    for d in range(8):
        for i, f in enumerate(fr): sheet.paste(f, ((d * 3 + i) * w, 0))
    sheet.save(os.path.join(HERE, '76_loch_oich_%s.png' % k))
    big = []
    for f in fr:
        bg = Image.new('RGBA', f.size, (0, 0, 0, 255)); bg.alpha_composite(f); big.append(bg.convert('RGB').resize((w * z, h * z), 0))
    big[0].save(os.path.join(HERE, 'review', k + '_260.gif'), save_all=True, append_images=big[1:], duration=260, loop=0, optimize=False)
    rows.append(big)
W, H = rows[0][0].size; o = Image.new('RGB', (W * 3, H * 2))
for r, b in enumerate(rows):
    for i, f in enumerate(b): o.paste(f, (i * W, r * H))
o.save(os.path.join(HERE, 'review', 'board.png'))
