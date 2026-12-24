"""W3 the barracks sleepers: three bunks in a row along the back wall, all the same -- one with a shape under its blanket.

    python tools/interior_nes.py 72 art/interiors_nes/villages/wasteland_03_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 72
POOL = "wasteland"
HOUSE_W = 6

# the dark stone, its joints, the side walls, the slate floor; grey blankets
PAL = {'W': '34343e', 'Z': '1e1e24', 'm': '292931', 'T': '595965', 'R': '595965'}


def design():
    r = room(HOUSE_W, dark_brick(seed=11), windows=(64, 176))
    for x in (62, 96):
        furn(r, 'vw03_bunk', lambda x=x: bunks(r, x, IR.BACK + 8),
             'a plain iron bunk bed, grey blankets and white pillows on both decks, a ladder at the end', PAL)
    furn(r, 'vw03_shape', lambda: bunks(r, 130, IR.BACK + 8),
         'a plain iron bunk bed, grey blankets and white pillows, a still human-sized lump under the lower blanket', PAL)
    return done(r, 'wasteland 03', PAL)
