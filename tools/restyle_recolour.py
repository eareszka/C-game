"""The restyle's exact colour changes: nothing is redrawn, so every frame, pose and outline is
as it was (the player's swing hands, src/player_swing.inc, still fit).

    python tools/restyle_recolour.py [player] [rooms] [enemies] [npcs]     # none named: all four

Run once: a second run would recolour the new colours again where a table chains.

player   assets/player_small.png, player_bike.png, player_swim.png, story/boy_sleep.png, in the
         colours PixelLab chose for the walk frames the user approved and corrected
         (art/concept/restyle/v2/keep/player_walk_down.png).
rooms    assets/interiors/room_0..6 and room 0's two variants: plain walls and one floor tone.
enemies  Skvader, Wolpertinger, Treesqueak: every battle sheet and their minis.png cells.
npcs     the start town's eleven people and their sleeping, fishing and chopping sheets.
"""
import glob, os, sys
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def rgb(h):
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def swap(im, table, box=None):
    t = {rgb(a): rgb(b) for a, b in table.items()}
    px = im.load()
    x0, y0, x1, y1 = box or (0, 0) + im.size
    for y in range(y0, y1):
        for x in range(x0, x1):
            p = px[x, y]
            if p[3] and p[:3] in t:
                px[x, y] = t[p[:3]] + (p[3],)


# ---- the player ------------------------------------------------------------
HAIR, SKIN, RED = rgb('633e1b'), rgb('f0b890'), rgb('b6433d')
N_HAIR, N_SKIN, N_PINK, N_RED, N_SHOE = rgb('685800'), rgb('f8c8a0'), rgb('ec8476'), rgb('b70000'), rgb('b04800')


def player_frame(f):
    """Hair and skin brighter; the shirt's checks red and pink (the skin tone beside a red
    pixel is shirt, not skin); the shoes orange-brown (a red run at the feet with no check)."""
    w, h = f.size
    src = f.copy().load()
    px = f.load()
    box = f.getbbox()
    if not box:
        return
    at = lambda x, y: src[x, y][:3] if 0 <= x < w and 0 <= y < h and src[x, y][3] else None
    for y in range(h):
        x = 0
        while x < w:
            c = at(x, y)
            if c == HAIR:
                px[x, y] = N_HAIR + (255,)
            elif c == SKIN:
                px[x, y] = (N_PINK if RED in (at(x - 1, y), at(x + 1, y)) else N_SKIN) + (255,)
            elif c == RED:
                x1 = x
                while at(x1 + 1, y) == RED:
                    x1 += 1
                shoe = SKIN not in (at(x - 1, y), at(x1 + 1, y)) and y >= box[3] - 3
                for k in range(x, x1 + 1):
                    px[k, y] = (N_SHOE if shoe else N_RED) + (255,)
                x = x1
            x += 1


def player():
    for path, fw, fh in (('assets/player_small.png', 14, 20), ('assets/player_bike.png', 24, 24),
                         ('assets/player_swim.png', 14, 20), ('assets/story/boy_sleep.png', 14, 20)):
        im = Image.open(os.path.join(ROOT, path)).convert('RGBA')
        for y in range(0, im.height, fh):
            for x in range(0, im.width, fw):
                f = im.crop((x, y, x + fw, y + fh))
                player_frame(f)
                im.paste(f, (x, y))
        im.save(os.path.join(ROOT, path))
        print('player:', path)


# ---- rooms -----------------------------------------------------------------
WALL = {0: 'f8c8a0', 1: 'f8d088', 2: 'f8d088', 3: 'f8c8a0', 4: 'fce4a0', 5: 'f8d088', 6: 'f8c8a0'}
SIDE = ('e8e0c0', 'fce4a0', 'cebe82', 'd89830')
FLOOR = ('c18a39', '967448')
BACK = (104, 48, 217, 112)                   # the back wall, in every room
KEEP = ('000000', '84a7e9', '94703d')        # line, window pane, window frame
FURNITURE = {'375a94': '0050f8', '4fa667': '2cb844', '2c6c44': '107030'}


