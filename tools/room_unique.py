"""No two village rooms of a pool alike (the user, 2026-12-21: "no two are the same").

Two checks over a pool's installed rooms:
  shared   a PixelLab drawing (a 'vpNN_...' name) used by two rooms' designs -- each
           room's pieces are its own;
  layout   where the furniture stands, the CELL px cells its layer covers, against every
           other room of the pool: the overlap over the union (Jaccard). Over LIMIT the
           pair is flagged to be looked at on the board.

    python tools/room_unique.py plains        # exits 1 on a shared drawing or a flagged pair
"""
import glob, itertools, os, re, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LIMIT = 0.6
CELL = 8          # the grid the layouts are compared on: half a tile, as the round rooms are small


def cells(rid):
    im = Image.open(os.path.join(ROOT, 'assets', 'interiors', 'room_%d.png' % rid)).convert('RGBA')
    w = im.width // 2
    p = im.load()
    return {(x // CELL, y // CELL) for y in range(im.height) for x in range(w) if p[w + x, y][3]}


def main():
    pool = sys.argv[1]
    rooms, names = {}, {}
    for path in sorted(glob.glob(os.path.join(ROOT, 'art', 'interiors_nes', 'villages', pool + '_*_design.py'))):
        src = open(path, encoding='utf-8').read()
        rid = int(re.search(r'^ROOM_ID\s*=\s*(\d+)', src, re.M).group(1))
        if not os.path.exists(os.path.join(ROOT, 'assets', 'interiors', 'room_%d.png' % rid)):
            continue
        rooms[rid] = cells(rid)
        for n in set(re.findall(r"'(v[a-z]\d\d_\w+)'", src)):
            names.setdefault(n, []).append(rid)
    bad = 0
    for n, rids in sorted(names.items()):
        if len(rids) > 1:
            print('shared drawing %s in rooms %s' % (n, rids))
            bad += 1
    worst = []
    for a, b in itertools.combinations(sorted(rooms), 2):
        j = len(rooms[a] & rooms[b]) / max(1, len(rooms[a] | rooms[b]))
        worst.append((j, a, b))
        if j > LIMIT:
            print('rooms %d and %d: furniture in the same places (%.2f)' % (a, b, j))
            bad += 1
    worst.sort(reverse=True)
    print('%d rooms; the most alike pairs: %s' % (len(rooms), ', '.join('%d/%d %.2f' % (a, b, j) for j, a, b in worst[:3])))
    return 1 if bad else 0


if __name__ == '__main__':
    sys.exit(main())
