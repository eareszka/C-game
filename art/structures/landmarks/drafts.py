"""The new landmarks' PixelLab drafts (54 designs, list approved by the user 2026-12-20:
six to sixty landmarks so the country stops repeating itself).

    python art/structures/landmarks/drafts.py                 # dry run: sends nothing, prints the cost
    python art/structures/landmarks/drafts.py --dry GROUND    # dry run of one ground
    python art/structures/landmarks/drafts.py --go GROUND     # PAID: draft one ground's designs
    python art/structures/landmarks/drafts.py --go NAME ...   # PAID: draft the named designs

Same rules as the unique places' drafts (art/structures/pois/drafts.py): a draft gives the
shape only, then each is drawn at game size as <name>_design.py by OVERWORLD_STYLE.md, three
tones and black from its materials, the chest's cell left empty beside it.

A row: name, ground, cells the scene takes (w, h, chest not counted), draft size, materials, what to draw.
"""
import os, subprocess, sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..', '..'))
sys.path.insert(0, os.path.join(ROOT, 'art', 'structures', 'pois'))
from drafts import palette as poi_palette   # noqa: E402

DESIGNS = [
    # Checked 2026-12-20 against every prop (props.py), unique place (include/poi.h) and the six
    # landmarks (the user: "make sure they match the properties of landmarks and dont look similar
    # to prop groups or pois"): each a scene at least two cells wide with the chest beside it, no
    # prop's object (sled, campfire, signpost, clay pots, carts) and no furniture left out of
    # doors (the piano, bathtub and armchair places).
    # grass
    ('shrine', 'grass', (2, 2), '64x64', 'wood stone red', 'a small wooden wayside shrine on a short post, a tiny pitched roof, an offering bowl inside, front view'),
    ('dovecote', 'grass', (2, 3), '64x96', 'wood stone bone', 'a tall wooden dovecote on a post, a small house with many round holes, white doves on its ledges'),
    ('fallen_bell', 'grass', (2, 2), '64x64', 'sandstone wood', 'a big bronze church bell lying tipped on its side in the grass, a broken wooden beam beside it'),
    ('sundial', 'grass', (2, 2), '64x64', 'stone sandstone', 'a stone sundial on a short round pillar, a brass pointer on its flat top'),
    ('market_stall', 'grass', (3, 2), '96x64', 'wood red bone', 'an empty wooden market stall, a striped red and white cloth awning on two poles, a bare counter'),
    ('bread_oven', 'grass', (3, 2), '96x64', 'sandstone char', 'a round domed clay bread oven outdoors, a dark arched opening, a little chimney, a wooden peel leaning on it'),
    ('chimney', 'grass', (2, 3), '64x96', 'stone char', 'a lone brick and stone chimney standing by itself in a field, the house around it gone, a hearth opening at its foot'),
    ('stocks', 'grass', (2, 2), '64x64', 'wood stone', 'old wooden village stocks, a plank with holes for feet and hands on two posts, front view'),
    ('archery_target', 'grass', (2, 2), '64x64', 'red bone wood', 'a round straw archery target on a wooden easel stand, red and white rings, three arrows stuck in it'),
    ('toll_gate', 'grass', (3, 2), '96x64', 'wood red bone', 'a little wooden toll booth with a red and white striped barrier arm lowered beside it'),
    ('beehives', 'grass', (3, 2), '96x64', 'sandstone wood', 'three woven straw beehive skeps sitting on a low wooden bench, a few bees, side view'),
    ('cannon', 'grass', (3, 2), '96x64', 'stone wood', 'an old iron cannon on a wooden wheeled carriage, a small pyramid of cannonballs beside it'),
    ('notice_board', 'grass', (2, 2), '64x64', 'wood bone', 'a village notice board, a wooden board under a little pitched roof on two posts, paper notices pinned all over it'),   # 2026-12-20, the user: "no rusty pole" (the maypole)
    ('sword_stone', 'grass', (2, 2), '64x64', 'stone ice', 'a sword stuck point down in a large grey boulder, its hilt sticking out of the top'),
    # forest
    ('hunters_blind', 'forest', (2, 3), '64x96', 'wood foliage', 'a small wooden hunting hide on four tall legs, a ladder up to it, branches tied over its roof'),
    ('slumped_armour', 'forest', (2, 2), '64x64', 'stone foliage', 'an old empty suit of knight armour slumped sitting against a mossy rock, vines growing over it'),
    ('hammock', 'forest', (3, 2), '96x64', 'wood bone', 'a cloth hammock slung between two wooden posts, an open book left in it'),
    ('millstone', 'forest', (2, 1), '64x32', 'stone foliage', 'a big round stone millstone lying flat, a square hole in the middle, grass growing through it'),
    ('carved_bench', 'forest', (3, 2), '96x64', 'wood foliage', 'a long wooden bench carved with leaves and animals, moss on its seat'),
    ('giant_pinecone', 'forest', (2, 2), '64x64', 'bark wood', 'one enormous brown pine cone lying on the forest floor, as big as a person'),
    ('rocking_horse', 'forest', (2, 2), '64x64', 'wood red', 'an old wooden rocking horse with a faded red saddle standing alone on moss'),
    ('pulley_frame', 'forest', (2, 3), '64x96', 'wood stone', 'a tall wooden A-frame with a pulley wheel at the top, a rope and a bucket hanging from it'),
    ('easel', 'forest', (2, 2), '64x64', 'wood bone', "a painter's wooden easel with a half finished landscape painting on it and a little stool beside it"),
    ('birdbath', 'forest', (2, 2), '64x64', 'stone foliage', 'a mossy stone birdbath on a pedestal, full of water, two small birds on its rim'),
    # desert
    ('canopy_rug', 'desert', (3, 2), '96x64', 'red sandstone wood', 'a patterned red rug laid on sand under a cloth canopy on four poles, a brass teapot on it'),
    ('dry_fountain', 'desert', (3, 2), '96x64', 'sandstone stone', 'a round stone fountain basin, dry and cracked, sand drifted into it, a small statue in the middle'),
    ('rocker_box', 'desert', (2, 2), '64x64', 'wood stone', 'a gold prospector wooden rocker box sluice on a frame, a pan and a shovel beside it'),
    ('camel_saddle', 'desert', (2, 2), '64x64', 'red wood sandstone', 'a camel saddle with bright woven saddlebags resting on the sand, a rope halter'),
    ('water_tower', 'desert', (2, 3), '64x96', 'wood stone', 'a small wooden water tank on four tall stilts, a ladder, a dripping spout'),
    ('prayer_flags', 'desert', (3, 2), '96x64', 'red ice sandstone', 'a line of small colourful prayer flags strung between two leaning poles in the sand'),
    ('snake_basket', 'desert', (2, 2), '64x64', 'sandstone red', "a snake charmer's round woven basket with its lid off, a flute lying beside it, a cobra peeking out"),
    ('armillary', 'desert', (2, 2), '64x64', 'sandstone stone', 'a brass armillary sphere of rings on a carved stone plinth, half buried in sand'),
    # snow
    ('igloo', 'snow', (3, 2), '96x64', 'ice', 'a small round igloo of snow blocks, a dark low entrance tunnel'),
    ('snow_fort', 'snow', (3, 2), '96x64', 'ice wood', 'a low wall of packed snow bricks, a snow fort, a neat pyramid of snowballs behind it, a little flag'),
    ('lookout', 'snow', (2, 3), '64x96', 'wood ice', 'a small wooden lookout tower on four legs, a ladder, snow on its little roof'),
    ('weather_station', 'snow', (2, 3), '64x96', 'wood ice', 'a weather station, a white slatted box on legs and a tall pole with spinning wind cups, snow on top'),
    ('telescope', 'snow', (2, 2), '64x64', 'sandstone wood ice', 'a big brass telescope on a wooden tripod pointed up at the sky, standing in snow'),
    ('icicle_chimes', 'snow', (2, 2), '64x64', 'ice wood', 'a wooden frame hung with long icicles like wind chimes'),
    ('kennels', 'snow', (3, 2), '96x64', 'wood ice red', 'two small empty wooden dog kennels with snowy roofs, a red food bowl in front'),
    ('hockey_goal', 'snow', (2, 2), '64x64', 'red ice', 'an ice hockey goal net on a small frozen patch, a stick and a puck lying in front'),
    # wasteland
    ('vending_machines', 'wasteland', (2, 2), '64x64', 'waste red void', 'two drinks vending machines side by side, glowing, standing on dark empty ground'),
    ('television', 'wasteland', (2, 2), '64x64', 'waste void', 'an old box television set sitting on the ground, its screen glowing with static'),
    ('phone_booth', 'wasteland', (2, 3), '64x96', 'red waste', 'a lone red telephone booth standing on dark empty ground, the receiver hanging off its hook'),
    ('bus_stop', 'wasteland', (3, 2), '96x64', 'waste void', 'a bus stop shelter with a bench and a sign on a pole, on dark empty ground, no road'),
    ('traffic_light', 'wasteland', (2, 3), '64x96', 'waste red', 'a traffic light on a tall pole showing red, a few white crossing stripes on the dark ground, no road'),
    ('stone_hand', 'wasteland', (2, 2), '64x64', 'waste', 'a giant grey stone hand reaching up out of the ground, fingers open'),
    ('birdcage', 'wasteland', (2, 2), '64x64', 'sandstone waste', 'a giant empty domed birdcage standing on the ground, its little door open'),
    ('fallen_clock', 'wasteland', (2, 2), '64x64', 'waste bone', 'a huge round clock face lying tilted on the ground, its hands stopped, cracked glass'),
    # coast
    ('anchor', 'coast', (2, 2), '64x64', 'stone sandstone', 'a big rusty ship anchor stuck in the sand, a length of chain'),
    ('lobster_pots', 'coast', (2, 2), '64x64', 'wood bone', 'a stack of wooden lobster pots and a coil of rope'),
    ('net_rack', 'coast', (3, 2), '96x64', 'wood bone', 'fishing nets hung to dry over a wooden frame, a few cork floats'),
    ('ship_wheel', 'coast', (2, 2), '64x64', 'wood stone', 'a wooden ship steering wheel with handles half buried upright in the sand'),   # 2026-12-20: in the figurehead's place, which lying on the sand read as a body
    ('buoy', 'coast', (2, 2), '64x64', 'red bone stone', 'a big red and white striped buoy washed up on its side on the shore, a chain trailing'),
    ('sandcastle', 'coast', (2, 2), '64x64', 'sandstone red', 'a big sandcastle with towers and a little flag, a bucket and spade beside it'),
]
GROUNDS = sorted({d[1] for d in DESIGNS})


