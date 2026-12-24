# The Mother 25th style

The user's reference is youtube.com/watch?v=YuhsMISNFI4: "Mother: 25th Anniversary Edition", a
Famicom/NES graphics hack of Mother 1 (EarthBound Beginnings). The style has no name of its own
beyond that: Famicom 8-bit art in the Mother 1 line. Frames were read in the browser for colour
and technique only; nothing from the video is copied into the game or sent to PixelLab.

## Rules
- **3 colours + black a sprite** (the NES's 3 + transparent), and at most 4 a 16x16 tile.
- **Black outline, flat fills.** No gradients and no anti-aliasing.
- **Shade by black checker dither:** a kept colour on every other pixel, black between. Never
  add a darker tone. A box's right side is its top or front colour dithered.
- **Oblique (cabinet) projection:** fronts square on, tops and right sides run back up and to
  the right at 45 degrees. Floors, furniture, cave blocks and buildings all follow it.
- Palette: the restyle block of `game_palette.gpl` (grass `2cb844`, foliage `003000`/`107030`,
  path `e8d880`/`c0a850`, water `0050f8`, stump `685800`, walls `f8c8a0`/`f8d088`, floor
  `b04800`, grey `a0a0a0`/`606060`, white `fcfcfc`, door `88582b`).

## What the reference does, by place
- **Rooms:** plain walls and floor, black lines at the corners, doors flat olive-brown.
  Furniture is small, chunky, 2-3 tones plus a black outline (grey chairs with teal seats, a
  pale-blue glass counter with diagonal stripes).
- **Graveyard (1313 s):** outdoors on the grass, with sparse dark tufts and brown dots.
  - Stones are grey arches: a lighter face with a cross mark, and a slab lying in front at 45
    degrees, either grey or tan.
  - Bunches of blue flowers at some stones, gold standing crosses, a gold obelisk.
  - A yellow brick wall, and bare tan trees.
- **Cave (9250 s):** rock is oblique blocks, orange with brown streaks, on a black floor. The user
  turned that look down for ours (2026-12-23). The stone cave keeps its cobbles in the restyle's
  greys: 000000, 606060, a0a0a0, fcfcfc, with the floor 282828.
- **Windows (menus):** black inside and a double-line border. The border colour can be changed
  (blue, orange, salmon); ours is blue (`draw_nes_panel`). Text is white, with an arrow cursor.

## Tools
- `tools/m25_check.py <png> ...` reports colours per sprite and per tile, colours off the palette,
  and a missing outline. Passing it isn't approval.
- `tools/m25_shell.py` gives a room the restyle's walls, floor and windows. `tools/m25_furniture.py`
  cuts, redraws and fits furniture over the old silhouettes. Designs set `M25 = n`, and
  `tools/interior_nes.py` runs both on export.
- PixelLab prompt (see `m25_furniture.PROMPT`): "repaint as a Mother 1 / EarthBound Beginnings
  25th anniversary NES Famicom sprite: <what>; keep the exact same shape, size, outline and the 45
  degree oblique top and right side; thick black outline, flat fills, only three colours plus
  black, shading by black checker dither ...". On the furniture, PixelLab changed almost nothing.
  The style comes from the fit: three palette colours, black, and dither.
