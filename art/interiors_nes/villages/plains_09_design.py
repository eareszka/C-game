"""P9 the old soldier: a cot along the back wall with a footlocker at its end, an armour stand by the right wall, one chair, a medal on the wall.

    python tools/interior_nes.py 20 art/interiors_nes/villages/plains_09_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 20
POOL = "plains"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade; a grey army blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': '595965'}

def design():
    r = room(HOUSE_W, timber(post=16, beams=(30,), brace='up'), windows=(144,))
    rug(r, 98, 118, 28, 8)                          # flat on the boards, walked over
    furn(r, 'vp09_cot', lambda: bed(r, 92, IR.BACK + 8),
         "a plain soldier's cot with a grey wool army blanket folded neatly, side view", PAL)
    furn(r, 'vp09_trunk', lambda: r.obox(122, IR.BACK + 8, 18, 7, 8, 'F', 'P', 'F'),
         'an old army footlocker trunk with iron bands and a faded red star painted on it', PAL)
    furn(r, 'vp09_armour', lambda: armour_stand(r, against_right(12, 5, 100), 100),
         'a wooden armour stand holding a dented iron helmet and a breastplate', PAL)
    furn(r, 'vp09_chair', lambda: chair(r, 110, 106),
         'a simple wooden chair', PAL)
    wall(r, 'vp09_medal', 'a small framed old military medal with a ribbon, front view', 16, 100, 38)
    return done(r, 'plains 09', PAL)
