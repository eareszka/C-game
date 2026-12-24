"""W6 the mask maker: a wall of blank white masks along the back wall, a bench in the middle with a mask on it, the bed against the right wall.

    python tools/interior_nes.py 75 art/interiors_nes/villages/wasteland_06_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 75
POOL = "wasteland"
HOUSE_W = 6

# the dark stone, its joints, the side walls, the slate floor; a dark red blanket
PAL = {'W': '34343e', 'Z': '1e1e24', 'm': '292931', 'T': '595965', 'R': '5d1e1f'}


def design():
    r = room(HOUSE_W, dark_brick(seed=23), windows=())
    wall(r, 'vw06_masks', 'rows of blank white oval masks with empty eye holes hung on a dark wall, objects only, no people', 64, 96, 50)
    furn(r, 'vw06_bench', lambda: (bench(r, 108, 110, 32, dep=6, high=8), on_top(r, 118, 106, 8, 7, 3, 4, 'W')),
         'a low wooden workbench with one blank white mask lying on it', PAL)
    furn(r, 'vw06_bed', lambda: bed_against_wall(r, 112, 'right'),
         'a plain bed with a dark red blanket and a grey pillow', PAL)
    return done(r, 'wasteland 06', PAL)
