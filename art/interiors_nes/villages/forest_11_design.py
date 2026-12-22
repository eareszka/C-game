"""F11 the fern gardener: a long planter of ferns along the back wall at the right, a fern in a pot as tall as the player out at the front in the middle, the bed along the back wall at the left.

    python tools/interior_nes.py 38 art/interiors_nes/villages/forest_11_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 38
POOL = "forest"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade, the heartwood boards; a leaf green blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '3c7a3c'}


def design():
    r = room(HOUSE_W, timber(post=16, beams=(28,), offset=8), windows=(112,))
    furn(r, 'vf11_planters', lambda: (planter(r, 126, IR.BACK + 6, w=30)),
         'a long wooden planter box full of dark earth with small green ferns growing in it', PAL)
    furn(r, 'vf11_fern', lambda: tall_fern(r, 104, 118),
         'a huge green fern with long arching fronds in a round brown clay pot', PAL)
    furn(r, 'vf11_bed', lambda: bed(r, 92, IR.BACK + 8),
         'a wooden bed with a leaf green blanket and a white pillow', PAL)
    wall(r, 'vf11_can', 'a tin watering can and a trowel hung on a wall, front view', 24, 140, 42)
    return done(r, 'forest 11', PAL)
