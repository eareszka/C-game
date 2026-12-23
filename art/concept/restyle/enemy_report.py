"""Report only: every enemy's first frame on black, marked by how close it sits
to the target enemy look (few saturated colours, a black outline, flat fills).
Changes no sprite.

    python art/concept/restyle/enemy_report.py

Writes enemy_report.png, enemy_report.md and enemy_recolour_samples.png here.
"""
import colorsys, math, os, sys
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
os.chdir(ROOT)
import enemy_style as es

# what the target sheet does, as numbers
MAX_COLOURS = 6      # besides black; the target's sprites hold 3 to 6
MIN_SAT = 0.55       # mean HSV saturation of the coloured fill (greys and whites left out)
MIN_RIM = 0.60       # share of the silhouette's edge that is black
MAX_SOFT = 0.50      # share of colour edges that are a small step in lightness: soft shading

NES = ['7c7c7c', '0000fc', '0000bc', '4428bc', '940084', 'a80020', 'a81000', '881400', '503000', '007800',
       '006800', '005800', '004058', 'bcbcbc', '0078f8', '0058f8', '6844fc', 'd800cc', 'e40058', 'f83800',
       'e45c10', 'ac7c00', '00b800', '00a800', '00a844', '008888', 'f8f8f8', '3cbcfc', '6888fc', '9878f8',
       'f878f8', 'f85898', 'f87858', 'fca044', 'f8b800', 'b8f818', '58d854', '58f898', '00e8d8', '787878',
       'fcfcfc', 'a4e4fc', 'b8b8f8', 'd8b8f8', 'f8b8f8', 'f8a4c0', 'f0d0b0', 'fce0a8', 'f8d878', 'd8f878',
       'b8f8b8', 'b8f8d8', '00fcfc', 'f8d8f8']
NES = [tuple(int(h[i:i + 2], 16) for i in (0, 2, 4)) for h in NES]


def rim_black(frame):
    w, h = frame.size
    px = frame.load()
    edge = black = 0
    for y in range(h):
        for x in range(w):
            if not px[x, y][3]:
                continue
            out = any(not (0 <= x + dx < w and 0 <= y + dy < h) or not px[x + dx, y + dy][3]
                      for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))
            if out:
                edge += 1
                black += sum(px[x, y][:3]) < 60
    return black / max(1, edge)


def stats(frame):
    m = es.measure(frame)
    px = list(frame.getdata()) if not hasattr(frame, 'get_flattened_data') else list(frame.get_flattened_data())
    sats = []
    for r, g, b, a in px:
        if not a or r + g + b < 60:
            continue
        hh, s, v = colorsys.rgb_to_hsv(r / 255, g / 255, b / 255)
        if s > 0.12:                      # greys and whites are not asked to be saturated
            sats.append(s)
    sat = sum(sats) / len(sats) if sats else 1.0
    return dict(colours=m['colours'] - 1, sat=sat, rim=rim_black(frame), soft=m['soft'], w=m['w'], h=m['h'])


def verdict(s):
    off = []
    if s['colours'] > MAX_COLOURS:
        off.append('%d colours' % s['colours'])
    if s['sat'] < MIN_SAT:
        off.append('muted')
    if s['rim'] < MIN_RIM:
        off.append('weak outline')
    if s['soft'] > MAX_SOFT:
        off.append('soft shading')
    return ('match', 'partial', 'mismatch')[min(2, len(off))], off


