"""F5 the charcoal burner: a black iron stove glowing at the back, sacks of charcoal against the right of the back wall, the bed against the left wall.

    python tools/interior_nes.py 32 art/interiors_nes/villages/forest_05_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 32
POOL = "forest"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade, the heartwood boards; a green blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '2c6c44'}

FRAMES = 3


def design(frame=0):
    r = room(HOUSE_W, timber(post=16, beams=(30,), wainscot=8), windows=(96,))
    furn(r, 'vf05_stove', lambda: stove(r, 112, IR.BACK + 8, w=18, high=12, pot='N'),
         'a squat black iron stove with a round chimney stub, its open fire door glowing orange and red with coals',
         PAL, n=5, frame=frame)
    furn(r, 'vf05_sacks', lambda: sacks(r, 140, IR.BACK + 9, cloth='C', shade='F'),
         'three plump brown burlap sacks tied at the neck, black charcoal showing at the top', PAL)
    furn(r, 'vf05_bed', lambda: bed_against_wall(r, 80, 'left'),
         'a wooden bed with a sooty green blanket and a grey pillow', PAL)
    wall(r, 'vf05_shovel', 'a long-handled iron coal shovel and an iron poker crossed, hanging on a wall peg, objects only, no people, no creatures', 24, 92, 40)
    return done(r, 'forest 05', PAL)
