"""N5 the skier: a rack of skis by the door at the left, crossed skis on the wall over the bed, the bed along the back wall at the right.

    python tools/interior_nes.py 62 art/interiors_nes/villages/snow_05_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 62
POOL = "snow"
HOUSE_W = 5

# the logs, their undersides, their lit tops, the side walls, the plank floor; a blue quilt
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': '3c5a8c'}


def design():
    r = room(HOUSE_W, logs(), windows=(160,))
    furn(r, 'vn05_rack', lambda: ski_rack(r, against_left(80) + 4, 80),
         'a wooden rack of upright skis in red, blue and natural wood with ski poles, their tips curled', PAL)
    wall(r, 'vn05_skis', 'two old wooden skis crossed in an X with two ski poles, hung on a wall, objects only', 32, 124, 46)
    furn(r, 'vn05_bed', lambda: bed(r, 128, IR.BACK + 8, flip=True),
         'a wooden bed with a blue quilt with white snowflakes and a white pillow', PAL)
    rug(r, 104, 116, 32, 10)
    return done(r, 'snow 05', PAL)
