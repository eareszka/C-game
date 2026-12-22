"""F9 the herb witch: a cauldron hanging over coals in the middle, shelves of herb jars against the back wall at the left, herbs drying on the wall, the bed against the right wall.

    python tools/interior_nes.py 36 art/interiors_nes/villages/forest_09_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 36
POOL = "forest"
HOUSE_W = 5

# white plaster, the bark timber, the plaster's shade, the heartwood boards; a sage blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '4f6a3a'}


def design():
    r = room(HOUSE_W, timber(post=16, beams=(30,), brace='up', offset=8), windows=(144,))
    furn(r, 'vf09_shelves', lambda: jar_shelves(r, 78, IR.BACK + 6),
         'tall wooden shelves full of little glass jars of green herbs, amber oils and blue powders', PAL)
    furn(r, 'vf09_cauldron', lambda: cauldron(r, 110, 104),
         'a black iron cauldron of bubbling green brew hanging by a chain from a tripod of wooden poles over glowing coals', PAL)
    wall(r, 'vf09_herbs', 'bundles of dried herbs and flowers hanging upside down from a wooden peg rail on a wall, front view', 40, 124, 36)
    furn(r, 'vf09_bed', lambda: bed_against_wall(r, 104, 'right'),
         'a wooden bed with a sage green blanket and a white pillow', PAL)
    return done(r, 'forest 09', PAL)
