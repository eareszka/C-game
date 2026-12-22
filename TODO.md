# TODO: Four Castle Chronicles to 1.0

The master to-do list. Checked against the code and re-prioritised on 2026-12-20 (HEAD 8183fe6, WORLDGEN 36, save v23). It replaces the stage list in PRODUCTION_PLAN.pdf (2026-10-10), which is out of date. Tick items off as they land.

## Where the game stands (2026-12-20)
| Area | State |
|---|---|
| World, 9 dungeon types, battle engine, crafting | Done. Roads are one country-road network, with 60 landmark designs and 32 unique places (`src/poi.cpp`) |
| Title screen, save/load (v23), play vs `--debug`, death (wake at home) | Done |
| Intro: the lost dog (`src/intro.cpp`, `run.bat --intro`) | Built: the foggy night, the dog, the note, the hand rising, the forced loss, the next morning |
| Story arc ARC1→TURN→DESCENT→OPEN→AMNESIA, leads, notes, map marks, "Where's my dog?" | Done in code. Many lines are drafts awaiting approval. The ending isn't built |
| Battle bomb (X spends an `ITEM_BOMB`, recipe in `craft_catalog.inc`) | Done |
| Ready gate (`include/ready.h`) | **75 of 101 enemies ready.** Not ready: 13 29 31 34 36–38 40 41 44–49 51 52 65 89–100, which includes the story bosses **49 (ARC1)**, 44, 52, 98, 34 and 100 |
| Boss sites | Bosses 6, 23 and 30 are ready. **49 Physeter still has 1,000,000 HP as a test** (`enemies.cpp` Physeter). 100 can't be reached |
| Settlements | Bloom (town 0) and its interiors are done. Town 1 has no collision, depth or interiors. Town 2 Xuelin is placed (WORLDGEN 10), with its shop pieces in progress. Villages borrow Bloom's rooms until their own 66 are drawn (art/interiors_nes/villages/). **The castles are empty stubs** (`include/castles.h:24`) |
| Audio | SFX mixer done. Music engine done, and the title, victory, overworld, house, cave, graveyard, catacombs and Stonehenge songs are written. Battle, boss, town and other dungeons are missing |
| Menus | Quitting still means holding ESC for 3 s (`main.cpp` esc_hold_time). No pause screen, rebinding, speaker names, stage cards or demo-end card |
| Packaging | `dist.bat` builds the zip. **Beta 0.1 has never been sent to anyone** |

---

## Decisions only you can make
1. ~~**The ending.**~~ Decided 2026-11-07 ([docs/story.md](docs/story.md)): beat the hive (100), the boy writes a note to bring his dog back, and the world resets. **Still open:** what the reset restores, whether he remembers, the last shot, New Game+.
2. **The castles.** What are the 3 placed castles (ocean, mountain, lava) and the unplaced 4th for? The game's title depends on the answer. Until it's decided, the castles shouldn't be stamped in a tester build.
3. **The boss roster.** The code uses {6,23,49,30 | 52,44,98 | 34 | 100}. I treat the code as the source of truth unless you say otherwise.
4. **The true world.** Is it still part of the plan now that the ending is a reset? It's the biggest unknown in the schedule.
5. ~~**Music.**~~ You compose it in the built-in music engine ([docs/music.md](docs/music.md)).

---

## Prioritised to-do list (re-ranked 2026-12-20)

The test for the order: what stands between the current build and testers, and then a public ARC1 demo. More world content (unique places batch 3, more landmarks, more road polish) is **on hold until testers have played**. The world is already rich, and every WORLDGEN bump wipes testers' saves.

### 1. Ship Beta 0.1 to friends (a few days)
- [x] Death/respawn, cheats gated to `--debug`, ready gate, minis fallback, packaging script, version string, raft worn/unworn, permanence, starter HP, 00–02 fire from the sprite
- [ ] Close the open playtest notes (`playtest/feedback/notes.md`, 2026-12-19: "45° oblique projected ground")
- [ ] Don't stamp unbuilt settlements (no magenta or checker blocks): the castles, and town 2 if it isn't ready to show
- [ ] Play-test 00–02 and boss 23 at its new 1200 HP
- [ ] Play-test permanence: cut, kill, save, CONTINUE; lose a pack fight after one win; raft unequip on land vs water
- [ ] Play-test the intro from NEW GAME through to the morning on the packaged build
- [ ] Test `dist.bat`'s zip on a PC without MSYS2
- [ ] Create the itch.io page (restricted) and upload the zip
- [ ] Ship **Beta 0.1** to friends: does it start, save, and survive dying?

