# Changelog

## 0.1.0-beta (unreleased)

The first build for testers: the starting island, Bloom, the mainland, and the first three bosses.

- Every house in a plains village has its own inside, and no two houses in a world share one. There are 16 rooms in all, each sized to its house and each with its own household: a beekeeper's hives, a weaver's loom, a baker's glowing oven, a clockmaker's tall clock, a shepherd's lamb in a pen, a schoolroom, twins' beds and a rocking horse, and more. Forest villages now have 12 rooms of their own too, under darker heartwood floors: a trapper's pelts on frames, a woodcarver's half-carved bear, a charcoal burner's glowing stove, an owl on its perch, a herb witch's cauldron, a lumber family's bunks, and a storyteller's crackling fireplace with a deer head over it. Every piece of furniture now stands in the same 45-degree view as the room. The other villages still borrow Bloom's rooms for now.
- A world now has at most 4 plains, 2 farm, 3 forest, 3 desert, 3 snow and 2 wasteland villages, still 12 in all. This sets up giving every village house a room of its own: once a biome's rooms are drawn, no two doors in a world open the same room. Older saves will not continue.
- A fight no longer has to end in a win or a loss. Each fight lasts at most 3 minutes; for the last 15 seconds a clock counts down in the top right corner, and when it runs out the enemy gets away. You can also use the Escape Charm from the TAB menu during a fight to get away yourself; in a dungeon it takes you back inside the entrance. Either way you drop a quarter of your gold and win nothing, and the enemy stays where it was, so you can come back for it with a better weapon. It stands still for a few seconds afterwards so you can walk away. A story boss that gets away isn't beaten; go back and fight it again. The opening night's fight has no clock and no escape.

