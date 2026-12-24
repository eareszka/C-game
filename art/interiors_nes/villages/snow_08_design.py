"""N8 the trader: a counter across the room with a brass scale on it, crates behind it at the back right, furs hung on the wall.

    python tools/interior_nes.py 65 art/interiors_nes/villages/snow_08_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 65
POOL = "snow"
HOUSE_W = 5

# the logs, their undersides, their lit tops, the side walls, the plank floor; 
PAL = {'W': '785830', 'Z': '493712', 'Y': '967448', 'm': '785830', 'T': 'b29e5c', 'R': '595965'}


def design():
    r = room(HOUSE_W, logs(course=5), windows=(80, 160))
    furn(r, 'vn08_counter', lambda: (counter(r, 104, 100), on_top(r, 114, 96, 12, 8, 5, 3, 'g')),
         'a wooden shop counter with panelled front and a brass weighing scale on top', PAL)
    furn(r, 'vn08_crates', lambda: crates(r, 140, IR.BACK + 10),
         'wooden slatted crates of goods, a tall one behind two small ones', PAL)
    wall(r, 'vn08_furs', 'three animal pelts, white, grey and brown, hung flat on wall pegs, objects only, no animals', 32, 82, 46)
    return done(r, 'snow 08', PAL)
