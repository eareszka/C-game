"""W7 the radio keeper: a table at the back wall with an old radio crackling on it, its dial glowing; a chair before it, the cot against the left wall.

    python tools/interior_nes.py 76 art/interiors_nes/villages/wasteland_07_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 76
POOL = "wasteland"
HOUSE_W = 5

# the dark stone, its joints, the side walls, the slate floor; a grey blanket
PAL = {'W': '34343e', 'Z': '1e1e24', 'm': '292931', 'T': '595965', 'R': '595965'}

FRAMES = 3


def design(frame=0):
    r = room(HOUSE_W, dark_brick(seed=5), windows=(160,))
    furn(r, 'vw07_radio', lambda: radio(r, 116, IR.BACK + 8),
         'a small wooden table with an old valve radio on it, a cloth speaker grille and a glowing orange dial', PAL, n=5, frame=frame)
    furn(r, 'vw07_chair', lambda: chair_away(r, 124, 96),
         'a plain wooden chair seen from behind, facing the table', PAL)
    furn(r, 'vw07_cot', lambda: bed_against_wall(r, 84, 'left'),
         'a low iron cot with a thin grey blanket', PAL)
    return done(r, 'wasteland 07', PAL)
