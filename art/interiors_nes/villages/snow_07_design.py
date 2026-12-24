"""N7 the knitter: an armchair at the back left with a basket of yarn by it, a huge half-knitted scarf trailing out over the floor, the cot against the right wall.

    python tools/interior_nes.py 64 art/interiors_nes/villages/snow_07_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 64
POOL = "snow"
HOUSE_W = 4

# the logs, their undersides, their lit tops, the side walls, the plank floor; a mustard scarf
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': 'c9a433'}


def design():
    r = room(HOUSE_W, logs(), windows=(112,))
    furn(r, 'vn07_chair', lambda: (armchair(r, 92, IR.BACK + 10, cloth='R'), barrel(r, 112, IR.BACK + 10, w=8, high=5, dep=4, inside='Q')),
         'a deep mustard yellow armchair, a little wicker basket of red and white balls of yarn beside it', PAL)
    scarf(r, 104, 92, length=46)
    furn(r, 'vn07_cot', lambda: bed_against_wall(r, 100, 'right'),
         'a narrow wooden cot with a knitted mustard and red blanket', PAL)
    return done(r, 'snow 07', PAL)
