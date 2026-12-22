"""The unique places' PixelLab drafts, batch 2 (approved by the user 2026-12-15:
the list of 45's batch 2 with seven too like what the game has replaced).

    python art/structures/pois/drafts2.py            # dry run: sends nothing, prints the cost
    python art/structures/pois/drafts2.py --go NAME  # PAID: draft the named pieces (or 'all')

Same rules as batch 1 (drafts.py): a draft gives the shape, then it is drawn at game size by
art/direction/OVERWORLD_STYLE.md. Pieces the game already has (deer skulls, maize, snowmen,
the chair) are reused, and people come from the townsperson body, never drafted.
"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from drafts import ROOT, palette

PIECES = [
    ('rope_swing', 9, (3, 4), '96x128', 'bark foliage wood', 'a leafy oak tree with one long straight side branch, two long ropes hang from that branch down to a wooden plank seat near the ground, the swing clearly visible beside the trunk'),
    ('key_tree', 'K', (3, 4), '96x128', 'bark sandstone', 'a small bare grey tree with a few thick branches, many big shiny yellow keys dangling on strings from every branch, the keys large and easy to see'),
    ('laundry_line', 'L', (8, 3), '256x96', 'wood bone red', 'two wooden posts with two washing lines strung between them, shirts, a long coat and sheets pegged on the lines, blowing in the wind, front view'),
    ('bandstand', 'B', (5, 4), '160x128', 'wood bone stone', 'a small round wooden gazebo bandstand, a pointed roof on thin white posts, a raised floor with two steps, three empty music stands inside, no people'),
    ('giant_boot', 'G', (5, 4), '160x128', 'bark bone', 'one enormous old leather boot lying on the grass, as big as a cottage, laces trailing on the ground, a worn hole in its heel, side view'),
    ('kite_tree', 'T', (3, 4), '96x128', 'foliage bark red', 'a round leafy tree, a large bright red diamond kite stuck on top of the tree crown, a long kite tail with bows and a white string hanging down the side to the ground'),
    ('hourglass', 'H', (2, 4), '64x128', 'wood sandstone ice', 'a giant hourglass of glass in a wooden frame, half sunk upright in a sand dune, sand running from the top bulb into the bottom'),
    ('rain_cloud', 'R', (3, 2), '96x64', 'stone ice', 'one small grey rain cloud floating, rain falling from it in straight lines'),
    ('snow_door', 32, (2, 3), '64x96', 'wood ice', 'a lone flat wooden front door in a thin door frame standing upright by itself in open snow, no house, no walls, no roof, a brass knob and keyhole, front view'),
    ('fishing_hole', 'F', (3, 2), '96x64', 'ice wood', 'a patch of pale blue ice with a round dark blue hole cut in it, a small three-legged wooden stool next to the hole, a fishing rod propped over the hole with its line in the water'),
    ('snow_globe', 'S', (6, 5), '192x160', 'ice wood stone', 'a giant glass snow globe dome on a wooden base, inside it a tiny village of three little houses and pine trees under falling snow'),
    ('staircase', 37, (4, 5), '128x160', 'waste', 'a straight flight of dark grey stone steps climbing up into the air and stopping, nothing at the top, no walls, no railing'),
    ('bottle_heap', 44, (2, 1), '64x32', 'stone ice sandstone', 'a few old glass bottles lying on sand, one with a rolled letter inside'),
    ('armchair', 45, (1, 2), '32x64', 'red wood', 'one old padded armchair with a tall back and wooden legs, front view'),
    # 2026-12-15, the user: the tree places replaced ("the sprite doesnt fit the tree one used")
    ('piano', 8, (2, 2), '64x64', 'bark bone', 'an old wooden upright piano standing alone on grass, front view, lid open showing white and black keys, moss on its top'),
    ('bathtub', 'U', (3, 2), '96x64', 'stone ice foliage', 'an old white clawfoot bathtub standing alone on grass, full of rainwater, two small green frogs sitting on its rim, side view'),
    ('fallen_balloon', 'A', (6, 3), '192x96', 'red bone wood', 'a deflated hot air balloon lying in a field, its big patched red and cream cloth draped flat over the grass, a wicker basket tipped on its side at one end, ropes'),
    ('birdhouse_pole', 'P', (2, 4), '64x128', 'wood red bone', 'a thick wooden pole with six chunky wooden birdhouses nailed up it, each a simple box with a pointed red roof and one round black hole, stacked from the top to near the ground, two small birds'),
]


def command(row, paid):
    name, _, _, size, mats, what = row
    return ['pixellab-cli', '--subject', 'poi-' + name, '--yes' if paid else '--dry-run', 'sprite',
            'pixel art, NES style, ' + what + ', flat colours, simple bold shape',
            '--size', size, '--name', name, '--palette', palette(name, mats),
            '--outline', 'single color black outline', '--shading', 'flat shading',
            '--detail', 'low detail', '--view', 'low top-down', '--transparent']


if __name__ == '__main__':
    paid = sys.argv[1:2] == ['--go']
    want = sys.argv[2:] if paid else ['all']
    for r in [r for r in PIECES if 'all' in want or r[0] in want]:
        out = subprocess.run(command(r, paid), cwd=ROOT, capture_output=True, text=True, encoding='utf-8', errors='replace')
        print(f'== {r[0]} (#{r[1]}, {r[2][0]}x{r[2][1]} cells) exit {out.returncode}')
        print((out.stdout + out.stderr).strip()[-300:])
