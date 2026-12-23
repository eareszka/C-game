"""Builds the style sheet: each new piece beside what the game has now, and a small scene.

    python art/concept/restyle/v2/style_sheet.py

raw/ holds PixelLab's results as downloaded; this fits them (palette, old silhouette, frame
size) into fit/ and writes style_sheet.png. Nothing in assets/ is touched.
"""
import os, random, sys
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, '..', '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'art', 'direction'))
sys.path.insert(0, HERE)
import fcremap
from local_pieces import rgb, panel

os.makedirs(os.path.join(HERE, 'fit'), exist_ok=True)
_near = {}


def snap(im):
    """Every pixel onto the game's palette; alpha made hard."""
    im = im.convert('RGBA')
    out = []
    for r, g, b, a in im.get_flattened_data():
        if a < 128:
            out.append((0, 0, 0, 0)); continue
        c = (r, g, b)
        if c not in _near:
            _near[c] = c if c in fcremap.PALETTE else fcremap.nearest(c)
        out.append(tuple(_near[c]) + (255,))
    im.putdata(out)
    return im


def same_shape(new, old):
    """new, cut to old's silhouette: nothing drawn outside it, no hole left inside it."""
    new, old = new.copy(), old.convert('RGBA')
    n, o = new.load(), old.load()
    w, h = old.size
    for _ in range(12):                                   # grow colour into the holes
        todo = [(x, y) for y in range(h) for x in range(w) if o[x, y][3] and not n[x, y][3]]
        if not todo:
            break
        for x, y in todo:
            for dx, dy in ((0, -1), (-1, 0), (1, 0), (0, 1)):
                if 0 <= x + dx < w and 0 <= y + dy < h and n[x + dx, y + dy][3]:
                    n[x, y] = n[x + dx, y + dy]; break
    for y in range(h):
        for x in range(w):
            if not o[x, y][3]:
                n[x, y] = (0, 0, 0, 0)
            elif not n[x, y][3]:
                n[x, y] = (0, 0, 0, 255)
    return new


def raw(name):
    return Image.open(os.path.join(HERE, 'raw', name)).convert('RGBA')


def fit_all():
    f = {}
    old_house = Image.open(os.path.join(ROOT, 'art', 'structures', 'houses', 'house0.png'))
    f['house0'] = same_shape(snap(raw('house0.png')), old_house)
    f['tree_a'], f['tree_b'] = snap(raw('tree_a.png')), snap(raw('tree_b.png'))
    f['player'] = [snap(raw('pl%d.png' % i)).crop((1, 0, 15, 20)) for i in range(3)]
    f['npc'] = [snap(raw('npc%d.png' % i)).crop((1, 0, 15, 20)) for i in range(10)]
    f['house0'].save(os.path.join(HERE, 'fit', 'house0.png'))
    f['tree_a'].save(os.path.join(HERE, 'fit', 'tree_a.png')); f['tree_b'].save(os.path.join(HERE, 'fit', 'tree_b.png'))
    for k in ('player', 'npc'):
        strip = Image.new('RGBA', (14 * len(f[k]), 20))
        for i, im in enumerate(f[k]):
            strip.paste(im, (i * 14, 0))
        strip.save(os.path.join(HERE, 'fit', k + '.png'))
    return f


