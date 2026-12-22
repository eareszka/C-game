# Village room rosters (draft for approval)

Each village door opens a room of its pool that no other door in the world opens
(`src/village_rooms.inc`, dealt in `stamp_village`). The caps are 4 plains, 2 meadow,
3 forest, 3 desert, 3 snow and 2 wasteland villages a world, so each pool's size is
exact: cap × the most doors one of its villages holds (4; the meadow 3).

The rules every room keeps:
- one screen, at Mother 1/2 NES scale;
- the shell is the town rooms' straight 45° shell, sized to its house (small 4, medium 5, large 6 tiles wide). Desert houses are round outside, so their rooms are `round_room()`, after the Saturn Valley rule;
- door DOOR 10×24 (DOOR_FRONT 14×24 in a round room) and windows WINDOW 16×16;
- walls in the house's own outside material;
- furniture is PixelLab pieces at their exact boxes, 4 colours a tile;
- decor stays off the floor's paths, with a clear walk from the door to all open floor;
- one moving thing at most, on the ambient beat;
- no upstairs (every village house is one storey).

**Unique** means two rooms in a pool never share a layout (where the bed, the
work area and the open floor sit) or a signature piece (the one thing you remember
the room by). Sizes: S = 4-wide house, M = 5, L = 6.

---

## Plains (16): white plaster between bark timbers, honey boards

| # | Who lives here | Size | Layout | Key furniture | Signature piece |
|---|---|---|---|---|---|
| P1 | beekeeper | S | bed back-right, work bench left | bench, honey jars shelf | hive frames stacked against the back wall |
| P2 | weaver | M | loom centre-back, bed front-right | loom, yarn baskets | a big loom with a half-woven blanket |
| P3 | cobbler | S | bench by the window, bed left | last bench, shoe rack | a wall of hanging boots |
| P4 | baker | L | oven right wall, table centre | table, flour sacks | a brick bread oven with a moving glow |
| P5 | candle maker | M | dipping rack back-left, bed right | rack, wax pot | rows of candles hung to dry |
| P6 | clockmaker | M | desk centre-back, bed left | desk, small clocks | a tall clock with a swinging pendulum (animated) |
| P7 | shepherd | L | lambing pen right, bed back-left | pen, fleece pile | a crook and bells on pegs, a lamb in the pen |
| P8 | potter | M | wheel front-left, shelves back | wheel, pot shelves | a kick wheel with a pot on it |
| P9 | old soldier | S | bed back, trunk foot of bed | trunk, chair | an armour stand with a dented helmet |
| P10 | schoolteacher | L | three small desks facing back wall | desks, chalkboard | a chalkboard with a sum on it |
| P11 | fiddler | S | chair centre, bed right | chair, music stand | fiddles hung on the back wall |
| P12 | basket maker | S | baskets around a stool, bed back-right | stool, reed bundles | a tower of nested baskets |
| P13 | painter | S | easel centre, canvases leaning | easel, canvases | an easel with a landscape of the village |
| P14 | birdkeeper | M | cages on stands, bed left | cage stands | a big cage with a bird that hops (animated) |
| P15 | twins' house | L | two beds side by side, toy box | two beds, toy chest | a rocking horse |
| P16 | widow | S | rocking chair by the window, bed right | rocking chair, sewing basket | a framed portrait over a little table with flowers |

## Forest (12): the same timber walls, darker heartwood boards, deep green cloth

| # | Who lives here | Size | Layout | Key furniture | Signature piece |
|---|---|---|---|---|---|
| F1 | trapper | M | pelts back wall, bed right | stretching frames | pelts on frames |
| F2 | mushroom forager | S | drying racks left, bed back | racks, baskets | strings of drying mushrooms |
| F3 | woodcarver | L | bench across the back, bed front-right | bench, shavings | a half-carved bear statue |
| F4 | bowyer | M | rack left wall, table centre | bow rack, table | a wall of bows and a quiver stand |
| F5 | charcoal burner | S | sacks right, bed left | sacks, stove | a black iron stove glowing (animated) |
| F6 | resin tapper | S | pots along the back, bed right | pots, buckets | a barrel of amber resin with a ladle |
| F7 | owl hermit | S | perch centre-back, cot left | perch, books | an owl on a branch perch |
| F8 | tanner | L | vat right, hides hung | vat, hide frames | a big tanning vat |
| F9 | herb witch | M | cauldron centre, shelves | cauldron, jars | a hanging cauldron over coals |
| F10 | lumber family | L | two bunks left, long table right | bunks, table | a huge two-man saw on the back wall |
| F11 | fern gardener | S | planters along the walls | planters | a fern in a pot as tall as the player |
| F12 | storyteller | M | armchair facing a fireplace, rug | armchair, fireplace | a stuffed deer head over the fireplace |

## Meadow (6): yellow clapboard (the small house red), white trim, pine boards

| # | Who lives here | Size | Layout | Key furniture | Signature piece |
|---|---|---|---|---|---|
| D1 | farmer's family | L | long table centre, beds right | table, benches | a pie on the table, a dinner bell |
| D2 | dairy farmer | L | churn left, bed back-right | churn, pails | a butter churn with a wheel of cheese |
| D3 | seed keeper | S | drawers back wall, cot right | seed drawers | a cabinet of little seed drawers |
| D4 | hired hand | S | cot, one chair, nothing else | cot, chair | a hat and pitchfork on a peg |
| D5 | orchard keeper | M | apple crates, bed left | crates, press | a cider press |
| D6 | egg seller | L | nesting boxes right wall, table | nesting boxes | a hen sitting in a nesting box (animated) |

