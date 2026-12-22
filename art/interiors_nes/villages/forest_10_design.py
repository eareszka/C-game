"""F10 the lumber family: two bunk beds against the back wall at the left, a huge two-man saw on the back wall, a long table with benches at the front right.

    python tools/interior_nes.py 37 art/interiors_nes/villages/forest_10_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 37
POOL = "forest"
HOUSE_W = 6

# white plaster, the bark timber, the plaster's shade, the heartwood boards; green blankets
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '2c6c44'}


def design():
    r = room(HOUSE_W, timber(post=24, beams=(30,), brace='down'), windows=(176,))
    furn(r, 'vf10_bunks', lambda: (bunks(r, 62, IR.BACK + 8), bunks(r, 96, IR.BACK + 8)),
         'two wooden bunk beds side by side, green blankets and white pillows on both decks, a ladder at the end', PAL)
    wall(r, 'vf10_saw', 'a two-man lumber saw seen flat from the front: one long straight horizontal grey steel blade with teeth along its bottom edge, a vertical wooden handle sticking up at its left end and another at its right end, an object only, no people', 48, 140, 40)
    furn(r, 'vf10_table', lambda: (table(r, 140, 106, 44, 10, high=9, lift=5), bench(r, 140, 116, 44)),
         'a long plain wooden table on four legs with a long bench in front of it', PAL)
    rug(r, 90, 118, 30, 8)
    return done(r, 'forest 10', PAL)
