"""N3 the sled maker: a sled half built up on trestles in the middle, his workbench along the back wall, the bed against the right wall at the front.

    python tools/interior_nes.py 60 art/interiors_nes/villages/snow_03_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 60
POOL = "snow"
HOUSE_W = 6

# the logs, their undersides, their lit tops, the side walls, the plank floor; a green blanket
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': '2c6c44'}


def design():
    r = room(HOUSE_W, logs(), windows=(64, 176))
    furn(r, 'vn03_sled', lambda: sled_trestles(r, 100, 108),
         'a wooden sled half built, its slats and curled runners, resting up on two wooden trestles', PAL)
    furn(r, 'vn03_bench', lambda: (table(r, 70, IR.BACK + 8, 50, 8, high=9, lift=5), on_top(r, 78, IR.BACK + 5, 9, 10, 2, 3, 'P')),
         "a long wooden carpenter's workbench on four legs with a plane and some planks on it", PAL)
    furn(r, 'vn03_bed', lambda: bed_against_wall(r, 120, 'right'),
         'a wooden bed with a green wool blanket and a white pillow', PAL)
    return done(r, 'snow 03', PAL)
