"""P1 the beekeeper: hive boxes stacked in the back corner, a workbench under the
window with the smoker on it, honey on a wall shelf, a bed against the right wall.

    python tools/interior_nes.py 12 art/interiors_nes/villages/plains_01_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 12
POOL = "plains"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade; a honey quilt
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': 'f0bc3c'}


def design():
    r = room(HOUSE_W, timber(post=16, beams=(30,)), windows=(96,))
    rug(r, 104, 108, 30, 10)                          # flat on the boards, walked over
    furn(r, 'vp01_bench', lambda: (table(r, 92, IR.BACK + 7, 30, 7, high=9, lift=5), on_top(r, 98, IR.BACK + 4, 9, 6, 3, 3, 'h'), on_top(r, 112, IR.BACK + 4, 9, 4, 5, 3, 'I')),
         "a beekeeper's wooden workbench on four legs, a yellow honeycomb frame and a tin bee smoker on top", PAL)
    furn(r, 'vp01_hive', lambda: r.obox(140, IR.BACK + 9, 16, 8, 18, 'm', 'm', 'm'),
         'three white wooden beehive boxes stacked one on another under a flat grey lid', PAL)
    wall(r, 'vp01_jars', 'a small wooden wall shelf holding four golden honey jars, front view', 24, 124, 40,
         drop=('9c9c9c',))
    furn(r, 'vp01_bed', lambda: bed_against_wall(r, 104, 'right'),
         'a simple wooden bed with a honey-yellow quilt patterned with little hexagons and a white pillow', PAL)
    return done(r, 'plains 01', PAL)
