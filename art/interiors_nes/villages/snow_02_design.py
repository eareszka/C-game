"""N2 the furrier: a white fur coat on a stand at the back right, a coat rack by the left wall, the bed along the back wall at the left, a fur rug.

    python tools/interior_nes.py 59 art/interiors_nes/villages/snow_02_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 59
POOL = "snow"
HOUSE_W = 5

# the logs, their undersides, their lit tops, the side walls, the plank floor; a deep red quilt
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': '7c0a1b'}


def design():
    r = room(HOUSE_W, logs(course=7), windows=(96,))
    furn(r, 'vn02_coat', lambda: coat_stand(r, 150, IR.BACK + 6),
         "a long white fur coat with a dark collar on a dressmaker's stand", PAL)
    furn(r, 'vn02_rack', lambda: coat_rack(r, 110, 108),
         'a wooden standing coat rack with a red wool coat, a brown fur coat and a fur hat hung on it', PAL)
    furn(r, 'vn02_bed', lambda: bed(r, 78, IR.BACK + 8),
         'a wooden bed with a deep red quilt and a white pillow', PAL)
    rug(r, 120, 118, 34, 10)
    return done(r, 'snow 02', PAL)
