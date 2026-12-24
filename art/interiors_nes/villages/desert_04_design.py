"""S4 the astronomer: a brass telescope by the right window, a low table of star charts with a pot of scrolls at the left, the sleeping mat at the front right.

    python tools/interior_nes.py 49 art/interiors_nes/villages/desert_04_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 49
POOL = "desert"
HOUSE_W = 5

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; a night blue mat
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': '474751'}


def design():
    r = round_shell(HOUSE_W, sandstone(), flagstones(12))
    furn(r, 'vs04_scope', lambda: telescope(r, 146, back_row(146, 20, 2) + 2),
         'a brass telescope on a wooden tripod pointing up at the window', PAL)
    furn(r, 'vs04_table', lambda: (table(r, 80, back_row(80, 26, 8) + 2, 26, 8, high=6, lift=3), barrel(r, 82, back_row(80, 26, 8) + 10, w=8, high=8, dep=4, inside='W')),
         'a low wooden table with an unrolled star chart on it and a clay pot of rolled scrolls beside it', PAL)
    furn(r, 'vs04_mat', lambda: mat_bed(r, *place(132, 134, 26, 9)),
         'a woven dark blue sleeping mat with little white stars and a rolled pillow, lying flat', PAL)
    return done(r, 'desert 04', PAL)
