"""P7 the shepherd: a lamb in a straw pen at the front right, a heap of fleeces at the back, the crook and bells on pegs, the bed against the left wall at the back.

    python tools/interior_nes.py 18 art/interiors_nes/villages/plains_07_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 18
POOL = "plains"
HOUSE_W = 6

# white plaster, the bark timber, the plaster's shade; a cream wool blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': 'e8e0c0'}

def design():
    r = room(HOUSE_W, timber(post=20, beams=(28,), wainscot=12), windows=(64, 128))
    furn(r, 'vp07_pen', lambda: r.obox(150, 112, 30, 14, 9, 'F', 'P', 'F'),
         'a low square pen of wooden fence rails with straw inside and a little white lamb lying in it', PAL)
    furn(r, 'vp07_fleece', lambda: r.obox(96, IR.BACK + 8, 24, 8, 7, 'm', 'm', 'm'),
         'a heap of fluffy white and cream sheep fleeces', PAL)
    wall(r, 'vp07_crook', "a wooden shepherd's crook and three brass sheep bells hanging on pegs on a wall, front view",
         32, 156, 50)
    furn(r, 'vp07_bed', lambda: bed_against_wall(r, 82, 'left'),
         'a wooden bed with a thick cream wool blanket and a white pillow', PAL)
    return done(r, 'plains 07', PAL)
