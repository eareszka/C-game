"""D1 the farmer's family: a long table with benches in the middle, a pie on it, a dinner bell on the back wall, two beds against the right wall.

    python tools/interior_nes.py 40 art/interiors_nes/villages/meadow_01_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 40
POOL = "meadow"
HOUSE_W = 6

# yellow clapboard and its shadow, the side walls, the pine boards, white trim; red gingham
PAL = {'W': 'fae488', 'Z': 'f0bc3c', 'm': 'fae488', 'T': 'd89830', 'Y': 'fcfcfc', 'R': 'b6433d'}


def design():
    r = room(HOUSE_W, clapboard(), windows=(64, 176))
    furn(r, 'vd01_table', lambda: (bench(r, 92, 96, 52), table(r, 92, 108, 52, 9, high=9, lift=5), on_top(r, 112, 104, 9, 8, 3, 4, 'C'), bench(r, 92, 118, 52)),
         'a long wooden farmhouse dinner table on four legs with a golden baked pie in the middle, a long bench behind it and one in front', PAL)
    wall(r, 'vd01_bell', 'a brass dinner bell hanging from a curled iron bracket, an object only, no people', 24, 116, 44)
    furn(r, 'vd01_bed1', lambda: bed_against_wall(r, 84, 'right'),
         'a wooden bed with a red gingham quilt and a white pillow', PAL)
    furn(r, 'vd01_bed2', lambda: bed_against_wall(r, 116, 'right'),
         'a small wooden bed with a blue patchwork quilt and a white pillow', PAL)
    return done(r, 'meadow 01', PAL)
