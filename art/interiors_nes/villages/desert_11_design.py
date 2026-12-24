"""S11 the potter of jars: a domed kiln at the back left, two big jars at the back right, a stand of painted amphorae out at the front, the sleeping mat at the front left.

    python tools/interior_nes.py 56 art/interiors_nes/villages/desert_11_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 56
POOL = "desert"
HOUSE_W = 6

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; a red mat
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': 'b70000'}


def design():
    r = round_shell(HOUSE_W, sandstone(), flagstones(12))
    furn(r, 'vs11_kiln', lambda: kiln(r, 76, back_row(76, 20, 8), w=20, dep=8, high=18),
         'a domed clay brick kiln with an arched mouth glowing red inside', PAL)
    furn(r, 'vs11_stand', lambda: amphora_stand(r, *place(124, 138, 30, 6)),
         'a low wooden stand with three painted amphorae with red, blue and green bands', PAL)
    furn(r, 'vs11_jars', lambda: (amphora(r, 150, back_row(150, 10, 3) + 2, w=10, high=14, band='h'), amphora(r, 162, back_row(162, 10, 3) + 4, w=10, high=16, band='U')),
         'two big clay storage jars with painted yellow and blue bands', PAL)
    furn(r, 'vs11_mat', lambda: mat_bed(r, *place(72, 136, 26, 9)),
         'a woven red sleeping mat with gold stripes and a rolled pillow, lying flat', PAL)
    return done(r, 'desert 11', PAL)
