"""P12 the basket maker: a tower of nested baskets in the back right corner and bundles of reeds by it, a stool with a half-woven basket out at the front right, the bed against the left wall at the back.

    python tools/interior_nes.py 23 art/interiors_nes/villages/plains_12_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 23
POOL = "plains"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade; a straw-coloured blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': 'c9a433'}

def design():
    r = room(HOUSE_W, timber(post=20, beams=(28,), brace='down'), windows=(144,))
    furn(r, 'vp12_tower', lambda: r.obox(140, IR.BACK + 9, 18, 9, 22, 'F', 'P', 'F'),
         'a tall tower of woven wicker baskets stacked inside each other', PAL)
    furn(r, 'vp12_reeds', lambda: r.obox(118, IR.BACK + 7, 16, 7, 14, 'F', 'P', 'F'),
         'upright bundles of dried reeds and willow sticks tied with twine', PAL)
    furn(r, 'vp12_stool', lambda: (stool(r, 130, 112), on_top(r, 132, 110, 7, 6, 3, 3, 'h')),
         'a low wooden stool on four legs with a half-woven yellow wicker basket on it', PAL)
    furn(r, 'vp12_bedl', lambda: bed_against_wall(r, 80, 'left'),
         'a wooden bed with a straw-coloured woven blanket and a white pillow', PAL)
    return done(r, 'plains 12', PAL)
