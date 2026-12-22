"""S3 the spice trader: shelves of spice jars on both sides of the back wall, open sacks of red and gold spice out at the front left.

    python tools/interior_nes.py 48 art/interiors_nes/villages/desert_03_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 48
POOL = "desert"
HOUSE_W = 4

# the pyramid's sandstone lit, its joints, the side turned away, the floor's slabs; 
PAL = {'W': 'f4ce80', 'Z': 'b29e5c', 'm': '967448', 'T': 'd7a175', 'R': 'c9a433'}


def design():
    r = round_shell(HOUSE_W, sandstone(course=5), flagstones(8))
    furn(r, 'vs03_shelfl', lambda: jar_shelves(r, 88, back_row(88, 16, 5), w=16, dep=5, high=22),
         'narrow wooden shelves crowded with little clay spice jars in red, gold and brown', PAL)
    furn(r, 'vs03_shelfr', lambda: jar_shelves(r, 146, back_row(146, 16, 5), w=16, dep=5, high=22),
         'narrow wooden shelves with glass jars of green herbs, orange powders and dried chilies', PAL)
    furn(r, 'vs03_sacks', lambda: spice_sacks(r, 104, 124),
         'three open burlap sacks rolled down at the mouth, heaped with red, gold and brown spice', PAL)
    return done(r, 'desert 03', PAL)
