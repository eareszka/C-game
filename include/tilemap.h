#ifndef TILEMAP_H
#define TILEMAP_H

#include <SDL2/SDL.h>
#include "camera.h"
#include "resource_node.h"   // HarvestResult, WeaponType
#include "poi.h"             // the unique places

#define MAP_WIDTH  3000
#define MAP_HEIGHT 3000
#define TILE_SIZE  32
// The world a seed grows. Bump it whenever generation changes what a seed
// grows: a save names the version it was played in, and one from another is
// refused (save.cpp), since its dungeons, landmarks and ground have moved.
enum { WORLDGEN_VERSION = 39 };   // 3: the props (2026-10-26); 4: the snow's props (2026-10-27); 5: the wasteland overhaul, void pools and volcanoes (2026-10-27); 6: its stage 2, walls, mazes, the gate, rubble; 7: wasteland rivers are void; 8: their change cut across the river; 9: the wasteland's roster filled out, its remains; 10: town 2 (Xuelin) on the snow's edge; 11: trails from the roads to some dungeons, the wasteland's trail network gone; 12: trails reach further, branching; 13: small graveyards trailed, spurs to camps, farms and old trails; 14: trails without rings, folds or fat stretches; 15: barns in four farmsteads in five, eight designs kept apart; 16: barns in half the farmsteads, farm spurs to the barn door only; 17: a third of the farmsteads, a third of those with a lane, trails one even width; 18: trails wind more (drawn as half-size roads); 19: trails wind as much as roads; 20: the unique places (2026-12-13); 21: their batch 2, and only where a walker can reach (2026-12-15); 22: roads and trails curve gently, no ruled straights (2026-12-15); 23: trails are roads (2026-12-16); 24: roads laid in straight and 45-degree pieces (2026-12-16); 25: one country-road network (2026-12-16); 26: pieces dodge obstacles, lanes take small props (2026-12-16); 27: lanes laid as designed dead ends (2026-12-16); 28: no lumpy lanes, roads come to doors and gates by a designed approach (2026-12-17); 29: graveyard yards and pyramid courts paved as road (2026-12-17); 30: the road runs on into a yard's gate (2026-12-17); 31: yards have one to three gates, roads leave them in the yard's projection (2026-12-17); 32: pyramids without courts, yard gates as country roads, redundant gates shut, seamless side gates (2026-12-18); 33: yards on level ground, floors follow the shore, shut gates' roads taken up, east gate seam (2026-12-18); 34: one gate per yard, on the side its road comes from, the road a branch to it; a yard no road reaches gets a bare opening (2026-12-18); 35: yards have no court, the road ends in the gate, gravestones inside, the fence closed and moved in round what it cannot stand on (2026-12-19); 36: sixty landmark designs, the same one not again within 300 tiles (2026-12-20); 37: a road ring round the starting island, joined to the network (2026-12-21); 38: villages capped per room pool, their doors dealt rooms of their own (2026-12-21); 39: barns' doors open their rooms (2026-12-21)

// The shape of the world. Two opposite edges are hard borders -- the ocean and
// the mountain edge across from it -- and the other two are joined: walk off
// one and you arrive at the other, and the ground carries on as if the edge
// were any other stretch of it. Which pair is joined follows the ocean, so it
// is rolled with the seed in phase 1 and read from the map from then on.
typedef enum WrapAxis { WRAP_X = 0, WRAP_Y = 1 } WrapAxis;

