"""N10 the snowshoe maker: snowshoes hanging in a row on the back wall, his bench in the middle, the bed against the left wall.

    python tools/interior_nes.py 67 art/interiors_nes/villages/snow_10_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 67
POOL = "snow"
HOUSE_W = 5

# the logs, their undersides, their lit tops, the side walls, the plank floor; a pine green blanket
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': '3c5a2c'}


def design():
    r = room(HOUSE_W, logs(course=7), windows=(80,))
    wall(r, 'vn10_shoes', 'four wooden snowshoes with woven rawhide webbing hanging in a row, objects only', 48, 112, 46)
    furn(r, 'vn10_bench', lambda: (bench(r, 110, 112, 30, dep=6, high=8), on_top(r, 116, 108, 8, 10, 2, 4, 'C')),
         'a low wooden workbench with a half-made snowshoe frame and coils of rawhide on it', PAL)
    furn(r, 'vn10_bed', lambda: bed_against_wall(r, 80, 'left'),
         'a wooden bed with a pine green blanket and a white pillow', PAL)
    return done(r, 'snow 10', PAL)
