"""Batch 2's pieces at game size, a board a biome: each beside the player, a house, the
game's own pieces of that ground and batch 1's, so size and style can be judged together. 3x.

    python art/structures/pois/board2.py      # -> art/structures/pois/board2_<biome>.png, board2_all.png
"""
import os
from PIL import Image, ImageDraw
from poi_design2 import HERE, PIECES
ST, ROOT = os.path.join(HERE, '..'), os.path.join(HERE, '..', '..', '..')
Z = 3
OLD = {'forest': ('4edc4a', ['houses/house0.png', 'trees/tree_clumps.png', 'props/forest/lean_to.png', 'pois/charcoal_mound.png', 'pois/stump_throne.png']),
       'plains': ('a8f0bc', ['houses/house0.png', 'props/plains/scarecrow.png', 'props/plains/haystack.png', 'pois/long_table.png', 'pois/weapon_rack.png']),
       'desert': ('f0e880', ['houses/house4.png', 'props/desert/saguaro_tall.png', 'pois/cactus_man.png', 'pois/wagon_tipped.png']),
       'snow': ('fcfcfc', ['houses/house2.png', 'props/snow/tent.png', 'pois/hot_spring.png', 'pois/ice_bench.png']),
       'wasteland': ('3e1c0e', ['entrances/ruins.png', 'props/wasteland/red_figure.png', 'pois/pulpit.png', 'pois/eye_pool.png']),
       'coast': ('f0e880', ['houses/house4.png', 'landmarks/boat.png', 'pois/chair.png'])}
trim = lambda im: im.crop(im.getbbox())
player = Image.open(os.path.join(ROOT, 'assets', 'npcs', 'farmer.png')).convert('RGBA').crop((0, 0, 14, 20))
boards = []
for biome, (ground, old) in OLD.items():
    top = [('player', player)] + [(os.path.basename(f)[:-4], trim(Image.open(os.path.join(ST, f)).convert('RGBA'))) for f in old]
    names = [n for n, b, _ in PIECES if b == biome and not n.endswith(('_f1', '_f2'))]
    new = [('player', player)] + [(n.replace('_f0', ''), trim(Image.open(os.path.join(HERE, n + '.png')).convert('RGBA'))) for n in names]
    if biome == 'wasteland':
        new = [(n, Image.new('RGBA', (48, 48), (0x97, 0x97, 0xaa, 255)) if n == 'blank_cell' else i) for n, i in new]
    rows = [top, new]
    W = max(sum(i.width + 10 for _, i in r) for r in rows) + 10
    hs = [max(i.height for _, i in r) + 22 for r in rows]
    b = Image.new('RGB', (W * Z, sum(hs) * Z), '#' + ground)
    d = ImageDraw.Draw(b)
    y = 0
    for k, (r, h) in enumerate(zip(rows, hs)):
        x = 10
        for name, i in r:
            big = i.resize((i.width * Z, i.height * Z), Image.NEAREST)
            b.paste(big, (x * Z, (y + h) * Z - big.height - 6), big)
            d.text((x * Z, y * Z + 4), ('NEW ' if k else '') + name, fill='white' if biome == 'wasteland' else 'black')
            x += i.width + 10
        y += h
    b.save(os.path.join(HERE, f'board2_{biome}.png')); boards.append(b)
W = max(b.width for b in boards)
a = Image.new('RGB', (W, sum(b.height for b in boards)), '#404040')
y = 0
for b in boards:
    a.paste(b, (0, y)); y += b.height
a.save(os.path.join(HERE, 'board2_all.png')); print(a.size)
