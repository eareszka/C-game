"""F1 the trapper: two stretching frames with pelts against the back wall, traps hung on the wall, a fur rug, the bed against the right wall.

    python tools/interior_nes.py 28 art/interiors_nes/villages/forest_01_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 28
POOL = "forest"
HOUSE_W = 5

# white plaster, the bark timber, the plaster's shade, the heartwood boards; a deep green blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'T': '815423', 'R': '2c6c44'}


def design():
    r = room(HOUSE_W, timber(post=20, beams=(28,), brace='up'), windows=(152,))
    rug(r, 96, 112, 34, 10)
    furn(r, 'vf01_frames', lambda: (pelt_frame(r, 80, IR.BACK + 3), pelt_frame(r, 106, IR.BACK + 3, hide='P')),
         'two wooden stretching frames, a brown fox pelt and a tan deer hide laced inside them with cord', PAL)
    wall(r, 'vf01_traps', 'two rusty iron leg traps and a coil of rope hung on pegs on a wall, front view', 32, 136, 44)
    furn(r, 'vf01_bed', lambda: bed_against_wall(r, 100, 'right'),
         'a wooden bed with a deep green wool blanket and a grey wolf fur thrown over its foot, a white pillow', PAL)
    return done(r, 'forest 01', PAL)
