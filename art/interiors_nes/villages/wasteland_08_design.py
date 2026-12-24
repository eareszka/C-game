"""W8 the doll house: shelves of little dolls along the back wall, all turned to the door, a small bed against the right wall.

    python tools/interior_nes.py 77 art/interiors_nes/villages/wasteland_08_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 77
POOL = "wasteland"
HOUSE_W = 4

# the dark stone, its joints, the side walls, the slate floor; a faded red blanket
PAL = {'W': '34343e', 'Z': '1e1e24', 'm': '292931', 'T': '595965', 'R': 'b6433d'}


def design():
    r = room(HOUSE_W, dark_brick(seed=29), windows=())
    furn(r, 'vw08_dolls', lambda: doll_shelves(r, 94, IR.BACK + 6),
         'wooden shelves full of little old dolls in faded dresses, all sitting turned to the left', PAL)
    furn(r, 'vw08_bed', lambda: bed_against_wall(r, 108, 'right'),
         "a small child's bed with a faded red blanket and a white pillow", PAL)
    return done(r, 'wasteland 08', PAL)
