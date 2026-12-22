"""P3 the cobbler: boots hanging along the back wall, a low bench under the window with a shoe on its last, a rack of shoes, the bed against the left wall at the back.

    python tools/interior_nes.py 14 art/interiors_nes/villages/plains_03_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', 'tools'))
from village_room import *

ROOM_ID = 14
POOL = "plains"
HOUSE_W = 4

# white plaster, the bark timber, the plaster's shade; a brown blanket
PAL = {'W': 'fcfcfc', 'Z': '463422', 'm': 'c6ccda', 'R': '8d6b4f'}

def design():
    r = room(HOUSE_W, timber(post=12, beams=(20, 40)), windows=(144,))
    rug(r, 100, 100, 28, 10)                          # flat on the boards, walked over
    furn(r, 'vp03_bench', lambda: (table(r, 126, IR.BACK + 7, 30, 7, high=8, lift=4), on_top(r, 132, IR.BACK + 4, 8, 7, 4, 3, 'D'), on_top(r, 146, IR.BACK + 4, 8, 4, 3, 3, 'I')),
         "a cobbler's low wooden workbench on four legs, a brown leather shoe and a tin of nails on top", PAL)
    wall(r, 'vp03_boots', 'a row of four leather boots hanging by their laces from pegs on a wall, front view', 32, 92, 46)
    furn(r, 'vp03_bed', lambda: bed_against_wall(r, 78, 'left'),
         'a narrow wooden bed with a brown patched blanket and a white pillow', PAL)
    furn(r, 'vp03_rack', lambda: r.obox(against_right(18, 6, 112), 112, 18, 6, 12, 'F', 'P', 'F'),
         'a small wooden rack with three shelves of shoes and boots in pairs', PAL)
    return done(r, 'plains 03', PAL)
