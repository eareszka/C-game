# Art direction

The game draws on one palette, `game_palette.gpl`: the colours it drew at
commit `3a4b41d`, before the FC World recolour (`830f1e1`, since undone),
with near-duplicates merged so that sprites meaning the same colour use one.
It is mostly the NES palette Mother 1 uses (mint meadow `#a8f0bc`, sky water
`#5c94fc`, `#fcfcfc` snow, `#00a800`, `#887000` rock, `#fc74b4` flowers),
plus the wasteland's dark browns and the cave and trail ramps. 102 colours.

![the original game on the left, the game now on the right](fc_compare.png)

Left: the game as it first looked. Right: the same seeds and places, rendered
by the current build (`build_compare.py`).

## The restyle (2026-12-22, in progress)

The user chose a new look after a video reference (`art/concept/restyle/NOTES.md`): mid-green
grass with dark tufts, dark dithered trees, pale sand streets, deep blue water, buildings shaded
by black checker dither, plain-walled rooms, black windows with a white and blue double-line
border. Pass 1 covers the starting island and the menus; the rest of the world still follows the
rules above and below. What changed for it:

- Twelve colours were added to `game_palette.gpl`.
- The cap is eight colours a 16px cell, not four (`tools/palette_pass.py`,
  `art/structures/gen_entrance_art.py`; `build_fc_structures.py` still asserts four).
- `tools/restyle_install.py` pastes the new ground, trees, streets and houses into their own
  sheet cells; `tools/restyle_recolour.py` holds the exact colour changes for the player, the
  start town's people, rooms 0-6 and enemies 0-2. PixelLab's raw results and the fitted pieces are
  in `art/concept/restyle/v2/`.
- The houses were redrawn inside their old silhouettes, so their design scripts no longer
  describe their pixels, only their collision and depth. Do not re-export them from the scripts.
- The start town's other six buildings and rooms 0-6 then took the first house's design (door,
  window, siding, shingles, corner boards), each in its own colours: `tools/first_house_style.py`,
  with PixelLab's layouts and the art before it in `art/concept/restyle/v4/`. Running
  `restyle_install.py` or `restyle_recolour.py rooms` again would undo it.
- Three of them -- the green-roofed, the blue-roofed and the two-storey red house -- also have the
  first house's raised porch: brick foundation, steps, plank deck, and a porch roof in the house's
  own roof colour. `tools/porch.py` holds its pixels, collision and depth together; the art before
  it is in `art/concept/restyle/v5/before/`.
- Those three also have the first house's whole roof, each in its own colours: the front gable with
  its white trim and two windows, the shingles running back to a point with no outline, the deep side
  wall, the chimney. `tools/gable.py` holds its rules; run on its own it draws the first house's roof
  by them and compares it with the picture (0 pixels differ). The slate, the red-roofed and the
  bookshop keep their side-on roofs, with the same open shingle edges and white trim. PixelLab's
  layouts and the art before are in `art/concept/restyle/v6/`.

## Two rules

1. **One palette.** Every colour drawn, art and UI alike, is one of
   `game_palette.gpl`.
2. **Four colours a tile.** No 16px cell holds more than four colours: the
   NES's own limit.

No effect blends, because a blend makes colours no palette has. Where the game
washes or dims, it dithers instead: a Bayer pattern picks which pixels take a
palette colour, so every pixel is still exactly one of the palette.

| Effect | How |
|---|---|
| Cave rock out of view | 11 of every 16 pixels black |
| Water's shore | a pale blue rim, `#dcf0ff` |

## Interiors

Dungeon walls and floors and the house rooms follow `INTERIOR_STYLE.md`: one
set of materials and one way of drawing a brick, a block or a plank, whatever
the projection. `python tools/interior_style.py` checks them.

## Overworld

The ground, the trees and other objects, the houses, the entrances and the
cliffs follow `OVERWORLD_STYLE.md`: ground as a flat fill, built pieces in the
interiors' materials, objects drawn as the enemy sprites are.
`python tools/overworld_style.py` checks them.

## Items

The item and weapon icons, and a craftable's drawing where it is placed in
the world, follow `ITEM_STYLE.md`: one drawing in four key tones, coloured by
one of the world's ramps. `python tools/item_style.py` checks them.

## Enemies

