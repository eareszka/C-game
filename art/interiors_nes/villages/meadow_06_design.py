"""D6 the egg seller: nesting boxes along the back wall at the right with a hen sitting on them, a table of egg baskets, the bed along the back wall at the left.

    python tools/interior_nes.py 45 art/interiors_nes/villages/meadow_06_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 45
POOL = "meadow"
HOUSE_W = 6

# yellow clapboard and its shadow, the side walls, the pine boards, white trim; a sky blue quilt
PAL = {'W': 'fae488', 'Z': 'f0bc3c', 'm': 'fae488', 'T': 'd89830', 'Y': 'fcfcfc', 'R': '84a7e9'}

FRAMES = 3


def design(frame=0):
    r = room(HOUSE_W, clapboard(board=3), windows=(64,))
    furn(r, 'vd06_boxes', lambda: nest_boxes(r, 132, IR.BACK + 8),
         'a row of four wooden nesting boxes with straw inside each', PAL)
    furn(r, 'vd06_hen', lambda: hen(r, 146, IR.BACK + 5, 12),
         'a plump round white chicken hen sitting on a nest, a short neck, a small head with a red comb and a yellow beak, not a swan or duck', PAL, frame=frame, bob=True, over=True)
    furn(r, 'vd06_table', lambda: (table(r, 116, 108, 24, 8, high=9, lift=5), on_top(r, 120, 105, 9, 7, 3, 4, 'h'), on_top(r, 130, 105, 9, 7, 3, 4, 'h')),
         'a wooden table on four legs with two woven baskets full of white and brown eggs', PAL)
    furn(r, 'vd06_bed', lambda: bed(r, 66, IR.BACK + 8),
         'a wooden bed with a sky blue quilt and a white pillow', PAL)
    return done(r, 'meadow 06', PAL)
