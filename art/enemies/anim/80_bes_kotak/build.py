"""Bes Kotak, front only (all 8 views). Idle 5 poses x 260 ms: rest, lid lifting, LID OFF (pose 2), lid shut, MOUTH (pose 4).
Sit 4 poses: heave (arms up), lifted, dropping, landed. Both sheets share one canvas, so the box never jumps between them.
PixelLab animate of the approved still, 2026-12-13, 5 generations: lid-a, mouth-a, sit-a, sit-b, land-a. The heave, lift and
landing are put together from those runs' arms and the still's own box (sit-b lost the lid, sit-a rounded the base, land-a
never squashed). Colours snapped to the still's. Run: python -B build.py"""
import os, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); ROOT = os.path.abspath(os.path.join(HERE, *['..'] * 4))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import enemy_style as st
STILL = Image.open(os.path.join(HERE, 'pixellab', 'start_64.png')).convert('RGBA')
KEYS = sorted({STILL.getpixel((x, y))[:3] for x in range(64) for y in range(64) if STILL.getpixel((x, y))[3]})
CLEAR = (0, 0, 0, 0)
def snap(im):
    out = Image.new('RGBA', im.size, CLEAR)
    for y in range(im.height):
        for x in range(im.width):
            c = im.getpixel((x, y))
            if c[3] >= 128: out.putpixel((x, y), min(KEYS, key=lambda k: sum((a - b) ** 2 for a, b in zip(k, c[:3]))) + (255,))
    return out
def load(run, i): return snap(Image.open(os.path.join(HERE, 'pixellab', '2026-12-13-' + run, 'f-%02d.png' % i)).convert('RGBA'))
def wipe(im, *boxes):
    im = im.copy()
    for x0, y0, x1, y1 in boxes: im.paste(CLEAR, (x0, y0, x1, y1))
    return im
def over(*ims):
    out = Image.new('RGBA', (64, 64), CLEAR)
    for im, dx, dy in ims: out.alpha_composite(shift(im, dx, dy))
    return out
def shift(im, dx, dy):
    out = Image.new('RGBA', im.size, CLEAR); out.paste(im, (dx, dy)); return out
def eyes(im, dy=0):   # the still's lit eyes back on a frame that blacked them out
    im = im.copy(); im.paste(STILL.crop((25, 38, 29, 41)), (25, 38 + dy)); im.paste(STILL.crop((35, 38, 39, 41)), (35, 38 + dy)); return im
def drop_rows(im, rows):   # shorter by whole rows, its base kept where it was
    keep = [y for y in range(64) if y not in rows]
    out = Image.new('RGBA', im.size, CLEAR)
    for i, y in enumerate(keep): out.paste(im.crop((0, y, 64, y + 1)), (0, i + len(rows)))
    return out
NOARMS = wipe(STILL, (0, 35, 17, 64), (46, 35, 64, 64), (0, 32, 17, 64), (46, 32, 64, 64))   # the box alone: its hands and arms off
BLACK, DARK = (0, 0, 0, 255), (52, 30, 16, 255)
LID = wipe(STILL, (0, 32, 64, 64)); LID = wipe(LID, (11, 31, 13, 32), (51, 31, 53, 32)); LID.paste(BLACK, (12, 32, 52, 33))   # the still's lid, its under edge at row 32
SIDES = wipe(STILL, (0, 0, 64, 32), (17, 0, 47, 64)); SIDES.paste(BLACK, (12, 31, 16, 32)); SIDES.paste(BLACK, (48, 31, 52, 32))   # its resting arms, shoulders closed
def relid(im, under, top, rim=None, sides=True):
    """A frame with the still's lid, its under edge at row `under`; the frame kept from row `top` down; `rim`: the open
    box's dark back wall from that row; `sides`: the still's resting arms in place of the frame's."""
    im = wipe(im, (0, 0, 64, top))
    if sides: im = over((wipe(im, (0, 0, 17, 64), (47, 0, 64, 64)), 0, 0), (SIDES, 0, 0))
    if rim is not None:
        im.paste(BLACK, (19, rim, 46, top)); im.paste(DARK, (20, rim + 1, 45, top))
    return over((im, 0, 0), (LID, 0, under - 32))
def specks(im):   # coloured bits under 3 px touching only black or nothing: gone
    seen = set(); im = im.copy()
    lit = lambda p: 0 <= p[0] < 64 and 0 <= p[1] < 64 and im.getpixel(p)[3] and im.getpixel(p) != BLACK
    for s0 in [(x, y) for y in range(64) for x in range(64)]:
        if s0 in seen or not lit(s0): continue
        comp, stack = [], [s0]; seen.add(s0)
        while stack:
            x, y = stack.pop(); comp.append((x, y))
            for q in ((x+1, y), (x-1, y), (x, y+1), (x, y-1)):
                if q not in seen and lit(q): seen.add(q); stack.append(q)
        if len(comp) < 3 and not any(im.getpixel(p)[:3] == (240, 188, 60) for p in comp):
            for p in comp: im.putpixel(p, BLACK)
    return im
