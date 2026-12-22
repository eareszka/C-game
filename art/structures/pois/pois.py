"""The unique places' pieces as the game lays them (art/structures/gen_entrance_art.py --pois).

(name, stand): the drawing is <name>.png; stand is how it meets the feet, as a prop's
(props/props.py layers): 'lying' flat ground, walked over; 'low' solid to its whole outline;
'pool' the same, and never drawn over anyone, for what is stood in;
a number, solid that many pixels up from its foot and walked behind above it. A piece drawn
with the ground under it (the chess pieces on their squares) has <name>_feet.png, the piece
alone, which its ground is read from.
"""
PIECES = [
    ('charcoal_mound', 14), ('stump_throne', 8), ('tall_mushroom', 4),
    ('weapon_rack', 8), ('rope_post', 4), ('scarecrow_wrong', 3), ('long_table', 8), ('chair', 4),
    ('wagon_burnt', 9), ('wagon_tipped', 9), ('cactus_man', 5),
    ('hot_spring', 'pool'), ('ice_bench', 8), ('pedestal', 'low'), ('snow_mound', 'low'),
    ('pulpit', 10), ('red_figure_turned', 3),
    ('eye_pool', 'pool'), ('eye_pool_half', 'pool'), ('eye_pool_shut', 'pool'),
    ('same_tree', 4), ('odd_tree', 4),
    ('chess_board', 5), ('chess_board_solved', 5),   # oblique, chess_oblique.py; a feet image a piece
    ('prints_e', 'lying'), ('prints_ne', 'lying'), ('prints_n', 'lying'),
] + [('statue_%d' % i, 10) for i in range(8)]
# batch 2 (poi_design2.py, approved 2026-12-15). Frames are pieces of their own, each laid as
# its _f0 and drawn as the beat has it (POI_ANIM in src/poi_layout.inc).
PIECES += [
    ('piano', 8), ('bathtub', 8), ('bandstand', 10), ('giant_boot', 12), ('fallen_balloon', 'low'), ('birdhouse_pole', 3),
    ('glass_patch', 'lying'), ('snow_door', 6), ('fishing_hole', 'lying'), ('staircase', 'low'),
    ('blank_cell', 'lying'), ('bottle_a', 'lying'), ('bottle_b', 'lying'), ('bottle_letter', 'lying'), ('armchair', 5),
] + [('%s_f%d' % (n, f), stand) for n, stand in (('laundry_line', 3), ('hourglass', 8), ('rain_cloud', 'lying'), ('snow_globe', 12))
     for f in range(3)]
# Not a unique place's: the oasis's ring of stones (oasis_ring.py; the user, 2026-12-17), drawn
# by the game round every oasis's pool from its block here (src/tilemap.cpp oasis_ring_cell),
# never laid in the overlay.
PIECES += [('oasis_ring', 'lying')]
