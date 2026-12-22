"""P5 the candle maker: a rack of drying candles in the back left, a wax pot on a little stove, lit candles on a wall shelf, the bed against the right wall at the front.

    python tools/interior_nes.py 16 art/interiors_nes/villages/plains_05_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 16
POOL = "plains"
HOUSE_W = 5

# white plaster, the bark timber, the plaster's shade; a dark blue quilt
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': '37387b'}

def design():
    r = room(HOUSE_W, timber(post=16, beams=(24, 44)), windows=(160,))
    furn(r, 'vp05_rack', lambda: candle_rack(r, 78, IR.BACK + 8),
         'a wooden drying rack with rows of long white candles hanging by their wicks', PAL)
    furn(r, 'vp05_pot', lambda: stove(r, 114, IR.BACK + 8),
         'a small black iron stove, its fire door glowing red, an iron pot of melted yellow wax on top', PAL)
    wall(r, 'vp05_candles', 'a plain wooden plank shelf on a wall holding five white wax candles of different heights with small flames, an object, no people', 24, 134, 42)
    furn(r, 'vp05_bed', lambda: bed_against_wall(r, 116, 'right'),
         'a wooden bed with a dark blue quilt dotted with little yellow stars and a white pillow', PAL)
    return done(r, 'plains 05', PAL)
