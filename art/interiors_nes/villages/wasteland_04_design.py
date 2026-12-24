"""W4 the lamp tender: lamps standing everywhere, a red one at the back flickering, the cot against the right wall.

    python tools/interior_nes.py 73 art/interiors_nes/villages/wasteland_04_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 73
POOL = "wasteland"
HOUSE_W = 5

# the dark stone, its joints, the side walls, the slate floor; a grey blanket
PAL = {'W': '34343e', 'Z': '1e1e24', 'm': '292931', 'T': '595965', 'R': '595965'}

FRAMES = 3


def design(frame=0):
    r = room(HOUSE_W, dark_brick(), windows=())
    furn(r, 'vw04_red', lambda: lamp(r, 118, IR.BACK + 4, shade='Q'),
         'a standing lamp with a red glass shade glowing red', PAL, n=4, frame=frame)
    for i, (x, fy) in enumerate(((90, IR.BACK + 5), (100, 116), (150, 120))):
        furn(r, 'vw04_lamp', lambda x=x, fy=fy: lamp(r, x, fy),
             'a thin black standing lamp with a dim yellow cloth shade', PAL)
    furn(r, 'vw04_cot', lambda: bed_against_wall(r, 96, 'right'),
         'a low iron cot with a thin grey blanket', PAL)
    return done(r, 'wasteland 04', PAL)
