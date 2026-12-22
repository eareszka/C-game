"""P14 the birdkeeper: a big brass cage hung on the back wall, a bird on a tall stand at the back left and another out at the front right, the bed against the left wall at the front.

    python tools/interior_nes.py 25 art/interiors_nes/villages/plains_14_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 25
POOL = "plains"
HOUSE_W = 5

# white plaster, the bark timber, the plaster's shade; a sky-blue blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': '84a7e9'}

def design():
    r = room(HOUSE_W, timber(post=16, beams=(26,)), windows=(80,))
    rug(r, 104, 100, 34, 10)                          # flat on the boards, walked over
    wall(r, 'vp14_cage', 'a big round brass birdcage hanging from a hook with a little yellow bird inside, front view', 32, 118, 52)
    for x, fy in ((96, IR.BACK + 12), (150, 112)):
        furn(r, 'vp14_stand', lambda x=x, fy=fy: bird_stand(r, x, fy),
             'a tall wooden stand with a small domed birdcage on top holding a blue bird', PAL)
    furn(r, 'vp14_bed', lambda: bed_against_wall(r, 120, 'left'),
         'a wooden bed with a sky-blue blanket with a pattern of white feathers and a white pillow', PAL)
    return done(r, 'plains 14', PAL)
