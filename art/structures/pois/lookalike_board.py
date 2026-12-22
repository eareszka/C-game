"""Batch 2's drafts at game size (halved: a draft is 32 px a cell, the game 16), each beside
the player, a house of its biome and the things already in the game it could be taken for.
The user's rule (2026-12-15): no place like anything already in the world, proportions right.

    python art/structures/pois/lookalike_board.py      # -> art/structures/pois/lookalike_board.png
"""
import glob, os
from PIL import Image, ImageDraw
from drafts2 import HERE, PIECES, ROOT
ST = os.path.join(HERE, '..')
Z, PAD = 3, 8
GROUND = {'forest': '4edc4a', 'plains': 'a8f0bc', 'desert': 'f0e880', 'snow': 'c6ccda', 'waste': '3e1c0e', 'coast': 'f0e880'}
# piece: (biome, house, kin...)
KIN = {
    'piano':          ('forest', 'houses/house0.png', 'props/forest/lean_to.png', 'props/plains/barrel.png'),
    'bathtub':        ('forest', 'houses/house0.png', 'props/plains/trough.png', 'props/snow/ice_block.png'),
    'fallen_balloon': ('plains', 'houses/house0.png', 'props/plains/haystack.png', 'props/snow/tent.png'),
    'birdhouse_pole': ('plains', 'houses/house0.png', 'props/forest/nest_stump.png', 'props/plains/scarecrow.png', 'props/desert/fence_post.png'),
    'rope_swing':   ('forest', 'houses/house0.png', 'trees/tree_clumps.png', 'entrances/large_tree.png', 'props/forest/mossy_stump.png'),
    'key_tree':     ('forest', 'houses/house0.png', 'trees/dead_tree.png', 'entrances/large_tree.png', 'props/forest/nest_stump.png'),
    'laundry_line': ('forest', 'houses/house0.png', 'props/forest/lean_to.png', 'landmarks/camp.png', 'props/desert/fence_post.png'),
    'bandstand':    ('plains', 'houses/house0.png', 'landmarks/well.png', 'props/plains/altar.png', 'entrances/stonehenge.png'),
    'giant_boot':   ('plains', 'houses/house0.png', 'props/plains/wheelbarrow.png', 'props/forest/hollow_log.png'),
    'kite_tree':    ('plains', 'houses/house0.png', 'trees/tree_clumps.png', 'props/plains/scarecrow.png'),
    'hourglass':    ('desert', 'houses/house4.png', 'props/wasteland/glyph_obelisk.png', 'landmarks/statue.png', 'props/desert/saguaro_tall.png'),
    'rain_cloud':   ('desert', 'houses/house4.png', 'entrances/oasis.png'),
    'snow_door':    ('snow', 'houses/house2.png', 'landmarks/gate.png', 'landmarks/cairn.png'),
    'fishing_hole': ('snow', 'houses/house2.png', 'props/snow/ice_block.png', 'props/snow/tent.png'),
    'snow_globe':   ('snow', 'houses/house2.png', 'props/snow/tent.png', 'props/snow/ice_block.png'),
    'staircase':    ('waste', 'entrances/ruins.png', 'props/wasteland/fallen_wall.png', 'landmarks/gate.png', 'props/wasteland/glyph_obelisk.png'),
    'bottle_heap':  ('coast', 'houses/house4.png', 'props/plains/clay_pots.png', 'props/plains/barrel.png', 'landmarks/boat.png'),
    'armchair':     ('coast', 'houses/house4.png', 'pois/chair.png', 'landmarks/boat.png'),
}
player = Image.open(os.path.join(ROOT, 'assets', 'npcs', 'farmer.png')).convert('RGBA').crop((0, 0, 14, 20))
trim = lambda im: im.crop(im.getbbox()) if im.getbbox() else im


def drafts(name):
    fs = sorted(glob.glob(os.path.join(ROOT, 'pixellab-out', 'poi-' + name.replace('_', '-'), 'sprites', 'v*', '*.png')))
    out = []
    for f in fs:
        im = Image.open(f).convert('RGBA')
        out.append((os.path.basename(os.path.dirname(f)), trim(im.resize((im.width // 2, im.height // 2), Image.NEAREST))))
    return out


rows = []
DROPPED = {'rope_swing', 'key_tree', 'kite_tree', 'bottle_heap'}
for name, place, *_ in [r for r in PIECES if r[0] not in DROPPED]:
    biome, house, *kin = KIN[name]
    items = [('player', player), ('house', trim(Image.open(os.path.join(ST, house)).convert('RGBA')))]
    items += [('NEW ' + v, im) for v, im in drafts(name)]
    items += [(os.path.basename(k)[:-4], trim(Image.open(os.path.join(ST, k)).convert('RGBA'))) for k in kin]
    h = max(i.height for _, i in items) * Z + 14
    w = sum(max(i.width * Z, 70) + PAD for _, i in items) + PAD + 110
    r = Image.new('RGB', (w, h + PAD), '#' + GROUND[biome])
    d = ImageDraw.Draw(r)
    d.rectangle((0, 0, 104, h + PAD), fill='#202020'); d.text((4, 4), f'{place} {name}', fill='white')
    x = 110
    for label, im in items:
        big = im.resize((im.width * Z, im.height * Z), Image.NEAREST)
        r.paste(big, (x, h - big.height), big)
        d.text((x, 2), label, fill='black' if biome != 'waste' else 'white')
        x += max(big.width, 70) + PAD
    rows.append(r)
W = max(r.width for r in rows)
b = Image.new('RGB', (W, sum(r.height for r in rows)), '#404040')
y = 0
for r in rows:
    b.paste(r, (0, y)); y += r.height
b.save(os.path.join(HERE, 'lookalike_board.png')); print(b.size)