def recolour(frame, n=4):
    """A mock-up of a fix: the fill cut to n colours, each pushed to full
    saturation and snapped to the 8-bit palette; a black line round the lot."""
    w, h = frame.size
    px = frame.load()
    fill = Image.new('RGB', (w, h))
    fp = fill.load()
    for y in range(h):
        for x in range(w):
            fp[x, y] = px[x, y][:3]
    q = fill.quantize(n + 2, method=Image.Quantize.MEDIANCUT).convert('RGB')
    qp = q.load()
    out = Image.new('RGBA', (w + 2, h + 2), (0, 0, 0, 0))
    op = out.load()
    snap = {}
    for y in range(h):
        for x in range(w):
            if not px[x, y][3]:
                continue
            c = qp[x, y]
            if sum(px[x, y][:3]) < 60:
                op[x + 1, y + 1] = (0, 0, 0, 255)
                continue
            if c not in snap:
                hh, s, v = colorsys.rgb_to_hsv(*(k / 255 for k in c))
                if s > 0.12:
                    s, v = min(1.0, s * 1.6 + 0.15), min(1.0, v * 1.1)
                t = tuple(int(k * 255) for k in colorsys.hsv_to_rgb(hh, s, v))
                snap[c] = min(NES, key=lambda p: sum((a - b) ** 2 for a, b in zip(p, t)))
            op[x + 1, y + 1] = snap[c] + (255,)
    for y in range(h + 2):                # the outline
        for x in range(w + 2):
            if op[x, y][3]:
                continue
            if any(0 <= x + dx < w + 2 and 0 <= y + dy < h + 2 and op[x + dx, y + dy][3] and op[x + dx, y + dy][:3] != (1, 1, 1)
                   for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                op[x, y] = (1, 1, 1, 255)
    for y in range(h + 2):
        for x in range(w + 2):
            if op[x, y][:3] == (1, 1, 1):
                op[x, y] = (0, 0, 0, 255)
    return out


def fit(frame, box):
    s = 2 if frame.width * 2 <= box and frame.height * 2 <= box else 1
    im = frame.resize((frame.width * s, frame.height * s), Image.NEAREST)
    if im.width > box or im.height > box:
        k = min(box / im.width, box / im.height)
        im = im.resize((max(1, int(im.width * k)), max(1, int(im.height * k))), Image.NEAREST)
    return im


def main():
    sheets, names = es.sheets(), es.names()
    try:
        font = ImageFont.truetype('consola.ttf', 12)
        big = ImageFont.truetype('consolab.ttf', 20)
    except Exception:
        font = big = ImageFont.load_default()
    CELL, COLS, HEAD = 150, 10, 44
    rows = math.ceil(len(sheets) / COLS)
    board = Image.new('RGB', (CELL * COLS, HEAD + rows * (CELL + 30)), (0, 0, 0))
    bd = ImageDraw.Draw(board)
    tone = {'match': (0, 200, 80), 'partial': (240, 190, 60), 'mismatch': (230, 60, 60)}
    lines, count, frames = [], {'match': 0, 'partial': 0, 'mismatch': 0}, {}
    for i, sh in enumerate(sheets):
        try:
            frame, _ = es.first_frame(sh['path'], sh['frames'], sh['rows'])
        except Exception as e:
            lines.append('| %d | %s | unread | %s |' % (i, names[i], e))
            continue
        frames[i] = frame
        s = stats(frame)
        v, off = verdict(s)
        count[v] += 1
        x, y = (i % COLS) * CELL, HEAD + (i // COLS) * (CELL + 30)
        im = fit(frame, CELL - 16)
        board.paste(im, (x + (CELL - im.width) // 2, y + (CELL - im.height) // 2), im)
        bd.rectangle((x + 1, y + 1, x + CELL - 2, y + CELL + 27), outline=tone[v])
        bd.text((x + 5, y + CELL - 2), ('%d %s' % (i, names[i]))[:20], fill=(255, 255, 255), font=font)
        bd.text((x + 5, y + CELL + 12), (', '.join(off) or 'ok')[:22], fill=tone[v], font=font)
        lines.append('| %d | %s | %s | %s | %d | %.2f | %.2f | %.2f |' % (
            i, names[i], v, ', '.join(off) or '', s['colours'], s['sat'], s['rim'], s['soft']))
    bd.text((8, 10), 'ENEMIES vs TARGET LOOK   green match: %d   yellow partial: %d   red mismatch: %d' % (
        count['match'], count['partial'], count['mismatch']), fill=(255, 255, 255), font=big)
    board.save(os.path.join(HERE, 'enemy_report.png'))
    with open(os.path.join(HERE, 'enemy_report.md'), 'w') as f:
        f.write('# Enemy report\n\nMeasured on frame 0. Target: at most %d colours besides black, '
                'saturation at least %.2f, at least %.0f%% of the edge black, soft colour steps at most %.0f%%.\n\n'
                'match %d, partial %d, mismatch %d\n\n| id | name | verdict | what is off | colours | saturation | black edge | soft |\n'
                '|---|---|---|---|---|---|---|---|\n' % (MAX_COLOURS, MIN_SAT, MIN_RIM * 100, MAX_SOFT * 100,
                                                    count['match'], count['partial'], count['mismatch']))
        f.write('\n'.join(lines) + '\n')

    picks = [int(a) for a in sys.argv[1:]] or [2, 29, 95]
    tiles = []
    for i in picks:
        if i in frames:
            a = frames[i]
            b = recolour(a)
            k = max(1, min(4, 220 // max(a.size)))
            tiles.append((i, a.resize((a.width * k, a.height * k), Image.NEAREST),
                          b.resize((b.width * k, b.height * k), Image.NEAREST)))
    W = sum(t[1].width + t[2].width + 60 for t in tiles) + 20
    H = max(t[2].height for t in tiles) + 70
    samp = Image.new('RGB', (W, H), (0, 0, 0))
    sd = ImageDraw.Draw(samp)
    x = 20
    for i, a, b in tiles:
        sd.text((x, 8), '%d %s: now -> mock-up' % (i, names[i]), fill=(255, 255, 255), font=font)
        samp.paste(a, (x, 40), a)
        samp.paste(b, (x + a.width + 20, 40), b)
        x += a.width + b.width + 60
    samp.save(os.path.join(HERE, 'enemy_recolour_samples.png'))
    print(count)


if __name__ == '__main__':
    main()
