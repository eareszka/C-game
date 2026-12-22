"""P4 the baker: a domed brick oven glowing in the back wall's middle, a long floured table before it, flour sacks, a bread peel on the wall, the bed in the back right corner.

    python tools/interior_nes.py 15 art/interiors_nes/villages/plains_04_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 15
POOL = "plains"
HOUSE_W = 6

# white plaster, the bark timber, the plaster's shade; a cream blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': 'e8e0c0'}

FRAMES = 3


def design(frame=0):
    r = room(HOUSE_W, timber(post=16, beams=(30,), wainscot=10), windows=(64, 176))
    furn(r, 'vp04_oven', lambda: r.obox(104, IR.BACK + 12, 40, 12, 26, 'W', 'Z', 'Z'),
         'a big domed red brick bread oven with an arched opening glowing with orange fire and two loaves on its ledge',
         PAL, n=6, frame=frame)
    furn(r, 'vp04_sacks', lambda: sacks(r, 80, IR.BACK + 8),
         'three plump white flour sacks tied at the top, leaning together', PAL)
    furn(r, 'vp04_table', lambda: (table(r, 104, 106, 36, 10, high=9, lift=5), [on_top(r, 110 + i * 8, 102, 9, 5, 3, 3, 'C') for i in range(3)]),
         'a long wooden kitchen table on four legs, three round brown loaves of bread on it', PAL)
    wall(r, 'vp04_peel', "a long wooden baker's bread peel and a string of pretzels hanging on a wall, front view", 32, 152, 52)
    furn(r, 'vp04_bed', lambda: bed_against_wall(r, 84, 'right'),
         'a wooden bed with a cream blanket with a red stripe and a white pillow', PAL)
    return done(r, 'plains 04', PAL)
