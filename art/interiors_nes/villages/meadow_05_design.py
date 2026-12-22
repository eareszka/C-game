"""D5 the orchard keeper: crates of apples at the back left, a cider press out at the front right, the bed against the right wall.

    python tools/interior_nes.py 44 art/interiors_nes/villages/meadow_05_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 44
POOL = "meadow"
HOUSE_W = 5

# yellow clapboard and its shadow, the side walls, the pine boards, white trim; a red quilt
PAL = {'W': 'fae488', 'Z': 'f0bc3c', 'm': 'fae488', 'T': 'd89830', 'Y': 'fcfcfc', 'R': 'b70000'}


def design():
    r = room(HOUSE_W, clapboard(), windows=(160,))
    furn(r, 'vd05_press', lambda: cider_press(r, 140, 114),
         'a wooden cider press: two posts and a beam, an iron screw pressing down into a slatted tub of apples', PAL)
    furn(r, 'vd05_crates', lambda: apple_crates(r, 84, IR.BACK + 10),
         'wooden slatted crates heaped with shiny red apples, one stacked behind the two in front', PAL)
    furn(r, 'vd05_bed', lambda: bed_against_wall(r, 92, 'right'),
         'a wooden bed with a red quilt and a white pillow', PAL)
    wall(r, 'vd05_basket', 'a woven apple picking basket hung on a wall peg, an object only', 16, 128, 42)
    return done(r, 'meadow 05', PAL)
