"""The first house's raised porch, for other houses: its plank deck, brick foundation, steps and
the plank roof over them (the user, 2026-12-22). One tile taller than the house without it, all of
it below the wall's foot but the roof. Measured off the first house (art/concept/restyle/v4/before/
house0.png: its wall is x 8..71, its foot row 95). The porch comes forward down and to the left, and
these houses stand 5 or 6 from their block's left edge, not 8: the deck is still eight deep, its left
corner cut off at the edge, since the feet (collision.h) cannot walk one of six; the roof stops there.

Used by tools/first_house_style.py for the pixels and by art/structures/houses/house*_design.py
for the collision and depth, so the two cannot part.
"""
# name: the front wall's left and right edges, the row of its foot, the door's left edge, the row
# the porch's roof starts on
PORCH = {
    'house2': (5, 80, 111, 16, 80),
    'house4': (6, 64, 95, 16, 64),
    'house6': (6, 66, 127, 16, 96),
}
DEEP = 8                                        # the deck's rows
BRICKS = 8                                      # the foundation's height: two courses
# each row of the steps, down from the deck: how far left of the door, how wide, its tone (g the
# tread, K the line under it), and whether a black edge stands at its right
STEPS = [(4, 12, 'g', 0), (4, 11, 'g', 0), (4, 11, 'K', 0), (6, 12, 'g', 1), (6, 12, 'g', 0),
         (6, 12, 'K', 0), (8, 12, 'g', 1), (8, 12, 'g', 1)]


def parts(name):
    """({(x, y): tone} drawn, {(x, y)} solid), y from the block's top. Tones: K the line, g the deck
    and the treads, B brick, R the porch roof, L the line it throws on the siding."""
    x0, xc, foot, door, top = PORCH[name]
    px, solid = {}, set()
    for r in range(DEEP):
        left, right = x0 - 1 - r, xc - r
        for x in range(max(left, 0), right + 1):
            joint = (x - left) % 4 == 0 or x == right
            if r < x0:
                px[(x, top + r)] = 'K' if joint else 'R'             # the roof
            px[(x, foot + 1 + r)] = 'K' if joint or x == 0 else 'g'  # the deck
        solid |= {(max(left, 0), foot + 1 + r), (right, foot + 1 + r)}
    for x in range(x0, xc - x0 + 1):
        px[(x, top + x0)] = 'L'
    front = foot + DEEP                                              # the deck's last row
    for r in range(BRICKS):
        y = front + 1 + r
        for x in range(0, xc - DEEP + 1):
            px[(x, y)] = 'K' if r % 4 == 0 or x % 8 == (2 if r < 4 else 5) else 'B'
            solid.add((x, y))
        back, wide, tone, edge = STEPS[r]
        for x in range(door - back, door - back + wide):
            px[(x, y)] = tone
            solid.discard((x, y))
        if edge:
            px[(door - back + wide, y)] = 'K'
    return px, solid


def band(name, bottom):
    """The foundation's black side, carried back under the side wall: eight below the lowest pixel of
    each column (bottom: {x: y}), and out to the deck's edge in front of it."""
    x0, xc, foot, door, top = PORCH[name]
    out = set()
    for d in range(1, DEEP + 1):                                     # beside the deck
        out |= {(xc - DEEP + d, y) for y in range(foot + DEEP + 2 - d, foot + DEEP + BRICKS - d + 1)}
    for x, y in bottom.items():
        if x > xc:
            out |= {(x, y + i) for i in range(1, BRICKS + 1) if y + i <= foot + BRICKS - (x - xc)}
    return out


def raise_design(name, design):
    """A house's design with its porch's collision and depth added: a tile more at the bottom."""
    lay = design['depth']
    w, h = design['view_w'], len(lay['footy'])
    x0, xc, foot, door, top = PORCH[name]
    assert foot == h - 1, name
    footy = [list(r) for r in lay['footy']] + [[-1] * w for _ in range(16)]
    ground = [list(r) for r in lay['foot']] + [['.'] * w for _ in range(16)]
    bottom = {x: max(y for y in range(h) if footy[y][x] >= 0) for x in range(w) if any(footy[y][x] >= 0 for y in range(h))}
    px, solid = parts(name)
    side = band(name, bottom)
    for x, y in set(px) | side:
        footy[y][x] = max(y, foot if x <= xc else 0) if y > foot or footy[y][x] < 0 else footy[y][x]
    for x, y in solid | side:
        if y >= foot - 16:                                           # as deep as the first house's (gable.SOLID)
            ground[y][x] = '#'
    for x in range(x0, xc + 1):                                      # the wall's foot shuts the deck's back
        ground[foot][x] = '#'
    design['depth'] = {'footy': footy, 'foot': [''.join(r) for r in ground], 'way': lay['way'] + ['.' * w] * 16}
    return design
