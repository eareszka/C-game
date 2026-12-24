"""S1 the water seller: amphorae of water round the back wall at the left, a great clay cistern at the right, the sleeping mat out in the middle.

    python tools/interior_nes.py 46 art/interiors_nes/villages/desert_01_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 46
POOL = "desert"
HOUSE_W = 5

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; an indigo mat
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': '3c5a8c'}


def design():
    r = round_shell(HOUSE_W, sandstone(), flagstones())
    furn(r, 'vs01_jars', lambda: [amphora(r, 80 + i * 9, back_row(80 + i * 9, 8, 3) + (i % 2) * 3, band=('U', 'Q', 'U')[i]) for i in range(3)],
         'three tall clay water amphorae with painted blue and red bands', PAL)
    furn(r, 'vs01_cistern', lambda: extrude(r, 146, back_row(146, 20, 6), 20, 24, 6, vase(20, 24, 'U', neck=0.5), side='D', top='U'),
         'a great round clay water cistern with a wide mouth and a painted blue band, water at its brim', PAL)
    furn(r, 'vs01_mat', lambda: mat_bed(r, *place(98, 130, 26, 9)),
         'a woven indigo sleeping mat with white stripes and a rolled pillow, lying flat', PAL)
    return done(r, 'desert 01', PAL)
