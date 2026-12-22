"""S8 the date farmer: a date palm in a pot at the back right, baskets of dates by it, the sleeping mat at the back left.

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
    furn(r, 'vs08_palm', lambda: date_palm(r, 140, back_row(140, 24, 4) + 2),
         'a small date palm with arching green fronds and a bunch of red dates, in a round clay pot', PAL)
    furn(r, 'vs08_baskets', lambda: (barrel(r, 136, 126, w=10, high=6, dep=5, inside='Q'), barrel(r, 148, 122, w=10, high=6, dep=5, inside='C')),
         'two round woven baskets heaped with red and brown dates', PAL)
    furn(r, 'vs08_mat', lambda: mat_bed(r, 88, back_row(88, 26, 9) + 1, cloth='R'),
         'a woven straw sleeping mat with brown stripes and a rolled pillow, lying flat', PAL)
    return done(r, 'desert 08', PAL)
