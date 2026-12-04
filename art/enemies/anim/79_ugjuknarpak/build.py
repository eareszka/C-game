"""Ugjuknarpak, front only (all 8 views). Idle 5 poses x 260 ms: rest, left claw up, BITE (pose 2), right claw up, settling.
Pounce 4 poses: crouch, leap, stretch, land. PixelLab animate_image of the approved still, 2026-12-03, runs arm-flipped-d
(mirrored back), bite-b, arm-b, pounce-a (rejected: idle-a, tusks lost and effects; arm-left-c, lifted the other arm). Colours snapped to the still's, loose specks dropped.
Approved by the user 2026-12-03 (tail gaps fixed). Run: python -B build.py"""
import os, sys
from PIL import Image, ImageOps
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
KEYS = sorted({c[:3] for c in Image.open(os.path.join(HERE, 'still_53x54.png')).convert('RGBA').getdata() if c[3]})
def snap(im):
    out = Image.new('RGBA', im.size, (0, 0, 0, 0))
    for y in range(im.height):
        for x in range(im.width):
            c = im.getpixel((x, y))
            if c[3] >= 128: out.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,))
    return despeck(out)
def despeck(im):   # drop pieces under 8 px not joined to anything
    seen, (w, h) = set(), im.size
    for s in [(x, y) for y in range(h) for x in range(w)]:
        if s in seen or not im.getpixel(s)[3]: continue
        comp, stack = [], [s]; seen.add(s)
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for a in (-1, 0, 1):
                for b in (-1, 0, 1):
                    q = (x + a, y + b)
                    if 0 <= q[0] < w and 0 <= q[1] < h and q not in seen and im.getpixel(q)[3]: seen.add(q); stack.append(q)
        if len(comp) < 8:
            for p in comp: im.putpixel(p, (0, 0, 0, 0))
    return im
