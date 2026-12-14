"""The new pieces beside what the game already has in each biome, all at one scale (3x).

    python art/structures/pois/size_board.py      # -> board_<biome>.png
"""
import os
from PIL import Image
from poi_design import HERE, PIECES
ST, NPC = os.path.join(HERE, '..'), os.path.join(HERE, '..', '..', '..', 'assets', 'npcs')
Z = 3
OLD = {'forest': ('4edc4a', ['landmarks/camp.png', 'entrances/large_tree.png', 'trees/tree_clumps.png', 'props/forest/axe_stump.png', 'props/forest/mushrooms.png'], ['hermit']),
       'plains': ('a8f0bc', ['houses/house0.png', 'props/plains/scarecrow.png', 'props/plains/trough.png', 'props/plains/field_gate.png', 'props/plains/altar.png'], ['swordsman']),
       'desert': ('f0e880', ['houses/house4.png', 'props/wagon_covered.png', 'props/desert/saguaro_tall.png', 'landmarks/statue.png'], []),
       'snow': ('fcfcfc', ['houses/house2.png', 'props/snow/tent.png', 'props/snow/snow_boulder.png', 'props/snow/ice_block.png'], ['sculptor', 'bather']),
       'wasteland': ('3e1c0e', ['entrances/ruins.png', 'landmarks/gate.png', 'props/wasteland/red_figure.png', 'props/wasteland/glyph_obelisk.png'], [])}
for biome, (ground, old, people) in OLD.items():
    trim = lambda im: im.crop(im.getbbox())
    top = [trim(Image.open(os.path.join(ST, f)).convert('RGBA')) for f in old]
    folk = [trim(Image.open(os.path.join(NPC, 'farmer.png')).convert('RGBA').crop((0, 0, 14, 20)))]
    new = folk + [trim(Image.open(os.path.join(HERE, 'npcs', n + '.png')).convert('RGBA').crop((0, 0, 14, 20))) for n in people]
    new += [trim(Image.open(os.path.join(HERE, n + '.png')).convert('RGBA')) for n, b, _ in PIECES if b == biome]
    rows = [folk + top, new]
    W = max(sum(i.width + 10 for i in r) for r in rows) + 10
    hs = [max(i.height for i in r) + 12 for r in rows]
    b = Image.new('RGB', (W, sum(hs) + 6), '#' + ground)
    y = 0
    for r, h in zip(rows, hs):
        x = 10
        for i in r:
            b.paste(i, (x, y + h - i.height), i)
            x += i.width + 10
        y += h
    b.resize((b.width * Z, b.height * Z), Image.NEAREST).save(os.path.join(HERE, f'board_{biome}.png'))
