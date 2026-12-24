"""S5 the camel driver: a tasselled camel saddle on a stand at the back left, saddlebags piled at the right, the sleeping mat at the front.

    python tools/interior_nes.py 50 art/interiors_nes/villages/desert_05_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 50
POOL = "desert"
HOUSE_W = 6

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; a camel brown mat
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': '967448'}


def design():
    r = round_shell(HOUSE_W, sandstone(), flagstones())
    furn(r, 'vs05_saddle', lambda: saddle_stand(r, 76, back_row(76, 22, 7) + 2),
         'a red camel saddle blanket with wooden horns front and back and gold tassels, on a wooden stand', PAL)
    furn(r, 'vs05_bags', lambda: sacks(r, 150, back_row(150, 18, 4) + 4, cloth='C', shade='F'),
         'leather saddlebags and a bedroll piled together, brown leather with brass buckles', PAL)
    furn(r, 'vs05_mat', lambda: mat_bed(r, *place(100, 138, 26, 9)),
         'a woven camel brown sleeping mat with cream stripes and a rolled pillow, lying flat', PAL)
    return done(r, 'desert 05', PAL)
