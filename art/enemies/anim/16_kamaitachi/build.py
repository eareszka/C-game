"""Kamaitachi, the user's own version: a white kawaii cat in a spinning water tornado -- plain cat paws, NO claws or sickles (the
user, 2026-12-13); the grey arcs are the water's swirl. 260 ms a pose. Main sheet, 5 poses, front only (all 8 views): rest, paws
coming up, PAWS UP (splashes), paws up as the water turns, paws patted down on the rim (TORNADO). Move sheet (alt), 9 poses: 0-1
crouched, shaking; 2-3 the dash, leaning the way it goes (left views mirrored); 4 braking; 5-8 the spin: front, side, back, side.
PixelLab (2026-12-13, 6 generations): cat-a and rush-a (its first frames) animate the approved still, catspin-a turns it; the dash
is its 3/4 view leaned over, row by row. idle-a, spin-a and rush-b made a sickle weasel of it: rejected/. Colours snapped to the
still's. Run: python -B build.py"""
import os, sys, glob, shutil
from PIL import Image, ImageOps
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, H, GROUND, CLEAR = 80, 80, 72, (0, 0, 0, 0)
STILL = Image.open(os.path.join(HERE, 'still_47x54.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in STILL.get_flattened_data() if p[3]})
def snap(im):
    out = Image.new('RGBA', im.size, CLEAR)
    for y in range(im.height):
        for x in range(im.width):
            c = im.getpixel((x, y))
            if c[3] >= 128: out.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,))
    return out
def crumbs(im):   # loose bits under 6 px, joined to nothing: gone
    im = im.copy(); seen = set(); on = lambda p: 0 <= p[0] < W and 0 <= p[1] < H and im.getpixel(p)[3]
    for s in [(x, y) for y in range(H) for x in range(W)]:
        if s in seen or not on(s): continue
        comp, stack = [], [s]; seen.add(s)
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for q in [(x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1)]:
                if q not in seen and on(q): seen.add(q); stack.append(q)
        if len(comp) < 6:
            for p in comp: im.putpixel(p, CLEAR)
    return im
def stray(im):    # a patch of one colour under 3 px takes the colour most round it (never black, the pink of nose and ears, or white)
    im = im.copy(); blue = [k + (255,) for k in KEYS if k[2] > k[0] + 60]
    for y in range(1, H - 1):
        for x in range(1, W - 1):
            c = im.getpixel((x, y))
            if c not in blue: continue
            near = [im.getpixel((x + i, y + j)) for i in (-1, 0, 1) for j in (-1, 0, 1) if i or j]
            if sum(n in blue for n in near) < 2:
                near = [n for n in near if n[3] and n not in blue]
                if near: im.putpixel((x, y), max(set(near), key=near.count))
    return im
def ground(im):
    out = Image.new('RGBA', (W, H), CLEAR); out.paste(im, (0, GROUND - im.getbbox()[3])); return out
def load(f): return ground(stray(crumbs(snap(Image.open(glob.glob(os.path.join(HERE, 'pixellab', f))[0]).convert('RGBA')))))
def lean(im, k):  # each row slid over by its height above the ground: leaning right (k > 0); kept centred
    big = Image.new('RGBA', (W * 2, H), CLEAR)
    for y in range(H): big.paste(im.crop((0, y, W, y + 1)), (W // 2 + int(round((GROUND - y) * k)), y))
    b = big.getbbox(); mid = (b[0] + b[2]) // 2
    return big.crop((mid - W // 2, 0, mid + W - W // 2, H))
idle = [load('2026-12-13-cat-a/f-%02d.png' % i) for i in (0, 3, 5, 6, 7)]
crouch = [load('2026-12-13-rush-a/f-%02d.png' % i) for i in (1, 2)]
Q, E, B, L = (load('2026-12-13-catspin-a/%s.png' % d) for d in ('south-east', 'east', 'north', 'west'))
dash = [lean(Q, 0.3), lean(Q, 0.5), lean(Q, -0.2)]
spin = [idle[0], E, B, L]
def mirror(f): return ImageOps.mirror(f)
LEFT = (5, 6, 7)                               # the sheet's views: down, dr, right, ur, up, ul, left, dl
def out(name, views):
    al = [f for v in views for f in v]; mid = 39.5
    half = max(max(mid - f.getbbox()[0], f.getbbox()[2] - mid) for f in al); box = (int(mid - half), min(f.getbbox()[1] for f in al), int(mid + half), GROUND)
    views = [[f.crop(box) for f in v] for v in views]; w, h = views[0][0].size; n = len(views[0]); print(name, 'box', box, 'size', w, h)
    for i, f in enumerate(views[0]):
        print(i, f.getbbox(), 'check', st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', '%s_%d.png' % (name, i)))
    sheet = Image.new('RGBA', (w * n * 8, h), CLEAR)
    for d, v in enumerate(views):
        for i, f in enumerate(v): sheet.paste(f, ((d * n + i) * w, 0))
    sheet.save(os.path.join(HERE, '16_kamaitachi%s.png' % ('' if name == 'main' else '_' + name)))
    return views[0]
main = out('main', [idle] * 8)
move = out('move', [crouch + ([mirror(f) for f in dash] if d in LEFT else dash) + spin for d in range(8)])
cw = max(main[0].width, move[0].width); ch = max(main[0].height, move[0].height); Z = 4
def big(f):
    bg = Image.new('RGB', (cw * Z, ch * Z)); g = f.resize((f.width * Z, f.height * Z), 0); bg.paste(g, ((cw - f.width) * Z // 2, (ch - f.height) * Z), g); return bg
o = Image.new('RGB', (cw * Z * 5, (ch * Z + 8) * 3), (90, 90, 110))
for r, fs in enumerate((main, move[:5], move[5:])):
    for i, f in enumerate(fs): o.paste(big(f), (i * cw * Z, r * (ch * Z + 8)))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(f) for f in main + move[2:5] + main + move[:5] + move[2:5] + move[5:] * 4]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
