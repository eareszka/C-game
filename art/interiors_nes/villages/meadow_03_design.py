"""D3 the seed keeper: a cabinet of little seed drawers along the back wall, seed packets hung on the wall, the cot against the right wall.

    python tools/interior_nes.py 42 art/interiors_nes/villages/meadow_03_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 42
POOL = "meadow"
HOUSE_W = 4

# red clapboard and its shadow, the side walls, the pine boards, white trim; a mustard blanket
PAL = {'W': 'b70000', 'Z': '7c0a1b', 'm': 'b70000', 'T': 'd89830', 'Y': 'fcfcfc', 'R': 'c9a433'}


def design():
    r = room(HOUSE_W, clapboard(), windows=(144,))
    furn(r, 'vd03_cabinet', lambda: seed_cabinet(r, 92, IR.BACK + 6),
         'a wide wooden cabinet of many small seed drawers in rows, each with a brass knob and a white paper label', PAL)
    furn(r, 'vd03_cot', lambda: bed_against_wall(r, 104, 'right'),
         'a narrow wooden cot with a mustard yellow blanket and a white pillow', PAL)
    wall(r, 'vd03_packets', 'paper seed packets with pictures of carrots, beans and flowers pinned in rows, objects only', 16, 148, 40)
    return done(r, 'meadow 03', PAL)
