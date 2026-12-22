"""P8 the potter: tall shelves of pots along the back wall at the left, the kick wheel out right of the middle, the bed along the back wall at the right.

    python tools/interior_nes.py 19 art/interiors_nes/villages/plains_08_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 19
POOL = "plains"
HOUSE_W = 5

# white plaster, the bark timber, the plaster's shade; a green blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': '2c6c44'}

def design():
    r = room(HOUSE_W, timber(post=14, beams=(34,)), windows=(96, 160))
    rug(r, 92, 100, 30, 10)                          # flat on the boards, walked over
    furn(r, 'vp08_shelves', lambda: r.obox(78, IR.BACK + 6, 40, 6, 24, 'F', 'P', 'F'),
         'tall wooden shelves full of clay pots, jugs and bowls in reds and browns', PAL)
    furn(r, 'vp08_wheel', lambda: wheel(r, 120, 108),
         "a potter's wooden kick wheel with a wet grey clay pot on it and a little stool beside it", PAL)
    furn(r, 'vp08_bedr', lambda: bed(r, 156, IR.BACK + 8, flip=True),
         'a wooden bed with a green blanket and a white pillow', PAL)
    return done(r, 'plains 08', PAL)
