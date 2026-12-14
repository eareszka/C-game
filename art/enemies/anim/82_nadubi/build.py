"""Nadubi, front only (all 8 views), 260 ms a pose. Idle sheet, 5 poses: rest, claw lifted, RAKE, claw back, mouth
open. Move sheet (alt), 8 poses: 0-3 the skitter (three strides, BRACED with its spines flared), 4-7 reared up: left claw high,
LEFT SLASH, right claw high, RIGHT SLASH. Apart, so the flared spines do not swell the hit circle (from the idle's frame). The skitter is PixelLab's animate of the approved still (skitter-a, 2026-12-13); idle-a grew a fifth arm
and rear-a never reared, so the claw poses are the still's own legs, turned up or swept across. Colours snapped to the still's.
3 generations. Run: python -B build.py"""
import os, sys
from PIL import Image, ImageOps
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
W, H, OX, OY = 80, 80, 14, 32                  # the canvas, and the still's place on it (as sent to PixelLab)
CLEAR, BLACK = (0, 0, 0, 0), (0, 0, 0, 255)
STILL = Image.open(os.path.join(HERE, 'still_51x46.png')).convert('RGBA')
KEYS = sorted({p[:3] for p in STILL.get_flattened_data() if p[3]})
def snap(im):
    out = Image.new('RGBA', im.size, CLEAR)
    for y in range(im.height):
        for x in range(im.width):
            c = im.getpixel((x, y))
            if c[3] >= 128: out.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,))
    return out
def load(run, i): return snap(Image.open(os.path.join(HERE, 'pixellab', '2026-12-13-' + run, 'f-%02d.png' % i)).convert('RGBA'))
def blank(): return Image.new('RGBA', (W, H), CLEAR)
def put(dst, src, x, y):
    t = blank(); t.paste(src, (x, y)); dst.alpha_composite(t)