RED = {k for k in KEYS if k[0] > 150 and k[1] < 140}
def join_tail(im):   # a tail with only black or nothing between it and the body: bridged (the user: fix the tail gaps)
    w, h = im.size
    tail = [(x, y) for x in range(w // 2) for y in range(h * 2 // 5, h) if im.getpixel((x, y))[3] and im.getpixel((x, y))[:3] in RED]
    mid = [p for p in tail if p[0] < w * 0.42]
    body = [(x, y) for x in range(w // 3, w // 2) for y in range(h * 2 // 3, h) if im.getpixel((x, y))[3] and sum(im.getpixel((x, y))[:3]) > 150 and im.getpixel((x, y))[:3] not in RED]
    if not mid or not body: return im
    low = [p for p in mid if p[0] >= max(q[0] for q in mid) - 2]   # the root: the tail's end nearest the body
    a, b = min(((p, q) for p in low for q in body), key=lambda t: (t[0][0] - t[1][0]) ** 2 + (t[0][1] - t[1][1]) ** 2)
    n = max(abs(a[0] - b[0]), abs(a[1] - b[1])); print('tail root', a, 'body', b, 'gap', n - 1)
    for i in range(1, n):
        x, y = round(a[0] + (b[0] - a[0]) * i / n), round(a[1] + (b[1] - a[1]) * i / n)
        for p in ((x, y), (x, min(y + 1, h - 1))):
            c = im.getpixel(p)
            if not c[3] or sum(c[:3]) < 60: im.putpixel(p, im.getpixel(a))
    return im
def load(p):
    im = Image.open(os.path.join(HERE, 'pixellab', p)).convert('RGBA')
    return ImageOps.mirror(im) if 'flipped' in p else im
def make(name, out, picks):
    full = [join_tail(snap(load(p))) for p in picks]
    bb = [f.getbbox() for f in full]
    W = full[0].width; half = max(max(W / 2 - b[0], b[2] - W / 2) for b in bb)   # kept centred, so it never shifts
    box = (int(W / 2 - half), min(b[1] for b in bb), int(W / 2 + half + .5), max(b[3] for b in bb))
    fr = [f.crop(box) for f in full]; w, h = fr[0].size
    print(name, 'box', box, 'size', w, h)
    for i, f in enumerate(fr):
        (_, bad), nes = st.check(f), st.check_nes(f)
        print(i, f.getbbox(), 'check', bad or 'clean', 'nes', nes or 'clean')
    n = len(fr); sheet = Image.new('RGBA', (w * n * 8, h), (0, 0, 0, 0))
    for d in range(8):
        for i, f in enumerate(fr): sheet.paste(f, ((d * n + i) * w, 0))
    sheet.save(os.path.join(HERE, out))
    z = 5; big = []
    for f in fr:
        bg = Image.new('RGBA', f.size, (0, 0, 0, 255)); bg.alpha_composite(f); big.append(bg.convert('RGB').resize((w * z, h * z), 0))
    rv = os.path.join(HERE, 'review')
    big[0].save(os.path.join(rv, name + '_260.gif'), save_all=True, append_images=big[1:], duration=260, loop=0, optimize=False)
    o = Image.new('RGB', (w * z * n, h * z))
    for i, f in enumerate(big): o.paste(f, (i * w * z, 0))
    o.save(os.path.join(rv, name + '_board.png'))
D = '2026-12-03-'
make('idle', '79_ugjuknarpak_idle.png', ['idle_start.png', D + 'arm-flipped-d/f-04.png', D + 'bite-b/f-04.png', D + 'arm-b/f-04.png', D + 'arm-b/f-07.png'])
make('pounce', '79_ugjuknarpak_pounce.png', [D + 'pounce-a/f-0%d.png' % i for i in (2, 3, 4, 8)])

# The pounce with a lean: the wind-up (pose 0) shows the way it will jump (the user: no jump lines). Right: lean-right-a f-06;
# left: the same mirrored (its tail swaps sides). lean-flipped-b rejected: tail lost, stray marks. Approved by the user 2026-12-03.
def lean(flip):
    f = snap(Image.open(os.path.join(HERE, 'pixellab', D + 'lean-right-a/f-06.png')).convert('RGBA'))
    W, H = f.size; px = f.load()
    for y in range(H):                                 # by hand: no red dot between the legs
        for x in range(34, W):
            if y > 50 and px[x, y][3] and px[x, y][:3] in RED: px[x, y] = (0, 0, 0, 0)
    body = f.copy(); tail = Image.new('RGBA', f.size, (0, 0, 0, 0)); bp, tp = body.load(), tail.load()
    foot = 72                                          # the planted foot's last row (the tail hangs below it)
    for y in range(40, H):                             # by hand: the tail off on its own, then back on higher up
        for x in range(34):
            if px[x, y][3] and px[x, y][:3] in RED: tp[x, y] = px[x, y]; bp[x, y] = (0, 0, 0, 0)
    for y in range(foot + 1, H):
        for x in range(34): bp[x, y] = (0, 0, 0, 0)     # the tail's loose outline
    body = despeck(body); tb = tail.getbbox(); bb_ = body.getbbox()
    print('lean body', bb_, 'tail', tb)
    down = 82 - bb_[3]                                 # the planted foot on the ground row
    out = Image.new('RGBA', f.size, (0, 0, 0, 0))
    out.paste(tail, (0, 82 - tb[3] - 1), tail); out.paste(body, (0, down), body)
    out = join_tail(out)
    return ImageOps.mirror(out) if flip else out
front = [join_tail(snap(load(D + 'pounce-a/f-0%d.png' % i))) for i in (2, 3, 4, 8)]
R, L = lean(False), lean(True)
bb = [f.getbbox() for f in front + [R, L]]; W = front[0].width
half = int(max(max(W / 2 - b[0], b[2] - W / 2) for b in bb) + .5); top = min(b[1] for b in bb)
box = (W // 2 - half, top, W // 2 + half, 82)          # feet on the pounce's ground row
assert max(b[3] for b in bb) <= 82, bb
cut = lambda f: f.crop(box); w, h = cut(R).size
print('lean sheet cell', w, h, 'R', cut(R).getbbox(), 'L', cut(L).getbbox())
for f in (R, L): print(st.check(cut(f))[1] if False else st.check(cut(f)), st.check_nes(cut(f)))
sheet = Image.new('RGBA', (w * 32, h), (0, 0, 0, 0))   # D DR R UR U UL L DL
for d in range(8):
    row = [R if d in (1, 2, 3) else L if d in (5, 6, 7) else front[0]] + front[1:]
    for i, f in enumerate(row): sheet.paste(cut(f), ((d * 4 + i) * w, 0))
sheet.save(os.path.join(HERE, '79_ugjuknarpak_pounce_lean.png'))
z = 5; rv = os.path.join(HERE, 'review')
def big(f):
    bg = Image.new('RGBA', (w, h), (0, 0, 0, 255)); bg.alpha_composite(cut(f)); return bg.convert('RGB').resize((w * z, h * z), 0)
o = Image.new('RGB', (w * z * 3, h * z))
for i, f in enumerate((L, front[0], R)): o.paste(big(f), (i * w * z, 0))
o.save(os.path.join(rv, 'lean_board.png'))
for n, k in (('left', L), ('right', R)):
    seq = [big(x) for x in (k, k, front[1], front[2], front[3])]
    seq[0].save(os.path.join(rv, 'lean_%s_260.gif' % n), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
