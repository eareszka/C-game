"""Ieltxu, front only (all 8 views), 7 poses x 260 ms on one sheet, always LIT (it is unseen in the dark):
0-4 the breath: drawing breath, chest glowing, BEAK WIDE, held, trailing off; 5-6 the heat: wings down, WINGS THROWN OPEN.
PixelLab animate of the approved still, 2026-12-13, 2 generations: breath-a, flare-a. Colours snapped to the still's, then
the same bird lit: its night purples turned to ember reds (the old fire sheet's colours). Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
LIT = {(0, 0, 0): (0, 0, 0), (24, 18, 36): (124, 10, 27), (43, 31, 64): (182, 67, 61), (102, 75, 149): (252, 152, 56),
       (183, 0, 0): (252, 152, 56), (252, 152, 56): (250, 228, 136), (240, 188, 60): (250, 228, 136)}
def lit(im):
    out = Image.new('RGBA', im.size, (0, 0, 0, 0))
    for y in range(im.height):
        for x in range(im.width):
            c = im.getpixel((x, y))
            if c[3] >= 128: out.putpixel((x, y), LIT[min(LIT, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3])))] + (255,))
    return out
def load(run, i): return lit(Image.open(os.path.join(HERE, 'pixellab', '2026-12-13-' + run, 'f-%02d.png' % i)).convert('RGBA'))
fr = [load('breath-a', i) for i in (1, 2, 4, 6, 8)] + [load('flare-a', i) for i in (0, 5)]
def head(f, src, dx=0, dy=0):   # a clean head from another pose over a muddled one
    f.paste(src.crop((25, 12, 40, 29)), (25 + dx, 12 + dy)); return f
fr[3] = head(fr[3], fr[2]); fr[4] = head(fr[4], fr[0])
bb = [f.getbbox() for f in fr]
half = max(max(32.5 - b[0], b[2] - 32.5) for b in bb)          # centred on its beak's column, 32
box = (int(32.5 - half), min(b[1] for b in bb), int(32.5 + half), max(b[3] for b in bb))
fr = [f.crop(box) for f in fr]; w, h = fr[0].size; n = len(fr)
print('box', box, 'size', w, h)
for i, f in enumerate(fr):
    print(i, f.getbbox(), 'check', st.check(f)[1] or 'clean', 'nes', st.check_nes(f) or 'clean'); f.save(os.path.join(HERE, 'review', 'pose_%d.png' % i))
sheet = Image.new('RGBA', (w * n * 8, h), (0, 0, 0, 0))
for d in range(8):
    for i, f in enumerate(fr): sheet.paste(f, ((d * n + i) * w, 0))
sheet.save(os.path.join(HERE, '81_ieltxu.png'))
z = 6; big = []
for f in fr:
    bg = Image.new('RGBA', f.size, (0, 0, 0, 255)); bg.alpha_composite(f); big.append(bg.convert('RGB').resize((w * z, h * z), 0))
o = Image.new('RGB', (w * z * 4, h * z * 2 + 8), (90, 90, 110))
for i, f in enumerate(big): o.paste(f, (i % 4 * w * z, i // 4 * (h * z + 8)))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big[i] for i in (0, 1, 2, 3, 4, 5, 6, 5, 6)]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
