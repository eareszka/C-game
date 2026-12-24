"""W5 the empty room: nothing but a rug, a black hole drawn in its middle.

    python tools/interior_nes.py 74 art/interiors_nes/villages/wasteland_05_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 74
POOL = "wasteland"
HOUSE_W = 4

# the dark stone, its joints, the side walls, the slate floor; a dull blue rug
PAL = {'W': '34343e', 'Z': '1e1e24', 'm': '292931', 'T': '595965', 'R': '474751'}


def design():
    r = room(HOUSE_W, dark_brick(seed=19), windows=(112,))
    rug_hole(r, 104, 116, w=44, dep=16)
    return done(r, 'wasteland 05', PAL)
