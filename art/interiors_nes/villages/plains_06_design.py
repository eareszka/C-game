"""P6 the clockmaker: a tall clock against the back wall, the desk of tiny gears in the middle, little clocks on the wall, the bed against the left wall at the back.

    python tools/interior_nes.py 17 art/interiors_nes/villages/plains_06_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 17
POOL = "plains"
HOUSE_W = 5

# white plaster, the bark timber, the plaster's shade; a grey blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': '848694'}

def design():
    r = room(HOUSE_W, timber(post=24, beams=(30,), brace='down'), windows=(80,))
    rug(r, 96, 112, 34, 10)                          # flat on the boards, walked over
    furn(r, 'vp06_clock', lambda: clock(r, 154, IR.BACK + 6),
         'a tall grandfather clock in dark wood with a round brass face and a glass door showing its pendulum', PAL)
    furn(r, 'vp06_desk', lambda: r.obox(100, IR.BACK + 12, 34, 10, 10, 'F', 'P', 'F'),
         "a clockmaker's wooden desk covered in tiny brass gears, a magnifying lens and an open pocket watch", PAL)
    wall(r, 'vp06_clocks', 'four small round wall clocks of different sizes and woods hung together on a wall, front view',
         32, 104, 42)
    furn(r, 'vp06_bed', lambda: bed_against_wall(r, 80, 'left'),
         'a wooden bed with a plain grey wool blanket and a white pillow', PAL)
    return done(r, 'plains 06', PAL)