## Desert (12): round rooms in the pyramid's sandstone, floor a step down

| # | Who lives here | Size | Layout | Key furniture | Signature piece |
|---|---|---|---|---|---|
| S1 | water seller | M | jars around the wall, mat centre | water jars | a great clay cistern |
| S2 | rug weaver | L | upright loom back, rugs piled | loom, rug pile | a hanging rug with a sun pattern |
| S3 | spice trader | S | shelves both sides | spice sacks | open sacks of red and gold spice |
| S4 | astronomer | M | low table, scrolls | table, scroll pot | a brass telescope by the window |
| S5 | camel driver | L | saddle on a stand, mat bed | saddle stand, bags | a camel saddle with tassels |
| S6 | glassblower | M | furnace right, shelves | small furnace | coloured bottles in the window light |
| S7 | storyteller's tent | S | cushions round a low table | cushions, teapot | a brass teapot with steam (animated) |
| S8 | date farmer | S | baskets, mat bed | baskets | a potted date palm |
| S9 | snake charmer | S | basket centre, mat | baskets, flute | a basket with a snake rising (animated) |
| S10 | well digger | M | ropes and buckets, cot | ropes, pick | a coiled rope and winch |
| S11 | potter of jars | L | kiln back, jars | kiln, jars | painted amphorae on a stand |
| S12 | the sleeper | S | only a bed and a sunlit floor | bed | a hammock strung across the room |

## Snow (12): log walls, plank floor, furs

| # | Who lives here | Size | Layout | Key furniture | Signature piece |
|---|---|---|---|---|---|
| N1 | ice fisher | S | auger and buckets, cot | buckets, rod | an ice auger and a fish on a line |
| N2 | furrier | M | coats on a rack, bed | coat rack | a white fur coat on a stand |
| N3 | sled maker | L | sled half-built centre, bed | bench | a sled on trestles |
| N4 | stove keeper | S | big stove centre, cot | stove | a round iron stove with a kettle (animated) |
| N5 | skier | M | skis by the door, bed | ski rack | crossed skis over the bed |
| N6 | hunter | L | antlers, table, bed | table, chairs | an antler chandelier |
| N7 | knitter | S | armchair, yarn | armchair | a huge half-knitted scarf trailing over the floor |
| N8 | trader | M | crates, counter | counter, crates | a scale on the counter |
| N9 | elder | S | bed with a heavy quilt, chest | chest | a carved totem post |
| N10 | snowshoe maker | M | frames on the wall | bench | snowshoes hanging in a row |
| N11 | sauna house | L | wooden benches, stove of stones | benches | a stove of hot stones with a bucket and ladle |
| N12 | the lonely one | S | a bed and a window | bed | a frosted window with a candle in it |

## Wasteland (8): ruined dark stone, slate floor, Yume Nikki's quiet strangeness

| # | Who lives here | Size | Layout | Key furniture | Signature piece |
|---|---|---|---|---|---|
| W1 | scavenger | M | heaps of scrap, cot | scrap heap | a heap of mismatched gears |
| W2 | the watcher | S | a chair facing the wall | chair | a single eye painted on the wall |
| W3 | barracks sleepers | L | three bunks in a row | bunks | identical bunks, one with a shape under the blanket |
| W4 | lamp tender | M | lamps everywhere, cot | lamps | a red lamp that flickers (animated) |
| W5 | the empty room | S | nothing but a rug | rug | a rug with a black hole drawn in its middle |
| W6 | mask maker | L | masks on the back wall, bench | bench | a wall of blank masks |
| W7 | radio keeper | M | table with a radio, cot | table | a crackling radio set (animated dial) |
| W8 | doll house | S | shelves of dolls, small bed | shelves | dolls all facing the door |

## Sizes

The size mix follows `make roomcensus` (200 worlds, seeds 1-200): the mean doors a
world has on each width, scaled to the pool's total. Meadow keeps 3 large rooms,
because every farm's front row starts with its large farmhouse.

| Pool | S | M | L | Rooms | Measured mean S / M / L a world |
|---|---|---|---|---|---|
| plains | 7 | 5 | 4 | 16 | 4.29 / 2.94 / 2.48 |
| meadow | 2 | 1 | 3 | 6 | 2.18 / 0.26 / 2.27 |
| forest | 5 | 4 | 3 | 12 | 3.07 / 2.10 / 1.75 |
| desert | 5 | 4 | 3 | 12 | 2.87 / 2.08 / 1.64 |
| snow | 5 | 4 | 3 | 12 | 3.06 / 2.00 / 1.86 |
| wasteland | 3 | 3 | 2 | 8 | 1.55 / 1.65 / 1.25 |

The wasteland was planned at 10. The census never saw a wasteland village with more
than 4 doors, and the arithmetic agrees: a third hut past the well ends a tile beyond
the row. So it is 2 × 4 = 8, and **66 rooms in all**.
