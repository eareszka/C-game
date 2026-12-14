"""Skeljaskrimsli, front only (all 8 views), 260 ms a pose. Main sheet, 5 poses: rest, plates BRISTLING, jaw opening, MOUTH WIDE with its
glow lit (pose 3), jaw shut. Slam sheet (alt), 8 poses: 0-3 the tail slamming its left (our left): lump high on the right, high over
its head, DOWN (pose 2), lifting off; 4-7 the same to our right. The tail swinging behind its head is the user's own note.
PixelLab (2026-12-13, 4 generations): the plates and jaws are roar-a's, the stone lump tail-a's. tail-a's tail fell to pieces as it
swung, so the tail is drawn here, one unbroken segmented curve behind the still. Colours snapped to the still's.
Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, OX, OY, GROUND, CLEAR, BLACK = 96, 16, 41, 92, (0, 0, 0, 0), (0, 0, 0, 255)
S = Image.open(os.path.join(HERE, 'still_63x51.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
STILL = Image.new('RGBA', (W, W), CLEAR); STILL.paste(S, (OX, OY))
GREEN = max(KEYS, key=lambda k: k[1] - k[0]) + (255,)
GREYS = [k + (255,) for k in KEYS if k != (0, 0, 0) and k + (255,) != GREEN]        # dark to light
def load(run, i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-13-' + run, 'f-%02d.png' % i)).convert('RGBA')
    for y in range(W):
        for x in range(W):
            c = im.getpixel((x, y))
            im.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,) if c[3] >= 128 else CLEAR)
    return im
def biggest(im):                                 # the one body, without the plates thrown off it
    seen, best = set(), []
    for s in [(x, y) for y in range(W) for x in range(W)]:
        if s in seen or not im.getpixel(s)[3]: continue
        comp, stack = [], [s]; seen.add(s)
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for q in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if 0 <= q[0] < W and 0 <= q[1] < W and q not in seen and im.getpixel(q)[3]: seen.add(q); stack.append(q)
        if len(comp) > len(best): best = comp
    out = Image.new('RGBA', (W, W), CLEAR)
    for p in best: out.putpixel(p, im.getpixel(p))
    return out
def ground(im):
    out = Image.new('RGBA', (W, W), CLEAR); out.paste(im, (0, GROUND - im.getbbox()[3])); return out
def lit(im):                                     # a core of glow deep in the open mouth, dark between it and the teeth
    g = [(x, y) for y in range(W) for x in range(W) if im.getpixel((x, y)) == GREEN]
    x1, y0, y1 = max(p[0] for p in g), min(p[1] for p in g), max(p[1] for p in g)
    cx, cy, rx, ry = x1 - 6, (y0 + y1) / 2, 4.6, (y1 - y0) / 2 - 4.2
    out = im.copy()
    for y in range(W):
        for x in range(W):
            if ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1 and im.getpixel((x, y)) != GREEN: out.putpixel((x, y), GREEN)
    return out
TAIL = (GREYS[2], GREYS[-3])                     # shade and stone, two of its plates' greys
L0 = load('tail-a', 6)                           # the lump, whole, off the body: its face kept, its edge made round
bb = L0.crop((0, 0, 96, 24)).getbbox(); LUMP = Image.new('RGBA', (19, 19), CLEAR)
for y in range(19):
    for x in range(19):
        d = ((x - 9) ** 2 + (y - 9) ** 2) ** 0.5
        if d <= 9.4:
            c = L0.getpixel((min(bb[0] + x, W - 1), min(bb[1] + y, W - 1)))
            face = c if c[3] and c != BLACK else GREYS[-3]
            LUMP.putpixel((x, y), BLACK if d > 8.4 else GREYS[2] if (x - 6) ** 2 + (y - 6) ** 2 > 81 else face)
def tail(path, lump):                            # a Bezier from its rump to the lump, behind the body
    out = Image.new('RGBA', (W, W), CLEAR); pts = []
    p0, p1, p2, p3 = path
    for i in range(241):
        t = i / 240; u = 1 - t
        pts.append(tuple(u ** 3 * a + 3 * u * u * t * b + 3 * u * t * t * c + t ** 3 * d for a, b, c, d in zip(p0, p1, p2, p3)))
    def stamp(p, r, c):
        for y in range(int(p[1] - r - 1), int(p[1] + r + 2)):
            for x in range(int(p[0] - r - 1), int(p[0] + r + 2)):
                if 0 <= x < W and 0 <= y < W and (x - p[0]) ** 2 + (y - p[1]) ** 2 <= r * r: out.putpixel((x, y), c)
    walk, last, beads = 5.0, pts[0], []
    for p in pts:                                # a plate every 5 px, each over the edge of the one before, as on its back
        walk += ((p[0] - last[0]) ** 2 + (p[1] - last[1]) ** 2) ** 0.5; last = p
        if walk >= 5.0: walk -= 5.0; beads.append((round(p[0]), round(p[1])))
    for i, p in enumerate(beads):
        r = 4.3 - 1.0 * i / len(beads)
        stamp(p, r + 0.9, BLACK); stamp(p, r - 0.1, TAIL[0]); stamp((p[0] - 1, p[1] - 1), r - 1.6, TAIL[1])
    out.alpha_composite(LUMP, (int(lump[0] - LUMP.width // 2), int(lump[1] - LUMP.height // 2)))
    return out
def slam(path, lump, front=False):
    t = tail(path, lump); out = Image.new('RGBA', (W, W), CLEAR); out.alpha_composite(t); out.alpha_composite(STILL)
    return out
R = (76, 66)                                     # its rump
down = GROUND - LUMP.height // 2
left = [slam((R, (92, 50), (90, 30), (80, 16)), (78, 12)), slam((R, (92, 40), (70, 12), (40, 14)), (34, 13)),
        slam((R, (96, 10), (14, 0), (9, 75)), (9, down)), slam((R, (96, 14), (18, 6), (11, 63)), (11, down - 12))]
right = [slam((R, (92, 40), (70, 12), (40, 14)), (34, 13)), slam((R, (90, 50), (92, 30), (80, 16)), (78, 12)),
         slam((R, (78, 18), (92, 22), (87, 75)), (86, down)), slam((R, (78, 22), (90, 26), (86, 64)), (85, down - 12))]
main = [STILL, ground(biggest(load('roar-a', 2))), ground(biggest(load('roar-a', 4))), None, ground(biggest(load('roar-a', 8)))]
main[3] = lit(main[2]); main[2] = ground(biggest(load('roar-a', 1)))
def out(name, fr):
    b = [f.getbbox() for f in fr]; half = max(max(47.5 - q[0], q[2] - 47.5) for q in b)
    box = (int(47.5 - half), min(q[1] for q in b), int(47.5 + half), GROUND); fr = [f.crop(box) for f in fr]; w, h = fr[0].size; n = len(fr)
    print(name, 'box', box, 'size', w, h)
    for i, f in enumerate(fr): print(i, f.getbbox(), st.check(f)[1] or 'clean'); f.save(os.path.join(HERE, 'review', '%s_%d.png' % (name, i)))
    sheet = Image.new('RGBA', (w * n * 8, h), CLEAR)
    for d in range(8):
        for i, f in enumerate(fr): sheet.paste(f, ((d * n + i) * w, 0))
    sheet.save(os.path.join(HERE, '19_skeljaskrimsli%s.png' % ('' if name == 'main' else '_' + name))); return fr
main, sl = out('main', main), out('slam', left + right)
cw, ch, Z = max(main[0].width, sl[0].width), max(main[0].height, sl[0].height), 4
def big(f):
    bg = Image.new('RGB', (cw * Z, ch * Z)); g = f.resize((f.width * Z, f.height * Z), 0); bg.paste(g, ((cw - f.width) * Z // 2, (ch - f.height) * Z), g); return bg
o = Image.new('RGB', (cw * Z * 5, (ch * Z + 8) * 3), (90, 90, 110))
for r, fs in enumerate((main, sl[:4], sl[4:])):
    for i, f in enumerate(fs): o.paste(big(f), (i * cw * Z, r * (ch * Z + 8)))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(f) for f in main * 2 + sl[:4] + main + sl[4:]]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
