"""P13 the painter: an easel with a painting of the village in the middle of the floor, canvases leaning at the back, a palette dropped on the floor, the bed against the right wall at the back.

    python tools/interior_nes.py 24 art/interiors_nes/villages/plains_13_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 24
POOL = "plains"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade; a paint-splattered blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': 'b6433d'}

def design():
    r = room(HOUSE_W, timber(post=16, beams=(34,)), windows=(96, 144))
    rug(r, 100, 120, 30, 8)                          # flat on the boards, walked over
    furn(r, 'vp13_canvases', lambda: r.obox(92, IR.BACK + 5, 24, 5, 16, 'm', 'm', 'F'),
         'several blank and painted canvases on wooden frames leaning against each other', PAL)
    furn(r, 'vp13_easel', lambda: easel(r, 112, 104),
         "a wooden painter's easel holding a canvas painted with a little village of thatched cottages", PAL)
    furn(r, 'vp13_bed', lambda: bed_against_wall(r, 88, 'right'),
         'a wooden bed with a white blanket splattered with spots of paint and a white pillow', PAL)
    return done(r, 'plains 13', PAL)
