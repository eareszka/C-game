"""N12 the lonely one: only a bed against the left wall and a frosted window with a candle in it.

    python tools/interior_nes.py 69 art/interiors_nes/villages/snow_12_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 69
POOL = "snow"
HOUSE_W = 4

# the logs, their undersides, their lit tops, the side walls, the plank floor; a dark blanket
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': '474751'}


def design():
    r = room(HOUSE_W, logs(), windows=(128,))
    frost_window(r, 128, 15)
    furn(r, 'vn12_bed', lambda: bed_against_wall(r, 86, 'left'),
         'a plain wooden bed with a dark grey wool blanket and a white pillow', PAL)
    return done(r, 'snow 12', PAL)
