"""S2 the rug weaver: an upright loom against the back wall at the left, a pile of folded rugs out at the front right, a rug with a sun on it hung on the wall, the sleeping mat along the back at the right.

    python tools/interior_nes.py 47 art/interiors_nes/villages/desert_02_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 47
POOL = "desert"
HOUSE_W = 6

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; a red mat
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': 'b6433d'}


def design():
    r = round_shell(HOUSE_W, sandstone(course=8), flagstones(12))
    furn(r, 'vs02_loom', lambda: loom(r, 74, back_row(74, 30, 8), w=30, dep=8, high=26),
         'an upright wooden rug loom with a half-woven red and blue patterned rug on it', PAL)
    furn(r, 'vs02_pile', lambda: rug_pile(r, *place(150, 134, 22, 8)),
         'a pile of folded woven rugs in red, blue, gold and green stacked on each other', PAL)
    wall(r, 'vs02_sun', 'a small square woven rug with a golden sun pattern on red, hung flat on a wall, an object only', 16, 162, 70)
    furn(r, 'vs02_mat', lambda: mat_bed(r, 142, back_row(142, 26, 9) + 1),
         'a woven red sleeping mat with gold stripes and a rolled pillow, lying flat', PAL)
    return done(r, 'desert 02', PAL)
