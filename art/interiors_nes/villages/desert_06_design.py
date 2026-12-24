"""S6 the glassblower: a small brick furnace glowing at the back right, shelves of coloured bottles out at the front right, the sleeping mat along the back at the left.

    python tools/interior_nes.py 51 art/interiors_nes/villages/desert_06_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 51
POOL = "desert"
HOUSE_W = 5

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; a green mat
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': '2c6c44'}


def design():
    r = round_shell(HOUSE_W, sandstone(course=7), flagstones())
    furn(r, 'vs06_furnace', lambda: furnace(r, 146, back_row(146, 20, 8)),
         "a small glassblower's clay brick furnace with a round glowing orange mouth", PAL)
    furn(r, 'vs06_shelves', lambda: jar_shelves(r, *place(146, 132, 22, 5), w=22, dep=5, high=24),
         'wooden shelves of glass bottles and vases in blue, green, red and amber glass', PAL)
    furn(r, 'vs06_mat', lambda: mat_bed(r, 84, back_row(84, 26, 9) + 1),
         'a woven green sleeping mat with gold stripes and a rolled pillow, lying flat', PAL)
    return done(r, 'desert 06', PAL)