enum TileId {
    TILE_GRASS   = 0,
    TILE_PATH    = 1,
    TILE_TREE    = 2,
    TILE_WATER   = 3,
    TILE_CLIFF   = 4,  // elevation 1 (lowest)
    TILE_ROCK    = 5,
    TILE_RIVER   = 6,
    TILE_HUB     = 7,
    TILE_CLIFF_2      = 8,  // elevation 2
    TILE_CLIFF_3      = 9,  // elevation 3
    TILE_CLIFF_4      = 10, // elevation 4
    TILE_CLIFF_5      = 11, // elevation 5 (highest)
    TILE_CLIFF_EDGE_1 = 12, // south face: drop from elev 1 → 0
    TILE_CLIFF_EDGE_2 = 13, // south face: drop from elev 2 → 1
    TILE_CLIFF_EDGE_3 = 14, // south face: drop from elev 3 → 2
    TILE_CLIFF_EDGE_4 = 15, // south face: drop from elev 4 → 3
    TILE_CLIFF_EDGE_5 = 16, // south face: drop from elev 5 → 4
    TILE_SAND         = 17, // desert biome ground
    TILE_SNOW         = 18, // snow biome: one blob, far out on the mountain half
    TILE_WASTELAND    = 19, // wasteland biome: one blob, against the cliff peak
    TILE_LAVA         = 20, // lava pools/streams inside wasteland
    TILE_MEADOW       = 21, // open plains biome (sparse trees)
    TILE_POND         = 22, // small water features inside meadows
    TILE_GOLD_ORE     = 23, // gold ore vein — spawns at high elevation / in caves
    // Snow-biome cliff variants (body only — edges stay brown)
    TILE_CLIFF_SNOW_1 = 24,
    TILE_CLIFF_SNOW_2 = 25,
    TILE_CLIFF_SNOW_3 = 26,
    TILE_CLIFF_SNOW_4 = 27,
    TILE_CLIFF_SNOW_5 = 28,
    // Wasteland-biome cliff variants (body only — edges stay brown)
    TILE_CLIFF_WASTE_1 = 29,
    TILE_CLIFF_WASTE_2 = 30,
    TILE_CLIFF_WASTE_3 = 31,
    TILE_CLIFF_WASTE_4 = 32,
    TILE_CLIFF_WASTE_5 = 33,
    // West side-face tiles (one per elevation layer, same brown gradient as edges).
    // East faces and the north back face have their own ids further down: the
    // art draws all three differently, the west and east being mirrors of each
    // other and the back face being the rim seen from above.
    TILE_CLIFF_SIDE_1 = 34,
    TILE_CLIFF_SIDE_2 = 35,
    TILE_CLIFF_SIDE_3 = 36,
    TILE_CLIFF_SIDE_4 = 37,
    TILE_CLIFF_SIDE_5 = 38,
    // SW outer corner (where south face meets west/east side face at bottom-left)
    TILE_CLIFF_CORNER_SW_1 = 39,
    TILE_CLIFF_CORNER_SW_2 = 40,
    TILE_CLIFF_CORNER_SW_3 = 41,
    TILE_CLIFF_CORNER_SW_4 = 42,
    TILE_CLIFF_CORNER_SW_5 = 43,
    // SE outer corner (where south face meets east/west side face at bottom-right)
    TILE_CLIFF_CORNER_SE_1 = 44,
    TILE_CLIFF_CORNER_SE_2 = 45,
    TILE_CLIFF_CORNER_SE_3 = 46,
    TILE_CLIFF_CORNER_SE_4 = 47,
    TILE_CLIFF_CORNER_SE_5 = 48,
    // NW inner corner (concave: where north back-face meets west side-face)
    TILE_CLIFF_CORNER_NW_1 = 49,
    TILE_CLIFF_CORNER_NW_2 = 50,
    TILE_CLIFF_CORNER_NW_3 = 51,
    TILE_CLIFF_CORNER_NW_4 = 52,
    TILE_CLIFF_CORNER_NW_5 = 53,
    // NE inner corner (concave: where north back-face meets east side-face)
    TILE_CLIFF_CORNER_NE_1 = 54,
    TILE_CLIFF_CORNER_NE_2 = 55,
    TILE_CLIFF_CORNER_NE_3 = 56,
    TILE_CLIFF_CORNER_NE_4 = 57,
    TILE_CLIFF_CORNER_NE_5 = 58,
    // Dungeon entrance (4x4 tile stamp, solid dark archway)
    TILE_DUNGEON = 59,
    // Blueprint placeholder — marks unconfigured cells inside a town footprint
    TILE_BLUEPRINT = 60,
    // Village placeholder — orange/black checkerboard until sprites are added
    TILE_VILLAGE_PLACEHOLDER = 61,
    // Castle placeholder — black/white checkerboard until sprites are added
    TILE_CASTLE_PLACEHOLDER = 62,
    // Dungeon entrance variants — one per archetype, replaces generic TILE_DUNGEON
    TILE_DUNGEON_CAVE         = 63,
    TILE_DUNGEON_RUINS        = 64,
    TILE_DUNGEON_GRAVEYARD_SM = 65,
    TILE_DUNGEON_GRAVEYARD_LG = 66,
    TILE_DUNGEON_OASIS        = 67,
    TILE_DUNGEON_PYRAMID      = 68,
    TILE_DUNGEON_STONEHENGE   = 69,
    TILE_DUNGEON_LARGE_TREE   = 70,
    TILE_DEAD_TREE            = 71, // dead bare tree — wasteland biome, always 2-tile tall
    // Bare trail worn through the wasteland. Its own tile so the biome edge
    // system can see it as a region and give it a smoothed outline; walkable,
    // and only ever found inside wasteland.
    TILE_WASTE_TRAIL          = 72,
    // The deck a trail crosses lava on. Placeholder art: the trail routes
    // through lava rather than around it, and every lava tile it crosses
    // becomes one of these — walkable, and only ever found with lava around it.
    TILE_WASTE_BRIDGE         = 73,

    // East side-face, and the north back-face: the rim of the plateau seen from
    // above, one tile deep whatever the elevation, where the side faces stack a
    // tile per layer. All three were one id until the art arrived and drew them
    // as three different things.
    TILE_CLIFF_SIDE_E_1 = 74,
    TILE_CLIFF_SIDE_E_2 = 75,
    TILE_CLIFF_SIDE_E_3 = 76,
    TILE_CLIFF_SIDE_E_4 = 77,
    TILE_CLIFF_SIDE_E_5 = 78,
    TILE_CLIFF_BACK_1   = 79,
    TILE_CLIFF_BACK_2   = 80,
    TILE_CLIFF_BACK_3   = 81,

