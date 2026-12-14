"""The unique places' PixelLab drafts, batch 1 (approved by the user 2026-12-13).

    python art/structures/pois/drafts.py            # dry run: sends nothing, prints the cost
    python art/structures/pois/drafts.py --go NAME  # PAID: draft the named pieces (or 'all')

A draft gives a piece its shape. It is then drawn at its game size by the overworld's rules
(art/direction/OVERWORLD_STYLE.md): three colours and black from its material, a 1-px black
line round it, light upper left. Only pieces the game has no drawing for are here.
People are never drafted: they are built on the townsperson body (poi_npcs.py).

A row: name, place number, cells (w, h), draft size, palette, what to draw.
"""
import os, subprocess, sys
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..', '..'))

# tones from OVERWORLD_STYLE.md's material tables and the wasteland's (waste_design.py)
TONES = {
    'wood': '967448 785830 493712', 'bark': '605028 463422 2d230c',
    'stone': 'c6ccda 9797aa 595965', 'sandstone': 'f4ce80 b29e5c 785830',
    'foliage': '05c43a 058f3a 235436', 'waste': '9797aa 595965 34343e',
    'red': 'ec8476 b70000 7c0a1b', 'ice': 'fcfcfc c6ccda 5c94fc',
    'bone': 'e8e0c0 b2966a 8d6b4f', 'void': 'b69cee 664b95 301b5a', 'char': '595965 34343e 2d230c',
}
PIECES = [
    ('charcoal_mound', 3, (3, 3), '96x96', 'bark char', 'a domed charcoal burner mound of earth and stacked logs, a smoke hole on top, a small glowing vent at its foot'),
    ('stump_throne', 7, (2, 2), '64x64', 'bark foliage', 'a wide tree stump carved into a throne with a tall back, moss on the seat'),
    ('tall_mushroom', 7, (1, 2), '32x64', 'red bone', 'one tall mushroom with a round red cap and a thick pale stem'),
    ('weapon_rack', 15, (2, 2), '64x64', 'wood stone', 'a wooden rack holding three old swords upright'),
    ('rope_post', 15, (1, 2), '32x64', 'wood bone', 'a short thick wooden fence post, a pale rope wrapped three times round its middle with both loose ends hanging down'),
    ('scarecrow_wrong', 16, (1, 2), '32x64', 'wood bone', 'a farm scarecrow with a blank sack head lolling sideways onto its shoulder, no hat, straight wooden crossbar arms, straw at the cuffs, torn shirt'),
    ('long_table', 17, (6, 2), '192x64', 'wood bone', 'a very long wooden banquet table laid with plates, bread and jugs, front view'),
    ('chair', 17, (1, 2), '32x64', 'wood', 'a plain wooden dining chair seen from the front'),
    ('wagon_burnt', 23, (3, 2), '96x64', 'char wood', 'the burnt wreck of a wagon, only black charred curved ribs standing over a broken wooden bed, no canvas cover, one wheel missing'),
    ('wagon_tipped', 23, (3, 2), '96x64', 'wood char', 'a wooden wagon tipped on its side as a barricade, wheels facing out'),
    ('cactus_man', 26, (2, 3), '64x96', 'foliage wood', 'a plain green saguaro cactus with two raised arms, no face, an old brown cowboy hat on top and a long open brown coat hung on it'),
    ('chess_king', 27, (1, 2), '32x64', 'sandstone', 'a weathered sandstone chess king, half sunk in sand'),
    ('chess_knight', 27, (1, 2), '32x64', 'sandstone', 'a weathered sandstone chess knight, a horse head'),
    ('chess_rook', 27, (1, 2), '32x64', 'sandstone', 'a sandstone castle tower chess piece, plain thick cylinder, flat top with square battlements'),
    ('hot_spring', 30, (5, 4), '160x128', 'stone ice', 'a wide shallow natural hot spring, a flat oval of light blue water full to the brim, a low ring of round grey stones, filling the whole picture'),
    ('ice_bench', 31, (2, 2), '64x64', 'ice wood', 'a wooden workbench with a half carved block of ice and a chisel on it'),
    ('pedestal', 31, (2, 1), '64x32', 'stone', 'a low wide plain stone pedestal with an empty top'),
    ('snow_mound', 34, (2, 1), '64x32', 'ice', 'a low rounded mound of fresh snow hiding something'),
    ('pulpit', 36, (2, 3), '64x96', 'waste', 'a church pulpit of dark grey stone, a wide raised box with a panelled front, a sloped book stand on top, short steps at its side'),
    ('red_figure_turned', 36, (1, 2), '32x64', 'red', 'a thin faceless red humanoid figure standing perfectly still, head turned to its left'),
    ('eye_pool', 40, (4, 3), '128x96', 'void', 'one giant almond shaped eye lying flat, wide open, pale lilac eyeball, big round purple iris, black slit pupil, thick dark purple lids all round'),
]


def palette(name, mats):
    tones = ['000000'] + sorted({t for m in mats.split() for t in TONES[m].split()})
    im = Image.new('RGB', (16 * len(tones), 16))
    for i, t in enumerate(tones):
        im.paste(tuple(bytes.fromhex(t)), (16 * i, 0, 16 * i + 16, 16))
    p = os.path.join(HERE, 'pal', name + '.png')
    im.save(p)
    return p


def command(row, paid):
    name, _, _, size, mats, what = row
    return ['pixellab-cli', '--subject', 'poi-' + name, '--yes' if paid else '--dry-run', 'sprite',
            'pixel art, NES style, ' + what + ', flat colours, simple bold shape',
            '--size', size, '--name', name, '--palette', palette(name, mats),
            '--outline', 'single color black outline', '--shading', 'flat shading',
            '--detail', 'low detail', '--view', 'low top-down', '--transparent']


if __name__ == '__main__':
    paid = sys.argv[1:2] == ['--go']
    want = sys.argv[2:] if paid else ['all']
    rows = [r for r in PIECES if 'all' in want or r[0] in want]
    for r in rows:
        out = subprocess.run(command(r, paid), cwd=ROOT, capture_output=True, text=True, encoding='utf-8', errors='replace')
        print(f'== {r[0]} (#{r[1]}, {r[2][0]}x{r[2][1]} cells) exit {out.returncode}')
        print((out.stdout + out.stderr).strip())