**NES style at every size (the user, 2026-11-04), growing with tier and difficulty.** `SPRITE_STYLE.md` is the rule, measured from the 26 sprites the user picked, and `tools/sprite_agent/` makes each sprite with a fresh agent that reads only the rule, the prompt and its brief. The rest of this section describes the old B and C rule.

Battle sprites follow `SPRITE_STYLE.md`: every enemy is a combination of styles B
and C, at most three tones per material, drawn to read on the battle's pure
black. `python tools/enemy_style.py` checks them.

## Keeping sprites consistent

A colour that is off the palette goes where `fcremap.py` sends it:

- **Merged near-duplicates** go to the colour they merged into, the more-used
  of the pair: two nearly identical wasteland browns, water's `#ffffff` foam
  and the snow's `#fcfcfc`, and so on.
- **Leftover FC World colours** go to the old colour playing the same part:
  foliage greens to the old trees' greens, grounds back to their grounds.
- Anything else goes to its nearest palette colour (CIELAB).

Sprites that mean the same thing share exact colours. Every tree, the ASCII
ones in the build script and the plugin-drawn ones in `trees/`, uses the same
three greens: `#235436`, `#058f3a` and `#05c43a`. The houses use the colours
they had originally. The stone house has white brick `#fcfcfc`, grey mortar
and side `#9797aa`, and a brown roof and door `#94703d`. The white house has
white siding, grey trim and a dark roof `#282828`.

## How it is applied

`tools/palette_pass.py --write` puts the sheet and the player sprite on the
palette and enforces four colours a tile. **Run it last**, after any
`tools/gen_*.py` or anything else that paints into the sheet. It is idempotent.
It leaves alone the tint masks, which must stay pure white, and the
generators' hand-painted masters, which are never drawn. It also writes
`src/fc_palette_lut.inc` from the palette.

The code's own colours go through the same table. `fc_draw_color()` and
`fc_snap()` (`include/fc_palette.h`) replace `SDL_SetRenderDrawColor`, so a
colour typed into the source lands where the art's colours land.

To check a frame: `python tools/palette_check.py some.png`. Renders from
`shot.exe` and `dngshot.exe` report 0 pixels off the palette.

The few translucent draws (the door prompt box, debug grids) have their
colour on the palette but still alpha-blend. A weapon's swing does not: its
arc is solid and dithered (`ITEM_STYLE.md`).

## Unused art

`tools/prune_sheet.py` blanked 59 cells nothing draws. `make sheetcensus`
compiles the game's own drawing code with every `SDL_RenderCopy` reporting its
source cell, then draws whole worlds, every dungeon type in every material, and
every interior. The prune list is chosen by hand. The census can veto it but
not extend it, because it cannot see art that is drawn but not wired in yet,
like the pyramid in the sheet's bottom-right corner.

## Painting new art

Draw through the pixel plugin (the Aseprite MCP tools). Open
`fc_palette.aseprite` or load `game_palette.gpl` as the palette, and paint four
colours to a tile. Then run `tools/palette_pass.py` to confirm the tiles pass.

## Trees and buildings

`art/structures/build_fc_structures.py` builds the trees and houses and stamps
them into `assets/tileset.png` (`--stamp`). Ordinary ground has two tree kinds,
both two tiles tall, drawn through the plugin with sources in
`art/structures/trees/`. One is the three-lobe column, and the other is the
stacked-clumps tree. The renderer picks between them half and half
(`tree_col()` in `src/tilemap.cpp`). Snow has two conifers. The houses keep
every line and their exact footprint, so town collision and the door cells are
untouched.

## Files

| File | What it is |
|---|---|
| `game_palette.gpl` | The palette. Edit this to change it |
| `fcremap.py` | Reads the palette; where off-palette colours go |
| `fc_palette.aseprite` | The palette as swatches, built through the plugin |
| `fc_compare.aseprite` / `.png` | Before and after, built through the plugin |
| `before/` | The original game's three views, frozen |
| `fc_world_reference.png` | FC World's tileset, the reference for the trees |
| `build_compare.py`, `mcpc.py` | Rebuild the board: `make shot`, then `python art/direction/build_compare.py` |
| `tools/palette_pass.py` | Puts the art on the palette; writes the game's lookup table |
| `tools/palette_check.py` | Is a rendered frame on the palette? |
| `tools/prune_sheet.py`, `make sheetcensus` | Which cells are drawn; blank the ones chosen to go |
