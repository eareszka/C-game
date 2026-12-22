"""D2 the dairy farmer: a butter churn and milk pails by the left wall, a wheel of cheese on a little table, the bed along the back wall at the right.

    python tools/interior_nes.py 41 art/interiors_nes/villages/meadow_02_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 41
POOL = "meadow"
HOUSE_W = 6

# yellow clapboard and its shadow, the side walls, the pine boards, white trim; a green quilt
PAL = {'W': 'fae488', 'Z': 'f0bc3c', 'm': 'fae488', 'T': 'd89830', 'Y': 'fcfcfc', 'R': '2c6c44'}


def design():
    r = room(HOUSE_W, clapboard(board=5), windows=(96, 144))
    furn(r, 'vd02_churn', lambda: (churn(r, against_left(84) + 4, 84), pails(r, against_left(84) + 16, 86)),
         'a tall wooden butter churn with iron hoops and a dasher handle, two tin milk pails full of white milk beside it', PAL)
    furn(r, 'vd02_cheese', lambda: (table(r, 116, 110, 18, 8, high=9, lift=6), on_top(r, 120, 107, 9, 10, 4, 5, 'h')),
         'a small wooden table on four legs with a big round yellow wheel of cheese on it', PAL)
    furn(r, 'vd02_bed', lambda: bed(r, 158, IR.BACK + 8, flip=True),
         'a wooden bed with a green quilt and a white pillow', PAL)
    wall(r, 'vd02_cow', 'a small framed painting of a black and white dairy cow in a field, an object only', 24, 120, 42)
    return done(r, 'meadow 02', PAL)
