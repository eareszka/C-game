"""F8 the tanner: a stretching frame at the back left, hides hung on the back wall, a big tanning vat at the front right, the bed along the back wall at the right.

    python tools/interior_nes.py 35 art/interiors_nes/villages/forest_08_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 35
POOL = "forest"
HOUSE_W = 6

# white plaster, the bark timber, the plaster's shade, the heartwood boards; a pine green blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '2c4a2c'}


def design():
    r = room(HOUSE_W, timber(post=18, beams=(24, 38), wainscot=10), windows=(176,))
    furn(r, 'vf08_frame', lambda: pelt_frame(r, 68, IR.BACK + 3, w=24, high=26, hide='P'),
         'a big wooden stretching frame with a tan cow hide laced inside it with cord', PAL)
    wall(r, 'vf08_hides', 'two flat rectangular tanned leather hides, brown and tan, nailed flat at their corners, objects only, no animals, no people', 48, 104, 48)
    furn(r, 'vf08_vat', lambda: vat(r, 160, 114),
         'a big round wooden tanning vat with iron hoops full of dark brown liquid, a wooden paddle leaning in it', PAL)
    furn(r, 'vf08_bed', lambda: bed(r, 150, IR.BACK + 8, flip=True),
         'a wooden bed with a pine green blanket and a white pillow', PAL)
    return done(r, 'forest 08', PAL)
