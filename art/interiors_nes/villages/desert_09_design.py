"""S9 the snake charmer: a basket at the back right with a cobra rising from it, swaying, the sleeping mat at the left, a flute on the wall.

    python tools/interior_nes.py 54 art/interiors_nes/villages/desert_09_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 54
POOL = "desert"
HOUSE_W = 4

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; a green mat
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': '5c7a2a'}

FRAMES = 3


def design(frame=0):
    r = round_shell(HOUSE_W, sandstone(), flagstones(12))
    fy = back_row(140, 12, 6) + 1
    furn(r, 'vs09_basket', lambda: barrel(r, 140, fy, w=12, high=8, dep=6, inside='D'),
         'a round lidless wicker snake charmer basket, dark inside', PAL)
    furn(r, 'vs09_snake', lambda: snake(r, 141, fy - 3, 8),
         'a green cobra with its hood spread and a pale belly, rising up straight', PAL, frame=frame, bob=True, over=True)
    furn(r, 'vs09_mat', lambda: mat_bed(r, 90, back_row(90, 26, 9) + 2),
         'a woven green sleeping mat with gold stripes and a rolled pillow, lying flat', PAL)
    wall(r, 'vs09_flute', "a snake charmer's gourd flute with two reed pipes hung on a wall peg, an object only", 16, 160, 72)
    return done(r, 'desert 09', PAL)