def room(path, n):
    im = Image.open(path).convert('RGBA')
    wall, floor = rgb(WALL[n]), rgb('b04800')
    px = im.load()
    keep = {rgb(k) for k in KEEP}
    for y in range(im.height):
        for x in range(320):
            p = px[x, y]
            if not p[3]:
                continue
            inside = BACK[0] <= x < BACK[2] and BACK[1] <= y < BACK[3]
            if inside and n != 1:                      # room 1's back wall is its bookcase
                if p[:3] not in keep:
                    px[x, y] = wall + (255,)
            elif not inside and p[:3] in {rgb(s) for s in SIDE}:
                px[x, y] = wall + (255,)
            elif not inside and p[:3] in {rgb(s) for s in FLOOR}:
                px[x, y] = floor + (255,)
    swap(im, {'84a7e9': 'fcfcfc'}, (0, 0, 320, im.height))
    swap(im, FURNITURE)
    im.save(path)
    print('room:', os.path.relpath(path, ROOT))


def rooms():
    d = os.path.join(ROOT, 'assets', 'interiors')
    for n in range(7):
        room(os.path.join(d, 'room_%d.png' % n), n)
    for v in ('intro', 'morning'):
        room(os.path.join(d, 'room_0_%s.png' % v), 0)


# ---- the starting enemies --------------------------------------------------
ENEMY = {
    0: ('00_skvader', {'b2966a': 'f8d088', 'c18a39': 'b04800', '633e1b': '685800', 'e8e0c0': 'fcfcfc'}),
    1: ('01_wolpertinger', {'8d6b4f': 'b04800', '463422': '685800', 'cebe82': 'f8d088', 'e8e0c0': 'fcfcfc', 'b6433d': 'b70000'}),
    2: ('02_treesqueak', {'785830': 'b04800', '3c2412': '685800', 'cebe82': 'f8d088', '4fa667': '2cb844'}),
}


def enemies():
    minis = Image.open(os.path.join(ROOT, 'assets', 'enemies', 'minis.png')).convert('RGBA')
    for nn, (name, table) in ENEMY.items():
        for path in sorted(glob.glob(os.path.join(ROOT, 'assets', 'enemies', name + '*.png'))):
            im = Image.open(path).convert('RGBA')
            swap(im, table)
            im.save(path)
            print('enemy:', os.path.relpath(path, ROOT))
        x, y = (nn % 5) * 8 * 40, (nn // 5) * 28      # minis.png: five enemies a row, eight 40x28 cells each
        swap(minis, table, (x, y, x + 320, y + 28))
    minis.save(os.path.join(ROOT, 'assets', 'enemies', 'minis.png'))
    print('enemy: assets/enemies/minis.png cells of', sorted(ENEMY))


# ---- the start town's people -----------------------------------------------
# PixelLab restyled each walk sheet (art/concept/restyle/v2/sheets/); its skin, hair and grey were
# taken as they came. Where it drifted (blue to purple, green to the grass's own green, red to
# orange) the hue the character already had is kept, in the palette's bright tone of it.
TOWNSFOLK = ('elder', 'farmer', 'glasses', 'girl', 'flower_seller', 'grandmother', 'gardener',
             'courier', 'fisher', 'sailor', 'woodcutter')
PEOPLE = {'f0b890': 'f8c8a0', 'd7a175': 'f8c8a0', '633e1b': '685800', '9797aa': 'a0a0a0',
          '235436': '107030', 'b6433d': 'b70000', '2850a0': '0050f8', '3e91cc': '5c94fc',
          'e8e0c0': 'fcfcfc', '94703d': 'b04800'}


def npcs():
    for name in TOWNSFOLK:
        for path in sorted(glob.glob(os.path.join(ROOT, 'assets', 'npcs', name + '*.png'))):
            base = os.path.basename(path)[:-4]
            if base != name and not base.startswith(name + '_'):
                continue
            im = Image.open(path).convert('RGBA')
            swap(im, PEOPLE)
            im.save(path)
            print('npc:', os.path.relpath(path, ROOT))


if __name__ == '__main__':
    what = sys.argv[1:] or ['player', 'rooms', 'enemies', 'npcs']
    for w in what:
        {'player': player, 'rooms': rooms, 'enemies': enemies, 'npcs': npcs}[w]()
