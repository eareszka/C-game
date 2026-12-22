"""Room 10, the lighthouse's lamp room, up the ladder from the keeper's room (room 9), NES
style: the same small round room in the tower's white paint, no door, the great lamp in
the middle, and the ladder's top sinking into a dark slot in the wall's foot on the right,
over the ladder below -- the way down (the user's rule: every way in and out is on a wall).

    python tools/interior_nes.py 10 art/interiors_nes/lighthouse_top_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from interior_nes import *
from lighthouse_design import PAL, painted_stone, LADDER_X

# down the ladder -> the keeper's room, out from its ladder up
STAIRS = [ladder_trigger(9, LADDER_X, LADDER_X)]


def design():
    r = round_room(wall=painted_stone, door=None)
    round_ladder(r, LADDER_X, up=False)
    lamp = art('rr_great_lamp')
    w, h = lamp.getbbox()[2] - lamp.getbbox()[0], lamp.getbbox()[3] - lamp.getbbox()[1]
    x0, base = ROUND_MID - w // 2, 116
    sprite_rich(r, lamp, x0, base - h + 1, base, choices=colours_of(lamp, 3),
                foot=[(x0 + i, base - k) for i in range(w) for k in range(4)])
    d = finish(r, 'lighthouse top nes', PAL)
    d['exit'] = []                       # no door up here: the ladder is the way down
    return d
