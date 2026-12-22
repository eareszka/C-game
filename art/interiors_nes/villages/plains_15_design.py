"""P15 the twins: two beds side by side along the back wall, a toy chest, a rocking horse out on the floor, a crayon drawing on the wall.

    python tools/interior_nes.py 26 art/interiors_nes/villages/plains_15_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 26
POOL = "plains"
HOUSE_W = 6

# white plaster, the bark timber, the plaster's shade; a red blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': 'b6433d'}

def design():
    r = room(HOUSE_W, timber(post=20, beams=(30,), wainscot=12), windows=(64, 176))
    furn(r, 'vp15_bed_red', lambda: bed(r, 88, IR.BACK + 8),
         "a child's wooden bed with a red blanket and a white pillow, side view", PAL)
    furn(r, 'vp15_bed_blue', lambda: bed(r, 124, IR.BACK + 8),
         "a child's wooden bed with a blue blanket and a white pillow, side view", PAL)
    furn(r, 'vp15_chest', lambda: chest(r, 158, IR.BACK + 8),
         'a red painted wooden toy chest with iron bands and a brass clasp, its lid shut', PAL)
    furn(r, 'vp15_horse', lambda: rocking_horse(r, 112, 112),
         'a wooden rocking horse painted white with a red saddle', PAL)
    wall(r, 'vp15_drawing', "a child's crayon drawing of a house and a big yellow sun pinned to a wall, front view", 16, 112, 36)
    return done(r, 'plains 15', PAL)