def palette(name, mats):
    # the poi drafts' palette maker writes into art/structures/pois/pal; keep ours beside us
    p = poi_palette('lm_' + name, mats)
    return p


def command(row, paid):
    name, _, _, size, mats, what = row
    return ['pixellab-cli', '--subject', 'landmark-' + name, '--yes' if paid else '--dry-run', 'sprite',
            'pixel art, NES style, ' + what + ', flat colours, simple bold shape',
            '--size', size, '--name', 'lm_' + name, '--palette', palette(name, mats),
            '--outline', 'single color black outline', '--shading', 'flat shading',
            '--detail', 'low detail', '--view', 'low top-down', '--transparent']


if __name__ == '__main__':
    args = sys.argv[1:]
    paid = args[:1] == ['--go']
    if args[:1] in (['--go'], ['--dry']):
        args = args[1:]
    want = args or ['all']
    rows = [r for r in DESIGNS if 'all' in want or r[0] in want or r[1] in want]
    for r in rows:
        out = subprocess.run(command(r, paid), cwd=ROOT, capture_output=True, text=True, encoding='utf-8', errors='replace')
        print(f'== {r[0]} ({r[1]}, {r[2][0]}x{r[2][1]} cells) exit {out.returncode}')
        print((out.stdout + out.stderr).strip()[-300:])
    print(f'{len(rows)} designs')