- Where a road runs onto a slanted bridge, the last stretch looks like the rest of the country road (edged on both sides) instead of a thin town street, and it reaches the planks without a square piece missing at the water's edge.
- You can crawl into the Giant's Boot through the hole in its heel: a little round stitched-leather room with a pair of socks hung up, two candles and a coiled bootlace.
- Going upstairs in Bloom's tall red-brick house now takes you through a stairwell: a staircase on its own in the dark, with a landing and a door at each end. Holding left or right climbs it.
- The lighthouse keeper has a round whitewashed room of their own at the foot of the tower instead of a borrowed kitchen, and a ladder climbs from it to the lamp room at the top.
- Every bottle at Bottle Shore now holds a note. Each one you read marks a different place you haven't found yet on your map, and leaves the bottle empty. The bottles look like green glass bottles now, not blue pills.
- The Blank is a magenta and black checkerboard, like a missing texture, instead of a flat grey square.
- Unique places you've found no longer show as violet diamonds on the map.
- The countryside has 60 kinds of landmark instead of 6, from a wayside shrine and a sword in a stone to an igloo, a phone booth with nobody in it and a sandcastle on its own patch of sand, each with a chest. You won't meet the same one again until you've gone a long way. Older saves will not continue.
- The game closes at once when you quit, instead of freezing for a few seconds first.
- Every large graveyard and catacombs is filled with gravestones in proportion to the ground inside its fence: about one to every nine tiles, fewer where the fence has moved in round water or a road.
- Large graveyards and catacombs have no paved courtyard any more: the road stops at the gate, and the gravestones are back inside. The fence or wall now always closes all the way round, moving in past water, rock or anything else in the way instead of leaving a gap. Older saves will not continue.
- Pyramids stand on plain ground again, with the road running straight up to the stairs. A graveyard's bottom gate road is an ordinary diagonal road, a gate whose road only loops back to another gate's is walled up, and roads meet the side gates without a seam. Older saves will not continue.
- Graveyards no longer stand across a cliff, a yard's ground ends along the shoreline where it meets water instead of in square blocks, a walled-up gate's road is taken up too, and the right-hand gate joins its road as cleanly as the left. Older saves will not continue.
- A graveyard or catacombs has one gate now, on the side its road comes from, instead of up to three with roads wrapping round to them. Yards no road reaches get a plain opening facing the nearest road, with no dead-end roads, and the dead ends and blobs the extra gates left behind are gone. Older saves will not continue.
- Large graveyards and catacombs have one to three gates, each with its own road leaving at the yard's own angle. Older saves will not continue.
- A graveyard's paving has the road's dark edge along its walls, and the road runs straight in through the gate. Older saves will not continue.
- Walled graveyards and catacombs are paved like the road inside their walls, and pyramids stand on a patch of road. Older saves will not continue.
- Roads to pyramids, dungeons and town gates now end straight at the door or gate, and lanes keep one even width. Older saves will not continue.
- An oasis's pool is ringed with stones like the hot spring, with the same blue water.
- Lanes to barns, camps and expeditions run straight out of the doors and make one clean turn to the road. Older saves will not continue.
- Roads by rivers and cliffs keep to clean straight and diagonal runs, and farm lanes reach the barn doors in one piece. Older saves will not continue.
- Press Ctrl+S to save a picture of the screen with a note about what looks wrong.
- Roads and trails are now one network of country roads, joined up and bridged the same way. Older saves will not continue.
- Roads run in straight stretches and clean diagonals, like a map built from tiles. The world has changed, so older saves will not continue.
- Trails to dungeons, camps and barns are now ordinary roads, so enemies keep off them as they do roads. The world has changed, so older saves will not continue.
- Roads and trails curve gently instead of running ruler-straight for long stretches. The world has changed, so older saves will not continue.
- **Seventeen more unique places**, none like anything already in the world: a piano in a clearing, a bathtub full of rainwater with a key at the bottom, a door standing alone in the snow that opens on another place, a giant hourglass to flip, a patch of glass where your reflection lags, a snow globe as wide as a house, the Blank where the music stops, an armchair on an island to watch the sun go down from, and more. Places are now only laid where you can walk to them (or reach by raft). The world has changed again, so older saves will not continue.
- **Fifteen unique places**, three in each biome, each found once in a world: a charcoal burner who trades for wood, a giant chessboard with one move to find, an ice sculptor who carves each story boss you beat, a hot spring, an eye that shuts as you come near, and ten more. Some have a trail; the rest are stumbled on. The world has changed, so older saves will not continue.
- Losing a fight wakes you at home with full health and poison cured. Before this, you were left at 0 HP.
- **One desert, one snow country, one wasteland.** They used to be scattered as five to nine patches each, and the wasteland could be almost missing from a world. Now each is a single region about four minutes' walk across: the desert nearer home on the ocean side, the snow and the wasteland farther out toward the mountains. Forest and meadow are unchanged.
- Saves now name the world they were played in. A save from before this change will not continue (CONTINUE is greyed with a note); NEW GAME replaces it.
- Only finished enemies appear in dungeons (`include/ready.h`). Boss sites without a finished boss say "NOT YET".
- On the map, enemies without their own small sprite are drawn as a shrunk battle sprite instead of a red square.
- Skvader, Wolpertinger and Treesqueak now fire from their heads and mouths, not their middles.
- Olgoi-Khorkhoi (boss 23) now has 1200 HP, up from 165.
- The test keys (T to win a battle, T to skip an hour, F1) only work in `--debug`.
- The game finds its assets and save file next to `game.exe`, however it is launched.
- The title screen shows the version, a note that beta saves may be wiped, and where to report bugs.
- `dist.bat` builds a zip that runs on a PC without MSYS2.
- **Nothing grows back.** Trees, rocks, gravestones, oilblooms, cave ore veins and every dungeon enemy you beat stay gone, across saves. In a pack fight, each enemy you beat stays dead even if you lose to a later one.
- Each starter dungeon now holds at least two Treesqueaks, so the raft's Vine can always be found. The great bat drops all 6 Wing Skin for the sail.
- The raft is worn like the boots: crafting it puts it on, and ITEMS can take it off (not while you're on water).
- Skvader now has 180 HP (was 240) and Treesqueak 240 (was 320).
- The save format is now version 18. Older saves still load: a raft you own starts worn, and nothing counts as destroyed.
- **Sound.** A small built-in mixer (no SDL_mixer, no new DLLs) plays effects the game synthesizes at start-up: shots, hits, grazes, being hit, an enemy's phase change, weapon swaps, victory and its pickups, defeat, the wipe into a fight, the menus and title, the speech box typing, swinging at and breaking things, chests, level-ups and stairs. Any clip can be replaced by a WAV of the same name in `assets/sound/` (`shot.wav`, `enemy_hit.wav`, ...); `make sfxdump` writes them all out to listen to.
- OPTIONS on the title screen has MASTER and SOUND volumes, 0-10. They and fullscreen are kept in `settings.txt` beside `game.exe`.
