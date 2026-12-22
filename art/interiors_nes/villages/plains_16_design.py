"""P16 the widow: a rocking chair with a shawl by the window, her sewing basket, flowers on a little table under a portrait, the bed against the right wall at the front.

    python tools/interior_nes.py 27 art/interiors_nes/villages/plains_16_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 27
POOL = "plains"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade; a pink quilt
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': 'ec8476'}

def design():
    r = room(HOUSE_W, timber(post=14, beams=(22, 44)), windows=(96,))
    rug(r, 92, 104, 34, 10)                          # flat on the boards, walked over
    furn(r, 'vp16_rocker', lambda: chair(r, 96, 90, w=12, dep=7, rocker=True, cushion='R'),
         'a wooden rocking chair with a knitted shawl over its back', PAL)
    furn(r, 'vp16_basket', lambda: r.obox(118, 92, 10, 5, 5, 'F', 'P', 'F'),
         'a little round sewing basket with yarn and knitting needles', PAL)
    furn(r, 'vp16_table', lambda: side_table(r, 136, IR.BACK + 6),
         'a small wooden side table on four legs, a blue jug of red flowers on it', PAL)
    wall(r, 'vp16_portrait', 'an oval framed portrait of an old man with a white moustache, front view', 24, 134, 42)
    furn(r, 'vp16_bed', lambda: bed_against_wall(r, 116, 'right'),
         'a wooden bed with a lace-trimmed pink and white quilt and a white pillow', PAL)
    return done(r, 'plains 16', PAL)
