"""S10 the well digger: a winch with rope coiled on its drum at the back left, buckets at the right, the sleeping mat at the front, a pick on the wall.

    python tools/interior_nes.py 55 art/interiors_nes/villages/desert_10_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 55
POOL = "desert"
HOUSE_W = 5

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; a grey mat
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': '595965'}


def design():
    r = round_shell(HOUSE_W, sandstone(course=8), flagstones())
    furn(r, 'vs10_winch', lambda: winch(r, 78, back_row(78, 22, 6) + 2),
         'a wooden well winch: two posts, a drum wound with thick rope, an iron crank handle', PAL)
    furn(r, 'vs10_buckets', lambda: pails(r, 150, back_row(150, 16, 4) + 4, n=2),
         'two wooden buckets with rope handles', PAL)
    furn(r, 'vs10_mat', lambda: mat_bed(r, *place(106, 134, 26, 9)),
         'a woven grey sleeping mat with white stripes and a rolled pillow, lying flat', PAL)
    wall(r, 'vs10_pick', 'an iron pickaxe and a short shovel crossed on a wall, objects only, no people', 16, 76, 74)
    return done(r, 'desert 10', PAL)
