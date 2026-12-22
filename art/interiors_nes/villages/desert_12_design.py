"""S12 the sleeper: nothing but a hammock strung across the front of the room and the sun on the floor.

    python tools/interior_nes.py 57 art/interiors_nes/villages/desert_12_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 57
POOL = "desert"
HOUSE_W = 4

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; a sunny hammock
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': 'f0bc3c'}


def design():
    r = round_shell(HOUSE_W, sandstone(), flagstones())
    sunlight(r, 96, 112, 20, 8)
    sunlight(r, 140, 108, 18, 8)
    furn(r, 'vs12_hammock', lambda: hammock(r, 104, 123, w=34),
         'a striped red and yellow cloth hammock sagging between two wooden posts', PAL)
    return done(r, 'desert 12', PAL)
