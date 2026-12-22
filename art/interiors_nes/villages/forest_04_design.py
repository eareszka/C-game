"""F4 the bowyer: a wall of bows on the back wall at the left, a quiver stand near the left wall, the work table in the middle with arrows on it, the bed along the back wall at the right.

    python tools/interior_nes.py 31 art/interiors_nes/villages/forest_04_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 31
POOL = "forest"
HOUSE_W = 5

# white plaster, the bark timber, the plaster's shade, the heartwood boards; an olive blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '3c5a2c'}


def design():
    r = room(HOUSE_W, timber(post=16, beams=(34,), brace='down', offset=8), windows=(160,))
    wall(r, 'vf04_bows', 'five curved wooden hunting bows with their strings, hung upright side by side on a peg rail, objects only, no people', 48, 80, 50)
    furn(r, 'vf04_quiver', lambda: quiver_stand(r, against_left(78) + 4, 78),
         'a wooden stand with a brown leather quiver full of arrows hung on it', PAL)
    furn(r, 'vf04_table', lambda: (table(r, 106, 104, 30, 8, high=9, lift=5), on_top(r, 112, 101, 9, 16, 1, 3, 'P')),
         'a wooden work table on four legs with a bundle of arrows and a bow stave lying on it', PAL)
    furn(r, 'vf04_bed', lambda: bed(r, 136, IR.BACK + 8, flip=True),
         'a wooden bed with an olive green blanket and a white pillow', PAL)
    return done(r, 'forest 04', PAL)