LEG = STILL.crop((0, 22, 8, 46))               # its front left leg, from the shoulder down: 8x24
CLAW = STILL.crop((0, 42, 8, 46))              # its hand: 8x4
RED = [(182, 67, 61, 255), (121, 39, 39, 255), (121, 39, 39, 255), (83, 27, 28, 255)]
def limb(how):
    """The leg as an arm, on a canvas where (20, 40) is its top left when hanging."""
    out = Image.new('RGBA', (48, 88), CLEAR)
    for r in range(24):
        row = LEG.crop((0, r, 8, r + 1))
        if how == 'out':   out.paste(row, (20 - r // 4, 40 + r))            # hanging a little wide
        if how == 'up':    out.paste(row, (23, 30 - r))                     # turned up, joined on the shoulder's top
    if how == 'cross':                                                      # swept down across its front, as thick as its upper leg
        for r in range(20):
            x = 23 + r * 9 // 10
            for k, c in enumerate([BLACK] + RED + [BLACK]): out.putpixel((x + k, 40 + r), c)
        out.alpha_composite(CLAW, (39, 60))
        for r in (4, 11):                                                   # its barbs
            x = 22 + r * 9 // 10
            out.putpixel((x, 41 + r), (232, 224, 192, 255)); out.putpixel((x - 1, 42 + r), (232, 224, 192, 255))
    return out
def specks(im):   # bits of red under 5 px joined to no other red: PixelLab's crumbs
    im = im.copy(); red = lambda p: 0 <= p[0] < W and 0 <= p[1] < H and im.getpixel(p) in RED; seen = set()
    for s0 in [(x, y) for y in range(H) for x in range(W)]:
        if s0 in seen or not red(s0): continue
        comp, stack = [], [s0]; seen.add(s0)
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for q in [(x + i, y + j) for i in (-1, 0, 1) for j in (-1, 0, 1)]:
                if q not in seen and red(q): seen.add(q); stack.append(q)
        if len(comp) < 5:
            for p in comp: im.putpixel(p, BLACK)
    return im
def ground(im):   # its feet on the still's ground line
    out = blank(); out.paste(im, (0, OY + 46 - im.getbbox()[3])); return out
def body(left, right, rear=0, drop=0):
    """The still with its two front legs posed; `rear`: lifted this far, its back legs stretched to the ground."""
    b = STILL.copy()
    if left != 'stand':  b.paste(CLEAR, (0, 22, 8, 46)); b.paste(BLACK, (4, 22, 9, 23))
    if right != 'stand': b.paste(CLEAR, (43, 22, 51, 46)); b.paste(BLACK, (42, 22, 47, 23))
    out = blank()
    if rear:
        put(out, b.crop((0, 39, 51, 46)), OX, OY + 39)
        for k in range(rear): put(out, b.crop((0, 37, 18, 38)), OX, OY + 38 - k); put(out, b.crop((33, 37, 51, 38)), OX + 33, OY + 38 - k)
        put(out, b.crop((0, 0, 51, 39)), OX, OY - rear)
        put(out, b.crop((18, 39, 33, 42)), OX + 18, OY + 39 - rear); out.paste(CLEAR, (OX + 18, OY + 42 - rear, OX + 33, OY + 46))
    else: put(out, b, OX, OY)
    for how, flip in ((left, False), (right, True)):
        if how == 'stand': continue
        a = limb(how)
        if flip: a = ImageOps.mirror(a); put(out, a, OX + 51 - 48 + 20, OY - rear + 22 - 40)
        else: put(out, a, OX - 20, OY - rear + 22 - 40)
    return out
REAR = 8
idle = [body('stand', 'stand'), body('stand', 'up'), body('stand', 'cross'), body('stand', 'out'), ground(specks(load('skitter-a', 1)))]
skit = [ground(specks(load('skitter-a', i))) for i in (2, 4, 5, 8)]
rear = [body('up', 'out', REAR), body('cross', 'out', REAR), body('out', 'up', REAR), body('out', 'cross', REAR)]
def out(name, fr):
    bb = [f.getbbox() for f in fr]; mid = OX + 25.5
    half = max(max(mid - b[0], b[2] - mid) for b in bb)
    box = (int(mid - half), min(b[1] for b in bb), int(mid + half), max(b[3] for b in bb))
    fr = [f.crop(box) for f in fr]; w, h = fr[0].size; n = len(fr)
    print(name, 'box', box, 'size', w, h)
    for i, f in enumerate(fr):
        print(i, f.getbbox(), 'check', st.check(f)[1] or 'clean', 'nes', st.check_nes(f) or 'clean'); f.save(os.path.join(HERE, 'review', '%s_%d.png' % (name, i)))
    sheet = Image.new('RGBA', (w * n * 8, h), CLEAR)
    for d in range(8):
        for i, f in enumerate(fr): sheet.paste(f, ((d * n + i) * w, 0))
    sheet.save(os.path.join(HERE, '82_nadubi%s.png' % ('' if name == 'main' else '_' + name)))
    return fr
main, move = out('main', idle), out('move', skit + rear)
def big(f, z, w, h):
    bg = Image.new('RGB', (w * z, h * z)); g = f.resize((f.width * z, f.height * z), 0); bg.paste(g, ((w - f.width) * z // 2, (h - f.height) * z), g); return bg
cw = max(main[0].width, move[0].width); ch = max(main[0].height, move[0].height)
rows = [main, move[:4], move[4:]]; o = Image.new('RGB', (cw * 5 * 5, (ch * 5 + 8) * 3), (90, 90, 110))
for r, fs in enumerate(rows):
    for i, f in enumerate(fs): o.paste(big(f, 5, cw, ch), (i * cw * 5, r * (ch * 5 + 8)))
o.save(os.path.join(HERE, 'review', 'board.png'))
seq = [big(f, 5, cw, ch) for f in main + move + move[4:] * 3]
seq[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=seq[1:], duration=260, loop=0, optimize=False)
