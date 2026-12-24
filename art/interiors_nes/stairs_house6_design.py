"""Room 11, the stairwell of the tall red-brick house (rooms 6 and 7), NES style, after
the user's reference (2026-12-20), Mother 1's Rosemary's House: the door in room 6's right
wall leads here, not straight upstairs -- a staircase alone in the black, in the rooms' own boards: a landing
with a door standing at 45 degrees at the bottom left, a flight of board treads up at 45
degrees, a landing with a door at the top right into room 7 (whose door is in its left
wall). Left and right climb the flight (SLOPE). See stairwell() in tools/interior_nes.py.

    python tools/interior_nes.py 11 art/interiors_nes/stairs_house6_design.py
"""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
from interior_nes import *

M25 = 11          # the restyle's shell and furniture on export (tools/m25_shell.py, m25_furniture.py)

PAL = {'m': 'bcbeca'}                # the boards are the rooms' own T (IR.BASE)
SLOPE = True

# its doors: the lower to room 6, the upper to room 7 (each room's door to here: their
# STAIRS, house6_design and house7_design)
STAIRS = well_triggers(6, 7)


def design():
    r = stairwell()
    for wx, wy in r.windows:                # the house's curtains, as over its rooms' windows (house6_design)
        sprite(r, art('s_curtains'), wx, wy - 1, {'K': '000000', 'm': 'e8e0c0', 'a': 'a4aaba'}, wy,
               cut=lambda x, y: 8 <= x <= 15 and y >= 8)
    d = finish(r, 'stairwell house 6 nes', PAL)
    d['exit'] = []                     # no doormat: the doors are the ways out
    return d
