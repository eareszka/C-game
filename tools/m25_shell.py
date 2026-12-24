"""The restyle's room shell, as a pass over a freshly exported room picture (Mother 25th style,
art/direction/MOTHER25_STYLE.md).

The town rooms were restyled after they were built (tools/restyle_recolour.py rooms, then the
windows of tools/first_house_style.py), so re-running a design brought the old colours back. A
design that sets M25 = <wall key> now gets both passes from tools/interior_nes.py on export:

    plain back and side walls in the room's wall colour, one floor tone (b04800),
    the window panes white, the first house's window (black surround, white frame, two panes).

    python tools/m25_shell.py N [N ...]     # apply to assets/interiors/room_N.png by hand
"""
import os, sys
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import restyle_recolour as RC

# wall colour by room (the restyle's, rooms 0-6; 7 and the stairwell 11 are house 6's)
WALL = {**RC.WALL, 7: 'f8c8a0', 11: 'f8c8a0'}
K, W = RC.rgb('000000'), RC.rgb('fcfcfc')
OLD_FRAME = RC.rgb('94703d')


def windows(im):
    """The first house's window over each old one: the window in the back wall, 16 px, as
    tools/first_house_style.room draws it."""
    p = im.load()
    for wx in range(0, 320 - 15):
        for wy in range(0, im.height - 15):
            if p[wx, wy][:3] != OLD_FRAME or not p[wx, wy][3]:
                continue
            if any(p[wx + i, wy][:3] != OLD_FRAME or p[wx + i, wy + 15][:3] != OLD_FRAME or
                   p[wx, wy + i][:3] != OLD_FRAME or p[wx + 15, wy + i][:3] != OLD_FRAME for i in range(16)):
                continue
            for y in range(16):
                for x in range(16):
                    white = 0 < y < 15 and x < 15 and (x == 3 or x > 3 and y in (1, 7, 13, 14) or x in (1, 2) and y == 14)
                    p[wx + x, wy + y] = (W if white else K) + (255,)


def apply(path, n):
    """Restyle room n's picture at path in place: walls, floor, panes (restyle_recolour.room),
    then windows."""
    RC.WALL.update(WALL)
    if n == 11:                       # the stairwell: no back wall, only the house's boards and window
        im = Image.open(path).convert('RGBA')
        RC.swap(im, dict({f: 'b04800' for f in RC.FLOOR}, **{'84a7e9': 'fcfcfc'}), (0, 0, 320, im.height))
        im.save(path)
    else:
        RC.room(path, n)              # keeps the window's wooden frame, so windows() still finds it
    im = Image.open(path).convert('RGBA')
    windows(im)
    im.save(path)


if __name__ == '__main__':
    for a in sys.argv[1:]:
        apply(os.path.join(ROOT, 'assets', 'interiors', 'room_%s.png' % a), int(a.split('_')[0]))
