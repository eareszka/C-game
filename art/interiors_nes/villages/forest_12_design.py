"""F12 the storyteller: a stone fireplace with a fire in the back wall's middle, a stuffed deer head over it, an armchair beside it, a rug before it, the bed against the right wall at the front.

    python tools/interior_nes.py 39 art/interiors_nes/villages/forest_12_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 39
POOL = "forest"
HOUSE_W = 5

# white plaster, the bark timber, the plaster's shade, the heartwood boards; a forest green blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '2c5a3c'}

FRAMES = 3


def design(frame=0):
    r = room(HOUSE_W, timber(post=20, beams=(32,), wainscot=14), windows=(80, 160))
    rug(r, 98, 112, 36, 10)
    furn(r, 'vf12_fire', lambda: fireplace(r, 104, IR.BACK + 6),
         'a grey stone fireplace with a dark wooden mantel, logs burning with orange and yellow flames in its arched opening',
         PAL, n=5, frame=frame)
    wall(r, 'vf12_deer', 'a stuffed deer head with antlers mounted on a wooden shield, front view', 24, 114, 34)
    furn(r, 'vf12_chair', lambda: armchair(r, 84, 92),
         'a deep green cloth armchair with a high back and wide arms on short wooden legs', PAL)
    furn(r, 'vf12_bed', lambda: bed_against_wall(r, 118, 'right'),
         'a wooden bed with a forest green blanket and a white pillow', PAL)
    return done(r, 'forest 12', PAL)