    // The road between settlements, and the bridge that carries it over water.
    //
    // These two take the numbers of TILE_CLIFF_BACK_4 and _5, which were part of
    // the legacy cliff set that nothing has written since the band stopped being
    // a tile — an audit over five seeds and forty-five million tiles found them
    // never placed. Reusing the numbers rather than appending renumbers nothing:
    // every enumerator here has an explicit value and TILE_TOWN0_BASE is pinned
    // at 84 by two static_asserts and an eighty-four-row style table.
    //
    // The two predicates that swept 74-83 as "side of a mountain" are narrowed
    // to end at TILE_CLIFF_BACK_3, or a road would answer yes to being a cliff
    // face and never draw its own ground.
    TILE_ROAD           = 82,
    TILE_ROAD_BRIDGE    = 83,

    // Tiles sampled from assets/tileset.png (256 cols × 256 rows = 65536 tiles).
    // Index within sheet = (tile_id - TILE_TOWN0_BASE).
    // col = index % TOWN0_SHEET_COLS,  row = index / TOWN0_SHEET_COLS.
    TILE_TOWN0_BASE = 84,
    TILE_TOWN0_END  = TILE_TOWN0_BASE + 256 * 256 - 1,
};

#define TOWN0_SHEET_COLS 256
#define TOWN0_SHEET_ROWS 256

// The hand-authored cave: one tile stamped the same in every world by
// tilemap_build_overworld_phase1(), and the fixed interior seed that goes with
// it. Here rather than at either use because two files have to agree on it --
// worldgen stamps the tile, dungeon_wiring_for() recognises it -- and a magic
// coordinate written out twice is one that drifts.
#define DNG_FIXED_CAVE_X    1498
#define DNG_FIXED_CAVE_Y    1572
#define DNG_FIXED_CAVE_SEED 0xCA4E5EEDu
// The starting island's small graveyard, stamped beside it the same way.
#define DNG_FIXED_GRAVE_X   1463
#define DNG_FIXED_GRAVE_Y   1471

typedef enum {
    DUNGEON_ENT_CAVE         = 0,
    DUNGEON_ENT_RUINS        = 1,
    DUNGEON_ENT_GRAVEYARD_SM = 2,
    DUNGEON_ENT_GRAVEYARD_LG = 3,
    DUNGEON_ENT_OASIS        = 4,
    DUNGEON_ENT_PYRAMID      = 5,
    DUNGEON_ENT_STONEHENGE   = 6,
    DUNGEON_ENT_LARGE_TREE   = 7,
    // A massive graveyard. Appended rather than slotted beside the other two
    // graveyards on purpose: `type` is XOR'd into the interior seed
    // (dungeon.cpp's dungeon_generate), so renumbering the enum would silently
    // regenerate every existing world's dungeon interiors.
    //
    // It has no tile id of its own and reuses TILE_DUNGEON_GRAVEYARD_LG. The
    // tile decides only the overworld square's art and answers the two
    // contiguous "is this a dungeon" range tests; the archetype is read from
    // this record, not from the ground. Every entrance tile but LARGE_TREE
    // draws the same solid black square anyway, so a dedicated id would buy
    // nothing today and cost the renumbering described above TILE_ROAD.
    DUNGEON_ENT_CATACOMBS    = 8,
    // Keep last — the number of archetypes, not an archetype. Every table keyed
    // by type and every range clamp on one is sized from this, because the way
    // this enum grows is somebody adding a value and a [8] somewhere quietly
    // reading past its end or clamping the new type back onto CAVE.
    DUNGEON_ENT_COUNT
} DungeonEntranceType;

// The graveyard family is three scales of one archetype. Three separate things
// need to agree on who belongs to it and which of two is bigger: the pairing
// pass links them across scales, entering through a smaller one's mouth
// generates its partner's larger interior, and the gravestone spawner has to
// recognise all of them. Each used to hard-code the SM/LG pair inline, which is
// how a third scale gets silently left out of one of the three.
static inline int dungeon_graveyard_rank(DungeonEntranceType t) {
    switch (t) {
        case DUNGEON_ENT_GRAVEYARD_SM: return 0;
        case DUNGEON_ENT_GRAVEYARD_LG: return 1;
        case DUNGEON_ENT_CATACOMBS:    return 2;
        default:                       return -1;   // not a graveyard at all
    }
}
static inline bool dungeon_is_graveyard(DungeonEntranceType t) {
    return dungeon_graveyard_rank(t) >= 0;
}

typedef struct {
    int x, y;                  // top-left tile coordinate of the entrance stamp
    int size;                  // 0 = small (1×1 tile), 1 = large (2×2 tiles)
    DungeonEntranceType type;  // entrance archetype — drives interior layout + skin
    int cliff_level;           // 0 = flat, 1–5 = elevation tier at placement
    float difficulty;          // 0.0–1.0: straight average of dist_norm and elev_norm
    int gravestones_spawned;   // every graveyard kind: 0 until resource nodes are spawned
    int partner_idx;           // index into dungeon_entrances[] of connected partner, or -1
    // A cave system's mouths all carry the same anchor — the top-left of the
    // landform they were cut into — and the interior is seeded from it rather
    // than from each mouth's own position, which is what makes every mouth of
    // one mountain open the same cave. -1,-1 on everything else.
    //
    // The struct is built with positional aggregate initialisers in four
    // places in tilemap.cpp (phase 1's two fixed entrances, a cave mouth, and
    // place_entrance), so a field added here silently zero-inits at any site
    // not updated with it — and 0,0 is a legal tile. All four set every field.
    int cave_anchor_x, cave_anchor_y;
    // The biome the site read as when it was placed (a TileId: TILE_SNOW,
    // TILE_SAND, TILE_TREE for forest, TILE_GRASS for open ground, ...). The
    // ground under the stamp is gone once the entrance tile covers it, and the
    // exterior of some archetypes depends on where they stand — an oasis in
    // snow is not dressed like one in sand.
    int biome;
    // A large graveyard's or catacombs' gates, which of its walls are open
    // and have a road out (tilemap.cpp, yard_gate: 1 south, 2 west, 4 east,
    // 8 the south open with no road). 0 on everything else.
    int yard_gates;
} DungeonEntrance;

