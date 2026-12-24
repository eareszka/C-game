"""The town rooms' furniture in the Mother 25th style (art/direction/MOTHER25_STYLE.md).

Every piece is on a room picture's furniture layer (the right half of assets/interiors/room_N.png).
This cuts each piece there at its exact place, has PixelLab redraw it in the style, fits the
drawing back to the piece's own silhouette in at most three palette colours and black, and pastes
it over the piece whenever the room is exported. The silhouette (alpha) never changes, so the
room's depth picture, collision and every route stay exactly as they were.

    python tools/m25_furniture.py cut room_0 [room_1 ...]   # pieces -> art/interiors_nes/m25/<room>/
    python tools/m25_furniture.py draw room_0 [--yes]       # PixelLab: <piece>_raw.png (dry run without --yes)
    python tools/m25_furniture.py fit room_0                # raw -> <piece>.png, on the palette, checked
    python tools/m25_furniture.py apply room_0              # paste over assets/interiors/room_0.png
    python tools/m25_furniture.py board room_0 ...          # before/after board, scratch

A piece's folder may hold <piece>.png drawn by hand: fit leaves a piece alone once it exists unless
--refit is given. tools/interior_nes.py runs apply after export for designs with M25 set.
"""
import json, os, subprocess, sys
from collections import Counter, deque
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
OUT = os.path.join(ROOT, 'art', 'interiors_nes', 'm25')
ROOMS = os.path.join(ROOT, 'assets', 'interiors')
W = 320
sys.path.insert(0, HERE)

PROMPT = ("repaint as a Mother 1 / EarthBound Beginnings 25th anniversary NES Famicom sprite: "
          "{what}; keep the exact same shape, size, outline and the 45 degree oblique top and right side; "
          "thick black outline, flat fills, only three colours plus black, shading by black checker dither, "
          "no gradients, no anti-aliasing, simple and chunky")


def palette():
    out = []
    for line in open(os.path.join(ROOT, 'art', 'direction', 'game_palette.gpl')):
        p = line.split()
        if len(p) >= 3 and all(v.isdigit() for v in p[:3]):
            out.append(tuple(int(v) for v in p[:3]))
    return out


PAL = palette()
K = (0, 0, 0)
lum = lambda c: 0.3 * c[0] + 0.59 * c[1] + 0.11 * c[2]
dist = lambda a, b: sum((u - v) ** 2 for u, v in zip(a, b))


def room_png(room):
    return os.path.join(ROOMS, room + '.png')


def pieces_of(im, gap=1):
    """The furniture layer's pieces: 8-connected groups of opaque pixels, joining any that come
    within gap pixels of each other (a curtain's two panels are one piece)."""
    px = im.load()
    opaque = {(x, y) for y in range(im.height) for x in range(W, 2 * W) if px[x, y][3]}
    seen, out = set(), []
    for q in sorted(opaque, key=lambda q: (q[1], q[0])):
        if q in seen:
            continue
        group, todo = [], deque([q])
        seen.add(q)
        while todo:
            x, y = todo.popleft()
            group.append((x, y))
            for dx in range(-1 - gap, 2 + gap):
                for dy in range(-1 - gap, 2 + gap):
                    n = (x + dx, y + dy)
                    if n in opaque and n not in seen:
                        seen.add(n)
                        todo.append(n)
        xs, ys = [x for x, _ in group], [y for _, y in group]
        out.append((min(xs) - W, min(ys), max(xs) - W + 1, max(ys) + 1, len(group)))
    return out


def manifest(room):
    return os.path.join(OUT, room, 'pieces.json')


def cut(room):
    im = Image.open(room_png(room)).convert('RGBA')
    d = os.path.join(OUT, room)
    os.makedirs(d, exist_ok=True)
    old = {}
    if os.path.exists(manifest(room)):
        old = {tuple(p['box']): p for p in json.load(open(manifest(room)))}
    got = []
    for x0, y0, x1, y1, n in pieces_of(im):
        if n < 6:
            continue                                    # a stray pixel or two: leave it
        name = 'p%03d_%03d' % (x0, y0)
        if not os.path.exists(os.path.join(d, name + '_old.png')):    # never over the original: the room may already be redrawn
            im.crop((W + x0, y0, W + x1, y1)).save(os.path.join(d, name + '_old.png'))
        prev = old.get((x0, y0, x1, y1), {})
        got.append({'name': name, 'box': [x0, y0, x1, y1], 'what': prev.get('what', ''),
                    'colours': prev.get('colours', [])})
    json.dump(got, open(manifest(room), 'w'), indent=1)
    print(room, len(got), 'pieces ->', os.path.relpath(d, ROOT))


