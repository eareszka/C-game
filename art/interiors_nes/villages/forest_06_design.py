"""F6 the resin tapper: clay pots of resin along the back wall, a barrel of amber resin with a ladle out on the floor, the bed against the right wall.

    python tools/interior_nes.py 33 art/interiors_nes/villages/forest_06_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 33
POOL = "forest"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade, the heartwood boards; a fern green blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '5c7a2a'}


def design():
    r = room(HOUSE_W, timber(post=20, beams=(26,), offset=4), windows=(112,))
    furn(r, 'vf06_pots', lambda: pots(r, 92, IR.BACK + 5, n=5),
         'a row of five round brown clay pots of different heights, golden resin at their rims', PAL)
    furn(r, 'vf06_barrel', lambda: barrel(r, 110, 108, ladle=True),
         'a wooden barrel with iron hoops full of shining amber resin, an iron ladle standing in it', PAL)
    furn(r, 'vf06_bed', lambda: bed_against_wall(r, 96, 'right'),
         'a wooden bed with a fern green blanket and a white pillow', PAL)
    wall(r, 'vf06_spouts', 'two wooden buckets and a bundle of tapping spouts hung on a wall, front view', 24, 134, 42)
    return done(r, 'forest 06', PAL)
