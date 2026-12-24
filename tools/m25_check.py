"""Check art against the Mother 25th rules (art/direction/MOTHER25_STYLE.md).

    python tools/m25_check.py a.png [b.png ...] [--tile 16] [--most 3]

For each picture: colours (black aside) in the whole sprite, the worst 16x16 tile, colours off
the game palette, and opaque edge pixels that are not black (a missing outline). Exit code 1 if
any picture breaks a rule. Passing is not approval.
"""
import os, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def palette():
    out = set()
    for line in open(os.path.join(ROOT, 'art', 'direction', 'game_palette.gpl')):
        p = line.split()
        if len(p) >= 3 and all(v.isdigit() for v in p[:3]):
            out.add(tuple(int(v) for v in p[:3]))
    return out


def check(path, tile=16, most=3, pal=palette()):
    im = Image.open(path).convert('RGBA')
    p = im.load()
    w, h = im.size
    cols, tiles, off, gaps = set(), {}, set(), 0
    for y in range(h):
        for x in range(w):
            c = p[x, y]
            if c[3] < 128:
                continue
            rgb = c[:3]
            if rgb not in pal:
                off.add(rgb)
            if rgb != (0, 0, 0):
                cols.add(rgb)
                tiles.setdefault((x // tile, y // tile), set()).add(rgb)
                if any(not (0 <= x + dx < w and 0 <= y + dy < h) or p[x + dx, y + dy][3] < 128
                       for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1))):
                    gaps += 1
    worst = max((len(s) for s in tiles.values()), default=0)
    bad = len(cols) > most or worst > most or off
    print('%s %s: %d colours, worst tile %d, %d off palette, %d edge px not black'
          % ('FAIL' if bad else 'ok  ', os.path.relpath(path), len(cols), worst, len(off), gaps))
    return not bad


if __name__ == '__main__':
    args = [a for a in sys.argv[1:] if not a.startswith('--')]
    most = int(sys.argv[sys.argv.index('--most') + 1]) if '--most' in sys.argv else 3
    tile = int(sys.argv[sys.argv.index('--tile') + 1]) if '--tile' in sys.argv else 16
    args = [a for a in args if a not in (str(most), str(tile))]
    ok = all([check(a, tile, most) for a in args])
    sys.exit(0 if ok else 1)