def draw(room, yes=False, only=None):
    d = os.path.join(OUT, room)
    for p in json.load(open(manifest(room))):
        if only and p['name'] not in only:
            continue
        raw = os.path.join(d, p['name'] + '_raw.png')
        if os.path.exists(raw) and not only:
            continue
        assert p['what'], p['name'] + ': say what it is in pieces.json first'
        old = Image.open(os.path.join(d, p['name'] + '_old.png')).convert('RGBA')
        pw, ph = max(16, -(-old.width // 4) * 4), max(16, -(-old.height // 4) * 4)
        pad = Image.new('RGBA', (pw, ph), (0, 0, 0, 0))
        ox, oy = (pw - old.width) // 2, (ph - old.height) // 2
        pad.paste(old, (ox, oy))
        padded = os.path.join(d, p['name'] + '_pad.png')
        pad.save(padded)
        cmd = ['pixellab-cli', '--workspace', os.path.join(d, 'pixellab'), '--json'] + ([] if yes else ['--dry-run']) + \
              (['--yes'] if yes else []) + ['edit', padded,
              '--prompt', PROMPT.format(what=p['what']), '--transparent', '--name', p['name']]
        r = subprocess.run(cmd, capture_output=True, text=True)
        if not yes:
            print(p['name'], r.stdout.strip()[-200:] or r.stderr.strip()[-200:])
            continue
        try:
            res = json.loads(r.stdout)
        except ValueError:
            print(p['name'], 'FAILED', r.stdout[-300:], r.stderr[-300:])
            continue
        files = [f for f in json.dumps(res).split('"') if f.endswith('.png')]
        src = next((f for f in files if os.path.exists(f)), None)
        if not src:
            print(p['name'], 'no png in', str(res)[:300])
            continue
        Image.open(src).convert('RGBA').crop((ox, oy, ox + old.width, oy + old.height)).save(raw)
        print(p['name'], 'drawn')


def fit_piece(old, raw, colours=None, most=3):
    """raw redrawn onto old's silhouette: the silhouette's edge black, inside at most `most`
    palette colours (colours, if given, else the best the drawing offers) and black."""
    w, h = old.size
    if raw.size != old.size:
        raw = raw.resize(old.size, Image.NEAREST)
    po, pr = old.load(), raw.load()
    mask = {(x, y) for y in range(h) for x in range(w) if po[x, y][3]}
    edge = {q for q in mask if any((q[0] + dx, q[1] + dy) not in mask for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)))}
    def src(x, y):
        c = pr[x, y]
        return c[:3] if c[3] >= 128 else po[x, y][:3]      # where PixelLab left it clear, the old piece
    ink = [src(x, y) for x, y in mask - edge]
    ink = [c for c in ink if lum(c) >= 40] or [c for c in map(lambda q: src(*q), mask) if lum(c) >= 40]   # thin: all edge
    if colours:
        keep = [tuple(int(h[i:i + 2], 16) for i in (0, 2, 4)) for h in colours]
    else:
        near = Counter(min(PAL, key=lambda q: dist(q, c)) for c in ink)
        cand = [c for c, _ in near.most_common(8) if c != K]
        from itertools import combinations
        best, err = cand[:most], None
        for combo in combinations(cand, min(most, len(cand))):
            e = sum(min(dist(c, b) for b in combo) for c in ink)
            if err is None or e < err:
                best, err = list(combo), e
        keep = best
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    q = out.load()
    # each colour as a kept colour, or a kept colour checkered with black (the style's only shading)
    opts = [(b, False, b) for b in keep] + [(b, True, tuple(v // 2 for v in b)) for b in keep]
    score = lambda o, c: 2 * (lum(o[2]) - lum(c)) ** 2 + dist(o[2], c)
    memo = {}
    for x, y in mask:
        c = src(x, y)
        if ((x, y) in edge and lum(po[x, y][:3]) < 40) or lum(c) < 40 or not keep:   # the drawing's own line stays
            q[x, y] = K + (255,)
            continue
        b, dith, _ = memo.setdefault(c, min(opts, key=lambda o: score(o, c)))
        q[x, y] = (K if dith and (x + y) % 2 else b) + (255,)
    return out, ['%02x%02x%02x' % c for c in keep]


def fit(room, refit=False):
    d = os.path.join(OUT, room)
    ps = json.load(open(manifest(room)))
    for p in ps:
        raw, final = os.path.join(d, p['name'] + '_raw.png'), os.path.join(d, p['name'] + '.png')
        if os.path.exists(final) and not refit:
            continue
        old = Image.open(os.path.join(d, p['name'] + '_old.png')).convert('RGBA')
        src = Image.open(raw).convert('RGBA') if os.path.exists(raw) else old
        out, cols = fit_piece(old, src, p.get('colours') or None)
        out.save(final)
        p['colours'] = p.get('colours') or cols
        print(p['name'], 'fitted', cols)
    json.dump(ps, open(manifest(room), 'w'), indent=1)


def apply(room, path=None):
    """Paste the room's fitted pieces over its furniture layer at path (default the installed
    picture), pixel for pixel inside each piece's silhouette."""
    if not os.path.exists(manifest(room)):
        return 0
    path = path or room_png(room)
    im = Image.open(path).convert('RGBA')
    px = im.load()
    n = 0
    for p in json.load(open(manifest(room))):
        f = os.path.join(OUT, room, p['name'] + '.png')
        if not os.path.exists(f):
            continue
        x0, y0, x1, y1 = p['box']
        pc = Image.open(f).convert('RGBA').load()
        for y in range(y0, y1):
            for x in range(x0, x1):
                if px[W + x, y][3] and pc[x - x0, y - y0][3]:
                    px[W + x, y] = pc[x - x0, y - y0]
        n += 1
    im.save(path)
    anim = os.path.join(ROOMS, room + '_anim.png')
    if path == room_png(room) and os.path.exists(anim):
        animate(room, anim)
    print(room, n, 'pieces applied')
    return n


def animate(room, anim):
    """A moving piece's frames (room_N_anim.png, layer x y w h n) in the colours of the piece they
    lie over, each frame fitted the way the piece was."""
    layer, ax, ay, aw, ah, nf = map(int, open(anim[:-3] + 'txt').read().split())
    host = next((p for p in json.load(open(manifest(room)))
                 if p['box'][0] <= ax and p['box'][1] <= ay and ax + aw <= p['box'][2] and ay + ah <= p['box'][3]), None)
    if not host or not host.get('colours'):
        return
    im = Image.open(anim).convert('RGBA')
    for i in range(nf):
        f = im.crop((i * aw, 0, (i + 1) * aw, ah))
        out, _ = fit_piece(f, f, host['colours'])
        im.paste(out, (i * aw, 0))
    im.save(anim)
    print(room, 'frames fitted to', host['name'])


def board(rooms, out):
    """Each room before (left) and after (right), the furniture over the room, 2x."""
    tiles = []
    for room in rooms:
        cur = Image.open(room_png(room)).convert('RGBA')
        seen = cur.crop((0, 0, W, 240))
        seen.alpha_composite(cur.crop((W, 0, 2 * W, 240)))
        tmp = os.path.join(OUT, room, '_preview.png')
        cur.save(tmp)
        apply(room, tmp)
        new = Image.open(tmp).convert('RGBA')
        after = new.crop((0, 0, W, 240))
        after.alpha_composite(new.crop((W, 0, 2 * W, 240)))
        os.remove(tmp)
        tiles.append((seen.crop((32, 40, 288, 186)), after.crop((32, 40, 288, 186))))
    b = Image.new('RGB', (2 * 260, len(tiles) * 150))
    for i, (a, c) in enumerate(tiles):
        b.paste(a.convert('RGB'), (0, i * 150))
        b.paste(c.convert('RGB'), (260, i * 150))
    b.resize((b.width * 2, b.height * 2), Image.NEAREST).save(out)
    print('board ->', out)


if __name__ == '__main__':
    cmd, args = sys.argv[1], [a for a in sys.argv[2:] if not a.startswith('--')]
    if cmd == 'cut':
        for r in args:
            cut(r)
    elif cmd == 'draw':
        only = None
        if '--only' in sys.argv:
            only = sys.argv[sys.argv.index('--only') + 1].split(',')
            args = [a for a in args if a not in only and ',' not in a]
        for r in args:
            draw(r, '--yes' in sys.argv, only)
    elif cmd == 'fit':
        for r in args:
            fit(r, '--refit' in sys.argv)
    elif cmd == 'apply':
        for r in args:
            apply(r)
    elif cmd == 'board':
        board(args[:-1], args[-1])
