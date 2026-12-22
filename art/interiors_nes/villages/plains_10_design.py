"""P10 the schoolteacher: a chalkboard on the back wall, the teacher's desk before it, three little desks facing it, the bed against the right wall at the front.

    python tools/interior_nes.py 21 art/interiors_nes/villages/plains_10_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 21
POOL = "plains"
HOUSE_W = 6

# white plaster, the bark timber, the plaster's shade; a green blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': '2c6c44'}

def design():
    r = room(HOUSE_W, timber(post=24, beams=(36,)), windows=(64, 176))
    wall(r, 'vp10_board', 'a large green chalkboard in a wooden frame with 2+2=4 written on it in white chalk, front view',
         48, 100, 50)
    furn(r, 'vp10_teacher', lambda: r.obox(104, IR.BACK + 12, 30, 9, 10, 'F', 'P', 'F'),
         "a teacher's wooden desk with a little brass bell, a stack of books and a red apple", PAL)
    for x in (88, 116, 144):
        furn(r, 'vp10_desk', lambda x=x: r.obox(x, 102, 16, 6, 8, 'F', 'P', 'F'),
             'a small wooden school desk with a slate on it', PAL)
    furn(r, 'vp10_bed', lambda: bed_against_wall(r, 120, 'right'),
         'a narrow wooden bed with a plain green blanket and a white pillow', PAL)
    return done(r, 'plains 10', PAL)
