"""N6 the hunter: a table with two chairs in the middle under an antler chandelier, antlers on the wall, the bed along the back wall at the right.

    python tools/interior_nes.py 63 art/interiors_nes/villages/snow_06_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 63
POOL = "snow"
HOUSE_W = 6

# the logs, their undersides, their lit tops, the side walls, the plank floor; a red blanket
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': 'b6433d'}


def design():
    r = room(HOUSE_W, logs(course=7), windows=(64,))
    furn(r, 'vn06_table', lambda: (chair(r, 96, 104), table(r, 108, 108, 30, 8, high=9, lift=5), chair(r, 140, 104)),
         'a heavy wooden table on four legs with a plain wooden chair on either side', PAL)
    furn(r, 'vn06_lamp', lambda: chandelier(r, 112, 104, base=38),
         'an antler chandelier, a ring of deer antlers with lit candles, hanging on an iron chain', PAL)
    wall(r, 'vn06_antlers', 'a pair of deer antlers mounted on a small wooden plaque, an object only', 24, 96, 44)
    furn(r, 'vn06_bed', lambda: bed(r, 156, IR.BACK + 8, flip=True),
         'a wooden bed with a red wool blanket and a white pillow', PAL)
    return done(r, 'snow 06', PAL)
