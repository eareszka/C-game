"""Vatnaormur, front only (all 8 views), 260 ms a pose, one sheet of 8: 0-3 the attack (rest, body HEAVED as ripples leave, head drawn
down, mouth AGAPE as the gold ring leaves), 4-7 the SPEW (mouth agape, the neck bent over from one side to the other).
Everything is the user's still with parts of two PixelLab runs (2026-12-13, 4 generations): the curled-up body from heave-a 4 and the
open-mouthed head from sweep-a 2, both under the still's own eye stalks. sweep-a's turning heads lost the face, so the neck is bent
here, row by row. Colours snapped to the still's. Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, CLEAR = 96, (0, 0, 0, 0)
OX, OY = 15, 35                                  # the still's place on the 96x96 canvas sent to PixelLab
S = Image.open(os.path.join(HERE, 'still_66x49.png')).convert('RGBA')
STILL = Image.new('RGBA', (W, W), CLEAR); STILL.paste(S, (OX, OY))
KEYS = sorted({p[:3] for p in S.get_flattened_data() if p[3]})
def load(run, i):
    im = Image.open(os.path.join(HERE, 'pixellab', '2026-12-13-' + run, 'f-%02d.png' % i)).convert('RGBA')
    for y in range(W):
        for x in range(W):
            c = im.getpixel((x, y))
            im.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,) if c[3] >= 128 else CLEAR)
    return im
def cut(im, box):
    out = Image.new('RGBA', (W, W), CLEAR); out.paste(im.crop(box), box[:2]); return out
def put(*layers):
    out = Image.new('RGBA', (W, W), CLEAR)
    for l in layers: out.alpha_composite(l)
    return out
def move(im, dx, dy):
    out = Image.new('RGBA', (W, W), CLEAR); out.paste(im, (dx, dy)); return out
NECK = 64                                        # below this row the neck stands between the two sides of its body
def neck(im):  return cut(im, (39, NECK, 57, 85))
def sides(im): return put(cut(im, (0, NECK - 6, 39, 85)), cut(im, (57, NECK - 6, 96, 85)))
def behind(im):                                  # its body where the leaning neck bares it: each side sloping on in to the middle
    out = im.copy(); dark = [(41, 41, 49, 255), (52, 52, 62, 255), (71, 71, 81, 255)]
    for x in list(range(39, 48)) + list(range(48, 57)):
        d = x - 38 if x < 48 else 57 - x                     # px in from its side
        top = 67 - d // 2 - (2 if d % 4 == 1 else 0)         # rising to the middle, with its spikes
        for y in range(top, 81):
            out.putpixel((x, y), (0, 0, 0, 255) if y == top else dark[2] if y == top + 1 else dark[0] if y > 77 else dark[1])
    return out
HEAD = cut(STILL, (37, 0, 59, NECK))             # eyes, stalks and face
STALKS = cut(STILL, (37, 0, 59, 52))
G = load('sweep-a', 2); GTOP = 45                # the open mouth: its crown is at row 45, the still's at 52
curl = sides(load('heave-a', 4))
def short(n):                                    # the still's stalks with n rows out of their middle
    return put(move(cut(STALKS, (0, 0, W, 41)), 0, n), cut(STALKS, (0, 41 + n, W, 52)))
gape_head = put(move(short(4), 0, GTOP - 52), cut(G, (37, GTOP, 59, NECK)))
def bend(side):                                  # the head slid over whole, the neck leaning after it
    out = behind(sides(STILL)); base = put(gape_head, neck(G)); over = Image.new('RGBA', (W, W), CLEAR)
    for y in range(W):
        u = min(max((80 - y) / 18.0, 0.0), 1.0); lag = max(GTOP - y, 0) * 0.18   # the stalks trail
        over.alpha_composite(move(cut(base, (0, y, W, y + 1)), int(round(side * (12 * u - lag))) if side else 0, 0))
    return put(out, over)
down = put(sides(STILL), neck(STILL), move(HEAD, 0, 3))
poses = [STILL, put(curl, neck(STILL), HEAD), down, put(sides(STILL), neck(G), gape_head)] + [bend(s) for s in (-1, -0.35, 0.35, 1)]
top = min(p.getbbox()[1] for p in poses); box = (OX, top, OX + 66, 84)
fr = [p.crop(box) for p in poses]; w, h = fr[0].size; print('box', box, 'size', w, h)
for i, f in enumerate(fr):
    print(i, f.getbbox(), 'check', st.check(f)[1] or 'clean', 'lost', sum(1 for a, b in zip([p for p in poses[i].get_flattened_data()], [0] * (W * W)) if a[3]) - sum(1 for a in f.get_flattened_data() if a[3]))
    f.save(os.path.join(HERE, 'review', 'main_%d.png' % i))
sheet = Image.new('RGBA', (w * 64, h), CLEAR)
for d in range(8):
    for i, f in enumerate(fr): sheet.paste(f, ((d * 8 + i) * w, 0))
sheet.save(os.path.join(HERE, '18_vatnaormur.png'))
def big(f):
    bg = Image.new('RGB', (w * 5, h * 5)); g = f.resize((w * 5, h * 5), 0); bg.paste(g, (0, 0), g); return bg
o = Image.new('RGB', (w * 20, h * 10 + 8), (90, 90, 110))
for i, f in enumerate(fr): o.paste(big(f), (i % 4 * w * 5, i // 4 * (h * 5 + 8)))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(fr[i]) for i in [0, 1, 2, 3] * 3 + [0, 1, 0, 2] * 2 + [4, 5, 6, 7]]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