// The two dungeons of the starting island, the cave and the small graveyard.
// They are the first dungeons a player meets: never linked to any other
// (worldgen's pairing and dungeon_wiring_for() both refuse), every way out
// leading back to their own mouth, and holding the island's own enemies.
inline bool dungeon_is_starter(const DungeonEntrance* e) {
    return (e->x == DNG_FIXED_CAVE_X  && e->y == DNG_FIXED_CAVE_Y)
        || (e->x == DNG_FIXED_GRAVE_X && e->y == DNG_FIXED_GRAVE_Y);
}

typedef struct {
    int x, y;    // top-left tile coordinate where the town was stamped
    int index;   // which of the hand-crafted towns this is
} TownPlacement;

#define MAX_INTERIOR_DOORS 1024   // towns, villages, places, and every barn (about 330 a world, 2026-12-21)

typedef struct {
    int x, y;        // world tile of the door's left tile (bottom row of the building sprite)
    int w;           // door width in tiles
    int interior_id; // which interior layout this door opens into
} InteriorDoor;

typedef struct {
    int x, y;    // top-left tile coordinate where the village was laid
    int set;     // its building set (VillageSet, src/village_houses.inc): its ground's
    int biome;   // biome_of() at the footprint's centre before the stamp: TILE_GRASS
                 // (open flat ground, meadow included), TILE_TREE (forest),
                 // TILE_SAND, TILE_SNOW or TILE_WASTELAND -- the ground the
                 // placement pass chose it for.
    int gx, gy;  // its gate: the tile just outside the footprint where its street's
                 // run of road ends, the village's node on the road network
    int ground;  // the ground tile its footprint is made of, under its streets
} VillagePlacement;

typedef struct {
    int x, y;
    int type; // 0=ocean, 1=mountain, 2=lava, 3=dungeon (placed via dungeon diving)
} CastlePlacement;

// The placement pass aims for TARGET *ordinary* entrances and the array used to
// be exactly that many, so it ran to capacity with nothing spare. Cave systems
// are placed first and separately — a mountain spends up to four records on one
// site, a mouth in the face and one on each storey's top — and on a world with
// many small landforms that is a few hundred records before the ordinary rolls
// begin. The array carries both, so it needs room for both.
#define MAX_DUNGEON_ENTRANCES 2048
// Phase 1 stamps this many entrances at fixed tiles in every world (a cave and
// a small graveyard beside the start) before any procedural placement. Anything
// asking "did this world GROW a kind of dungeon" skips them.
#define DNG_FIXED_ENTRANCES 2

enum RouteKind { ROUTE_NONE = 0, ROUTE_TRAIL = 1, ROUTE_ROAD = 2 };
// Route diagnostics for tools/shot.cpp, populated only when ROUTE_OWNER_TRACE
// is set in the environment before the world is built; null otherwise. One
// entry per tile: which edge of its network painted it (1-based, 0 = none),
// and whether more than one edge did.
const uint16_t* tilemap_debug_route_owner();
const uint8_t*  tilemap_debug_route_multi();
const uint8_t*  tilemap_debug_old_stroke();   // PIECE_TRACE: tiles laid by the old stroke, and why

// A landmark: a small place out in the country with one cache to strike open
// (src/landmarks.inc, tilemap.cpp "Landmarks"; the user, 2026-10-13: "we need
// something so whereever the player goes its fun and something new"). (x, y)
// is the top left tile of its block, kind its row of LANDMARK_KINDS, and
// difficulty how far out it lies, 0..255 for the 0..1 a dungeon's is. Its
// index is its bit among the opened: the world regrows from its seed, so the
// same landmark has the same index every time.
#define MAX_LANDMARKS 1024
struct LandmarkPlacement { short x, y; unsigned char kind, difficulty; };

// Where the story's bosses stand on the overworld (include/story.h
// STORY_BOSSES, one row each in that order; src/story.cpp reads them). Laid
// at the end of phase 2 from the seed; x -1 for a boss with no site (the sea
// boss, the swarm). The tile is the boss's feet: its sprite stands on it.
#define BOSS_SITE_COUNT 9
struct BossSite { short x, y; };

