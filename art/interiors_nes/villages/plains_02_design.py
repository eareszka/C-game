"""P2 the weaver: a big loom against the back wall, a basket of yarn by it, skeins on pegs, the bed against the right wall at the back.

    python tools/interior_nes.py 13 art/interiors_nes/villages/plains_02_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 13
POOL = "plains"
HOUSE_W = 5

# white plaster, the bark timber, the plaster's shade; a red blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': 'b6433d'}

def design():
    r = room(HOUSE_W, timber(post=20, beams=(24,), brace='up'), windows=(80, 160))
    furn(r, 'vp02_loom', lambda: loom(r, 92, IR.BACK + 10, high=26),
         'a big wooden floor loom with a half-woven red and blue striped blanket stretched on it', PAL)
    furn(r, 'vp02_yarn', lambda: r.obox(132, IR.BACK + 7, 14, 6, 6, 'P', 'P', 'F'),
         'a wicker basket full of round balls of coloured yarn', PAL)
    wall(r, 'vp02_skeins', 'skeins of coloured wool yarn hanging from three wooden pegs on a wall, front view', 24, 132, 40)
    furn(r, 'vp02_bed', lambda: bed_against_wall(r, 86, 'right'),
         'a wooden bed with a woven blanket striped in blue and red and a white pillow', PAL)
    return done(r, 'plains 02', PAL)
