"""S7 the storyteller's tent: cushions round a low table at the back left, out of the door's way, a brass teapot steaming on it, a rug before them.

    python tools/interior_nes.py 52 art/interiors_nes/villages/desert_07_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 52
POOL = "desert"
HOUSE_W = 4

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; a wine red rug
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': '7c0a1b'}

FRAMES = 3


def design(frame=0):
    r = round_shell(HOUSE_W, sandstone(), flagstones())
    rug(r, 108, 126, 34, 10)
    fy = back_row(94, 20, 8) + 4
    furn(r, 'vs07_table', lambda: (cushions_table(r, 94, fy, spots=((-8, 0), (-1, 9), (13, 9))), on_top(r, 100, fy - 3, 6, 6, 5, 3, 'g')),
         'a low dark wooden table with a brass teapot on it, red, blue and green floor cushions round it', PAL)
    steam(r, 107, fy - 14, frame, fy - 3)
    return done(r, 'desert 07', PAL)