if __name__ == '__main__':
    L, R = wipe(load('sit-b', 5), (18, 0, 64, 64), (0, 32, 64, 64)), wipe(load('sit-b', 5), (0, 0, 46, 64), (0, 32, 64, 64))
    WIDE = wipe(load('sit-a', 8), (0, 0, 64, 35), (17, 0, 47, 64))
    heave = over((drop_rows(NOARMS, (43, 50, 51, 52)), 0, 0), (L, -4, 5), (R, 4, 5))
    mouth = relid(load('mouth-a', 5), 27, 28, sides=False)
    lift = over((wipe(mouth, (0, 28, 17, 64), (47, 28, 64, 64)), 0, -3), (L, -4, -1), (R, 4, -1))
    fall = relid(eyes(load('land-a', 5)), 22, 30, rim=26, sides=False)
    land = over((WIDE, 0, 3), (drop_rows(NOARMS, (34, 35, 36, 42, 43, 50, 51, 52)), 0, 0))
    idle = [STILL, relid(load('lid-a', 2), 26, 30, rim=26), relid(load('lid-a', 3), 21, 30, rim=26), relid(eyes(load('lid-a', 7)), 30, 31), mouth]
    sit = [heave, lift, fall, land]
    for y in range(1, 64):                          # each eye one mark, 2 px wide and 1 tall (the bible): the wide ones' second row off
        for x in range(64):
            for f in (mouth, lift):
                if f.getpixel((x, y))[:3] == (240, 188, 60) and f.getpixel((x, y - 1))[:3] == (240, 188, 60): f.putpixel((x, y), BLACK)
    idle, sit = [specks(f) for f in idle], [specks(f) for f in sit]
    bb = [f.getbbox() for f in idle + sit]
    half = max(max(32 - b[0], b[2] - 32) for b in bb)
    box = (32 - half, min(b[1] for b in bb), 32 + half, max(b[3] for b in bb))
    for name, fr in (('idle', idle), ('sit', sit)):
        fr = [f.crop(box) for f in fr]; w, h = fr[0].size; n = len(fr)
        print(name, 'box', box, 'size', w, h)
        for i, f in enumerate(fr): print(i, f.getbbox(), 'check', st.check(f)[1] or 'clean', 'nes', st.check_nes(f) or 'clean')
        sheet = Image.new('RGBA', (w * n * 8, h), CLEAR)
        for d in range(8):
            for i, f in enumerate(fr): sheet.paste(f, ((d * n + i) * w, 0))
        sheet.save(os.path.join(HERE, '80_bes_kotak_%s.png' % name))
        for i, f in enumerate(fr): f.save(os.path.join(HERE, 'review', '%s_%d.png' % (name, i)))
        z = 6; big = []
        for f in fr:
            bg = Image.new('RGBA', f.size, (0, 0, 0, 255)); bg.alpha_composite(f); big.append(bg.convert('RGB').resize((w * z, h * z), 0))
        big[0].save(os.path.join(HERE, 'review', name + '_260.gif'), save_all=True, append_images=big[1:], duration=260, loop=0, optimize=False)
        o = Image.new('RGB', (w * z * n, h * z))
        for i, f in enumerate(big): o.paste(f, (i * w * z, 0))
        o.save(os.path.join(HERE, 'review', name + '_board.png'))
    # One review sheet and one preview: an idle loop, then the sit as the fight plays it (heave held 2 poses).
    a, b = (Image.open(os.path.join(HERE, 'review', n + '_board.png')) for n in ('idle', 'sit'))
    o = Image.new('RGB', (a.width, a.height + b.height + 10), (90, 90, 110)); o.paste(a, (0, 0)); o.paste(b, (0, a.height + 10))
    o.save(os.path.join(HERE, 'review', 'board.png'))
    seq = ['idle_%d' % i for i in range(5)] * 2 + ['sit_0', 'sit_0', 'sit_1', 'sit_2', 'sit_3']
    big = []
    for n in seq:
        f = Image.open(os.path.join(HERE, 'review', n + '.png')); bg = Image.new('RGBA', f.size, (0, 0, 0, 255)); bg.alpha_composite(f)
        big.append(bg.convert('RGB').resize((f.width * 6, f.height * 6), 0))
    big[0].save(os.path.join(HERE, 'review', 'preview_260.gif'), save_all=True, append_images=big[1:], duration=260, loop=0, optimize=False)
