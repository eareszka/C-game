"""W1 the scavenger: a heap of mismatched gears and scrap at the back right, the cot against the left wall.

    python tools/interior_nes.py 70 art/interiors_nes/villages/wasteland_01_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 70
POOL = "wasteland"
HOUSE_W = 5

# the dark stone, its joints, the side walls, the slate floor; a grey blanket
PAL = {'W': '34343e', 'Z': '1e1e24', 'm': '292931', 'T': '595965', 'R': '595965'}


def design():
    r = room(HOUSE_W, dark_brick(), windows=(80,))
    furn(r, 'vw01_heap', lambda: scrap_heap(r, 130, IR.BACK + 14),
         'a heap of rusty mismatched gears, cogs, pipes and metal plates', PAL)
    furn(r, 'vw01_cot', lambda: bed_against_wall(r, 86, 'left'),
         'a low iron cot with a thin grey blanket', PAL)
    return done(r, 'wasteland 01', PAL)
