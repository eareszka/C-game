"""N4 the stove keeper: a big round iron stove in the middle of the back wall, its fire glowing, a kettle on it; the cot against the right wall.

    python tools/interior_nes.py 61 art/interiors_nes/villages/snow_04_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 61
POOL = "snow"
HOUSE_W = 4

# the logs, their undersides, their lit tops, the side walls, the plank floor; a grey blanket
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': '595965'}

FRAMES = 3


def design(frame=0):
    r = room(HOUSE_W, logs(course=5), windows=(96,))
    furn(r, 'vn04_stove', lambda: stove(r, 118, IR.BACK + 10, w=22, high=14, pot='N'),
         'a big round black iron stove with a glowing orange fire behind its door and a black iron kettle on top',
         PAL, n=5, frame=frame)
    furn(r, 'vn04_cot', lambda: bed_against_wall(r, 112, 'right'),
         'a narrow wooden cot with a grey wool blanket', PAL)
    wall(r, 'vn04_wood', 'a neat stack of split firewood logs, an object only', 24, 92, 60)
    return done(r, 'snow 04', PAL)
