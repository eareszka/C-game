"""N9 the elder: a carved totem post at the back left, a chest at the foot of the bed, the bed against the right wall with a heavy quilt.

    python tools/interior_nes.py 66 art/interiors_nes/villages/snow_09_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 66
POOL = "snow"
HOUSE_W = 4

# the logs, their undersides, their lit tops, the side walls, the plank floor; a heavy red quilt
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': '7c0a1b'}


def design():
    r = room(HOUSE_W, logs(), windows=(144,))
    furn(r, 'vn09_totem', lambda: totem(r, 94, IR.BACK + 5),
         'a carved wooden totem post of stacked faces painted red, blue and black, spread wings at the top', PAL)
    furn(r, 'vn09_chest', lambda: chest(r, 120, 116, w=16, high=9, paint='C'),
         'an old carved wooden chest with iron bands and a brass clasp', PAL)
    furn(r, 'vn09_bed', lambda: bed_against_wall(r, 96, 'right'),
         'a wooden bed with a thick heavy red quilt piled high and a white pillow', PAL)
    return done(r, 'snow 09', PAL)
