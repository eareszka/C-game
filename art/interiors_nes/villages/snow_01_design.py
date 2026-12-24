"""N1 the ice fisher: his auger and a fish on a line hung on the back wall, buckets and a rod by the right wall, the cot against the left wall.

    python tools/interior_nes.py 58 art/interiors_nes/villages/snow_01_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 58
POOL = "snow"
HOUSE_W = 4

# the logs, their undersides, their lit tops, the side walls, the plank floor; an ice blue blanket
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': '84a7e9'}


def design():
    r = room(HOUSE_W, logs(), windows=(144,))
    wall(r, 'vn01_auger', 'a long iron ice auger and a frozen silver fish hanging on a line from a peg, objects only, no people', 24, 104, 46)
    furn(r, 'vn01_buckets', lambda: pails(r, against_right(16, 4, 96) - 2, 96, n=2),
         'two wooden buckets, one with a short ice fishing rod standing in it', PAL)
    furn(r, 'vn01_cot', lambda: bed_against_wall(r, 84, 'left'),
         'a narrow wooden cot with an ice blue wool blanket and a white fur over its foot', PAL)
    rug(r, 104, 118, 30, 8)
    return done(r, 'snow 01', PAL)
