"""D4 the hired hand: almost nothing -- a cot against the left wall, one chair, his straw hat and pitchfork on a peg.

    python tools/interior_nes.py 43 art/interiors_nes/villages/meadow_04_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 43
POOL = "meadow"
HOUSE_W = 4

# red clapboard and its shadow, the side walls, the pine boards, white trim; a grey blanket
PAL = {'W': 'b70000', 'Z': '7c0a1b', 'm': 'b70000', 'T': 'd89830', 'Y': 'fcfcfc', 'R': '595965'}


def design():
    r = room(HOUSE_W, clapboard(board=5), windows=(112,))
    furn(r, 'vd04_cot', lambda: bed_against_wall(r, 78, 'left'),
         'a plain narrow cot with a thin grey blanket and a flat pillow', PAL)
    furn(r, 'vd04_chair', lambda: chair(r, 134, 104),
         'a plain wooden chair', PAL)
    wall(r, 'vd04_hat', 'a straw hat and a three pronged wooden pitchfork hanging on a wall peg, objects only, no people', 24, 140, 46)
    return done(r, 'meadow 04', PAL)
