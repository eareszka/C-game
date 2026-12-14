"""Tse'nagahi, 260 ms a pose, every frame the old sheet's 46x43 with the rock on the same spot. Main sheet (front only, all 8 views),
7 poses, sitting: 0 rest, 1 eyes lighting, 2 EYES LIT (the glyphs), 3 dimming, 4 mouth opening, 5 MOUTH WIDE (the chips), 6 shutting.
Roll sheet (alt), 4 views (diagonals take the side), 7 poses: 0-3 the roll, one full turn; 4 LANDED, squashed, 5 springing back, 6 rest.
All from the approved stills: the side view turned by quarters, the front and back views with its top and base drawn by hand between
them. Only the open mouths are PixelLab's (face-a; 3 generations, 2026-12-13; its two rolls melted the rock and are not used).
Run: python -B build.py"""
import os, sys, math
from PIL import Image, ImageOps
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, H, GROUND, CX, CLEAR = 46, 43, 38, 23, (0, 0, 0, 0)
K, DARK, RED, TAN, PEACH, CREAM = (0, 0, 0, 255), (121, 39, 39, 255), (182, 67, 61, 255), (215, 161, 117, 255), (240, 184, 144, 255), (232, 224, 192, 255)
V = [Image.open(os.path.join(HERE, 'still_%d.png' % k)).convert('RGBA') for k in range(8)]
FRONT, SIDE, BACK = V[0], V[2], V[4]
def place(im):                                             # cropped, on the ground, centred
    im = im.crop(im.getbbox()); o = Image.new('RGBA', (W, H), CLEAR); o.paste(im, (CX - im.width // 2, GROUND - im.height)); return o
EYES = [(x, y) for y in range(12, 22) for x in range(W) if FRONT.getpixel((x, y)) == CREAM]
def eyes(n):                                               # the carved spirals lit: 1 their hollows glow, 2 all pale, the carving dark
    o = FRONT.copy()
    for side in (0, 1):
        e = [p for p in EYES if (p[0] >= CX) == bool(side)]
        x0, x1, y0, y1 = min(p[0] for p in e), max(p[0] for p in e), min(p[1] for p in e), max(p[1] for p in e)
        mx, my, r = (x0 + x1) / 2, (y0 + y1) / 2, max(x1 - x0, y1 - y0) / 2 + .4
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                if math.hypot(x - mx, y - my) > r: continue
                c = FRONT.getpixel((x, y)) == CREAM
                o.putpixel((x, y), (CREAM if c else PEACH) if n == 1 else (DARK if c and math.hypot(x - mx, y - my) < r - 1.2 else CREAM))
    return o
def mouth(i):                                              # PixelLab's open mouth, set where the zigzag is
    src = Image.open(os.path.join(HERE, 'pixellab', '2026-12-13-face-a', 'f-%02d.png' % i)).convert('RGBA')
    keys, o = [K, DARK, RED, TAN, PEACH, CREAM], FRONT.copy()
    b = src.getbbox(); dx, dy = CX - (b[0] + b[2]) // 2, GROUND - b[3]
    for y in range(H):
        for x in range(9, 37):
            sx, sy = x - dx, y - dy
            if 21 <= y <= 35 and 0 <= sx < 48 and 0 <= sy < 48 and src.getpixel((sx, sy))[3] >= 128 and FRONT.getpixel((x, y)) != K and FRONT.getpixel((x, y))[3]:
                c = src.getpixel((sx, sy)); o.putpixel((x, y), min(keys, key=lambda k: sum((a - q) ** 2 for a, q in zip(k, c[:3]))))
    return o
def turned(q):                                             # the side view, q quarters on, rolling right
    return place(SIDE.crop(SIDE.getbbox()).transpose([None, Image.ROTATE_270, Image.ROTATE_180, Image.ROTATE_90][q])) if q else place(SIDE)
def end_on(base):                                          # its top, or its flat base, toward us: the stone's bands ring it
    half = [8, 10, 11, 13, 14, 15, 16, 17, 17, 18, 18, 19, 19, 19, 19, 19, 19, 19, 19, 19, 19, 18, 18, 18, 17, 17, 16, 15, 14, 12, 11, 9, 7]
    o, top, my = Image.new('RGBA', (W, H), CLEAR), GROUND - 33, GROUND - 17
    inside = lambda x, y: 0 <= y - top < 33 and abs(x - CX + .5) < half[y - top]
    for y in range(H):
        for x in range(W):
            if not inside(x, y): continue
            if not all(inside(x + i, y + j) for i, j in ((1, 0), (-1, 0), (0, 1), (0, -1))): o.putpixel((x, y), K); continue
            s = max(abs(x - CX + .5) / 19, abs(y - my) / 16.5, (abs(x - CX + .5) / 19 + abs(y - my) / 16.5) * .72)
            low = y - my > 5 - abs(x - CX) * .15
            if base: c = DARK if s < .52 else PEACH if s < .58 and not low else RED if s < .78 else DARK if s < .83 else TAN if not low else RED
            else: c = DARK if s < .14 else (TAN if not low else RED) if s < .4 else DARK if s < .46 else (TAN if y < my + 2 else RED) if s < .74 else DARK if s < .8 else (TAN if not low else DARK)
            o.putpixel((x, y), c)
    return o
TOP, BASE = end_on(False), end_on(True)
def squash(im, rows, wide):                                # pressed into the ground: rows gone, columns doubled
    im = im.crop(im.getbbox()); w, h = im.size
    gone = {h * (k + 1) // (rows + 1) for k in range(rows)}; keep = [y for y in range(h) if y not in gone]
    cols = []
    for x in range(w): cols += [x] * (2 if wide and x in (w // 4, w - 1 - w // 4) else 1)
    o = Image.new('RGBA', (len(cols), len(keep)), CLEAR)
    for j, y in enumerate(keep):
        for i, x in enumerate(cols): o.putpixel((i, j), im.getpixel((x, y)))
    return place(o)
def land(v): return [squash(v, 5, True), squash(v, 2, False), place(v)]
front = [place(FRONT), TOP, place(ImageOps.flip(BACK.crop(BACK.getbbox()))), BASE] + land(FRONT)
back = [place(BACK), BASE, place(ImageOps.flip(FRONT.crop(FRONT.getbbox()))), TOP] + land(BACK)
right = [turned(q) for q in range(4)] + land(SIDE)
left = [place(ImageOps.mirror(f)) for f in right]
main = [FRONT, eyes(1), eyes(2), eyes(1), mouth(4), mouth(6), mouth(4)]
views = [front, right, right, right, back, left, left, left]
def save(name, per):
    n = len(per[0]); sheet = Image.new('RGBA', (W * n * 8, H), CLEAR)
    for d, fr in enumerate(per):
        for i, f in enumerate(fr): sheet.paste(f, ((d * n + i) * W, 0))
    sheet.save(os.path.join(HERE, '33_tsenagahi%s.png' % ('' if name == 'main' else '_' + name)))
save('main', [main] * 8); save('roll', views)
for n, fr in (('main', main), ('front', front), ('right', right), ('back', back)):
    for i, f in enumerate(fr):
        bad = st.check(f)[1]; f.save(os.path.join(HERE, 'review', '%s_%d.png' % (n, i)))
        if bad: print(n, i, bad)
Z = 5
def big(f): o = Image.new('RGB', (W * Z, H * Z)); g = f.resize((W * Z, H * Z), 0); o.paste(g, (0, 0), g); return o
o = Image.new('RGB', (W * Z * 7 + 60, H * Z * 4 + 30), (90, 90, 110))
for r, fs in enumerate((main, front, right, back)):
    for i, f in enumerate(fs): o.paste(big(f), (i * (W * Z + 10), r * (H * Z + 10)))
o.save(os.path.join(HERE, 'review', 'board.png'))
def trio(i): o = Image.new('RGB', (W * Z * 4, H * Z)); [o.paste(big(f[i % len(f)]), (k * W * Z, 0)) for k, f in enumerate((main, front[:4] * 2 + front[4:] + front[6:] * 4, right[:4] * 2 + right[4:] + right[6:] * 4, back[:4] * 2 + back[4:] + back[6:] * 4))]; return o
seq = [trio(i) for i in range(15)]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