### 2. Finish ARC1's bosses: this blocks the demo
- [ ] **Boss 49 (Physeter)**: real HP (1M today), a bespoke pattern, art, a check of the boat → sea fight route; then the ready list
- [ ] Boss 06: final art, check the pattern and HP
- [ ] Boss 30: polish; lay its site near a village (it can be "very far" today; needs a WORLDGEN bump, so do it with another bump)
- [ ] Play-test the worm errand in the real game; draw the clues (they use the white note page) and a soft-sand mark at the hidden site
- [ ] Draw the boat (today it's the raft scaled up)

### 3. The text and menu layer every player sees (cheap, big payoff)
- [ ] Add a speaker name to the dialogue box (`core.cpp`)
- [ ] Give routine NPCs lines that change with the story stage
- [ ] Approve the draft lines: the sailor's three questions, the mainland dog answers ([docs/story.md](docs/story.md)), unique places batch 2 (`src/poi.cpp` poi_use)
- [ ] Play-test finding the way: the sailor's answers, the arrows, a first trip off the island
- [ ] Pause screen with quit (to replace holding ESC for 3 s), key rebinding
- [ ] Stage name cards between queued battle stages
- [ ] A "demo ends here" card after ARC1; everything later stays behind the ready gate
- [ ] Shop: stock more than 3 books (the plan says all 23, with regional stock decided later)

### 4. The music players hear most
- [x] Title, victory, overworld, house, starting cave, graveyards, catacombs, Stonehenge
- [ ] **Battle** (plays in every fight), then **boss**, then **town**
- [ ] Other dungeons; the bandstand's tune (it plays `dawn` until you pick one)
- [ ] Leitmotifs still to write: writers, hand, hive

### 5. Settlements on the ARC1 route
- [ ] **Town 1**: collision and depth layers, houses and interiors (`towns.h`); name it
- [ ] Villager sprites (placeholder today)
- [ ] Village interiors: 66 unique rooms, a pool a biome (art/interiors_nes/villages/ROSTERS.md); caps and dealing done (WORLDGEN 38, `make roomcensus`), rosters approved; plains done and approved (rooms 12-27); forest done and approved (rooms 28-39), then meadow → desert → snow → wasteland: designs over tools/village_room.py, `python tools/village_pixellab.py --yes`, `python tools/village_rooms.py`, `python tools/room_unique.py <pool>`
- [ ] Town 2 Xuelin: finish the book shop, the inn and the boss-52 lead

### 6. Then ship the public demo (all of ARC1)
- [ ] LOW and MEDIUM bands through the per-enemy loop, including **65's sprite and pattern**
- [ ] Move the centre-firing patterns to fire from the sprite part (0–5, 8–12, 14, 15, 17, 50, 53, 56, 59, 66, 79, 80, 82)
- [ ] UPPER and HARD bands through the loop, plus 89's pattern
- [ ] Unique places' fights: the swordsman (Duelling Ground), the odd scarecrow, the night waves at the Wagon Ring, the Staircase's wasteland enemy (pick it with the user)
- [ ] Ship the **public demo** (itch.io, and a Steam demo if you want one)

### 7. Mid-game story safety and bosses (TURN and DESCENT: 52, 44, 98, 34)
- [x] **Battle bomb**: X spends an `ITEM_BOMB` and clears the screen
- [ ] **44's unavoidable opener** for the rematch, repeated until a bomb is used (brief `playtest/briefs/44_itqiirpak_bomb_opener.md`); the grasp drawn as a hand outline (`44_grasp_hand_outline.md`)
- [ ] **Make sure the boy can get a bomb before 44's rematch** (the recipe needs bronze, oilbloom and an Everlasting Ember, and the book). Without one, the game softlocks
- [ ] Bosses 52, 44, 98 (Boiuna is a placeholder), 34 Anaye: patterns, HP, leads
- [ ] Resolve decision 2 (castles), then build castle blueprints and interiors or arenas (`castles.h`)
- [ ] **Travel gates that do nothing yet**: cold damage plus Cold-Weather Gear (snow), Lava Charm on the raft over the lava moat, O2 Charm
- [ ] Re-measure `TIER_CUTS` (`dungeon.cpp`), the cave material cut points (`tools/oreprof.cpp`) and the dungeon kind targets (`dungeon_kinds.cpp`) with `make dngcensus` after the one-blob biomes
- [ ] Hook up the remaining item effects: Campfire warp, Smoke Bomb, Compass, Spyglass/Binoculars zoom, attacks that poison
- [ ] Music for the farlands and the tier-2 bosses
- [ ] Ship **Beta 0.5**

### 8. The rest of the enemy loop (keep it running alongside the others)
Story bosses first, then the rest, one enemy per session as now.
- [ ] Story bosses: 44, 52, 98, 34, 100 (49 is in section 2)
- [ ] 65 and 89–99; SEVERE and ELITE bands
- [ ] Rewrite the remaining old prototype patterns (13, 29, 31, 36–38, 40, 41, 45–48, 51)
- [ ] Animation for the enemies installed as stills

### 9. The ending (depends on decision 1's open points and decision 4)
- [ ] Make the swarm (100) reachable: place it in the cave during the OPEN stage
- [ ] Support more than 2 phases: turn `ENRAGED` (`enemies.cpp`) into a list of thresholds
- [ ] Flesh Planet: sprite pass, a multi-phase pattern, drops
- [ ] The finale ([docs/story.md](docs/story.md)): after the hive falls, the boy writes a note to bring his dog back and the world resets
- [ ] The true world (per decision 4)
- [ ] AMNESIA epilogue, credits screen
- [ ] Ship to closed testers only (no spoilers)

### 10. Release 1.0
- [ ] Balance pass with `spawncensus` plus tester reports: EXP, ore bands, gold prices, recipe costs. **Enemies, ore and EXP are finite** (nothing respawns): check the curve can be climbed without grinding
- [ ] Clean up loose ends: oilbloom art (`resource_node.cpp`), tail-swing TODO (`enemies.cpp`), dead `#if 0` (`tilemap.cpp`), rooms without layouts (`interior.cpp`)
- [ ] Clean up the 8 farmstead barns (`art/structures/props/plains/barn_design.py`). Weakest parts: barn g's hay hood and cupola, the silo's cap on d, the plank doors on f, the small windows on e
- [ ] Remaining music and a final sound pass
- [ ] Update `CPP_GUIDE.md` §5 (it is stale)
- [ ] A full playthrough from a fresh save on the packaged build, then **1.0**

### On hold until testers have played
- [ ] **Unique places, batch 3**: Great Web, House Too Tall, Beaver Lodge, Great Windmill, Empty Fair, Kennels, Worn Circle, Buried Colossus, Night Market, Observatory, Page Fall, Your House, Beached Leviathan, Drowned Town. Each needs a new system first (day and night clock, insides, minigames, map reveal, sea places). Dropped as too like what the game has (2026-12-15): Stranded Ship, Antler Arch, Locked Barn, Unfinished Field, Giant's Wheelbarrow, Frozen Battle, Snowman Village, Nest of Keys, the Swing, Key Tree and Kite. After this, draft a new list for approval
- [ ] More landmarks and road polish beyond the open feedback notes

---

## How to work through it
- Three lanes that rarely collide: **Enemy** (one enemy per session, through the per-enemy loop), **Systems** (one outer-game item at a time), **World** (blueprints, towns, castles).
- A stage is done when the packaged zip runs from a new save to the end of that stage's content with debug keys off, every ready enemy has passed `battlecensus` and your playtest, and `spawncensus`, `craftcheck` and `dngportals` all exit clean.
