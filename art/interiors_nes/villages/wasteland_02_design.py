"""W2 the watcher: one chair in the middle of the floor, turned to face the back wall, and on the wall a single painted eye.

    python tools/interior_nes.py 71 art/interiors_nes/villages/wasteland_02_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 71
POOL = "wasteland"
HOUSE_W = 4

# the dark stone, its joints, the side walls, the slate floor; 
PAL = {'W': '34343e', 'Z': '1e1e24', 'm': '292931', 'T': '595965', 'R': '7c0a1b'}


def design():
    r = room(HOUSE_W, dark_brick(seed=3), windows=())
    wall(r, 'vw02_eye', 'a single large eye painted on a dark wall in white and red paint, wide open, flat, an object only', 24, 116, 46)
    furn(r, 'vw02_chair', lambda: chair_away(r, 122, 104),
         'a plain wooden chair seen from behind, facing away', PAL)
    return done(r, 'wasteland 02', PAL)
