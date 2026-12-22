"""Room 9, the lighthouse keeper's room at the foot of the tower (until 2026-12-20 the
keeper borrowed room 4, a house's kitchen), NES style: a small round room alone in
the black, after the user's reference, Mother 2's Saturn Valley house. Its walls are the
tower's white paint over stone blocks, its floor the town rooms' boards; the plank door in
the middle of the back wall and a window either side, the town rooms' sizes. A ladder on
the back wall's right goes up to the lamp room (room 10, lighthouse_top_design.py): the tower
is more than a storey (the user's rule), as the reference's ladder goes up its wall. The
keeper's table on the left, a life ring over the left window; the keeper stands by the
table, clear of the door and the ladder's foot.

    python tools/interior_nes.py 9 art/interiors_nes/lighthouse_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
from interior_nes import *

# the tower's white paint lit to dark (overworld_style 'white paint')
PAL = {'W': 'fcfcfc', 'Z': 'c6ccda', 'm': '9797aa'}
BLOCK_H, BLOCK_W = 8, 16          # painted stone blocks, the bible's squared block


def painted_stone(x, up):
    course, rc = (up - 3) // BLOCK_H, (up - 3) % BLOCK_H
    lx = (x + (course % 2) * (BLOCK_W // 2)) % BLOCK_W
    if rc == BLOCK_H - 1 or lx == 0:
        return 'm'
    if rc == 0 or lx == BLOCK_W - 1:
        return 'Z'
    return 'W'


LADDER_X = 160                    # the ladder's left column: right of the right window

# up the ladder -> the lamp room, out from its ladder down
STAIRS = [ladder_trigger(10, LADDER_X, LADDER_X)]


def design():
    r = round_room(wall=painted_stone, door='plank')
    round_ladder(r, LADDER_X, up=True)
    ring, table = art('rr_ring'), art('rr_table')
    rw, rh = ring.getbbox()[2] - ring.getbbox()[0], ring.getbbox()[3] - ring.getbbox()[1]
    sprite_rich(r, ring, 104 - rw // 2, 45 - rh, round_foot(104), choices=colours_of(ring, 3))
    tw, th = table.getbbox()[2] - table.getbbox()[0], table.getbbox()[3] - table.getbbox()[1]
    sprite_rich(r, table, 86, 110 - th, 109, choices=colours_of(table, 3),
                foot=[(86 + i, 109 - k) for i in range(tw) for k in range(3)])
    d = finish(r, 'lighthouse nes', PAL)
    d['exit'] = ROUND_EXIT
    return d