def scene(f):
    W, H = 320, 208
    im = Image.new('RGBA', (W, H), rgb('2cb844') + (255,))
    px = im.load()
    rnd = random.Random(3)
    grass = Image.open(os.path.join(HERE, 'grass.png')).convert('RGBA')
    for ty in range(0, H, 16):
        for tx in range(0, W, 16):
            c = rnd.choice([(2, 1)] * 5 + [(0, 0), (1, 0), (2, 0), (0, 1), (1, 1)])
            im.paste(grass.crop((c[0] * 16, c[1] * 16, c[0] * 16 + 16, c[1] * 16 + 16)), (tx, ty))
    water = Image.open(os.path.join(HERE, 'water.png')).convert('RGBA')
    for ty in range(0, 48, 16):
        for tx in range(224, W, 16):
            im.paste(water, (tx, ty))
    S, D = rgb('e8d880') + (255,), rgb('c0a850') + (255,)   # the street: pale sand, sparse dots
    def sand(x0, y0, x1, y1):
        for y in range(y0, y1):
            for x in range(x0, x1):
                if 0 <= x < W and 0 <= y < H:
                    px[x, y] = D if (x * 7 + y * 13) % 37 == 0 else S
    sand(0, 150, W, 174); sand(150, 128, 174, 150)
    for x in range(0, W):
        px[x, 149] = D if not 150 <= x < 174 else px[x, 149]; px[x, 174] = D
    things = [(128, f['house0'], (112, 16))]
    for x, y in ((20, 60), (40, 76), (60, 58), (250, 100), (272, 116), (294, 98), (30, 132), (286, 140), (16, 200), (60, 206), (230, 204), (300, 208)):
        things.append((y, f['tree_a'] if (x // 2) % 2 else f['tree_b'], (x - 8, y - 32)))
    things.append((170, f['player'][0], (188, 148)))
    things.append((166, f['npc'][0], (90, 146)))
    things.append((168, f['npc'][6], (236, 150)))
    for _, s, pos in sorted(things, key=lambda t: t[0]):
        im.alpha_composite(s, pos)
    d = ImageDraw.Draw(im)
    return im


def main():
    f = fit_all()
    try:
        font = ImageFont.truetype('consolab.ttf', 20); small = ImageFont.truetype('consola.ttf', 15)
    except Exception:
        font = small = ImageFont.load_default()
    BG = (24, 24, 28)
    sheet = Image.new('RGB', (1320, 2300), BG)
    d = ImageDraw.Draw(sheet)

    def up(im, k):
        return im.resize((im.width * k, im.height * k), Image.NEAREST)

    def put(im, x, y, back=None):
        if back:
            d.rectangle((x - 6, y - 6, x + im.width + 5, y + im.height + 5), fill=back)
        sheet.paste(im, (x, y), im if im.mode == 'RGBA' else None)

    d.text((16, 12), 'STYLE SHEET  -  nothing installed yet.  Left of each pair: now.  Right: new.', fill=(255, 255, 255), font=font)
    sc = up(scene(f), 4)
    d.text((16, 48), 'How the pieces sit together (mock scene, 4x)', fill=(200, 200, 210), font=small)
    put(sc.convert('RGB'), 16, 72)
    y = 72 + sc.height + 24
    G_OLD, G_NEW = rgb('4edc4a'), rgb('2cb844')
    A = lambda *p: Image.open(os.path.join(ROOT, *p)).convert('RGBA')
    d.text((16, y), 'House', fill=(200, 200, 210), font=small)
    put(up(A('art', 'structures', 'houses', 'house0.png'), 3), 22, y + 26, G_OLD)
    put(up(f['house0'], 3), 330, y + 26, G_NEW)
    d.text((650, y), 'Trees', fill=(200, 200, 210), font=small)
    old_t = [A('art', 'structures', 'trees', n) for n in ('tree_three_lobe.png', 'tree_clumps.png')]
    put(up(old_t[0], 5), 656, y + 26, G_OLD); put(up(old_t[1], 5), 746, y + 26, G_OLD)
    put(up(f['tree_a'], 5), 856, y + 26, G_NEW); put(up(f['tree_b'], 5), 946, y + 26, G_NEW)
    d.text((1060, y), 'Player', fill=(200, 200, 210), font=small)
    pl = A('assets', 'player_small.png')
    for i in range(3):
        put(up(pl.crop((i * 14, 0, i * 14 + 14, 20)), 5), 1066 + i * 78, y + 26, G_OLD)
        put(up(f['player'][i], 5), 1066 + i * 78, y + 146, G_NEW)
    d.text((650, y + 258), 'Townsperson (farmer)', fill=(200, 200, 210), font=small)
    npc = A('assets', 'npcs', 'farmer.png')
    k = 0
    for r in range(4):
        for c in range(3):
            if (r, c) in ((2, 2), (3, 2)):
                continue
            put(up(npc.crop((c * 14, r * 20, c * 14 + 14, r * 20 + 20)), 3), 656 + k * 50, y + 286, G_OLD)
            put(up(f['npc'][k], 3), 656 + k * 50, y + 360, G_NEW)
            k += 1
    y += 26 + 112 * 3 + 100
    d.text((16, y), 'Room 0 (colours only; wall goes plain)', fill=(200, 200, 210), font=small)
    put(A('assets', 'interiors', 'room_0.png').crop((30, 40, 290, 190)), 22, y + 26, (0, 0, 0))
    put(Image.open(os.path.join(HERE, 'room_0.png')).convert('RGBA').crop((30, 40, 290, 190)), 300, y + 26, (0, 0, 0))
    d.text((590, y), 'Treesqueak (colours only, every frame kept)', fill=(200, 200, 210), font=small)
    put(up(A('assets', 'enemies', '02_treesqueak.png').crop((0, 0, 80, 23)), 4), 596, y + 26, (0, 0, 0))
    put(up(Image.open(os.path.join(HERE, '02_treesqueak.png')).convert('RGBA').crop((0, 0, 80, 23)), 4), 596, y + 136, (0, 0, 0))
    y += 26 + 150 + 30
    d.text((16, y), 'Menu, dialogue and HUD windows (mock-up of the new frame)', fill=(200, 200, 210), font=small)
    put(Image.open(os.path.join(HERE, 'menu_mock.png')), 16, y + 26)
    sheet.crop((0, 0, 1320, y + 26 + 240 + 20)).save(os.path.join(HERE, 'style_sheet.png'))
    print('wrote style_sheet.png')


if __name__ == '__main__':
    main()
