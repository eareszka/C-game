"""A cliff rock texture in the manner of the Mother 25th-Anniversary mountains (the reference frame
art/concept/restyle/ref/mountain_orange_desert_13150.png): dense upright strands of rock, each a body
with a one-pixel lit stripe down its left, its right side shaded by black checker, black crevices
between, broken every so often by a flame-like tip. Tileable, 128 square, values 0 crack/line,
1 shade, 2 base, 3 lit -- the indices src/cliff_paint.inc reads into the mountain's ramp.

    python art/cliffs/flame_texture.py            # write cliff_texture.png (the four grey values)
"""
import math, os, random
from PIL import Image

N = 128
HERE = os.path.dirname(os.path.abspath(__file__))
GREYS = {0: (0, 0, 0), 1: (0x5c, 0x5c, 0x68), 2: (0x8c, 0x8c, 0x98), 3: (0xc4, 0xc4, 0xcc)}


def texture(seed=3):
    rnd = random.Random(seed)
    g = [[2] * N for _ in range(N)]
    # strands: columns of varying width whose centre sways sideways down the texture (tileable: whole waves)
    x, strands = 0, []
    while x < N:
        w = rnd.choice((5, 6, 6, 7, 8))
        if N - x < 5:
            w = N - x + strands[0][1] if False else N - x
        strands.append((x, w, rnd.random() * 6.283, rnd.choice((1, 2))))
        x += w
    for x0, w, ph, k in strands:
        for y in range(N):
            sway = round(1.2 * math.sin(6.283 * k * y / N + ph))
            left = x0 + sway
            for i in range(w):
                X = (left + i) % N
                if i == 0:
                    g[y][X] = 0                                   # the crevice
                elif i == 1:
                    g[y][X] = 3 if (y // 3) % 3 else 2            # the lit stripe, broken
                elif i >= w - 2:
                    g[y][X] = 0 if (X + y) % 2 else 1             # the shaded side: dither
                else:
                    g[y][X] = 2
    # flame tips: short dark V notches breaking strands, so they read as upright tongues of rock
    for _ in range(140):
        cx, cy = rnd.randrange(N), rnd.randrange(N)
        h = rnd.choice((3, 4, 5))
        for j in range(h):
            for dx in (-(h - j) // 2, (h - j) // 2):
                g[(cy + j) % N][(cx + dx) % N] = 0
            g[(cy + j) % N][cx % N] = 0 if j < h - 1 else g[(cy + j) % N][cx % N]
    return g


def main():
    g = texture()
    im = Image.new('RGB', (N, N))
    for y in range(N):
        for x in range(N):
            im.putpixel((x, y), GREYS[g[y][x]])
    im.save(os.path.join(HERE, 'cliff_texture.png'))
    print('wrote cliff_texture.png')


if __name__ == '__main__':
    main()