typedef struct Tilemap {
    int tiles[MAP_HEIGHT][MAP_WIDTH];
    int overlay[MAP_HEIGHT][MAP_WIDTH]; // trees, rocks, gold ore — drawn on top of base tile
    uint8_t coll[MAP_HEIGHT][MAP_WIDTH];        // solid collision footprint from editor _coll layer
    uint8_t depth_layer[MAP_HEIGHT][MAP_WIDTH]; // Y-sorted tiles drawn after the player
    // A track worn over the ground rather than replacing it: ROUTE_NONE/TRAIL/ROAD.
    // Its own layer for the same reason a cliff face has one -- the ground it runs
    // over is still there and still has to draw, and a track that overwrote the
    // tile threw away the very thing it needed to know to pick its own colour.
    //
    // Bridges are NOT here. A deck replaces the surface -- you walk on the deck,
    // not on the lava -- so it stays a real tile, and three separate solidity
    // paths depend on it being one.
    uint8_t route[MAP_HEIGHT][MAP_WIDTH];
    float cliff_peak_x, cliff_peak_y; // debug: gradient peak for minimap dot
    int ocean_side;                   // 0=W 1=E 2=N 3=S; the edge across from it is the mountain edge
    int wrap_axis;                    // WrapAxis: WRAP_X for a N/S ocean, WRAP_Y for a W/E one
    DungeonEntrance dungeon_entrances[MAX_DUNGEON_ENTRANCES];
    int num_dungeon_entrances;

    // The country's landmarks (LandmarkPlacement below), filled during phase2.
    LandmarkPlacement landmarks[MAX_LANDMARKS];
    int num_landmarks;
    TownPlacement    towns[3];         // filled during phase2
    VillagePlacement villages[15];     // filled during phase2
    int num_villages;
    InteriorDoor doors[MAX_INTERIOR_DOORS]; // building doors, registered at stamp time
    int num_doors;
    PoiPlacement pois[POI_COUNT];           // the unique places (include/poi.h), filled during phase2
    BossSite boss_sites[BOSS_SITE_COUNT];   // the story's bosses' places (see BossSite)
    BossSite wharf_tip;                     // the coastal town's wharf: its most seaward deck tile, where the boat is boarded; x -1 without one
    int      lighthouse_door;               // the lighthouse's door (doors index), on the wharf outside the town's footprint; -1 without one
    CastlePlacement  castles[4];       // [0-2] placed in phase2; [3] placed via dungeon diving
} Tilemap;

// Structure-entrance art audit for tools/shot.cpp (SHOT_ENTART): how many
// entrances carry art, and in *whole how many still have every cell of it in
// the overlay at the end of generation -- something later in worldgen
// writing over a wall or the rows behind would show here as a shortfall.
int tilemap_debug_entrance_art(const Tilemap* map, int* whole);

// Forward declare to avoid circular include — resource_node.h includes no tilemap types.
struct ResourceNodeList;

void tilemap_build_starting_area(Tilemap* map, unsigned int seed);
// Phase 1: core map + detail within PHASE_RADIUS of center (call before game loop)
void tilemap_build_overworld_phase1(Tilemap* map, unsigned int seed);
// Phase 2: detail outside PHASE_RADIUS (run on a background thread)
void tilemap_build_overworld_phase2(Tilemap* map, unsigned int seed);

void tilemap_update(float dt); // advance hit-jitter timers
void tilemap_draw_base (const Tilemap* map, const Camera* cam, SDL_Renderer* renderer, float = 0);
void tilemap_draw_depth(const Tilemap* map, const Camera* cam, SDL_Renderer* renderer, float = 0);
// After the player: the pixels of structure entrances and yard walls that stand
// in front of them, over the box their sprite covers (world pixels); feet_y is
// where their feet meet the ground, the bottom of the feet box.
void tilemap_draw_over_player(const Tilemap* map, const Camera* cam, SDL_Renderer* renderer,
                              float x, float y, float w, float h, float feet_y);
// The world rects of the tree crowns tilemap_draw_depth lays over the box
// (x, y, w, h) that belong to trees behind feet at feet_y -- the ones a
// sprite there should show over; up to max of them, the count returned.
int tilemap_canopy_cells(const Tilemap* map, float x, float y, float w, float h, float feet_y,
                         SDL_Rect* out, int max);

