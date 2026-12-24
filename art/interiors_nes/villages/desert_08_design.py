"""S8 the date farmer: a date palm in a pot out at the front left, baskets of dates at the back left, the sleeping mat at the back right.

    python tools/interior_nes.py 53 art/interiors_nes/villages/desert_08_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 53
POOL = "desert"
HOUSE_W = 4

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; a straw mat
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': 'c18a39'}


def design():
    r = round_shell(HOUSE_W, sandstone(course=5), flagstones(8))
    furn(r, 'vs08_palm', lambda: date_palm(r, *place(88, 128, 24, 4)),
         'a small date palm with arching green fronds and a bunch of red dates, in a round clay pot', PAL)
    furn(r, 'vs08_baskets', lambda: (barrel(r, 90, back_row(90, 10, 5) + 1, w=10, high=6, dep=5, inside='Q'), barrel(r, 101, back_row(101, 10, 5) + 1, w=10, high=6, dep=5, inside='C')),
         'two round woven baskets heaped with red and brown dates', PAL)
    furn(r, 'vs08_mat', lambda: mat_bed(r, *place(138, back_row(138, 26, 9) + 1, 26, 9), cloth='R'),
         'a woven straw sleeping mat with brown stripes and a rolled pillow, lying flat', PAL)
    return done(r, 'desert 08', PAL)
