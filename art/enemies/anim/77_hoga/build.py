"""Hoga, front only (all 8 views), 5 poses x 260 ms: rest, opening, BELLOW (pose 2), closing, settling. PixelLab
animate_image of the approved still (pixellab/still_pad.png), 2026-12-03, run bellow-a. Colours snapped to the still's.
Not installed: awaiting the user's approval. Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
STILL = Image.open(os.path.join(HERE, 'still_50x36.png')).convert('RGBA')
KEYS = sorted({c[:3] for c in STILL.getdata() if c[3]})
def snap(im):
    out = Image.new('RGBA', im.size, (0, 0, 0, 0))
    for y in range(im.height):
        for x in range(im.width):
            c = im.getpixel((x, y))
            if c[3] >= 128: out.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,))
    return out
full = [snap(Image.open(os.path.join(HERE, 'pixellab/2026-12-03-bellow-a/f-0%d.png' % i)).convert('RGBA')) for i in (0, 2, 4, 6, 7)]
bb = [f.getbbox() for f in full]
box = (min(b[0] for b in bb), min(b[1] for b in bb), max(b[2] for b in bb), max(b[3] for b in bb))
fr = [f.crop(box) for f in full]; w, h = fr[0].size
print('box in the 64x52 canvas', box, 'size', w, h)
for i, f in enumerate(fr):
    (_, bad), nes = st.check(f), st.check_nes(f)
    cream = [(x, y) for y in range(h // 2) for x in range(w) if f.getpixel((x, y))[:3] == (232, 224, 192) and f.getpixel((x, y))[3]]
    L = min((p for p in cream if p[0] < w * 0.65), key=lambda p: p[1], default=None); R = min((p for p in cream if p[0] > w * 0.75), key=lambda p: p[1], default=None)
    mouth = [(x, y) for y in range(int(h * .6), h) for x in range(int(w * .55), int(w * .88)) if f.getpixel((x, y))[3] and sum(f.getpixel((x, y))[:3]) < 30]
    print(i, f.getbbox(), 'horns', L, R, 'check', bad or 'clean', 'nes', nes or 'clean')
sheet = Image.new('RGBA', (w * 40, h), (0, 0, 0, 0))
for d in range(8):
    for i, f in enumerate(fr): sheet.paste(f, ((d * 5 + i) * w, 0))
sheet.save(os.path.join(HERE, '77_hoga_bellow.png'))
z = 5; big = []
for f in fr:
    bg = Image.new('RGBA', f.size, (0, 0, 0, 255)); bg.alpha_composite(f); big.append(bg.convert('RGB').resize((w * z, h * z), 0))
rv = os.path.join(HERE, 'review')
big[0].save(os.path.join(rv, 'bellow_260.gif'), save_all=True, append_images=big[1:], duration=260, loop=0, optimize=False)
o = Image.new('RGB', (w * z * 5, h * z))
for i, f in enumerate(big): o.paste(f, (i * w * z, 0))
o.save(os.path.join(rv, 'board.png'))