// What a cell of overworld art means to the player, pixel by pixel
// (art/structures/gen_entrance_art.py writes one for every cell of a structure
// entrance, a yard wall and a gravestone): the ground it stands on, which the
// feet cannot cross, a bit a pixel; and for each pixel how many art pixels
// below it its ground line is -- the feet nearer the viewer than that line and
// the pixel is behind them, farther and in front; and the ground of its way
// in, where the feet must be to go in.
struct ArtCellDepth {
    uint16_t foot[16];
    uint8_t  drop[256];                         // 255: nothing drawn
    uint16_t way[16];
};
// Whether feet at world pixel (px, py), on a dungeon entrance's tile, are in its
// way in: on its drawn way, so a building is entered through its door, not
// from behind it; with none drawn, walked into its mouth or onto its hole
// (collision.h).
bool tilemap_way_in(const Tilemap* map, float px, float py);
// A house door's hitbox: the whole door across, DOOR_STEP world pixels up from
// its foot. The feet may walk onto it (it is not the house's solid ground), and
// the door is taken when the feet box touches it.
constexpr int DOOR_STEP = 12;
// The house door (an index into map->doors) whose hitbox the feet box, centred
// at world pixel (px, py), touches, or -1.
int tilemap_door_at(const Tilemap* map, float px, float py);
// How far across something struck at hit_at (world_ms) is
// drawn as it shakes, at this zoom; 0 once the shake has run out.
int tilemap_shake_px(Uint64 hit_at, float zoom);
// Shake a tile as if struck, without harming it (the woodcutter's swings).
// A tile's one number, y * MAP_WIDTH + x: what struck and destroyed tiles are
// kept by (persist.h).
inline uint32_t tilemap_tile_key(int x, int y) { return (uint32_t)y * MAP_WIDTH + (uint32_t)x; }
void tilemap_jitter_tile(int tx, int ty);
// The sheet cell's, or null for a cell that has none.
const ArtCellDepth* tilemap_art_depth(int sheet_id);
// Lays over the player the pixels of sheet cell sheet_id that stand in front of
// them: the cell drawn at screen (sx, sy), draw_size across, its top-left at
// world (wx, wy); the player's sprite box and feet_y as for
// tilemap_draw_over_player. Only the part of the cell the sprite covers.
void tilemap_draw_cell_over(SDL_Renderer* renderer, int sheet_id, int sx, int sy, int draw_size,
                            float wx, float wy, float x, float y, float w, float h, float feet_y, int src_id = -1);
// Debug overlay: thin lines around every TILE_SIZE grid cell in view, labeled
// with the tileset (col,row) the tile draws from -- see definition for the
// ground-cover-variant caveat.
void tilemap_draw_debug_grid(const Tilemap* map, const Camera* cam, SDL_Renderer* renderer);

// Pre-render all tile types into small textures so tilemap_draw uses one RenderCopy
// per tile instead of ~65 RenderFillRect calls. Call once after creating the renderer.
void tilemap_init_tile_cache(SDL_Renderer* renderer);
void tilemap_free_tile_cache(void);
// Returns the town/overworld tileset texture (16px-per-tile atlas). Valid after tilemap_init_tile_cache.
SDL_Texture* tilemap_get_town_tex(void);

// Hit a tree or rock tile near (px, py) within `range` pixels.
// Tall trees (two stacked TILE_TREE) share an HP pool and require more hits.
// Strike harvestable overlay tiles (trees, rocks, ore) within `range`. The
// weapon decides damage and whether every tile in range is struck or only the
// nearest. Destroys tiles on depletion, appends to *out, returns tiles struck.
int tilemap_try_hit(Tilemap* map, float px, float py, int range,
                    Weapon weapon, HarvestResult* out);

// Tile counterpart of resource_nodes_sweep: strike harvestable overlay tiles
// whose centre the blade crossed this frame.
int tilemap_sweep(Tilemap* map, float px, float py, float radius,
                  float start_ang, float rel0, float rel1,
                  Weapon weapon, HarvestResult* out);

// Tile counterpart of resource_nodes_thrust.
int tilemap_thrust(Tilemap* map, float px, float py, float angle,
                   float half_width, float from, float to,
                   Weapon weapon, HarvestResult* out);

// Strike the harvestable tile a point lands on, if any. Returns 1 if struck.
int tilemap_strike_point(Tilemap* map, float x, float y,
                         Weapon weapon, HarvestResult* out);

// Where the player has been, for their map: a flag per EXPLORE_CELL-tile
// square of the world, set for the squares round them as they walk.
enum { EXPLORE_CELL = 16,
       EXPLORE_W = (MAP_WIDTH  + EXPLORE_CELL - 1) / EXPLORE_CELL,
       EXPLORE_H = (MAP_HEIGHT + EXPLORE_CELL - 1) / EXPLORE_CELL };
void explore_mark(uint8_t explored[EXPLORE_H][EXPLORE_W], float player_x, float player_y);
// The player's map: always centred on them, only what is explored, drawn
// at px screen pixels a tile (its zoom: fewer shows more country).
// Which landmarks have had their cache opened, a bit each by index
// (MAX_LANDMARKS / 8 bytes). The map's own copy: the game saves it, hands it
// back before a saved world is grown -- an opened landmark is laid opened --
// and clears it for a new world.
uint8_t* tilemap_landmarks_opened(void);
// The landmark whose cache was struck open since this was last asked, or -1.
int tilemap_take_opened_landmark(void);

// A place marked on the player's map (the story's: story_marks): its tile,
// what it is, and its name for the list beside the map.
enum { MARK_TOWN, MARK_VILLAGE, MARK_LEAD };
struct MapMark { int tx, ty; uint8_t kind; const char* name; };
// marks: drawn on the spot inside the window, as an arrow on the frame toward
// one outside it. A settlement already walked to is drawn dim.
void minimap_draw_local(const Tilemap* map, SDL_Renderer* renderer,
                        int screen_w, int screen_h, float player_x, float player_y,
                        int px,
                        const uint8_t explored[EXPLORE_H][EXPLORE_W],
                        const MapMark* marks = nullptr, int num_marks = 0);
// The player's map at its widest: the whole world, 8 tiles a pixel, black
// where they have not been, with the marks and the player on it.
void minimap_draw_world(const Tilemap* map, SDL_Renderer* renderer,
                        int screen_w, int screen_h, float player_x, float player_y,
                        const uint8_t explored[EXPLORE_H][EXPLORE_W],
                        const MapMark* marks, int num_marks);
