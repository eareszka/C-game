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
    ('square_light', 'lying'), ('square_dark', 'lying'),
    ('king_w', 5), ('king_b_edge', 5), ('rook_w', 5), ('rook_w_edge', 5), ('knight_w', 5), ('knight_b', 5),
    ('prints_e', 'lying'), ('prints_ne', 'lying'), ('prints_n', 'lying'),
] + [('statue_%d' % i, 10) for i in range(8)]
