"""F2 the mushroom forager: a drying rack strung with mushrooms against the left of the back wall, the bed along the back wall at the right, a basket of mushrooms out on the floor.

    python tools/interior_nes.py 29 art/interiors_nes/villages/forest_02_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 29
POOL = "forest"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade, the heartwood boards; a moss green quilt
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '4a6b2a'}


def design():
    r = room(HOUSE_W, timber(post=16, beams=(24, 40)), windows=(144,))
    furn(r, 'vf02_rack', lambda: mushroom_rack(r, 90, IR.BACK + 6),
         'a wooden drying rack with strings of drying brown and pale mushrooms hanging from its top bar', PAL)
    furn(r, 'vf02_bed', lambda: bed(r, 122, IR.BACK + 8, flip=True),
         'a wooden bed with a moss green quilt and a white pillow', PAL)
    furn(r, 'vf02_basket', lambda: barrel(r, 132, 112, w=12, high=6, dep=6, inside='W'),
         'a round wicker basket heaped with white and brown forest mushrooms', PAL)
    wall(r, 'vf02_jars', 'a small wooden wall shelf with three glass jars of pickled mushrooms, front view', 24, 100, 40)
    return done(r, 'forest 02', PAL)