// A mark's colour (the key under the map uses the same).
SDL_Color minimap_mark_color(int kind);
// The whole world at once (test mode): every kind of thing laid on it, a layer each, the
// bits of `layers` saying which are shown (keys 1-8 in main.cpp). seed: the world's, which
// keys the cached ground picture.
enum { MAP_LAYER_TOWN, MAP_LAYER_CASTLE, MAP_LAYER_VILLAGE, MAP_LAYER_BOSS, MAP_LAYER_DUNGEON,
       MAP_LAYER_LANDMARK, MAP_LAYER_POI, MAP_LAYER_PROPS, MAP_LAYER_COUNT };
void minimap_draw(const Tilemap* map, SDL_Renderer* renderer,
                  int screen_w, int screen_h,
                  float player_x, float player_y,
                  unsigned seed, unsigned layers);

bool tilemap_is_walkable(const Tilemap* map, int tile_x, int tile_y);
// TileSolidFn-compatible wrapper: returns true if pixel (px,py) is on a non-walkable tile.
bool tilemap_pixel_solid(const void* map, float px, float py);
// Whether what stands on pixel (px, py)'s tile is something low enough to
// bounce over -- a prop, a rock, a tree, a vein, a node -- rather than the
// ground itself being shut (a cliff, water, a wall). A tumbleweed hops the
// one and glances off the other (src/tumbleweed.cpp).
bool tilemap_low_obstacle(const Tilemap* map, float px, float py);
// Whether pixel (px,py) is water -- sea, river, the ring round the start, a
// pond -- along the same smoothed waterline the collision and the drawing use.
// Not lava. What a raft floats on.
bool tilemap_pixel_water(const Tilemap* map, float px, float py);
// Whether pixel (px,py) is the void (TILE_LAVA, drawn as the wasteland's purple
// liquid) along the same field, a deck over it not. A raft floats on it too
// while the lava charm is held (overworld.cpp).
bool tilemap_pixel_void(const Tilemap* map, float px, float py);

// GRAVEYARD_SM entrances hide their entrance tile under gravestones.
// Call this from the main thread (not the gen thread) when the player gets close.
// Scatters 5–10 RESOURCE_GRAVESTONE nodes; one hides the entrance tile.
// seed should be derived from the world seed + entrance position.
// GRAVEYARD_SM: hidden entrance under one of 5–10 randomly scattered gravestones.
void tilemap_spawn_graveyard_nodes(Tilemap* map, ResourceNodeList* resources,
                                   int entrance_idx, unsigned int seed);

// The oilblooms: OILBLOOM_SITES per world, each at a point picked from the
// world seed. Spawned like the graveyards, when the player first comes within
// range of a site (the world is still generating elsewhere at start-up): the
// node goes on the nearest open meadow, or grass, within a few tiles of the
// point. Returns true once site `site` is dealt with -- placed, or found to
// have nowhere to stand -- so the caller can stop asking.
#define OILBLOOM_SITES 40   // FASTER takes 10 a weapon: enough to max several
bool tilemap_spawn_oilbloom(Tilemap* map, ResourceNodeList* resources, unsigned int seed,
                            int site, float px, float py);

// The two visible-yard scales, GRAVEYARD_LG and CATACOMBS: gravestones in rows
// inside the fence, filling half to three quarters of the slots the yard has
// room for — 18–28 for a large graveyard, proportionally more for a catacombs.
void tilemap_spawn_graveyard_lg_nodes(Tilemap* map, ResourceNodeList* resources,
                                      int entrance_idx, unsigned int seed);

// Convert a minimap screen click (mx, my) to world pixel coords.
// Returns true if the click was inside the minimap area.
bool minimap_click_to_world(int screen_w, int screen_h, int mx, int my,
                             float* out_world_x, float* out_world_y);

// Signal the background generation thread to abort early (call before join on shutdown).
// Whether phase 2 has finished: the whole world laid, roads and props too.
bool tilemap_world_done();
void tilemap_cancel_gen();
void tilemap_reset_gen_cancel();

// The wrap, as everything that looks past a tile reads it. The arrays are
// indexed by canonical coordinates, 0..MAP-1; a neighbour, an offset or a
// delta is brought back to canonical on the wrap axis and left alone on the
// other. Anything that used to ask "is this inside the array" of a neighbour
// asks in_world() instead: it wraps the wrap-axis coordinate in place and
// answers for the hard-border one. Deltas come back in (-half, half], so the
// nearest image of a thing is the one measured to, drawn at, and struck.
int   wrap_x(int x);
int   wrap_y(int y);
bool  in_world(int* x, int* y);
// Which village's footprint tile (x, y) lies in, or -1 (src/tilemap.cpp).
int   village_at(const Tilemap* map, int x, int y);
// A village's room pool (src/village_rooms.inc): its doors open rooms of that
// pool only, no room twice in a world. Plains and forest share the grass set's
// houses but not their rooms. VILLAGE_CAP: the most villages a world has of each.
enum VillagePool { VP_PLAINS, VP_MEADOW, VP_FOREST, VP_SAND, VP_SNOW, VP_WASTE, VP_COUNT };
extern const int VILLAGE_CAP[VP_COUNT];
int   village_pool(const VillagePlacement* v);
const char* village_pool_name(int pool);
// How many rooms the pool is to have (VILLAGE_CAP x its most doors) and how many it has.
int   village_pool_target(int pool);
int   village_pool_rooms(int pool);
int   wrap_dx(int dx);
int   wrap_dy(int dy);
float wrap_dpx(float dx);     // the same, in pixels
float wrap_dpy(float dy);
float wrap_px(float px);      // a pixel position back to canonical
float wrap_py(float py);

