"""N11 the sauna house: two tiers of slatted benches along the back wall, a stove heaped with hot stones at the front right, a bucket and ladle by it.

    python tools/interior_nes.py 68 art/interiors_nes/villages/snow_11_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 68
POOL = "snow"
HOUSE_W = 6

# the logs, their undersides, their lit tops, the side walls, the plank floor; 
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': 'c18a39'}


def design():
    r = room(HOUSE_W, logs(course=5), windows=())
    furn(r, 'vn11_benches', lambda: sauna_benches(r, 64, IR.BACK + 12, w=74),
         'two tiers of pale slatted wooden sauna benches, the upper one behind the lower', PAL)
    furn(r, 'vn11_stove', lambda: stone_stove(r, 150, 114),
         'a black iron sauna stove heaped with grey stones, a wooden bucket of water with a ladle beside it', PAL)
    return done(r, 'snow 11', PAL)
