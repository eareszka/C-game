"""F3 the woodcarver: a long bench across the back wall with his tools and small carvings, a half-carved bear rising from a log in the middle, the bed against the right wall at the front.

    python tools/interior_nes.py 30 art/interiors_nes/villages/forest_03_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 30
POOL = "forest"
HOUSE_W = 6

# white plaster, the bark timber, the plaster's shade, the heartwood boards; a dark green blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '235436'}


def design():
    r = room(HOUSE_W, timber(post=24, beams=(30,), wainscot=12), windows=(64, 176))
    furn(r, 'vf03_bench', lambda: (table(r, 72, IR.BACK + 8, 64, 8, high=9, lift=5), [on_top(r, 80 + i * 14, IR.BACK + 5, 9, 5, 4, 3, 'C') for i in range(4)]),
         "a long wooden carpenter's workbench on four legs with four little carved wooden animals standing on it", PAL)
    furn(r, 'vf03_bear', lambda: bear_statue(r, 120, 104),
         'a brown bear sitting up, carved in wood, its lower half still a rough uncut log', PAL)
    wall(r, 'vf03_tools', 'chisels, a mallet and a drawknife hung in a row on a wall, front view', 32, 152, 44)
    furn(r, 'vf03_bed', lambda: bed_against_wall(r, 118, 'right'),
         'a wooden bed with a dark green blanket and a white pillow', PAL)
    return done(r, 'forest 03', PAL)