bool tilemap_face_at(int x, int y);
// Behind an island: the player on the low ground, past its back outline, hidden
// by it, as far as the real back edge (src/tilemap.cpp, BackRun). One player, so
// one state. try_enter takes the feet box's sides and bottom, pressing south;
// update clears it once the feet are out; safe_y is how far to move the feet
// (negative, up the screen) to stand clear of the outline, for a save.
bool  tilemap_behind_active(void);
void  tilemap_behind_clear(void);
bool  tilemap_behind_try_enter(const Tilemap* map, float x1, float x2, float y2);
void  tilemap_behind_update(float x1, float x2, float y2);
bool  tilemap_behind_solid(const Tilemap* map, float px, float py);
float tilemap_behind_safe_y(float x1, float x2, float y2);
void  tilemap_draw_behind_cover(const Tilemap* map, const Camera* cam, SDL_Renderer* renderer,
                                float x, float y, float w, float h);
// Walks every outline in the built world; for tools/cliff_leak_check.cpp. An
// escape is a way behind an island that comes out on top of a plateau.
struct BehindAudit { int runs, usable, escapes; long long positions; int first_x, first_y; };
void  tilemap_behind_audit(const Tilemap* map, BehindAudit* out);
// The plateau level a tile stands at, 0 for the flat. For the tools' ground
// dumps, which otherwise cannot tell a plateau top from the field below.
int  tilemap_cliff_elev_at(int x, int y);
// The biome a tile reads as (TILE_SNOW, TILE_WASTELAND, TILE_SAND, TILE_TREE for
// forest, TILE_GRASS for open ground), as worldgen's own biome_of answers.
int  tilemap_biome_at(const Tilemap* map, int x, int y);
// Rendered ground under streets and entrances, or -1 for no ground.
int tilemap_ground_at(const Tilemap* map, int x, int y);
// Whether the cave entrance on this tile is a ladder down a hole (flat ground,
// a storey's top) rather than a mouth walked into at a wall's foot.
bool tilemap_cave_hole_at(const Tilemap* map, int x, int y);
// Whether the plateau on this tile is sealed: no way up on foot, so a cave
// may be cut for it (the top bit of the face mask, set by the stamp).
bool tilemap_cliff_sealed_at(int x, int y);
// The cave pass counted: mountains walked, sealed ones, caves cut, and the
// raised tiles of the sealed ones and of the cave ones (for their mean size).
void tilemap_debug_cave_tally(int* seen, int* sealed, int* placed,
                              long* sealed_tiles, long* placed_tiles);
// What the cliff draws on a tile, as one character, for tools that check the
// drawing tile by tile (SHOT_BANK in tools/shot.cpp): 'R' rock, 'L' the
// line, '.' nothing.
char tilemap_cliff_draw_at(int x, int y);
// Always -2: the islands are stamped whole and have no facing. Kept for the
// tools that print it.
float tilemap_cliff_facing_at(int x, int y);

// Why the coastal town's shore search kept or threw away each window it looked
// at. Every window the search considers lands in exactly one of these counts,
// so `windows` equals the sum of the rest -- which is what makes an empty
// `kept` readable: whatever number is large is the reason there was no coast to
// build on. Filled by the town pass and handed to gen_trace_shore() under
// GEN_TRACE (tools/coastprobe.cpp); the shipping build neither counts nor
// reports, and there is no second copy of the search to drift from this one.
// The most of the coastal town's boardwalk floor that may lie on dry ground:
// the walk coming ashore at its landing. Measured over 300 worlds, a landing
// is 0 to 6 cells and a shed's bay on a headland is 11 or more.
#define TOWN1_WHARF_DRY_MAX 6

struct ShoreTally {
    int windows;      // windows examined -- one per line the coast is long
    int no_coast;     // the coast swings too far in the window for the town's whole edge to stand over it
    int bounds;       // the shifted footprint would leave the map
    int near_town0;   // too close to the starting town
    int headland;     // more than TOWN1_WHARF_DRY_MAX of the wharf's floor would lie on dry ground
    int unclean;      // something the town would have to level under the footprint
    int kept;         // clean survivors -- what the town is drawn from when there are any
    int coastal;      // windows genuinely on the coast, clean or not
    // Set when every coastal window had something wrong with it and the town
    // was placed on the least bad one anyway. -1 when that did not happen.
    // A town is always coastal; these say what it cost to keep it there.
    int relaxed_cost;   // bad tiles under the chosen footprint, or -1
};

// Nearby closed chest: optionally open it, returning whether OPEN is available.
bool tilemap_interact_chest(Tilemap* map, float x, float y, bool open);

#endif
