"""P11 the fiddler: fiddles hung on the back wall, a cushioned chair and a music stand in the middle, the bed along the back wall at the right.

    python tools/interior_nes.py 22 art/interiors_nes/villages/plains_11_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 22
POOL = "plains"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade; a purple quilt
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': '5d3b8a'}

def design():
    r = room(HOUSE_W, timber(post=12, beams=(24,), wainscot=10), windows=(96,))
    rug(r, 102, 108, 32, 10)                          # flat on the boards, walked over
    furn(r, 'vp11_bed', lambda: bed(r, 130, IR.BACK + 8, flip=True),
         'a wooden bed with a purple quilt and a white pillow, side view', PAL)
    wall(r, 'vp11_fiddles', 'three wooden fiddles and a bow hanging on pegs on a wall, front view', 32, 114, 46)
    furn(r, 'vp11_chair', lambda: chair(r, 110, 100, cushion='R'),
         'a wooden chair with a red cushion', PAL)
    furn(r, 'vp11_stand', lambda: music_stand(r, 128, 96),
         'a thin black iron music stand holding a sheet of music', PAL)
    return done(r, 'plains 11', PAL)
