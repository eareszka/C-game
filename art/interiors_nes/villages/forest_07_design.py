"""F7 the owl hermit: an owl on a branch perch at the back, a cot against the left wall, piles of books at the front right.

    python tools/interior_nes.py 34 art/interiors_nes/villages/forest_07_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 34
POOL = "forest"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade, the heartwood boards; a dark moss blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '31452a'}


def design():
    r = room(HOUSE_W, timber(post=12, beams=(36,)), windows=(96, 144))
    furn(r, 'vf07_perch', lambda: owl_perch(r, 120, IR.BACK + 4),
         'a brown owl with a pale round face sitting on a wooden branch perch on a tall post', PAL)
    furn(r, 'vf07_cot', lambda: bed_against_wall(r, 80, 'left'),
         'a low narrow cot with a dark moss green blanket and a flat pillow', PAL)
    furn(r, 'vf07_books', lambda: book_piles(r, 132, 114),
         'piles of old leather bound books in red, blue and green stacked on the floor', PAL)
    wall(r, 'vf07_shelf', 'a wooden wall shelf crowded with old books and a stub of candle, front view', 32, 92, 40)
    return done(r, 'forest 07', PAL)
