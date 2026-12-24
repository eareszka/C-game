#include "fc_palette.h"
#include "tilemap.h"
#include "dungeon_kinds.h"
#include "dungeon.h"         // material_min_difficulty, for the guarantee pass
#include "core.h"
#include "collision.h"    // the walked-into rule, for the ways in
#include <unordered_set>
#include <SDL2/SDL_image.h>
#include "resource_node.h"
#include "towns.h"
#include "castles.h"
#include "persist.h"      // what the player has destroyed stays destroyed
#include "crafting.h"     // Item: what a prop drops
#include <stdint.h>
#include <climits>
#include <math.h>
#include <string.h>
#include <algorithm>
#include <queue>
#include <functional>
#include <string>
#include <unordered_map>
#include <vector>
#include <array>
#include <atomic>
#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #define NOMINMAX
  #include <windows.h>
#else
  #include <pthread.h>
#endif

static std::atomic<bool> s_gen_cancel{false};
// Diagnostics for the wasteland trail router; a probe reads these.
int s_trail_edges = 0, s_trail_unroutable = 0, s_trail_tooshort = 0;
// Bridges laid in the world, and those of them given the short run-up.
int s_bridges_laid = 0, s_bridges_short = 0;
// Reset at every route_network call, so after generation these describe the
// last network routed -- the roads. How many places were asked for, and how
// many of them had ground close enough to start a route from.
int s_route_nodes = 0, s_route_anchors = 0, s_route_lone = 0;
// Phase 2 has run to its end: the roads and the props are all down.
static std::atomic<bool> s_world_done{false};
bool tilemap_world_done()       { return s_world_done; }
void tilemap_cancel_gen()       { s_gen_cancel = true; }
void tilemap_reset_gen_cancel() { s_gen_cancel = false; }

// ---------------------------------------------------------------------------
// Embedded 8x8 bitmap glyphs — one byte per row, MSB = leftmost pixel
// With TILE_SIZE=32, each bit renders as a 4x4 block.
// ---------------------------------------------------------------------------
static const uint8_t glyph_grass[8]  = {0x00,0x00,0x00,0x00,0x18,0x18,0x00,0x00}; // '.'
static const uint8_t glyph_path[8]   = {0x00,0x00,0x00,0x18,0x18,0x08,0x10,0x00}; // ','
static const uint8_t glyph_tree[8]        = {0xFE,0xFE,0x18,0x18,0x18,0x18,0x18,0x18}; // 'T'
static const uint8_t glyph_dead_tree[8]   = {0x66,0x3C,0x18,0x18,0x18,0x18,0x18,0x00}; // bare branches
// Tall tree (two stacked tree tiles): top = canopy, bottom = trunk
static const uint8_t glyph_water[8]  = {0x62,0x94,0x08,0x62,0x94,0x08,0x62,0x94}; // '~'
static const uint8_t glyph_bridge[8] = {0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0x00}; // planks
static const uint8_t glyph_cliff[8]      = {0x24,0x7E,0x24,0x24,0x7E,0x24,0x00,0x00}; // '#'
static const uint8_t glyph_rock[8]       = {0x3C,0x42,0x81,0x81,0x81,0x42,0x3C,0x00}; // 'o'
static const uint8_t glyph_cliff_edge[8] = {0xFF,0x00,0xFF,0x00,0xFF,0x00,0xFF,0xFF}; // horizontal strata
static const uint8_t glyph_sand[8]       = {0x00,0x08,0x00,0x40,0x00,0x10,0x00,0x02}; // sparse dots
static const uint8_t glyph_snow[8]       = {0x10,0x54,0x38,0xFE,0x38,0x54,0x10,0x00}; // snowflake
static const uint8_t glyph_wasteland[8]  = {0x00,0x24,0x00,0x92,0x00,0x48,0x00,0x00}; // sparse cracks
static const uint8_t glyph_lava[8]       = {0x10,0x38,0x7C,0xFE,0x7C,0x38,0x10,0x00}; // flame diamond
static const uint8_t glyph_meadow[8]     = {0x00,0x28,0x10,0x28,0x00,0x10,0x00,0x00}; // scattered flowers
static const uint8_t glyph_pond[8]       = {0x62,0x94,0x08,0x62,0x94,0x08,0x62,0x94}; // wavy water
static const uint8_t glyph_gold_ore[8]  = {0x08,0x1C,0x3E,0x7F,0x3E,0x1C,0x08,0x00}; // diamond gem
// Cliff face — side and corner glyphs share the same brown palette as cliff_edge.
// Side: vertical stripes (transposed strata), solid bottom row.
// SW corner: left half = vertical stripes, right half = horizontal stripes.
// SE corner: right half = vertical stripes, left half = horizontal stripes.
// NW inner corner (concave): upper-right = back face (horiz stripes), lower-left = side face (vert stripes).
// NE inner corner (concave): upper-left = back face (horiz stripes), lower-right = side face (vert stripes).
static const uint8_t glyph_cliff_side[8]      = {0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xAA,0xFF};
static const uint8_t glyph_cliff_corner_sw[8] = {0xAF,0xA0,0xAF,0xA0,0xAF,0xA0,0xAF,0xFF};
static const uint8_t glyph_cliff_corner_se[8] = {0xFA,0x0A,0xFA,0x0A,0xFA,0x0A,0xFA,0xFF};
static const uint8_t glyph_cliff_corner_nw[8] = {0x00,0x0F,0x00,0x0F,0xAF,0xA0,0xAF,0xFF};
static const uint8_t glyph_cliff_corner_ne[8] = {0x00,0xF0,0x00,0xF0,0xFA,0x0A,0xFA,0xFF};
// Dungeon entrance: solid black rectangle (bg=black, glyph all-off so only bg shows)
static const uint8_t glyph_dungeon[8]         = {0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00};
// Blueprint placeholder: bright magenta checkerboard — unmissable while designing
static const uint8_t glyph_blueprint[8]       = {0xAA,0x55,0xAA,0x55,0xAA,0x55,0xAA,0x55};
// Dungeon entrance archetypes
static const uint8_t glyph_dungeon_cave[8]    = {0x3C,0x7E,0xFF,0xFF,0xFF,0xFF,0x00,0x00}; // rocky arch, open below
static const uint8_t glyph_dungeon_ruins[8]   = {0xDB,0xFF,0xDB,0x00,0xDB,0xFF,0xDB,0x00}; // broken pillars
static const uint8_t glyph_dungeon_grave[8]   = {0x18,0x18,0xFF,0xFF,0x18,0x18,0x00,0x3C}; // cross + mound
static const uint8_t glyph_dungeon_oasis[8]   = {0x3C,0x42,0x99,0xBD,0xBD,0x99,0x42,0x3C}; // ring w/ interior
static const uint8_t glyph_dungeon_pyramid[8] = {0x18,0x18,0x3C,0x3C,0x7E,0xFF,0xFF,0x00}; // layered triangle
static const uint8_t glyph_dungeon_henge[8]   = {0x42,0xA5,0x81,0x00,0x00,0x81,0xA5,0x42}; // stones in ring
static const uint8_t glyph_dungeon_tree[8]    = {0x18,0x3C,0x7E,0xFF,0xFF,0x7E,0x3C,0x18}; // wide canopy+trunk
static const uint8_t glyph_dungeon_tree_trunk[8] = {0x7E,0x81,0x81,0x81,0x81,0x81,0x7E,0x00}; // tree trunk silhouette

struct TileStyle {
    uint8_t bg_r, bg_g, bg_b;
    uint8_t fg_r, fg_g, fg_b;
    const uint8_t* glyph;
};

static const TileStyle tile_styles[] = 
{
    { 34,  85,  34,  100, 200, 100, glyph_grass  }, // TILE_GRASS
    {120, 100,  60,  180, 155,  90, glyph_path   }, // TILE_PATH
    {  0,  40,   0,    0, 140,   0, glyph_tree   }, // TILE_TREE
    { 30,  90, 200,   80, 160, 255, glyph_water  }, // TILE_WATER  (blue ocean)
    { 50,  50,  50,  160, 160, 160, glyph_cliff  }, // TILE_CLIFF   elev 1
    { 75,  65,  55,  155, 135, 115, glyph_rock   }, // TILE_ROCK
    { 30,  90, 200,   80, 160, 255, glyph_water  }, // TILE_RIVER  (blue, same as ocean)
    { 30,  90, 200,   80, 160, 255, glyph_water  }, // TILE_HUB    (blue, same as ocean)
    { 75,  72,  68,  180, 178, 174, glyph_cliff  }, // TILE_CLIFF_2 elev 2
    {100,  95,  88,  195, 192, 186, glyph_cliff  }, // TILE_CLIFF_3 elev 3
    {125, 118, 108,  210, 206, 198, glyph_cliff  }, // TILE_CLIFF_4 elev 4
    {155, 145, 132,  225, 220, 212, glyph_cliff      }, // TILE_CLIFF_5   elev 5
    {100,  65,  25,  140,  90,  40, glyph_cliff_edge }, // TILE_CLIFF_EDGE_1
    { 90,  58,  22,  130,  82,  36, glyph_cliff_edge }, // TILE_CLIFF_EDGE_2
    { 80,  52,  20,  120,  74,  32, glyph_cliff_edge }, // TILE_CLIFF_EDGE_3
    { 70,  46,  18,  110,  66,  28, glyph_cliff_edge }, // TILE_CLIFF_EDGE_4
    { 60,  40,  16,  100,  58,  24, glyph_cliff_edge }, // TILE_CLIFF_EDGE_5
    {195, 165,  90,  215, 190, 120, glyph_sand      }, // TILE_SAND
    {220, 235, 255,  180, 210, 240, glyph_snow      }, // TILE_SNOW
    { 62,  28,  14,   88,  53,  24, glyph_wasteland }, // TILE_WASTELAND (the red-brown fill 3e1c0e, block 583518)
    { 44,  12,  71,   59,  42,  88, glyph_lava      }, // TILE_LAVA (the void 2c0c47, its marks 3b2a58)
    { 80, 160,  40,  255, 220,  50, glyph_meadow    }, // TILE_MEADOW
    { 30,  90, 200,   80, 160, 255, glyph_pond      }, // TILE_POND
    { 60,  55,  50,  255, 210,  40, glyph_gold_ore  }, // TILE_GOLD_ORE
    // Snow cliff variants — icy blue-grey rock, lighter at higher elevations
    {130, 160, 195,  190, 215, 240, glyph_cliff }, // TILE_CLIFF_SNOW_1  (24)
    {122, 152, 188,  182, 208, 235, glyph_cliff }, // TILE_CLIFF_SNOW_2  (25)
    {114, 144, 180,  174, 200, 228, glyph_cliff }, // TILE_CLIFF_SNOW_3  (26)
    {106, 136, 173,  166, 192, 221, glyph_cliff }, // TILE_CLIFF_SNOW_4  (27)
    { 98, 128, 165,  158, 184, 214, glyph_cliff }, // TILE_CLIFF_SNOW_5  (28)
    // Wasteland cliff variants — charred dark rock, slightly redder at higher elevations
    { 52,  38,  28,   80,  60,  44, glyph_cliff }, // TILE_CLIFF_WASTE_1 (29)
    { 60,  44,  32,   90,  68,  50, glyph_cliff }, // TILE_CLIFF_WASTE_2 (30)
    { 68,  50,  36,  100,  76,  56, glyph_cliff }, // TILE_CLIFF_WASTE_3 (31)
    { 76,  56,  40,  110,  84,  62, glyph_cliff }, // TILE_CLIFF_WASTE_4 (32)
    { 85,  62,  44,  120,  92,  68, glyph_cliff }, // TILE_CLIFF_WASTE_5 (33)
    // Side face — vertical strata, same brown gradient as the south-face edge tiles
    {100,  65,  25,  140,  90,  40, glyph_cliff_side }, // TILE_CLIFF_SIDE_1 (34)
    { 90,  58,  22,  130,  82,  36, glyph_cliff_side }, // TILE_CLIFF_SIDE_2 (35)
    { 80,  52,  20,  120,  74,  32, glyph_cliff_side }, // TILE_CLIFF_SIDE_3 (36)
    { 70,  46,  18,  110,  66,  28, glyph_cliff_side }, // TILE_CLIFF_SIDE_4 (37)
    { 60,  40,  16,  100,  58,  24, glyph_cliff_side }, // TILE_CLIFF_SIDE_5 (38)
    // SW outer corner
    {100,  65,  25,  140,  90,  40, glyph_cliff_corner_sw }, // TILE_CLIFF_CORNER_SW_1 (39)
    { 90,  58,  22,  130,  82,  36, glyph_cliff_corner_sw }, // TILE_CLIFF_CORNER_SW_2 (40)
    { 80,  52,  20,  120,  74,  32, glyph_cliff_corner_sw }, // TILE_CLIFF_CORNER_SW_3 (41)
    { 70,  46,  18,  110,  66,  28, glyph_cliff_corner_sw }, // TILE_CLIFF_CORNER_SW_4 (42)
    { 60,  40,  16,  100,  58,  24, glyph_cliff_corner_sw }, // TILE_CLIFF_CORNER_SW_5 (43)
    // SE outer corner
    {100,  65,  25,  140,  90,  40, glyph_cliff_corner_se }, // TILE_CLIFF_CORNER_SE_1 (44)
    { 90,  58,  22,  130,  82,  36, glyph_cliff_corner_se }, // TILE_CLIFF_CORNER_SE_2 (45)
    { 80,  52,  20,  120,  74,  32, glyph_cliff_corner_se }, // TILE_CLIFF_CORNER_SE_3 (46)
    { 70,  46,  18,  110,  66,  28, glyph_cliff_corner_se }, // TILE_CLIFF_CORNER_SE_4 (47)
    { 60,  40,  16,  100,  58,  24, glyph_cliff_corner_se }, // TILE_CLIFF_CORNER_SE_5 (48)
    // NW inner corner
    {100,  65,  25,  140,  90,  40, glyph_cliff_corner_nw }, // TILE_CLIFF_CORNER_NW_1 (49)
    { 90,  58,  22,  130,  82,  36, glyph_cliff_corner_nw }, // TILE_CLIFF_CORNER_NW_2 (50)
    { 80,  52,  20,  120,  74,  32, glyph_cliff_corner_nw }, // TILE_CLIFF_CORNER_NW_3 (51)
    { 70,  46,  18,  110,  66,  28, glyph_cliff_corner_nw }, // TILE_CLIFF_CORNER_NW_4 (52)
    { 60,  40,  16,  100,  58,  24, glyph_cliff_corner_nw }, // TILE_CLIFF_CORNER_NW_5 (53)
    // NE inner corner
    {100,  65,  25,  140,  90,  40, glyph_cliff_corner_ne }, // TILE_CLIFF_CORNER_NE_1 (54)
    { 90,  58,  22,  130,  82,  36, glyph_cliff_corner_ne }, // TILE_CLIFF_CORNER_NE_2 (55)
    { 80,  52,  20,  120,  74,  32, glyph_cliff_corner_ne }, // TILE_CLIFF_CORNER_NE_3 (56)
    { 70,  46,  18,  110,  66,  28, glyph_cliff_corner_ne }, // TILE_CLIFF_CORNER_NE_4 (57)
    { 60,  40,  16,  100,  58,  24, glyph_cliff_corner_ne }, // TILE_CLIFF_CORNER_NE_5 (58)
    // Dungeon entrance — solid black
    {  0,   0,   0,   0,   0,   0, glyph_dungeon          }, // TILE_DUNGEON           (59)
    // Blueprint placeholder — magenta checkerboard (towns)
    { 80,   0,  80, 255,   0, 255, glyph_blueprint        }, // TILE_BLUEPRINT         (60)
    // Village placeholder — orange/black checkerboard
    {  0,   0,   0, 255, 140,   0, glyph_blueprint        }, // TILE_VILLAGE_PLACEHOLDER (61)
    // Castle placeholder — black/white checkerboard
    {  0,   0,   0, 255, 255, 255, glyph_blueprint        }, // TILE_CASTLE_PLACEHOLDER  (62)
    // Dungeon entrance archetypes — all render as solid black squares (same as
    // TILE_DUNGEON) so they stand out clearly on the minimap.
    {  0,   0,   0,    0,   0,   0, glyph_dungeon }, // TILE_DUNGEON_CAVE         (63)
    {  0,   0,   0,    0,   0,   0, glyph_dungeon }, // TILE_DUNGEON_RUINS        (64)
    {  0,   0,   0,    0,   0,   0, glyph_dungeon }, // TILE_DUNGEON_GRAVEYARD_SM (65)
    {  0,   0,   0,    0,   0,   0, glyph_dungeon }, // TILE_DUNGEON_GRAVEYARD_LG (66)
    {  0,   0,   0,    0,   0,   0, glyph_dungeon }, // TILE_DUNGEON_OASIS        (67)
    {  0,   0,   0,    0,   0,   0, glyph_dungeon }, // TILE_DUNGEON_PYRAMID      (68)
    {  0,   0,   0,    0,   0,   0, glyph_dungeon }, // TILE_DUNGEON_STONEHENGE   (69)
    { 40,  20,   5, 200, 120,  50, glyph_dungeon_tree_trunk }, // TILE_DUNGEON_LARGE_TREE   (70)
    { 40,  30,  20, 100,  80,  55, glyph_dead_tree         }, // TILE_DEAD_TREE             (71)
    { 62,  28,  14, 100,  60,  35, glyph_path              }, // TILE_WASTE_TRAIL           (72)
    { 84,  52,  26, 140,  96,  52, glyph_bridge            }, // TILE_WASTE_BRIDGE          (73)
    // East faces and north back-faces, same brown gradient as the west faces
    // they were split out of.
    {100,  65,  25,  140,  90,  40, glyph_cliff_side }, // TILE_CLIFF_SIDE_E_1 (74)
    { 90,  58,  22,  130,  82,  36, glyph_cliff_side }, // TILE_CLIFF_SIDE_E_2 (75)
    { 80,  52,  20,  120,  74,  32, glyph_cliff_side }, // TILE_CLIFF_SIDE_E_3 (76)
    { 70,  46,  18,  110,  66,  28, glyph_cliff_side }, // TILE_CLIFF_SIDE_E_4 (77)
    { 60,  40,  16,  100,  58,  24, glyph_cliff_side }, // TILE_CLIFF_SIDE_E_5 (78)
    {100,  65,  25,  140,  90,  40, glyph_cliff_side }, // TILE_CLIFF_BACK_1   (79)
    { 90,  58,  22,  130,  82,  36, glyph_cliff_side }, // TILE_CLIFF_BACK_2   (80)
    { 80,  52,  20,  120,  74,  32, glyph_cliff_side }, // TILE_CLIFF_BACK_3   (81)
    { 92,  74,  44,  150, 124,  80, glyph_path       }, // TILE_ROAD           (82)
    { 78,  62,  40,  128, 104,  70, glyph_path       }, // TILE_ROAD_BRIDGE    (83)
};

static const int NUM_TILE_STYLES = (int)(sizeof(tile_styles) / sizeof(tile_styles[0]));

// Twenty tiles of clearance around every river and sea tile, computed once
// after rivers are placed and shared between phase1 and phase2. The cliff pass
// reads it to keep cliffs off the water; the stream, pond, lava and trail
// passes read it to keep their features off the water too. It says NOTHING
// about cliffs. It was called cliff_blocked for years, and two passes took the
// name at its word and used it as the cliff mask -- which is how lava pools and
// trails came to be laid under the cliff faces. The question "is a wall drawn
// over this tile" is tilemap_face_at().
static bool  water_keepout[MAP_HEIGHT][MAP_WIDTH];
// Within CLIFF_NEAR tiles of any cliff: a plateau top or a drawn face. Built
// once the cliffs are placed (build_cliff_near), read by the stream brush so a
// lava pool or a pond keeps a strip of open ground between itself and the
// rock. Lava laid hard against a plateau's rim reads, from above, as lava on
// the plateau -- the rim art is the edge seen from above, and a pool touching
// it looks like it spills over it.
static uint8_t s_cliff_near[MAP_HEIGHT][MAP_WIDTH];
static const int CLIFF_NEAR = 2;
// Snow dilated by the biome fixup's reach: whether a row has snow within
// SNOW_BUFFER columns, before the second axis is folded in. Map-sized and it
// does not outlive the pass that fills it, but generation runs once and off the
// main thread, so it lives here rather than on a stack that has to carry it —
// the same reason as the cliff grids above.
static unsigned char s_biome_near[MAP_HEIGHT][MAP_WIDTH];
static float s_cliff_dir_x, s_cliff_dir_y, s_cliff_dir_len;
static float s_cliff_ref_x, s_cliff_ref_y;

// Hit / jitter state — defined here so tilemap_draw can access them
// Value is the SDL performance-counter timestamp when the jitter started.
// Using absolute start time (not a countdown) makes shake immune to dt spikes.
static const float JITTER_DUR = 0.22f; // seconds
static std::unordered_map<uint32_t, Uint64> s_tile_jitter;   // when struck, world_ms()
static inline uint32_t tile_key(int x, int y) { return tilemap_tile_key(x, y); }

// Pre-rendered tile texture cache — eliminates thousands of per-frame draw calls.
// Each entry is a TILE_SIZE×TILE_SIZE texture with the tile's bg+glyph baked in.
// Index matches TileId enum. Filled by tilemap_init_tile_cache().
static const int TILE_CACHE_SIZE = 84; // TILE_ROAD_BRIDGE + 1
// Every id below TILE_TOWN0_BASE draws from tile_styles and gets a cached
// texture, so the three have to agree. They are three separate edits when a
// tile is added and it is the second one that gets forgotten, which shows up
// as a tile drawn from whatever is off the end of the table.
static_assert(NUM_TILE_STYLES == TILE_CACHE_SIZE,
              "tile_styles needs one entry per tile id below TILE_TOWN0_BASE");
static_assert(TILE_CACHE_SIZE == TILE_TOWN0_BASE,
              "TILE_CACHE_SIZE must cover exactly the non-sheet tile ids");
static SDL_Texture* s_tile_tex[TILE_CACHE_SIZE] = {};
static SDL_Texture* s_town0_tex          = nullptr;
// The cave art darkened by dither for what lies outside the player's view.
// Biome edge fringes — see "Biome edge" below. Indexed by an eight-bit map of
// which surrounding tiles hold the other biome, so the mask depends on the
// whole neighbourhood rather than on one side at a time. That is what lets a
// corner round off instead of meeting at a right angle.
static const int EDGE_VARIANTS = 2;
static SDL_Texture* s_edge_tex[256][EDGE_VARIANTS] = {};
// Water is drawn differently: a crisp outline and a solid band of shallows on
// the land side of it. Its surface texture comes from the sheet cell itself.
// Variant-indexed like the fringe: the waterline carries a per-pixel jitter, so
// without a per-tile choice of pattern that jitter would repeat every tile.
static SDL_Texture* s_fill_tex[256][EDGE_VARIANTS]      = {};  // the body, hard-edged
static SDL_Texture* s_shore_out_tex[256][EDGE_VARIANTS] = {};  // shallows outside it
static SDL_Texture* s_shore_in_tex[256][EDGE_VARIANTS]  = {};  // shallows inside it
// A track's masks (draw_track): [0 on other ground, 1 on the stroke][0 the
// band, 1 the paving][which of the eight neighbours: the stroke's, seen from
// other ground; from the stroke, those that are not]. As bools as well, for
// cutting one by a ground's fringe (track_cut_tex), and those cuts, kept as
// they are first asked for.
static SDL_Texture* s_track_tex[2][2][256] = {};
static bool s_track_on[2][2][256][256];
// And the track drawn slanted, the run-up to a bridge lying back: [its left
// sliver, its middle, its right part][the band, the paving].
static SDL_Texture* s_slant_tex[3][2] = {};
static bool s_slant_on[3][2][256];
static std::unordered_map<uint32_t, SDL_Texture*> s_track_cut;
// A town's street cells (the sheet's cols 0-14, rows 6-10) as masks of their
// two tones, so a street is drawn as the track is: in the trail tones of the
// town's ground, and cut by the fringe where the country's ground reaches in.
static const int STREET_COLS = 15, STREET_ROW0 = 6, STREET_ROWS = 5, STREET_CELLS = STREET_COLS * STREET_ROWS;
static SDL_Texture* s_street_tex[STREET_CELLS][2] = {};   // edge, paving
static bool s_street_on[STREET_CELLS][2][256];
static void build_track_textures(SDL_Renderer* renderer, SDL_Surface* sheet);

// ---------------------------------------------------------------------------

// Inside the array. Only for the passes that walk the whole map, or that mean
// the array's edge and not the world's; anything asking after a neighbour or
// an offset goes through in_world() below, which knows two of the edges join.
static bool in_bounds(int x, int y) {
    return x >= 0 && x < MAP_WIDTH && y >= 0 && y < MAP_HEIGHT;
}

// Which axis joins, as phase 1 chose it. A file static beside the map's own
// field because the drawing and collision helpers are static and take no map,
// and the tools that link this file build one world at a time.
static int s_wrap_axis = WRAP_X;

int wrap_x(int x) {
    if (s_wrap_axis != WRAP_X) return x;
    x %= MAP_WIDTH;
    return x < 0 ? x + MAP_WIDTH : x;
}
int wrap_y(int y) {
    if (s_wrap_axis != WRAP_Y) return y;
    y %= MAP_HEIGHT;
    return y < 0 ? y + MAP_HEIGHT : y;
}
bool in_world(int* x, int* y) {
    if (s_wrap_axis == WRAP_X) {
        *x = wrap_x(*x);
        return *y >= 0 && *y < MAP_HEIGHT;
    }
    *y = wrap_y(*y);
    return *x >= 0 && *x < MAP_WIDTH;
}
int wrap_dx(int dx) {
    if (s_wrap_axis != WRAP_X) return dx;
    dx %= MAP_WIDTH;
    if (dx >  MAP_WIDTH / 2) dx -= MAP_WIDTH;
    if (dx <= -MAP_WIDTH / 2) dx += MAP_WIDTH;
    return dx;
}
int wrap_dy(int dy) {
    if (s_wrap_axis != WRAP_Y) return dy;
    dy %= MAP_HEIGHT;
    if (dy >  MAP_HEIGHT / 2) dy -= MAP_HEIGHT;
    if (dy <= -MAP_HEIGHT / 2) dy += MAP_HEIGHT;
    return dy;
}
float wrap_dpx(float dx) {
    if (s_wrap_axis != WRAP_X) return dx;
    const float W = (float)MAP_WIDTH * TILE_SIZE;
    dx = fmodf(dx, W);
    if (dx >  W * 0.5f) dx -= W;
    if (dx <= -W * 0.5f) dx += W;
    return dx;
}
float wrap_dpy(float dy) {
    if (s_wrap_axis != WRAP_Y) return dy;
    const float H = (float)MAP_HEIGHT * TILE_SIZE;
    dy = fmodf(dy, H);
    if (dy >  H * 0.5f) dy -= H;
    if (dy <= -H * 0.5f) dy += H;
    return dy;
}
float wrap_px(float px) {
    if (s_wrap_axis != WRAP_X) return px;
    const float W = (float)MAP_WIDTH * TILE_SIZE;
    px = fmodf(px, W);
    return px < 0.0f ? px + W : px;
}
float wrap_py(float py) {
    if (s_wrap_axis != WRAP_Y) return py;
    const float H = (float)MAP_HEIGHT * TILE_SIZE;
    py = fmodf(py, H);
    return py < 0.0f ? py + H : py;
}
static inline bool wrapx() { return s_wrap_axis == WRAP_X; }
static inline bool wrapy() { return s_wrap_axis == WRAP_Y; }

// A margin kept off the edges of the map along one axis: as given on the
// hard-border axis, none on the joined one, where the edge is only the seam and
// anything may stand beside it. A footprint still may not straddle the seam --
// the arrays are canonical, and every stamp writes its rectangle straight in --
// so these margins are the whole of the rule on both axes: a footprint starting
// at or after the low margin and ending at or before the high one.
static inline int margin_x(int m) { return wrapx() ? 0 : m; }
static inline int margin_y(int m) { return wrapy() ? 0 : m; }
// A random start for a footprint `w` long on an axis `size` long, keeping
// `m` off both ends where that axis has ends.
static inline int roll_span(unsigned int r, int size, int w, int m) {
    return m + (int)(r % (unsigned)(size - w - 2 * m + 1));
}

// One step of a marcher along an axis. On the joined axis it goes through
// the seam; on the other it reports having left the world. The secondary
// axis of a marcher is held off the border row on the hard axis, as it
// always was, and simply wraps on the joined one.
static bool march_primary(int* v, int size, bool wraps) {
    if (!wraps) return *v >= 0 && *v < size;
    *v %= size;
    if (*v < 0) *v += size;
    return true;
}
static void march_secondary(int* v, int size, bool wraps) {
    if (wraps) { *v %= size; if (*v < 0) *v += size; return; }
    if (*v < 1)        *v = 1;
    if (*v >= size - 1) *v = size - 2;
}

// Generation tracing. Worldgen runs two dozen passes over the whole map, so
// when a shape in the finished world looks wrong there is no reading your way
// back to which pass made it. Defining GEN_TRACE lets a probe snapshot the grid
// at every stage boundary and diff consecutive pairs; without it this compiles
// to nothing and the shipping build is unchanged.
#ifdef GEN_TRACE
void gen_trace_stage(const Tilemap* map, const char* stage);
#define GEN_STAGE(map, name) gen_trace_stage((map), (name))
// The same arrangement for the coastal town's shore search: it reports what it
// rejected and why, so a probe can tell a world with no usable coast from a
// filter throwing away a coast that was there. See ShoreTally in tilemap.h.
void gen_trace_shore(const ShoreTally* tally);
#define GEN_SHORE(tally) gen_trace_shore(&(tally))
#else
#define GEN_STAGE(map, name) ((void)0)
#define GEN_SHORE(tally)     ((void)0)
#endif

// Ground an overlay must not stand in or overhang. Kept as a plain tile test
// rather than going through the biome table because worldgen calls it millions
// of times; if a new liquid tile is added it needs listing in both places.
static inline bool tile_id_is_liquid(int t) {
    return t == TILE_WATER || t == TILE_RIVER || t == TILE_HUB
        || t == TILE_POND  || t == TILE_LAVA;
}

// Trees, rocks and ore are drawn as if rooted in their tile, and the waterline
// is smoothed, so water rounds into tiles whose own id is still land. An
// overlay one tile from water can therefore overlap it, and only a clear 3x3
// guarantees a bank.
static bool overlay_site_dry(const Tilemap* map, int tx, int ty) {
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            int nx = tx + dx, ny = ty + dy;
            if (in_world(&nx, &ny) && tile_id_is_liquid(map->tiles[ny][nx])) return false;
        }
    return true;
}

// A track, or the deck that carries it over a gap. Nothing destroyable stands
// on either: the overlays are cleared as the track is laid, and the nodes
// placed later — gravestones, which are scattered when the player first comes
// near a graveyard — ask this before choosing a tile.
//
// Two layers to ask, because a track is worn over ground that is still there
// while a deck replaces the surface outright.
static inline bool tile_is_route(const Tilemap* map, int x, int y) {
    if (map->route[y][x]) return true;
    int t = map->tiles[y][x];
    return t == TILE_WASTE_BRIDGE || t == TILE_ROAD_BRIDGE;
}

// The structure entrances' art (ruins and the rest; caves have
// their own, CAVE_ENT_ROW0 below): one
// block of sheet cells per archetype and size, from art/structures/
// gen_entrance_art.py, which writes the table. A block is drawn from the
// entrance's stamp outward -- the stamp is its bottom size+1 rows of the
// middle size+1 columns -- and its cells are laid in the overlay, so the art
// stands on the ground it was placed on. What each cell is, to a question
// asked a whole tile at a time (worldgen, routes, tilemap_is_walkable), is in
// the table, one character a cell:
//   'E' ART_STAMP   the stamp itself, the way in
//   '#' ART_SOLID   the art stands on some of its ground
//   '^' ART_DRAWN   art only drawn over the ground
//   '.'             no art: never laid, so the ground there stays as it was
// The player is answered to the pixel instead (ArtCellDepth): the feet meet
// only the ground the art stands on, and what stands in front of them is laid
// over them (tilemap_draw_over_player).
struct EntranceArt {
    int type, size;
    int biome;                                  // the TileId the site read as, or -1 for any
    int col, row, w, h;
    const char* role;                           // w*h, row by row, as above
    char at(int cx, int cy) const { return role[cy * w + cx]; }
    bool has(int cx, int cy) const { return at(cx, cy) != '.'; }
};
// The starting town's houses are entrance art too (gen_entrance_art.py
// HOUSES), so the feet meet them to the pixel; a kind no worldgen picks,
// stamped by stamp_town_blueprint from town_houses.inc. So are the coastal
// town's buildings and the things on its green (COAST), cell by cell from its
// blueprint (stamp_town_cell) and its wharf (stamp_town_pier).
enum { TOWN_HOUSE = -1 };
#include "entrance_art.inc"
#include "town_houses.inc"
// The country's landmarks are entrance art as well (LANDMARKS): a block the
// worldgen lays on its ground, one cell of it the cache -- the chest, every
// landmark's and every dungeon's one drawing -- struck open as a rock is
// broken and then staying so: the shut chest swapped for the open one, the
// landmark's bit set (s_landmark_opened, which the game saves).
#include "landmarks.inc"
static uint8_t s_landmark_opened[MAX_LANDMARKS / 8];
static int s_landmark_just_opened = -1;
uint8_t* tilemap_landmarks_opened(void) { return s_landmark_opened; }
int tilemap_take_opened_landmark(void) {
    int i = s_landmark_just_opened;
    s_landmark_just_opened = -1;
    return i;
}
static constexpr int CHEST_CELL = TILE_TOWN0_BASE + CHEST_ROW * TOWN0_SHEET_COLS + CHEST_COL;
static constexpr int CHEST_OPEN_CELL = CHEST_CELL + 1;
// The things to mine (art/structures/nodes/nodes_design.py): the overlay keeps
// TILE_ROCK and TILE_GOLD_ORE, and each is drawn from its cells as art is
// (art_cells_at) -- solid on its foot, walked behind above it, shaking when
// struck -- the vein in the frame its twinkle is at.
static constexpr int NODE_CELL = TILE_TOWN0_BASE + NODE_ROW * TOWN0_SHEET_COLS + NODE_COL;
static inline bool is_node(int ov) { return ov == TILE_ROCK || ov == TILE_GOLD_ORE; }
static int node_cell(int ov, int x, int y) { return ov == TILE_ROCK ? NODE_CELL : NODE_CELL + 1 + vein_frame(x, y); }
// A landmark's cache, not yet opened: the one cell of a landmark that is struck.
static bool is_landmark_cache(int ov) { return ov == CHEST_CELL; }
// A unique place's chest (poi_layout.inc): which place's, and opened the same way.
static int  poi_chest_at(const Tilemap* map, int x, int y);
static void poi_chest_open(Tilemap* map, int id, int x, int y);
// The cache at tile (tx, ty) struck open: the open chest in its place.
static void landmark_open(Tilemap* map, int tx, int ty) {
    for (int i = 0; i < map->num_landmarks; i++) {
        const LandmarkPlacement& l = map->landmarks[i];
        const LandmarkKind& k = LANDMARK_KINDS[l.kind];
        if (l.x + k.cache_x != tx || l.y + k.cache_y != ty) continue;
        map->overlay[ty][tx] = CHEST_OPEN_CELL;
        s_landmark_opened[i / 8] |= (uint8_t)(1 << (i % 8));
        s_landmark_just_opened = i;
        return;
    }
    if (int p = poi_chest_at(map, tx, ty); p >= 0) { poi_chest_open(map, p, tx, ty); return; }
    map->overlay[ty][tx] = 0;       // a cache no landmark owns: not left standing unbreakable
}
bool tilemap_interact_chest(Tilemap* map, float x, float y, bool open) {
    for (int i = 0; i < map->num_landmarks; i++) {
        const auto& l = map->landmarks[i]; const auto& k = LANDMARK_KINDS[l.kind];
        int tx = l.x + k.cache_x, ty = l.y + k.cache_y;
        if (map->overlay[ty][tx] != CHEST_CELL) continue;
        float dx = wrap_dpx(x - (tx + 0.5f) * TILE_SIZE), dy = wrap_dpy(y - (ty + 0.5f) * TILE_SIZE);
        if (dx * dx + dy * dy >= 48 * 48) continue;
        if (open) landmark_open(map, tx, ty);
        return true;
    }
    // A unique place's chest: the few tiles about the feet are looked over for one.
    int fx = (int)floorf(x / TILE_SIZE), fy = (int)floorf(y / TILE_SIZE);
    for (int j = -2; j <= 2; j++)
        for (int i = -2; i <= 2; i++) {
            int tx = fx + i, ty = fy + j;
            if (!in_world(&tx, &ty) || poi_chest_at(map, tx, ty) < 0) continue;
            float dx = wrap_dpx(x - (tx + 0.5f) * TILE_SIZE), dy = wrap_dpy(y - (ty + 0.5f) * TILE_SIZE);
            if (dx * dx + dy * dy >= 48 * 48) continue;
            if (open) landmark_open(map, tx, ty);
            return true;
        }
    return false;
}
// The villages' building sets (art/structures/villages/<set>_design.py,
// gen_entrance_art.py VILLAGES): entrance art as the houses are, a set a
// ground, which stamp_village lays a village from.
#include "village_houses.inc"
static const int VILLAGE_GATE_RUN = 6;     // tiles of road laid straight out from a village's lane

// A block of entrance art laid into the overlay with its top left at tile
// (x, y): every cell of it that has art, by its ENTRANCE_ART row (the one at
// sheet col, row) -- what a landmark and a village's houses and well are laid by.
static void lay_art_block(Tilemap* map, int col, int row, int w, int h, int x, int y) {
    const EntranceArt* a = nullptr;
    for (const EntranceArt& e : ENTRANCE_ART)
        if (e.type == TOWN_HOUSE && e.col == col && e.row == row) a = &e;
    for (int cy = 0; cy < h; cy++)
        for (int cx = 0; cx < w; cx++) {
            int wx = x + cx, wy = y + cy;
            if (!in_world(&wx, &wy) || (a && !a->has(cx, cy))) continue;
            map->overlay[wy][wx] = TILE_TOWN0_BASE + (row + cy) * TOWN0_SHEET_COLS + col + cx;
        }
}

// Which village's footprint tile (x, y) lies in, or -1: what keeps the roads,
// the entrances, the landmarks, the castles and the props out
// of one, now that a village's ground is its biome's own.
int village_at(const Tilemap* map, int x, int y) {
    for (int i = 0; i < map->num_villages; i++) {
        const VillagePlacement& v = map->villages[i];
        if (x >= v.x && x < v.x + VILLAGE_W && y >= v.y && y < v.y + VILLAGE_H) return i;
    }
    return -1;
}

// The villages' rooms, a pool a biome (the user, 2026-12-21: "make each
// interior unique ... so no two are the same"): every door of a village opens
// a room of its pool, and no room opens from two doors in one world. The caps
// bound how many villages a world has of each, so a pool's size is exact:
// cap x the most doors a village of it holds (house_row's width: 4, the
// meadow's barn taking one of its 3 places; the wasteland's touching huts too,
// the third past the well a tile short -- roomcensus over 200 worlds agrees).
#include "village_rooms.inc"
const int VILLAGE_CAP[VP_COUNT] = { 4, 2, 3, 3, 3, 2 };
static const int VILLAGE_MOST_DOORS[VP_COUNT] = { 4, 3, 4, 4, 4, 4 };
static int pool_of(int set, int biome) {
    return set == VS_MEADOW ? VP_MEADOW : set == VS_SAND ? VP_SAND : set == VS_SNOW ? VP_SNOW
         : set == VS_WASTE ? VP_WASTE : biome == TILE_TREE ? VP_FOREST : VP_PLAINS;
}
int village_pool(const VillagePlacement* v) { return pool_of(v->set, v->biome); }
const char* village_pool_name(int pool) {
    static const char* N[VP_COUNT] = { "plains", "meadow", "forest", "desert", "snow", "wasteland" };
    return pool >= 0 && pool < VP_COUNT ? N[pool] : "?";
}
int village_pool_target(int pool) { return VILLAGE_CAP[pool] * VILLAGE_MOST_DOORS[pool]; }
int village_pool_rooms(int pool) {
    int n = 0;
    for (const VillageRoom& r : VILLAGE_ROOMS) n += r.pool == pool;
    return n;
}
// A pool deals its own rooms only once all of them are drawn; until then its
// doors open the start town's rooms as before (2..6).
static bool pool_dealt(int pool) { return village_pool_rooms(pool) >= village_pool_target(pool); }
// A room of the pool for a house `w` tiles wide that no door in the world opens
// yet: how many there are, and with `pick` in [0, n) that one's id.
static int free_rooms(const Tilemap* map, int pool, int w, int pick = -1) {
    int n = 0;
    for (const VillageRoom& r : VILLAGE_ROOMS) {
        if (r.pool != pool || r.w != w) continue;
        bool used = false;
        for (int d = 0; d < map->num_doors && !used; d++) used = map->doors[d].interior_id == r.id;
        if (used) continue;
        if (n++ == pick) return r.id;
    }
    return pick < 0 ? n : -1;
}

// Whether tile (x, y) lies on a boss site's patch (the Boss sites stage: 7
// wide, 5 tall above its feet, and a row more for a piece whose top cell is
// drawn a tile up): what keeps the later stages' pieces off the ground a boss
// stands on.
static bool boss_site_at(const Tilemap* map, int x, int y) {
    for (int i = 0; i < BOSS_SITE_COUNT; i++) {
        const BossSite& b = map->boss_sites[i];
        if (b.x >= 0 && abs(wrap_dx(x - b.x)) <= 3 && y <= b.y + 1 && y >= b.y - 5) return true;
    }
    return false;
}

// A yard in the houses' oblique view: a parallelogram of fence `span` across
// and H back, its north fence shifted right by H against its south, so its
// sides run back at 45 degrees a cell a row; a two-tile gate in the middle
// of the south (or of the north, gate_north), the other end closed.
//
//   N: (L+H, T) ----[closed]---- (R+H, T)
//        \                           \
//   S: (L, B) ------[gate]------- (R, B)
//
// `inside(x, y)` lays whatever the yard holds on each tile within, `fence(x,
// y)` a fence cell: a farm's fields (the field's cell inside, the gate on
// the street). The graveyards' yards were laid by this too; theirs is
// yard_layout now, the same parallelogram closed round what it meets.
template <class Inside, class Fence>
static void lay_yard(int L, int T, int span, int H, Inside inside, Fence fence, bool gate_north = false) {
    const int R = L + span, B = T + H;
    auto lx_at = [&](int ty) { return L + (B - ty); };
    auto rx_at = [&](int ty) { return R + (B - ty); };
    for (int ty = T + 1; ty < B; ty++)
        for (int tx = lx_at(ty) + 1; tx < rx_at(ty); tx++) inside(tx, ty);
    for (int row : { T, B }) {
        const int gate = row == (gate_north ? T : B) ? (lx_at(row) + rx_at(row)) / 2 : -9;
        for (int tx = lx_at(row); tx <= rx_at(row); tx++)
            if (tx != gate && tx != gate + 1) fence(tx, row);
    }
    for (int ty = T; ty <= B; ty++) { fence(lx_at(ty), ty); fence(rx_at(ty), ty); }
}

const ArtCellDepth* tilemap_art_depth(int id) {
    int rel = id - TILE_TOWN0_BASE - ART_BAND_ROW0 * TOWN0_SHEET_COLS;
    if (rel < 0 || rel >= ART_BAND_ROWS * TOWN0_SHEET_COLS || !ART_CELL_AT[rel]) return nullptr;
    return &ART_CELL_DEPTH[ART_CELL_AT[rel] - 1];
}
static const int ENTRANCE_ART_N = (int)(sizeof ENTRANCE_ART / sizeof *ENTRANCE_ART);
enum { ART_NONE, ART_STAMP, ART_SOLID, ART_DRAWN };

// The art for an entrance of this kind standing in this biome: the entry
// drawn for that biome if there is one, else the one for any.
static const EntranceArt* entrance_art_for(int type, int size, int biome) {
    const EntranceArt* any = nullptr;
    for (const EntranceArt& a : ENTRANCE_ART) {
        if (a.type != type || a.size != size) continue;
        if (a.biome == biome) return &a;
        if (a.biome < 0) any = &a;
    }
    return any;
}
// Which block an overlay id is a cell of, and where in it; false if none.
static bool entrance_art_pos(int id, int* n, int* cx, int* cy) {
    int rel = id - TILE_TOWN0_BASE;
    if (rel < 0) return false;
    int col = rel % TOWN0_SHEET_COLS, row = rel / TOWN0_SHEET_COLS;
    for (int i = 0; i < ENTRANCE_ART_N; i++) {
        const EntranceArt& a = ENTRANCE_ART[i];
        if (col >= a.col && col < a.col + a.w && row >= a.row && row < a.row + a.h) {
            *n = i; *cx = col - a.col; *cy = row - a.row;
            return true;
        }
    }
    return false;
}
static int entrance_art_role(int id) {
    int n, cx, cy;
    if (!entrance_art_pos(id, &n, &cx, &cy)) return ART_NONE;
    switch (ENTRANCE_ART[n].at(cx, cy)) {
        case 'E': return ART_STAMP;
        case '#': return ART_SOLID;
        case '^': return ART_DRAWN;
        default:  return ART_NONE;
    }
}
// The steam off a hot spring: a strip of STEAM_COUNT frames on the sheet
// (gen_entrance_art.py SPRITES), marked on a water tile by frame 0's id in the
// overlay and played there by the depth pass, over the player.
#include "sheet_sprites.inc"
static constexpr int steam_cell(int frame) {
    return TILE_TOWN0_BASE + STEAM_SHEET_ROW * TOWN0_SHEET_COLS + STEAM_SHEET_COL + frame;
}
static inline bool is_steam_cell(int id) { return id == steam_cell(0); }
// An oasis's pool is pond tiles like any other -- water to every rule that
// asks -- marked in the overlay with its own water cell, or with the steam,
// which only a hot spring's water carries. biome_at reads the mark and gives
// it a water of its own: flatter, and its own colour (COVER_OASIS).
static constexpr int OASIS_WATER_CELL =
    TILE_TOWN0_BASE + OASIS_WATER_SHEET_ROW * TOWN0_SHEET_COLS + OASIS_WATER_SHEET_COL;
static inline bool is_oasis_mark(int id) { return id == OASIS_WATER_CELL || is_steam_cell(id); }

// A graveyard's yard wall: the large graveyard's wooden fence or the
// catacombs' brick wall. A strip of sixteen pieces two cells tall
// (yard_walls_design.py), each a post with arms toward the neighbours that
// are wall too -- W 1, E 2, SW 4, NE 8 -- so the overlay holds only which
// wall it is (its strip's first bottom cell) and the piece is picked when
// drawn: a stretch broken away leaves the ends beside it whole. The bottom
// cell is drawn on the wall's tile, the top over the tile above (art_cells_at).
// Solid where it stands, and broken like a rock (tile_target).
static constexpr int YARD_FENCE_MARK =
    TILE_TOWN0_BASE + (YARD_FENCE_SHEET_ROW + 1) * TOWN0_SHEET_COLS + YARD_FENCE_SHEET_COL;
static constexpr int YARD_WALL_MARK =
    TILE_TOWN0_BASE + (YARD_WALL_SHEET_ROW + 1) * TOWN0_SHEET_COLS + YARD_WALL_SHEET_COL;
static inline bool is_yard_wall(int id) { return id == YARD_FENCE_MARK || id == YARD_WALL_MARK; }
// A town's signpost (sheet cell 0,0; a town layout's value 6). Stamped into
// the overlay on grass, like a rock, so it can be struck, shakes and breaks --
// for a little wood and stone.
static constexpr int SIGN_CELL = TILE_TOWN0_BASE;
// The overworld's props (art/structures/props/props.py; gen_entrance_art.py
// --props): the cacti, rock and old trail of the desert, the deadfall, camps
// and undergrowth of the forest, the farmsteads and Mayan ruins of the plains.
// Each is a block of entrance art (TOWN_HOUSE), laid whole by lay_art_block
// in groups ("Props"), so the feet meet it to the pixel and it is drawn over
// whoever walks behind it. Struck on any cell it takes the blow at its block's
// top left, and breaks whole for what it drops (prop_strike).
#include "props.inc"
static const int PROP_KIND_N = (int)(sizeof PROP_KINDS / sizeof *PROP_KINDS);
// Which prop a sheet id is a cell of: its kind, the cell within its frame,
// and which frame; false if none.
static bool prop_at(int id, int* k, int* cx, int* cy, int* frame = nullptr) {
    int rel = id - TILE_TOWN0_BASE;
    if (rel < 0) return false;
    int col = rel % TOWN0_SHEET_COLS, row = rel / TOWN0_SHEET_COLS;
    if (row < PROP_BAND_ROW0 || row > PROP_BAND_ROW1) return false;
    for (int i = 0; i < PROP_KIND_N; i++) {
        const PropKind& p = PROP_KINDS[i];
        if (row < p.row || row >= p.row + p.h || col < p.col || col >= p.col + p.w * p.frames) continue;
        *k = i; *cx = (col - p.col) % p.w; *cy = row - p.row;
        if (frame) *frame = (col - p.col) / p.w;
        return true;
    }
    return false;
}
static inline bool is_prop_cell(int id) { int k, cx, cy; return prop_at(id, &k, &cx, &cy); }
// The kind named so in props.py, or -1.
static int prop_kind_named(const char* name) {
    for (int i = 0; i < PROP_KIND_N; i++) if (!strcmp(PROP_NAMES[i], name)) return i;
    return -1;
}
// The top left tile of the prop whose cell is at (x, y), and its kind.
static bool prop_origin(const Tilemap* map, int x, int y, int* ox, int* oy, int* kind) {
    int k, cx, cy;
    if (!in_world(&x, &y) || !prop_at(map->overlay[y][x], &k, &cx, &cy)) return false;
    *ox = x - cx; *oy = y - cy;
    in_world(ox, oy);
    *kind = k;
    return true;
}
// A prop of kind k laid with its top left at (x, y).
static void lay_prop(Tilemap* map, int k, int x, int y) {
    const PropKind& p = PROP_KINDS[k];
    lay_art_block(map, p.col, p.row, p.w, p.h, x, y);
}

// The boardwalk: the coastal town's wharf, drawn from the graveyard dungeon's
// planks in the houses' projection and cut into cells of its own on the sheet
// (rows TOWN1_DECK_ROW0.., tools/town1_layout.py). Laid as a tile it is a
// deck over the sea.
static inline bool is_boardwalk(int t) {
    int row = (t - TILE_TOWN0_BASE) / TOWN0_SHEET_COLS;
    return t >= TILE_TOWN0_BASE && row >= TOWN1_DECK_ROW0 && row < TOWN1_DECK_ROW0 + TOWN1_DECK_ROWS;
}
// The slanted track that runs up to a bridge lying back: which part of its
// band a tile holds -- -1 its left sliver, 0 its middle, 1 its right part --
// by the marker its overlay carries (DECK_TRACK, tools/town1_layout.py), or
// SLANT_NONE.
static const int SLANT_NONE = 2;
static inline int track_slant(int ov) {
    int n = ov - (TILE_TOWN0_BASE + TOWN1_DECK_ROW0 * TOWN0_SHEET_COLS);
    return n >= 0 && n < TOWN0_SHEET_COLS && DECK_TRACK[n] ? DECK_TRACK[n] - 2 : SLANT_NONE;
}
// The coastal town's art (the sheet's rows from 180): its buildings and the
// boardwalk's cells. Laid as overlays where they stand on, under or beside the wharf.
static inline bool is_coast_art(int t) {
    return t >= TILE_TOWN0_BASE + 180 * TOWN0_SHEET_COLS && t <= TILE_TOWN0_END;
}
// Which wall stands at (x, y), or 0. A building on the yard's line -- the
// mausoleum, the church -- takes over the wall's cells in the overlay, but the
// wall runs on behind it: a cell of entrance art with the same wall on both
// sides along its row has that wall drawn under it. Drawn only; such a cell
// keeps the art's collision. Not Xuelin's art (its own rows of the sheet,
// gen_entrance_art.py XUELIN_BAND): a pine or a lantern in its square
// (2026-10-29) is not a building on the walls' line, and the walls' sides
// there are sides, not a wall running across under it.
static int yard_wall_at(const Tilemap* map, int x, int y) {
    if (!in_world(&x, &y)) return 0;
    int ov = map->overlay[y][x];
    if (is_yard_wall(ov)) return ov;
    auto carries = [](int id) {
        int row = (id - TILE_TOWN0_BASE) / TOWN0_SHEET_COLS;
        return entrance_art_role(id) != ART_NONE && !(row >= 64 && row <= 175);
    };
    if (!carries(ov)) return 0;
    int found[2] = { 0, 0 };
    for (int side = 0; side < 2; side++) {
        for (int i = 1; i <= 16; i++) {                  // wider than any building
            int nx = x + (side ? i : -i), ny = y;
            if (!in_world(&nx, &ny)) break;
            int n = map->overlay[ny][nx];
            if (is_yard_wall(n)) { found[side] = n; break; }
            if (!carries(n)) break;
        }
    }
    return found[0] == found[1] ? found[0] : 0;
}
// The sheet id of the piece the wall at (x, y) draws: its bottom cell, or
// with top set the one above it.
static int yard_wall_piece(const Tilemap* map, int x, int y, bool top) {
    auto wall = [&](int dx, int dy) { return yard_wall_at(map, x + dx, y + dy) != 0; };
    int arms = wall(-1, 0) * 1 | wall(1, 0) * 2 | wall(-1, 1) * 4 | wall(1, -1) * 8;
    return yard_wall_at(map, x, y) + arms - (top ? TOWN0_SHEET_COLS : 0);
}

// The cells of art drawn at tile (x, y), in the order they are drawn, each
// with the tile whose shake it takes when struck: the top of a yard wall
// standing in the tile below, the wall here -- its own, or running on under a
// building -- and the entrance art laid here. A prop's cell shakes with its
// block's top left, where it takes its blows, and an animated one draws the
// frame of the moment. Collision and drawing both read this, so what the feet
// meet is what is drawn.
struct ArtAt { int id, shake_x, shake_y; };

// The wasteland's built stone a step darker (the user, 2026-10-27, the
// overhaul's stage 2): the stone yard walls and the ruins stand in other
// biomes too, so tools/waste_stone.py copies their cells, recoloured, to
// empty rows of the sheet, and a cell standing in the wasteland is drawn from
// its copy. Drawing only -- its depth and its foot are still the original's.
// (col, row, w, h) of the original, (col, row) of the copy; as COPIES there.
static const int WASTE_COPIES[][6] = {
    { 101, 20, 16, 2, 24, 199 },      // the stone yard walls
    {   0, 20,  6, 5, 40, 194 },      // the large ruins
    {   6, 20,  3, 3, 46, 194 },      // the small ruins
};
static bool waste_ground(int t) {
    return t == TILE_WASTELAND || t == TILE_LAVA || t == TILE_WASTE_BRIDGE
        || (t >= TILE_CLIFF_WASTE_1 && t <= TILE_CLIFF_WASTE_5);
}
// The cell to draw for art `id` on tile (x, y): its waste-stone copy if it is
// one of WASTE_COPIES' and the wasteland lies round it (an entrance's own
// stamp tiles are not wasteland, so its neighbours are asked), else itself.
static int art_src(const Tilemap* map, int x, int y, int id) {
    int rel = id - TILE_TOWN0_BASE;
    if (rel < 0) return id;
    int col = rel % TOWN0_SHEET_COLS, row = rel / TOWN0_SHEET_COLS;
    for (const auto& c : WASTE_COPIES) {
        if (col < c[0] || col >= c[0] + c[2] || row < c[1] || row >= c[1] + c[3]) continue;
        int waste = 0, seen = 0;
        for (int dy = -2; dy <= 2; dy++)
            for (int dx = -2; dx <= 2; dx++) {
                int nx = x + dx, ny = y + dy;
                if (!in_world(&nx, &ny)) continue;
                seen++;
                waste += waste_ground(map->tiles[ny][nx]);
            }
        if (waste * 2 < seen) return id;
        return TILE_TOWN0_BASE + (c[5] + row - c[1]) * TOWN0_SHEET_COLS + (c[4] + col - c[0]);
    }
    return id;
}
// A cell of Xuelin's art that sways (its lantern posts, tools/town2_layout.py
// XUELIN_ANIM) at the frame of the moment, on the world's ambient beat
// (core.h) -- 0 for nothing there now; any other cell as it is. Its feet are
// the same in every frame.
static int xuelin_frame(int id) {
    int rel = id - TILE_TOWN0_BASE, row = rel / TOWN0_SHEET_COLS;
    if (rel < 0 || row < 64 || row > 175) return id;              // not Xuelin's (gen_entrance_art.py XUELIN_BAND)
    for (const auto& a : XUELIN_ANIM) {
        if (TILE_TOWN0_BASE + a[0] - 6 != id) continue;
        int f = (int)((world_ms() / AMBIENT_FRAME_MS + (unsigned)a[4]) % AMBIENT_FRAMES);
        return a[1 + f] ? TILE_TOWN0_BASE + a[1 + f] - 6 : 0;
    }
    return id;
}
static int art_cells_at(const Tilemap* map, int x, int y, ArtAt out[3]) {
    int n = 0;
    int bx = x, by = y + 1;
    bool below = in_world(&bx, &by);
    // The wall here, then the top of one rising into it from the tile below:
    // a row nearer, so drawn over it -- where a side runs back from a corner,
    // its top crosses the face of the wall across beside the corner.
    if (yard_wall_at(map, x, y))
        out[n++] = { yard_wall_piece(map, x, y, false), x, y };
    if (below && yard_wall_at(map, bx, by))
        out[n++] = { yard_wall_piece(map, bx, by, true), bx, by };
    int ov = map->overlay[y][x];
    int pk, pcx, pcy;
    if (prop_at(ov, &pk, &pcx, &pcy)) {
        const PropKind& p = PROP_KINDS[pk];
        int ox = x - pcx, oy = y - pcy;
        in_world(&ox, &oy);
        if (p.frames > 1)                   // each one on its own beat
            ov += (int)((world_ms() / AMBIENT_FRAME_MS + (unsigned)(ox * 7 + oy * 13)) % p.frames) * p.w;
        out[n++] = { ov, ox, oy };
    } else if (entrance_art_role(ov) != ART_NONE) {
        if (int id = xuelin_frame(ov)) out[n++] = { poi_frame_cell(id), x, y };   // and the unique places' animated pieces
    }
    else if (is_node(ov))
        out[n++] = { node_cell(ov, x, y), x, y };
    return n;
}

static inline bool is_cave_opening_cell(int id);
bool tilemap_way_in(const Tilemap* map, float px, float py) {
    px = wrap_px(px);
    py = wrap_py(py);
    int tx = (int)floorf(px / TILE_SIZE), ty = (int)floorf(py / TILE_SIZE);
    if (!in_bounds(tx, ty)) return false;
    int ov = map->overlay[ty][tx];
    if (entrance_art_role(ov) != ART_STAMP) {
        // No drawn way: a cave mouth is walked into, as far in as its dark
        // lets the feet go; a hole in the ground is stepped onto, its middle.
        if (!way_opening(px - tx * TILE_SIZE)) return false;
        return is_cave_opening_cell(ov) ? feet_walked_into(map, px, py, 0, -1, tilemap_pixel_solid)
                                        : way_opening(py - ty * TILE_SIZE);
    }
    const ArtCellDepth* d = tilemap_art_depth(ov);
    int ax = (int)((px - tx * TILE_SIZE) * 16.0f / TILE_SIZE);
    int ay = (int)((py - ty * TILE_SIZE) * 16.0f / TILE_SIZE);
    return d && ((d->way[ay & 15] >> (ax & 15)) & 1);
}

int tilemap_door_at(const Tilemap* map, float px, float py) {
    px = wrap_px(px);
    py = wrap_py(py);
    int tx = (int)floorf(px / TILE_SIZE);
    float top = py - (HB_Y2 - HB_Y1) * 0.5f;                  // the feet box's
    for (int i = 0; i < map->num_doors; i++) {
        const InteriorDoor& d = map->doors[i];
        float foot = (d.y + 1) * (float)TILE_SIZE;
        if (tx >= d.x && tx < d.x + d.w && top < foot && py >= foot - TILE_SIZE) return i;
    }
    return -1;
}

// Whether art pixel (ax, ay) of tile (x, y) is ground something stands on.
// The stamp too: each design carves its way in out of what it stands on, as
// deep as the doorway goes, so the way in leads in and not through.
static bool art_pixel_solid(const Tilemap* map, int x, int y, int ax, int ay) {
    ArtAt a[3];
    int n = art_cells_at(map, x, y, a);
    for (int i = 0; i < n; i++) {
        const ArtCellDepth* d = tilemap_art_depth(a[i].id);
        if (d && ((d->foot[ay] >> ax) & 1)) return true;
    }
    return false;
}

// Tile (x, y) of a block laid for the stamp at (ex, ey), and the sheet id of
// its cell (cx, cy). Not wrapped.
static void entrance_art_tile(const EntranceArt& a, int ex, int ey, int cx, int cy,
                              int* x, int* y, int* id) {
    int sz = a.size + 1;
    *x = ex - (a.w - sz) / 2 + cx;
    *y = ey - (a.h - sz) + cy;
    *id = TILE_TOWN0_BASE + (a.row + cy) * TOWN0_SHEET_COLS + a.col + cx;
}

// Sweep the overlays after generation rather than testing at each placement:
// ponds and streams are carved after the trees are scattered, so a placement
// test would pass and then be overtaken by the water arriving beside it.
static void clear_overlays_near_liquid(Tilemap* map) {
    for (int y = 0; y < MAP_HEIGHT; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            int ov = map->overlay[y][x];
            // A structure entrance's art is a building, not a tree: it stands
            // whole beside water rather than losing a cell to it.
            // Nor is the wharf's: its sheds overhang the sea and its posts stand in it.
            // A yard's wall stands where its layout put it, clear of the
            // bank already (yard_cell_open): water come after it must not
            // open its ring.
            if (ov == 0 || entrance_art_role(ov) != ART_NONE || is_oasis_mark(ov) || is_coast_art(ov) || is_yard_wall(ov)) continue;
            bool dry = overlay_site_dry(map, x, y);
            // A tree's canopy is drawn one tile up, so that tile needs the same
            // clearance or the crown hangs out over the water.
            if (dry && (ov == TILE_TREE || ov == TILE_DEAD_TREE))
                dry = overlay_site_dry(map, x, y - 1);
            if (!dry) map->overlay[y][x] = 0;
        }
    }
}

// Simple deterministic LCG noise — returns 0..32767
static int tile_noise(int x, int y, int seed) {
    unsigned int n = (unsigned int)(x * 1619 + y * 31337 + seed * 3571);
    n = (n ^ (n >> 13)) * 1664525u + 1013904223u;
    return (int)((n >> 16) & 0x7FFF);
}

// Slow weather over the map: tile_noise on a 20-tile lattice, bilinear between
// its points, so a per-tile roll gated by it falls in stands and clearings --
// groves of trees, the desert's cactus country and rock country. The lattice
// divides the map, so it closes on the joined axis.
static int cluster_noise(int x, int y, int salt) {
    const int FG = 20;
    static_assert(MAP_WIDTH % 20 == 0 && MAP_HEIGHT % 20 == 0, "the cluster lattice must close on the joined axis");
    int gx = x/FG, gy = y/FG;
    int gx1 = (wrapx() && (gx+1)*FG >= MAP_WIDTH) ? 0 : gx+1, gy1 = (wrapy() && (gy+1)*FG >= MAP_HEIGHT) ? 0 : gy+1;
    float fx = (float)(x%FG)/FG, fy = (float)(y%FG)/FG;
    float top = tile_noise(gx,gy,salt) + fx*(tile_noise(gx1,gy,salt)-tile_noise(gx,gy,salt));
    float bot = tile_noise(gx,gy1,salt) + fx*(tile_noise(gx1,gy1,salt)-tile_noise(gx,gy1,salt));
    return (int)(top + fy*(bot-top));
}


// Paints a filled circle brush at (ix, iy), skipping the guard zone.
static void paint_river_brush(Tilemap* map, int ix, int iy, int brush_r,
                              int guard_cx, int guard_cy, int guard_r)
{
    for (int by = -brush_r; by <= brush_r; by++) {
        for (int bx = -brush_r; bx <= brush_r; bx++) {
            if (bx*bx + by*by > brush_r*brush_r) continue;
            int px = ix + bx, py = iy + by;
            if (!in_world(&px, &py)) continue;
            if (abs(px - guard_cx) <= guard_r && abs(py - guard_cy) <= guard_r) continue;
            // The sea stays sea. A river that reached it used to go on
            // painting, and town 1 reads the waterline by walking in from
            // the map edge over TILE_WATER: a river tile out there read as
            // the shore, and the town was stamped in open water.
            if (map->tiles[py][px] == TILE_WATER) continue;
            map->tiles[py][px] = TILE_RIVER;
        }
    }
}

// March a river from (sx,sy) in direction (dir_x,dir_y).
// Always advances 1 tile per step along the primary axis — guarantees the
// river reaches the map edge. Perpendicular axis gets ±4 random jitter,
// matching the style of the guaranteed west river.
// depth=0: main river (can spawn branches), depth=1: branch (no further branching)
static void march_river(Tilemap* map, int sx, int sy,
                        float dir_x, float dir_y,
                        unsigned int seed,
                        int guard_cx, int guard_cy, int guard_r,
                        int brush_r,
                        int max_steps,
                        int jitter_range,
                        int depth)
{
    int rx = sx, ry = sy;
    int sign_x = (dir_x >= 0.0f) ? 1 : -1;
    int sign_y = (dir_y >= 0.0f) ? 1 : -1;
    bool primary_x = (fabsf(dir_x) >= fabsf(dir_y));
    float base_angle = atan2f(dir_y, dir_x);

    float ratio = primary_x
        ? (fabsf(dir_x) > 0.0f ? fabsf(dir_y) / fabsf(dir_x) : 0.0f)
        : (fabsf(dir_y) > 0.0f ? fabsf(dir_x) / fabsf(dir_y) : 0.0f);
    float acc = 0.0f;
    int steps = 0;
    float smooth_j = 0.0f;

    while (steps++ < max_steps) {
        seed = seed * 1664525u + 1013904223u;
        int range = 2 * jitter_range + 1;
        float kick = (float)((int)(seed >> 16) % range - jitter_range);
        smooth_j = smooth_j * 0.97f + kick * 0.03f;
        int jitter = (int)smooth_j;

        if (primary_x) {
            rx += sign_x;
            if (!march_primary(&rx, MAP_WIDTH, wrapx())) break;
            acc += ratio;
            int sec = (int)acc; acc -= sec;
            ry += sign_y * sec + jitter;
            march_secondary(&ry, MAP_HEIGHT, wrapy());
        } else {
            ry += sign_y;
            if (!march_primary(&ry, MAP_HEIGHT, wrapy())) break;
            acc += ratio;
            int sec = (int)acc; acc -= sec;
            rx += sign_x * sec + jitter;
            march_secondary(&rx, MAP_WIDTH, wrapx());
        }

        paint_river_brush(map, rx, ry, brush_r, guard_cx, guard_cy, guard_r);

        // Very rarely spawn a thin branch off this river (main rivers only)
        if (depth == 0 && (seed >> 16) % 1000 == 0) {
            seed = seed * 1664525u + 1013904223u;
            // Branch veers off at ±25°–65° from the river's base direction
            float side    = ((seed >> 31) ? 1.0f : -1.0f);
            float offset  = (25.0f + (float)((seed >> 16) % 40)) * 3.14159f / 180.0f;
            float bangle  = base_angle + side * offset;
            float bdx = cosf(bangle), bdy = sinf(bangle);

            seed = seed * 1664525u + 1013904223u;
            int blen = 150 + (int)((seed >> 16) % 250); // 150..399 steps

            march_river(map, rx, ry, bdx, bdy,
                        seed, guard_cx, guard_cy, guard_r,
                        1, blen, jitter_range, 1);
        }
    }
}

// Generic short-stream brush: only overwrites `target` tile, keeps off the
// water keep-out, and keeps CLIFF_NEAR tiles clear of any cliff. A face is
// drawn over ordinary ground, so the tile beneath it still matches `target`;
// painting it put a pool under the wall, showing through the band's ragged
// lower edge as lava (or water) lying in the cliff, and a pool laid against a
// rim looked poured over the plateau. Every stream, pool and pond goes through
// here -- march_wander paints with this brush -- so this is the one place.
static void paint_stream_brush(Tilemap* map, int ix, int iy, int brush_r,
                                int guard_cx, int guard_cy, int guard_r,
                                int target, int place)
{
    for (int by = -brush_r; by <= brush_r; by++) {
        for (int bx = -brush_r; bx <= brush_r; bx++) {
            if (bx*bx + by*by > brush_r*brush_r) continue;
            int px = ix+bx, py = iy+by;
            if (!in_world(&px, &py)) continue;
            if (abs(px-guard_cx) <= guard_r && abs(py-guard_cy) <= guard_r) continue;
            if (water_keepout[py][px]) continue;
            if (s_cliff_near[py][px]) continue;
            if (map->tiles[py][px] != target) continue;
            map->tiles[py][px] = place;
        }
    }
}

// Generic short meander — same march algorithm as rivers, no branching.
// A channel that can genuinely change direction.
//
// march_stream below advances one tile along a fixed primary axis every single
// step and only offsets the other one, so whatever it draws is a function of
// that axis: it can bend, but it can never doubleback, loop, or set off
// somewhere new. Widening its jitter just makes a wigglier straight line, which
// is exactly what lava looked like. This carries a heading and turns it
// instead, so the channel is free to go anywhere.
//
// The turn is smoothed rather than drawn fresh each step: an unsmoothed one
// would jitter about its heading and cancel out, where a persistent turn holds
// through a dozen steps and comes out as a sweeping bend.
static void march_wander(Tilemap* map, int sx, int sy, float angle,
                         unsigned int seed, int guard_cx, int guard_cy, int guard_r,
                         int brush_r, int max_steps, float turn_rate,
                         int target, int place)
{
    float fx = (float)sx, fy = (float)sy, turn = 0.0f;
    for (int i = 0; i < max_steps; i++) {
        seed = seed * 1664525u + 1013904223u;
        float kick = (float)((seed >> 16) % 2001u) / 1000.0f - 1.0f;   // -1 .. 1
        turn = turn * 0.92f + kick * turn_rate;
        angle += turn;
        fx += cosf(angle);
        fy += sinf(angle);
        if (wrapx()) { if (fx < 0.0f) fx += MAP_WIDTH;  else if (fx >= MAP_WIDTH)  fx -= MAP_WIDTH;  }
        if (wrapy()) { if (fy < 0.0f) fy += MAP_HEIGHT; else if (fy >= MAP_HEIGHT) fy -= MAP_HEIGHT; }
        int ix = (int)fx, iy = (int)fy;
        if (!wrapx() && (ix < 1 || ix >= MAP_WIDTH  - 1)) break;
        if (!wrapy() && (iy < 1 || iy >= MAP_HEIGHT - 1)) break;
        paint_stream_brush(map, ix, iy, brush_r, guard_cx, guard_cy, guard_r, target, place);
    }
}

// `trace`, when given, collects points along the path at intervals. Branches
// start from one of those, which is what turns a scatter of separate streams
// into a network that joins up.
static void march_stream(Tilemap* map, int sx, int sy,
                         float dir_x, float dir_y, unsigned int seed,
                         int guard_cx, int guard_cy, int guard_r,
                         int brush_r, int max_steps, int jitter_range,
                         int target, int place,
                         std::vector<std::pair<int,int>>* trace = nullptr)
{
    int rx = sx, ry = sy;
    int sign_x = (dir_x >= 0.0f) ? 1 : -1;
    int sign_y = (dir_y >= 0.0f) ? 1 : -1;
    bool primary_x = (fabsf(dir_x) >= fabsf(dir_y));
    float ratio = primary_x
        ? (fabsf(dir_x) > 0.0f ? fabsf(dir_y)/fabsf(dir_x) : 0.0f)
        : (fabsf(dir_y) > 0.0f ? fabsf(dir_x)/fabsf(dir_y) : 0.0f);
    float acc = 0.0f, smooth_j = 0.0f, drift = 0.0f;
    int steps = 0;
    while (steps++ < max_steps) {
        seed = seed * 1664525u + 1013904223u;
        float kick = (float)((int)(seed >> 16) % (2*jitter_range+1) - jitter_range);
        smooth_j = smooth_j * 0.97f + kick * 0.03f;
        // Integrate the bias instead of truncating it. Truncating threw the
        // meander away: smoothing this heavily leaves a value whose spread is
        // well under one tile, so the cast rounded it to zero nearly every step
        // and the stream ran dead straight — jitter_range was doing nothing.
        // Accumulating turns that sub-tile bias into a step once it adds up to
        // a whole tile, which is what makes the path wander and keeps it smooth
        // while it does.
        drift += smooth_j;
        int jitter = (int)drift;
        drift -= (float)jitter;
        if (primary_x) {
            rx += sign_x;
            if (!march_primary(&rx, MAP_WIDTH, wrapx())) break;
            acc += ratio; int sec = (int)acc; acc -= sec;
            ry += sign_y * sec + jitter;
            march_secondary(&ry, MAP_HEIGHT, wrapy());
        } else {
            ry += sign_y;
            if (!march_primary(&ry, MAP_HEIGHT, wrapy())) break;
            acc += ratio; int sec = (int)acc; acc -= sec;
            rx += sign_x * sec + jitter;
            march_secondary(&rx, MAP_WIDTH, wrapx());
        }
        paint_stream_brush(map, rx, ry, brush_r, guard_cx, guard_cy, guard_r, target, place);
        // Only where the stream actually laid something down: a point out on
        // bare grass is no use as a junction.
        if (trace && (steps % 10) == 0 && in_bounds(rx, ry) && map->tiles[ry][rx] == place)
            trace->push_back({ rx, ry });
    }
}

// March the ocean river as a single meandering channel, then fan it into
// 2-4 branches (delta) as it nears the ocean coast, whichever edge that is.
static void generate_delta_river(Tilemap* map, int sx, int sy,
                                  float dir_x, float dir_y,
                                  unsigned int seed, int ocean_side,
                                  int guard_cx, int guard_cy, int guard_r,
                                  int brush_r, int jitter_range)
{
    const float PI = 3.14159265f;
    unsigned int s = seed;

    // How far short of the ocean edge to begin fanning -- random per seed,
    // well before the coast. It used to be a column, which only meant
    // anything with the ocean to the west; the other three sides got a
    // trunk that ran into the sea without ever fanning.
    s = s * 1664525u + 1013904223u;
    int delta_depth = 600 + (int)((s >> 16) % 400); // 600..999

    // --- Phase 1: single meandering river trunk ---
    int rx = sx, ry = sy;
    int sign_x = (dir_x >= 0.0f) ? 1 : -1;
    int sign_y = (dir_y >= 0.0f) ? 1 : -1;
    bool primary_x = (fabsf(dir_x) >= fabsf(dir_y));
    float ratio = primary_x
        ? (fabsf(dir_x) > 0.0f ? fabsf(dir_y) / fabsf(dir_x) : 0.0f)
        : (fabsf(dir_y) > 0.0f ? fabsf(dir_x) / fabsf(dir_y) : 0.0f);
    float acc = 0.0f;
    float smooth_j = 0.0f;

    for (int step = 0; step < MAP_WIDTH + MAP_HEIGHT; step++) {
        s = s * 1664525u + 1013904223u;
        int range = 2 * jitter_range + 1;
        float kick = (float)((int)(s >> 16) % range - jitter_range);
        smooth_j = smooth_j * 0.97f + kick * 0.03f;
        int jitter = (int)smooth_j;

        if (primary_x) {
            rx += sign_x;
            if (!march_primary(&rx, MAP_WIDTH, wrapx())) { rx -= sign_x; break; }
            acc += ratio;
            int sec = (int)acc; acc -= sec;
            ry += sign_y * sec + jitter;
            march_secondary(&ry, MAP_HEIGHT, wrapy());
        } else {
            ry += sign_y;
            if (!march_primary(&ry, MAP_HEIGHT, wrapy())) { ry -= sign_y; break; }
            acc += ratio;
            int sec = (int)acc; acc -= sec;
            rx += sign_x * sec + jitter;
            march_secondary(&rx, MAP_WIDTH, wrapx());
        }

        paint_river_brush(map, rx, ry, brush_r, guard_cx, guard_cy, guard_r);

        int to_sea;
        switch (ocean_side) {
            case 0:  to_sea = rx;                  break;
            case 1:  to_sea = MAP_WIDTH  - 1 - rx; break;
            case 2:  to_sea = ry;                  break;
            default: to_sea = MAP_HEIGHT - 1 - ry; break;
        }
        if (to_sea <= delta_depth) break; // trunk done, start fanning
    }

    // --- Phase 2: fan into delta branches from (rx, ry) ---
    s = s * 1664525u + 1013904223u;
    int num_branches = 2 + (int)((s >> 16) % 3); // 2..4

    s = s * 1664525u + 1013904223u;
    float base_angle = atan2f(dir_y, dir_x);
    // Half-spread: 20°..39° so branches diverge visibly without going vertical
    float spread = (20.0f + (float)((s >> 16) % 20)) * PI / 180.0f;

    for (int b = 0; b < num_branches; b++) {
        // t goes -1..+1 across branches, giving symmetric fan
        float t = (num_branches <= 1) ? 0.0f
                : (float)b / (num_branches - 1) * 2.0f - 1.0f;
        float bangle = base_angle + t * spread;
        float bdx = cosf(bangle);
        float bdy = sinf(bangle);
        s = s * 1664525u + 1013904223u;
        march_river(map, rx, ry, bdx, bdy,
                    s, guard_cx, guard_cy, guard_r,
                    brush_r, MAP_WIDTH + MAP_HEIGHT, jitter_range, 1);
    }
}

// Tiles within this radius of center are generated in phase1.
// Outside is handled by phase2 on a background thread.
#define PHASE_RADIUS 500

// The south wall was once the only part of a plateau the art painted — its other
// three sides a rim on the plateau's own edge tiles — so this id was the whole
// question of "is there rock here", and the passes that run after the wall is
// laid have to leave it alone.
static inline bool cliff_is_south_face(int t) {
    return t >= TILE_CLIFF_EDGE_1 && t <= TILE_CLIFF_EDGE_5;
}

// The elevation the contour asks for, before it is cleaned up, and one scratch
// grid for the cleanup. Both are the size of the map and neither outlives
// generation, but generation runs once and off the main thread, so they live
// here rather than on a stack that has to carry them.
static unsigned char s_cliff_elev[MAP_HEIGHT][MAP_WIDTH];

// Fill s_cliff_near: every tile within CLIFF_NEAR (Chebyshev) of a plateau top
// or a drawn face. Two separable passes rather than a 5x5 stamp per tile.
static bool cliff_bars_overlay(int x, int y);
static void build_cliff_near(void) {
    static uint8_t row_hit[MAP_HEIGHT][MAP_WIDTH];
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++) {
            uint8_t hit = 0;
            for (int dx = -CLIFF_NEAR; dx <= CLIFF_NEAR && !hit; dx++) {
                int nx = x + dx, ny = y;
                if (!in_world(&nx, &ny)) continue;
                if (s_cliff_elev[ny][nx] || tilemap_face_at(nx, ny)) hit = 1;
            }
            row_hit[y][x] = hit;
        }
    for (int y = 0; y < MAP_HEIGHT; y++)
        for (int x = 0; x < MAP_WIDTH; x++) {
            uint8_t hit = 0;
            for (int dy = -CLIFF_NEAR; dy <= CLIFF_NEAR && !hit; dy++) {
                int nx = x, ny = y + dy;
                if (!in_world(&nx, &ny)) continue;
                if (row_hit[ny][nx]) hit = 1;
            }
            s_cliff_near[y][x] = hit;
        }
}
static unsigned char s_cliff_scratch[MAP_HEIGHT][MAP_WIDTH];
// The cave pass, counted: mountains walked, those with a sealed top (the
// only ones that roll), those that got a cave. For the census.
static int s_cave_seen = 0, s_cave_sealed = 0, s_cave_placed = 0;
static long s_cave_sealed_tiles = 0, s_cave_placed_tiles = 0;   // their raised tiles, for the mean size
// Which levels' walls close a tile, one bit per level: every tile an island
// put rock or line on. Worked out once, when the world is built, because
// every later pass and every frame drawn wants it.
//
// The top bit says something else, on the tiles of a plateau rather than its
// walls: the feet cannot walk up here from the flat. A plateau is closed at
// tile level by construction, but the ground is closed per pixel, and where a
// flank's foot meets the next lobe's back line inside one wall tile there is
// often a way through. Those stay as they are -- a way up on foot -- and the
// library says of each landform whether it has one (Island::open). The cave
// pass reads the bit: a cave carries the player between elevations, and a
// mountain whose every top can be walked onto needs none. Every reader of
// the wall bits masks them out, so the top bit rides along untouched.
static unsigned char s_cliff_face[MAP_HEIGHT][MAP_WIDTH];
static const unsigned char CLIFF_FACE_SEALED = 1 << 7;

// Where the highland lies: a field whose level sets put the islands where a
// range would be. It orders the placement below and nothing else -- no
// outline is cut from it any more. The grids divide the map so the lattice
// closes on the joined axis and the field is the same continuous thing
// across the seam as anywhere else.
static const int CLIFF_HIGH_G   = 60;   // how far apart the plateau country lies
static const int CLIFF_ROUGH_G  = 10;   // and the scale of the bites out of its edge
static const float CLIFF_ROUGH_AMP = 1.00f;  // how deep they bite
static const int CLIFF_GRAIN_G  = 6;
static_assert(MAP_WIDTH % CLIFF_HIGH_G == 0 && MAP_WIDTH % CLIFF_ROUGH_G == 0 && MAP_WIDTH % CLIFF_GRAIN_G == 0 &&
              MAP_HEIGHT % CLIFF_HIGH_G == 0 && MAP_HEIGHT % CLIFF_ROUGH_G == 0 && MAP_HEIGHT % CLIFF_GRAIN_G == 0,
              "the cliff noise grids must divide the map, or the field tears at the seam");
static const float CLIFF_GRAIN_AMP = 0.30f;
static const int CLIFF_LEVELS   = 3;    // besides the ground itself
static const float CLIFF_PEAK_LIFT = 9000.0f; // how much the range gathers to its peak

// How much of the eligible ground each level covers. Each is a good deal
// smaller than the one below, so the levels read as a hill rather than as a
// wedding cake, and the top one is rare enough to be worth climbing.
static const float CLIFF_LEVEL_PCT[CLIFF_LEVELS + 1] = { 0.0f, 0.22f, 0.10f, 0.035f };

// How many cave systems a world should hold: the cave rows of DUNGEON_KINDS
// add up to about this many. See the cave pass in the dungeon placement.
static const int CAVE_SYSTEMS_TARGET = 360;

// The elevated ground is a library of islands, stamped whole.
//
// Every one of them is made of the sprites of Mother 1's three island
// drawings (art/cliffs/islands/), and made of them the way she made the
// drawings: every 2x2 block of sprites in an island is a block one of the
// drawings contains, so every sprite, every seam and every corner is hers,
// pixel for pixel. The shapes are new -- tools/gen_islands.py grows them
// from the blocks -- and there are hundreds, no two alike. See islands.inc
// for the form of the library.
//
// Nothing about a hill is drawn by rule any more. A rule reads a shape and
// picks a piece for each tile, and no reading of the shape says which piece:
// the band's rock has a phase, its ends are caps, a side is a strip of
// pieces that go in one order, and a rule that got any of that wrong showed
// it at the seam. The island carries its own pieces, and the map carries,
// per tile, which cell of the sheet the island put there.
#include "islands.inc"
static unsigned short s_island_cell[MAP_HEIGHT][MAP_WIDTH];   // 0: nothing drawn
static int s_island_count = 0;                                 // islands stamped, all levels
// Which mountain a tile's wall or top belongs to (1 + its level-1 island's
// index; storeys take their base's), and each mountain's ore -- the Material
// of its cave, -1 for none -- so src/cliff_paint.cpp can colour it.
static unsigned short s_island_id[MAP_HEIGHT][MAP_WIDTH];      // 0: no mountain
static signed char s_island_mat[1 << 16];
static void cliff_paint_invalidate(void);                     // src/cliff_paint.inc
static void cliff_paint_load(SDL_Surface* rgba);
static int s_island_sealed_count = 0;                          // mountains with a top no foot can reach
static long s_island_sealed_tiles = 0;                         // their raised tiles, all together
// What each mountain added to the three counts above, by its id, so that one
// taken away again (remove_island_at) takes exactly that with it.
static struct { unsigned short stamps, sealed; int sealed_tiles; } s_island_tally[1 << 16];

// The cave entrances, one set per Material, from
// art/structures/cave_entrance.aseprite, stamped by gen_cave_entrances.py
// (its ROW0 must agree with CAVE_ENT_ROW0):
//   rows ROW0..ROW0+1, cols 3m..3m+2  material m's mouth: a ring of boulders
//                                     round a dark opening, drawn over the
//                                     foot of a south wall
//   row  ROW0+2,       col m          material m's ladder hole, for a cave on
//                                     flat ground or a storey top
// Every material is the same drawing in its own rock, so one silhouette (and
// one set of jamb collision bits) serves all seven. The cells double as
// overlay ids (the sheet's ids, as sheet_cell() below numbers them): the base
// pass paints a mouth after the cliff, so the wall shows round the mound.
static const int CAVE_ENT_ROW0 = 12;
static const int CAVE_MOUTH_W = 3, CAVE_MOUTH_H = 2;
// How far into the opening tile the feet may walk, in art rows: a little way
// into the dark of the arch (cave_entrance_design.py: the interior's arch,
// its opening running to the bottom row), as far as the old mouth's
// checkered floor let them.
static const int CAVE_MOUTH_FLOOR_AY = 9;
// The mouth is drawn this many art rows above its cells, so it sits up on the
// cliff face rather than at its foot. The draw, the walk-in stop and the
// jambs' collision all apply it; CAVE_MOUTH_FLOOR_AY is in the sprite's rows.
static const int CAVE_MOUTH_LIFT_AY = 5;
static constexpr int cave_mouth_cell(int dx, int dy, int mat = 0) {
    return TILE_TOWN0_BASE + (CAVE_ENT_ROW0 + dy) * TOWN0_SHEET_COLS + (CAVE_MOUTH_W * mat + dx);
}
static constexpr int cave_ladder_cell(int mat) {
    return TILE_TOWN0_BASE + (CAVE_ENT_ROW0 + CAVE_MOUTH_H) * TOWN0_SHEET_COLS + mat;
}
// Where in its mouth a cell sits, whatever its material; false if it is not
// a mouth cell at all.
static inline bool cave_mouth_pos(int id, int* dx, int* dy) {
    int rel = id - TILE_TOWN0_BASE;
    if (rel < 0) return false;
    int row = rel / TOWN0_SHEET_COLS - CAVE_ENT_ROW0, col = rel % TOWN0_SHEET_COLS;
    if (row < 0 || row >= CAVE_MOUTH_H || col >= CAVE_MOUTH_W * MAT_COUNT) return false;
    *dx = col % CAVE_MOUTH_W; *dy = row;
    return true;
}
static inline bool is_cave_mouth_cell(int id) { int dx, dy; return cave_mouth_pos(id, &dx, &dy); }
static inline bool is_cave_opening_cell(int id) {
    int dx, dy;
    return cave_mouth_pos(id, &dx, &dy) && dx == 1 && dy == CAVE_MOUTH_H - 1;
}
static inline bool is_cave_ladder_cell(int id) {
    return id >= cave_ladder_cell(0) && id < cave_ladder_cell(MAT_COUNT);
}

static_assert(CLIFF_LEVELS < 7, "the wall bits must leave the sealed bit free");

// Open ground kept round every island, beyond the tile of margin the island
// carries itself, so that islands never touch and each is a distinct thing.
// The least of it, and then up to ISLAND_GAP_VARY more, rolled per island:
// one fixed gap packs islands of a size into rows and columns, which reads
// as a lattice from any distance. A storey's walls stand ISLAND_STOREY_GAP
// tiles of open top away from anything the island below has drawn: its rim,
// its line, another storey. Without that a storey's back line lands straight
// above the parent's front, and between the line and the teeth of the front
// there is a strip of ground a few pixels tall -- drawn, visibly walkable,
// and too thin for the feet. The drawings never put two walls that close;
// only the stamping could, so it may not.
static const int ISLAND_GAP        = 2;
static const int ISLAND_GAP_VARY   = 5;
static const int ISLAND_STOREY_GAP = 1;
// Anchors within ISLAND_DENSE_R grid steps (4 tiles each) count towards how
// crowded an anchor's country is, which picks the size class it rolls. No
// library entry is placed twice with anchors closer than ISLAND_REPEAT_R tiles.
static const int ISLAND_DENSE_R    = 8;
static const int ISLAND_REPEAT_R   = 64;
// The anchors, most crowded first, roll large up to ISLAND_LARGE_PCT of the
// order, medium up to ISLAND_MEDIUM_PCT, small after. An anchor tries up to
// ISLAND_TRIES entries of its class, least used first, before it is passed over.
static const int ISLAND_LARGE_PCT  = 15;
static const int ISLAND_MEDIUM_PCT = 50;
static const int ISLAND_TRIES      = 4;

// Whether a storey's drawn cell may stand at (x, y): the tile and every tile
// within ISLAND_STOREY_GAP of it is open top of the level below, by `clear`.
template <class Clear>
static bool storey_cell_stands(int x, int y, Clear clear) {
    for (int dy = -ISLAND_STOREY_GAP; dy <= ISLAND_STOREY_GAP; dy++)
        for (int dx = -ISLAND_STOREY_GAP; dx <= ISLAND_STOREY_GAP; dx++)
            if (!clear(x + dx, y + dy)) return false;
    return true;
}

// The five biomes the majority vote is taken over, and a tile's place in that
// list. Order is load-bearing: ties are broken towards the earlier entry, so
// this is the order the old inner loop searched in and it has to stay that way.
static const int BIOME_TILES[] = {
    TILE_GRASS, TILE_SAND, TILE_SNOW, TILE_WASTELAND, TILE_MEADOW
};
static const int NB = (int)(sizeof(BIOME_TILES) / sizeof(BIOME_TILES[0]));

static inline int biome_index(int t) {
    switch (t) {
        case TILE_GRASS:     return 0;
        case TILE_SAND:      return 1;
        case TILE_SNOW:      return 2;
        case TILE_WASTELAND: return 3;
        case TILE_MEADOW:    return 4;
        default:             return -1;
    }
}

// Dissolve biome patches too small to read, by giving every biome tile the
// commonest biome in the 7x7 around it, `passes` times over. Returns false if
// generation was cancelled part way.
//
// One function where there were two identical copies of the loop, differing
// only in how many passes they ran.
//
// The window is carried rather than gathered. Counting all forty-nine cells per
// tile, which is what this did, is a hundred and fifty operations to answer a
// question whose answer at the next tile along differs by two columns of seven
// — and at seventeen passes over nine million tiles that came to a fifth of the
// whole world build, twice. Instead each column keeps a running count over the
// rows in the window, and a running total slides along the row: a tile costs
// ten operations and a row costs two rows of column updates.
//
// The one thing that must not be lost is that this is a *sequential* filter.
// Each tile is decided from a window that already contains the new values of
// the tiles behind it — the pass reads and writes one grid. Gathering the
// counts from a copy of the grid instead is the obvious way to make this fast
// and it is a different filter: it would give a different world from the same
// seed. Hence the write-back below, which pushes every change straight into the
// column count and the running total, so both describe the grid as it is now
// rather than as it was when the row began.
static bool biome_majority_smooth(Tilemap* map, int passes)
{
    const int R = 3;                       // 7x7 window
    static int colcnt[MAP_WIDTH][NB];      // per column, counts over the window's rows
    static_assert(NB == 5, "colcnt and the count arrays below are sized for five biomes");

    // On the joined axis the filter runs the whole way round and the window
    // reads through the seam; on the hard-border axis it stops a window short
    // of the edge, as it did.
    const bool wx = wrapx(), wy = wrapy();
    const int  y0 = wy ? 0 : R, y1 = wy ? MAP_HEIGHT : MAP_HEIGHT - R;
    const int  x0 = wx ? 0 : R, x1 = wx ? MAP_WIDTH  : MAP_WIDTH  - R;

    for (int pass = 0; pass < passes; pass++) {
        if (s_gen_cancel) return false;

        memset(colcnt, 0, sizeof colcnt);
        for (int dy = -R; dy <= R; dy++) {
            int yy = wy ? wrap_y(y0 + dy) : y0 + dy;
            for (int x = 0; x < MAP_WIDTH; x++) {
                int b = biome_index(map->tiles[yy][x]);
                if (b >= 0) colcnt[x][b]++;
            }
        }

        for (int y = y0; y < y1; y++) {
            if (y > y0) {
                // The window drops the row above it and gains the row below.
                int oy = wy ? wrap_y(y - R - 1) : y - R - 1;
                int ny = wy ? wrap_y(y + R)     : y + R;
                for (int x = 0; x < MAP_WIDTH; x++) {
                    int o = biome_index(map->tiles[oy][x]);
                    if (o >= 0) colcnt[x][o]--;
                    int n = biome_index(map->tiles[ny][x]);
                    if (n >= 0) colcnt[x][n]++;
                }
            }

            int total[NB] = { 0, 0, 0, 0, 0 };
            for (int dx = -R; dx <= R; dx++) {
                int c = wx ? wrap_x(x0 + dx) : x0 + dx;
                for (int b = 0; b < NB; b++) total[b] += colcnt[c][b];
            }

            for (int x = x0; x < x1; x++) {
                if (x > x0) {
                    int oc = wx ? wrap_x(x - R - 1) : x - R - 1;
                    int nc = wx ? wrap_x(x + R)     : x + R;
                    for (int b = 0; b < NB; b++) {
                        total[b] -= colcnt[oc][b];
                        total[b] += colcnt[nc][b];
                    }
                }

                int cur = map->tiles[y][x];
                int cb  = biome_index(cur);
                if (cb < 0) continue;

                int best = 0;
                for (int b = 1; b < NB; b++)
                    if (total[b] > total[best]) best = b;

                if (best != cb) {
                    map->tiles[y][x] = BIOME_TILES[best];
                    colcnt[x][cb]--;  colcnt[x][best]++;
                    total[cb]--;      total[best]++;
                }
            }
        }
    }
    return true;
}

// Smooth value noise, with the two axes scaled apart. Sampling on a grid longer
// across than down stretches the field the same way, and a stretched field has
// level sets that run east-west — which is the whole trick the ridges rest on.
//
// Smoothstepped rather than straight bilinear: the linear form creases along
// every grid line, and a crease in the field is a kink in the ridge drawn from
// it.
static float cliff_value_noise(int px, int py, int gw, int gh, int s)
{
    int gx = px / gw, gy = py / gh;
    float fx = (float)(px % gw) / gw;
    float fy = (float)(py % gh) / gh;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    // The lattice closes on the joined axis: the grid divides the map there,
    // and the column past the last is the first.
    int gx1 = gx + 1, gy1 = gy + 1;
    if (wrapx() && gx1 * gw >= MAP_WIDTH)  gx1 = 0;
    if (wrapy() && gy1 * gh >= MAP_HEIGHT) gy1 = 0;
    float n00 = (float)tile_noise(gx,  gy,  s), n10 = (float)tile_noise(gx1, gy,  s);
    float n01 = (float)tile_noise(gx,  gy1, s), n11 = (float)tile_noise(gx1, gy1, s);
    float top = n00 + fx * (n10 - n00);
    float bot = n01 + fx * (n11 - n01);
    return top + fy * (bot - top);
}

// Which islands can stand on which, and where: storey j sits on island i
// at offset (ox, oy) when every cell j draws lands on a tile of i's first
// level where i draws nothing, with ISLAND_STOREY_GAP of the same all round
// it. Few islands can carry another -- the drawings' plateaus are small -- so
// this is worked out once, over the library, and the placement looks the
// answer up rather than rolling for it.
static const int STOREY_OPTS_CAP = 1 << 14;
static int  s_storey_start[ISLAND_COUNT + 1];
static int  s_storey_j[STOREY_OPTS_CAP], s_storey_ox[STOREY_OPTS_CAP], s_storey_oy[STOREY_OPTS_CAP];
static bool s_storey_built = false;

static void build_storey_table(void) {
    if (s_storey_built) return;
    int n = 0;
    for (int i = 0; i < ISLAND_COUNT; i++) {
        s_storey_start[i] = n;
        const Island& P = ISLANDS[i];
        for (int j = 0; j < ISLAND_COUNT && n < STOREY_OPTS_CAP; j++) {
            const Island& S = ISLANDS[j];
            if (S.w > P.w || S.h > P.h) continue;
            for (int oy = 0; oy <= P.h - S.h && n < STOREY_OPTS_CAP; oy++)
                for (int ox = 0; ox <= P.w - S.w && n < STOREY_OPTS_CAP; ox++) {
                    auto open_top = [&](int px, int py) {
                        return px >= 0 && py >= 0 && px < P.w && py < P.h &&
                               P.level[py * P.w + px] == 1 && !P.cells[py * P.w + px];
                    };
                    bool ok = true;
                    for (int y = 0; y < S.h && ok; y++)
                        for (int x = 0; x < S.w && ok; x++) {
                            if (!S.cells[y * S.w + x]) continue;
                            if (!storey_cell_stands(ox + x, oy + y, open_top)) ok = false;
                        }
                    if (ok) { s_storey_j[n] = j; s_storey_ox[n] = ox; s_storey_oy[n] = oy; n++; }
                }
        }
    }
    s_storey_start[ISLAND_COUNT] = n;
    s_storey_built = true;
}

static void place_cliffs(Tilemap* map, unsigned int seed,
                         int cx, int cy, int hw,
                         int min_r2, int max_r2)
{
    build_storey_table();
    int max_r = (int)sqrtf((float)max_r2) + 1;
    // The window: a row short of each hard border, and the whole of the joined
    // axis, where the border is no border and every pass below reads through
    // the seam with inwin().
    int y_lo = wrapy() ? 0          : ((cy - max_r > 1)            ? cy - max_r : 1);
    int y_hi = wrapy() ? MAP_HEIGHT : ((cy + max_r < MAP_HEIGHT-1) ? cy + max_r : MAP_HEIGHT - 1);
    int x_lo = wrapx() ? 0          : ((cx - max_r > 1)            ? cx - max_r : 1);
    int x_hi = wrapx() ? MAP_WIDTH  : ((cx + max_r < MAP_WIDTH-1)  ? cx + max_r : MAP_WIDTH  - 1);

    // The whole grids, not the window: a world rebuilt with the other axis
    // joined would otherwise keep the last world's border rows.
    memset(s_cliff_elev, 0, sizeof s_cliff_elev);
    memset(s_cliff_face, 0, sizeof s_cliff_face);
    memset(s_island_cell, 0, sizeof s_island_cell);
    memset(s_island_id, 0, sizeof s_island_id);
    memset(s_island_mat, -1, sizeof s_island_mat);
    cliff_paint_invalidate();

    auto inwin = [&](int* px, int* py) -> bool {
        if (wrapx()) *px = wrap_x(*px); else if (*px < x_lo || *px >= x_hi) return false;
        if (wrapy()) *py = wrap_y(*py); else if (*py < y_lo || *py >= y_hi) return false;
        return true;
    };

    auto eligible = [&](int px, int py) {
        int ddx = px - cx, ddy = py - cy;
        int r2  = ddx*ddx + ddy*ddy;
        if (r2 < min_r2 || r2 >= max_r2 || r2 <= hw*hw) return false;
        if (water_keepout[py][px]) return false;
        int b = map->tiles[py][px];
        return b == TILE_GRASS || b == TILE_SNOW || b == TILE_WASTELAND;
    };
    auto field = [&](int px, int py) {
        float base  = cliff_value_noise(px, py, CLIFF_HIGH_G,  CLIFF_HIGH_G,
                                        (int)seed ^ 0xC11F);
        float rough = cliff_value_noise(px, py, CLIFF_ROUGH_G, CLIFF_ROUGH_G,
                                        (int)seed ^ 0x5EED);
        float grain = cliff_value_noise(px, py, CLIFF_GRAIN_G, CLIFF_GRAIN_G,
                                        (int)seed ^ 0x9A17);
        float proj = (((float)px - s_cliff_ref_x) * s_cliff_dir_x +
                      ((float)py - s_cliff_ref_y) * s_cliff_dir_y) / s_cliff_dir_len;
        if (proj < 0.0f) proj = 0.0f;
        if (proj > 1.0f) proj = 1.0f;
        return base + CLIFF_ROUGH_AMP * (rough - 16384.0f)
                    + CLIFF_GRAIN_AMP * (grain - 16384.0f) + proj * CLIFF_PEAK_LIFT;
    };
    auto hash = [&](unsigned int a, unsigned int b, unsigned int c) -> unsigned int {
        unsigned int h = seed ^ (a * 0x9E3779B9u) ^ (b * 0x85EBCA6Bu) ^ (c * 0xC2B2AE35u);
        h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
        return h;
    };

    // How much ground there is to cover, sampled: the budgets are shares of it.
    GEN_STAGE(map, "cliff: stamp islands");
    long elig = 0;
    for (int py = y_lo; py < y_hi; py += 4)
        for (int px = x_lo; px < x_hi; px += 4)
            if (eligible(px, py)) elig++;
    elig *= 16;
    if (elig < 64 * 16) return;

    // An island fits at (ax, ay) -- its top-left tile -- on level L when the
    // whole of its box plus the gap is eligible ground with nothing drawn on
    // it, standing at the height the level is built on.
    auto fits = [&](const Island& I, int ax, int ay, int L, int gap) -> bool {
        for (int y = -gap; y < I.h + gap; y++)
            for (int x = -gap; x < I.w + gap; x++) {
                int px = ax + x, py = ay + y;
                if (!inwin(&px, &py)) return false;
                if (!eligible(px, py)) return false;
                bool own = y >= 0 && x >= 0 && y < I.h && x < I.w && I.cells[y * I.w + x];
                if (L == 1) {
                    // open country all round, with nothing drawn on it
                    if (s_island_cell[py][px] || s_cliff_elev[py][px] != 0) return false;
                } else {
                    // A storey's walls stand on the top below, where the
                    // island below drew nothing, and keep ISLAND_STOREY_GAP
                    // of that open top round them. Its own ground -- the
                    // margin it carries and the gap -- asks nothing more: the
                    // stamp writes only drawn cells, so the island below
                    // keeps its rim under the storey's margin, and the
                    // plateaus of the drawings are too small to hold a
                    // storey any other way.
                    if (own && !storey_cell_stands(px, py, [&](int qx, int qy) {
                            if (!inwin(&qx, &qy)) return false;
                            return !s_island_cell[qy][qx] && s_cliff_elev[qy][qx] == L - 1;
                        })) return false;
                }
            }
        return true;
    };
    // mountain_tiles is the raised area of the mountain this stamp belongs
    // to: the island's own top, or for a storey the top of the island it
    // stands on. The cave pass weighs a mountain's chance by it.
    auto stamp = [&](const Island& I, int ax, int ay, int L, int mountain_tiles, int id) {
        bool under_sealed = false;     // standing on a top already sealed
        s_island_tally[id].stamps++;
        for (int y = 0; y < I.h; y++)
            for (int x = 0; x < I.w; x++) {
                int px = ax + x, py = ay + y;
                if (!inwin(&px, &py)) continue;
                int c = I.cells[y * I.w + x];
                if (c || I.level[y * I.w + x]) s_island_id[py][px] = (unsigned short)id;
                if (c) {
                    s_island_cell[py][px] = (unsigned short)c;
                    // Nothing stands on a wall or in the scree at its foot:
                    // a tree set there earlier would be drawn over the rock.
                    map->overlay[py][px] = 0;
                    // Rock and line close the ground; the low bit of the face
                    // mask says so per level, and is what tilemap_face_at()
                    // and the walkability tests read. Scree draws and closes
                    // nothing: grains on open ground, to be walked among.
                    if (ISLAND_KIND[c]) {
                        s_cliff_face[py][px] |= (unsigned char)(1 << (L - 1));
                        // Nor on the tile under rock or line: a tree's crown
                        // rises into the tile above its own and would cover
                        // the foot of the wall or the line.
                        int bx = px, by = py + 1;
                        if (inwin(&bx, &by)) map->overlay[by][bx] = 0;
                    }
                }
                // A landform carries its own storeys: a tile's level is how
                // many heights it stands above the ground the landform is on.
                int lv = I.level[y * I.w + x];
                if (lv) {
                    int e = L - 1 + lv;
                    s_cliff_elev[py][px] = (unsigned char)(e > CLIFF_LEVELS ? CLIFF_LEVELS : e);
                    // A top the feet cannot reach from the flat is sealed, and
                    // the cave pass wants to know per mountain. A storey on an
                    // open top seals one; on a sealed top it adds nothing.
                    if (s_cliff_face[py][px] & CLIFF_FACE_SEALED) under_sealed = true;
                    if (!I.open) s_cliff_face[py][px] |= CLIFF_FACE_SEALED;
                }
            }
        if (!I.open && !under_sealed) {
            s_island_sealed_count++;
            s_island_sealed_tiles += mountain_tiles;
            s_island_tally[id].sealed++;
            s_island_tally[id].sealed_tiles += mountain_tiles;
        }
    };

    // Level 1: anchors on a coarse grid over the window, taken in the order
    // of the field, highest first, so the islands gather where the range is
    // and thin out away from it. Each anchor rolls an island from the
    // library, hashed off the seed and the anchor so a world rebuilds the
    // same, and takes it if it fits. Until the level's share of the ground
    // is high, or the anchors run out.
    static int   anc_x[1 << 20], anc_y[1 << 20], anc_i[1 << 20];
    static float anc_s[1 << 20];
    const int ANC_CAP = (int)(sizeof anc_i / sizeof *anc_i);
    int na = 0;
    for (int py = y_lo; py < y_hi && na < ANC_CAP; py += 4)
        for (int px = x_lo; px < x_hi && na < ANC_CAP; px += 4) {
            if (!eligible(px, py)) continue;
            anc_x[na] = px; anc_y[na] = py; anc_i[na] = na;
            // a little hashed jitter, so the order is not a scanline where the field is flat
            anc_s[na] = field(px, py) + (float)(hash((unsigned)px, (unsigned)py, 1u) & 1023u);
            na++;
        }
    std::sort(anc_i, anc_i + na, [&](int a, int b) { return anc_s[a] > anc_s[b]; });

    // How crowded with mountain the country round each anchor is: of the
    // anchors within ISLAND_DENSE_R grid steps, how many are in the upper
    // half of the field order -- the half the islands go on. The class an
    // anchor rolls goes by it, the most crowded country the large landforms,
    // so a range is built of big mountains and the small ones scatter where
    // it thins out. By the field alone, its rough and grain noise left large
    // and small interleaved anchor by anchor.
    const int gw = (x_hi - x_lo + 3) / 4 + 1, gh = (y_hi - y_lo + 3) / 4 + 1;
    static int dense_sum[(MAP_HEIGHT / 4 + 2) * (MAP_WIDTH / 4 + 2)];
    static int anc_d[1 << 20];
    memset(dense_sum, 0, sizeof(int) * gw * gh);
    auto cell = [&](int gx, int gy) -> int& { return dense_sum[gy * gw + gx]; };
    for (int k = 0; k < na / 2; k++) {
        int a = anc_i[k];
        cell((anc_x[a] - x_lo) / 4 + 1, (anc_y[a] - y_lo) / 4 + 1) = 1;
    }
    for (int gy = 1; gy < gh; gy++)                // summed-area table; row 0 and column 0 stay zero
        for (int gx = 1; gx < gw; gx++)
            cell(gx, gy) += cell(gx - 1, gy) + cell(gx, gy - 1) - cell(gx - 1, gy - 1);
    for (int a = 0; a < na; a++) {
        int gx = (anc_x[a] - x_lo) / 4 + 1, gy = (anc_y[a] - y_lo) / 4 + 1;
        int x0 = std::max(gx - ISLAND_DENSE_R - 1, 0), x1 = std::min(gx + ISLAND_DENSE_R, gw - 1);
        int y0 = std::max(gy - ISLAND_DENSE_R - 1, 0), y1 = std::min(gy + ISLAND_DENSE_R, gh - 1);
        anc_d[a] = cell(x1, y1) - cell(x0, y1) - cell(x1, y0) + cell(x0, y0);
    }
    // ponytail: the sum does not wrap, so a range on a joined seam counts as less crowded there.
    std::stable_sort(anc_i, anc_i + na, [&](int a, int b) { return anc_d[a] > anc_d[b]; });
    const int dmax = na ? std::max(anc_d[anc_i[0]], 1) : 1;

    // Which islands were placed, for the storeys above them to sit on.
    static int placed_x[1 << 16], placed_y[1 << 16], placed_i[1 << 16], placed_id[1 << 16];
    const int PLACED_CAP = (int)(sizeof placed_i / sizeof *placed_i);
    int nplaced = 0;
    s_island_count = 0;
    s_island_sealed_count = 0;
    s_island_sealed_tiles = 0;
    memset(s_island_tally, 0, sizeof s_island_tally);

    // No layout stands within ISLAND_REPEAT_R of itself, either way round
    // (ISLAND_LAYOUT): the placed islands' centres in buckets ISLAND_REPEAT_R
    // wide, a list per bucket. Storeys too.
    const int bw = MAP_WIDTH / ISLAND_REPEAT_R + 1, bh = MAP_HEIGHT / ISLAND_REPEAT_R + 1;
    static int bucket_head[(MAP_HEIGHT / ISLAND_REPEAT_R + 1) * (MAP_WIDTH / ISLAND_REPEAT_R + 1)];
    static int placed_ax[1 << 16], placed_ay[1 << 16], bucket_next[1 << 16];
    for (int b = 0; b < bw * bh; b++) bucket_head[b] = -1;
    auto repeats = [&](int ii, int ax, int ay) -> bool {
        ax = wrapx() ? wrap_x(ax) : ax;
        ay = wrapy() ? wrap_y(ay) : ay;
        int bx = ax / ISLAND_REPEAT_R, by = ay / ISLAND_REPEAT_R;
        for (int qy = by - 1; qy <= by + 1; qy++)
            for (int qx = bx - 1; qx <= bx + 1; qx++) {
                // ponytail: buckets do not wrap, so a repeat straddling a joined seam goes unseen.
                if (qx < 0 || qy < 0 || qx >= bw || qy >= bh) continue;
                for (int j = bucket_head[qy * bw + qx]; j >= 0; j = bucket_next[j]) {
                    if (ISLAND_LAYOUT[placed_i[j]] != ISLAND_LAYOUT[ii]) continue;
                    int dx = placed_ax[j] - ax, dy = placed_ay[j] - ay;
                    if (dx * dx + dy * dy < ISLAND_REPEAT_R * ISLAND_REPEAT_R) return true;
                }
            }
        return false;
    };
    // Every island placed is recorded, and its centre bucketed for repeats().
    auto record = [&](int ii, int tx, int ty) {
        if (nplaced >= PLACED_CAP) return;
        int mx = tx + ISLANDS[ii].w / 2, my = ty + ISLANDS[ii].h / 2;
        mx = wrapx() ? wrap_x(mx) : std::min(std::max(mx, 0), MAP_WIDTH - 1);
        my = wrapy() ? wrap_y(my) : std::min(std::max(my, 0), MAP_HEIGHT - 1);
        placed_x[nplaced] = tx; placed_y[nplaced] = ty; placed_i[nplaced] = ii;
        placed_ax[nplaced] = mx; placed_ay[nplaced] = my;
        int b = (my / ISLAND_REPEAT_R) * bw + mx / ISLAND_REPEAT_R;
        bucket_next[nplaced] = bucket_head[b];
        bucket_head[b] = nplaced;
        nplaced++;
    };
    // How often each entry has been placed: an anchor takes the least used
    // of its class, so every island in the library gets its turn.
    static int uses[ISLAND_COUNT];
    memset(uses, 0, sizeof uses);
    static int placed_gap[1 << 16];

    long high = 0, want = (long)(CLIFF_LEVEL_PCT[1] * (float)elig);
    // The library is sorted largest first, in three classes. The anchors
    // are sorted by how crowded their country is: the top of the order
    // rolls the large landforms, the middle the medium, the rest the small.
    // Of its class an anchor tries the least used entries first, the hash
    // breaking ties, skipping any whose layout already stands nearby. The
    // open ground it keeps round itself goes by the same crowding: tight in
    // the range, wider where the range thins out, a tile either way hashed.
    for (int k = 0; k < na && high < want; k++) {
        int a = anc_i[k];
        int ax = anc_x[a], ay = anc_y[a];
        unsigned int h = hash((unsigned)ax, (unsigned)ay, 2u);
        int lo, hi;
        if      (k < na * ISLAND_LARGE_PCT  / 100 && ISLAND_LARGE0  > 0)              { lo = 0;              hi = ISLAND_LARGE0; }
        else if (k < na * ISLAND_MEDIUM_PCT / 100 && ISLAND_MEDIUM0 > ISLAND_LARGE0)  { lo = ISLAND_LARGE0;  hi = ISLAND_MEDIUM0; }
        else                                                                         { lo = ISLAND_MEDIUM0; hi = ISLAND_COUNT; }
        if (hi <= lo) { lo = 0; hi = ISLAND_COUNT; }
        int n = hi - lo, order[ISLAND_COUNT];
        for (int t = 0; t < n; t++) order[t] = lo + (int)((h + (unsigned)t) % (unsigned)n);
        std::stable_sort(order, order + n, [&](int p, int q) { return uses[p] < uses[q]; });
        int jitter = (int)(hash((unsigned)ax, (unsigned)ay, 5u) % 3u) - 1;
        int gap = ISLAND_GAP + (ISLAND_GAP_VARY * (dmax - anc_d[a]) + dmax / 2) / dmax + jitter;
        if (gap < ISLAND_GAP) gap = ISLAND_GAP;
        for (int t = 0, tried = 0; t < n && tried < ISLAND_TRIES; t++) {
            int ii = order[t];
            if (repeats(ii, ax, ay)) continue;
            tried++;
            const Island& I = ISLANDS[ii];
            // the anchor is the island's centre, so a hill sits on its peak
            int tx = ax - I.w / 2, ty = ay - I.h / 2;
            if (!fits(I, tx, ty, 1, gap)) continue;
            if (nplaced >= PLACED_CAP) break;
            stamp(I, tx, ty, 1, I.high_tiles, nplaced + 1);
            placed_id[nplaced] = nplaced + 1;
            high += I.high_tiles;
            s_island_count++;
            uses[ii]++;
            if (nplaced < PLACED_CAP) placed_gap[nplaced] = gap;
            record(ii, tx, ty);
            break;
        }
    }
    // ISLAND_TRACE: every level-1 island placed, as "island entry layout
    // centre_x centre_y gap", and the plateau placed against the budget, for
    // tools to check the classes, the spacing and the repeat distance.
    if (getenv("ISLAND_TRACE")) {
        for (int j = 0; j < nplaced; j++)
            fprintf(stderr, "island %d %d %d %d %d\n", placed_i[j], ISLAND_LAYOUT[placed_i[j]],
                    placed_ax[j], placed_ay[j], placed_gap[j]);
        fprintf(stderr, "high %ld want %ld\n", high, want);
    }

    // The storeys: on each island placed, in the same order, one of the
    // islands that can stand on it, where it can -- see build_storey_table.
    // The tops are already where the range is highest, so the storeys climb
    // toward the peak, and a big island is the one that gets a second
    // height, because only a big top has room for one.
    for (int L = 2; L <= CLIFF_LEVELS; L++) {
        GEN_STAGE(map, "cliff: stamp islands");
        long got = 0, budget = (long)(CLIFF_LEVEL_PCT[L] * (float)elig);
        int last = nplaced;     // the storeys stamped in this pass are not tops for it
        for (int k = 0; k < last && got < budget; k++) {
            int pi = placed_i[k];
            int o0 = s_storey_start[pi], on = s_storey_start[pi + 1] - o0;
            if (!on) continue;
            unsigned int h = hash((unsigned)placed_x[k], (unsigned)placed_y[k], 16u * (unsigned)L);
            for (int t = 0; t < 4 && t < on; t++) {
                int o = o0 + (int)((h + (unsigned)t * 7919u) % (unsigned)on);
                int ii = s_storey_j[o];
                const Island& I = ISLANDS[ii];
                int tx = placed_x[k] + s_storey_ox[o], ty = placed_y[k] + s_storey_oy[o];
                if (repeats(ii, tx + I.w / 2, ty + I.h / 2) || !fits(I, tx, ty, L, 0)) continue;
                if (nplaced >= PLACED_CAP) break;
                stamp(I, tx, ty, L, ISLANDS[pi].high_tiles, placed_id[k]);
                placed_id[nplaced] = placed_id[k];
                got += I.high_tiles;
                s_island_count++;
                record(ii, tx, ty);
                break;
            }
        }
    }

    // A plateau's top is the biome's own ground; all that is written here is
    // how high it stands. The walls are not written to the map at all -- they
    // are drawn over whatever ground they fall on, which is the terrace below.
    static const int snow_c[]  = {0, TILE_CLIFF_SNOW_1,  TILE_CLIFF_SNOW_2,  TILE_CLIFF_SNOW_3};
    static const int waste_c[] = {0, TILE_CLIFF_WASTE_1, TILE_CLIFF_WASTE_2, TILE_CLIFF_WASTE_3};
    static const int plain_c[] = {0, TILE_CLIFF,         TILE_CLIFF_2,       TILE_CLIFF_3};
    for (int py = y_lo; py < y_hi; py++)
        for (int px = x_lo; px < x_hi; px++) {
            int L = s_cliff_elev[py][px];
            if (L <= 0) continue;
            if (L > CLIFF_LEVELS) L = CLIFF_LEVELS;
            int b = map->tiles[py][px];
            if      (b == TILE_SNOW)      map->tiles[py][px] = snow_c[L];
            else if (b == TILE_WASTELAND) map->tiles[py][px] = waste_c[L];
            else                          map->tiles[py][px] = plain_c[L];
        }
}

// Takes away the mountain a tile of which is at (x, y), if one is: the island
// and every storey on it, whole. An island is a drawing stamped whole and
// cannot be cut back to make room, so it stands whole or not at all. Its top
// goes back to the ground it was raised from -- islands form on grass, snow
// and wasteland only (place_cliffs's eligible) -- and the counts the cave pass
// reads lose what it added. For what is laid after the hills and must not be
// closed by one; before the dungeon entrances, which cut caves into them.
static void remove_island_at(Tilemap* map, int x, int y) {
    if (!in_bounds(x, y) || !s_island_id[y][x]) return;
    static int reach = 0;                                   // no island is wider or taller
    if (!reach)
        for (const Island& I : ISLANDS) reach = std::max(reach, std::max(I.w, I.h));
    const int id = s_island_id[y][x];
    for (int py = y - reach; py <= y + reach; py++)
        for (int px = x - reach; px <= x + reach; px++) {
            if (!in_bounds(px, py) || s_island_id[py][px] != id) continue;
            int t = map->tiles[py][px];
            if (s_cliff_elev[py][px])
                map->tiles[py][px] = (t >= TILE_CLIFF_SNOW_1  && t <= TILE_CLIFF_SNOW_5)  ? TILE_SNOW
                                   : (t >= TILE_CLIFF_WASTE_1 && t <= TILE_CLIFF_WASTE_5) ? TILE_WASTELAND
                                   : TILE_GRASS;
            if (map->overlay[py][px] == TILE_GOLD_ORE) map->overlay[py][px] = 0;
            s_island_id[py][px] = s_island_cell[py][px] = 0;
            s_cliff_elev[py][px] = s_cliff_face[py][px] = 0;
        }
    s_island_count        -= s_island_tally[id].stamps;
    s_island_sealed_count -= s_island_tally[id].sealed;
    s_island_sealed_tiles -= s_island_tally[id].sealed_tiles;
    s_island_tally[id] = {};
    cliff_paint_invalidate();
}
// A hill may stand near what is drawn in a town -- in its woods, even -- but
// not on it or against it: a street, a building or a bench with rock on it or
// flush beside it is closed, whatever is drawn there (the user, 2026-10-13:
// natural obstacles "can form near the town but they cant block any buildings
// or roads or any object thats drawn on the tilemap besides trees"). So the
// mountains on a drawn tile or one of the eight round it go.
static void clear_hills_round(Tilemap* map, int x, int y) {
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) remove_island_at(map, x + i, y + j);
}

// A town's ground is a biome: its open ground, and what lies under its woods,
// its buildings and its streets. The starting town is grass; the coastal town
// is meadow (the user, 2026-10-13: "town 1's grass is meadow"). biome_at reads
// this for a town's drawn cells, so its streets take the meadow's trail tones
// and its footprint fringes against the country round it as any biome does.
static const int TOWN_GROUND[3] = { TILE_GRASS, TILE_MEADOW, TILE_SNOW };   // Xuelin stands on the snow

// A town's own ground, [x0, x1) x [y0, y1): what nothing else is laid on and
// no road runs through. The whole footprint, but for Xuelin, whose own is its
// cleared ground -- the country round that is left as it lies, and is the
// country's, roads and props and all.
static void town_box(const TownPlacement& t, int* x0, int* y0, int* x1, int* y1) {
    if (t.index == 2) {
        *x0 = t.x + XUELIN_BOX_X0; *y0 = t.y + XUELIN_BOX_Y0; *x1 = t.x + XUELIN_BOX_X1; *y1 = t.y + XUELIN_BOX_Y1;
        return;
    }
    *x0 = t.x; *y0 = t.y; *x1 = t.x + TOWN_W; *y1 = t.y + TOWN_H;
}

// One cell of a town blueprint onto the map.
// Canvas value encoding: 0=blank, 1=the town's ground, 2=path, 3=hub, 4=water, 5=tree, >=6=sprite.
// filled: the footprint was pre-filled with the placeholder, so a tree needs
// ground put under it.
static void stamp_town_cell(Tilemap* map, int val, int wx, int wy, bool filled, int ground) {
    if (val == 0 || wx < 0 || wy < 0 || wx >= MAP_WIDTH || wy >= MAP_HEIGHT) return;
    int tile = -1;
    if (val == 5) {
        if (filled) map->tiles[wy][wx] = ground;
        // Not under a hill's wall, as no wild tree stands there (the Trees
        // pass): its crown would cover the wall's foot. Asked only of a town
        // laid after the hills -- the starting town is laid before them, when
        // the cliff's arrays still hold the last world's.
        if (!(filled && cliff_bars_overlay(wx, wy))) map->overlay[wy][wx] = TILE_TREE;
        return;
    } else if (val == 6) {
        map->tiles[wy][wx]   = ground;
        map->overlay[wy][wx] = SIGN_CELL;
        return;
    } else if (val == 1) { tile = ground;
    } else if (val == 2) { tile = TILE_PATH;
    } else if (val == 3) { tile = TILE_HUB;
    } else if (val == 4) { tile = TILE_WATER;
    } else if (val >= 6) {
        tile = TILE_TOWN0_BASE + (val - 6);
        // The stone yard wall (Xuelin's square, tools/town2_layout.py YARD):
        // a mark in the overlay, as the catacombs' yard has, the piece picked
        // from its neighbours when drawn (yard_wall_piece).
        if (tile == YARD_WALL_MARK) {
            map->tiles[wy][wx]   = ground;
            map->overlay[wy][wx] = tile;
            return;
        }
        // A cell of a building laid out in the blueprint (the coastal town's)
        // is entrance art: it stands on the ground in the overlay, as the
        // starting town's houses do, so the feet meet it to the pixel and it
        // is drawn over whoever walks behind it.
        if (entrance_art_role(tile) != ART_NONE) {
            map->tiles[wy][wx]   = ground;
            map->overlay[wy][wx] = tile;
            return;
        }
    }
    if (tile < 0) return;
    map->tiles[wy][wx]   = tile;
    map->overlay[wy][wx] = 0;
}

// The coastal town's wharf: its lighthouse, boathouse and fishing shacks on a
// boardwalk over the sea. The one part of the town not fixed in place, since
// the ocean is on a different border in every seed -- and it is that border
// the way out heads for, whatever other water lies nearer. A road goes toward
// it in the town's own road pieces while the ground is dry: Main Street on
// from its end, west or east; North Street on past its end and round a corner
// onto a street going back, north; the mill lane on over South Street, south
// (a street "going back" runs up and to the right at 45 degrees, which is
// straight away from the viewer as the houses are drawn). At the first sea
// tile the road gives way to that border's wharf (TOWN1_WHARF), its deck in
// the same projection and on the same line, the lighthouse at its seaward tip.
//
// The way out is walked here, apart from the laying of it, because the town's
// place is chosen by it too: the shore search walks each candidate over the
// Ocean pass's waterline to see where its wharf would come to lie, and
// stamp_town_pier walks the one chosen over the tiles. `sea` is whichever of
// the two is asking. Returns the steps of road before the first sea tile;
// (jx, jy) is the tile the wharf's joining cell goes on.
template <class Sea>
static int town_pier_walk(int side, int tx, int ty, Sea sea, int* jx, int* jy) {
    const int REACH = 60;                                   // how far the road looks for the sea
    int n = 0;
    if (side <= 1) {
        // Main Street's two rows, straight on from its end cap.
        const int dx = side == 0 ? -1 : 1, y = ty + TOWN1_MAIN_Y;
        int x = tx + (side == 0 ? TOWN1_MAIN_W : TOWN1_MAIN_E);
        for (; n < REACH && in_bounds(x, y) && !sea(x, y + 1); n++) x += dx;
        *jx = x - dx; *jy = y;                              // the deck's slanted end begins on the last dry tile
    } else {
        // A street going back is three cells a row, one tile over per row;
        // k is the x + y of its left cell. It sets out a row past the corner
        // north, and past the crossing south (see stamp_town_pier).
        const int k = tx + ty + (side == 2 ? TOWN1_NORTH_K : TOWN1_SOUTH_K);
        const int dy = side == 2 ? -1 : 1;
        int r = ty + (side == 2 ? TOWN1_NORTH_Y - 1 : TOWN1_SOUTH_Y + 3);
        for (; n < REACH && in_bounds(k - r, r) && !sea(k - r + 1, r); n++) r += dy;
        *jx = k - r; *jy = r;
    }
    return n;
}

// How many of the wharf's floor cells would lie on dry ground with the town at
// (tx, ty): the boardwalk come ashore, which a step or two of at the landing
// is, and a shed's whole bay on a headland beside it is not.
template <class Sea>
static int town_wharf_dry(int side, int tx, int ty, Sea sea) {
    int jx, jy;
    town_pier_walk(side, tx, ty, sea, &jx, &jy);
    const TownWharf& wf = TOWN1_WHARF[side];
    int dry = 0;
    for (int j = 0; j < wf.h; j++)
        for (int i = 0; i < wf.w; i++) {
            int kind = wf.kind[j * wf.w + i];
            if ((kind == 1 || kind == 2) && !sea(jx - wf.join_x + i, jy - wf.join_y + j)) dry++;
        }
    return dry;
}

// With lay false nothing is laid: the hills on the road's way are taken away
// (clear_hills_round), which has to be done before the town's woods go on.
static void stamp_town_pier(Tilemap* map, int tx, int ty, bool lay) {
    const int side = map->ocean_side;                       // 0 west, 1 east, 2 north, 3 south
    auto sea = [&](int x, int y) { return in_bounds(x, y) && map->tiles[y][x] == TILE_WATER; };
    auto clear_woods = [&](int x, int y, int r) {           // no tree within r tiles
        for (int j = -r - 1; j <= r; j++)                   // a row more below: a crown is drawn a tile up
            for (int i = -r; i <= r; i++)
                if (in_bounds(x + i, y - j) && map->overlay[y - j][x + i] == TILE_TREE)
                    map->overlay[y - j][x + i] = 0;
    };
    // Road cells from x along row y, named as tools/town1_layout.py names
    // them: two hex digits each, the sheet's column and row.
    auto put = [&](int x, int y, const char* cells) {
        auto hex = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
        for (; cells[0] && cells[1]; cells += cells[2] ? 3 : 2, x++) {
            if (!in_bounds(x, y)) continue;
            if (!lay) { clear_hills_round(map, x, y); continue; }
            map->tiles[y][x] = TILE_TOWN0_BASE + hex(cells[1]) * TOWN0_SHEET_COLS + hex(cells[0]);
            map->overlay[y][x] = 0;
            clear_woods(x, y, 2);
        }
    };
    int jx, jy;                                             // the tile the wharf's joining cell goes on
    const int steps = town_pier_walk(side, tx, ty, sea, &jx, &jy);
    if (side <= 1) {
        // Main Street's two rows, straight on from its end cap.
        const int dx = side == 0 ? -1 : 1;
        for (int n = 0, x = jx - (steps - 1) * dx; n < steps; n++, x += dx) {
            put(x, jy, "67");
            put(x, jy + 1, "68");
        }
    } else {
        // A street going back is three cells a row, one tile over per row;
        // k is the x + y of its left cell.
        const int y = ty + (side == 2 ? TOWN1_NORTH_Y : TOWN1_SOUTH_Y);
        const int k = jx + jy;
        const int dy = side == 2 ? -1 : 1;
        if (side == 2) {                                    // on west past the cap, and round the corner
            for (int x = k - y + 3; x <= tx + TOWN1_NORTH_CAP; x++) {
                put(x, y, "67");
                put(x, y + 1, "68");
            }
            put(k - y, y, "79 89 99");
            put(k - y - 1, y + 1, "6a 7a 8a 9a");
        } else {                                            // the lane's tee becomes a crossing
            put(k - y - 1, y + 1, "88 ba b7 9a");
            put(k - y - 2, y + 2, "79 89 a8 b8");
        }
        for (int n = 0, r = jy - steps * dy; n < steps; n++, r += dy)
            put(k - r, r, "46 56 66");
    }
    // The wharf itself meets no hill: it begins at the sea, and no island
    // forms within CLIFF_CLEAR of water.
    if (!lay) return;
    const TownWharf& wf = TOWN1_WHARF[side];
    const int ox = jx - wf.join_x, oy = jy - wf.join_y;
    // The lighthouse's door on the sheet (tools/overworld_style.py COAST:
    // 80,180, 6 wide, 11 tall; its bottom row is inked only where the door
    // is, cells 82 and 83 of row 190), as the wharf's art names a cell: the
    // door foot is that cell and the next, opening room 4 until the
    // lighthouse has a room of its own -- the story's keeper stands inside.
    const int LIGHTHOUSE_DOOR = 82 + 190 * TOWN0_SHEET_COLS + 6;
    for (int j = 0; j < wf.h; j++)
        for (int i = 0; i < wf.w; i++) {
            int wx = ox + i, wy = oy + j;
            int cell = wf.cell[j * wf.w + i], kind = wf.kind[j * wf.w + i], art = wf.art[j * wf.w + i];
            if (!in_bounds(wx, wy) || (!cell && !art)) continue;
            bool wet = sea(wx, wy);
            clear_woods(wx, wy, 1);
            if (kind == 3) {
                // The planks' face and posts stand in water, nowhere else. Laid
                // over it -- or in it, closed, where the roof of a shed in
                // front rises into the same tile and takes the overlay: the
                // roof covers only some of the cell, and the rest of the face
                // was a hole in the deck's side.
                if (wet && !art) map->overlay[wy][wx] = TILE_TOWN0_BASE + (cell - 6);
                else if (wet) {
                    map->tiles[wy][wx] = TILE_TOWN0_BASE + (cell - 6);
                    map->coll[wy][wx]  = 1;
                }
            } else if (kind && (wet || art)) {
                map->tiles[wy][wx]   = TILE_TOWN0_BASE + (cell - 6);
                map->overlay[wy][wx] = 0;
                map->coll[wy][wx]    = (kind == 2);         // a sliver of floor; a building closes its own foot
            } else if (kind) {
                // its landward end, over dry ground: laid on it, the ground showing round it
                map->overlay[wy][wx] = TILE_TOWN0_BASE + (cell - 6);
            }
            if (art) map->overlay[wy][wx] = TILE_TOWN0_BASE + (art - 6);
            if (art == LIGHTHOUSE_DOOR && map->num_doors < MAX_INTERIOR_DOORS) {
                map->lighthouse_door = map->num_doors;
                map->doors[map->num_doors++] = { wx, wy, 2, LIGHTHOUSE_ROOM };   // its own room (poi.h)
            }
            // The deck's floor: its most seaward tile is the tip, where the
            // boat is boarded (src/story.cpp, main.cpp).
            if (kind == 1) {
                const BossSite& t = map->wharf_tip;
                bool farther = t.x < 0 || (side == 0 ? wx < t.x : side == 1 ? wx > t.x : side == 2 ? wy < t.y : wy > t.y);
                if (farther) map->wharf_tip = { (short)wx, (short)wy };
            }
        }
}

// Where the world's roads come into a town that has streets, the town at
// (tx, ty): the end of the coastal town's Main Street on its landward side --
// on a west or east sea the other end is the wharf's, on a north or south one
// it is the end nearer the middle of the map. The street is carried on to the
// footprint's edge (stamp_town_blueprint) and the road is met there: (x, y)
// is the first tile outside on the street's upper row, dir the way out, -1
// west or 1 east. False for a town with no streets yet, whose roads still
// stop at the edge of its block wherever they reach it.
static const int TOWN_GATE_RUN = 6;     // tiles of road laid straight out from the gate (the Roads pass)
static bool town_gate(const Tilemap* map, int town_idx, int tx, int ty, int* x, int* y, int* dir) {
    if (town_idx == 2) {
        // Xuelin: the street across its front, out of whichever end looks
        // home, to the edge of its cleared ground -- outside that the country
        // is as it lies, and the road is laid over it from there.
        const bool west = wrap_dx(MAP_WIDTH / 2 - (tx + TOWN_W / 2)) < 0;
        *dir = west ? -1 : 1;
        *x = west ? tx + XUELIN_BOX_X0 - 1 : tx + XUELIN_BOX_X1;
        *y = ty + XUELIN_MAIN_Y;
        return true;
    }
    if (town_idx != 1) return false;
    const int side = map->ocean_side;                       // 0 west, 1 east, 2 north, 3 south
    const bool west = side == 1 || (side >= 2 && tx + TOWN_W / 2 > MAP_WIDTH / 2);
    *dir = west ? -1 : 1;
    *x = west ? tx - 1 : tx + TOWN_W;
    *y = ty + TOWN1_MAIN_Y;
    return true;
}

// Stamp a town blueprint onto the map at tile position (tx, ty).
static void stamp_town_blueprint(Tilemap* map, int town_idx, int tx, int ty) {
    const int (*layout)[TOWN_W] = all_towns[town_idx];

    // No hill on or against anything drawn: every cell of the layout that is
    // not open ground or a tree, and the coastal town's way out to its wharf.
    // Not asked of the starting town, which is laid before the hills are (the
    // arrays still hold the last world's) and has none within its ring.
    if (town_idx != 0) {
        for (int dy = 0; dy < TOWN_H; dy++)
            for (int dx = 0; dx < TOWN_W; dx++)
                if (int v = layout[dy][dx]; v != 0 && v != 1 && v != 5) clear_hills_round(map, tx + dx, ty + dy);
        if (town_idx == 1) stamp_town_pier(map, tx, ty, false);
        // Xuelin's walls and the ground round them, whole: placement chose
        // the site on the understanding that its hills there go.
        if (town_idx == 2) {
            for (int dy = XUELIN_BOX_Y0; dy < XUELIN_BOX_Y1; dy++)
                for (int dx = XUELIN_BOX_X0; dx < XUELIN_BOX_X1; dx++) remove_island_at(map, tx + dx, ty + dy);
        }
        // and the way in: the street out to the gate, and the run of road past it
        int gx, gy, gdir;
        if (town_gate(map, town_idx, tx, ty, &gx, &gy, &gdir))
            for (int k = town_idx == 1 ? -(TOWN_W - TOWN1_MAIN_E) : 0; k < TOWN_GATE_RUN; k++)
                for (int row = 0; row < 2; row++) clear_hills_round(map, gx + k * gdir, gy + row);
    }

    // Where the land stays as it was, the town's open ground and woods giving
    // way to it: the sea under a tree of the coastal town's layout, instead of
    // being filled in, and a hill left standing, with its top and its walls --
    // so no tree of the layout lands on one either.
    static bool wet[TOWN_H][TOWN_W];
    for (int dy = 0; dy < TOWN_H; dy++)
        for (int dx = 0; dx < TOWN_W; dx++) {
            int wx = tx + dx, wy = ty + dy;
            wet[dy][dx] = town_idx != 0 && in_bounds(wx, wy) &&
                          ((town_idx == 1 && layout[dy][dx] == 5 && map->tiles[wy][wx] == TILE_WATER)
                           || s_island_id[wy][wx]);
        }

    // Towns 1 and 2 have no interior yet -- their layout is 0 everywhere, and
    // 0 means "leave biome terrain unchanged", so with nothing pre-filled they
    // stamped as invisible: no marker on the minimap, and open country a road
    // was free to route straight through the middle of, the same as if no
    // town were there at all. Villages avoid this by pre-filling their
    // footprint with a placeholder before their layout goes on top; towns
    // never did. Pre-fill here too, so an undesigned town reads as a town.
    //
    // Town 0 is excluded: it has a real interior, and relies on 0 to leave
    // its round hub ring showing through the square footprint's corners.
    // Pre-filling those corners would paint over the ring it is meant to
    // show.
    //
    // Xuelin pre-fills only within its walls' extent, where its unbuilt lots
    // are: outside that its 0 cells are the country as worldgen left it.
    if (town_idx != 0) {
        const bool x2 = town_idx == 2;
        for (int dy = x2 ? XUELIN_WALL_Y0 : 0; dy < (x2 ? XUELIN_WALL_Y1 : TOWN_H); dy++)
            for (int dx = x2 ? XUELIN_WALL_X0 : 0; dx < (x2 ? XUELIN_WALL_X1 : TOWN_W); dx++) {
                int wx = tx + dx, wy = ty + dy;
                if (wx < 0 || wy < 0 || wx >= MAP_WIDTH || wy >= MAP_HEIGHT || wet[dy][dx]) continue;
                if (x2 && (dx + dy < XUELIN_KW || dx + dy > XUELIN_KE)) continue;    // outside the walls
                map->tiles[wy][wx]   = TILE_BLUEPRINT;
                map->overlay[wy][wx] = 0;
            }
    }

    for (int dy = 0; dy < TOWN_H; dy++)
        for (int dx = 0; dx < TOWN_W; dx++)
            if (!wet[dy][dx]) stamp_town_cell(map, layout[dy][dx], tx + dx, ty + dy, town_idx != 0, TOWN_GROUND[town_idx]);
    if (town_idx == 1) stamp_town_pier(map, tx, ty, true);
    // Xuelin's buildings: their art into the overlay over the ground the
    // blueprint laid, a roof free to hang over a street (tools/town2_layout.py).
    if (town_idx == 2)
        for (const auto& a : XUELIN_ART) {
            int id = TILE_TOWN0_BASE + (a[2] - 6), wx = tx + a[0], wy = ty + a[1];
            if (entrance_art_role(id) != ART_NONE && in_bounds(wx, wy)) map->overlay[wy][wx] = id;
        }
    // The town hall's door (tools/town1_layout.py HALL and the hall design's
    // door foot, written to towns.h): opens room 3 until the hall has a room
    // of its own -- the story's keeper stands inside (src/story.cpp).
    if (town_idx == 1 && map->num_doors < MAX_INTERIOR_DOORS)
        map->doors[map->num_doors++] = { tx + TOWN1_HALL_DOOR_X, ty + TOWN1_HALL_DOOR_Y, TOWN1_HALL_DOOR_W, 3 };
    // The gate: the street's end piece gives way to street, on to the edge of
    // the footprint, where the road from outside runs into it.
    {
        int gx, gy, gdir;
        if (town_gate(map, town_idx, tx, ty, &gx, &gy, &gdir)) {
            const int cap = tx + (town_idx == 2 ? (gdir < 0 ? XUELIN_MAIN_W : XUELIN_MAIN_E)
                                                : (gdir < 0 ? TOWN1_MAIN_W  : TOWN1_MAIN_E));
            for (int x = gx - gdir; x != cap - gdir; x -= gdir)
                for (int row = 0; row < 2 && in_bounds(x, gy + row); row++) {
                    // the street across: "67" over "68" (tools/town1_layout.py)
                    map->tiles[gy + row][x]   = TILE_TOWN0_BASE + (7 + row) * TOWN0_SHEET_COLS + 6;
                    map->overlay[gy + row][x] = 0;
                }
        }
    }
    // Stamp collision layer
    const char** coll_layout = all_towns_coll[town_idx];
    for (int dy = 0; dy < TOWN_H && coll_layout[dy]; dy++) {
        const char* row = coll_layout[dy];
        int row_len = (int)strlen(row);
        for (int dx = 0; dx < TOWN_W; dx++) {
            char c = (dx < row_len) ? row[dx] : '.';
            int wx = tx + dx, wy = ty + dy;
            if (wx < 0 || wy < 0 || wx >= MAP_WIDTH || wy >= MAP_HEIGHT) continue;
            if (c == '#') map->coll[wy][wx] = 1;
        }
    }
    // Stamp depth layer
    const char** depth_rows = (town_idx == 0) ? town_0_depth
                            : (town_idx == 1) ? town_1_depth
                            :                   town_2_depth;
    for (int dy = 0; dy < TOWN_H && depth_rows[dy]; dy++) {
        const char* row = depth_rows[dy];
        int row_len = (int)strlen(row);
        for (int dx = 0; dx < TOWN_W; dx++) {
            char c = (dx < row_len) ? row[dx] : '.';
            int wx = tx + dx, wy = ty + dy;
            if (wx < 0 || wy < 0 || wx >= MAP_WIDTH || wy >= MAP_HEIGHT) continue;
            if (c == '#') map->depth_layer[wy][wx] = 1;
        }
    }
    // The starting town's houses: their art into the overlay, cell by cell,
    // as an entrance's is, and each door to its own room.
    if (town_idx == 0)
        for (const TownHouse& h : TOWN_HOUSES) {
            for (int cy = 0; cy < h.h; cy++)
                for (int cx = 0; cx < h.w; cx++) {
                    int id = TILE_TOWN0_BASE + (h.row + cy) * TOWN0_SHEET_COLS + h.col + cx;
                    int wx = tx + h.x + cx, wy = ty + h.y + cy;
                    if (entrance_art_role(id) == ART_NONE || !in_bounds(wx, wy)) continue;
                    map->overlay[wy][wx] = id;
                }
            if (map->num_doors < MAX_INTERIOR_DOORS)
                map->doors[map->num_doors++] = { tx + h.door_x, ty + h.door_y, h.door_w, h.interior };
        }
    map->towns[town_idx] = { tx, ty, town_idx };
}

// `biome` is what the site read as before the stamp; the stamp erases it.
// A village's streets are the towns' (the user, 2026-10-13: "villages should
// use the oblique projection road system for towns"): the start town's
// street cells laid as tools/town1_layout.py lays them, two hex digits a
// cell (the sheet's column and row) -- across in two rows, or back at 45
// degrees, up and to the right, three cells a row, as the houses' depth goes
// -- drawn in the village's ground's trail tones (draw_street, biome_at).
// put_street lays a run of them; across, back and tee are the layout
// script's own, ported.
static inline int street_cell(const char* code) {
    auto hex = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    return TILE_TOWN0_BASE + hex(code[1]) * TOWN0_SHEET_COLS + hex(code[0]);
}
static void put_street(Tilemap* map, int x, int y, const char* cells) {
    for (int i = 0; cells[i] && cells[i + 1]; i += 3) {       // "cr cr cr": a code, a space, the next
        if (in_bounds(x + i / 3, y)) map->tiles[y][x + i / 3] = street_cell(cells + i);
        if (!cells[i + 2]) break;                              // the last code ends the string
    }
}
// A street across at rows y and y+1 from its left end to its right. An end
// is a cap ('c', x), flat ('f', x: run plain to that column, the footprint's
// edge, for the road to run on from), or a corner onto a street going back
// with that k: left ('d', k) up from below, right ('b', k) turning down.
static void street_across(Tilemap* map, int y, char lk, int lv, char rk, int rv) {
    int x0, t1, b1;
    if (lk == 'c')      { x0 = lv + 1; put_street(map, lv, y, "17"); put_street(map, lv - 1, y + 1, "08 18"); }
    else if (lk == 'd') { x0 = lv - y + 2; put_street(map, lv - y, y, "a6 b6"); put_street(map, lv - y - 1, y + 1, "46 a7 b7");
                          put_street(map, lv - y + 1, y + 2, "b8"); }
    else                { x0 = lv; }
    if (rk == 'c')      { t1 = b1 = rv - 1; put_street(map, rv, y, "49 59 69"); put_street(map, rv, y + 1, "4a 5a"); }
    else if (rk == 'b') { t1 = rv - y - 2; b1 = rv - y - 3; put_street(map, rv - y - 1, y, "b9 c9 d9 e9");
                          put_street(map, rv - y - 2, y + 1, "78 ba ca da"); put_street(map, rv - y - 3, y + 2, "36"); }
    else                { t1 = b1 = rv; }
    for (int x = x0; x <= t1; x++) if (in_bounds(x, y))     map->tiles[y][x]     = street_cell("67");
    for (int x = x0; x <= b1; x++) if (in_bounds(x, y + 1)) map->tiles[y + 1][x] = street_cell("68");
}
// A street going back, rows r0..r1, its cells at x = k - r.
static void street_back(Tilemap* map, int k, int r0, int r1) {
    for (int r = r0; r <= r1; r++) put_street(map, k - r, r, "46 56 66");
}
// A street going back leaves the top of the one across at y.
static void street_tee(Tilemap* map, int k, int y) { put_street(map, k - y, y, "37 47 57"); }

// A village: a hamlet laid afresh for every seed from its ground's building
// set (the user, 2026-10-13: "every layout of the villages are procgenerated
// for every seed unlike towns. the buildings in the village and the
// architecture and 'vibe' must match the biome the village is in"). The
// footprint is made its ground through, so it fringes against the country
// as a town's does; a street across it in the towns' cells runs flat to the
// gate's edge and on out as road, the run's end its node on the road
// network (the Roads pass); its ground's houses stand along the street's
// north side facing it, a well at the middle, a sign inside the gate, and
// the ground's own trees on what is left. Half the time a second row stands
// behind a back street, joined to the first by a street going back at the
// gate's far end. The grass's and the snow's fence the row's ends; the
// meadow's are farms, a barn among the houses and fields fenced south of the
// street; the wasteland's huts stand shoulder to shoulder. Every door opens
// a room of the village's pool no other door in the world opens (village_pool;
// one of the start town's rooms, 2..6, while the pool is still being drawn).
// All of it from the seed and the
// village's index, so a world rebuilds the same from its save.
static void stamp_village(Tilemap* map, int tx, int ty, int biome, unsigned int seed) {
    const int vi = map->num_villages;
    unsigned int r = seed ^ (0x5A17u * (unsigned int)(vi + 1));
    auto roll = [&](int n) { r = r * 1664525u + 1013904223u; return (int)((r >> 16) % (unsigned int)n); };
    // its ground, and the set that stands on it (meadow its own here, where
    // the placement's biome_of folds it into the flats)
    int G = map->tiles[ty + VILLAGE_H / 2][tx + VILLAGE_W / 2];
    if (G != TILE_MEADOW && G != TILE_SAND && G != TILE_SNOW && G != TILE_WASTELAND) G = TILE_GRASS;
    const int set = G == TILE_MEADOW ? VS_MEADOW : G == TILE_SAND ? VS_SAND : G == TILE_SNOW ? VS_SNOW
                  : G == TILE_WASTELAND ? VS_WASTE : VS_GRASS;
    for (int dy = 0; dy < VILLAGE_H; dy++)
        for (int dx = 0; dx < VILLAGE_W; dx++) {
            int wx = tx + dx, wy = ty + dy;
            if (!in_bounds(wx, wy)) continue;
            map->tiles[wy][wx]   = G;
            map->overlay[wy][wx] = 0;
            map->route[wy][wx]   = ROUTE_NONE;
            map->coll[wy][wx]    = 0;
        }
    // The record first: biome_at reads the ground under the streets from it.
    map->villages[vi] = { tx, ty, set, biome, tx, ty, G };
    map->num_villages = vi + 1;

    // the street across, flat to the gate's edge, capped at the other end,
    // and the run of road on out of the gate
    const int ly = ty + 18;
    const bool west = roll(2) == 0;
    // a second row behind a back street; a farm always, its barn there; never the
    // wasteland's barracks, which stand in one row inside their compound's wall
    const bool back = set != VS_WASTE && (roll(2) == 0 || set == VS_MEADOW);
    street_across(map, ly, west ? 'f' : 'c', west ? tx : tx + 1, west ? 'c' : 'f', west ? tx + 27 : tx + VILLAGE_W - 1);
    const int gdir = west ? -1 : 1;
    int end = west ? tx : tx + VILLAGE_W - 1;
    for (int k = 0; k < VILLAGE_GATE_RUN; k++) {
        int x = (west ? tx - 1 : tx + VILLAGE_W) + k * gdir;
        bool ok = in_bounds(x, ly) && in_bounds(x, ly + 1);
        for (int row = 0; ok && row < 2; row++) {
            int t = map->tiles[ly + row][x];
            ok = (t == TILE_GRASS || t == TILE_MEADOW || t == TILE_SAND || t == TILE_SNOW || t == TILE_WASTELAND)
                 && !s_cliff_elev[ly + row][x] && !tilemap_face_at(x, ly + row);
        }
        if (!ok) break;
        for (int row = 0; row < 2; row++) { map->route[ly + row][x] = ROUTE_ROAD; map->overlay[ly + row][x] = 0; }
        end = x;
    }
    map->villages[vi].gx = end;
    map->villages[vi].gy = ly;
    if (in_bounds(west ? tx + 1 : tx + VILLAGE_W - 2, ly - 1))
        map->overlay[ly - 1][west ? tx + 1 : tx + VILLAGE_W - 2] = SIGN_CELL;      // the sign, inside the gate
    // the back street and the street going back to it, at the gate's far end
    const int y2 = ly - 7;
    int x0 = tx + 2, x1 = tx + VILLAGE_W - 3;                 // the front row's room
    int bx0 = tx + 4, bx1 = tx + VILLAGE_W - 5;               // the back row's
    if (back) {
        const int k = (west ? tx + 19 : tx + 2) + ly;         // the street back: its cells at x = k - row
        street_back(map, k, y2 + 2, ly - 1);
        if (west) street_across(map, y2, 'c', tx + 3, 'b', k);
        else      street_across(map, y2, 'd', k, 'c', tx + 26);
        street_tee(map, k, ly);
        if (west) { x1 = tx + 19; bx1 = tx + 25; } else { x0 = tx + 10; bx0 = tx + 12; }
    }

    // the set's houses and its well
    const VillageHouse* hs[6]; int nh = 0;
    for (const VillageHouse& h : VILLAGE_HOUSES) if (h.set == set && nh < 6) hs[nh++] = &h;
    const VillageWell* well = nullptr;
    for (const VillageWell& w : VILLAGE_WELLS) if (w.set == set) well = &w;
    const VillageWell* field = nullptr;
    for (const VillageWell& f : VILLAGE_FIELDS) if (f.set == set) field = &f;
    const int WX = tx + 14;                                   // the well's two columns, kept clear in the row
    const int gap = set == VS_WASTE ? 0 : 1;                  // the wasteland's huts shoulder to shoulder
    struct Spot { int x, y, w, h, dx, dw; };                  // a house laid: its block, its door
    Spot laid[12]; int nl = 0;
    const int pool = pool_of(set, biome);
    const bool dealt = pool_dealt(pool);
    auto lay_house = [&](const VillageHouse& h, int x, int y) {
        lay_art_block(map, h.col, h.row, h.w, h.h, x, y);
        if (h.door_w > 0 && map->num_doors < MAX_INTERIOR_DOORS)
            map->doors[map->num_doors++] = { x + h.door_x, y + h.door_y, h.door_w,
                                             dealt ? free_rooms(map, pool, h.w, roll(free_rooms(map, pool, h.w))) : 2 + roll(5) };
        if (nl < 12) laid[nl++] = { x, y, h.w, h.h, x + h.door_x, h.door_w };
    };
    // a row of houses, their bottoms on row `bottom`, from x0 to no further
    // than x1, a tile or two apart (the wasteland's touching), round the
    // well where it stands; `first` goes first if given
    auto house_row = [&](int bottom, int rx0, int rx1, int want, bool round_well, const VillageHouse* first) {
        int x = rx0, n = 0, extra = 0;
        while (n < want && nh) {
            const VillageHouse* fit[6]; int nf = 0, at = x;
            for (int pass = 0; pass < 2 && !nf; pass++) {       // a tile or two apart; one tile if only that fits
                at = x + (pass == 0 ? extra : 0);
                for (int i = 0; i < nh; i++) {
                    if (first && n == 0 && hs[i] != first) continue;
                    if (hs[i]->door_w == 0 && hs[i] != first) continue;   // the barn only where the farm puts it
                    if (dealt && hs[i]->door_w > 0 && !free_rooms(map, pool, hs[i]->w)) continue;   // no room left its size
                    int hx = at;
                    if (round_well && hx + hs[i]->w > WX - 1 && hx < WX + 3) hx = WX + 3;
                    if (hx + hs[i]->w <= rx1 + 1) fit[nf++] = hs[i];
                }
            }
            if (!nf) break;
            const VillageHouse& h = *fit[roll(nf)];
            if (round_well && at + h.w > WX - 1 && at < WX + 3) at = WX + 3;
            lay_house(h, at, bottom - h.h + 1);
            x = at + h.w + gap;
            extra = set == VS_WASTE ? 0 : roll(2);
            n++;
        }
        return n;
    };
    // a farm's front row begins with its farmhouse, the set's largest house,
    // and its back row with the barn, the set's one piece without a door
    const VillageHouse* farmhouse = nullptr; const VillageHouse* barn = nullptr;
    if (set == VS_MEADOW)
        for (int i = 0; i < nh; i++) {
            if (hs[i]->door_w == 0) barn = hs[i];
            else if (!farmhouse || hs[i]->w > farmhouse->w) farmhouse = hs[i];
        }
    house_row(ly - 1, x0, x1, 3 + roll(3), true, farmhouse);
    if (well) lay_art_block(map, well->col, well->row, well->w, well->h, WX, ly - well->h);
    if (back) house_row(y2 - 1, bx0, bx1, 1 + roll(2), false, barn);

    // a fence at each end of the row, where the set builds in wood
    if (set == VS_GRASS || set == VS_SNOW) {
        int first = tx + VILLAGE_W, last = tx;
        for (int i = 0; i < nl; i++)
            if (laid[i].y + laid[i].h - 1 == ly - 1) {
                first = std::min(first, laid[i].x);
                last  = std::max(last, laid[i].x + laid[i].w - 1);
            }
        auto fence = [&](int xa, int xb) {
            for (int x = xa; x <= xb; x++)
                if (in_bounds(x, ly - 1) && map->overlay[ly - 1][x] == 0 && map->tiles[ly - 1][x] == G)
                    map->overlay[ly - 1][x] = YARD_FENCE_MARK;
        };
        if (first - 2 - (tx + 1) >= 2) fence(std::max(tx + 1, first - 6), first - 2);
        if ((tx + VILLAGE_W - 2) - (last + 2) >= 2) fence(last + 2, std::min(tx + VILLAGE_W - 2, last + 6));
    }
    // The wasteland's barracks stand inside a compound (the user, 2026-10-27,
    // the overhaul's stage 2; the mock-up art/concept/wasteland/): a wall of the
    // stone yard walls round the row and its street, a parallelogram in the
    // houses' projection as a graveyard's yard is (lay_yard), broken wherever a
    // street or a road runs through it and wherever anything already stands.
    if (set == VS_WASTE) {
        auto wall = [&](int x, int y) {
            int wx = x, wy = y;
            if (!in_world(&wx, &wy)) return;
            if (map->overlay[wy][wx] || map->route[wy][wx] != ROUTE_NONE || map->tiles[wy][wx] != G) return;
            if (s_cliff_elev[wy][wx] || cliff_bars_overlay(wx, wy) || !overlay_site_dry(map, wx, wy)) return;
            map->overlay[wy][wx] = YARD_WALL_MARK;
        };
        lay_yard(tx - 2, ly - 8, 27, 10, [](int, int) {}, wall);
    }
    // a farm's fields south of the street: two of the field's cell side by
    // side with a lane between, each a yard as the graveyards' are (the user,
    // 2026-10-14: "the oblique projection fence similar to the picture") --
    // the fence a parallelogram in the houses' projection -- its gate
    // opening on the street. The field is ground, laid in the base as the
    // streets are, not overlay art: the fence's piece picker (yard_wall_at)
    // looks through art for the wall behind a building standing in the
    // fence line, and took a field of art cells for fence (the user,
    // 2026-10-14: "the fence sprites are not being placed properly").
    if (field) {
        auto bare = [&](int x, int y) { return in_bounds(x, y) && map->tiles[y][x] == G && map->overlay[y][x] == 0; };
        const int fcell = TILE_TOWN0_BASE + field->row * TOWN0_SHEET_COLS + field->col;
        auto inside = [&](int x, int y) { if (bare(x, y)) map->tiles[y][x] = fcell; };
        auto fence  = [&](int x, int y) { if (bare(x, y)) map->overlay[y][x] = YARD_FENCE_MARK; };
        lay_yard(tx + 1,  ly + 2, 8, 6, inside, fence, true);
        lay_yard(tx + 12, ly + 2, 8, 6, inside, fence, true);
    }
    // the ground's own trees on what is left, clear of the streets and the doors
    const int trees = 6 + roll(5);
    for (int t = 0, tries = 0; t < trees && tries < 200; tries++) {
        int x = tx + 1 + roll(VILLAGE_W - 2), y = ty + 2 + roll(VILLAGE_H - 3);
        if (!in_bounds(x, y) || !in_bounds(x, y + 1)) continue;
        if (map->tiles[y][x] != G || map->tiles[y - 1][x] != G || map->tiles[y + 1][x] != G) continue;
        if (map->overlay[y][x] || map->overlay[y - 1][x] || map->route[y][x] || map->route[y - 1][x]) continue;
        bool at_door = false;
        for (int i = 0; i < nl; i++) {
            int dy = laid[i].y + laid[i].h - 1;
            if (abs(y - dy) <= 1 && x >= laid[i].dx - 1 && x <= laid[i].dx + laid[i].dw) at_door = true;
        }
        if (at_door) continue;
        if (set == VS_SAND) {               // a cactus of the desert's props, one cell wide and two tall
            int pick[PROP_KIND_N], np = 0;
            for (int k = 0; k < PROP_KIND_N; k++)
                if ((PROP_KINDS[k].themes & (1u << TH_CACTUS)) && PROP_KINDS[k].w == 1 && PROP_KINDS[k].h == 2) pick[np++] = k;
            if (np) lay_prop(map, pick[roll(np)], x, y - 1);
        } else if (set == VS_WASTE) {      // a little volcano of the wasteland's props, one cell
            int pick[PROP_KIND_N], np = 0;
            for (int k = 0; k < PROP_KIND_N; k++)
                if ((PROP_KINDS[k].themes & (1u << TH_VOLCANO)) && PROP_KINDS[k].w == 1 && PROP_KINDS[k].h == 1) pick[np++] = k;
            const int r = np ? roll(np) : 0;
            if (np) lay_prop(map, pick[0], x, y);   // the tiny volcano, the first of them: not the vents and shards
            (void)r;
        } else {
            map->overlay[y][x] = TILE_TREE;
        }
        t++;
    }
}

// The wasteland citadel stands inside a ring of lava with no way across it, so
// reaching it waits on an item that lets you cross. That only holds if the ring
// is unbroken, which is what these three numbers and the way it is drawn are
// for: a gap of one tile anywhere would undo the whole thing.
static const int MOAT_RADIUS = 20;   // from the middle of the castle to the middle of the ring
static const int MOAT_WOBBLE = 4;    // how far in and out the ring wanders
static const int MOAT_HALF   = 2;    // half the channel's width, so five tiles across
// Everything the ring can reach, with a tile to spare. Used well away from here
// to keep trails from bridging it.
static const int MOAT_REACH  = MOAT_RADIUS + MOAT_WOBBLE + MOAT_HALF + 2;

// Drawn as a ring of overlapping blobs rather than as a band between two radii.
// A band has to decide, tile by tile, whether each one is inside it, and a
// wobble that changes faster than the shell it is cutting leaves a hole. Blobs
// cannot: consecutive centres here are a sixth of a tile apart and each blob is
// two across, so the painted run is unbroken by construction, and it closes on
// itself because the radius is built from harmonics of the angle — periodic, so
// the last step meets the first exactly.
static void stamp_castle_moat(Tilemap* map, int tx, int ty, unsigned int seed) {
    float ccx = tx + CASTLE_W * 0.5f, ccy = ty + CASTLE_H * 0.5f;
    // Amplitudes summing to MOAT_WOBBLE, so the ring's radius stays inside the
    // range the reach above is worked out from however the phases land.
    static const float SHARE[3] = { 0.5f, 0.3f, 0.2f };
    float ph[3];
    unsigned int s = seed ^ 0x1A7A0A7Au;
    for (int k = 0; k < 3; k++) {
        s = s * 1664525u + 1013904223u;
        ph[k] = (float)((s >> 16) & 0xFFFFu) / 65536.0f * 6.28318f;
    }
    const int STEPS = 1024;
    for (int i = 0; i < STEPS; i++) {
        float th = 6.28318f * (float)i / (float)STEPS;
        float r = (float)MOAT_RADIUS;
        for (int k = 0; k < 3; k++)
            r += MOAT_WOBBLE * SHARE[k] * sinf((float)(k + 1) * th + ph[k]);
        int px = (int)(ccx + cosf(th) * r);
        int py = (int)(ccy + sinf(th) * r);
        for (int dy = -MOAT_HALF; dy <= MOAT_HALF; dy++)
            for (int dx = -MOAT_HALF; dx <= MOAT_HALF; dx++) {
                if (dx*dx + dy*dy > MOAT_HALF*MOAT_HALF + 1) continue;
                int nx = px + dx, ny = py + dy;
                if (!in_world(&nx, &ny)) continue;
                // Over whatever is there — the ring has to be closed, and a
                // stretch of it declining to paint because the wasteland ran
                // out is exactly the gap this is guarding against. Not over the
                // castle: the geometry keeps well clear of the walls, and this
                // is here so that stays true if the numbers are ever changed.
                if (map->tiles[ny][nx] == TILE_CASTLE_PLACEHOLDER) continue;
                map->tiles[ny][nx]   = TILE_LAVA;
                map->overlay[ny][nx] = 0;
            }
    }
}

static void stamp_castle_blueprint(Tilemap* map, int type, int tx, int ty) {
    for (int dy = 0; dy < CASTLE_H; dy++)
        for (int dx = 0; dx < CASTLE_W; dx++) {
            int wx = tx + dx, wy = ty + dy;
            if (wx < 0 || wy < 0 || wx >= MAP_WIDTH || wy >= MAP_HEIGHT) continue;
            map->tiles[wy][wx]   = TILE_CASTLE_PLACEHOLDER;
            map->overlay[wy][wx] = 0;
        }
    const char** layout = castle_blueprints[type];
    for (int dy = 0; dy < CASTLE_H; dy++) {
        const char* row = layout[dy];
        if (!row) break;
        int row_len = (int)strlen(row);
        for (int dx = 0; dx < CASTLE_W; dx++) {
            char c = (dx < row_len) ? row[dx] : ' ';
            if (c == ' ') continue;
            int wx = tx + dx, wy = ty + dy;
            if (wx < 0 || wy < 0 || wx >= MAP_WIDTH || wy >= MAP_HEIGHT) continue;
            if (c == 'T') { map->overlay[wy][wx] = TILE_TREE; continue; }
            int tile = -1;
            switch (c) {
                case '.': tile = TILE_GRASS; break;
                case ',': tile = TILE_PATH;  break;
                case 'H': tile = TILE_HUB;   break;
                case 'W': tile = TILE_WATER; break;
            }
            if (tile < 0) continue;
            map->tiles[wy][wx]   = tile;
            map->overlay[wy][wx] = 0;
        }
    }
    map->castles[type] = { tx, ty, type };
}

// Every cave entrance shows its interior's rock: the mouth's boulders, or the
// ladder down a hole where it opens in flat ground. The material is asked of
// dungeon_wiring_for(), the same question the game asks on the way in, and
// asked last -- the guarantee pass moves a whole system's difficulty after its
// mouths are cut, and the sweep beside water can take an overlay away -- so
// the colour at the door and the rock inside cannot disagree.
static void dress_cave_entrances(Tilemap* map, unsigned int seed) {
    for (int i = 0; i < map->num_dungeon_entrances; i++) {
        const DungeonEntrance& e = map->dungeon_entrances[i];
        if (e.type != DUNGEON_ENT_CAVE || map->tiles[e.y][e.x] != TILE_DUNGEON_CAVE) continue;
        int mat = (int)material_for_difficulty(dungeon_wiring_for(map, seed, i).difficulty);
        int dx, dy;
        if (!cave_mouth_pos(map->overlay[e.y][e.x], &dx, &dy)) {
            map->overlay[e.y][e.x] = cave_ladder_cell(mat);
            continue;
        }
        for (int r = -(CAVE_MOUTH_H - 1); r <= 0; r++)
            for (int c = -1; c <= CAVE_MOUTH_W - 2; c++) {
                int x = e.x + c, y = e.y + r;
                if (in_world(&x, &y) && cave_mouth_pos(map->overlay[y][x], &dx, &dy))
                    map->overlay[y][x] = cave_mouth_cell(dx, dy, mat);
            }
    }
    // The mountain round each mouth takes its ore: the mouth stands at the
    // foot of a wall or on a top, so the tile or one of the two above is it.
    for (int i = 0; i < map->num_dungeon_entrances; i++) {
        const DungeonEntrance& e = map->dungeon_entrances[i];
        if (e.type != DUNGEON_ENT_CAVE || map->tiles[e.y][e.x] != TILE_DUNGEON_CAVE) continue;
        for (int r = 0; r <= 2; r++) {
            int x = e.x, y = e.y - r;
            if (!in_world(&x, &y) || !s_island_id[y][x]) continue;
            s_island_mat[s_island_id[y][x]] =
                (signed char)material_for_difficulty(dungeon_wiring_for(map, seed, i).difficulty);
            break;
        }
    }
    cliff_paint_invalidate();
}

static void apply_destroyed(Tilemap* map);   // below tilemap_strike

void tilemap_build_overworld_phase1(Tilemap* map, unsigned int seed) {
    s_world_done = false;
    // Which edge the ocean takes (0=W, 1=E, 2=N, 3=S), and with it which pair
    // of edges joins: the ocean and the edge across from it are the borders,
    // the other two wrap. Rolled here rather than in phase 2 so the runtime
    // has the shape of the world before the world is finished.
    unsigned int side_seed = seed ^ 0x5EA5EDEEu;
    side_seed = side_seed * 1664525u + 1013904223u;
    map->ocean_side = (int)((side_seed >> 16) % 4);
    map->wrap_axis  = (map->ocean_side <= 1) ? WRAP_Y : WRAP_X;
    s_wrap_axis     = map->wrap_axis;

    const int cx = MAP_WIDTH  / 2;
    const int cy = MAP_HEIGHT / 2;
    const int hw = 90;

    // Sentinel: mark all castles as unplaced so the main thread sees -1 before phase 2 runs
    for (int i = 0; i < 4; i++) map->castles[i] = { -1, -1, i };

    // Grass fill (TILE_GRASS==0)
    memset(map->tiles, 0, sizeof(map->tiles));
    memset(map->overlay, 0, sizeof(map->overlay));
    memset(map->route,   0, sizeof(map->route));
    map->num_doors = 0;

    // Hub ring — cleared by the starting town stamp below
    int ring_inner = hw - 12, ring_outer = hw + 12;
    for (int dy = -(hw+15); dy <= (hw+15); dy++)
        for (int dx = -(hw+15); dx <= (hw+15); dx++) {
            int d2 = dx*dx + dy*dy;
            if (d2 >= ring_inner*ring_inner && d2 <= ring_outer*ring_outer)
                map->tiles[cy + dy][cx + dx] = TILE_HUB;
        }

    // Town 0 — starting town, centred over the hub, same every seed.
    // Must be ready before the game loop so the player has ground to stand on.
    stamp_town_blueprint(map, 0, cx - TOWN_W / 2, cy - TOWN_H / 2);

    // Fixed cave dungeon — world pixel (47936, 50329), tile (1498, 1572).
    // Stamped in phase 1 so it's visible immediately on load.
    {
        const int fcx = DNG_FIXED_CAVE_X, fcy = DNG_FIXED_CAVE_Y;
        map->tiles[fcy][fcx]   = TILE_DUNGEON_CAVE;
        map->overlay[fcy][fcx] = 0;
        float fdx = (float)(fcx - MAP_WIDTH  / 2);
        float fdy = (float)(fcy - MAP_HEIGHT / 2);
        float dist     = sqrtf(fdx*fdx + fdy*fdy);
        float max_dist = sqrtf((float)(MAP_WIDTH/2)*(MAP_WIDTH/2) +
                               (float)(MAP_HEIGHT/2)*(MAP_HEIGHT/2));
        float difficulty = ((dist / max_dist) + 3.0f / 5.0f) * 0.5f;
        // Biome is TILE_GRASS by fiat: phase 1 runs before any biome is
        // painted, and the start stands on open ground in every world.
        map->dungeon_entrances[0] = { fcx, fcy, 0, DUNGEON_ENT_CAVE, 3, difficulty, 0, -1, -1, -1, TILE_GRASS };
        map->num_dungeon_entrances = 1;
    }

    // Fixed graveyard dungeon — world pixel (46816, 47082), tile (1463, 1471).
    // Recorded in phase 1, but its mouth is not stamped: like every small
    // graveyard it lies hidden under the ground until the gravestone over it
    // is broken (tilemap_spawn_graveyard_nodes puts that stone there, and its
    // reveal stamps the tile). Stamping it here drew the open mouth under and
    // around the stone that was meant to hide it.
    {
        const int gx = DNG_FIXED_GRAVE_X, gy = DNG_FIXED_GRAVE_Y;
        map->overlay[gy][gx] = 0;
        float gdx = (float)(gx - MAP_WIDTH  / 2);
        float gdy = (float)(gy - MAP_HEIGHT / 2);
        float dist     = sqrtf(gdx*gdx + gdy*gdy);
        float max_dist = sqrtf((float)(MAP_WIDTH/2)*(MAP_WIDTH/2) +
                               (float)(MAP_HEIGHT/2)*(MAP_HEIGHT/2));
        float difficulty = ((dist / max_dist) + 0.0f / 5.0f) * 0.5f;
        map->dungeon_entrances[1] = { gx, gy, 0, DUNGEON_ENT_GRAVEYARD_SM, 0, difficulty, 0, -1, -1, -1, TILE_GRASS };
        map->num_dungeon_entrances = 2;
    }

    // Phase 1's region is on screen before phase 2 finishes, so it clears its
    // own banks rather than waiting for the sweep at the end of generation.
    clear_overlays_near_liquid(map);
    dress_cave_entrances(map, seed);
    apply_destroyed(map);   // what the save says is gone, gone again
}

// ---------------------------------------------------------------------------
// Dungeon entrance helpers — used by the placement pass in phase2.
// ---------------------------------------------------------------------------

// Returns 0 for non-cliff tiles; 1–5 for cliff top tiles (all biome variants).
static int cliff_level_of(int tile_id) {
    switch (tile_id) {
        case TILE_CLIFF:       case TILE_CLIFF_SNOW_1: case TILE_CLIFF_WASTE_1: return 1;
        case TILE_CLIFF_2:     case TILE_CLIFF_SNOW_2: case TILE_CLIFF_WASTE_2: return 2;
        case TILE_CLIFF_3:     case TILE_CLIFF_SNOW_3: case TILE_CLIFF_WASTE_3: return 3;
        case TILE_CLIFF_4:     case TILE_CLIFF_SNOW_4: case TILE_CLIFF_WASTE_4: return 4;
        case TILE_CLIFF_5:     case TILE_CLIFF_SNOW_5: case TILE_CLIFF_WASTE_5: return 5;
        default: return 0;
    }
}

// Returns the biome TileId at (tx, ty).
// TILE_SNOW=snow, TILE_WASTELAND=wasteland, TILE_SAND=desert,
// TILE_TREE=forest (grass base but tree-heavy), TILE_GRASS=flat (default).
// For brown cliff tops the surrounding 8-tile radius is sampled to infer biome.
static int biome_of(const Tilemap* map, int tx, int ty) {
    int base = map->tiles[ty][tx];

    // Biome-specific cliff variants resolve immediately
    if (base >= TILE_CLIFF_SNOW_1  && base <= TILE_CLIFF_SNOW_5)  return TILE_SNOW;
    if (base >= TILE_CLIFF_WASTE_1 && base <= TILE_CLIFF_WASTE_5) return TILE_WASTELAND;

    // Flat biome tiles resolve immediately
    if (base == TILE_SNOW)                           return TILE_SNOW;
    if (base == TILE_WASTELAND || base == TILE_LAVA) return TILE_WASTELAND;
    if (base == TILE_SAND)                           return TILE_SAND;

    // For grass/meadow/brown-cliff: scan neighbors to distinguish forest vs flat
    // and (for brown cliffs) find the dominant surrounding biome.
    int snow_cnt = 0, waste_cnt = 0, sand_cnt = 0, flat_cnt = 0, tree_ovl_cnt = 0;
    const int R = 8;
    for (int dy = -R; dy <= R; dy++) {
        for (int dx = -R; dx <= R; dx++) {
            if (dx == 0 && dy == 0) continue;
            int nx = tx + dx, ny = ty + dy;
            if (nx < 0 || ny < 0 || nx >= MAP_WIDTH || ny >= MAP_HEIGHT) continue;
            int t = map->tiles[ny][nx];
            if (t == TILE_SNOW || (t >= TILE_CLIFF_SNOW_1  && t <= TILE_CLIFF_SNOW_5))  snow_cnt++;
            else if (t == TILE_WASTELAND || t == TILE_LAVA ||
                     (t >= TILE_CLIFF_WASTE_1 && t <= TILE_CLIFF_WASTE_5))               waste_cnt++;
            else if (t == TILE_SAND)                                                      sand_cnt++;
            else if (t == TILE_GRASS || t == TILE_MEADOW || t == TILE_PATH) {
                flat_cnt++;
                if (map->overlay[ny][nx] == TILE_TREE) tree_ovl_cnt++;
            }
        }
    }

    // For brown cliff tops, let the dominant surrounding biome win
    bool is_brown_cliff = (base == TILE_CLIFF  || base == TILE_CLIFF_2 ||
                           base == TILE_CLIFF_3 || base == TILE_CLIFF_4 ||
                           base == TILE_CLIFF_5);
    if (is_brown_cliff) {
        if (snow_cnt  > waste_cnt && snow_cnt  > sand_cnt && snow_cnt  > flat_cnt) return TILE_SNOW;
        if (waste_cnt > sand_cnt  && waste_cnt > flat_cnt)                          return TILE_WASTELAND;
        if (sand_cnt  > flat_cnt)                                                   return TILE_SAND;
        // fall through to forest vs flat check
    }

    // Forest if ≥40% of flat neighbors carry a tree overlay
    if (flat_cnt > 0 && tree_ovl_cnt * 10 >= flat_cnt * 4) return TILE_TREE;

    return TILE_GRASS; // default flat
}

// Which archetypes belong in a biome at all. This is the whole of what a biome
// decides; how OFTEN each one is drawn is not a property of the biome.
//
// It used to be: each biome carried its own weights, and rarity was whatever
// fell out of weight times biome area, a number nobody could read off and
// nothing could hold steady across worlds. Now every kind has one per-world
// target in DUNGEON_KINDS (include/dungeon_kinds.h), and pick_entrance_type
// draws among a site's native types in proportion to how far each still is
// from its target. The biome only says who is eligible.
//
// No cave here: cave systems are cut into mountains by their own pass, and
// every site that reaches this table is flat ground (hits_cliff rejects the
// rest), so the old "add a cave on a mountain" modifier could never fire.
//
// Oasis is native to snow as well as sand, and pyramid to open flat ground
// as well. Desert and snow are one blob each, about a tenth of the land
// apiece (the biome pass), so either can run out of cells before its kinds
// reach their place in the order; flat ground is most of the rest.
// stamp_dungeon_surround dresses a snow oasis differently.
static int build_entrance_pool(int biome, DungeonEntranceType* pool) {
    int pool_sz = 0;
    auto add = [&](DungeonEntranceType t) { pool[pool_sz++] = t; };

    switch (biome) {
        case TILE_SNOW:
            add(DUNGEON_ENT_RUINS);
            add(DUNGEON_ENT_GRAVEYARD_SM);
            add(DUNGEON_ENT_GRAVEYARD_LG);
            add(DUNGEON_ENT_OASIS);
            break;
        case TILE_WASTELAND:
            add(DUNGEON_ENT_RUINS);
            break;
        case TILE_SAND:
            add(DUNGEON_ENT_OASIS);
            add(DUNGEON_ENT_PYRAMID);
            break;
        case TILE_TREE:
            add(DUNGEON_ENT_LARGE_TREE);
            add(DUNGEON_ENT_GRAVEYARD_SM);
            add(DUNGEON_ENT_GRAVEYARD_LG);
            break;
        default: // flat (grass/meadow)
            add(DUNGEON_ENT_GRAVEYARD_SM);
            add(DUNGEON_ENT_GRAVEYARD_LG);
            add(DUNGEON_ENT_PYRAMID);
            add(DUNGEON_ENT_STONEHENGE);
            add(DUNGEON_ENT_CATACOMBS);
            break;
    }
    return pool_sz;
}

// Whether this archetype belongs in this biome at all. The guarantee pass uses
// it to keep a forced placement somewhere plausible before it resorts to
// anywhere at all.
static bool entrance_native_to_biome(int biome, DungeonEntranceType t) {
    DungeonEntranceType pool[DUNGEON_ENT_COUNT];
    int n = build_entrance_pool(biome, pool);
    for (int i = 0; i < n; i++) if (pool[i] == t) return true;
    return false;
}

// Footprint of an archetype: 0 = 1x1, 1 = 2x2. Fixed for most, random for the
// two that vary. Its own function because the guarantee pass needs a size for a
// type it chose rather than drew.
static int entrance_size_for(DungeonEntranceType type, unsigned int rng_seed) {
    switch (type) {
        case DUNGEON_ENT_GRAVEYARD_SM: return 0;
        case DUNGEON_ENT_OASIS:        return 0;
        case DUNGEON_ENT_GRAVEYARD_LG: return 1;
        case DUNGEON_ENT_PYRAMID:      return 1;
        case DUNGEON_ENT_STONEHENGE:   return 1;
        case DUNGEON_ENT_LARGE_TREE:   return 0;
        case DUNGEON_ENT_CATACOMBS:    return 1;
        default: // CAVE and RUINS vary
            rng_seed = rng_seed * 1664525u + 1013904223u;
            return (int)((rng_seed >> 16) & 1);
    }
}

// Draws an archetype for a site, or returns false if every type native to its
// biome has already reached its per-world target and the site should be left
// for another kind of ground.
//
// The weight of a native type is its RELATIVE deficit, (target - have) / target
// in thousandths. At the start of a world every weight is 1000 and the draw is
// uniform among the natives, which is what lets a biome-locked type (ruins,
// oasis, pyramid, the large tree) claim its share of the few sites it can use
// before the graveyards, native nearly everywhere, take them. As a type fills
// up on the ground it has plenty of, its weight falls and the sites it shares
// go to whichever native is furthest behind — so the counts chase the table's
// order as far as biome area allows, and a type at target stops being drawn at
// all rather than overshooting because its biome happened to be large.
//
// have_kind is indexed by DUNGEON_KINDS row. rng_seed is passed by value and
// advanced internally, as before.
static bool pick_entrance_type(int biome, const int* have_kind, unsigned int rng_seed,
                               DungeonEntranceType& out_type, int& out_size) {
    DungeonEntranceType pool[DUNGEON_ENT_COUNT];
    int w[DUNGEON_ENT_COUNT];
    int pool_sz = build_entrance_pool(biome, pool);
    int total_w = 0;
    for (int i = 0; i < pool_sz; i++) {
        int k = dungeon_kind_for_type(pool[i]);
        int target = DUNGEON_KINDS[k].target;
        int left = target - have_kind[k];
        w[i] = left > 0 ? left * 1000 / target : 0;
        total_w += w[i];
    }
    if (total_w == 0) return false;

    rng_seed = rng_seed * 1664525u + 1013904223u;
    int roll = (int)((rng_seed >> 16) % (unsigned)total_w);
    DungeonEntranceType type = pool[pool_sz - 1];   // last entry absorbs rounding
    for (int i = 0; i < pool_sz; i++) {
        roll -= w[i];
        if (roll < 0) { type = pool[i]; break; }
    }

    out_type = type;
    out_size = entrance_size_for(type, rng_seed);
    return true;
}

// The yard a graveyard of this kind stands in: fence width and height in tiles.
// stamp_dungeon_surround draws the fence from these and tilemap_spawn_graveyard_lg_nodes
// lays its rows of headstones out inside the same shape, so the two cannot
// disagree about where the walls are and leave stones standing in a hedge.
static void graveyard_yard_size(DungeonEntranceType type, int& span, int& H) {
    if (type == DUNGEON_ENT_CATACOMBS) { span = 30; H = 24; }
    else                               { span = 17; H = 14; }
}

// A yard's gate (the user, 2026-12-18): one, in the middle of its south wall,
// of its left side or of its right side -- the north is the mausoleum's --
// the one on the side its road comes from (the Roads choose it among the
// sides whose ground takes a road). Its road leaves it in the yard's own
// projection: from the south gate a country road's 45-degree run down and
// back along the walls' slant, from a side gate level, YARD_RUN tiles
// straight out on its two rows. The road ends in the gap (yard_gate_end);
// the yard has no court (2026-12-19). A yard no road reaches has a bare
// opening.
// Bits on DungeonEntrance::yard_gates.
enum { GATE_SOUTH = 1, GATE_WEST = 2, GATE_EAST = 4, GATE_BARE = 8 };
static int s_yard_gate_stats[2];        // ROUTE_STATS: yards a road reaches, candidate gates shut
static int s_yard_gate_epoch = 0;       // bumped when a gate is shut again (court_at's cache)
static const int YARD_RUN = 6;
// What the gates' roads out cleared (tile -> overlay), while the world is
// made: a gate shut again gets its trees back (shut_gate).
static std::unordered_map<int, int> s_stub_overlay;
// ROUTE_STATS: yards with their fence open, road tiles inside, yards nearly
// empty; fence cells moved in off the outline, and the yards that have any.
static int s_yard_census[5];
// The yards no road reaches (entrance index -> their candidate gates), walled
// in while the roads are laid and given one bare opening after (open_remote_yards).
static std::unordered_map<int, int> s_remote_yards;
struct YardGate {
    int gap[2][2];          // the two tiles of the wall left open
    int ax, ay;             // where the network's road comes to it, and from
    int8_t dir;             //   which way (route_network's node_entry)
    int n;                  // its approach: its tiles, all plain road (part 2)
    int tile[4 * (YARD_RUN + 2)][2];
    int8_t part[4 * (YARD_RUN + 2)];
};
// Gate `which` (0 south, 1 west, 2 east) of the yard of the entrance at
// (ex, ey) of this type.
static void yard_gate(int type, int ex, int ey, int which, YardGate* g) {
    int span, H;
    graveyard_yard_size((DungeonEntranceType)type, span, H);
    const int L = ex - span / 2 - H, T = ey - 1, B = T + H, R = L + span;
    auto lx = [&](int ty) { return L + (B - ty); };
    auto rx = [&](int ty) { return R + (B - ty); };
    g->n = 0;
    auto add = [&](int x, int y, int part) { g->tile[g->n][0] = x; g->tile[g->n][1] = y; g->part[g->n++] = (int8_t)part; };
    if (which == 0) {
        const int gx = (L + R) / 2;                 // lay_yard's own gate
        g->gap[0][0] = gx;     g->gap[0][1] = B;
        g->gap[1][0] = gx + 1; g->gap[1][1] = B;
        // A country road's 45-degree run (the user, 2026-12-18: "exactly
        // like diagonal country roads"): two by two blocks from the gap, a
        // column back each row, down along the walls' slant, YARD_RUN of them
        // after the gap's own; the network's road goes on the same way.
        for (int j = 0; j <= YARD_RUN; j++)
            for (int c = 0; c < 4; c++) {
                const int x = gx - j + (c & 1), y = B + j + (c >> 1);
                bool dup = false;
                for (int i = 0; i < g->n && !dup; i++) dup = g->tile[i][0] == x && g->tile[i][1] == y;
                if (!dup) add(x, y, 2);
            }
        g->ax = gx - YARD_RUN - 1; g->ay = B + YARD_RUN + 1; g->dir = 3;
    } else {
        const int tm = T + H / 2;
        const int west = which == 1;
        const int x0 = west ? lx(tm) : rx(tm), x1 = west ? lx(tm + 1) : rx(tm + 1);
        g->gap[0][0] = x0; g->gap[0][1] = tm;
        g->gap[1][0] = x1; g->gap[1][1] = tm + 1;
        const int end_x = west ? x0 - 1 - YARD_RUN : x0 + 1 + YARD_RUN;   // both rows end square here
        for (int row = 0; row < 2; row++) {
            const int from = row ? x1 : x0;
            if (west) for (int x = from - 1; x >= end_x; x--) add(x, tm + row, 2);
            else      for (int x = from + 1; x <= end_x; x++) add(x, tm + row, 2);
        }
        g->ax = west ? end_x - 2 : end_x + 1; g->ay = tm; g->dir = west ? 4 : 0;
    }
}
static inline bool settled_at(const Tilemap* map, int x, int y);

// A yard's fence as it stands on the ground it is given (the user,
// 2026-12-19: "the fence must always be on the last available perimeter spot
// all the way around in a oblique projected style"): closed all the way round,
// moved in past whatever its outline cannot stand on -- water, a rock face,
// another structure -- to the nearest open cell. Sheared by the rows, u = x -
// (B - y), the parallelogram is a plain rectangle, the fence's pieces join
// their four neighbours in it (W, E, SW, NE: yard_wall_piece) and a step on
// screen is one of (+-1, 0), +-(1, 1). So the fence is the open cells with
// any of their eight neighbours outside: that ring is joined piece to piece in
// the oblique style and no step gets past it. Outside is the world beyond the
// rectangle and every cell of it that cannot be built on and is either
// walkable or joined to the world beyond; a pool wholly inside stays the
// yard's, with no ring of its own. A pocket of the inside cut off from the
// door goes outside too, and the fence is worked out again; fence touching no
// inside is dropped. Cells by (c, r) from (L, T): c = u - L, r = y - T.
struct YardLayout {
    enum { Y_OUT = 0, Y_FENCE = 1, Y_INSIDE = 2, Y_HELD = 3, Y_POOL = 4 };
    int L, T, H, span, W, R;            // R rows, W columns
    uint8_t st[32][32];                 // [r][c]
    bool valid;
    int inside, moved;                  // inside cells; fence cells off the outline
    int x_of(int c, int r) const { return L + c + (H - r); }
    // The state at world (x, y), wrapped or not; OUT beyond the rectangle.
    int at(int x, int y) const {
        const int r = wrap_dy(y - T), c = wrap_dx(x - L - H + r);
        return r < 0 || r >= R || c < 0 || c >= W ? Y_OUT : st[r][c];
    }
};
static bool yard_cell_open(const Tilemap* map, int x, int y) {
    if (!in_world(&x, &y)) return false;
    if (!wrapx() && (x < 2 || x >= MAP_WIDTH - 2)) return false;
    if (!wrapy() && (y < 2 || y >= MAP_HEIGHT - 2)) return false;
    if (tilemap_face_at(x, y) || s_cliff_elev[y][x] || settled_at(map, x, y) || map->route[y][x] != ROUTE_NONE) return false;
    if (!overlay_site_dry(map, x, y)) return false;      // the bank's clearance, as every overlay has (clear_overlays_near_liquid)
    const int t = map->tiles[y][x], ov = map->overlay[y][x];
    return (t == TILE_GRASS || t == TILE_MEADOW || t == TILE_PATH || t == TILE_SAND || t == TILE_SNOW || t == TILE_WASTELAND)
        && (ov == 0 || ov == TILE_TREE || ov == TILE_DEAD_TREE || ov == TILE_ROCK || ov == TILE_GOLD_ORE);   // cleared by the stamp
}
static void yard_layout(const Tilemap* map, int type, int ex, int ey, int sz, YardLayout* Y) {
    int span, H;
    graveyard_yard_size((DungeonEntranceType)type, span, H);
    Y->L = ex - span / 2 - H; Y->T = ey - 1; Y->H = H; Y->span = span;
    Y->W = span + 1; Y->R = H + 1;
    const int W = Y->W, R = Y->R;
    bool ok[32][32], walk[32][32], held[32][32], out[32][32];
    for (int r = 0; r < R; r++)
        for (int c = 0; c < W; c++) {
            int x = Y->x_of(c, r), y = Y->T + r;
            held[r][c] = wrap_dx(x - ex) >= 0 && wrap_dx(x - ex) < sz && wrap_dy(y - ey) >= 0 && wrap_dy(y - ey) < sz;
            ok[r][c] = held[r][c] || yard_cell_open(map, x, y);
            int wx = x, wy = y;                         // a road, say: a way round, not a pool
            walk[r][c] = !ok[r][c] && tilemap_is_walkable(map, x, y) && in_world(&wx, &wy) && map->overlay[wy][wx] == 0;
            out[r][c] = false;
        }
    // the door's front, where the inside is flooded from
    const int fr = ey + sz - Y->T, fc = ex - Y->L - H + fr;
    static const int N8[8][2] = { {1,0}, {-1,0}, {0,1}, {0,-1}, {1,1}, {-1,-1}, {1,-1}, {-1,1} };
    static const int STEP[4][2] = { {1,0}, {-1,0}, {1,1}, {-1,-1} };   // a step on screen, as (dc, dr)
    std::vector<int> q;
    auto inr = [&](int c, int r) { return r >= 0 && r < R && c >= 0 && c < W; };
    for (int pass = 0; pass < 3; pass++) {
        // outside: blocked cells walkable or joined (8 ways) to the world beyond
        q.clear();
        for (int r = 0; r < R; r++)
            for (int c = 0; c < W; c++)
                if (!ok[r][c] && (out[r][c] || walk[r][c] || r == 0 || r == R - 1 || c == 0 || c == W - 1)) {
                    out[r][c] = true; q.push_back(r * 32 + c);
                }
        for (size_t i = 0; i < q.size(); i++) {
            const int r = q[i] / 32, c = q[i] % 32;
            for (auto& n : N8) {
                int nc = c + n[0], nr = r + n[1];
                if (inr(nc, nr) && !ok[nr][nc] && !out[nr][nc]) { out[nr][nc] = true; q.push_back(nr * 32 + nc); }
            }
        }
        for (int r = 0; r < R; r++)
            for (int c = 0; c < W; c++) {
                uint8_t s = YardLayout::Y_POOL;
                if (out[r][c]) s = YardLayout::Y_OUT;
                else if (held[r][c]) s = YardLayout::Y_HELD;
                else if (ok[r][c]) {
                    bool edge = false;
                    for (auto& n : N8) { int nc = c + n[0], nr = r + n[1]; edge |= !inr(nc, nr) || out[nr][nc]; }
                    s = edge ? YardLayout::Y_FENCE : YardLayout::Y_INSIDE;
                }
                Y->st[r][c] = (uint8_t)s;
            }
        // the inside the door opens on
        bool seen[32][32] = {};
        q.clear();
        if (inr(fc, fr) && Y->st[fr][fc] == YardLayout::Y_INSIDE) { seen[fr][fc] = true; q.push_back(fr * 32 + fc); }
        for (size_t i = 0; i < q.size(); i++) {
            const int r = q[i] / 32, c = q[i] % 32;
            for (auto& s : STEP) {
                int nc = c + s[0], nr = r + s[1];
                if (inr(nc, nr) && !seen[nr][nc] && Y->st[nr][nc] == YardLayout::Y_INSIDE) { seen[nr][nc] = true; q.push_back(nr * 32 + nc); }
            }
        }
        bool pocket = false;
        for (int r = 0; r < R; r++)
            for (int c = 0; c < W; c++)
                if (Y->st[r][c] == YardLayout::Y_INSIDE && !seen[r][c]) { ok[r][c] = false; out[r][c] = true; pocket = true; }
        if (!pocket || q.empty()) break;
    }
    // fence that touches no inside fences nothing in
    Y->inside = Y->moved = 0;
    for (int r = 0; r < R; r++)
        for (int c = 0; c < W; c++) {
            if (Y->st[r][c] == YardLayout::Y_INSIDE) { Y->inside++; continue; }
            if (Y->st[r][c] != YardLayout::Y_FENCE) continue;
            bool by = false;
            for (auto& n : N8) {
                int nc = c + n[0], nr = r + n[1];
                by |= inr(nc, nr) && (Y->st[nr][nc] == YardLayout::Y_INSIDE || Y->st[nr][nc] == YardLayout::Y_HELD);
            }
            if (!by) Y->st[r][c] = YardLayout::Y_OUT;
            else if (r != 0 && r != R - 1 && c != 0 && c != W - 1) Y->moved++;
        }
    // Pieces join only level and at 45 degrees (four ways in (c, r)): two
    // fence cells meeting at a corner alone -- straight down the screen, say,
    // along a stream -- stand as loose posts. The cell between them on the
    // inside is fenced too, so the line steps along level and slanted runs.
    auto fenced = [&](int c, int r) {
        return inr(c, r) && (Y->st[r][c] == YardLayout::Y_FENCE || Y->st[r][c] == YardLayout::Y_HELD);
    };
    for (int r = 0; r < R; r++)
        for (int c = 0; c < W; c++) {
            if (Y->st[r][c] != YardLayout::Y_FENCE) continue;
            for (int dr = -1; dr <= 1; dr += 2) {
                const int nc = c + 1, nr = r + dr;
                if (!fenced(nc, nr) || fenced(nc, r) || fenced(c, nr)) continue;
                if (inr(nc, r) && Y->st[r][nc] == YardLayout::Y_INSIDE) Y->st[r][nc] = YardLayout::Y_FENCE;
                else if (inr(c, nr) && Y->st[nr][c] == YardLayout::Y_INSIDE) Y->st[nr][c] = YardLayout::Y_FENCE;
                else continue;
                Y->inside--;
                if (!(r == 0 || r == R - 1 || c == 0 || c == W - 1)) Y->moved++;
            }
        }
    const int nominal = (W - 2) * (R - 2) - sz * sz;
    Y->valid = inr(fc, fr) && Y->st[fr][fc] == YardLayout::Y_INSIDE && Y->inside * 10 >= nominal * 6;
}
// Whether gate `which` can be cut in this layout: both its gap's tiles fence,
// and the tile just inside each one inside.
static bool yard_gate_fits(const YardLayout& Y, const YardGate& g, int which) {
    for (int t = 0; t < 2; t++) {
        const int x = g.gap[t][0], y = g.gap[t][1];
        const int ix = which == 1 ? x + 1 : which == 2 ? x - 1 : x, iy = which == 0 ? y - 1 : y;
        if (Y.at(x, y) != YardLayout::Y_FENCE || Y.at(ix, iy) != YardLayout::Y_INSIDE) return false;
    }
    return true;
}

// A side gate's two gap tiles step back a column with the wall, so its two
// rows of road would end one off the other: the tile just inside the gap's
// outer tile squares the end, both rows stopping together in the opening (the
// user, 2026-12-19: "the trail stops right at the entrance"). False for the
// south gate, whose gap is level.
static bool yard_gate_end(const YardGate& g, int which, int* x, int* y) {
    if (which == 1) { *x = g.gap[1][0] + 1; *y = g.gap[1][1]; return true; }   // west: the lower tile's inside
    if (which == 2) { *x = g.gap[0][0] - 1; *y = g.gap[0][1]; return true; }   // east: the upper tile's
    return false;
}

// Stamps decorative tiles/overlays around a placed dungeon entrance.
// Uses existing tile primitives as a "temp" visual so each type is readable on the overworld:
//   graveyard → rock tombstones,  pyramid → sand clearing,
//   oasis → pond neighbors,       large tree → tree overlays.
// Ruins and stonehenge have none: their art carries its own fallen stone.
// cave has no surround — it sits embedded in a clifftop.
// biome is the site's biome_of() at placement (stored on the entrance record),
// for the archetypes whose exterior depends on where they stand.
static int stamp_dungeon_surround(Tilemap* map, DungeonEntranceType type, int biome,
                                  int ex, int ey, int sz) {
    int gates = 0;                      // a yard's (yard_gate), for the record
    // Only paint on flat biome tiles — skip water, cliffs, structures, other
    // entrances, and anything under a drawn cliff face (the ground beneath a
    // face is still a flat tile, so the id alone does not say).
    // The surround may spill over the seam; the footprint itself never does,
    // so it is tested in the unwrapped frame first and the tile is then read
    // through the wrap. Two tiles off each hard border, as before.
    auto surround_tile = [&](int& tx, int& ty) -> bool {
        if (tx >= ex && tx < ex+sz && ty >= ey && ty < ey+sz) return false;
        if (!in_world(&tx, &ty)) return false;
        if (!wrapx() && (tx < 2 || tx >= MAP_WIDTH-2))  return false;
        if (!wrapy() && (ty < 2 || ty >= MAP_HEIGHT-2)) return false;
        return true;
    };
    auto safe_base = [&](int tx, int ty, int tile_id) {
        if (!surround_tile(tx, ty)) return;
        if (tilemap_face_at(tx, ty)) return;
        int base = map->tiles[ty][tx];
        if (base != TILE_GRASS && base != TILE_MEADOW && base != TILE_PATH &&
            base != TILE_SAND  && base != TILE_SNOW   && base != TILE_WASTELAND) return;
        map->tiles[ty][tx]   = tile_id;
        map->overlay[ty][tx] = 0;
    };
    auto safe_ovl = [&](int tx, int ty, int ovl_id) {
        if (!surround_tile(tx, ty)) return;
        if (tilemap_face_at(tx, ty)) return;
        int base = map->tiles[ty][tx];
        if (base != TILE_GRASS && base != TILE_MEADOW && base != TILE_PATH &&
            base != TILE_SAND  && base != TILE_SNOW   && base != TILE_WASTELAND) return;
        map->overlay[ty][tx] = ovl_id;
    };

    // The yard's wall -- the fence or the brick wall -- a parallelogram in the
    // houses' oblique view, closed all the way round and moved in past what
    // it cannot stand on (yard_layout), the north behind the mausoleum, one
    // gate. Inside is the land's own ground with the gravestones on it, no
    // court (the user, 2026-12-19). `span` is the fence width and `H` its
    // height; L falls out of centring the north fence on the mausoleum
    // (ex, ex+1) so the entrance sits in the middle of the top row rather
    // than at the far-left corner. Parameterised because catacombs is the
    // same yard at a larger size (and the same in every other way).
    auto stamp_graveyard_yard = [&](int span, int H) {
        const int WALL = type == DUNGEON_ENT_CATACOMBS ? YARD_WALL_MARK : YARD_FENCE_MARK;
        // Its gates' candidates: each of the three whose gap the layout's
        // fence crosses square, with the yard inside it, and whose whole road
        // out is open ground. All are walled up while the roads are laid;
        // the one nearest a road opens after (the Roads), or a bare one if
        // none reaches (open_remote_yards).
        auto open = [&](int x, int y) {
            if (!in_world(&x, &y)) return false;
            if (!wrapx() && (x < 2 || x >= MAP_WIDTH - 2)) return false;
            if (!wrapy() && (y < 2 || y >= MAP_HEIGHT - 2)) return false;
            if (tilemap_face_at(x, y) || settled_at(map, x, y) || map->route[y][x] != ROUTE_NONE) return false;
            if (s_cliff_elev[y][x]) return false;                // the door's low ground: no road up a cliff
            int t = map->tiles[y][x], ov = map->overlay[y][x];
            return (t == TILE_GRASS || t == TILE_MEADOW || t == TILE_SAND || t == TILE_SNOW || t == TILE_WASTELAND)
                && (ov == 0 || ov == TILE_TREE || ov == TILE_DEAD_TREE);
        };
        YardLayout Y;
        yard_layout(map, type, ex, ey, sz, &Y);
        if (Y.moved) {
            s_yard_census[3] += Y.moved; s_yard_census[4]++;
            if (getenv("ROUTE_STATS")) fprintf(stderr, "  yard %d,%d: %d fence cells moved in\n", ex, ey, Y.moved);
        }
        YardGate gs[3];
        for (int w = 0; w < 3; w++) yard_gate(type, ex, ey, w, &gs[w]);
        for (int w = 0; w < 3; w++) {
            const YardGate& g = gs[w];
            bool ok = yard_gate_fits(Y, g, w) && open(g.ax, g.ay) && open(g.gap[0][0], g.gap[0][1]) && open(g.gap[1][0], g.gap[1][1]);
            for (int i = 0; i < g.n && ok; i++) ok = open(g.tile[i][0], g.tile[i][1]);
            if (ok) gates |= 1 << w;
        }
        if (!gates)                                          // never shut in: a gap that fits stays, road or no
            for (int w = 0; w < 3 && !gates; w++)
                if (yard_gate_fits(Y, gs[w], w)) gates = (1 << w) | GATE_BARE;
        if (!gates) gates = GATE_SOUTH | GATE_BARE;          // (door_ok sees one fits)
        auto gap = [&](int x, int y) {
            for (int w = 0; w < 3; w++)
                if (gates & (1 << w))
                    for (int t = 0; t < 2; t++) {
                        int gx = gs[w].gap[t][0], gy = gs[w].gap[t][1];
                        if (wrap_dx(x - gx) == 0 && wrap_dy(y - gy) == 0) return true;
                    }
            return false;
        };
        // The fence where the layout puts it, and the inside held as path
        // while the world is made, so nothing else is put down in it; it goes
        // back to the ground round it at the end, with no paving (lay_courts).
        (void)span;
        for (int r = 0; r < Y.R; r++)
            for (int c = 0; c < Y.W; c++) {
                const int x = Y.x_of(c, r), y = Y.T + r;
                if (Y.st[r][c] == YardLayout::Y_FENCE && !gap(x, y)) safe_ovl(x, y, WALL);
                else if (Y.st[r][c] == YardLayout::Y_FENCE) safe_ovl(x, y, 0);   // the gap: a tree or a rock in it gone
                else if (Y.st[r][c] == YardLayout::Y_INSIDE) safe_base(x, y, TILE_PATH);
            }
        // and each gate's road out, laid now as the villages' gate roads are,
        // so nothing is put down on it before the network comes to its end
        for (int w = 0; w < 3; w++) {
            if (!(gates & (1 << w)) || (gates & GATE_BARE)) continue;
            const YardGate& g = gs[w];
            for (int i = 0; i < g.n; i++) {
                int x = g.tile[i][0], y = g.tile[i][1];
                if (!in_world(&x, &y)) continue;
                s_stub_overlay.emplace(y * MAP_WIDTH + x, map->overlay[y][x]);   // put back if the gate is shut
                map->overlay[y][x] = 0;
                map->route[y][x] = ROUTE_ROAD;
                int bx = x, by = y + 1;                      // a tree's crown is drawn a tile up: not over it
                if (in_world(&bx, &by) && (map->overlay[by][bx] == TILE_TREE || map->overlay[by][bx] == TILE_DEAD_TREE)) {
                    s_stub_overlay.emplace(by * MAP_WIDTH + bx, map->overlay[by][bx]);
                    map->overlay[by][bx] = 0;
                }
            }
        }
    };

    // The ruins in the wasteland stand at the heart of a maze of broken stone
    // walls (the user, 2026-10-27, the overhaul's stage 2, after the Yume Nikki
    // references): runs across and back at 45 degrees -- the only ways the yard
    // walls join -- the doorway's own columns left open in front, dead ends to
    // either side. Only on bare ground; the art is laid over it after.
    if (type == DUNGEON_ENT_RUINS && biome == TILE_WASTELAND) {
        auto wall = [&](int x, int y) {
            int tx = x, ty = y;
            if (!surround_tile(tx, ty) || map->overlay[ty][tx] || map->tiles[ty][tx] != TILE_WASTELAND) return;
            safe_ovl(x, y, YARD_WALL_MARK);
        };
        auto run  = [&](int x0, int x1, int y) { for (int x = x0; x <= x1; x++) wall(ex + x, ey + y); };
        auto back = [&](int x, int y, int n) { for (int i = 0; i <= n; i++) wall(ex + x + i, ey + y - i); };
        if (sz >= 2) {                                      // the large ruins: art over ex-2..ex+3, ey-3..ey+1
            run(-6, -2, 4);  run(3, 7, 4);                  // the front, open before the door
            back(-6, 4, 3);  back(7, 4, 4);                 // its sides running back
            run(-1, 5, -6);                                 // behind
            run(-9, -7, 8);  run(6, 9, 8);                  // dead ends out in front
            back(-10, 1, 2);                                // and one off to the west
        } else {                                            // the small: art over ex-1..ex+1, ey-2..ey
            run(-4, -2, 3);  run(2, 4, 3);
            back(-4, 3, 2);  back(4, 3, 3);
            run(0, 3, -4);
            run(-7, -5, 6);
        }
    }

    switch (type) {
        case DUNGEON_ENT_GRAVEYARD_SM:
            // Small path clearing — gravestones are spawned as resource nodes later.
            // Stamp a 5×5 patch of path tiles so the clearing is visible before spawn.
            //for (int dy = -2; dy <= 2; dy++)
                //for (int dx = -2; dx <= 2; dx++)
                    //safe_base(ex+dx, ey+dy, TILE_PATH);
            break;

        case DUNGEON_ENT_GRAVEYARD_LG:
        case DUNGEON_ENT_CATACOMBS: {
            // The same yard either way; catacombs is simply a bigger one.
            int span, H;
            graveyard_yard_size(type, span, H);
            stamp_graveyard_yard(span, H);
            break;
        }

        case DUNGEON_ENT_PYRAMID:
            // No court: the pyramid stands on its own ground (the user,
            // 2026-12-18: "drop the yard around pyramid"); the road comes to
            // its door (on_ground).
            break;

        case DUNGEON_ENT_OASIS: {
            // A pool of real pond tiles north of the way in: a circle (the
            // user, 2026-10-13: "the oasis water should be circular"), its
            // middle straight up from the ladder on the line between two
            // rows, so its south edge is three tiles wide with the tile
            // straight north of the ladder in the middle -- the ladder stands
            // on the shore -- and the shoreline the game draws round any pond
            // rounds it off. The pool stays off the stamp's row and off the two cells
            // its palms (or boulders) stand up into, which are the art's
            // (entrance_art_for; this is the only kind whose surround and art
            // share ground).
            const float R = 2.5f;
            const float cx = ex + 0.5f, cy = ey - R;
            for (int ty = ey - 6; ty <= ey - 1; ty++)
                for (int tx = ex - 5; tx <= ex + 5; tx++) {
                    if (ty == ey - 1 && (tx == ex - 2 || tx == ex + 2)) continue;
                    float dx = tx + 0.5f - cx, dy = ty + 0.5f - cy;
                    if (dx * dx + dy * dy <= R * R) {
                        safe_base(tx, ty, TILE_POND);
                        int wx = tx, wy = ty;
                        if (in_world(&wx, &wy) && map->tiles[wy][wx] == TILE_POND)
                            map->overlay[wy][wx] = OASIS_WATER_CELL;
                    }
                }
            // In snow it is a hot spring: steam rises off a third of its water,
            // picked by position like the shape. The overlay only marks the
            // tile; the depth pass plays the puff over it (is_steam_cell).
            if (biome == TILE_SNOW)
                for (int ty = ey - 6; ty <= ey - 1; ty++)
                    for (int tx = ex - 5; tx <= ex + 5; tx++) {
                        int wx = tx, wy = ty;
                        if (!in_world(&wx, &wy) || map->overlay[wy][wx] != OASIS_WATER_CELL) continue;
                        if (((unsigned int)wx * 2654435761u ^ (unsigned int)wy * 40503u) % 3 == 0)
                            map->overlay[wy][wx] = steam_cell(0);
                    }
            break;
        }

        case DUNGEON_ENT_LARGE_TREE:
            // Same as other dungeons — no special surround, just the entrance tile
            break;

        default: // CAVE — no surround, already embedded in clifftop terrain
            break;
    }
    return gates;
}

// Maps entrance type to the tile ID stamped on the overworld.
static int entrance_tile_id(DungeonEntranceType type) {
    switch (type) {
        case DUNGEON_ENT_CAVE:         return TILE_DUNGEON_CAVE;
        case DUNGEON_ENT_RUINS:        return TILE_DUNGEON_RUINS;
        case DUNGEON_ENT_GRAVEYARD_SM: return TILE_DUNGEON_GRAVEYARD_SM;
        case DUNGEON_ENT_GRAVEYARD_LG: return TILE_DUNGEON_GRAVEYARD_LG;
        // Catacombs has no tile of its own and borrows the large graveyard's --
        // see the note on DUNGEON_ENT_CATACOMBS. The archetype is read from the
        // entrance record, so nothing downstream can tell the difference.
        case DUNGEON_ENT_CATACOMBS:    return TILE_DUNGEON_GRAVEYARD_LG;
        case DUNGEON_ENT_OASIS:        return TILE_DUNGEON_OASIS;
        case DUNGEON_ENT_PYRAMID:      return TILE_DUNGEON_PYRAMID;
        case DUNGEON_ENT_STONEHENGE:   return TILE_DUNGEON_STONEHENGE;
        case DUNGEON_ENT_LARGE_TREE:   return TILE_DUNGEON_LARGE_TREE;
        default:                       return TILE_DUNGEON;
    }
}

// Join a set of places with worn routes: a minimum spanning tree over them,
// each edge routed as the shortest branch from the track already laid to the
// place being joined — going round what it cannot cross and bridging what it
// can — then smoothed and drifted so it reads as a track rather than a line
// someone drew. The tree says who joins whom and in what order; the ground
// decides where the branch leaves the network (see the note at the edge loop).
//
// Extracted from the wasteland-trail pass so roads between settlements can use
// the same router. Everything biome-specific is a predicate the caller supplies:
//
//   is_region   ground a route may be laid on
//   is_lava     the gap it may bridge, including decks already laid
//   is_raw_gap  the tile a deck may be laid over
//   in_moat     where a crossing is forbidden outright
//   paintable   the ground the route may be laid over
//   spillable   the tile the stroke's OUTER edge may overwrite as well. The
//               route is planned on the middle tile of a three-wide track, and
//               the two beside it can easily fall outside the ground the route
//               was allowed to follow -- along the edge of the wasteland, most
//               of all. Refusing them there is what makes a track two wide, so
//               this is the ground it may lean onto instead.
//
// connect_all is how hard the caller wants the network held together, and the
// two callers want opposite things.
//
// Trails pass false. A wasteland with one dungeon still wants a track leading
// away from the mouth, so a lone node runs a stub out into the waste; and a
// spanning-tree edge that will not route is dropped, because a trail that
// cannot get there is a trail that was not meant to be.
//
// Roads pass true. A lone settlement does not want a road to nowhere -- a road
// goes *between* places -- so there is no stub. But a settlement left off the
// network is a settlement the player cannot drive to, so a dropped edge is
// retried against the next-nearest settlement across the break until the whole
// set is one network or nothing is left to try.
//
// reach, when not 0, is a third way, the dungeon trails': every node branches
// on its own to the nearest track already laid -- a road, or a trail this call
// laid that reaches one -- no further than `reach` tiles off (a box) and
// reach + reach / 3 long. Nodes are never joined to each other, and a node with
// nothing in reach gets nothing, not a stub. Pass connect_all false with it.
// Every reach-only step is behind `if (reach)`, so roads route as before.
//
// The names are the wasteland's because the code is, unchanged, and renaming a
// six-hundred-line body is how a refactor that was meant to change nothing ends
// up changing something.
// Which edge painted each route tile, and which tiles more than one edge
// painted. A diagnostic for tools/shot.cpp's SHOT_TRAIL view, allocated only
// when ROUTE_OWNER_TRACE is set in the environment, so the game never pays for
// it. It exists because "is this wide stretch one stroke or two" cannot be
// answered from the finished route layer, and the two have different causes:
// one stroke too wide is the painter, two side by side is the planner.
int tilemap_debug_entrance_art(const Tilemap* map, int* whole) {
    int n = 0;
    *whole = 0;
    for (int i = 0; i < map->num_dungeon_entrances; i++) {
        const DungeonEntrance& e = map->dungeon_entrances[i];
        const EntranceArt* a = entrance_art_for(e.type, e.size, e.biome);
        if (!a) continue;
        n++;
        bool ok = true;
        for (int cy = 0; cy < a->h && ok; cy++)
            for (int cx = 0; cx < a->w && ok; cx++) {
                if (!a->has(cx, cy)) continue;
                int x, y, id;
                entrance_art_tile(*a, e.x, e.y, cx, cy, &x, &y, &id);
                ok = in_world(&x, &y) && map->overlay[y][x] == id;
                if (!ok)
                    printf("  broken: entrance %d,%d cell %d,%d -> tile %d overlay %d route %d\n",
                           e.x, e.y, cx, cy, map->tiles[y][x], map->overlay[y][x], map->route[y][x]);
            }
        *whole += ok;
    }
    return n;
}

// PIECE_TRACE: the tiles the old line-following stroke laid rather than the
// 45-degree pieces, and why (1 near a bridge, 2 a bridge's bank, 3 an edge's
// end, 4 a stretch the pieces were refused, 5 no tile laid before it).
static std::vector<uint8_t> g_old_stroke;
static int s_lanes[2];   // ROUTE_STATS: lanes laid as a designed shape, routed
static int s_appr[2];    // ROUTE_STATS: branches out of a place given a designed approach, walked all the way
static int s_pf[8];   // PIECE_TRACE: stretches laid whole, stopped short
const uint8_t* tilemap_debug_old_stroke() { return g_old_stroke.empty() ? nullptr : g_old_stroke.data(); }
static std::vector<uint16_t> g_route_owner;
static std::vector<uint8_t>  g_route_multi;
const uint8_t* tilemap_debug_route_multi() {
    return g_route_multi.empty() ? nullptr : g_route_multi.data();
}
const uint16_t* tilemap_debug_route_owner() {
    return g_route_owner.empty() ? nullptr : g_route_owner.data();
}

template <typename InRegion, typename IsGap, typename IsRawGap,
          typename Forbidden, typename Paintable, typename Spillable>
static void route_network(Tilemap* map, unsigned int route_seed,
                          const std::vector<std::pair<int,int>>& nodes,
                          InRegion is_region, IsGap is_lava, IsRawGap is_raw_gap,
                          Forbidden in_moat, Paintable paintable, Spillable spillable,
                          uint8_t route_kind, int bridge_tile,
                          int EDGE_CLEARANCE, int ENDPOINT_FREE, int ANCHOR_SEARCH,
                          int BRIDGE_MAX, int BRIDGE_GAP, bool connect_all, int reach = 0,
                          int fork_clear = 4, const std::vector<int8_t>* node_entry = nullptr,
                          int no_retry_from = INT_MAX)
{
        s_route_nodes = (int)nodes.size();
        s_route_anchors = 0;
        s_route_lone = 0;
        // Owners restart per network (edge numbers are per call); the
        // multi-edge marks accumulate across both, since a tile is a tile.
        if (getenv("ROUTE_OWNER_TRACE")) {
            g_route_owner.assign((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
            if (g_route_multi.empty()) g_route_multi.assign((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
        }
        s_trail_edges = s_trail_unroutable = s_trail_tooshort = 0;
        memset(s_pf, 0, sizeof(s_pf));
        memset(s_lanes, 0, sizeof(s_lanes));
        memset(s_appr, 0, sizeof(s_appr));
        if (getenv("PIECE_TRACE") && g_old_stroke.empty()) g_old_stroke.assign((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
        // Asked for rather than required: the
        // router gives it up a tile at a time until a way through appears, so
        // this is how far from the border a trail would like to run, not how
        // far it must. Three was enough to stop trails tracing the rim but left
        // them well inside it — routed at a mean of five tiles' clearance where
        // the wasteland's own mean was nine — because a shortest path still
        // hugs the inside of a bend once it is clear of the margin.
        const int DX4[4] = {1,-1,0,0}, DY4[4] = {0,0,1,-1};
        // The step a span takes along each of those: level going east or west,
        // and a tile over for every row going north or south. A deck running
        // back is drawn slanted, up and to the right, as the wharf's is (the
        // user, 2026-10-13: "bridges should be like boardwalks. completely
        // straight and using the oblique projection"), so that is the line
        // its tiles lie on, bank to bank.
        const int SPAN_DX[4] = {1,-1,-1,1}, SPAN_DY[4] = {0,0,1,-1};
        // A trail comes to a bridge in line with it (the user, 2026-10-13:
        // "when a trail goes towards a bridge it must be the classic oblique
        // projection style for a decent ammount of distance before joining
        // with the bridge to make the transition not jnarring"). So a crossing
        // is one straight LINE: BRIDGE_RUN tiles of run-up, the span, and
        // BRIDGE_RUN more, all on the span's own step. Level, the run-up is
        // plain track. Lying back it is the band drawn slanted (track_slant),
        // with one more tile at each end -- a lead -- where the winding track
        // comes to it from below or above.
        //
        // The two by two of track the winding track is given at a line's end,
        // the gap lying along d from it: in line with what it runs into.
        const int BANK_OX[4] = {-1,0,-1,-1}, BANK_OY[4] = {0,0,-1,0};
        // A line being walked by the search: the tile after each of its
        // tiles, and where each was come from. Walking a line is a state of
        // its own -- a tile's number + NT in the search's queue, where a
        // pace's is the tile's number alone -- because a run-up crosses
        // ground the search has usually reached already by pacing, from some
        // other side, and that is no reason it cannot be walked along.
        // What a search claimed is given back after it.
        const int NT = MAP_WIDTH * MAP_HEIGHT;
        std::vector<int> linenext((size_t)MAP_WIDTH * MAP_HEIGHT, -1), claimed, line;
        std::unordered_map<int, int> lineprev;
        // How long a run-up the line over a gap tile was given: BRIDGE_RUN,
        // or BRIDGE_RUN_SHORT where a branch could not be routed with that
        // (the lenient pass) -- a short run-up rather than a place with no
        // road to it. Written when a line is claimed, read when it is laid.
        const int BRIDGE_RUN_SHORT = 2;
        std::vector<uint8_t> linerun((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
        // The decks laid so far: 1 on the tiles of a deck's line where it
        // lies across, 2 where it runs back, 3 on everything else it stands
        // on or is drawn over. A later route may follow a deck along its own
        // line and may not cross one any other way: two decks through each
        // other are neither one's drawing.
        std::vector<uint8_t> deckline((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
        std::vector<uint8_t> seen((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
        std::vector<uint8_t> incomp((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
        std::vector<uint8_t> nearedge((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
        std::vector<int> prev((size_t)MAP_WIDTH * MAP_HEIGHT, -1);
        // How much ground a route still owes before it may cross again. Two
        // crossings back to back meet at a corner and fuse into one L-shaped
        // deck, which is neither three wide nor going one way.
        std::vector<uint8_t> cool((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
        std::vector<int> comp, route, touched, path, rimq;
        // The track already laid that an edge may branch from: 2 on a tile a
        // branch may start from, 1 on a deck (walked through, never started
        // from), 0 elsewhere. nettouched is what to clear afterwards.
        // Bits 1-2: 2 on a tile a branch may end at, 1 on a deck (walked
        // through, never ended on). Bit 4: seen by the flood this edge, which
        // is separate so the flood can pass THROUGH a tile the other network
        // pre-marked without disturbing that mark -- otherwise two pieces of
        // trail joined only by a road could not see each other, and the next
        // node routed to the road sixty tiles away instead of the trail three
        // tiles away, side by side with it the whole way.
        std::vector<int> nettouched, netq;
        std::vector<uint8_t> onnet((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
        // reach: the nodes that have their trail, across components (a node
        // whose anchor box touches two would otherwise get two).
        std::vector<uint8_t> served(reach ? nodes.size() : 0, 0);
        int n_served = 0;
        // reach: ground a branch may not cross -- an earlier trail's last
        // stretch to its door (FORK_CLEAR) and two tiles round it. Walked
        // along, it laid a second trail beside the first, and the two closed
        // into rings (the user, 2026-11-09, a screenshot of two).
        std::vector<uint8_t> nogo(reach ? (size_t)MAP_WIDTH * MAP_HEIGHT : 0, 0);
        // For a network that does not have to hold itself together (trails),
        // every tile the OTHER network laid is somewhere a branch may end: a
        // trail that reaches a road has arrived. Marked once and never
        // cleared -- the per-edge flood only touches tiles it found at zero.
        // Roads keep to their own network: their retries join two separate
        // pieces by reachability, and a foreign track would fake a join.
        if (!connect_all)
            for (int y = 0; y < MAP_HEIGHT; y++)
                for (int x = 0; x < MAP_WIDTH; x++)
                    if (map->route[y][x] != ROUTE_NONE && (reach || map->route[y][x] != route_kind))   // reach: any track
                        onnet[(size_t)y * MAP_WIDTH + x] = track_slant(map->overlay[y][x]) == SLANT_NONE ? 2 : 1;   // a run-up is its bridge's
        unsigned int ts = route_seed;

        // A bridge is a straight run and nothing else: one direction, three
        // tiles wide, and short. So lava is not ground the route wanders over —
        // it is a gap the route may step across in one move, in a straight line
        // and only where the crossing is brief. Anything wider is gone around.
        //
        // Letting the route treat lava as ordinary ground, which is what it did
        // before, gave crossings that curved with the trail and sprawled wider
        // than the trail at every turn, because the brush was sweeping a
        // wandering line over a channel rather than laying a span across it.

        // Lava a bridge is allowed to cross.
        auto spannable = [&](int x, int y) {
            return is_lava(x, y) && !in_moat(x, y);
        };


        // Is there a crossing from ground at (x,y) straight out along d — over
        // nothing but spannable lava, landing on ground no more than
        // BRIDGE_MAX tiles away? Returns where it lands, or -1.
        //
        // Used to work out what belongs to the same wasteland, where all that
        // matters is whether a route could get across. The route itself does
        // not step this way; it walks the channel a tile at a time, so that
        // crossing costs what it is worth.
        auto span_from = [&](int x, int y, int d) {
            int nx = x + SPAN_DX[d], ny = y + SPAN_DY[d];
            if (!in_world(&nx, &ny) || !spannable(nx, ny)) return -1;
            for (int k = 1; k <= BRIDGE_MAX; k++) {
                nx += SPAN_DX[d]; ny += SPAN_DY[d];
                if (!in_world(&nx, &ny)) return -1;
                if (spannable(nx, ny)) continue;
                return is_region(nx, ny) ? ny * MAP_WIDTH + nx : -1;
            }
            return -1;
        };

        // Each place's ground: the nearest tile of region to it, within
        // ANCHOR_SEARCH. A place belongs to that ground's piece alone. Anchored
        // in every piece within reach, two hundred country-road places strung
        // roads between themselves across every cut-off clearing near them,
        // going nowhere (2026-12-16).
        std::vector<int> home(nodes.size(), -1);
        for (size_t ni2 = 0; ni2 < nodes.size(); ni2++) {
            const int ex = nodes[ni2].first, ey = nodes[ni2].second;
            int bestd = INT_MAX;
            for (int r = 0; r <= ANCHOR_SEARCH && r * r <= bestd; r++)
                for (int dy = -r; dy <= r; dy++)
                    for (int dx = -r; dx <= r; dx++) {
                        if (std::max(abs(dx), abs(dy)) != r) continue;      // the ring at r
                        int nx = ex + dx, ny = ey + dy;
                        if (!in_world(&nx, &ny) || !is_region(nx, ny) || is_lava(nx, ny)) continue;
                        int dd = dx * dx + dy * dy;
                        if (dd < bestd) { bestd = dd; home[ni2] = ny * MAP_WIDTH + nx; }
                    }
        }
        for (int y0 = 0; y0 < MAP_HEIGHT && !s_gen_cancel; y0++) {
            for (int x0 = 0; x0 < MAP_WIDTH; x0++) {
                size_t i0 = (size_t)y0 * MAP_WIDTH + x0;
                if (seen[i0] || !is_region(x0, y0)) continue;

                comp.clear();
                comp.push_back((int)i0);
                seen[i0] = 1;
                for (size_t h = 0; h < comp.size(); h++) {
                    int qx = comp[h] % MAP_WIDTH, qy = comp[h] / MAP_WIDTH;
                    // Ground across a bridgeable channel belongs to the same
                    // wasteland: it is somewhere a trail can get to, so the
                    // dungeons either side of a narrow channel are joined to
                    // each other rather than each getting a trail of its own.
                    // Across a channel too wide to bridge they are not, and the
                    // two sides are two regions — which is right, since there
                    // is no way between them.
                    for (int d = 0; d < 4; d++) {
                        int sp = span_from(qx, qy, d);
                        if (sp < 0 || seen[sp]) continue;
                        seen[sp] = 1;
                        comp.push_back(sp);
                    }
                    for (int d = 0; d < 4; d++) {
                        int nx = qx + DX4[d], ny = qy + DY4[d];
                        if (!in_world(&nx, &ny)) continue;
                        size_t ni = (size_t)ny * MAP_WIDTH + nx;
                        if (seen[ni] || !is_region(nx, ny)) continue;
                        seen[ni] = 1;
                        comp.push_back((int)ni);
                    }
                }
                for (int c : comp) incomp[c] = 1;

                // An entrance stamp overwrites the ground it sits on, so the
                // dungeon tile itself is not part of the region. Anchor to the
                // nearest walkable tile of this wasteland instead, and if there
                // is none within reach the dungeon belongs to somewhere else.
                //
                // Not to lava, near as it might be: an anchor is where a trail
                // begins, and one out in a channel would start it on a stretch
                // of bridge going nowhere.
                std::vector<int> anchors, anchor_node;
                for (size_t ni2 = 0; ni2 < nodes.size(); ni2++) {
                    if (reach && served[ni2]) continue;
                    int ex = nodes[ni2].first;
                    int ey = nodes[ni2].second;
                    const int best = home[ni2];
                    if (best >= 0 && !incomp[best]) continue;   // its ground is another piece's
                    if (best >= 0) { anchors.push_back(best); anchor_node.push_back((int)ni2); }
                }
                s_route_anchors += (int)anchors.size();
                if (anchors.size() == 1) s_route_lone++;

                // Endpoints as tiles, and the same edges as anchor indices. The
                // router works in tiles; holding the network together works in
                // anchors, because that is what has to end up in one piece.
                std::vector<std::pair<int,int>> edges, edge_idx;
                if (reach) {
                    // Each on its own, to the track: an edge from a node to
                    // itself, whose branch stops at the first track it meets.
                    for (size_t i = 0; i < anchors.size(); i++) {
                        edges.push_back({ anchors[i], anchors[i] });
                        edge_idx.push_back({ (int)i, -1 });
                    }
                } else if (anchors.size() >= 2) {
                    // Minimum spanning tree over the dungeons, by Prim: grow
                    // the tree one dungeon at a time, always taking the nearest
                    // one still outside it.
                    std::vector<bool> intree(anchors.size(), false);
                    intree[0] = true;
                    for (size_t added = 1; added < anchors.size(); added++) {
                        int ba = -1, bb = -1; double bestd = 1e18;
                        for (size_t a = 0; a < anchors.size(); a++) {
                            if (!intree[a]) continue;
                            int ax = anchors[a] % MAP_WIDTH, ay = anchors[a] / MAP_WIDTH;
                            for (size_t b = 0; b < anchors.size(); b++) {
                                if (intree[b]) continue;
                                int bx = anchors[b] % MAP_WIDTH, by = anchors[b] / MAP_WIDTH;
                                double ddx = wrap_dx(ax - bx), ddy = wrap_dy(ay - by);
                                double dd = ddx*ddx + ddy*ddy;
                                if (dd < bestd) { bestd = dd; ba = (int)a; bb = (int)b; }
                            }
                        }
                        if (bb < 0) break;
                        intree[bb] = true;
                        edges.push_back({ anchors[ba], anchors[bb] });
                        edge_idx.push_back({ ba, bb });
                    }
                } else if (anchors.size() == 1 && !connect_all) {
                    // A lone dungeon has nothing to join. Rather than leave the
                    // wasteland bare, run its path out toward the point furthest
                    // away — a track leading somewhere from the mouth. Pairing
                    // it with a dungeon in another wasteland is not an option:
                    // a trail cannot leave the biome to get there.
                    //
                    // The literal furthest point of an elongated wasteland
                    // almost always sits right against its outer border, which
                    // made the route to it run along that border for most of
                    // its length instead of just ending out in the waste. Only
                    // consider points with a clearance ring of the same
                    // component around them, so the target — and the path
                    // approaching it — stays away from the edge.
                    //
                    // The same ring the route wants, so the target is somewhere
                    // the route can reach without giving that up. A smaller one
                    // let the target sit up a narrow arm or spit, and a route
                    // has no way to travel a five-wide arm except along its
                    // edge, however much clearance it would rather have.
                    const int EDGE_MARGIN = EDGE_CLEARANCE;
                    int a = anchors[0];
                    int ax = a % MAP_WIDTH, ay = a / MAP_WIDTH;
                    auto is_deep = [&](int px2, int py2) {
                        for (int dy = -EDGE_MARGIN; dy <= EDGE_MARGIN; dy++)
                            for (int dx = -EDGE_MARGIN; dx <= EDGE_MARGIN; dx++) {
                                int nx = px2 + dx, ny = py2 + dy;
                                if (!in_world(&nx, &ny)) return false;
                                if (!incomp[(size_t)ny * MAP_WIDTH + nx]) return false;
                            }
                        return true;
                    };
                    // The wasteland is one country now, not a patch: the
                    // furthest point can be the better part of a thousand
                    // tiles off. The track runs STUB_MAX at most.
                    const long STUB_MAX2 = 120L * 120L;
                    int pick = -1; long bestd = -1;
                    for (int c : comp) {
                        int px2 = c % MAP_WIDTH, py2 = c / MAP_WIDTH;
                        if (is_lava(px2, py2)) continue;   // no track ends mid-bridge
                        if (!is_deep(px2, py2)) continue;
                        long wdx = wrap_dx(px2 - ax), wdy = wrap_dy(py2 - ay), dd = wdx*wdx + wdy*wdy;
                        if (dd > bestd && dd <= STUB_MAX2) { bestd = dd; pick = c; }
                    }
                    if (pick < 0) {
                        // No point has full clearance — a thin sliver of a
                        // wasteland. Fall back to the plain furthest point
                        // rather than leave the lone dungeon without a trail.
                        for (int c : comp) {
                            int px2 = c % MAP_WIDTH, py2 = c / MAP_WIDTH;
                            if (is_lava(px2, py2)) continue;
                            long wdx = wrap_dx(px2 - ax), wdy = wrap_dy(py2 - ay), dd = wdx*wdx + wdy*wdy;
                            if (dd > bestd && dd <= STUB_MAX2) { bestd = dd; pick = c; }
                        }
                    }
                    // The far end is a point in the waste, not an anchor, so
                    // there is nothing for it to be joined to.
                    if (pick >= 0) { edges.push_back({ a, pick }); edge_idx.push_back({ 0, -1 }); }
                }

                if (!edges.empty()) {
                    // Tiles of *this* wasteland. The smoothing and the paint
                    // fallback below have to ask this rather than is_region:
                    // is_region accepts any wasteland, so a point drifting
                    // across a thin barrier into the neighbouring one passes
                    // it, the fallback is skipped, and paint_trail then refuses
                    // the tile for not belonging here — leaving a silent gap
                    // that breaks the trail in two.
                    auto in_this = [&](int x, int y) {
                        return in_world(&x, &y) && incomp[(size_t)y * MAP_WIDTH + x];
                    };
                    // A gap tile at a position that may lie over the seam.
                    auto lava_at = [&](int x, int y) {
                        return in_world(&x, &y) && is_lava(x, y);
                    };

                    // Keep the route off the wasteland's own border, for the
                    // same reason it is kept off lava. A shortest path through
                    // a curved region hugs the inside of the bend, so the
                    // clearance around the target was not enough on its own:
                    // the route reaching a target well out in the waste still
                    // ran along the rim for most of its length.
                    //
                    // How far in each tile is, up to EDGE_CLEARANCE, by growing
                    // the rim inward that many times: 1 for a tile against the
                    // border, 0 for anything deeper than the margin. It is a
                    // depth rather than a flag because the router gives the
                    // margin up a tile at a time — banning tiles outright would
                    // cost a narrow arm of a wasteland the rule altogether,
                    // since every tile in a five-wide neck is within three of
                    // the border and there would be no way through at all.
                    //
                    // With the drift clamped to two tiles and a radius-one
                    // brush, a route three tiles in leaves the painted trail
                    // clear of the border at worst.
                    //
                    // Lava is not the border for this purpose, whatever the
                    // routing graph thinks of it. The margin exists to keep the
                    // trail off the edge of the biome, and a channel running
                    // through the middle of one is not that — treating it as
                    // border would push the route six tiles clear of every
                    // shore and leave it unable to reach a crossing at all.
                    rimq.clear();
                    for (int c : comp) {
                        int qx = c % MAP_WIDTH, qy = c / MAP_WIDTH;
                        bool onrim = false;
                        for (int dy = -1; dy <= 1 && !onrim; dy++)
                            for (int dx = -1; dx <= 1; dx++) {
                                int nx = qx + dx, ny = qy + dy;
                                if (in_this(nx, ny)) continue;
                                if (lava_at(nx, ny)) continue;
                                onrim = true; break;
                            }
                        if (onrim) { nearedge[c] = 1; rimq.push_back(c); }
                    }
                    for (int depth = 1, lo = 0, hi = (int)rimq.size();
                         depth < EDGE_CLEARANCE; depth++, lo = hi, hi = (int)rimq.size()) {
                        for (int h = lo; h < hi; h++) {
                            int qx = rimq[h] % MAP_WIDTH, qy = rimq[h] / MAP_WIDTH;
                            for (int dy = -1; dy <= 1; dy++)
                                for (int dx = -1; dx <= 1; dx++) {
                                    int nx = qx + dx, ny = qy + dy;
                                    // The depth spreads over the gap as well as
                                    // the ground. A channel is not a rim, but
                                    // a channel running INSIDE the clearance
                                    // band is inside the band, and leaving it
                                    // out gave the strict pass a loophole: the
                                    // ground beside a cliff was refused, the
                                    // lava beside it was not, so a route that
                                    // could have walked three tiles of bank
                                    // crossed the channel instead and joined
                                    // the network on the far side -- a second
                                    // deck four tiles from the first, at every
                                    // cave mouth a channel passes. Refused in
                                    // the strict pass, the crossing falls to
                                    // the lenient one, which takes the bank.
                                    if (!in_world(&nx, &ny)) continue;
                                    if (!in_this(nx, ny) && !spannable(nx, ny)) continue;
                                    size_t ni = (size_t)ny * MAP_WIDTH + nx;
                                    if (nearedge[ni]) continue;
                                    nearedge[ni] = (uint8_t)(depth + 1);
                                    rimq.push_back((int)ni);
                                }
                        }
                    }

                    size_t cur_edge = 0;   // which edge is painting, for the owner trace
                    // Whether the stroke may take a tile. Never bleed into a
                    // neighbouring wasteland across a thin barrier: that
                    // leaves a scrap of trail somewhere it was not asked for.
                    // A tile of the stroke is in the region the route was
                    // planned on, or leans onto ground the route itself could
                    // not follow -- measured, that is where 70% of the trail's
                    // narrow stretches came from: the wasteland simply runs
                    // out under the edge of the track. It has to be TOUCHING
                    // the region to lean, which is what incomp was really
                    // guarding -- not "stay off other ground" but "never step
                    // over a thin barrier into the next wasteland and leave a
                    // scrap of trail there".
                    auto can_paint = [&](int* px2, int* py2) {
                        if (!in_world(px2, py2)) return false;
                        size_t pi = (size_t)*py2 * MAP_WIDTH + *px2;
                        if (incomp[pi] && paintable(*px2, *py2)) return true;
                        if (!spillable(*px2, *py2)) return false;
                        for (int d = 0; d < 4; d++)
                            if (in_this(*px2 + DX4[d], *py2 + DY4[d])) return true;
                        return false;
                    };
                    // Two tiles square, so the stroke is two across: what a
                    // town street takes up, and what the track is drawn inside
                    // (draw_track cuts its band back from the stroke's edge, so
                    // a stretch one tile across draws as nothing at all). Which
                    // two by two, of the four that hold the route's tile, is
                    // the one used last while all of it can be painted, and
                    // otherwise the first that can: beside lava or a castle's
                    // wall the stroke steps aside rather than lose a tile.
                    // (It was a plus three across, the least a nine-slice could
                    // put a fill in.)
                    int brush_ox = 0, brush_oy = 0;
                    int old_mark = 0;   // PIECE_TRACE: why the stroke now laid is not pieces
                    auto mark_old = [&](size_t pi) { if (old_mark && !g_old_stroke.empty()) g_old_stroke[pi] = (uint8_t)old_mark; };
                    auto paint_trail = [&](int ix, int iy) {
                        // (track already there counts: the lanes may not lay over a track, so
                        // each block overlapping the last one slid the brush aside, and a lane
                        // came out a staircase of lumps -- the user's feedback, 2026-12-17)
                        auto whole = [&](int ox, int oy) {
                            for (int k = 0; k < 4; k++) {
                                int px2 = ix + ox + (k & 1), py2 = iy + oy + (k >> 1);
                                int wx = px2, wy = py2;
                                if (in_world(&wx, &wy) && map->route[wy][wx] != ROUTE_NONE) continue;
                                if (!can_paint(&px2, &py2)) return false;
                            }
                            return true;
                        };
                        if (!whole(brush_ox, brush_oy))
                            for (int k = 0; k < 4; k++)
                                if (whole(-(k & 1), -(k >> 1))) { brush_ox = -(k & 1); brush_oy = -(k >> 1); break; }
                        for (int k = 0; k < 4; k++) {
                            int px2 = ix + brush_ox + (k & 1), py2 = iy + brush_oy + (k >> 1);
                            if (!can_paint(&px2, &py2)) continue;
                            size_t pi = (size_t)py2 * MAP_WIDTH + px2;
                            // The ground stays exactly what it was. A track is
                            // worn INTO a place, not laid instead of it.
                            map->route[py2][px2] = route_kind;
                            mark_old(pi);
                            if (!(onnet[pi] & 3)) { onnet[pi] |= 2; nettouched.push_back(pi); }
                            if (!g_route_owner.empty()) {
                                uint16_t o = g_route_owner[pi];
                                if (o && o != (uint16_t)(cur_edge + 1)) g_route_multi[pi] = 1;
                                g_route_owner[pi] = (uint16_t)(cur_edge + 1);
                            }
                            // Nothing grows on a trail. Trees, dead trees,
                            // rocks and ore are all scattered long before the
                            // route through them is known, so they are cleared
                            // here rather than tested for at placement — the
                            // same reason the overlays beside water are swept
                            // afterwards. (A deck's end lies over its bank,
                            // and is no growth.)
                            if (!is_boardwalk(map->overlay[py2][px2])) map->overlay[py2][px2] = 0;
                        }
                    };

                    // One tile of track laid outright, as the brush lays it: a
                    // bridge's run-up.
                    auto lay_track = [&](int px2, int py2) {
                        if (!can_paint(&px2, &py2)) return;
                        size_t pi = (size_t)py2 * MAP_WIDTH + px2;
                        map->route[py2][px2] = route_kind;
                        mark_old(pi);
                        if (!(onnet[pi] & 3)) { onnet[pi] |= 2; nettouched.push_back(pi); }
                        if (!is_boardwalk(map->overlay[py2][px2])) map->overlay[py2][px2] = 0;
                    };

                    // A bridge, whole, with its run-ups: n tiles of gap from
                    // (ax, ay), east from there or -- `back` -- north and a
                    // tile over every row. It is a boardwalk, the wharf's own
                    // (tools/town1_layout.py bridge_across, bridge_back): the
                    // tiles the feet cross on are the two beside its line, and
                    // its drawing is laid over them and the banks from the
                    // piece for its length, the floor everywhere, the posts
                    // only where they stand in the gap. Never over a building
                    // or another deck. (The tiles are what the router and the
                    // map read; the feet go by the floor's own pixels,
                    // tilemap_pixel_solid.)
                    //
                    // Level, the run-up is BRIDGE_RUN tiles of plain track
                    // each side on the deck's two rows. Lying back it is in
                    // the piece: marker cells the track is drawn slanted over
                    // (track_slant), and a two by two of plain track at each
                    // end, the lead.
                    auto lay_bridge = [&](int ax, int ay, int n, bool back, int run) {
                        s_bridges_laid++;
                        s_bridges_short += run < BRIDGE_RUN;
                        for (int k = 0; k < n; k++)
                            for (int side = 0; side < 2; side++) {
                                int px2 = ax + k + (back ? side : 0), py2 = back ? ay - k : ay + side;
                                if (!in_world(&px2, &py2)) continue;
                                if (!is_raw_gap(px2, py2)) continue;
                                if (in_moat(px2, py2)) continue;
                                // over the void a deck is a causeway, whoever lays it
                                map->tiles[py2][px2]   = map->tiles[py2][px2] == TILE_LAVA ? (int)TILE_WASTE_BRIDGE : bridge_tile;
                                map->overlay[py2][px2] = 0;
                                deckline[(size_t)py2 * MAP_WIDTH + px2] = side ? 3 : back ? 2 : 1;
                            }
                        if (n > BRIDGE_ART_MAX) return;
                        const int w = back ? 2 * BRIDGE_RUN + n + 2 : n + 4, h = back ? 2 * BRIDGE_RUN + n : 4;
                        const int gx = back ? ax - BRIDGE_RUN - 1 : ax - 2, gy = back ? ay - BRIDGE_RUN - n + 1 : ay;
                        const unsigned short* cells = back ? BRIDGE_NS + BRIDGE_NS_AT[n] : BRIDGE_EW + BRIDGE_EW_AT[n];
                        // of a piece lying back, the rows of its run-ups that this one has
                        const int j0 = back ? BRIDGE_RUN - run : 0, j1 = back ? h - (BRIDGE_RUN - run) : h;
                        for (int j = j0; j < j1; j++)
                            for (int i = 0; i < w; i++) {
                                int v = cells[j * w + i], px2 = gx + i, py2 = gy + j;
                                if (!v || !in_world(&px2, &py2)) continue;
                                int ov = map->overlay[py2][px2];
                                if (entrance_art_role(ov) != ART_NONE || is_yard_wall(ov) || is_boardwalk(ov)) continue;
                                if ((v & BRIDGE_SKIRT) && !is_lava(px2, py2)) continue;
                                ov = TILE_TOWN0_BASE + TOWN1_DECK_ROW0 * TOWN0_SHEET_COLS + (v & ~BRIDGE_SKIRT) - 1;
                                map->overlay[py2][px2] = ov;
                                uint8_t& on_line = deckline[(size_t)py2 * MAP_WIDTH + px2];
                                if (!on_line) on_line = 3;
                                // the slanted run-up is track where its band covers most of the tile
                                if (track_slant(ov) != SLANT_NONE && track_slant(ov) >= 0) {
                                    int tx = px2, ty = py2;
                                    if (can_paint(&tx, &ty)) map->route[ty][tx] = route_kind;
                                }
                                // a tree's crown is drawn a tile up: not over the floor
                                int bx2 = px2, by2 = py2 + 1;
                                if (!(v & BRIDGE_SKIRT) && in_world(&bx2, &by2)
                                    && (map->overlay[by2][bx2] == TILE_TREE || map->overlay[by2][bx2] == TILE_DEAD_TREE))
                                    map->overlay[by2][bx2] = 0;
                            }
                        if (back)
                            for (int k = 0; k < 4; k++) {       // the leads: under the south end, over the north
                                const int cut = BRIDGE_RUN - run;       // rows the run-ups are short by, a tile over each
                                lay_track(gx + cut + (k & 1), gy + j1 + (k >> 1));
                                lay_track(gx + w - 2 - cut + (k & 1), gy + j0 - 2 + (k >> 1));
                            }
                        else
                            for (int k = 1; k <= run; k++)
                                for (int side = 0; side < 2; side++) {
                                    lay_track(ax - k, ay + side);
                                    lay_track(ax + n - 1 + k, ay + side);
                                }
                    };

                    // The spanning tree is a plan; this is what came of it.
                    // Disjoint sets over the anchors, joined only by an edge
                    // that actually routed, so "is the network in one piece"
                    // is a question with an answer rather than an assumption.
                    const int NA = (int)anchors.size();
                    std::vector<int> dsu(NA);
                    for (int i = 0; i < NA; i++) dsu[i] = i;
                    auto dsu_find = [&](int v) {
                        while (dsu[v] != v) { dsu[v] = dsu[dsu[v]]; v = dsu[v]; }
                        return v;
                    };
                    // Pairs already attempted, so a break that cannot be routed
                    // is not retried forever. Only roads keep this.
                    std::vector<uint8_t> tried;
                    int retries_left = 0;
                    if (connect_all) {
                        tried.assign((size_t)NA * NA, 0);
                        for (auto& p : edge_idx)
                            if (p.second >= 0) {
                                tried[(size_t)p.first * NA + p.second] = 1;
                                tried[(size_t)p.second * NA + p.first] = 1;
                            }
                        // One retry per anchor. Every success removes a set, so
                        // this is generous, and it caps the whole-map frontier
                        // searches a pathological map could ask for.
                        retries_left = NA;
                    }

                    // Called however an edge ends. It records what the edge did
                    // to the sets, and — once the planned edges are spent — asks
                    // for one more where the network is still in pieces.
                    auto finish_edge = [&](size_t ei, bool joined) {
                        int ia = edge_idx[ei].first, ib = edge_idx[ei].second;
                        if (joined && ib >= 0) {
                            int ra = dsu_find(ia), rb = dsu_find(ib);
                            if (ra != rb) dsu[ra] = rb;
                        }
                        if (ei + 1 != edges.size() || retries_left <= 0) return;
                        // Nearest pair still on opposite sides of a break. Going
                        // by distance again means the second attempt crosses the
                        // narrowest part of whatever stopped the first.
                        int ba = -1, bb = -1; double bestd = 1e18;
                        for (int a2 = 0; a2 < NA; a2++)
                            for (int b2 = a2 + 1; b2 < NA; b2++) {
                                if (tried[(size_t)a2 * NA + b2]) continue;
                                // nodes from no_retry_from on (the island ring's points) get their
                                // planned edges only: a point the network cannot reach was retried
                                // with a whole-map search, some two hundred times (seed 463)
                                if (anchor_node[a2] >= no_retry_from || anchor_node[b2] >= no_retry_from) continue;
                                if (dsu_find(a2) == dsu_find(b2)) continue;
                                int ax2 = anchors[a2] % MAP_WIDTH, ay2 = anchors[a2] / MAP_WIDTH;
                                int bx2 = anchors[b2] % MAP_WIDTH, by2 = anchors[b2] / MAP_WIDTH;
                                double ddx = wrap_dx(ax2 - bx2), ddy = wrap_dy(ay2 - by2);
                                double dd = ddx*ddx + ddy*ddy;
                                if (dd < bestd) { bestd = dd; ba = a2; bb = b2; }
                            }
                        if (ba < 0) { retries_left = 0; return; }
                        tried[(size_t)ba * NA + bb] = 1;
                        tried[(size_t)bb * NA + ba] = 1;
                        retries_left--;
                        edges.push_back({ anchors[ba], anchors[bb] });
                        edge_idx.push_back({ ba, bb });
                    };

                    // Indexed, not ranged: finish_edge appends to `edges` as it
                    // goes, which would leave a reference dangling.
                    for (size_t ei = 0; ei < edges.size(); ei++) {
                        int from = edges[ei].first, to = edges[ei].second;
                        cur_edge = ei;
                        s_trail_edges++;
                        // Two dungeons close enough to share an anchor: there
                        // is nothing to route, and they are already joined.
                        if (from == to && !reach) {
                            paint_trail(from % MAP_WIDTH, from / MAP_WIDTH);
                            finish_edge(ei, true);
                            continue;
                        }

                        // Route through the region rather than straight at the
                        // target: a straight run leaves the wasteland wherever
                        // it bends and paints nothing out there.
                        //
                        // Each attempt gives up a tile of the border margin,
                        // down to none, rather than leave the pair unjoined.
                        // Dropping it in one go would put a route that only
                        // needed to squeeze through one neck back against the
                        // rim for its whole length.
                        //
                        // The border rule is waived near either end. A dungeon
                        // can sit anywhere, including hard against the rim, and
                        // a route that may not start within three tiles of the
                        // border would fail outright and fall through to the
                        // attempt that hugs it for its whole length.
                        int fex = from % MAP_WIDTH, fey = from / MAP_WIDTH;
                        int tex = to   % MAP_WIDTH, tey = to   / MAP_WIDTH;

                        // An edge is a BRANCH off the track already laid, not
                        // a second full route from `from`. Every edge used to
                        // be routed and painted on its own, and the spanning
                        // tree made that ugly three ways at once: edges fanning
                        // out of one anchor shared their first stretch and
                        // painted it two or three times over (a wedge six or
                        // seven wide), edges heading the same way ran side by
                        // side a few tiles apart, and two of them crossing the
                        // same channel laid decks next to each other until the
                        // channel was one slab. All of it is one mistake — a
                        // track that already goes your way is not followed, it
                        // is duplicated — so this is one rule: the search
                        // runs from `to` outward and stops at the first tile
                        // of the network reachable from `from` that it
                        // touches, and the path it finds is the shortest
                        // branch from wherever that network comes closest. A
                        // road that meets a road joins it. (Searching from the
                        // node rather than seeding every network tile at
                        // distance zero finds the same branch and costs one
                        // source instead of thirty thousand; measured, the
                        // seeded form added three seconds to a world.)
                        //
                        // Reachable from `from`, not the whole network: an
                        // earlier edge that would not route leaves its node
                        // off the track, and a road retry joins two separate
                        // pieces. Branching from a piece `from` is not on
                        // would paint a stub that joins nothing to it. Decks
                        // are walked through so the far side of a bridge
                        // counts, but never started from: no branch begins
                        // mid-bridge.
                        //
                        // Track of EITHER kind counts. A trail that reaches a
                        // road has arrived: on the ground a worn track is a
                        // worn track, and a trail laid a tile beside a road
                        // rather than into it read as the two avoiding each
                        // other. Roads are laid before trails for this reason
                        // -- a side track branches off the main road, not the
                        // other way round -- and a trail can only meet a road
                        // where the road runs through its own region, so this
                        // never pulls a trail out of the wasteland.
                        nettouched.clear();
                        netq.clear();
                        auto net_visit = [&](int t, bool deck) {
                            if (onnet[t] & 4) return;                 // seen this flood
                            if (!(onnet[t] & 3)) { onnet[t] |= deck ? 1 : 2; nettouched.push_back(t); }
                            onnet[t] |= 4;
                            netq.push_back(t);
                        };
                        if (!reach) net_visit(from, false);
                        for (size_t h = 0; h < netq.size(); h++) {
                            int t = netq[h];
                            int qx = t % MAP_WIDTH, qy = t / MAP_WIDTH;
                            for (int d = 0; d < 4; d++) {
                                int nx = qx + DX4[d], ny = qy + DY4[d];
                                if (!in_world(&nx, &ny)) continue;
                                int ni = ny * MAP_WIDTH + nx;
                                int tt = map->tiles[ny][nx];
                                bool deck = tt == TILE_WASTE_BRIDGE || tt == TILE_ROAD_BRIDGE
                                         || track_slant(map->overlay[ny][nx]) != SLANT_NONE;   // a run-up is its bridge's
                                if (map->route[ny][nx] == ROUTE_NONE && !deck) continue;
                                net_visit(ni, deck);
                            }
                        }
                        // Already on the track: an earlier edge ran over this
                        // node's anchor. Nothing to route, and it is joined.
                        // reach: the anchor is on a track already, and served.
                        if (reach && (onnet[to] & 3)) {
                            int nd = anchor_node[edge_idx[ei].first];
                            if (!served[nd]) { served[nd] = 1; n_served++; }
                            continue;
                        }
                        if (onnet[to] & 3) {
                            // ...unless it is `from` that has none yet (see
                            // lay_branch below): then the branch runs from it.
                            if (map->route[from / MAP_WIDTH][from % MAP_WIDTH] == ROUTE_NONE) {
                                onnet[to] |= 2;   // it is, whichever network laid it
                            } else {
                                for (int t : netq) onnet[t] &= 3;
                                for (int t : nettouched) onnet[t] = 0;
                                finish_edge(ei, true);
                                continue;
                            }
                        }

                        // Lay one branch: from `start` outward to the nearest
                        // tile of the network, smoothed, drifted and painted.
                        // Returns whether it routed. Called for `to`, and again
                        // for `from` when the first branch left it with no
                        // track: the root of a component is `from` of its first
                        // edge and `to` of none, and now that a branch may stop
                        // at a road instead of at `from`, the root can be left
                        // standing on bare ground.
                        auto lay_branch = [&](int start) -> bool {
                        int end_free = ENDPOINT_FREE;
                        auto near_end = [&](int x, int y) {
                            return (abs(wrap_dx(x - fex)) <= end_free && abs(wrap_dy(y - fey)) <= end_free)
                                || (abs(wrap_dx(x - tex)) <= end_free && abs(wrap_dy(y - tey)) <= end_free);
                        };
                        bool found = false;
                        int  hit   = -1;   // the network tile the branch reached
                        path.clear();
                        // reach: the search keeps to a box round the node.
                        const int sx0 = start % MAP_WIDTH, sy0 = start / MAP_WIDTH;
                        auto in_reach = [&](int x, int y) {
                            if (!reach) return true;
                            int ddx = abs(wrap_dx(x - sx0)), ddy = abs(wrap_dy(y - sy0));
                            if (ddx > reach || ddy > reach) return false;
                            // a door zone, but for round its own start
                            return !nogo[(size_t)y * MAP_WIDTH + x] || (ddx <= 6 && ddy <= 6);   // as NEAR_JOIN
                        };
                        // A crossing from tile q along d: its whole line is
                        // checked before the search sets out on it -- ground
                        // for both run-ups with room for the track, a gap
                        // that is a channel crossed and not a bulge stepped
                        // over (channel on both sides of every tile but the
                        // last, as it always was), nothing of it taken yet --
                        // and then walked a tile at a time (linenext), so a
                        // crossing costs what it is long. Lying back, q is
                        // the lead and the run-up sets out from the tile
                        // above it (north) or its step on (south).
                        auto set_out = [&](int q, int d, int margin, int run) {
                            const bool back = d >= 2;
                            const int sx = SPAN_DX[d], sy = SPAN_DY[d];
                            const int x = q % MAP_WIDTH, y = q / MAP_WIDTH;
                            const int fx = back && d == 2 ? x + sx : x, fy = !back ? y : d == 3 ? y - 2 : y + 1 + sy;
                            {   // the cheap test first: the gap, where a run-up from here would meet it
                                int tx = fx + sx * run, ty = fy + sy * run;
                                if (!in_world(&tx, &ty) || !spannable(tx, ty)) return false;
                            }
                            auto room = [&](int tx, int ty) { return can_paint(&tx, &ty); };
                            auto slant_at = [&](int tx, int ty) {
                                return in_world(&tx, &ty) ? track_slant(map->overlay[ty][tx]) : SLANT_NONE;
                            };
                            auto bare = [&](int tx, int ty) {       // room, and nothing of a track there
                                if (!room(tx, ty) || slant_at(tx, ty) != SLANT_NONE) return false;
                                in_world(&tx, &ty);
                                return map->route[ty][tx] == ROUTE_NONE;
                            };
                            line.clear();
                            auto take = [&](int tx, int ty, bool here) {
                                if (!in_world(&tx, &ty)) return false;
                                int ti = ty * MAP_WIDTH + tx;
                                if (!incomp[ti] || !in_reach(tx, ty)) return false;
                                if (!here && linenext[ti] != -1) return false;
                                if (nearedge[ti] && nearedge[ti] <= margin && (onnet[ti] & 3) != 2 && !near_end(tx, ty)) return false;
                                line.push_back(ti);
                                return true;
                            };
                            auto run_tile = [&](int tx, int ty, bool here) {
                                if (!take(tx, ty, here)) return false;
                                if (!back) return room(tx, ty) && room(tx, ty + 1)
                                               && slant_at(tx, ty) == SLANT_NONE && slant_at(tx, ty + 1) == SLANT_NONE;
                                if (slant_at(tx, ty) == 0) return true;             // a run-up already laid, followed
                                return bare(tx, ty) && bare(tx + 1, ty) && slant_at(tx - 1, ty) == SLANT_NONE;
                            };
                            auto lead = [&](int tx, int ty) {       // its two by two, (tx, ty) the top right of it
                                return room(tx - 1, ty) && room(tx, ty) && room(tx - 1, ty + 1) && room(tx, ty + 1);
                            };
                            // lying back: q is a tile of plain track beyond the lead, so the winding
                            // track turns off a tile clear of the slanted band's end
                            if (back && (!lead(x, d == 3 ? y - 1 : y) || !take(x, d == 3 ? y - 1 : y + 1, false))) return false;
                            int cx = fx, cy = fy;
                            for (int i = 0; i < run; i++, cx += sx, cy += sy)
                                if (!run_tile(cx, cy, !back && i == 0)) return false;
                            int n = 0;
                            bool crossed = false, both = true;
                            for (;; n++, cx += sx, cy += sy) {
                                int tx = cx, ty = cy;
                                if (!in_world(&tx, &ty)) return false;
                                if (!spannable(tx, ty)) break;
                                int ti = ty * MAP_WIDTH + tx;
                                if (n == BRIDGE_MAX || !both || linenext[ti] != -1) return false;
                                if (deckline[ti] && deckline[ti] != (back ? 2 : 1)) return false;
                                both = back ? lava_at(tx + 1, ty) && lava_at(tx - 1, ty)
                                            : lava_at(tx, ty + 1) && lava_at(tx, ty - 1);
                                crossed |= both;
                                line.push_back(ti);
                            }
                            if (!n || !crossed) return false;
                            for (int i = 0; i < run; i++, cx += sx, cy += sy)
                                if (!run_tile(cx, cy, false)) return false;
                            if (back) {
                                int lx = d == 3 ? cx : cx - sx, ly = d == 3 ? cy : cy - sy + 1;
                                if (!lead(lx, d == 3 ? ly - 1 : ly) || !take(lx, ly, false) || !take(lx, d == 3 ? ly - 1 : ly + 1, false)) return false;
                            }
                            if (prev[line.back()] != -1) return false;      // its far end: ground not come to yet
                            const size_t first = back ? 0 : 1;       // level, the line begins with q itself
                            for (size_t i = first; i + 1 < line.size(); i++) {
                                linenext[line[i]] = line[i + 1];
                                linerun[line[i]] = (uint8_t)run;
                                claimed.push_back(line[i]);
                            }
                            int t1 = line[first];
                            lineprev[t1] = q;
                            route.push_back(t1 + NT);
                            if ((onnet[t1] & 3) == 2) { found = true; hit = t1 + NT; }
                            return true;
                        };
                        // Two attempts, strict then as before.
                        //
                        // The stroke is three tiles across and is refused any
                        // tile outside the region it belongs to, so a route lying
                        // against that region's edge comes out two wide with no
                        // complaint from anything. Measured over four worlds,
                        // that is where essentially every narrow stretch comes
                        // from: 88% of the road's run alongside a settlement
                        // footprint, and 70% of the trail's along the edge of the
                        // wasteland. Both were reached through the waivers below
                        // rather than in spite of them — the margin gives its
                        // clearance away one tile at a time down to nothing, and
                        // near_end() waives it outright, over a 24-tile box for a
                        // road, which is exactly the ground a settlement covers.
                        //
                        // So ask first for a route that keeps a tile of clearance
                        // and only claims the waiver right at its ends. Where no
                        // such route exists — a dungeon hard against the border, a
                        // settlement ringed by water — fall back to the old terms
                        // rather than leave the pair unjoined. Connectivity was
                        // never the thing that needed fixing.
                        for (int pass = 0; pass < 2 && !found; pass++) {
                        int margin_min = (pass == 0) ? 1 : 0;
                        end_free       = (pass == 0) ? 2 : ENDPOINT_FREE;
                        for (int margin = EDGE_CLEARANCE; margin >= margin_min && !found; margin--) {
                            // From the node being joined, out toward the track.
                            route.clear();
                            route.push_back(start);
                            prev[start] = start;
                            touched.push_back(start);
                            for (size_t h = 0; h < route.size() && !found; h++) {
                                int qx = route[h] % MAP_WIDTH, qy = route[h] / MAP_WIDTH;
                                // Vary which direction is tried first. Every
                                // shortest path here is the same length, and a
                                // fixed order always picks the same one: run
                                // east as far as possible, then turn. That came
                                // out looking like a circuit board.
                                ts = ts * 1664525u + 1013904223u;
                                int rot = (int)((ts >> 16) & 3u);
                                // Once out over lava there is only one way to
                                // go: on in the same direction, until ground.
                                // The direction is not remembered anywhere — it
                                // is where this tile was entered from, which is
                                // what prev already says.
                                //
                                // Crossing tile by tile rather than in one jump
                                // is what keeps a bridge from being a shortcut.
                                // A span counted as a single step cost the same
                                // as one pace whatever its length, so the search
                                // took every crossing it could find and the
                                // wasteland came out stitched with bridges.
                                // Stepped over, ten tiles of lava cost ten paces
                                // and a trail only crosses where crossing is
                                // genuinely the shorter way.
                                // On a crossing's line there is one way on: its
                                // next tile. The far end is ground like any other
                                // again, owing the walk before the next crossing.
                                if (route[h] >= NT) {
                                    int ni = linenext[route[h] - NT];
                                    if (ni < 0) continue;
                                    if (linenext[ni] >= 0) {
                                        if (lineprev.count(ni)) continue;
                                        lineprev[ni] = route[h];
                                        route.push_back(ni + NT);
                                        if ((onnet[ni] & 3) == 2) { found = true; hit = ni + NT; }
                                    } else if (prev[ni] == -1) {
                                        prev[ni] = route[h];
                                        cool[ni] = (uint8_t)BRIDGE_GAP;
                                        touched.push_back(ni);
                                        route.push_back(ni);
                                        if ((onnet[ni] & 3) == 2) { found = true; hit = ni; }
                                    }
                                    continue;
                                }
                                for (int k = 0; k < 4 && !found; k++) {
                                    int d = (k + rot) & 3;
                                    int nx = qx + DX4[d], ny = qy + DY4[d];
                                    if (!in_world(&nx, &ny)) continue;
                                    int ni = ny * MAP_WIDTH + nx;
                                    // A pace, onto ground: never onto a slanted
                                    // run-up, which is its bridge's and is not
                                    // crossed.
                                    //
                                    // Keeping a tile of clearance from the
                                    // GAP as well as from the rim was tried
                                    // here and measured worse, so it is not
                                    // done. The rim scan skips lava so a
                                    // route can reach a channel and bridge
                                    // it, which does let a track lie hard
                                    // against one — a quarter of the trail's
                                    // narrow stretches. But the same
                                    // predicate is water for a road, and
                                    // asking roads to stand off every
                                    // shoreline pushed edge after edge into
                                    // the fallback below: roads went from 2.0%
                                    // narrow to 3.8% and their worst stretch
                                    // from 18 tiles to 77, to buy the trail
                                    // 0.7 of a point. Left alone deliberately.
                                    // The margin is never held against the
                                    // network itself: the track is wherever
                                    // it already is.
                                    if (incomp[ni] && prev[ni] == -1 && in_reach(nx, ny)
                                        && track_slant(map->overlay[ny][nx]) == SLANT_NONE
                                        && !(nearedge[ni] && nearedge[ni] <= margin
                                             && (onnet[ni] & 3) != 2 && !near_end(nx, ny))) {
                                        prev[ni] = route[h];
                                        // Landing from a crossing starts the
                                        // debt; walking pays it off a tile
                                        // at a time.
                                        cool[ni] = (uint8_t)(cool[route[h]] ? cool[route[h]] - 1 : 0);
                                        touched.push_back(ni);
                                        route.push_back(ni);
                                        if ((onnet[ni] & 3) == 2) { found = true; hit = ni; break; }
                                    }
                                }
                                // And a crossing from here, each way, once the
                                // ground owed since the last one is walked.
                                for (int d = 0; d < 4 && !found && cool[route[h]] == 0; d++)
                                    if (!set_out(route[h], d, margin, BRIDGE_RUN) && pass == 1)
                                        set_out(route[h], d, margin, BRIDGE_RUN_SHORT);
                            }
                            // Walk the chain from the tile beside the network
                            // back to `to`: that is already the branch in
                            // painting order, network end first. The network
                            // tile itself is on the track and is not part of
                            // the branch, as `from` never was.
                            if (found) {
                                auto came = [&](int st) { return st >= NT ? lineprev[st - NT] : prev[st]; };
                                for (int cur = came(hit); ; cur = came(cur)) {
                                    path.push_back(cur % NT);
                                    if (cur == start) break;
                                }
                                // reach: a trail is a short way off the road, not a journey.
                                if (reach && (int)path.size() > reach + reach / 3) { found = false; path.clear(); }
                            }
                            for (int t2 : touched) { prev[t2] = -1; cool[t2] = 0; }
                            touched.clear();
                            for (int t2 : claimed) linenext[t2] = -1;
                            claimed.clear();
                            lineprev.clear();
                        }
                        }
                        if (!found) return false;
                        // reach: a lane is a dead end, laid as one designed shape in pieces
                        // (the user, 2026-12-16: the dead ends "need to follow the visual
                        // rules"): straight out of the place ENTRY_RUN tiles where it has a
                        // way in (a barn's doors face south), then one 45-degree leg and one
                        // straight leg to the road, the straight one meeting the road. Two
                        // by two all the way; if the ground refuses any of it, the routed
                        // line below is laid instead.
                        if (reach && path.size() >= 2) {
                            static const int EX8[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
                            static const int EY8[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
                            const int ENTRY_RUN = 4;
                            const int nd = anchor_node[edge_idx[ei].first];
                            const int edir = node_entry && nd >= 0 && nd < (int)node_entry->size() ? (*node_entry)[nd] : -1;
                            const int nx0 = start % MAP_WIDTH, ny0 = start / MAP_WIDTH;
                            const int jx = path[0] % MAP_WIDTH, jy = path[0] / MAP_WIDTH;
                            auto fits2 = [&](int qx, int qy) {
                                for (int c = 0; c < 4; c++) {
                                    int tx = qx + (c & 1), ty = qy + (c >> 1);
                                    if (lava_at(tx, ty)) return false;
                                    int wx = tx, wy = ty;
                                    if (!in_world(&wx, &wy)) return false;
                                    if (map->route[wy][wx] != ROUTE_NONE) continue;
                                    if (!can_paint(&tx, &ty)) return false;
                                }
                                return true;
                            };
                            // in the place's frame, unwrapped: from the place to the road
                            std::vector<std::pair<int,int>> lane;
                            int px = nx0, py = ny0;
                            lane.push_back({ px, py });
                            if (edir >= 0)
                                for (int k = 0; k < ENTRY_RUN; k++) { px += EX8[edir]; py += EY8[edir]; lane.push_back({ px, py }); }
                            // Where it meets the road: the tile the routed line reached first,
                            // then any road tile near, nearest first, out ahead of the way in.
                            std::vector<std::pair<int,int>> joins;   // unwrapped, in the place's frame
                            joins.push_back({ nx0 + wrap_dx(jx - nx0), ny0 + wrap_dy(jy - ny0) });
                            {
                                std::vector<std::pair<int, std::pair<int,int>>> near_tiles;
                                for (int oy = -reach; oy <= reach; oy++)
                                    for (int ox = -reach; ox <= reach; ox++) {
                                        int wx = nx0 + ox, wy = ny0 + oy;
                                        if (!in_world(&wx, &wy) || map->route[wy][wx] == ROUTE_NONE) continue;
                                        if (track_slant(map->overlay[wy][wx]) != SLANT_NONE) continue;
                                        if (map->tiles[wy][wx] == TILE_ROAD_BRIDGE || map->tiles[wy][wx] == TILE_WASTE_BRIDGE) continue;
                                        near_tiles.push_back({ ox * ox + oy * oy, { nx0 + ox, ny0 + oy } });
                                    }
                                std::sort(near_tiles.begin(), near_tiles.end());
                                for (size_t q = 0; q < near_tiles.size() && joins.size() < 48; q += 2) joins.push_back(near_tiles[q].second);
                            }
                            bool designed = false;
                            // a road out ahead of the doors first; one level with or behind
                            // them (the lane turning back past the place) only if none fits
                            for (int pass = 0; pass < 2 && !designed; pass++)
                            for (size_t jn = 0; jn < joins.size() && !designed; jn++)
                            for (int order = 0; order < 2 && !designed; order++) {
                                const int tx = joins[jn].first, ty = joins[jn].second;
                                const bool ahead = edir < 0 || (tx - px) * EX8[edir] + (ty - py) * EY8[edir] >= 0;
                                if (ahead != (pass == 0)) break;
                                std::vector<std::pair<int,int>> cand = lane;
                                int cx2 = px, cy2 = py;
                                const int ddx = tx - cx2, ddy = ty - cy2;
                                const int diag = std::min(abs(ddx), abs(ddy)), straight = std::max(abs(ddx), abs(ddy)) - diag;
                                const int sxd = (ddx > 0) - (ddx < 0), syd = (ddy > 0) - (ddy < 0);
                                const int stx = abs(ddx) > abs(ddy) ? sxd : 0, sty = abs(ddx) > abs(ddy) ? 0 : syd;
                                auto leg = [&](int n, int ux, int uy) { for (int k = 0; k < n; k++) { cx2 += ux; cy2 += uy; cand.push_back({ cx2, cy2 }); } };
                                // order 0: the diagonal from the place, the straight to the road
                                if (order == 0) { leg(diag, sxd, syd); leg(straight, stx, sty); }
                                else            { leg(straight, stx, sty); leg(diag, sxd, syd); }
                                // out of the doors and then never back toward them: the first leg
                                // turns at most a right angle from the way in
                                if (edir >= 0 && cand.size() > lane.size()) {
                                    const int fdx = cand[lane.size()].first - px, fdy = cand[lane.size()].second - py;
                                    if (fdx * EX8[edir] + fdy * EY8[edir] < 0) continue;
                                }
                                bool ok = true;
                                // and on new ground until its last two blocks, so it never runs
                                // along a road beside it or crosses one to get there
                                auto touches = [&](int qx, int qy) {
                                    for (int c = 0; c < 4; c++) {
                                        int wx = qx + (c & 1), wy = qy + (c >> 1);
                                        if (in_world(&wx, &wy) && map->route[wy][wx] != ROUTE_NONE) return true;
                                    }
                                    return false;
                                };
                                for (size_t q = 0; q < cand.size() && ok; q++)
                                    ok = fits2(cand[q].first, cand[q].second) && (q + 2 >= cand.size() || !touches(cand[q].first, cand[q].second));
                                if (!ok) continue;
                                brush_ox = brush_oy = 0;
                                for (auto [qx, qy] : cand) {
                                    paint_trail(qx, qy);
                                    for (int c = 0; c < 2; c++) {          // the tree just below, whose crown is drawn a tile up
                                        int bx2 = qx + c, by2 = qy + 2;
                                        if (in_world(&bx2, &by2) && map->route[by2][bx2] == ROUTE_NONE &&
                                            (map->overlay[by2][bx2] == TILE_TREE || map->overlay[by2][bx2] == TILE_DEAD_TREE))
                                            map->overlay[by2][bx2] = 0;
                                    }
                                }
                                designed = true;
                            }
                            s_lanes[designed ? 0 : 1]++;
                            if (designed) return true;
                        }
                        // Not reach: a branch setting out from a place with a way in (a
                        // dungeon's mouth, a pyramid's door, a yard's gate) comes to it by
                        // the same designed end as a lane, not by the walk, which hooked
                        // round and stopped beside the place (the user's feedback,
                        // 2026-12-17). The last stretch of the routed line is cut off; the
                        // walk lays the rest, and the approach -- straight out of the way in
                        // ENTRY_RUN tiles, one 45-degree leg, one straight -- is laid from
                        // the place to where the walk stops. On new ground all the way, or
                        // the whole line is walked as before.
                        std::vector<std::pair<int,int>> approach;   // unwrapped, from the place
                        if (!reach && node_entry) {
                            static const int AX8[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
                            static const int AY8[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
                            const int ENTRY_RUN = 4;
                            const int ia2 = start == to ? edge_idx[ei].second : edge_idx[ei].first;
                            const int nd = ia2 >= 0 && ia2 < (int)anchor_node.size() ? anchor_node[ia2] : -1;
                            const int edir = nd >= 0 && nd < (int)node_entry->size() ? (*node_entry)[nd] : -1;
                            const int np0 = (int)path.size();
                            if (edir >= 0) {
                                const int sx = start % MAP_WIDTH, sy = start / MAP_WIDTH;
                                auto fits_new = [&](int qx, int qy) {
                                    for (int c = 0; c < 4; c++) {
                                        int tx = qx + (c & 1), ty = qy + (c >> 1);
                                        if (lava_at(tx, ty)) return false;
                                        int wx = tx, wy = ty;
                                        if (!in_world(&wx, &wy) || map->route[wy][wx] != ROUTE_NONE) return false;
                                        if (!can_paint(&tx, &ty)) return false;
                                    }
                                    return true;
                                };
                                static const int CUTS[5] = { 12, 16, 9, 20, 24 };
                                for (int ci = 0; ci < 5 && approach.empty(); ci++) {
                                    const int cut = CUTS[ci];
                                    if (np0 < cut + 8) continue;
                                    const int k = np0 - 1 - cut;
                                    const int tx = sx + wrap_dx(path[k] % MAP_WIDTH - sx), ty = sy + wrap_dy(path[k] / MAP_WIDTH - sy);
                                    for (int order = 0; order < 2 && approach.empty(); order++) {
                                        std::vector<std::pair<int,int>> cand;
                                        int cx2 = sx, cy2 = sy;
                                        cand.push_back({ cx2, cy2 });
                                        for (int q = 0; q < ENTRY_RUN; q++) { cx2 += AX8[edir]; cy2 += AY8[edir]; cand.push_back({ cx2, cy2 }); }
                                        const int ex2 = cx2, ey2 = cy2;
                                        const int ddx = tx - cx2, ddy = ty - cy2;
                                        const int diag = std::min(abs(ddx), abs(ddy)), straight = std::max(abs(ddx), abs(ddy)) - diag;
                                        const int sxd = (ddx > 0) - (ddx < 0), syd = (ddy > 0) - (ddy < 0);
                                        const int stx = abs(ddx) > abs(ddy) ? sxd : 0, sty = abs(ddx) > abs(ddy) ? 0 : syd;
                                        auto leg = [&](int n, int ux, int uy) { for (int q = 0; q < n; q++) { cx2 += ux; cy2 += uy; cand.push_back({ cx2, cy2 }); } };
                                        if (order == 0) { leg(straight, stx, sty); leg(diag, sxd, syd); }
                                        else            { leg(diag, sxd, syd); leg(straight, stx, sty); }
                                        if (cand.size() > (size_t)ENTRY_RUN + 1) {
                                            const int fdx = cand[ENTRY_RUN + 1].first - ex2, fdy = cand[ENTRY_RUN + 1].second - ey2;
                                            if (fdx * AX8[edir] + fdy * AY8[edir] < 0) continue;   // never back toward the way in
                                        }
                                        bool ok = true;
                                        for (size_t q = 0; q < cand.size() && ok; q++) ok = fits_new(cand[q].first, cand[q].second);
                                        if (ok) { approach = cand; path.resize((size_t)k + 1); }
                                    }
                                }
                                s_appr[approach.empty() ? 1 : 0]++;
                            }
                        }
                        // (The chain above is already network-to-node order.)
                        // Short paths are drawn too. Skipping them used to be
                        // the tidy option — the smoothing filter reads two
                        // points either side and has nothing to work with — but
                        // an unpainted link leaves the spanning tree in pieces
                        // a tile or two apart. Both loops below already guard
                        // their own bounds, so a short path simply passes
                        // through them unsmoothed.

                        // Smooth off the staircase, then drift the result
                        // sideways by a slowly changing amount so no stretch
                        // stays straight for long. A step that would leave the
                        // region is refused: checking only at the end is too
                        // late, because once a point has drifted out the later
                        // passes carry its neighbours after it.
                        //
                        // In an unwrapped frame: each point is its predecessor
                        // plus the short step between them, so a branch that
                        // crosses the seam is one continuous line here rather
                        // than one that leaps the width of the world, and the
                        // painting below fills between neighbours and not
                        // across the map. Points are read back through the
                        // wrap wherever they are tested or painted.
                        std::vector<float> fxs(path.size()), fys(path.size());
                        for (size_t i = 0; i < path.size(); i++) {
                            int px2 = path[i] % MAP_WIDTH, py2 = path[i] / MAP_WIDTH;
                            if (i == 0) { fxs[i] = (float)px2; fys[i] = (float)py2; continue; }
                            int qx2 = path[i-1] % MAP_WIDTH, qy2 = path[i-1] / MAP_WIDTH;
                            fxs[i] = fxs[i-1] + (float)wrap_dx(px2 - qx2);
                            fys[i] = fys[i-1] + (float)wrap_dy(py2 - qy2);
                        }
                        const std::vector<float> ox = fxs, oy = fys;   // the routed line, unwrapped

                        // Which points are on a bridge, and which way it runs:
                        // -1 for ground, 0 for a span going east-west, 1 for
                        // north-south. Taken from the tile rather than
                        // remembered from the search, so it does not matter how
                        // the path was put together.
                        //
                        // These points are pinned. Everything below moves the
                        // line about to take the ruled edge off it, and a bridge
                        // is the one part that has to stay ruled — the point of
                        // it is that it goes one way only. The ground either
                        // side of a span is pinned too, or the smoothing pulls
                        // the approach off the end of the deck.
                        std::vector<int8_t> span(path.size(), -1);
                        for (size_t i = 0; i < path.size(); i++) {
                            int px2 = path[i] % MAP_WIDTH, py2 = path[i] / MAP_WIDTH;
                            if (!is_lava(px2, py2)) continue;
                            size_t j = (i > 0) ? i - 1 : i + 1;
                            if (j >= path.size()) { span[i] = 0; continue; }
                            span[i] = (path[j] / MAP_WIDTH == py2) ? 0 : 1;
                        }
                        // So is the rest of a crossing's line. lay_bridge lays
                        // all of it, so the painter passes its points over
                        // (`skip`) -- but for the outermost at each end, the
                        // level run-up's last tile or the slanted one's lead,
                        // which it paints with the two by two that is in line
                        // (`bank`, the way the gap lies from it) and carries
                        // on from.
                        const int np = (int)path.size();
                        std::vector<uint8_t> pinned(path.size(), 0), skip(path.size(), 0);
                        std::vector<int8_t> bank(path.size(), -1);
                        for (int i = 0; i < np; i++) {
                            if (span[i] < 0) continue;
                            pinned[i] = 1;
                            for (int way = -1; way <= 1; way += 2) {
                                int g = i + way;
                                if (g < 0 || g >= np || span[g] >= 0) continue;
                                int ddx = wrap_dx(path[i] % MAP_WIDTH - path[g] % MAP_WIDTH);
                                int ddy = wrap_dy(path[i] / MAP_WIDTH - path[g] / MAP_WIDTH);
                                int d = 0;
                                while (d < 3 && (SPAN_DX[d] != ddx || SPAN_DY[d] != ddy)) d++;
                                const int last = linerun[path[i]] + (span[i] ? 2 : 0);
                                // (and the three points beyond it keep that two by
                                // two, on whichever side the painter comes from: a
                                // brush left free there lays track beside the line's
                                // end, and the band comes out wider than what it meets)
                                for (int k = 1; k <= last + 3 && g >= 0 && g < np && span[g] < 0; k++, g += way) {
                                    pinned[g] = 1;
                                    if (k < last) skip[g] = 1;
                                    else bank[g] = (int8_t)d;
                                }
                            }
                        }
                        for (int pass = 0; pass < 6; pass++) {
                            std::vector<float> nx2 = fxs, ny2 = fys;
                            for (size_t i = 2; i + 2 < path.size(); i++) {
                                if (pinned[i]) continue;
                                float sx2 = (fxs[i-2] + fxs[i-1]*2 + fxs[i]*3 + fxs[i+1]*2 + fxs[i+2]) / 9.0f;
                                float sy2 = (fys[i-2] + fys[i-1]*2 + fys[i]*3 + fys[i+1]*2 + fys[i+2]) / 9.0f;
                                if (in_this((int)floorf(sx2), (int)floorf(sy2))) {
                                    nx2[i] = sx2; ny2[i] = sy2;
                                }
                            }
                            fxs.swap(nx2); fys.swap(ny2);
                        }
                        // Displaced into a second pair of arrays, never in
                        // place. The offset is taken along the perpendicular
                        // to the chord between a point's two neighbours, and
                        // the chord has to be the SMOOTHED line's: with the
                        // previous point already moved two tiles sideways, the
                        // chord swung through forty-five degrees or more, the
                        // perpendicular swung with it, and the next point was
                        // thrown off in a different direction from the one
                        // before it. Consecutive centres then stood three tiles
                        // apart across the track, and the brush, which fills
                        // between consecutive centres, laid a band six or seven
                        // wide wherever the drift was near its clamp and three
                        // wide where it passed through zero — the swelling and
                        // narrowing that ran along every road.
                        std::vector<float> dxs = fxs, dys = fys;
                        float drift = 0.0f, dvel = 0.0f;
                        // The offset a trail last took: it may change by no
                        // more than TRAIL_SLOPE a point, and come back to the
                        // line by its ends at that rate. A swing put on faster
                        // than that is a jump the brush fills in solid -- a
                        // lump several tiles across where a trail turns sharp
                        // off a gate or a road.
                        float last_off = 0.0f;
                        const float TRAIL_SLOPE = 0.7f;
                        // The meander: a long wave and a slower one at a third
                        // of its height, so the bends do not come evenly, taken
                        // along the line's length so a diagonal bends as often
                        // as a straight. One period drawn per path, in tiles.
                        const float MEANDER_AMP = 5.0f, MEANDER_CLAMP = 6.5f;
                        const float MEANDER_P_MIN = 32.0f, MEANDER_P_MAX = 50.0f;
                        auto unit = [&]() { ts = ts * 1664525u + 1013904223u; return (float)((ts >> 16) & 0xFFFFu) / 65536.0f; };
                        const float m_p = MEANDER_P_MIN + (MEANDER_P_MAX - MEANDER_P_MIN) * unit();
                        const float m_w1 = 6.2831853f / m_p, m_w2 = 6.2831853f / (2.3f * m_p);
                        const float m_ph1 = 6.2831853f * unit(), m_ph2 = 6.2831853f * unit();
                        std::vector<float> arc(path.size(), 0.0f);
                        for (size_t i = 1; i < path.size(); i++)
                            arc[i] = arc[i-1] + sqrtf((fxs[i] - fxs[i-1]) * (fxs[i] - fxs[i-1]) + (fys[i] - fys[i-1]) * (fys[i] - fys[i-1]));
                        // points to the next bridge point ahead (the far side of
                        // one is wound back to nothing at the pin itself)
                        std::vector<int> to_pin(path.size(), 1 << 20);
                        for (int i = np - 2; i >= 0; i--)
                            to_pin[i] = pinned[i + 1] ? 1 : (to_pin[i + 1] >= (1 << 20) ? to_pin[i + 1] : to_pin[i + 1] + 1);
                        // Whether the way from one point to the next is all
                        // ground the track may take and paint, and no gap: with bends of
                        // five tiles, two points on open ground can stand
                        // either side of a cliff's corner or a river away from
                        // its bridge, and the brush, refused there, would
                        // leave the track in two pieces.
                        const float mid = 1.0f;
                        auto clear_way = [&](float ax, float ay, float bx, float by) {
                            float wx = bx - ax, wy = by - ay;
                            int n = (int)ceilf(sqrtf(wx * wx + wy * wy) * 4.0f) + 1;
                            for (int j = 1; j <= n; j++) {      // (where it starts was tried already)
                                int cx = (int)floorf(ax + wx * j / n), cy = (int)floorf(ay + wy * j / n);
                                if (!in_this(cx, cy) || lava_at(cx, cy)) return false;
                                // the brush may shift a tile, but always covers the
                                // tile under its middle, a tile on from the point, as
                                // the stroke is laid round the point plus one:
                                // refused there, the stroke parts
                                int mx = (int)floorf(ax + wx * j / n + mid), my = (int)floorf(ay + wy * j / n + mid);
                                if (!can_paint(&mx, &my)) return false;
                            }
                            return true;
                        };
                        // How far each point may swing to either side ([0] to
                        // the left of the way it goes, [1] the right) with the
                        // way out to it all clear, then held within
                        // TRAIL_SLOPE a point of its neighbours', so a bend
                        // eases off well before a cliff, a river or a pond
                        // instead of snapping back onto the line beside it.
                        std::vector<float> room[2] = { std::vector<float>(path.size(), 0.0f),
                                                       std::vector<float>(path.size(), 0.0f) };
                        for (size_t i = 1; i + 1 < path.size(); i++) {
                            if (pinned[i]) continue;
                            float tx2 = fxs[i+1] - fxs[i-1], ty2 = fys[i+1] - fys[i-1];
                            float len2 = sqrtf(tx2*tx2 + ty2*ty2);
                            if (len2 < 0.001f) continue;
                            for (int side = 0; side < 2; side++) {
                                float sg = side ? -1.0f : 1.0f, got = 0.0f;
                                for (float o = 0.5f; o <= MEANDER_CLAMP + 0.01f; o += 0.5f) {
                                    float px2 = fxs[i] - ty2 / len2 * o * sg, py2 = fys[i] + tx2 / len2 * o * sg;
                                    if (!clear_way(fxs[i], fys[i], px2, py2)) break;
                                    got = o;
                                }
                                room[side][i] = got;
                            }
                        }
                        for (int side = 0; side < 2; side++) {
                            std::vector<float>& r = room[side];
                            for (size_t i = 1; i < r.size(); i++) r[i] = fminf(r[i], r[i-1] + TRAIL_SLOPE);
                            for (size_t i = r.size() - 1; i-- > 0;) r[i] = fminf(r[i], r[i+1] + TRAIL_SLOPE);
                        }
                        for (size_t i = 1; i + 1 < path.size(); i++) {
                            // A pinned point takes no drift, and the wander is
                            // wound back to nothing so it leaves the far end of
                            // a bridge as straight as it met the near one.
                            if (pinned[i]) { drift = 0.0f; dvel = 0.0f; last_off = 0.0f; continue; }
                            ts = ts * 1664525u + 1013904223u;
                            float kick = (float)((ts >> 16) % 2001u) / 1000.0f - 1.0f;
                            // Pull the wander back toward the centreline as it
                            // goes, not just clamp it: without a restoring
                            // force this is an integrated random walk, so its
                            // swing keeps growing with every extra step and a
                            // long path ends up far more distorted at its far
                            // end than near where it started. The spring term
                            // bounds the swing regardless of how long the path
                            // between two dungeons is, so the trail stays an
                            // even, gentle snake its whole length.
                            //
                            // How loose it is decides what the drift looks
                            // like: at 0.02 its swing settled around 0.7 of a
                            // tile, under the width of the track itself. This
                            // leaves it near a tile and a half -- small jogs, not
                            // bends; the bends are the meander's, below.
                            // On it, the meander: the long gentle bends (the
                            // user, 2026-12-15: a road running straight north
                            // and south "looks off in the game's world"). A
                            // trail winds as much as a road (the user,
                            // 2026-11-17: "the roads and trails should be the
                            // same amount").
                            //
                            // Eased in over the first and last TRAIL_EASE
                            // points, then held within TRAIL_SLOPE a point of
                            // the last offset and of nothing at the path's ends
                            // and at a bridge, so it meets a gate, a door and a
                            // deck square on.
                            const float TRAIL_EASE = 4.0f;
                            dvel = dvel * 0.94f + kick * 0.06f - drift * 0.008f;
                            drift += dvel;
                            const float clamp = 2.0f;
                            if (drift >  clamp) drift =  clamp;
                            if (drift < -clamp) drift = -clamp;
                            float bend = drift + MEANDER_AMP * (sinf(m_w1 * arc[i] + m_ph1) + 0.33f * sinf(m_w2 * arc[i] + m_ph2));
                            bend = fminf(fmaxf(bend, -MEANDER_CLAMP), MEANDER_CLAMP);
                            if (reach) bend = 0.0f;   // a lane is short and a dead end: no sway (2026-12-16)
                            {
                                float e = fminf((float)i, (float)(path.size() - 1 - i)) / TRAIL_EASE;
                                float ease = e >= 1.0f ? 1.0f : e * e * (3.0f - 2.0f * e);
                                float want = bend * ease;
                                float to_end = TRAIL_SLOPE * (float)(path.size() - 1 - i);
                                float to_deck = TRAIL_SLOPE * (float)to_pin[i];
                                want = fminf(fmaxf(want, last_off - TRAIL_SLOPE), last_off + TRAIL_SLOPE);
                                want = fminf(fmaxf(want, -to_end), to_end);
                                want = fminf(fmaxf(want, -to_deck), to_deck);
                                want = fminf(fmaxf(want, -room[1][i]), room[0][i]);
                                if (reach) {
                                    // and none at all over the points at its join, then
                                    // growing: swung out there it ran beside the track it
                                    // joins and left a pocket between them (2026-11-09)
                                    float from_join = TRAIL_SLOPE * fmaxf(0.0f, (float)i - 6.0f);
                                    want = fminf(fmaxf(want, -from_join), from_join);
                                }
                                bend = want;
                            }
                            float tx2 = fxs[i+1] - fxs[i-1], ty2 = fys[i+1] - fys[i-1];
                            float len2 = sqrtf(tx2*tx2 + ty2*ty2);
                            if (len2 < 0.001f) continue;
                            // Where the offset point is not somewhere the track
                            // can go, shorten it rather than drop it, and never
                            // faster than TRAIL_SLOPE a point: a point left on
                            // the routed line while its neighbours stood a
                            // bend away was a jump the brush filled in solid --
                            // a bulge several tiles across, along the border and
                            // around lava. Backing off keeps the line continuous,
                            // so it leans away from the obstacle instead.
                            //
                            // The drift is wound back to what was accepted, or
                            // the spring would spend the next dozen steps
                            // hauling a value the line never took.
                            float taken = 0.0f;
                            {
                                // A trail's point, as far toward its offset as
                                // it may go (the user, 2026-11-09, screenshots
                                // of rings, fat stretches and a fold):
                                //   - somewhere a trail can go (in_this);
                                //   - clear of any track laid before it by
                                //     JOIN_CLEAR, but over the JOIN_POINTS at
                                //     its join: it meets the network once, at
                                //     its end, never beside it or across it;
                                //   - a short step on from the point before,
                                //     going the way the route goes: no jump
                                //     for the brush to fill in solid, no fold.
                                // Tried from the offset back toward the line,
                                // each held within TRAIL_SLOPE of the last, so
                                // backing off is a lean and not a jump; the
                                // routed line itself if nothing else will do.
                                const int JOIN_POINTS = 6, JOIN_CLEAR = 3;
                                const float STEP_MAX = 1.75f;
                                auto near_older = [&](int ix, int iy) {
                                    for (int dy = -JOIN_CLEAR; dy <= JOIN_CLEAR; dy++)
                                        for (int dx = -JOIN_CLEAR; dx <= JOIN_CLEAR; dx++) {
                                            int nx = ix + dx, ny = iy + dy;
                                            if (in_world(&nx, &ny) && map->route[ny][nx] != ROUTE_NONE) return true;
                                        }
                                    return false;
                                };
                                const float odx = fxs[i] - fxs[i-1], ody = fys[i] - fys[i-1];
                                const float olen = sqrtf(odx * odx + ody * ody);
                                auto ok = [&](float px2, float py2) {
                                    int ix = (int)floorf(px2), iy = (int)floorf(py2);
                                    if (!in_this(ix, iy)) return false;
                                    if (reach && (int)i >= JOIN_POINTS && near_older(ix, iy)) return false;
                                    float sx2 = px2 - dxs[i-1], sy2 = py2 - dys[i-1];
                                    float sl = sqrtf(sx2 * sx2 + sy2 * sy2);
                                    if (sl > STEP_MAX) return false;
                                    if (!clear_way(dxs[i-1], dys[i-1], px2, py2)) return false;
                                    if (i + 2 == path.size() && !clear_way(px2, py2, fxs[i+1], fys[i+1])) return false;
                                    if (olen > 0.001f && sl > 0.001f && (sx2 * odx + sy2 * ody) < 0.2f * sl * olen) return false;
                                    return true;
                                };
                                float off = 0.0f;
                                bool got = false;
                                for (int k = 0; k <= 8 && !got; k++) {
                                    float cand = bend * (1.0f - k / 8.0f);
                                    cand = fminf(fmaxf(cand, last_off - TRAIL_SLOPE), last_off + TRAIL_SLOPE);
                                    float px2 = fxs[i] - ty2 / len2 * cand, py2 = fys[i] + tx2 / len2 * cand;
                                    if (ok(px2, py2)) { dxs[i] = px2; dys[i] = py2; off = cand; got = true; }
                                }
                                if (!got) { dxs[i] = fxs[i]; dys[i] = fys[i]; off = 0.0f; }
                                last_off = off;
                                taken = fabsf(bend) > 0.001f ? fminf(1.0f, fabsf(off / bend)) : 1.0f;
                                drift *= taken;
                            }
                        }
                        fxs.swap(dxs); fys.swap(dys);
                        // The line, displaced, smoothed once more: the
                        // meander, held to its slope and backed off round
                        // obstacles, leaves kinks, and the band shows every
                        // kink as a bulge or a peak (the user, 2026-11-09, a
                        // screenshot of one swelling and pinching). Smoothed,
                        // it curves. Not where it would leave the ground, nor
                        // at a bridge, nor -- a trail -- near an older track
                        // but at its join.
                            for (int pass = 0; pass < 2; pass++) {   // more flattened the S-curves away
                                std::vector<float> nx2 = fxs, ny2 = fys;
                                for (size_t i = 2; i + 2 < path.size(); i++) {
                                    if (pinned[i] || pinned[i-1] || pinned[i+1]) continue;
                                    float sx2 = (fxs[i-2] + fxs[i-1]*2 + fxs[i]*3 + fxs[i+1]*2 + fxs[i+2]) / 9.0f;
                                    float sy2 = (fys[i-2] + fys[i-1]*2 + fys[i]*3 + fys[i+1]*2 + fys[i+2]) / 9.0f;
                                    int ix = (int)floorf(sx2), iy = (int)floorf(sy2);
                                    if (!in_this(ix, iy)) continue;
                                    if (!clear_way(nx2[i-1], ny2[i-1], sx2, sy2) || !clear_way(sx2, sy2, fxs[i+1], fys[i+1])) continue;
                                    bool close_by = false;
                                    if (reach && i >= 6)
                                        for (int dy = -3; dy <= 3 && !close_by; dy++)
                                            for (int dx = -3; dx <= 3 && !close_by; dx++) {
                                                int qx = ix + dx, qy = iy + dy;
                                                close_by = in_world(&qx, &qy) && map->route[qy][qx] != ROUTE_NONE;
                                            }
                                    if (close_by) continue;
                                    nx2[i] = sx2; ny2[i] = sy2;
                                }
                                fxs.swap(nx2); fys.swap(ny2);
                            }

                        // Draw between consecutive centres rather than stamping
                        // at each: smoothing and drift move points by a few
                        // tiles, and where one is carried out of the region it
                        // falls back to the routed original — a jump wide
                        // enough that two brush marks no longer overlap.
                        int lastx = 0, lasty = 0;
                        float lastfx = 0.0f, lastfy = 0.0f;
                        bool have_last = false;
                        long old_until = -1;          // points up to here take the line's stroke
                        const long PIECE_GAP = 3;     // how many, where the pieces stopped short
                        // Away from bridges, gates and street ends a stretch is
                        // laid in pieces, as a map built from tiles is (the user,
                        // 2026-12-16: "should look like theyre built from tileset
                        // peices", of a reference map whose paths run straight
                        // and at 45 degrees): steps of the two by two in one of
                        // eight directions, keeping to a direction while within
                        // PIECE_TOL of the bent line, turning only after
                        // PIECE_MIN_RUN steps and by 45 degrees at a time, so the
                        // stroke is a run two across, or a diagonal stair three
                        // across, that the band draws with a straight edge. A
                        // stretch whose pieces the ground refuses anywhere is
                        // laid along its line as before.
                        auto free_pt = [&](size_t i) {
                            return span[i] < 0 && !skip[i] && !pinned[i] && (i == 0 || !pinned[i - 1]) && bank[i] < 0
                                   && in_this((int)floorf(fxs[i]), (int)floorf(fys[i]));
                        };
                        auto lay_pieces = [&](size_t a, size_t b, int sx, int sy, int* endx, int* endy, size_t* reached) {
                            const float PIECE_TOL = 1.5f;
                            const int PIECE_MIN_RUN = 4, LOOK = 4;
                            static const int DX8[8] = { 1, 1, 0, -1, -1, -1, 0, 1 };
                            static const int DY8[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
                            auto gx = [&](size_t k) { return fxs[k] - 0.5f; };
                            auto gy = [&](size_t k) { return fys[k] - 0.5f; };
                            const int ex = (int)floorf(fxs[b]), ey = (int)floorf(fys[b]);
                            auto octant = [&](float vx, float vy) {
                                int o = (int)lroundf(atan2f(vy, vx) / 0.78539816f);
                                return (o % 8 + 8) % 8;
                            };
                            auto off_line = [&](float px, float py, size_t k) {   // to the bent line near point k
                                float best = 1e9f;
                                for (size_t j = (k > a + 2 ? k - 2 : a); j < b && j <= k + 6; j++) {
                                    float ax = gx(j), ay = gy(j), vx = gx(j + 1) - ax, vy = gy(j + 1) - ay;
                                    float l2 = vx * vx + vy * vy;
                                    float u = l2 > 1e-6f ? fminf(1.0f, fmaxf(0.0f, ((px - ax) * vx + (py - ay) * vy) / l2)) : 0.0f;
                                    float qx = px - ax - u * vx, qy = py - ay - u * vy;
                                    best = fminf(best, qx * qx + qy * qy);
                                }
                                return sqrtf(best);
                            };
                            // A two by two the ground takes: each tile track already, or paintable, and no gap.
                            auto block_ok = [&](int qx, int qy) {
                                for (int c = 0; c < 4; c++) {
                                    int tx = qx + (c & 1), ty = qy + (c >> 1);
                                    if (lava_at(tx, ty)) return false;
                                    int wx = tx, wy = ty;
                                    if (!in_world(&wx, &wy)) return false;
                                    if (map->route[wy][wx] != ROUTE_NONE) continue;
                                    if (!can_paint(&tx, &ty)) return false;
                                }
                                return true;
                            };
                            std::vector<std::pair<int, int>> steps;
                            steps.push_back({ sx, sy });
                            int px = sx, py = sy, dir = -1, run = 0;
                            size_t k = a;
                            const int limit = 4 * (int)(b - a + 1) + 64;
                            while ((px != ex || py != ey) && (int)steps.size() < limit) {
                                while (k < b && (gx(k + 1) - px) * (gx(k + 1) - px) + (gy(k + 1) - py) * (gy(k + 1) - py)
                                                 <= (gx(k) - px) * (gx(k) - px) + (gy(k) - py) * (gy(k) - py)) k++;
                                const int rx = ex - px, ry = ey - py;
                                const int rem = std::max(abs(rx), abs(ry));
                                int want;
                                if (rem <= LOOK) want = octant((float)rx, (float)ry);      // straight in to the end
                                else {
                                    size_t t = std::min(b, k + LOOK);
                                    want = octant(gx(t) - px, gy(t) - py);
                                }
                                if (dir < 0) dir = want;
                                else if (want != dir) {
                                    const int turn = ((want - dir) % 8 + 8) % 8;   // 1..7
                                    const int toward = turn <= 4 ? (dir + 1) % 8 : (dir + 7) % 8;
                                    const float off = off_line((float)(px + DX8[dir]), (float)(py + DY8[dir]), k);
                                    if (rem <= LOOK) dir = want;
                                    else if (run >= PIECE_MIN_RUN && (off > PIECE_TOL || (turn >= 2 && turn <= 6))) { dir = toward; run = 0; }
                                    else if (off > PIECE_TOL + 1.5f) { dir = toward; run = 0; }   // a sharp bend in the line
                                }
                                // Refused ahead (a pond, a cliff's foot): 45 degrees
                                // aside instead, the side nearer the line's way first.
                                if (!block_ok(px + DX8[dir], py + DY8[dir])) {
                                    const int turn = ((want - dir) % 8 + 8) % 8;
                                    const int first = turn != 0 && turn <= 4 ? (dir + 1) % 8 : (dir + 7) % 8;
                                    const int second = first == (dir + 1) % 8 ? (dir + 7) % 8 : (dir + 1) % 8;
                                    if (block_ok(px + DX8[first], py + DY8[first])) dir = first;
                                    else if (block_ok(px + DX8[second], py + DY8[second])) dir = second;
                                    else break;                                     // nowhere: stop here
                                    run = 0;
                                }
                                px += DX8[dir]; py += DY8[dir]; run++;
                                steps.push_back({ px, py });
                            }
                            *reached = k;
                            const bool full = px == ex && py == ey;
                            s_pf[full ? 0 : 1]++;
                            brush_ox = brush_oy = 0;
                            for (auto [qx, qy] : steps) {
                                paint_trail(qx, qy);
                                for (int c = 0; c < 2; c++) {              // and the tree just below, whose crown is drawn a tile up
                                    int bx2 = qx + c, by2 = qy + 2;
                                    if (in_world(&bx2, &by2) && map->route[by2][bx2] == ROUTE_NONE &&
                                        (map->overlay[by2][bx2] == TILE_TREE || map->overlay[by2][bx2] == TILE_DEAD_TREE))
                                        map->overlay[by2][bx2] = 0;
                                }
                            }
                            *endx = px; *endy = py;
                            return full;
                        };
                        for (size_t i = 0; i < path.size(); i++) {
                            old_mark = 0;
                            bool tried_pieces = false;
                            if (free_pt(i) && have_last && (long)i > old_until) {
                                tried_pieces = true;
                                size_t j = i;
                                while (j + 1 < path.size() && free_pt(j + 1)) j++;
                                // from the point before it, so the pieces join what was laid
                                int endx, endy;
                                size_t reached = i - 1;
                                if (j > i) {
                                    const bool full = lay_pieces(i - 1, j, lastx, lasty, &endx, &endy, &reached);
                                    lastx = endx; lasty = endy;
                                    if (full) {
                                        lastfx = fxs[j] + 1.0f; lastfy = fys[j] + 1.0f;
                                        i = j;
                                        continue;
                                    }
                                    // Stopped short where nothing two by two fits: the
                                    // line's own stroke for a few points, then pieces again.
                                    lastfx = endx + 1.0f; lastfy = endy + 1.0f;
                                    old_until = (long)std::max(reached, i - 1) + PIECE_GAP;
                                    if (reached >= i) { i = reached; continue; }
                                }
                            }
                            // A span point is laid where the route put it, deck
                            // only, and takes no part in the joining-up below:
                            // interpolating onto or off a bridge would step
                            // diagonally across the deck and cut its corners.
                            if (span[i] >= 0) {
                                // the whole span at once, from its west end or
                                // its south one -- unless it is a deck already
                                // laid that the route is following
                                size_t j = i;
                                while (j + 1 < path.size() && span[j + 1] >= 0) j++;
                                bool from_i = span[i] ? wrap_dy(path[j] / MAP_WIDTH - path[i] / MAP_WIDTH) <= 0
                                                      : wrap_dx(path[j] % MAP_WIDTH - path[i] % MAP_WIDTH) >= 0;
                                int lo = path[from_i ? i : j];
                                if (is_raw_gap(lo % MAP_WIDTH, lo / MAP_WIDTH))
                                    lay_bridge(lo % MAP_WIDTH, lo / MAP_WIDTH, (int)(j - i + 1), span[i] == 1, linerun[lo]);
                                i = j;
                                have_last = false;
                                continue;
                            }
                            if (skip[i]) { have_last = false; continue; }
                            if (!g_old_stroke.empty())
                                old_mark = bank[i] >= 0 ? 2 : (pinned[i] || (i > 0 && pinned[i - 1])) ? 1
                                         : (long)i <= old_until ? 4 : !have_last ? 5 : 3;
                            if (bank[i] >= 0) { brush_ox = BANK_OX[bank[i]]; brush_oy = BANK_OY[bank[i]]; }
                            int ix = (int)floorf(fxs[i]), iy = (int)floorf(fys[i]);
                            if (!in_this(ix, iy)) {
                                ix = (int)ox[i];
                                iy = (int)oy[i];
                            }
                            // A trail away from any bridge: every tile whose
                            // middle lies within TRAIL_R of its line, the line
                            // running where the two by two brush has its middle
                            // (a point's tile plus one). Two tiles across at any
                            // slant. Stamped two by two at whole-tile steps, a
                            // winding line at a shallow slant came out three or
                            // four tiles thick, and the trail's thin band showed
                            // every one as a bulge (the user, 2026-11-09).
                            // A road too, since its bends (2026-12-15): stamped, its
                            // slants came out three tiles thick and lumpy. But not
                            // over its last few points, where it meets a street's
                            // end or a gate two by two as it always has.
                            const bool even = !pinned[i] && (i == 0 || !pinned[i - 1]) && bank[i] < 0
                                              && (reach || ((int)i >= 3 && (int)i + 3 < np));
                            const bool moved_ok = in_this((int)floorf(fxs[i]), (int)floorf(fys[i]));
                            float cx2 = (moved_ok ? fxs[i] : ox[i]) + 1.0f;
                            float cy2 = (moved_ok ? fys[i] : oy[i]) + 1.0f;
                            if (even) {
                                const float TRAIL_R = 1.0f;
                                float ax2 = have_last ? lastfx : cx2, ay2 = have_last ? lastfy : cy2;
                                float sx2 = cx2 - ax2, sy2 = cy2 - ay2, sl2 = sx2 * sx2 + sy2 * sy2;
                                int x0 = (int)floorf(fminf(ax2, cx2) - TRAIL_R) - 1, x1 = (int)ceilf(fmaxf(ax2, cx2) + TRAIL_R) + 1;
                                int y0 = (int)floorf(fminf(ay2, cy2) - TRAIL_R) - 1, y1 = (int)ceilf(fmaxf(ay2, cy2) + TRAIL_R) + 1;
                                bool refused = false;
                                for (int ty = y0; ty <= y1; ty++)
                                    for (int tx = x0; tx <= x1; tx++) {
                                        float qx = tx + 0.5f - ax2, qy = ty + 0.5f - ay2;
                                        float u = sl2 > 1e-6f ? fminf(1.0f, fmaxf(0.0f, (qx * sx2 + qy * sy2) / sl2)) : 0.0f;
                                        float ex = qx - u * sx2, ey = qy - u * sy2;
                                        if (ex * ex + ey * ey <= TRAIL_R * TRAIL_R + 0.01f) {
                                            { int qx = tx, qy = ty; if (!can_paint(&qx, &qy)) refused = true; }
                                            lay_track(tx, ty);
                                            // and the tree just below, whose crown is drawn a tile up, over the trail
                                            int bx2 = tx, by2 = ty + 1;
                                            if (in_world(&bx2, &by2) && map->route[by2][bx2] == ROUTE_NONE &&
                                                (map->overlay[by2][bx2] == TILE_TREE || map->overlay[by2][bx2] == TILE_DEAD_TREE))
                                                map->overlay[by2][bx2] = 0;
                                        }
                                    }
                                // A road's stroke cut to one tile beside a pond or a
                                // cliff draws as nothing: there the two by two goes
                                // down as well, slid over to where it fits.
                                if (refused && !reach) paint_trail(ix, iy);
                            } else if (!have_last) {
                                paint_trail(ix, iy);
                            } else {
                                int dxs = ix - lastx, dys = iy - lasty;
                                int steps = (abs(dxs) > abs(dys)) ? abs(dxs) : abs(dys);
                                if (steps < 1) steps = 1;
                                for (int s = 1; s <= steps; s++)
                                    paint_trail(lastx + dxs * s / steps,
                                                lasty + dys * s / steps);
                            }
                            lastx = ix; lasty = iy; lastfx = cx2; lastfy = cy2; have_last = true;
                        }
                        if (!approach.empty()) {
                            brush_ox = brush_oy = 0;
                            for (auto [qx, qy] : approach) {
                                paint_trail(qx, qy);
                                for (int c = 0; c < 2; c++) {          // the tree just below, whose crown is drawn a tile up
                                    int bx2 = qx + c, by2 = qy + 2;
                                    if (in_world(&bx2, &by2) && map->route[by2][bx2] == ROUTE_NONE &&
                                        (map->overlay[by2][bx2] == TILE_TREE || map->overlay[by2][bx2] == TILE_DEAD_TREE))
                                        map->overlay[by2][bx2] = 0;
                                }
                            }
                        }
                        return true;
                        };

                        // reach: a place a track already passes close by
                        // joins that track, door stretch or not. Barred from
                        // it, the branch set off along the track to the
                        // first place it might join and closed a ring with
                        // it (the user, 2026-11-09). The marks are put back
                        // after, for every other branch.
                        std::vector<int> lent;
                        if (reach) {
                            const int NEAR_JOIN = 6;
                            for (int dy = -NEAR_JOIN; dy <= NEAR_JOIN; dy++)
                                for (int dx = -NEAR_JOIN; dx <= NEAR_JOIN; dx++) {
                                    int nx = tex + dx, ny = tey + dy;
                                    if (!in_world(&nx, &ny)) continue;
                                    size_t ni = (size_t)ny * MAP_WIDTH + nx;
                                    if (map->route[ny][nx] == ROUTE_NONE || (onnet[ni] & 3)) continue;
                                    if (track_slant(map->overlay[ny][nx]) != SLANT_NONE) continue;
                                    onnet[ni] = 2;
                                    lent.push_back((int)ni);
                                }
                        }
                        bool laid = lay_branch(to);
                        for (int t : lent) onnet[t] = 0;
                        if (reach) {
                            // What was laid stays somewhere the next node's
                            // trail may end: it reaches the road. But not its
                            // last FORK_CLEAR tiles to this node's own door: a
                            // later trail forks off partway along it rather
                            // than running on from the door, one dungeon
                            // strung after the next (the user, 2026-11-09:
                            // "have them branch off instead of a continuous
                            // line connected"). Those tiles are walked over,
                            // never stopped at.
                            // 4, not 12: a wider stretch sent a branch from beyond the door
                            // round it and alongside the trail to join past it, closing a ring
                            // (2026-11-09). At 4 it forks in just short of the door, a Y.
                            const int FORK_CLEAR = fork_clear;   // 0: none (spurs)
                            for (int t : nettouched) {
                                int tx = t % MAP_WIDTH, ty = t / MAP_WIDTH;
                                bool by_door = FORK_CLEAR > 0 && abs(wrap_dx(tx - tex)) <= FORK_CLEAR && abs(wrap_dy(ty - tey)) <= FORK_CLEAR;
                                onnet[t] = map->route[ty][tx] == ROUTE_NONE || by_door ? 0
                                         : track_slant(map->overlay[ty][tx]) == SLANT_NONE ? 2 : 1;
                                if (by_door && map->route[ty][tx] != ROUTE_NONE)
                                    for (int dy = -3; dy <= 3; dy++)
                                        for (int dx = -3; dx <= 3; dx++) {
                                            int nx = tx + dx, ny = ty + dy;
                                            if (in_world(&nx, &ny)) nogo[(size_t)ny * MAP_WIDTH + nx] = 1;
                                        }
                            }
                            if (!laid) { s_trail_unroutable++; continue; }
                            int nd = anchor_node[edge_idx[ei].first];
                            if (!served[nd]) { served[nd] = 1; n_served++; }
                            continue;
                        }
                        if (laid && map->route[from / MAP_WIDTH][from % MAP_WIDTH] == ROUTE_NONE)
                            lay_branch(from);
                        for (int t : netq) onnet[t] &= 3;
                        for (int t : nettouched) onnet[t] = 0;
                        if (!laid) { s_trail_unroutable++; finish_edge(ei, false); continue; }
                        finish_edge(ei, true);
                    }
                }
                for (int c : comp) { incomp[c] = 0; nearedge[c] = 0; }
                // The depth also sits on gap tiles outside comp; a channel is
                // shared with the wasteland across it.
                for (int c : rimq) nearedge[c] = 0;
            }
        }
        if (getenv("ROUTE_STATS"))
            fprintf(stderr, "pieces: %d stretches whole, %d stopped short; lanes designed %d, routed %d; approaches designed %d, walked %d\n", s_pf[0], s_pf[1], s_lanes[0], s_lanes[1], s_appr[0], s_appr[1]);
        if (getenv("ROUTE_STATS"))
            fprintf(stderr, "route kind %d: %d edges, %d unroutable, %d of %d nodes served\n", route_kind, s_trail_edges,
                    s_trail_unroutable, reach ? n_served : -1, (int)nodes.size());
}

// --- Props: the country's things, laid in groups ---
//
// The desert's sand, the forest's grass, the plains' meadow and the snow are
// each laid with their props (PROP_KINDS) as a scatter of small groups -- a
// stand of cacti, a deadfall, a farmstead, an ice field -- with the odd lone
// thing between. A group
// is one theme and nothing else, so a farm's hay never stands among a ruin's
// statues. Group middles come off a jittered grid, one roll a GROUP_CELL and
// some cells skipped, so groups fall thirty or forty tiles apart without
// reading as a grid. In a group: the theme's anchor (the haystack, the ball
// court, the uprooted tree) at the middle, and a few fillers thrown round it,
// thinning out toward its edge, each kept a tile clear of the next.
//
// The ground of a large graveyard's or catacombs' yard and of a pyramid's
// court is the road's (the user, 2026-12-17: "catacombs/graveyards large
// ground should be replaced with trail blob", and the pyramids' courts too):
// stamped as TILE_PATH so every pass up to the roads keeps off it as before,
// then, once the last lane is down, each of its tiles goes back to the site's
// own ground with road over it, wall to wall, and the road through the gate
// runs on into it. Last of the route passes, so a court is never a place a
// road may join anywhere along its edge.
// A yard has one gate, on the side the country roads come to it from (the
// user, 2026-12-18: "it doesnt make sense for a trail to wrap around a
// graveyard just to enter on the opposite side ... the entrances should
// always prioritize the side closest to the trail"). Every side whose ground
// takes a road is a candidate when the yard is stamped; the Roads take the
// nearest (pick in the country roads' waves) and the rest are shut here.

// The yard's floor and walls, of the entrance's yard.
static bool yard_box_at(const DungeonEntrance* e, int x, int y) {
    int span, H;
    graveyard_yard_size(e->type, span, H);
    const int L = e->x - span / 2 - H, T = e->y - 1;
    const int dy = wrap_dy(y - T), dx = wrap_dx(x - L), lx = H - dy;
    return dy >= 0 && dy <= H && dx >= lx && dx <= lx + span;
}
// Whether another road already runs into gate w's road out: shutting it
// would leave that road ending at the wall.
static bool stub_joined(const Tilemap* map, const DungeonEntrance* e, int w) {
    YardGate g;
    yard_gate(e->type, e->x, e->y, w, &g);
    std::unordered_set<int> own;
    for (int i = 0; i < g.n; i++) { int x = g.tile[i][0], y = g.tile[i][1]; if (in_world(&x, &y)) own.insert(y * MAP_WIDTH + x); }
    for (int t = 0; t < 2; t++) { int x = g.gap[t][0], y = g.gap[t][1]; if (in_world(&x, &y)) own.insert(y * MAP_WIDTH + x); }
    static const int N4[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
    for (int i = 0; i < g.n; i++)
        for (const auto& o : N4) {
            int x = g.tile[i][0] + o[0], y = g.tile[i][1] + o[1];
            if (!in_world(&x, &y) || own.count(y * MAP_WIDTH + x) || yard_box_at(e, x, y)) continue;
            if (map->route[y][x] != ROUTE_NONE) return true;
        }
    return false;
}
// Gate w walled up again: its gap fenced, its road out taken up (route only:
// it left the ground as it was) and what it cleared put back.
static void shut_gate(Tilemap* map, DungeonEntrance* e, int w) {
    YardGate g;
    yard_gate(e->type, e->x, e->y, w, &g);
    if (!(e->yard_gates & GATE_BARE))
        for (int i = 0; i < g.n; i++) {
            int x = g.tile[i][0], y = g.tile[i][1];
            if (!in_world(&x, &y)) continue;
            map->route[y][x] = ROUTE_NONE;
            for (int dy = 0; dy <= 1; dy++) {
                int bx = x, by = y + dy;
                if (!in_world(&bx, &by)) continue;
                auto it = s_stub_overlay.find(by * MAP_WIDTH + bx);
                if (it != s_stub_overlay.end() && map->overlay[by][bx] == 0) map->overlay[by][bx] = it->second;
            }
        }
    const int WALL = e->type == DUNGEON_ENT_CATACOMBS ? YARD_WALL_MARK : YARD_FENCE_MARK;
    for (int t = 0; t < 2; t++) {
        int x = g.gap[t][0], y = g.gap[t][1];
        if (!in_world(&x, &y)) continue;
        map->route[y][x] = ROUTE_NONE;
        map->overlay[y][x] = WALL;
    }
    e->yard_gates &= ~(1 << w);
    s_yard_gate_epoch++;
}
// Gate w opened: its gap cleared and its road out laid, as the stamp lays it.
static void open_gate(Tilemap* map, DungeonEntrance* e, int w) {
    YardGate g;
    yard_gate(e->type, e->x, e->y, w, &g);
    for (int t = 0; t < 2; t++) {
        int x = g.gap[t][0], y = g.gap[t][1];
        if (in_world(&x, &y)) map->overlay[y][x] = 0;
    }
    for (int i = 0; i < g.n; i++) {
        int x = g.tile[i][0], y = g.tile[i][1];
        if (!in_world(&x, &y)) continue;
        if (map->overlay[y][x]) s_stub_overlay.emplace(y * MAP_WIDTH + x, map->overlay[y][x]);
        map->overlay[y][x] = 0;
        map->route[y][x] = ROUTE_ROAD;
        int bx = x, by = y + 1;
        if (in_world(&bx, &by) && (map->overlay[by][bx] == TILE_TREE || map->overlay[by][bx] == TILE_DEAD_TREE)) {
            s_stub_overlay.emplace(by * MAP_WIDTH + bx, map->overlay[by][bx]);
            map->overlay[by][bx] = 0;
        }
    }
    e->yard_gates |= 1 << w;
    s_yard_gate_epoch++;
}
// Whether gate w's road leads on past its own road out, into the network.
static bool gate_leads_on(const Tilemap* map, const DungeonEntrance* e, int w) {
    static const int N4[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
    YardGate g;
    yard_gate(e->type, e->x, e->y, w, &g);
    std::unordered_set<int> seen;
    std::vector<std::pair<int,int>> q;
    for (int t = 0; t < 2; t++) q.push_back({ g.gap[t][0], g.gap[t][1] });
    const size_t CAP = (size_t)g.n + 40;
    for (size_t h = 0; h < q.size() && seen.size() < CAP; h++)
        for (const auto& o : N4) {
            int x = q[h].first + o[0], y = q[h].second + o[1];
            if (yard_box_at(e, x, y)) continue;
            int wx = x, wy = y;
            if (!in_world(&wx, &wy) || map->route[wy][wx] == ROUTE_NONE) continue;
            if (!seen.insert(wy * MAP_WIDTH + wx).second) continue;
            q.push_back({ x, y });
        }
    return seen.size() >= CAP;
}
// A yard no road reaches: one opening, with no road out, on the side facing
// the nearest road (the user's pick, 2026-12-18), where the ground just
// outside it is still clear. Last of the roads, so lanes count too.
static void open_remote_yards(Tilemap* map) {
    int opened = 0;
    for (const auto& kv : s_remote_yards) {
        DungeonEntrance* e = &map->dungeon_entrances[kv.first];
        const int cand = kv.second;
        int span, H;
        graveyard_yard_size(e->type, span, H);
        const int L = e->x - span / 2 - H, T = e->y - 1;
        const int mx = L + H / 2 + span / 2, my = T + H / 2;   // the yard's middle
        // the nearest road, ring by ring
        int px = 0, py = 0;
        bool found = false;
        for (int r = 1; r <= 400 && !found; r++)
            for (int i = -r; i <= r && !found; i++)
                for (int side = 0; side < 4 && !found; side++) {
                    int x = mx + (side < 2 ? i : (side == 2 ? -r : r));
                    int y = my + (side < 2 ? (side == 0 ? -r : r) : i);
                    int wx = x, wy = y;
                    if (!in_world(&wx, &wy) || map->route[wy][wx] == ROUTE_NONE || yard_box_at(e, x, y)) continue;
                    px = x; py = y; found = true;
                }
        // The candidate nearest the road whose ground just outside is clear
        // (a road there is a way in too); failing that the nearest at all --
        // a yard is never left walled in all round.
        int best = -1, any = -1;
        long best_d = LONG_MAX, any_d = LONG_MAX;
        for (int w = 0; w < 3; w++) {
            if (!(cand & (1 << w))) continue;
            YardGate g;
            yard_gate(e->type, e->x, e->y, w, &g);
            bool clear = true;                               // the ground just outside the gap
            for (int i = 0; i < 2 && i < g.n && clear; i++) {
                int x = g.tile[i][0], y = g.tile[i][1];
                clear = in_world(&x, &y) && (map->route[y][x] != ROUTE_NONE ||
                        map->overlay[y][x] == 0 || map->overlay[y][x] == TILE_TREE || map->overlay[y][x] == TILE_DEAD_TREE);
            }
            const long dx = wrap_dx(g.ax - px), dy = wrap_dy(g.ay - py);
            const long d = found ? dx * dx + dy * dy : w;    // no road anywhere near: south first
            if (d < any_d) { any_d = d; any = w; }
            if (clear && d < best_d) { best_d = d; best = w; }
        }
        if (best < 0) best = any;
        if (best < 0) continue;
        YardGate g;
        yard_gate(e->type, e->x, e->y, best, &g);
        for (int t = 0; t < 2; t++) {
            int x = g.gap[t][0], y = g.gap[t][1];
            if (in_world(&x, &y)) map->overlay[y][x] = 0;
        }
        for (int i = 0; i < 2 && i < g.n; i++) {             // a tree in the way out: gone
            int x = g.tile[i][0], y = g.tile[i][1];
            if (in_world(&x, &y) && (map->overlay[y][x] == TILE_TREE || map->overlay[y][x] == TILE_DEAD_TREE ||
                                     map->overlay[y][x] == TILE_ROCK)) map->overlay[y][x] = 0;
        }
        e->yard_gates = (1 << best) | GATE_BARE;
        s_yard_gate_epoch++;
        opened++;
    }
    if (getenv("ROUTE_STATS")) fprintf(stderr, "remote yards given a bare opening: %d of %d\n", opened, (int)s_remote_yards.size());
    s_remote_yards.clear();
    s_stub_overlay.clear();
}
// ROUTE_STATS: every yard has one gate, and a gate with a road leads on
// past its own road out; and how much road hugs a yard's walls.
static void yard_census(const Tilemap* map) {
    s_yard_census[0] = s_yard_census[1] = s_yard_census[2] = 0;
    int yards = 0, multi = 0, dangling = 0, hug = 0, bare = 0;
    static const int N4[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
    for (int i = 0; i < map->num_dungeon_entrances; i++) {
        const DungeonEntrance* e = &map->dungeon_entrances[i];
        if (e->type != DUNGEON_ENT_GRAVEYARD_LG && e->type != DUNGEON_ENT_CATACOMBS) continue;
        yards++;
        const int n = __builtin_popcount(e->yard_gates & 7);
        if (n > 1) { multi++; fprintf(stderr, "  yard %d,%d has %d gates\n", e->x, e->y, n); }
        {   // its fence closed: a walk from the door, the gap counted shut, never leaves the outline
            int span, H;
            graveyard_yard_size(e->type, span, H);
            const int L = e->x - span / 2 - H, T = e->y - 1, B = T + H, sz = e->size + 1;
            std::unordered_set<long long> gaps, seen, ends;
            for (int w = 0; w < 3; w++) {
                if (!(e->yard_gates & (1 << w))) continue;
                YardGate g;
                yard_gate(e->type, e->x, e->y, w, &g);
                for (int t = 0; t < 2; t++) gaps.insert((long long)g.gap[t][1] * 100000 + g.gap[t][0]);
                int qx, qy;
                if (yard_gate_end(g, w, &qx, &qy)) ends.insert((long long)qy * 100000 + qx);
            }
            std::vector<std::pair<int, int>> q{ { e->x, e->y + sz } };
            seen.insert((long long)(e->y + sz) * 100000 + e->x);
            bool leak = false;
            int on_road = 0, cells = 0, lx = 0, ly = 0;
            for (size_t k = 0; k < q.size() && !leak; k++) {
                const int x = q[k].first, y = q[k].second;
                if (!(y > T && y < B && x > L + (B - y) && x < L + span + (B - y))) { leak = true; lx = x; ly = y; break; }
                cells++;
                int wx = x, wy = y;
                if (in_world(&wx, &wy) && map->route[wy][wx] != ROUTE_NONE && !ends.count((long long)y * 100000 + x)) on_road++;
                for (auto& d : N4) {
                    const int nx = x + d[0], ny = y + d[1];
                    const long long key = (long long)ny * 100000 + nx;
                    int vx = nx, vy = ny;
                    if (seen.count(key) || gaps.count(key) || !in_world(&vx, &vy) || !tilemap_is_walkable(map, vx, vy)) continue;
                    if (map->tiles[vy][vx] == TILE_DUNGEON_GRAVEYARD_LG) continue;
                    if (entrance_art_role(map->overlay[vy][vx]) != ART_NONE) continue;   // the mausoleum's, its pixels its collision
                    seen.insert(key);
                    q.push_back({ nx, ny });
                }
            }
            if (leak) { s_yard_census[0]++; fprintf(stderr, "  yard %d,%d: fence open at %d,%d\n", e->x, e->y, lx - e->x, ly - e->y); }
            if (on_road) { s_yard_census[1] += on_road; fprintf(stderr, "  yard %d,%d: %d road tiles inside\n", e->x, e->y, on_road); }
            if (cells < 20) { s_yard_census[2]++; fprintf(stderr, "  yard %d,%d: only %d inside\n", e->x, e->y, cells); }
        }
        if (e->yard_gates & GATE_BARE) { bare++; continue; }
        for (int w = 0; w < 3; w++) {
            if (!(e->yard_gates & (1 << w))) continue;
            if (!gate_leads_on(map, e, w)) { dangling++; fprintf(stderr, "  yard %d,%d gate %d leads nowhere\n", e->x, e->y, w); }
        }
        // road hugging the yard: outside it, within a tile of its walls, not its own gate's road
        int span, H;
        graveyard_yard_size(e->type, span, H);
        const int L = e->x - span / 2 - H, T = e->y - 1;
        std::unordered_set<int> own;
        int yhug = 0;
        for (int w = 0; w < 3; w++) {
            if (!(e->yard_gates & (1 << w))) continue;
            YardGate g;
            yard_gate(e->type, e->x, e->y, w, &g);
            for (int k = 0; k < g.n; k++) { int x = g.tile[k][0], y = g.tile[k][1]; if (in_world(&x, &y)) own.insert(y * MAP_WIDTH + x); }
        }
        for (int y = T - 1; y <= T + H + 1; y++)
            for (int x = L - 1; x <= L + span + H + 1; x++) {
                if (yard_box_at(e, x, y)) continue;
                bool by_wall = false;
                for (int oy = -1; oy <= 1 && !by_wall; oy++)
                    for (int ox = -1; ox <= 1 && !by_wall; ox++) by_wall = yard_box_at(e, x + ox, y + oy);
                int wx = x, wy = y;
                if (by_wall && in_world(&wx, &wy) && map->route[wy][wx] != ROUTE_NONE && !own.count(wy * MAP_WIDTH + wx)) { hug++; yhug++; }
            }
        if (yhug >= 6) fprintf(stderr, "  yard %d,%d (gates %d): %d road tiles along its walls\n", e->x, e->y, e->yard_gates, yhug);
    }
    fprintf(stderr, "yard census: %d yards, %d with more than one gate, %d gates leading nowhere, %d bare openings, %d road tiles hugging walls\n",
            yards, multi, dangling, bare, hug);
    fprintf(stderr, "yard fences: %d open, %d road tiles inside, %d nearly empty; %d fence cells moved in, over %d yards\n",
            s_yard_census[0], s_yard_census[1], s_yard_census[2], s_yard_census[3], s_yard_census[4]);
}

static int court_ground(const Tilemap* map, int x0, int y0, int x1, int y1);
static void lay_courts(Tilemap* map) {
    int courts = 0;
    for (int i = 0; i < map->num_dungeon_entrances; i++) {
        const DungeonEntrance* e = &map->dungeon_entrances[i];
        // The ground the court goes back to: the commonest open ground round
        // it (the entrance's recorded biome is coarser -- forest, open ground).
        auto ground_round = [&](int x0, int y0, int x1, int y1) { return court_ground(map, x0, y0, x1, y1); };
        int ground = TILE_GRASS;
        // The inside goes back to the ground round it, unpaved: a yard has no
        // court (the user, 2026-12-19: "graveyards large dont have a
        // courtyard. the trail stops right at the entrance").
        auto unpave = [&](int x, int y) {
            if (!in_world(&x, &y) || map->tiles[y][x] != TILE_PATH || map->route[y][x] != ROUTE_NONE ||
                is_yard_wall(map->overlay[y][x])) return;
            map->tiles[y][x] = ground;
        };
        const int ex = e->x, ey = e->y;
        if (e->type == DUNGEON_ENT_GRAVEYARD_LG || e->type == DUNGEON_ENT_CATACOMBS) {
            int span, H;
            graveyard_yard_size(e->type, span, H);
            const int L = ex - span / 2 - H, B = ey - 1 + H;
            ground = ground_round(L - 2, ey - 3, L + span + H + 2, B + 2);
            for (int ty = ey - 1; ty <= B; ty++)
                for (int tx = L + (B - ty); tx <= L + span + (B - ty); tx++) unpave(tx, ty);
            // Its gate's gap is the road's end, where it has one; a bare
            // opening is the ground's own.
            for (int w = 0; w < 3; w++) {
                if (!(e->yard_gates & (1 << w))) continue;
                YardGate g;
                yard_gate(e->type, ex, ey, w, &g);
                for (int t = 0; t < 2; t++) {
                    int x = g.gap[t][0], y = g.gap[t][1];
                    if (!in_world(&x, &y) || is_yard_wall(map->overlay[y][x])) continue;
                    if (map->tiles[y][x] == TILE_PATH) map->tiles[y][x] = ground;
                    if (map->overlay[y][x] == TILE_TREE || map->overlay[y][x] == TILE_DEAD_TREE) map->overlay[y][x] = 0;
                    if (!(e->yard_gates & GATE_BARE)) map->route[y][x] = ROUTE_ROAD;
                }
                int qx, qy;
                if (!(e->yard_gates & GATE_BARE) && yard_gate_end(g, w, &qx, &qy) && in_world(&qx, &qy) &&
                    !is_yard_wall(map->overlay[qy][qx])) map->route[qy][qx] = ROUTE_ROAD;
            }
            courts++;
        }
    }
    if (getenv("ROUTE_STATS")) fprintf(stderr, "courts paved: %d; yards a road comes to %d (%d)\n",
                                       courts, s_yard_gate_stats[0], s_yard_gate_stats[1]);
}

// The plains have two themes, and the Mayan ruins ring the step pyramids --
// the plains' pyramids, not the desert's tombs -- MAYAN_NEAR0..MAYAN_NEAR1
// tiles out, in the woods too where a pyramid stands among them. Elsewhere a
// ruin field stands only on the plains where a slow noise runs high,
// and farms keep FARM_FROM_PYRAMID from a pyramid and THEMES_APART from any
// ruin, so the two countries never meet.
//
// Last of the overlay's stages but the sweeps: after the roads and trails, so
// a route is never pushed aside by a cart, and kept off them.
// A few tiles of bare ground shut inside a trail -- where it bends back on
// itself or meets another track at a slant -- read as a hole, a ring round
// nothing; filled, where `paintable` says the ground is bare and open. A
// pocket of more than HOLE_MAX tiles is left alone. Run before the props as
// well as after the spurs: left open until then, a hole is where a stray
// barrel gets set down, and a hole with a barrel in it is never filled.
static int fill_trail_holes(Tilemap* map, const std::function<bool(int, int)>& paintable, const uint8_t* fresh) {
    const int HOLE_MAX = 8;   // a sliver between two strokes side by side too (2026-11-09)
    int holes = 0;
    std::vector<int> pocket;
    for (int y0 = 0; y0 < MAP_HEIGHT; y0++)
        for (int x0 = 0; x0 < MAP_WIDTH; x0++) {
            if (map->route[y0][x0] != ROUTE_NONE) continue;
            int lx = x0 - 1, ly = y0;                       // only start beside a trail, to keep this cheap
            if (!in_world(&lx, &ly) || !fresh[(size_t)ly * MAP_WIDTH + lx]) continue;   // beside what this pass laid
            pocket.clear();
            pocket.push_back(y0 * MAP_WIDTH + x0);
            bool closed = true;
            for (size_t h = 0; h < pocket.size() && closed; h++) {
                int qx = pocket[h] % MAP_WIDTH, qy = pocket[h] / MAP_WIDTH;
                const int D4[4][2] = { {1,0}, {-1,0}, {0,1}, {0,-1} };
                for (int d = 0; d < 4 && closed; d++) {
                    int nx = qx + D4[d][0], ny = qy + D4[d][1];
                    if (!in_world(&nx, &ny)) { closed = false; break; }
                    if (map->route[ny][nx] != ROUTE_NONE) continue;
                    int ni = ny * MAP_WIDTH + nx;
                    if (std::find(pocket.begin(), pocket.end(), ni) != pocket.end()) continue;
                    pocket.push_back(ni);
                    if ((int)pocket.size() > HOLE_MAX) closed = false;
                }
            }
            if (!closed) continue;
            bool bare = true;
            for (int t : pocket) {                          // bare, or a tree a trail fells as it is laid
                int ov = map->overlay[t / MAP_WIDTH][t % MAP_WIDTH];
                bare = bare && paintable(t % MAP_WIDTH, t / MAP_WIDTH) && (ov == 0 || ov == TILE_TREE || ov == TILE_DEAD_TREE);
            }
            if (!bare) continue;
            for (int t : pocket) { map->route[t / MAP_WIDTH][t % MAP_WIDTH] = ROUTE_ROAD; map->overlay[t / MAP_WIDTH][t % MAP_WIDTH] = 0; }
            holes++;
        }
    if (getenv("ROUTE_STATS")) fprintf(stderr, "trail holes filled: %d\n", holes);
    return holes;
}

#include "poi_layout.inc"     // the unique places, on their own ground (include/poi.h)

// The prop groups lay_props laid, for the spurs (lay_prop_spurs): the
// middle, the theme, and whether a barn stands in it.
struct PropSite { int x, y, theme; bool barn; int door_x, door_y; };   // door: the ground in front of the barn's doors, or -1
static std::vector<PropSite> s_prop_sites;
static int s_barn_stats[2];      // the last world's farmsteads that rolled a barn, and those it stood in
// Each barn's way in (barn_a..barn_h): every barn in the world its own inside (the user,
// 2026-12-21: "every barn in the overworld has a unique interior design ... but it must
// follow rules so everything is still traversable"). tools/barn_variants.py lays each type
// VARIANTS layouts of its rooms, each checked walkable, a chest in every one; the nth barn
// of a type laid opens that type's nth (more than a world lays of a type, so none repeat).
// A type not drawn yet borrows barn a's, a stride apart. a, g, h have two storeys
// (ground, stairwell, loft); c, e two rooms on one floor; b, d, f one room.
#include "barn_rooms.inc"
static int barn_room(int design, int nth) {
    if (BARN_ROOMS[design].variants <= 0) { nth = nth * 8 + design; design = 0; }
    const BarnRooms& b = BARN_ROOMS[design];
    if (b.variants <= 0) return 0;
    return b.base + (nth % b.variants) * b.per;
}

static void lay_props(Tilemap* map, unsigned int seed, int ix0, int iy0, int ix1, int iy1,
                      int cx, int cy, int hw) {
    s_prop_sites.clear();
    // The barns (props.py barn_a..): about a third of the farmsteads stand one, and about a
    // third of those have a lane to them (the user, 2026-11-16: "bring the number of barns
    // to around 33% but still have the trail ones make up around 1/3 of that"). A lane can
    // only reach a farmstead near a road or trail, so a farmstead there is the likelier to
    // have a barn (BARN_PCT_NEAR) than one out in the fields (BARN_PCT_FAR),
    // of eight designs, the least used first and never one within BARN_REPEAT_R of its own.
    std::vector<int> barn_kinds;
    for (int k = 0; k < PROP_KIND_N; k++)
        if (!strncmp(PROP_NAMES[k], "barn_", 5)) barn_kinds.push_back(k);
    const int BARN_PCT_NEAR = 60, BARN_PCT_FAR = 25, BARN_REPEAT_R = 120, BARN_TRIES = 40;
    const int BARN_LANE_D = 6;                                  // the clear strip in front of a barn's doors
    const int BARN_NEAR = 34;                                   // tiles from a road or trail: within a lane's reach
    // How far each tile lies from a road or trail, out to BARN_NEAR (the tracks are laid by now).
    std::vector<uint8_t> track_dist((size_t)MAP_WIDTH * MAP_HEIGHT, 0xFF);
    {
        std::vector<int> q;
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++)
                if (map->route[y][x] != ROUTE_NONE) { track_dist[(size_t)y * MAP_WIDTH + x] = 0; q.push_back(y * MAP_WIDTH + x); }
        const int DX4[4] = {1,-1,0,0}, DY4[4] = {0,0,1,-1};
        for (size_t h = 0; h < q.size(); h++) {
            int qx = q[h] % MAP_WIDTH, qy = q[h] / MAP_WIDTH, d = track_dist[q[h]];
            if (d >= BARN_NEAR) continue;
            for (int k = 0; k < 4; k++) {
                int nx = qx + DX4[k], ny = qy + DY4[k];
                if (!in_world(&nx, &ny)) continue;
                size_t ni = (size_t)ny * MAP_WIDTH + nx;
                if (track_dist[ni] != 0xFF) continue;
                track_dist[ni] = (uint8_t)(d + 1);
                q.push_back((int)ni);
            }
        }
    }
    std::vector<int> barn_uses(barn_kinds.size(), 0);
    struct BarnAt { int x, y, design; };
    std::vector<BarnAt> barns_laid;
    s_barn_stats[0] = s_barn_stats[1] = 0;
    const int GROUP_CELL = 36, SKIP_PCT = 25, STRAY_ROLL = 32686;   // a lone thing about a tile in four hundred
    const int MAYAN_NEAR0 = 12, MAYAN_NEAR1 = 60, FARM_FROM_PYRAMID = 70, THEMES_APART = 50;
    const float RUIN_FIELD = 24500.0f;                             // the slow noise's cut: a ruin field away from any pyramid
    const int TRAIL_PCT = 15, CAMP_PCT = 15, EXPEDITION_PCT = 20, REMAINS_PCT = 17;
    const int GROUPS_APART = 20, RING_GROUPS = 4, RING_TRIES = 24;  // any two groups' middles; a pyramid's ruins
    const int s = (int)seed;

    std::vector<std::pair<int, int>> pyramids;                      // the step pyramids
    for (int i = 0; i < map->num_dungeon_entrances; i++) {
        const DungeonEntrance& e = map->dungeon_entrances[i];
        if (e.type == DUNGEON_ENT_PYRAMID && e.biome != TILE_SAND) pyramids.push_back({ e.x, e.y });
    }
    auto pyramid_dist = [&](int x, int y) {
        int best = INT_MAX;
        for (auto& p : pyramids) {
            int dx = wrap_dx(x - p.first), dy = wrap_dy(y - p.second);
            best = std::min(best, (int)sqrtf((float)(dx * dx + dy * dy)));
        }
        return best;
    };
    auto biome_at = [&](int x, int y) {
        int t = map->tiles[y][x];
        return t == TILE_SAND ? PB_DESERT : t == TILE_GRASS ? PB_FOREST : t == TILE_MEADOW ? PB_PLAINS
             : t == TILE_SNOW ? PB_SNOW : t == TILE_WASTELAND ? PB_WASTE : -1;
    };
    auto is_tree = [&](int ov) { return ov == TILE_TREE || ov == TILE_DEAD_TREE; };
    auto void_near = [&](int x, int y, int r) {       // a void pool within r tiles: the wasteland's rubble lies there
        for (int dy = -r; dy <= r; dy++)
            for (int dx = -r; dx <= r; dx++) {
                int nx = x + dx, ny = y + dy;
                if (in_world(&nx, &ny) && map->tiles[ny][nx] == TILE_LAVA) return true;
            }
        return false;
    };
    // Kept clear: towns, entrances (their art rises above the stamp), the
    // landmarks, the villages, the boss sites and the start's ring.
    auto kept_clear = [&](int x, int y) {
        int ddx = wrap_dx(x - cx), ddy = wrap_dy(y - cy);
        if (ddx * ddx + ddy * ddy <= (hw + 8) * (hw + 8)) return true;
        for (const TownPlacement& t : map->towns) {
            int x0, y0, x1, y1;
            town_box(t, &x0, &y0, &x1, &y1);
            if (t.x >= 0 && x > x0 - 4 && x < x1 + 4 && y > y0 - 4 && y < y1 + 4) return true;
        }
        for (int i = 0; i < map->num_dungeon_entrances; i++) {
            const DungeonEntrance& e = map->dungeon_entrances[i];
            int dx = wrap_dx(x - e.x), dy = wrap_dy(y - e.y);
            if (abs(dx) <= 8 && dy >= -12 && dy <= 4) return true;
        }
        for (int i = 0; i < map->num_landmarks; i++) {
            const LandmarkPlacement& l = map->landmarks[i];
            const LandmarkKind& k = LANDMARK_KINDS[l.kind];
            int dx = wrap_dx(x - l.x), dy = wrap_dy(y - l.y);
            if (dx >= -3 && dx < k.w + 3 && dy >= -3 && dy < k.h + 4) return true;
        }
        return village_at(map, x, y) >= 0 || poi_at(map, x, y, 7) >= 0 || boss_site_at(map, x, y);   // the unique places with room round them
    };
    // Whether kind k fits with its top left at (x, y) on this ground: every
    // cell it draws on bare (or a tree, if fell), a margin round it free of
    // art and routes, and no tree's crown rising into its bottom row.
    std::vector<const EntranceArt*> art(PROP_KIND_N, nullptr);     // each kind's block, for which of its cells it draws on
    for (int k = 0; k < PROP_KIND_N; k++)
        for (const EntranceArt& e : ENTRANCE_ART)
            if (e.type == TOWN_HOUSE && e.col == PROP_KINDS[k].col && e.row == PROP_KINDS[k].row) art[k] = &e;
    auto fits = [&](int k, int x, int y, int ground, bool fell) {
        const PropKind& p = PROP_KINDS[k];
        const EntranceArt* a = art[k];
        // a volcano stands shoulder to shoulder with the next in its grove
        const int m = p.biome == PB_WASTE ? 0 : p.w * p.h >= 4 ? 2 : 1;
        int cells = 0;
        for (int j = -m; j <= p.h + m - 1; j++)
            for (int i = -m; i <= p.w + m - 1; i++) {
                int wx = x + i, wy = y + j;
                if (!in_world(&wx, &wy) || wx < ix0 || wx >= ix1 || wy < iy0 || wy >= iy1) return false;
                int ov = map->overlay[wy][wx];
                if (map->route[wy][wx] != ROUTE_NONE || entrance_art_role(ov) != ART_NONE || is_yard_wall(ov)) return false;
                bool inside = i >= 0 && i < p.w && j >= 0 && j < p.h;
                if (!inside) {
                    if (j == p.h && i >= 0 && i < p.w && is_tree(ov) && !fell) return false;
                    continue;
                }
                if (a && !a->has(i, j)) continue;
                if (map->tiles[wy][wx] != ground || (ov != 0 && !(fell && is_tree(ov)))) return false;
                if (s_cliff_elev[wy][wx] || cliff_bars_overlay(wx, wy) || !overlay_site_dry(map, wx, wy)) return false;
                if (kept_clear(wx, wy)) return false;
                cells++;
            }
        return cells > 0;
    };
    auto lay = [&](int k, int x, int y, bool fell) {
        const PropKind& p = PROP_KINDS[k];
        if (fell)                                           // the trees on its ground and the row in front
            for (int j = 0; j <= p.h; j++)
                for (int i = -1; i <= p.w; i++) {
                    int wx = x + i, wy = y + j;
                    if (in_world(&wx, &wy) && is_tree(map->overlay[wy][wx])) map->overlay[wy][wx] = 0;
                }
        int wx = x, wy = y;
        in_world(&wx, &wy);
        lay_prop(map, k, wx, wy);
    };
    // A kind of the theme by weight (anchors, or the fillers), or -1.
    auto pick = [&](int theme, bool anchor, int r) {
        int total = 0;
        for (int k = 0; k < PROP_KIND_N; k++)
            if ((PROP_KINDS[k].themes >> theme & 1) && PROP_KINDS[k].anchor == (int)anchor) total += PROP_KINDS[k].weight;
        if (!total) return -1;
        r %= total;
        for (int k = 0; k < PROP_KIND_N; k++)
            if ((PROP_KINDS[k].themes >> theme & 1) && PROP_KINDS[k].anchor == (int)anchor && (r -= PROP_KINDS[k].weight) < 0) return k;
        return -1;
    };

    struct Group { int x, y, theme, props; };
    std::vector<Group> groups;
    int stats_props[PB_COUNT] = {}, stats_strays[PB_COUNT] = {};
    auto near_group = [&](int x, int y, int d, int theme_other) {   // a group within d (of that theme, or any if -1)
        for (const Group& g : groups) {
            if (theme_other >= 0 && g.theme != theme_other) continue;
            int dx = wrap_dx(x - g.x), dy = wrap_dy(y - g.y);
            if (dx * dx + dy * dy < d * d) return true;
        }
        return false;
    };
    // A group of the theme round (x, y): its anchor there, its fillers round
    // it. False if the anchor has nowhere to stand.
    auto group = [&](int x, int y, int theme, unsigned rs) {
        const int ground = map->tiles[y][x];
        // a camp clears its own ground; ruins in the woods stand among the trees
        const bool fell = theme == TH_CAMP || theme == TH_EXPEDITION || (theme == TH_MAYAN && ground == TILE_GRASS);
        auto roll = [&](int n) { rs = rs * 1664525u + 1013904223u; return (int)((rs >> 16) % (unsigned)n); };
        int ak = pick(theme, true, roll(1 << 15)), placed = 0;
        bool barn = false;
        int door_x = -1, door_y = -1;
        if (ak < 0) return false;
        const PropKind& a = PROP_KINDS[ak];
        for (int t = 0; t < 16 && !placed; t++) {               // nudged to the nearest place it fits
            int ox = x - a.w / 2 + (t ? roll(7) - 3 : 0), oy = y - a.h + 1 + (t ? roll(7) - 3 : 0);
            if (fits(ak, ox, oy, ground, fell)) { lay(ak, ox, oy, fell); placed = 1; }
        }
        if (!placed) return false;
        // the farmstead's barn, behind (north of) the haystack: the designs in the order
        // least used, then farthest from the nearest of its own; the first that fits
        const bool track_near = track_dist[(size_t)y * MAP_WIDTH + x] <= BARN_NEAR;
        if (theme == TH_FARM && !barn_kinds.empty() && roll(100) < (track_near ? BARN_PCT_NEAR : BARN_PCT_FAR)) {
            const int n = (int)barn_kinds.size();
            std::vector<int> order(n), near_own(n, INT_MAX);
            for (int i = 0; i < n; i++) order[i] = i;
            for (const BarnAt& b : barns_laid) {
                int dx = wrap_dx(x - b.x), dy = wrap_dy(y - b.y);
                near_own[b.design] = std::min(near_own[b.design], (int)sqrtf((float)(dx * dx + dy * dy)));
            }
            const unsigned tie = (unsigned)tile_noise(x, y, s ^ 0xBA4E);
            std::sort(order.begin(), order.end(), [&](int a2, int b2) {
                bool ra = near_own[a2] < BARN_REPEAT_R, rb = near_own[b2] < BARN_REPEAT_R;
                if (ra != rb) return !ra;                          // never near its own, if any is free
                if (ra && near_own[a2] != near_own[b2]) return near_own[a2] > near_own[b2];
                if (barn_uses[a2] != barn_uses[b2]) return barn_uses[a2] < barn_uses[b2];
                return ((a2 * 2654435761u) ^ tie) < ((b2 * 2654435761u) ^ tie);
            });
            s_barn_stats[0]++;
            bool stood = false;
            for (int oi = 0; oi < n && !stood; oi++) {
                const int bk = barn_kinds[order[oi]];
                const PropKind& b = PROP_KINDS[bk];
                for (int t = 0; t < BARN_TRIES && !stood; t++) {
                    // behind the haystack first, then anywhere round it, a little farther each try
                    int reach = 1 + t / 4;
                    int ox = x - b.w / 2 + (t ? roll(2 * reach + 1) - reach : 0);
                    int oy = y - a.h - b.h - 1 + (t ? roll(2 * reach + 1) - reach : 0);
                    if (t >= BARN_TRIES / 2) { ox += (roll(2) ? 1 : -1) * (b.w + 1); oy += a.h + 1; }
                    // and the lane's way to its doors clear: a strip four wide and six deep in
                    // front of them (the user's feedback, 2026-12-16: the haystack the barn
                    // stood behind blocked every lane to its doors)
                    const int dx0 = ox + (PROP_DOOR_PX[bk] - 8) / 16, dy0 = oy + b.h;
                    bool clear = true;
                    for (int cy2 = 0; cy2 < BARN_LANE_D && clear; cy2++)
                        for (int cx2 = -1; cx2 <= 2 && clear; cx2++) {
                            int tx = dx0 + cx2, ty = dy0 + cy2;
                            if (!in_world(&tx, &ty)) { clear = false; break; }
                            int ov = map->overlay[ty][tx];
                            clear = ov == 0 || ov == TILE_TREE || ov == TILE_DEAD_TREE;
                        }
                    if (clear && fits(bk, ox, oy, ground, fell)) {
                        lay(bk, ox, oy, fell);
                        stood = barn = true;
                        const int nth = barn_uses[order[oi]]++;
                        barns_laid.push_back({ x, y, order[oi] });
                        door_x = ox + (PROP_DOOR_PX[bk] - 8) / 16; door_y = oy + b.h;   // 16: a sheet cell, in pixels; a lane is two tiles wide, x and x + 1 straddle the doors
                        in_world(&door_x, &door_y);
                        // the doors open the barn's room: the two tiles they straddle, on its foot row
                        int dtx = door_x, dty = oy + b.h - 1;
                        if (in_world(&dtx, &dty) && map->num_doors < MAX_INTERIOR_DOORS)
                            map->doors[map->num_doors++] = { dtx, dty, 2, barn_room(order[oi], nth) };
                    }
                }
            }
            s_barn_stats[1] += stood;
        }
        // a volcano grove is dense, as the references' red groves are (the user, 2026-10-27:
        // "make volcanoes larger/denser"): many cones packed close round the big one
        const bool grove = theme == TH_VOLCANO;
        const int want = theme == TH_CAMP ? 2 + roll(3) : grove ? 10 + roll(7) : 3 + roll(5);
        const int R = grove ? 3 + roll(2) : 5 + roll(5);
        std::vector<int> used(PROP_KIND_N, 0);              // no more than two of a small thing, one of a bigger
        for (int t = 0; t < want * 8 && placed <= want; t++) {
            int k = pick(theme, false, roll(1 << 15));
            if (k < 0) break;
            const PropKind& p = PROP_KINDS[k];
            if (used[k] >= (grove ? (p.w * p.h >= 4 ? 4 : 6) : p.w * p.h == 1 ? 2 : 1)) continue;
            int dx = roll(R + 1) - roll(R + 1), dy = (roll(R + 1) - roll(R + 1)) * 4 / 5;   // thinning toward the edge
            int ox = x + dx - p.w / 2, oy = y + dy - p.h + 1;
            if (barn) {                                    // never in the barn's lane strip
                bool in_lane = false;
                for (int py2 = 0; py2 < p.h && !in_lane; py2++)
                    for (int px2 = 0; px2 < p.w && !in_lane; px2++) {
                        int ddx = wrap_dx(ox + px2 - door_x), ddy = wrap_dy(oy + py2 - door_y);
                        in_lane = ddx >= -1 && ddx <= 2 && ddy >= 0 && ddy < BARN_LANE_D;
                    }
                if (in_lane) continue;
            }
            if (fits(k, ox, oy, ground, fell)) { lay(k, ox, oy, fell); placed++; used[k]++; }
        }
        groups.push_back({ x, y, theme, placed });
        s_prop_sites.push_back({ x, y, theme, barn, door_x, door_y });
        stats_props[biome_at(x, y)] += placed;
        return true;
    };

    // The ruins round each step pyramid first, on the plains or in the woods:
    // RING_GROUPS of them if the ground allows, a fair way round it.
    for (size_t i = 0; i < pyramids.size() && !s_gen_cancel; i++) {
        int laid = 0;
        for (int t = 0; t < RING_TRIES && laid < RING_GROUPS; t++) {
            float ang = tile_noise((int)i, t, s ^ 0x9A0B7) * (6.2831853f / 32768.0f);
            int d = MAYAN_NEAR0 + 4 + tile_noise((int)i, t, s ^ 0x9A0B8) % (MAYAN_NEAR1 - MAYAN_NEAR0 - 8);
            int x = pyramids[i].first + (int)(cosf(ang) * d), y = pyramids[i].second + (int)(sinf(ang) * d);
            if (!in_world(&x, &y) || x < ix0 || y < iy0 || x >= ix1 || y >= iy1) continue;
            int b = biome_at(x, y);
            if ((b != PB_PLAINS && b != PB_FOREST) || pyramid_dist(x, y) < MAYAN_NEAR0 || near_group(x, y, GROUPS_APART, -1)) continue;
            laid += group(x, y, TH_MAYAN, (unsigned)tile_noise((int)i, t, s ^ 0x9A0B9) * 2654435761u);
        }
    }

    // Then the country at large, a group a grid cell.
    for (int gy = 0; gy * GROUP_CELL < MAP_HEIGHT && !s_gen_cancel; gy++)
        for (int gx = 0; gx * GROUP_CELL < MAP_WIDTH; gx++) {
            if (tile_noise(gx, gy, s ^ 0x9A0B0) % 100 < SKIP_PCT) continue;
            int x = gx * GROUP_CELL + tile_noise(gx, gy, s ^ 0x9A0B1) % GROUP_CELL;
            int y = gy * GROUP_CELL + tile_noise(gx, gy, s ^ 0x9A0B2) % GROUP_CELL;
            if (x < ix0 || y < iy0 || x >= ix1 || y >= iy1) continue;
            const int biome = biome_at(x, y);
            if (biome < 0 || near_group(x, y, GROUPS_APART, -1)) continue;
            const int r = tile_noise(x, y, s ^ 0x9A0B3) % 100;
            const int pd = biome == PB_DESERT || biome == PB_SNOW || biome == PB_WASTE ? INT_MAX : pyramid_dist(x, y);
            if (pd < MAYAN_NEAR0) continue;
            int theme;
            if (biome == PB_DESERT)
                theme = r < TRAIL_PCT ? TH_TRAIL : cluster_noise(x, y, s ^ 0xF07) > 16000 ? TH_CACTUS : TH_ROCK;
            else if (biome == PB_SNOW)
                theme = r < EXPEDITION_PCT ? TH_EXPEDITION : cluster_noise(x, y, s ^ 0x9A0BA) > 16000 ? TH_ICE : TH_MAMMOTH;
            else if (biome == PB_WASTE)
                theme = void_near(x, y, 7) ? TH_RUBBLE : r < REMAINS_PCT ? TH_REMAINS : TH_VOLCANO;   // the remains away from the void
            else if (pd <= MAYAN_NEAR1)
                theme = TH_MAYAN;                           // a pyramid's ruins, in the woods as on the plains
            else if (biome == PB_FOREST)
                theme = r < CAMP_PCT ? TH_CAMP : cluster_noise(x, y, s ^ 0x9A0B4) > 16000 ? TH_DEADFALL : TH_UNDERGROWTH;
            else if (pd >= FARM_FROM_PYRAMID)
                theme = cliff_value_noise(x, y, 200, 200, s ^ 0x9A0B5) > RUIN_FIELD ? TH_MAYAN : TH_FARM;
            else
                continue;
            if (poi_lookalike_near(map, x, y, theme)) continue;     // not beside the unique place it would pass for
            // the other country's groups kept well off
            if (theme == TH_FARM && near_group(x, y, THEMES_APART, TH_MAYAN)) continue;
            if (theme == TH_MAYAN && near_group(x, y, THEMES_APART, TH_FARM)) continue;
            group(x, y, theme, (unsigned)tile_noise(x, y, s ^ 0x9A0B6) * 2654435761u + (unsigned)gx * 97u + (unsigned)gy);
        }

    // The lone things between: the plains' only its grass, so nothing of
    // either country strays into the other's.
    const int tumbleweed = prop_kind_named("tumbleweed");
    for (int y = iy0; y < iy1 && !s_gen_cancel; y++)
        for (int x = ix0; x < ix1; x++) {
            if (tile_noise(x, y, s ^ 0x9A0C0) <= STRAY_ROLL) continue;
            const int biome = biome_at(x, y);
            if (biome < 0 || map->overlay[y][x] != 0) continue;
            int total = 0;
            for (int k = 0; k < PROP_KIND_N; k++)
                if (PROP_KINDS[k].biome == biome) total += PROP_KINDS[k].stray;
            if (!total) continue;
            int r = tile_noise(x, y, s ^ 0x9A0C1) % total, k = 0;
            for (; k < PROP_KIND_N; k++)
                if (PROP_KINDS[k].biome == biome && (r -= PROP_KINDS[k].stray) < 0) break;
            // The tumbleweed is not laid: it blows through instead (src/tumbleweed.cpp).
            // Its roll is still made, so every other stray lands where it did.
            if (k == tumbleweed) continue;
            const PropKind& p = PROP_KINDS[k];
            int ox = x, oy = y - p.h + 1;
            if (fits(k, ox, oy, map->tiles[y][x], false)) { lay(k, ox, oy, false); stats_strays[biome]++; }
        }

    if (getenv("PROP_STATS")) {
        static const char* BN[PB_COUNT] = { "desert", "forest", "plains", "snow", "wasteland" };
        static const char* TN[TH_COUNT] = { "cactus", "rock", "trail", "deadfall", "camp", "undergrowth", "farm", "mayan",
                                            "ice", "expedition", "mammoth", "volcano", "rubble", "remains" };
        int per_theme[TH_COUNT] = {};
        for (const Group& g : groups) per_theme[g.theme]++;
        for (int b = 0; b < PB_COUNT; b++) {
            long sum = 0; int n = 0;                        // each group's nearest neighbour of its biome
            for (const Group& g : groups) {
                if (PROP_THEME_BIOME[g.theme] != b) continue;
                int best = INT_MAX;
                for (const Group& h : groups) {
                    if (&h == &g || PROP_THEME_BIOME[h.theme] != b) continue;
                    int dx = wrap_dx(g.x - h.x), dy = wrap_dy(g.y - h.y);
                    best = std::min(best, dx * dx + dy * dy);
                }
                if (best != INT_MAX) { sum += (long)sqrtf((float)best); n++; }
            }
            fprintf(stderr, "props %s: %d in groups, %d strays, nearest group %ld tiles on average\n",
                    BN[b], stats_props[b], stats_strays[b], n ? sum / n : 0L);
        }
        for (int t = 0; t < TH_COUNT; t++) {
            const Group* big = nullptr;                     // the fullest, to go and look at
            for (const Group& g : groups)
                if (g.theme == t && (!big || g.props > big->props)) big = &g;
            fprintf(stderr, "  %-12s %d groups", TN[t], per_theme[t]);
            if (big) fprintf(stderr, ", fullest %d props at %d,%d", big->props, big->x, big->y);
            fprintf(stderr, "\n");
        }
        int mixed = 0, nearest = INT_MAX;                    // farm and ruin groups closer than THEMES_APART
        for (const Group& g : groups)
            for (const Group& h : groups)
                if (g.theme == TH_FARM && h.theme == TH_MAYAN) {
                    int dx = wrap_dx(g.x - h.x), dy = wrap_dy(g.y - h.y), d = (int)sqrtf((float)(dx * dx + dy * dy));
                    nearest = std::min(nearest, d);
                    if (d < THEMES_APART) mixed++;
                }
        fprintf(stderr, "  farm-ruin pairs closer than %d: %d (nearest %d)\n", THEMES_APART, mixed, nearest);
        {                                                    // the barns: how many farmsteads, how even, how far apart
            int farms = 0, same_near = INT_MAX;
            for (const Group& g : groups) farms += g.theme == TH_FARM;
            for (size_t i = 0; i < barns_laid.size(); i++)
                for (size_t j = i + 1; j < barns_laid.size(); j++)
                    if (barns_laid[i].design == barns_laid[j].design) {
                        int dx = wrap_dx(barns_laid[i].x - barns_laid[j].x), dy = wrap_dy(barns_laid[i].y - barns_laid[j].y);
                        same_near = std::min(same_near, (int)sqrtf((float)(dx * dx + dy * dy)));
                    }
            fprintf(stderr, "  barns: %d of %d farmsteads (%d rolled one), designs", (int)barns_laid.size(), farms, s_barn_stats[0]);
            for (int u : barn_uses) fprintf(stderr, " %d", u);
            fprintf(stderr, ", nearest same design %d tiles\n", same_near == INT_MAX ? -1 : same_near);
        }
        for (auto& p : pyramids) {
            int n = 0;
            for (const Group& g : groups)
                if (g.theme == TH_MAYAN) {
                    int dx = wrap_dx(g.x - p.first), dy = wrap_dy(g.y - p.second);
                    if (dx * dx + dy * dy <= MAYAN_NEAR1 * MAYAN_NEAR1) n++;
                }
            fprintf(stderr, "  step pyramid (%d,%d): %d ruin groups round it\n", p.first, p.second, n);
        }
    }
}

void tilemap_build_overworld_phase2(Tilemap* map, unsigned int seed) {
    // Run at idle priority so this thread doesn't compete with the game loop
#ifdef _WIN32
    // Windows has no SCHED_IDLE; lowest priority is the closest equivalent
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#else
    struct sched_param sp = {0};
    pthread_setschedparam(pthread_self(), SCHED_IDLE, &sp);
#endif

    const int cx = MAP_WIDTH  / 2;
    const int cy = MAP_HEIGHT / 2;
    const int hw = 90;

    // Which edge the ocean occupies (0=W, 1=E, 2=N, 3=S): phase 1's roll.
    const int ocean_side = map->ocean_side;
    // The interior the scatter passes work over: a row short of each hard
    // border, and the whole of the joined axis.
    map->wharf_tip = { -1, -1 };   // laid with the coastal town's wharf, if there is one
    map->lighthouse_door = -1;
    const int ix0 = wrapx() ? 0 : 1, ix1 = wrapx() ? MAP_WIDTH  : MAP_WIDTH  - 1;
    const int iy0 = wrapy() ? 0 : 1, iy1 = wrapy() ? MAP_HEIGHT : MAP_HEIGHT - 1;

    GEN_STAGE(map, "before Ocean");
    // --- Ocean ---
    // The waterline, kept past the pass: the coastal town is placed from it.
    static int coast_h[MAP_HEIGHT]; // used for W/E oceans (varies along Y)
    static int coast_v[MAP_WIDTH];  // used for N/S oceans (varies along X)
    {

        // The coastline runs along the joined axis, so its smoothing goes
        // twice round the world and keeps the second lap: the first ends
        // where the second begins, and the shore meets itself at the seam.
        auto smooth_round = [](int* coast, int n) {
            static int raw[MAP_WIDTH > MAP_HEIGHT ? MAP_WIDTH : MAP_HEIGHT];
            for (int i = 0; i < n; i++) raw[i] = coast[i];
            float sc = (float)raw[0];
            for (int i = 1; i < 2 * n; i++) {
                sc = sc * 0.97f + (float)raw[i % n] * 0.03f;
                if (i >= n) coast[i % n] = (int)sc;
            }
        };
        if (ocean_side == 0 || ocean_side == 1) {
            for (int y = 0; y < MAP_HEIGHT; y++)
                coast_h[y] = 300 + (tile_noise(0, y, 999) % 120);
            smooth_round(coast_h, MAP_HEIGHT);
            for (int y = 0; y < MAP_HEIGHT; y++) {
                int depth = coast_h[y];
                if (ocean_side == 0) { // west
                    for (int x = 0; x <= depth; x++)
                        map->tiles[y][x] = TILE_WATER;
                } else { // east
                    for (int x = MAP_WIDTH - 1 - depth; x < MAP_WIDTH; x++)
                        map->tiles[y][x] = TILE_WATER;
                }
            }
        } else {
            for (int x = 0; x < MAP_WIDTH; x++)
                coast_v[x] = 300 + (tile_noise(x, 0, 999) % 120);
            smooth_round(coast_v, MAP_WIDTH);
            for (int x = 0; x < MAP_WIDTH; x++) {
                int depth = coast_v[x];
                if (ocean_side == 2) { // north
                    for (int y = 0; y <= depth; y++)
                        map->tiles[y][x] = TILE_WATER;
                } else { // south
                    for (int y = MAP_HEIGHT - 1 - depth; y < MAP_HEIGHT; y++)
                        map->tiles[y][x] = TILE_WATER;
                }
            }
        }
    }

    GEN_STAGE(map, "before Rivers");
    // --- Rivers ---
    if (s_gen_cancel) return;
    const float PI = 3.14159265f;
    int guard_r = TOWN_W / 2, brush_r = 6;
    unsigned int cnt_seed = seed * 1664525u + 1013904223u;
    int num_rivers = 5 + (int)((cnt_seed >> 16) % 6);
    cnt_seed = cnt_seed * 1664525u + 1013904223u;
    float global_offset = (cnt_seed >> 16) / (float)0x10000 * 2.0f * PI;
    float spoke_step = 2.0f * PI / num_rivers;

    // Angle pointing from hub toward the ocean side
    float ocean_angle;
    switch (ocean_side) {
        case 0: ocean_angle =  PI;         break; // west
        case 1: ocean_angle =  0.0f;       break; // east
        case 2: ocean_angle = -PI * 0.5f;  break; // north
        default:ocean_angle =  PI * 0.5f;  break; // south
    }

    // The spoke closest to the ocean direction becomes the delta river
    int ocean_idx = 0; float best_ocean = 999.0f;
    for (int i = 0; i < num_rivers; i++) {
        float base = global_offset + i * spoke_step;
        float d = fabsf(fmodf(fabsf(base - ocean_angle), 2.0f * PI));
        if (d > PI) d = 2.0f * PI - d;
        if (d < best_ocean) { best_ocean = d; ocean_idx = i; }
    }
    for (int i = 0; i < num_rivers; i++) {
        float base = global_offset + i * spoke_step;
        unsigned int ps = (seed ^ (unsigned int)(0x3333*(i+1))) * 1664525u + 1013904223u;
        float perturb = ((int)(ps >> 16) % 1000 - 500) / 500.0f * spoke_step * 0.35f;
        float angle = base + perturb;
        while (angle >  PI) angle -= 2.0f * PI;
        while (angle < -PI) angle += 2.0f * PI;
        float dx = cosf(angle), dy = sinf(angle);
        int sx = cx + (int)(dx * (TOWN_W / 2)), sy = cy + (int)(dy * (TOWN_W / 2));
        unsigned int js = (seed ^ (unsigned int)(0x7777*(i+1))) * 1664525u + 1013904223u;
        int jitter_range = (3 + (int)((js >> 16) % 3)) * 6;
        if (i == ocean_idx) {
            generate_delta_river(map, sx, sy, dx, dy,
                                 seed ^ (unsigned int)(i * 0x1111), ocean_side,
                                 cx, cy, guard_r, brush_r, jitter_range);
        } else {
            int max_steps;
            // Rivers heading toward the cliff side (opposite ocean) cut off early
            bool toward_cliff;
            switch (ocean_side) {
                case 0: toward_cliff = (fabsf(dx) >= fabsf(dy) && dx > 0.0f); break; // cliff=E
                case 1: toward_cliff = (fabsf(dx) >= fabsf(dy) && dx < 0.0f); break; // cliff=W
                case 2: toward_cliff = (fabsf(dy) >= fabsf(dx) && dy > 0.0f); break; // cliff=S
                default:toward_cliff = (fabsf(dy) >= fabsf(dx) && dy < 0.0f); break; // cliff=N
            }
            if (toward_cliff) {
                int dist;
                switch (ocean_side) {
                    case 0: dist = MAP_WIDTH  - sx; break;
                    case 1: dist = sx;              break;
                    case 2: dist = MAP_HEIGHT - sy; break;
                    default:dist = sy;              break;
                }
                int half    = dist / 2;
                int three_q = dist * 3 / 4;
                unsigned int ls = (seed ^ (unsigned int)(0x9999*(i+1))) * 1664525u + 1013904223u;
                max_steps = half + (int)((ls >> 16) % (three_q - half + 1));
            } else if (wrapx() ? (fabsf(dx) >= fabsf(dy)) : (fabsf(dy) >= fabsf(dx))) {
                // Bound for a joined edge. There is no shore to end at, and
                // a river left to run would go round the world and back
                // through its own source; it crosses the seam and, some way
                // past it, peters out as the cliff-side rivers do.
                int dist = wrapx() ? (dx > 0.0f ? MAP_WIDTH  - sx : sx)
                                   : (dy > 0.0f ? MAP_HEIGHT - sy : sy);
                unsigned int ls = (seed ^ (unsigned int)(0x9999*(i+1))) * 1664525u + 1013904223u;
                max_steps = dist + 300 + (int)((ls >> 16) % 600);
            } else {
                max_steps = MAP_WIDTH + MAP_HEIGHT;
            }
            march_river(map, sx, sy, dx, dy,
                        seed ^ (unsigned int)(i * 0x1111), cx, cy, guard_r, brush_r,
                        max_steps, jitter_range, 0);
        }
    }

    GEN_STAGE(map, "before Cliff gradient direction");
    // --- Cliff gradient direction ---
    // Cliffs are dense on the side opposite the ocean.
    {
        unsigned int gs = seed ^ 0xB00B5EED;
        gs = gs * 1664525u + 1013904223u;
        int cliff_side = (ocean_side + 2) % 4; // opposite of ocean

        float peak_x, peak_y;
        float rand01 = (float)((gs >> 16) & 0xFFFF) / (float)0xFFFF;
        switch (cliff_side) {
            case 1: // east — pick along right edge
                peak_x = (float)MAP_WIDTH;
                peak_y = rand01 * MAP_HEIGHT;
                break;
            case 0: // west — pick along left edge
                peak_x = 0.0f;
                peak_y = rand01 * MAP_HEIGHT;
                break;
            case 2: // north — pick along top edge
                peak_x = rand01 * MAP_WIDTH;
                peak_y = 0.0f;
                break;
            default: // south — pick along bottom edge
                peak_x = rand01 * MAP_WIDTH;
                peak_y = (float)MAP_HEIGHT;
                break;
        }

        // Reference point: center of the ocean-side boundary
        switch (ocean_side) {
            case 0: s_cliff_ref_x = 0.0f;              s_cliff_ref_y = MAP_HEIGHT * 0.5f; break;
            case 1: s_cliff_ref_x = (float)MAP_WIDTH;  s_cliff_ref_y = MAP_HEIGHT * 0.5f; break;
            case 2: s_cliff_ref_x = MAP_WIDTH * 0.5f;  s_cliff_ref_y = 0.0f;              break;
            default:s_cliff_ref_x = MAP_WIDTH * 0.5f;  s_cliff_ref_y = (float)MAP_HEIGHT; break;
        }

        map->cliff_peak_x = peak_x;
        map->cliff_peak_y = peak_y;
        // The gradient runs straight from the ocean edge to the mountain
        // edge. It used to lean toward the peak, which put a slope across
        // the joined axis and a step in it at the seam; the peak still pulls
        // the wasteland toward itself, through peak_nearness below.
        s_cliff_dir_x   = (ocean_side == 0) ? 1.0f : (ocean_side == 1) ? -1.0f : 0.0f;
        s_cliff_dir_y   = (ocean_side == 2) ? 1.0f : (ocean_side == 3) ? -1.0f : 0.0f;
        s_cliff_dir_len = (ocean_side <= 1) ? (float)MAP_WIDTH : (float)MAP_HEIGHT;
    }

    GEN_STAGE(map, "before Cliff blocked prepass");
    // --- Cliff blocked prepass ---
    const int CLIFF_CLEAR = 20;
    memset(water_keepout, 0, sizeof(water_keepout));
    for (int y = 0; y < MAP_HEIGHT; y++) {
        for (int x = 0; x < MAP_WIDTH; x++) {
            int t = map->tiles[y][x];
            if (t != TILE_RIVER && t != TILE_WATER) continue;
            for (int by = y - CLIFF_CLEAR; by <= y + CLIFF_CLEAR; by++)
                for (int bx = x - CLIFF_CLEAR; bx <= x + CLIFF_CLEAR; bx++) {
                    int kx = bx, ky = by;
                    if (in_world(&kx, &ky)) water_keepout[ky][kx] = true;
                }
        }
    }

    GEN_STAGE(map, "before Biome pass");
    // --- Biome pass: woods and meadow everywhere, then one desert, one snow
    // country and one wasteland, each a single blob placed from home ---
    //
    // The three were thresholds on a 300-tile noise field once, and came out
    // as a quilt: snow in five to nine pieces, wasteland anywhere from a
    // fiftieth of the land to an eighth, by seed. A biome's content is seven
    // enemies and a dungeon kind or two, so the eighth identical snow patch
    // is where the world starts repeating itself. One blob each, BLOB_R in
    // radius (about a tenth of the land, four minutes' walk across): the
    // desert nearer home on the ocean half, the snow and the wasteland
    // farther out on the mountain half, the wasteland up against the peak.
    if (s_gen_cancel) return;
    {
        const int BIOME_GRID = 300;   // the forest / meadow lattice
        static_assert(MAP_WIDTH % 300 == 0 && MAP_HEIGHT % 300 == 0, "the biome lattice must close on the joined axis");
        for (int y = iy0; y < iy1; y++) {
            if ((y & 63) == 0 && s_gen_cancel) return;
            for (int x = ix0; x < ix1; x++) {
                if (map->tiles[y][x] != TILE_GRASS) continue;
                int ddx = x - cx, ddy = y - cy;
                if (ddx*ddx + ddy*ddy <= hw*hw) continue;
                // Leaning to forest: the three countries used to come out of
                // both, and mountains stand on forest, not meadow.
                if (cliff_value_noise(x, y, BIOME_GRID, BIOME_GRID, (int)(seed ^ 0xC0FFEEu)) > 18200.0f)
                    map->tiles[y][x] = TILE_MEADOW;   // open plains; else dense forest
            }
        }

        // The three countries. A centre is drawn until it fits its window:
        // where it lies along the ocean-to-mountain axis (proj, 0 at the
        // ocean's edge, 1 at the mountain edge; home is at 0.5), how far it
        // is from home, and how clear of the others. The desert keeps two
        // radii from the snow so the two never share a border -- the fixup
        // below would lay fifty tiles of meadow along it. The wasteland may
        // touch the snow. The blob's edge wanders a fifth of the radius
        // either way on 200-tile noise, and the smoothing below rounds it.
        const int BLOB_R = 500;
        auto proj_at = [&](int px, int py) -> float {
            float p = (((float)px - s_cliff_ref_x) * s_cliff_dir_x +
                       ((float)py - s_cliff_ref_y) * s_cliff_dir_y) / s_cliff_dir_len;
            return p < 0.0f ? 0.0f : p > 1.0f ? 1.0f : p;
        };
        auto wdist = [&](int ax, int ay, int bx, int by) -> float {
            float dx = (float)wrap_dx(ax - bx), dy = (float)wrap_dy(ay - by);
            return sqrtf(dx*dx + dy*dy);
        };
        auto open_ground = [&](int px, int py) {
            int t = map->tiles[py][px];
            return t == TILE_GRASS || t == TILE_MEADOW;
        };
        auto blob = [&](int tile, int bx, int by, unsigned int salt) {
            const int reach = BLOB_R + BLOB_R / 5;
            for (int dy = -reach; dy <= reach; dy++)
                for (int dx = -reach; dx <= reach; dx++) {
                    int px = bx + dx, py = by + dy;
                    if (!in_world(&px, &py)) continue;
                    if (px < ix0 || px >= ix1 || py < iy0 || py >= iy1) continue;   // the border rows stay
                    if (!open_ground(px, py)) continue;
                    float r = BLOB_R * (0.8f + 0.4f * cliff_value_noise(px, py, 200, 200, (int)salt) / 32767.0f);
                    if ((float)(dx*dx + dy*dy) <= r*r) map->tiles[py][px] = tile;
                }
        };
        unsigned int bs = seed ^ 0xB10B5u;
        auto roll = [&](int& px, int& py) {
            bs = bs*1664525u + 1013904223u; px = (int)((bs >> 16) % MAP_WIDTH);
            bs = bs*1664525u + 1013904223u; py = (int)((bs >> 16) % MAP_HEIGHT);
        };
        auto draw = [&](int& ox, int& oy, auto fits) -> bool {
            for (int attempt = 0; attempt < 4000; attempt++) {
                int px, py; roll(px, py);
                if (open_ground(px, py) && fits(px, py)) { ox = px; oy = py; return true; }
            }
            return false;
        };
        const float APART = 2.0f * BLOB_R + 150.0f;   // desert from snow or wasteland: never a border
        const float TOUCH = BLOB_R + 250.0f;          // snow from wasteland: may meet, not overlap
        int dx0 = -1, dy0 = -1, sx0 = -1, sy0 = -1, wx0 = -1, wy0 = -1;

        // Desert: the ocean half, 950-1250 from home, so its near edge is the
        // 500-600 tiles out the story's two desert sites ask for.
        if (!draw(dx0, dy0, [&](int px, int py) {
                float p = proj_at(px, py), d = wdist(px, py, cx, cy);
                return p >= 0.22f && p <= 0.48f && d >= 950.0f && d <= 1250.0f; }))
            draw(dx0, dy0, [&](int px, int py) { return proj_at(px, py) <= 0.5f && wdist(px, py, cx, cy) >= 700.0f; });
        if (dx0 >= 0) blob(TILE_SAND, dx0, dy0, seed ^ 0x5A4Du);

        // Snow: the mountain half, a thousand or more from home.
        if (!draw(sx0, sy0, [&](int px, int py) {
                float p = proj_at(px, py);
                return p >= 0.55f && p <= 0.85f && wdist(px, py, cx, cy) >= 1000.0f
                    && (dx0 < 0 || wdist(px, py, dx0, dy0) >= APART); }))
            draw(sx0, sy0, [&](int px, int py) {
                return proj_at(px, py) >= 0.5f && (dx0 < 0 || wdist(px, py, dx0, dy0) >= APART); });
        if (sx0 >= 0) blob(TILE_SNOW, sx0, sy0, seed ^ 0x5004u);

        // Wasteland: of four hundred fitting draws, the one nearest the peak,
        // and farther from home than the snow. Kept 420 tiles off the
        // mountain edge so half of it lies inside the villages' 450-tile
        // margin.
        {
            auto fits = [&](int px, int py) {
                float p = proj_at(px, py);
                return p >= 0.55f && p <= 0.86f && wdist(px, py, cx, cy) >= 1100.0f
                    && (sx0 < 0 || wdist(px, py, sx0, sy0) >= TOUCH)
                    && (dx0 < 0 || wdist(px, py, dx0, dy0) >= APART);
            };
            float best = 1e30f;
            for (int attempt = 0, found = 0; attempt < 20000 && found < 400; attempt++) {
                int px, py; roll(px, py);
                if (!open_ground(px, py) || !fits(px, py)) continue;
                found++;
                float pd = wdist(px, py, (int)map->cliff_peak_x, (int)map->cliff_peak_y);
                if (pd < best) { best = pd; wx0 = px; wy0 = py; }
            }
            if (wx0 < 0)
                draw(wx0, wy0, [&](int px, int py) {
                    return proj_at(px, py) >= 0.5f && (sx0 < 0 || wdist(px, py, sx0, sy0) >= TOUCH); });
            if (wx0 >= 0) blob(TILE_WASTELAND, wx0, wy0, seed ^ 0x3A57u);
        }
    }

    GEN_STAGE(map, "before Biome smoothing");
    // --- Biome smoothing: eliminate tiny isolated patches ---
    if (s_gen_cancel) return;
    // 7 passes of the 7x7 majority vote. Only biome tiles participate;
    // structural tiles (water, cliff, rock, river) are left alone.
    if (!biome_majority_smooth(map, 7)) return;

    GEN_STAGE(map, "before Biome adjacency fixup");
    // --- Biome adjacency fixup ---
    // Rule 1: TILE_SAND cannot be adjacent to TILE_SNOW.
    // Rule 2: TILE_SNOW can only be adjacent to TILE_GRASS or TILE_MEADOW (among biome tiles).
    // Any SAND within SNOW_BUFFER tiles of snow is converted to TILE_MEADOW,
    // creating a wide meadow/forest transition zone between the two biomes.
    //
    // "Is there snow within fifty tiles" asked once for the whole map rather
    // than once per tile of desert. It used to be a 101x101 box scan per sand
    // tile — ten thousand reads to answer a question whose answer at the tile
    // next door differs by two columns of it — and it cost a fifth of the whole
    // build.
    //
    // The same answer, not a near one. Two things make the hoist exact. The
    // loop only ever writes MEADOW, and MEADOW is not SNOW, so nothing it does
    // can change the answer for a tile it has not reached yet; the predicate is
    // constant across the pass. And a Chebyshev reach is a square, so the
    // dilation separates into a pass along each axis, which is what turns
    // O(map * radius^2) into O(map).
    {
        const int SNOW_BUFFER = 50;

        // Along each row first: snow anywhere in [x-B, x+B]. Clamped at the map
        // edge, which the result never depends on — the apply loop below reads
        // only the interior, exactly as the box scan did.
        // On the joined axis the reach runs through the seam: a span that
        // crosses it is the end of the row plus the start of it.
        static int pre[MAP_WIDTH + 1];
        for (int y = 0; y < MAP_HEIGHT; y++) {
            pre[0] = 0;
            for (int x = 0; x < MAP_WIDTH; x++)
                pre[x + 1] = pre[x] + (map->tiles[y][x] == TILE_SNOW ? 1 : 0);
            for (int x = 0; x < MAP_WIDTH; x++) {
                int a = x - SNOW_BUFFER, b = x + SNOW_BUFFER, n;
                if (wrapx() && a < 0)                n = pre[b + 1] + pre[MAP_WIDTH] - pre[a + MAP_WIDTH];
                else if (wrapx() && b > MAP_WIDTH-1) n = pre[MAP_WIDTH] - pre[a] + pre[b + 1 - MAP_WIDTH];
                else {
                    if (a < 0) a = 0;
                    if (b > MAP_WIDTH - 1) b = MAP_WIDTH - 1;
                    n = pre[b + 1] - pre[a];
                }
                s_biome_near[y][x] = (unsigned char)(n > 0);
            }
        }

        // Then down the columns, as a window that gains a row and loses a row
        // rather than a per-column prefix sum: both are O(map), but this one
        // touches two whole rows in order instead of striding a column at a
        // time, and the row walk is the one the cache likes. The window is
        // filled with the rows either side of row 0 -- through the seam on
        // the joined axis, and only what exists on the other -- then slid.
        static int colcount[MAP_WIDTH];
        memset(colcount, 0, sizeof(colcount));
        auto row_in = [&](int r) -> int { if (wrapy()) return wrap_y(r); return (r >= 0 && r < MAP_HEIGHT) ? r : -1; };
        for (int dy = -SNOW_BUFFER; dy <= SNOW_BUFFER; dy++) {
            int r = row_in(dy);
            if (r >= 0) for (int x = 0; x < MAP_WIDTH; x++) colcount[x] += s_biome_near[r][x];
        }
        for (int cy = 0; cy < MAP_HEIGHT; cy++) {
            if (cy > 0) {
                int add = row_in(cy + SNOW_BUFFER), drop = row_in(cy - SNOW_BUFFER - 1);
                if (add  >= 0) for (int x = 0; x < MAP_WIDTH; x++) colcount[x] += s_biome_near[add][x];
                if (drop >= 0) for (int x = 0; x < MAP_WIDTH; x++) colcount[x] -= s_biome_near[drop][x];
            }
            // The interior only on the hard axis, exactly as the box scan did.
            if (!wrapy() && (cy < SNOW_BUFFER || cy >= MAP_HEIGHT - SNOW_BUFFER)) continue;
            if (s_gen_cancel) return;
            const int xa = wrapx() ? 0 : SNOW_BUFFER, xb = wrapx() ? MAP_WIDTH : MAP_WIDTH - SNOW_BUFFER;
            for (int x = xa; x < xb; x++) {
                if (map->tiles[cy][x] != TILE_SAND) continue;
                if (colcount[x] > 0) map->tiles[cy][x] = TILE_MEADOW;
            }
        }
    }

    GEN_STAGE(map, "before Post-fixup biome smoothing");
    // --- Post-fixup biome smoothing ---
    // Re-run majority vote after the adjacency fixup to dissolve thin strips of desert
    // or snow that were left orphaned when their neighbors were converted to meadow.
    if (!biome_majority_smooth(map, 10)) return;

    GEN_STAGE(map, "before Minimum biome patch enforcement");
    // --- Minimum biome patch enforcement ---
    if (s_gen_cancel) return;
    // Flood-fill connected components; absorb any component smaller than
    // MIN_BIOME_AREA tiles into its most common neighboring biome.
    {
        const int MIN_BIOME_AREA = 10000; // ~100×100

        auto is_biome_tile = [](int t) {
            return t == TILE_GRASS || t == TILE_SAND || t == TILE_SNOW
                || t == TILE_WASTELAND || t == TILE_MEADOW;
        };

        static const int BIOME_TILES[5] = {
            TILE_GRASS, TILE_SAND, TILE_SNOW, TILE_WASTELAND, TILE_MEADOW
        };
        static const int DX[4] = {1,-1,0,0};
        static const int DY[4] = {0,0,1,-1};

        // label: -1 = unvisited biome, -2 = non-biome, >=0 = component id
        std::vector<int> label(MAP_HEIGHT * MAP_WIDTH);
        std::vector<int> bfs_q(MAP_HEIGHT * MAP_WIDTH);
#define LABEL(y,x) label[(y)*MAP_WIDTH+(x)]

        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++)
                LABEL(y,x) = is_biome_tile(map->tiles[y][x]) ? -1 : -2;

        struct Comp { int tile; int size; };
        std::vector<Comp> comps;

        // Flood fill to label all components
        int next_id = 0;
        for (int y0 = 0; y0 < MAP_HEIGHT; y0++) {
            for (int x0 = 0; x0 < MAP_WIDTH; x0++) {
                if (LABEL(y0,x0) != -1) continue;
                int tile = map->tiles[y0][x0];
                int qhead = 0, qtail = 0;
                LABEL(y0,x0) = next_id;
                bfs_q[qtail++] = y0 * MAP_WIDTH + x0;
                while (qhead < qtail) {
                    int idx = bfs_q[qhead++];
                    int qx = idx % MAP_WIDTH, qy = idx / MAP_WIDTH;
                    for (int d = 0; d < 4; d++) {
                        int nx = qx + DX[d], ny = qy + DY[d];
                        if (!in_world(&nx, &ny)) continue;
                        if (LABEL(ny,nx) != -1) continue;
                        if (map->tiles[ny][nx] != tile) continue;
                        LABEL(ny,nx) = next_id;
                        bfs_q[qtail++] = ny * MAP_WIDTH + nx;
                    }
                }
                comps.push_back({tile, qtail});
                next_id++;
            }
        }

        // Single scan: accumulate neighbor-biome counts for each small component
        std::vector<std::array<int,5>> nbr(next_id);
        for (auto& a : nbr) a.fill(0);

        for (int y = 0; y < MAP_HEIGHT; y++) {
            for (int x = 0; x < MAP_WIDTH; x++) {
                int cid = LABEL(y,x);
                if (cid < 0 || comps[cid].size >= MIN_BIOME_AREA) continue;
                for (int d = 0; d < 4; d++) {
                    int nx = x + DX[d], ny = y + DY[d];
                    if (!in_world(&nx, &ny)) continue;
                    if (LABEL(ny,nx) == cid) continue;
                    int nt = map->tiles[ny][nx];
                    for (int b = 0; b < 5; b++)
                        if (nt == BIOME_TILES[b]) { nbr[cid][b]++; break; }
                }
            }
        }

        // Determine replacement tile for each small component
        std::vector<int> repl(next_id, -1);
        for (int cid = 0; cid < next_id; cid++) {
            if (comps[cid].size >= MIN_BIOME_AREA) continue;
            int best_b = 0;
            for (int b = 1; b < 5; b++)
                if (nbr[cid][b] > nbr[cid][best_b]) best_b = b;
            repl[cid] = (nbr[cid][best_b] > 0) ? BIOME_TILES[best_b] : comps[cid].tile;
        }

        // Apply replacements
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++) {
                int cid = LABEL(y,x);
                if (cid >= 0 && repl[cid] >= 0)
                    map->tiles[y][x] = repl[cid];
            }
#undef LABEL
    }

    GEN_STAGE(map, "before Wasteland rivers into void");
    // --- Wasteland rivers into void ---
    // A river or a pond that runs through the wasteland is the void there (the
    // user, 2026-10-27: "natural rivers formed by world gen in the wasteland
    // should be the purple color"), its liquid, crossed on the raft with the
    // lava charm. Where it runs out of the wasteland it turns back to water,
    // and the two liquids meet along the edge field as any two do. The sea and
    // the ring round the start are never touched.
    //
    // The change goes straight across the river, bank to bank, never down its
    // middle (the user: "it should go from one side to the other"). So a tile
    // does not decide alone. Each votes -- is most of the land within
    // VOID_RIVER_R wasteland -- and the river is cut into slabs lying across
    // its channel: the fronts of a wave run down it from one end (a distance
    // along the river, s), each slab the tiles of one band of s that touch.
    // A slab goes by its tiles' vote, then by the slabs within VOID_SMOOTH_S of
    // it along the river, so it changes once where it crosses the border and
    // does not flicker. A pond goes whole, by its tiles' vote.
    {
        const int VOID_RIVER_R = 10, VOID_SLAB_S = 2, VOID_SMOOTH_S = 40;
        auto votes_void = [&](int x, int y) {
            int land = 0, waste = 0;
            for (int dy = -VOID_RIVER_R; dy <= VOID_RIVER_R; dy += 2)
                for (int dx = -VOID_RIVER_R; dx <= VOID_RIVER_R; dx += 2) {
                    if (dx * dx + dy * dy > VOID_RIVER_R * VOID_RIVER_R) continue;
                    int nx = x + dx, ny = y + dy;
                    if (!in_world(&nx, &ny)) continue;
                    int n = map->tiles[ny][nx];
                    if (n == TILE_RIVER || n == TILE_POND || n == TILE_WATER || n == TILE_HUB || n == TILE_LAVA) continue;
                    land++;
                    waste += n == TILE_WASTELAND;
                }
            return land && waste * 2 >= land;
        };
        // the river's and the ponds' tiles, each its index here, and its vote
        std::vector<int> at((size_t)MAP_WIDTH * MAP_HEIGHT, -1), cells;
        std::vector<char> vote;
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++) {
                int t = map->tiles[y][x];
                if (t != TILE_RIVER && t != TILE_POND) continue;
                at[(size_t)y * MAP_WIDTH + x] = (int)cells.size();
                cells.push_back(y * MAP_WIDTH + x);
                vote.push_back(votes_void(x, y) ? 1 : 0);
            }
        const int N = (int)cells.size();
        static const int D8[8][2] = { {1,0},{-1,0},{0,1},{0,-1},{1,1},{1,-1},{-1,1},{-1,-1} };
        auto each_nb = [&](int i, auto&& f) {          // a cell's 8 neighbours of the same water (river or pond)
            int x = cells[i] % MAP_WIDTH, y = cells[i] / MAP_WIDTH;
            int t = map->tiles[y][x];
            for (int k = 0; k < 8; k++) {
                int nx = x + D8[k][0], ny = y + D8[k][1];
                if (!in_world(&nx, &ny)) continue;
                int j = at[(size_t)ny * MAP_WIDTH + nx];
                if (j >= 0 && map->tiles[ny][nx] == t) f(j, k < 4 ? 1.0f : 1.41421f);
            }
        };
        // components
        std::vector<int> comp(N, -1), members;
        std::vector<char> turn(N, 0);
        std::vector<float> dist(N, 0.0f);
        std::vector<int> slab(N, -1);
        for (int c0 = 0; c0 < N; c0++) {
            if (comp[c0] >= 0) continue;
            members.clear();
            comp[c0] = c0;
            members.push_back(c0);
            for (size_t h = 0; h < members.size(); h++)
                each_nb(members[h], [&](int j, float) { if (comp[j] < 0) { comp[j] = c0; members.push_back(j); } });
            int x0 = cells[c0] % MAP_WIDTH, y0 = cells[c0] / MAP_WIDTH;
            if (map->tiles[y0][x0] == TILE_POND) {            // a pond goes whole
                int v = 0;
                for (int i : members) v += vote[i];
                for (int i : members) turn[i] = v * 2 >= (int)members.size();
                continue;
            }
            // distance along the river: from any tile, then again from the farthest
            auto dijkstra = [&](int src) {
                for (int i : members) dist[i] = 1e30f;
                typedef std::pair<float, int> QE;
                std::priority_queue<QE, std::vector<QE>, std::greater<QE>> q;
                dist[src] = 0.0f;
                q.push({ 0.0f, src });
                int farthest = src;
                while (!q.empty()) {
                    QE e = q.top(); q.pop();
                    if (e.first > dist[e.second]) continue;
                    if (e.first > dist[farthest]) farthest = e.second;
                    each_nb(e.second, [&](int j, float w) {
                        if (dist[e.second] + w < dist[j]) { dist[j] = dist[e.second] + w; q.push({ dist[j], j }); }
                    });
                }
                return farthest;
            };
            dijkstra(dijkstra(c0));
            // slabs: tiles of one band of s that touch
            std::vector<int> slab_of_band;                    // per slab: its band, tiles, void tiles
            std::vector<int> slab_n, slab_v, slab_band;
            for (int i : members) {
                if (slab[i] >= 0) continue;
                int band = (int)(dist[i] / VOID_SLAB_S), id = (int)slab_n.size();
                slab_n.push_back(0); slab_v.push_back(0); slab_band.push_back(band);
                std::vector<int> st{ i };
                slab[i] = id;
                while (!st.empty()) {
                    int k = st.back(); st.pop_back();
                    slab_n[id]++; slab_v[id] += vote[k];
                    each_nb(k, [&](int j, float) {
                        if (slab[j] < 0 && (int)(dist[j] / VOID_SLAB_S) == band) { slab[j] = id; st.push_back(j); }
                    });
                }
            }
            // which slabs touch, and each slab's answer from the slabs within VOID_SMOOTH_S along it
            const int S = (int)slab_n.size();
            std::vector<std::vector<int>> adj(S);
            for (int i : members)
                each_nb(i, [&](int j, float) {
                    int a2 = slab[i], b2 = slab[j];
                    if (a2 != b2 && std::find(adj[a2].begin(), adj[a2].end(), b2) == adj[a2].end()) adj[a2].push_back(b2);
                });
            std::vector<char> answer(S, 0);
            std::vector<int> seen(S, -1);
            const int reach = VOID_SMOOTH_S / VOID_SLAB_S;
            for (int a2 = 0; a2 < S; a2++) {
                long n = 0, v = 0;
                std::vector<int> st{ a2 };
                seen[a2] = a2;
                while (!st.empty()) {
                    int k = st.back(); st.pop_back();
                    n += slab_n[k]; v += slab_v[k];
                    for (int b2 : adj[k])
                        if (seen[b2] != a2 && abs(slab_band[b2] - slab_band[a2]) <= reach) { seen[b2] = a2; st.push_back(b2); }
                }
                answer[a2] = v * 2 >= n;
            }
            for (int i : members) turn[i] = answer[slab[i]];
        }
        std::vector<int> to_void;
        for (int i = 0; i < N; i++)
            if (turn[i]) to_void.push_back(cells[i]);
        for (int i : to_void) map->tiles[i / MAP_WIDTH][i % MAP_WIDTH] = TILE_LAVA;
        // The keepout was the water's: what is void now keeps nothing off its banks.
        if (!to_void.empty()) {
            const int CLIFF_CLEAR = 20;
            memset(water_keepout, 0, sizeof(water_keepout));
            for (int y = 0; y < MAP_HEIGHT; y++)
                for (int x = 0; x < MAP_WIDTH; x++) {
                    int t = map->tiles[y][x];
                    if (t != TILE_RIVER && t != TILE_WATER) continue;
                    for (int by = y - CLIFF_CLEAR; by <= y + CLIFF_CLEAR; by++)
                        for (int bx = x - CLIFF_CLEAR; bx <= x + CLIFF_CLEAR; bx++) {
                            int kx = bx, ky = by;
                            if (in_world(&kx, &ky)) water_keepout[ky][kx] = true;
                        }
                }
        }
    }

    GEN_STAGE(map, "before Cliffs");
    // --- Cliffs ---
    if (s_gen_cancel) return;
    // Biomes are fully settled above; place_cliffs reads the biome under each tile
    // and selects the matching cliff variant (snow/wasteland/plain) directly.
    place_cliffs(map, seed, cx, cy, hw, hw*hw, MAP_WIDTH * MAP_WIDTH);
    build_cliff_near();

    GEN_STAGE(map, "before Trees");
    // --- Trees ---
    if (s_gen_cancel) return;
    // TILE_GRASS = spotty dense forest (coarse cluster noise → dense patches + clearings)
    // TILE_MEADOW = open plains (~5% trees)
    //
    // Taken back out by 171cb26 along with the rock and the ore, and restored
    // here as it was but for the one test below, which it now needs and did not
    // then.
    //
    // A plateau's top looks after itself: it is written as TILE_CLIFF/_2/_3, or
    // its snow and wasteland families, and none of those are among the three
    // tiles this grows on. The face is the part that changed underneath it. When
    // this was written the drop was a tile in its own right, TILE_CLIFF_EDGE_*,
    // so growing on grass alone kept trees off it. The band is not written to the
    // map at all any more — it is drawn over whatever ground it lands on, and
    // that ground is still grass — so the old test puts a tree in the middle of
    // a wall, which is what it did on the south bend of every cliff.
    //
    // tilemap_face_at is the low bits of the face mask: every tile any part of
    // the cliff could close, which is more than the tiles the band draws from.
    // More is what is wanted. The ground under the sweep is shut to the player
    // whether or not rock is drawn on it, so a tree standing there is one nobody
    // can reach.
    {
        for (int y = iy0; y < iy1; y++) {
            for (int x = ix0; x < ix1; x++) {
                int t = map->tiles[y][x];
                if (t != TILE_GRASS && t != TILE_MEADOW && t != TILE_SNOW) continue;
                if (cliff_bars_overlay(x, y)) continue;
                int ddx = x - cx, ddy = y - cy;
                if (ddx*ddx + ddy*ddy <= hw*hw) continue;
                int n = tile_noise(x, y, (int)seed ^ 7);
                if (t == TILE_MEADOW) {
                    if (n > 32400) map->overlay[y][x] = TILE_TREE;
                } else if (t == TILE_SNOW) {
                    // Thin brush: only inside forest clusters, sparser than temperate forest
                    if (cluster_noise(x, y, (int)seed ^ 0xF05) > 20000 && n > 16000)
                        map->overlay[y][x] = TILE_TREE;
                } else {
                    if (n > ((cluster_noise(x, y, (int)seed ^ 0xF04) > 16000) ? 5000 : 32400))
                        map->overlay[y][x] = TILE_TREE;
                }
            }
        }
    }

    GEN_STAGE(map, "before Rocks");
    // --- Rocks (after cliffs for same reason) ---
    {
        unsigned int s = seed ^ 0xDEAD1;
        for (int i = 0; i < 40000; i++) {
            s = s * 1664525u + 1013904223u;
            int x = ix0 + (int)((s >> 16) % (unsigned)(ix1 - ix0));
            s = s * 1664525u + 1013904223u;
            int y = iy0 + (int)((s >> 16) % (unsigned)(iy1 - iy0));
            int ddx = x - cx, ddy = y - cy;
            if (ddx*ddx + ddy*ddy <= hw*hw) continue;
            // Off the face for the same reason the trees are: the ground a band
            // is drawn over is still grass, so without this a boulder sits in
            // the middle of a wall.
            if (cliff_bars_overlay(x, y)) continue;
            if (map->tiles[y][x] == TILE_GRASS && map->overlay[y][x] == 0) map->overlay[y][x] = TILE_ROCK;
        }
    }

    GEN_STAGE(map, "before Rocks at elevation");
    // --- Rocks at elevation (density scales with cliff level) ---
    //
    // Off again. This came back while mountains were thin ridges, where a crest
    // two tiles wide had nothing but the overlay to tell it from the field it
    // ran through. A highland is acres wide again and reads by its band and its
    // outline, so the rock has nothing to add and forty percent coverage of it
    // buries the surface — which is what had it switched off the first time.
#if 0
    {
        for (int y = iy0; y < iy1; y++) {
            for (int x = ix0; x < ix1; x++) {
                int t = map->tiles[y][x];
                int threshold;
                if      (t == TILE_CLIFF   || t == TILE_CLIFF_SNOW_1 || t == TILE_CLIFF_WASTE_1) threshold = 29491; // ~10%
                else if (t == TILE_CLIFF_2 || t == TILE_CLIFF_SNOW_2 || t == TILE_CLIFF_WASTE_2) threshold = 27163; // ~17%
                else if (t == TILE_CLIFF_3 || t == TILE_CLIFF_SNOW_3 || t == TILE_CLIFF_WASTE_3) threshold = 24575; // ~25%
                else if (t == TILE_CLIFF_4 || t == TILE_CLIFF_SNOW_4 || t == TILE_CLIFF_WASTE_4) threshold = 21954; // ~33%
                else if (t == TILE_CLIFF_5 || t == TILE_CLIFF_SNOW_5 || t == TILE_CLIFF_WASTE_5) threshold = 19660; // ~40%
                else continue;
                int ddx = x - cx, ddy = y - cy;
                if (ddx*ddx + ddy*ddy <= hw*hw) continue;
                if (tile_noise(x, y, (int)seed ^ 0xC1FFE) > threshold)
                    map->overlay[y][x] = TILE_ROCK;
            }
        }
    }
#endif

    GEN_STAGE(map, "before Gold ore at high elevation");
    // --- Gold ore at high elevation (cliff 3+) for all biomes ---
    //
    // Back on. This went off with the rock overlay when the cliffs were redrawn,
    // and unlike the rock it had no reason to: ore is two to five percent of the
    // tops it appears on, so it dots a plateau rather than carpeting it, and it
    // is the only source of HARVEST_ORE in the world. Switching it off did not
    // thin out a texture, it deleted a resource.
    {
        for (int y = iy0; y < iy1; y++) {
            for (int x = ix0; x < ix1; x++) {
                int t = map->tiles[y][x];
                int threshold;
                if      (t == TILE_CLIFF_3 || t == TILE_CLIFF_SNOW_3 || t == TILE_CLIFF_WASTE_3) threshold = 32127; // ~2%
                else if (t == TILE_CLIFF_4 || t == TILE_CLIFF_SNOW_4 || t == TILE_CLIFF_WASTE_4) threshold = 31784; // ~3%
                else if (t == TILE_CLIFF_5 || t == TILE_CLIFF_SNOW_5 || t == TILE_CLIFF_WASTE_5) threshold = 31129; // ~5%
                else continue;
                // High ground is not the same as ground with nothing drawn on
                // it. A level's band is drawn over the tops of every level below
                // it, so a tile that is a level-2 plateau by its own id can be
                // under the wall of the level-3 plateau behind it — and an ore
                // put there is embedded in the rock, which is where it appeared
                // on the bend of seed 463.
                if (cliff_bars_overlay(x, y)) continue;
                int ddx = x - cx, ddy = y - cy;
                if (ddx*ddx + ddy*ddy <= hw*hw) continue;
                if (tile_noise(x, y, (int)seed ^ 0x4E1DA9) > threshold)
                    map->overlay[y][x] = TILE_GOLD_ORE;
            }
        }
    }

    GEN_STAGE(map, "before Lava streams and pools inside wasteland");
    // --- Void pools inside wasteland ---
    // TILE_LAVA is drawn as the void now (the user, 2026-10-27: "lava should be
    // pools", shaped as the rest of the overworld's water): no streams, only
    // pools, each one to three radius-2 brushes a short walk apart -- the
    // ponds' brush -- so pools come in a few sizes. About one pool to every
    // VOID_POOL_EVERY tiles of wasteland, none within VOID_POOL_APART tiles of
    // another, so they stand apart as the references' pools do.
    {
        const int VOID_POOL_EVERY = 600, VOID_POOL_APART = 6;
        long waste = 0;
        for (int y = iy0; y < iy1; y++)
            for (int x = ix0; x < ix1; x++)
                if (map->tiles[y][x] == TILE_WASTELAND) waste++;
        const int want = (int)(waste / VOID_POOL_EVERY);
        unsigned int ls = seed ^ 0x1A4A1u;
        int laid = 0;
        for (int i = 0; i < want * 40 && laid < want; i++) {
            ls = ls * 1664525u + 1013904223u;
            int lx = ix0 + (int)((ls >> 16) % (unsigned)(ix1 - ix0));
            ls = ls * 1664525u + 1013904223u;
            int ly = iy0 + (int)((ls >> 16) % (unsigned)(iy1 - iy0));
            if (map->tiles[ly][lx] != TILE_WASTELAND || water_keepout[ly][lx]) continue;
            bool crowded = false;
            for (int dy = -VOID_POOL_APART; dy <= VOID_POOL_APART && !crowded; dy++)
                for (int dx = -VOID_POOL_APART; dx <= VOID_POOL_APART && !crowded; dx++) {
                    int nx = lx + dx, ny = ly + dy;
                    crowded = in_world(&nx, &ny) && map->tiles[ny][nx] == TILE_LAVA;
                }
            if (crowded) continue;
            ls = ls * 1664525u + 1013904223u;
            int n = 1 + (int)((ls >> 16) % 3u);
            float angle = (float)((ls >> 8) & 0xFFFF) / 65536.0f * 6.28318f;
            float px = (float)lx, py = (float)ly;
            for (int k = 0; k < n; k++) {
                int bx = (int)px, by = (int)py;
                if (in_world(&bx, &by))
                    paint_stream_brush(map, bx, by, 2, cx, cy, guard_r, TILE_WASTELAND, TILE_LAVA);
                px += 2.2f * cosf(angle);
                py += 2.2f * sinf(angle);
                ls = ls * 1664525u + 1013904223u;
                angle += ((float)((ls >> 16) % 1000u) / 1000.0f - 0.5f) * 1.4f;
            }
            laid++;
        }
    }

    // The wasteland's dead trees are gone (2026-10-27): its volcano groves
    // stand there instead, laid with the other biomes' props (lay_props,
    // TH_VOLCANO). TILE_DEAD_TREE is still drawn and struck if one is met.

    GEN_STAGE(map, "before Pond streams and pools inside meadows");
    // --- Pond streams and pools inside meadows ---
    {
        unsigned int ps = seed ^ 0xF0D5u;
        for (int i = 0; i < 1200; i++) {
            ps = ps * 1664525u + 1013904223u;
            int lx = ix0 + (int)((ps >> 16) % (unsigned)(ix1 - ix0));
            ps = ps * 1664525u + 1013904223u;
            int ly = iy0 + (int)((ps >> 16) % (unsigned)(iy1 - iy0));
            if (map->tiles[ly][lx] != TILE_MEADOW || water_keepout[ly][lx]) continue;
            ps = ps * 1664525u + 1013904223u;
            float angle = (float)((ps >> 16) & 0xFFFF) / 65536.0f * 6.28318f;
            ps = ps * 1664525u + 1013904223u;
            int len = 15 + (int)((ps >> 16) % 55);
            march_stream(map, lx, ly, cosf(angle), sinf(angle), ps,
                         cx, cy, guard_r, 1, len, 5, TILE_MEADOW, TILE_POND);
        }
        ps = ps ^ 0xA0D5u;
        for (int i = 0; i < 400; i++) {
            ps = ps * 1664525u + 1013904223u;
            int lx = ix0 + (int)((ps >> 16) % (unsigned)(ix1 - ix0));
            ps = ps * 1664525u + 1013904223u;
            int ly = iy0 + (int)((ps >> 16) % (unsigned)(iy1 - iy0));
            if (map->tiles[ly][lx] != TILE_MEADOW || water_keepout[ly][lx]) continue;
            paint_stream_brush(map, lx, ly, 2, cx, cy, guard_r, TILE_MEADOW, TILE_POND);
        }
    }

    GEN_STAGE(map, "before Biome guarantee pass");
    // --- Biome guarantee pass: ensure every biome appears at least once ---
    {
        bool has_sand=false, has_snow=false, has_waste=false, has_lava=false, has_meadow=false;
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++)
                switch (map->tiles[y][x]) {
                    case TILE_SAND:      has_sand   = true; break;
                    case TILE_SNOW:      has_snow   = true; break;
                    case TILE_WASTELAND: has_waste  = true; break;
                    case TILE_LAVA:      has_lava   = true; break;
                    case TILE_MEADOW:    has_meadow = true; break;
                    default: break;
                }

        const float hm = (float)MAP_WIDTH * 0.5f;
        const int   FR = 10;

        auto stamp = [&](int fx, int fy, int tile_id, int r, int replace_id) {
            for (int dy = -r; dy <= r; dy++)
                for (int dx = -r; dx <= r; dx++) {
                    if (dx*dx+dy*dy > r*r) continue;
                    int px = fx+dx, py = fy+dy;
                    if (!in_world(&px,&py)) continue;
                    if (map->tiles[py][px] == replace_id) map->tiles[py][px] = tile_id;
                }
        };
        auto ocean_near = [&](int fx, int fy) -> float {
            float od; switch (ocean_side) {
                case 0: od=(float)fx; break; case 1: od=(float)(MAP_WIDTH-1-fx); break;
                case 2: od=(float)fy; break; default: od=(float)(MAP_HEIGHT-1-fy); break;
            }
            float n = 1.0f - od/hm; return n < 0.0f ? 0.0f : n;
        };
        auto edge_near = [&](int fx, int fy) -> float {
            // The hard edges only; the joined ones are not edges.
            int me = wrapx() ? (fy < MAP_HEIGHT-1-fy ? fy : MAP_HEIGHT-1-fy)
                             : (fx < MAP_WIDTH-1-fx  ? fx : MAP_WIDTH-1-fx);
            float u = (float)me/hm; float n = u < 1.0f ? sqrtf(1.0f-u) : 0.0f; return n>1.0f?1.0f:n;
        };
        auto mtn_proj = [&](int fx, int fy) -> float {
            float p=(((float)fx-s_cliff_ref_x)*s_cliff_dir_x+((float)fy-s_cliff_ref_y)*s_cliff_dir_y)/s_cliff_dir_len;
            return p<0.0f?0.0f:(p>1.0f?1.0f:p);
        };
        auto force = [&](int tile_id, int replace_id, int r, unsigned int fseed, auto cond) -> bool {
            for (int attempt = 0; attempt < 8000; attempt++) {
                fseed = fseed*1664525u+1013904223u;
                int fx = r+(int)((fseed>>16)%(MAP_WIDTH-2*r));
                fseed = fseed*1664525u+1013904223u;
                int fy = r+(int)((fseed>>16)%(MAP_HEIGHT-2*r));
                if (map->tiles[fy][fx] != replace_id) continue;
                int ddx=fx-cx, ddy=fy-cy;
                if (ddx*ddx+ddy*ddy <= hw*hw) continue;
                if (!cond(fx,fy)) continue;
                stamp(fx,fy,tile_id,r,replace_id); return true;
            }
            return false;
        };

        if (!has_sand)
            force(TILE_SAND, TILE_GRASS, FR, seed^0xF04CE5u,
                  [&](int fx,int fy){ return mtn_proj(fx,fy)<0.55f && ocean_near(fx,fy)<0.35f; });
        if (!has_meadow)
            force(TILE_MEADOW, TILE_GRASS, FR, seed^0x4EAD07u,
                  [&](int fx,int fy){ return mtn_proj(fx,fy)<0.55f && ocean_near(fx,fy)<0.35f; });
        if (!has_snow)
            force(TILE_SNOW, TILE_GRASS, FR, seed^0x5E04u,
                  [&](int fx,int fy){ return edge_near(fx,fy)>0.35f && ocean_near(fx,fy)<0.35f; });
        if (!has_waste) {
            bool placed = force(TILE_WASTELAND, TILE_GRASS, FR, seed^0xA5E1Du,
                  [&](int fx,int fy){ return edge_near(fx,fy)>0.35f && ocean_near(fx,fy)<0.35f; });
            if (placed) {
                force(TILE_LAVA, TILE_WASTELAND, FR/3, seed^0xA5E1Du,
                      [&](int,int){ return true; });
                has_lava = true;
            }
        }
        if (!has_lava) {
            unsigned int fs = seed^0xB005u;
            for (int attempt = 0; attempt < 15000; attempt++) {
                fs = fs*1664525u+1013904223u; int fx=(int)((fs>>16)%MAP_WIDTH);
                fs = fs*1664525u+1013904223u; int fy=(int)((fs>>16)%MAP_HEIGHT);
                if (map->tiles[fy][fx] != TILE_WASTELAND) continue;
                stamp(fx,fy,TILE_LAVA,4,TILE_WASTELAND); break;
            }
        }
    }

    // Covers all cliff tile families: basic, edge, snow, wasteland, side, corners.
    auto is_cliff = [](int bt) -> bool {
        return (bt >= TILE_CLIFF        && bt <= TILE_CLIFF_5)           // 4-11
            || (bt >= TILE_CLIFF_EDGE_1 && bt <= TILE_CLIFF_EDGE_5)     // 12-16
            || (bt >= TILE_CLIFF_SNOW_1 && bt <= TILE_CLIFF_CORNER_NE_5); // 24-58
    };
    // Slope-only subset: edge faces, side faces, and corner transitions.
    // These are the "side of a mountain" tiles — not flat ground.
    auto is_cliff_slope = [](int bt) -> bool {
        return (bt >= TILE_CLIFF_EDGE_1   && bt <= TILE_CLIFF_EDGE_5)     // 12-16: south drop
            || (bt >= TILE_CLIFF_SIDE_1   && bt <= TILE_CLIFF_CORNER_NE_5) // 34-58: west sides/corners
            || (bt >= TILE_CLIFF_SIDE_E_1 && bt <= TILE_CLIFF_BACK_3);     // 74-81: east sides, back faces
    };

    GEN_STAGE(map, "before Towns 1-3");
    // --- Towns 1-3 ---
    if (s_gen_cancel) return;
    // Town 0 is already stamped in phase1 (player starts there).
    // Town 1: placed on the coastline, standing out over the water, position
    //         varies by seed.
    // Town 2: random walkable location, far from towns 0 and 1.
    {
        auto footprint_ok = [&](int tx, int ty) -> bool {
            for (int dy = 0; dy < TOWN_H; dy++)
                for (int dx = 0; dx < TOWN_W; dx++) {
                    int bt = map->tiles[ty+dy][tx+dx];
                    if (bt == TILE_WATER || bt == TILE_RIVER) return false;
                    if (is_cliff(bt)) return false;
                }
            return true;
        };

        // How far the coastal town stands out past the waterline. Its
        // footprint is neither reshaped nor resized: the whole 156x156 simply
        // sits this much further out to sea than dry land begins.
        const int COAST_REACH = 30;

        // Which way the open sea lies. The ocean is a single band down one side
        // of the map — see the Ocean pass, which floods one edge and only one
        // — so this is one direction for the whole world, not something each
        // candidate has to work out from the water beside it.
        const int sea_dx = (ocean_side == 0) ? -1 : (ocean_side == 1) ? 1 : 0;
        const int sea_dy = (ocean_side == 2) ? -1 : (ocean_side == 3) ? 1 : 0;

        // Which side of the shifted footprint is the strip that hangs out to sea.
        // Everything else is the town proper.
        auto in_sea_strip = [&](int dx, int dy) -> bool {
            if (sea_dx < 0) return dx <  COAST_REACH;
            if (sea_dx > 0) return dx >= TOWN_W - COAST_REACH;
            if (sea_dy < 0) return dy <  COAST_REACH;
            return dy >= TOWN_H - COAST_REACH;
        };

        // What this window would cost to build on: every tile the town would
        // overwrite that is not ordinary ground. Sea is ordinary out in the
        // strip -- reaching over it is the whole point -- and a defect
        // anywhere else, along with river and cliff on either side.
        //
        // Counted rather than merely detected, because when no window is clean
        // the town still has to go somewhere, and the least bad coast is a
        // better answer than open country inland. `cap` stops the count once
        // the answer is past caring: the first pass only asks whether a window
        // is spotless, and pays for one tile rather than twenty-four thousand
        // to hear that it is not. One description of a bad tile either way --
        // this used to be a pair of boolean lambdas beside this counter, which
        // is two places to change the day sand or lava stops being ground.
        auto coastal_cost = [&](int tx, int ty, int cap) -> int {
            int bad = 0;
            for (int dy = 0; dy < TOWN_H; dy++)
                for (int dx = 0; dx < TOWN_W; dx++) {
                    int bt = map->tiles[ty+dy][tx+dx];
                    if (bt == TILE_WATER)      { if (!in_sea_strip(dx, dy)) bad++; }
                    else if (bt == TILE_RIVER) bad++;
                    else if (is_cliff(bt))     bad++;
                    if (bad > cap) return bad;
                }
            return bad;
        };

        // Last resort for either town: the first place on the map that will
        // take one at all.
        //
        // A town is 156x156 and footprint_ok wants every one of those 24336
        // tiles free of water, river and cliff, on a map where highland alone is
        // eight percent and scattered through everything. That is a demanding
        // ask, and both searches below used to answer "nowhere" by writing
        // {-1,-1} and moving on — a town silently absent from the world with
        // nothing saying so. There are meant to be three, always, so the search
        // widens instead of giving up.
        //
        // Coarse step because this only runs when the proper search has already
        // failed: it is the difference between a town in a slightly odd place
        // and no town.
        auto scan_any_footprint = [&](int& out_x, int& out_y, int min_dist, int upto) -> bool {
            for (int ty = margin_y(TOWN_H); ty + TOWN_H <= MAP_HEIGHT - margin_y(TOWN_H); ty += 8)
                for (int tx = margin_x(TOWN_W); tx + TOWN_W <= MAP_WIDTH - margin_x(TOWN_W); tx += 8) {
                    int ddx = tx - cx, ddy = ty - cy;
                    if (ddx*ddx + ddy*ddy <= (hw+TOWN_H)*(hw+TOWN_H)) continue;
                    bool far_enough = true;
                    for (int i = 0; i < upto && far_enough; i++) {
                        if (map->towns[i].x < 0) continue;
                        int ex = wrap_dx(map->towns[i].x - tx), ey = wrap_dy(map->towns[i].y - ty);
                        if (ex*ex + ey*ey < min_dist*min_dist) far_enough = false;
                    }
                    if (!far_enough) continue;
                    if (!footprint_ok(tx, ty)) continue;
                    out_x = tx; out_y = ty;
                    return true;
                }
            return false;
        };

        // -- Town 1: on the coast, reaching out over it --
        //
        // The coast is read rather than searched for: coast[] is the Ocean
        // pass's own waterline, one entry per line across it, the last tile
        // in from the map edge that it flooded. So what it measures is the
        // ocean by construction — never a pond, never a river, and never the
        // ring of water town 0 stamps around the starting island, whose far
        // shore is otherwise indistinguishable from a coast.
        //
        // It used to be walked off the tile grid, in from the map edge for as
        // long as the tiles were sea. Rivers painted over the sea, a river
        // tile out there read as the shore, and the town was stamped in open
        // water. Nothing a later pass does to the tiles can move this.
        //
        // A town then falls out of a window of lines and one number: the
        // deepest the sea comes inland anywhere in that window. Put the town's
        // seaward edge COAST_REACH tiles out from there and it stands exactly
        // COAST_REACH tiles over the water at that line, and a little less
        // along the rest of its edge as the coastline wanders back out.
        //
        // This replaced a search for tiles on the waterline that hung a
        // footprint corner on each one. A corner is where it put the tile it
        // had found, so it quietly required the deepest point of the coast to
        // fall on the very first or very last line of the town — true on some
        // seeds, false on plenty of others, and the ones where it was false got
        // a town reaching a few tiles short or no coastal town at all. Asking
        // the coast its shape answers that for every window at once.
        {
            const int* coast = (sea_dx != 0) ? coast_h : coast_v;
            const int lines  = (sea_dx != 0) ? MAP_HEIGHT : MAP_WIDTH;
            // The sea as the Ocean pass laid it, for asking where a wharf would lie.
            auto coast_sea = [&](int x, int y) -> bool {
                if (!in_bounds(x, y)) return false;
                if (sea_dx < 0) return x <= coast[y];
                if (sea_dx > 0) return x >= MAP_WIDTH  - 1 - coast[y];
                if (sea_dy < 0) return y <= coast[x];
                return y >= MAP_HEIGHT - 1 - coast[x];
            };

            std::vector<std::pair<int,int>> shore;      // windows with nothing wrong with them
            std::vector<std::pair<int,int>> any_coast;  // every window actually on the coast
            shore.reserve(lines);
            any_coast.reserve(lines);
            ShoreTally tally = {};
            tally.relaxed_cost = -1;   // set only if the relaxed path is taken
            const int span = (sea_dx != 0) ? TOWN_H : TOWN_W;
            for (int i0 = 0; i0 + span <= lines; i0++) {
                tally.windows++;
                // The sea's depth on a line is coast + 1: the Ocean pass floods
                // from the edge up to and including that tile.
                int deepest = 0, shallowest = INT_MAX;
                for (int k = 0; k < span; k++) {
                    int n = coast[i0+k] + 1;
                    if (n > deepest)    deepest    = n;
                    if (n < shallowest) shallowest = n;
                }
                // The town's edge is COAST_REACH out from the deepest line. A
                // coast that swings that far inside one window leaves part of
                // the edge on dry land: no coast here the whole edge stands over.
                if (deepest - shallowest >= COAST_REACH) { tally.no_coast++; continue; }

                int tx, ty;
                if      (sea_dx < 0) { tx = deepest - COAST_REACH;                        ty = i0; }
                else if (sea_dx > 0) { tx = MAP_WIDTH  - deepest + COAST_REACH - TOWN_W;  ty = i0; }
                else if (sea_dy < 0) { ty = deepest - COAST_REACH;                        tx = i0; }
                else                 { ty = MAP_HEIGHT - deepest + COAST_REACH - TOWN_H;  tx = i0; }

                // A town-width margin is kept off every map edge except the one
                // the sea is on. On that side the town is meant to end up at
                // the water, and the ocean band is usually far narrower than a
                // town is wide, so demanding the margin there demanded the sea
                // flood TOWN_W + COAST_REACH tiles inland before a coastal
                // town could exist at all -- an inland town's rule, applied to
                // the one town whose whole business is the edge of the map.
                // Requiring only that the footprint stay on the map leaves
                // exactly the condition that matters: deepest >= COAST_REACH,
                // or the strip would hang off the wet edge.
                // Along the joined axis -- which is the coast's own axis --
                // the only edge is the seam, and the town need only not
                // straddle it.
                const int lo_x = (sea_dx < 0) ? 0 : margin_x(TOWN_W);
                const int lo_y = (sea_dy < 0) ? 0 : margin_y(TOWN_H);
                const int hi_x = (sea_dx > 0) ? MAP_WIDTH  : MAP_WIDTH  - margin_x(TOWN_W);
                const int hi_y = (sea_dy > 0) ? MAP_HEIGHT : MAP_HEIGHT - margin_y(TOWN_H);
                if (tx < lo_x || ty < lo_y ||
                    tx + TOWN_W > hi_x || ty + TOWN_H > hi_y) { tally.bounds++; continue; }
                int ddx = tx - cx, ddy = ty - cy;
                if (ddx*ddx + ddy*ddy <= (hw+TOWN_H)*(hw+TOWN_H)) { tally.near_town0++; continue; }
                // The boardwalk heads straight out from the town, so where it
                // comes to lie is settled here and nowhere else. A headland
                // beside the landing puts a shed's bay on dry ground.
                if (town_wharf_dry(ocean_side, tx, ty, coast_sea) > TOWN1_WHARF_DRY_MAX) { tally.headland++; continue; }
                any_coast.push_back({tx, ty});
                if (coastal_cost(tx, ty, 0) > 0) { tally.unclean++; continue; }
                shore.push_back({tx, ty});
            }
            tally.kept    = (int)shore.size();
            tally.coastal = (int)any_coast.size();

            // Nothing clean, but there is a coast. Take the least bad window
            // rather than the fallback: a coastal town that is not on the coast
            // is in the wrong place, and a town that levelled some cliff to get
            // there is merely on awkward ground. The full count is only paid on
            // the seeds that need it -- where a clean window exists the cheap
            // early-outs above have already found it.
            if (shore.empty() && !any_coast.empty()) {
                // Kept rather than recomputed: this is the one path that pays
                // the full count, and asking twice would pay it twice.
                std::vector<int> cost(any_coast.size());
                int best = -1;
                for (size_t i = 0; i < any_coast.size(); i++) {
                    cost[i] = coastal_cost(any_coast[i].first, any_coast[i].second, INT_MAX);
                    if (best < 0 || cost[i] < best) best = cost[i];
                }
                for (size_t i = 0; i < any_coast.size(); i++)
                    if (cost[i] == best) shore.push_back(any_coast[i]);
                // Every window in `shore` cost `best`, so any of them says it.
                tally.relaxed_cost = best;
            }
            GEN_SHORE(tally);

            if (!shore.empty()) {
                unsigned int ts = seed ^ 0xC0A57001u;
                ts = ts * 1664525u + 1013904223u;
                int idx = (int)((ts >> 16) % (unsigned)shore.size());
                stamp_town_blueprint(map, 1, shore[idx].first, shore[idx].second);
            } else {
                // Reached only by a world with no coast a town can stand on at
                // all -- one that swings COAST_REACH or more inside every
                // window along it, which the Ocean pass's smoothing does not
                // draw. Any coast at all is handled above, however rough, so this
                // is no longer the answer to "the coast was untidy". Better
                // inland than missing.
                int fx, fy;
                if (scan_any_footprint(fx, fy, 0, 1)) stamp_town_blueprint(map, 1, fx, fy);
                else                                  map->towns[1] = { -1, -1, 1 };
            }
        }

        // -- Town 2, Xuelin: on the edge of the snow --
        // A walled town on the snowfield's rim (the user, 2026-10-28): its
        // walls (XUELIN_WALL_, from tools/town2_layout.py) stand wholly on
        // snow, and the rest of the footprint reaches past the
        // snow's edge onto the open land beside it (grass, meadow or sand: a
        // river through the snow is no edge). Both are counted on a 4-tile
        // grid first, which is cheap enough to score every window on the map;
        // the windows that score are then tried in a seeded order against
        // core_ok, which is exact and dear. Failing that, the old random roll
        // below, so the town is never lost for want of snow.
        {
            const int MIN_TOWN_DIST = 600;
            bool placed = false;
            {
                const int G = 4, GW = MAP_WIDTH / G, GH = MAP_HEIGHT / G;
                const int FW = TOWN_W / G;                              // 39 grid cells a side
                // the walls' extent, in whole grid cells
                const int WX = (XUELIN_WALL_X0 + G - 1) / G, WY = (XUELIN_WALL_Y0 + G - 1) / G;
                const int WW = XUELIN_WALL_X1 / G - WX, WH = XUELIN_WALL_Y1 / G - WY;
                // prefix sums over the grid: snow tiles, and open land that is not snow
                std::vector<int> snow_sum((size_t)(GW + 1) * (GH + 1), 0), land_sum(snow_sum.size(), 0);
                for (int gy = 0; gy < GH; gy++)
                    for (int gx = 0; gx < GW; gx++) {
                        int ns = 0, nl = 0;
                        for (int y = gy * G; y < gy * G + G; y++)
                            for (int x = gx * G; x < gx * G + G; x++) {
                                int t = map->tiles[y][x];
                                ns += t == TILE_SNOW;
                                nl += t == TILE_GRASS || t == TILE_MEADOW || t == TILE_SAND;
                            }
                        const size_t i = (size_t)(gy + 1) * (GW + 1) + gx + 1;
                        snow_sum[i] = ns + snow_sum[i - 1] + snow_sum[i - (GW + 1)] - snow_sum[i - (GW + 1) - 1];
                        land_sum[i] = nl + land_sum[i - 1] + land_sum[i - (GW + 1)] - land_sum[i - (GW + 1) - 1];
                    }
                auto box = [&](const std::vector<int>& sum, int gx, int gy, int w, int h) {
                    return sum[(size_t)(gy + h) * (GW + 1) + gx + w] - sum[(size_t)gy * (GW + 1) + gx + w]
                         - sum[(size_t)(gy + h) * (GW + 1) + gx] + sum[(size_t)gy * (GW + 1) + gx];
                };
                // Only the walls and what is round them need clean ground: the
                // snow lies on the mountain half, where hardly a 156-tile
                // window is free of cliff and river, and the country outside
                // the wall is left as it lies (stamp_town_blueprint: town 2's
                // 0 cells keep their terrain). A hill in there is no bar -- it
                // is an island, taken away whole when the town is stamped, as
                // the other towns' drawn cells take theirs -- so long as there
                // is not so much of it that the town would level a range.
                // Highland that is no island (and water, and river) is.
                const int XUELIN_LEVEL_MAX = 1400;   // hill tiles the stamp may take away
                auto core_ok = [&](int tx, int ty) -> bool {
                    int hill = 0;
                    for (int dy = XUELIN_BOX_Y0; dy < XUELIN_BOX_Y1; dy++)
                        for (int dx = XUELIN_BOX_X0; dx < XUELIN_BOX_X1; dx++) {
                            int bt = map->tiles[ty+dy][tx+dx];
                            if (bt == TILE_WATER || bt == TILE_RIVER) return false;
                            if (s_island_id[ty+dy][tx+dx]) { if (++hill > XUELIN_LEVEL_MAX) return false; }
                            else if (is_cliff(bt)) return false;
                        }
                    return true;
                };
                // Strict first, then a looser edge, before giving up on snow.
                const float core_min[] = { 0.97f, 0.90f }, snow_lo[] = { 0.50f, 0.40f }, land_lo[] = { 0.12f, 0.04f };
                const float area = float(FW * FW * G * G);
                for (int pass = 0; pass < 2 && !placed; pass++) {
                    std::vector<std::pair<int,int>> cand;
                    for (int gy = margin_y(TOWN_H) / G; (gy + FW) * G <= MAP_HEIGHT - margin_y(TOWN_H); gy++)
                        for (int gx = margin_x(TOWN_W) / G; (gx + FW) * G <= MAP_WIDTH - margin_x(TOWN_W); gx++) {
                            if (box(snow_sum, gx + WX, gy + WY, WW, WH) < core_min[pass] * WW * WH * G * G) continue;
                            if (box(snow_sum, gx, gy, FW, FW) < snow_lo[pass] * area) continue;
                            if (box(land_sum, gx, gy, FW, FW) < land_lo[pass] * area) continue;
                            cand.push_back({ gx * G, gy * G });
                        }
                    unsigned int ts = seed ^ 0x5E0E7002u;
                    for (size_t i = cand.size(); i > 1; i--) {                  // seeded Fisher-Yates
                        ts = ts * 1664525u + 1013904223u;
                        std::swap(cand[i - 1], cand[(ts >> 8) % i]);
                    }
                    for (auto [tx, ty] : cand) {
                        int ddx = tx - cx, ddy = ty - cy;
                        if (ddx*ddx + ddy*ddy <= (hw+TOWN_H)*(hw+TOWN_H)) continue;
                        bool far_enough = true;
                        for (int i = 0; i < 2 && far_enough; i++) {
                            if (map->towns[i].x < 0) continue;
                            int ex = wrap_dx(map->towns[i].x - tx), ey = wrap_dy(map->towns[i].y - ty);
                            if (ex*ex + ey*ey < MIN_TOWN_DIST*MIN_TOWN_DIST) far_enough = false;
                        }
                        if (!far_enough) continue;
                        if (!core_ok(tx, ty)) continue;
                        stamp_town_blueprint(map, 2, tx, ty);
                        placed = true;
                        break;
                    }
                }
            }
            unsigned int ts = seed ^ 0xF4EE7002u;
            for (int attempt = 0; attempt < 50000 && !placed; attempt++) {
                ts = ts * 1664525u + 1013904223u;
                int tx = roll_span(ts >> 16, MAP_WIDTH,  TOWN_W, margin_x(TOWN_W));
                ts = ts * 1664525u + 1013904223u;
                int ty = roll_span(ts >> 16, MAP_HEIGHT, TOWN_H, margin_y(TOWN_H));
                int ddx = tx - cx, ddy = ty - cy;
                if (ddx*ddx + ddy*ddy <= (hw+TOWN_H)*(hw+TOWN_H)) continue;
                if (!footprint_ok(tx, ty)) continue;
                bool far_enough = true;
                for (int i = 0; i < 2 && far_enough; i++) {
                    if (map->towns[i].x < 0) continue;
                    int ddx2 = wrap_dx(map->towns[i].x - tx);
                    int ddy2 = wrap_dy(map->towns[i].y - ty);
                    if (ddx2*ddx2 + ddy2*ddy2 < MIN_TOWN_DIST*MIN_TOWN_DIST)
                        far_enough = false;
                }
                if (!far_enough) continue;
                stamp_town_blueprint(map, 2, tx, ty);
                placed = true;
            }
            // Six hundred tiles of separation is a preference, not a
            // requirement. Loosen it a step at a time rather than lose the town,
            // and fall back to anywhere at all if even that finds nothing.
            if (!placed) {
                int fx, fy;
                const int relax[] = { 400, 250, 120, 0 };
                for (int r = 0; r < 4 && !placed; r++)
                    if (scan_any_footprint(fx, fy, relax[r], 2)) {
                        stamp_town_blueprint(map, 2, fx, fy);
                        placed = true;
                    }
            }
            if (!placed) map->towns[2] = { -1, -1, 2 };
        }
    }

    GEN_STAGE(map, "before Villages");
    // --- Villages ---
    // Twelve small settlements, each laid afresh from its ground's building
    // set (stamp_village). Nothing else is laid inside a footprint after
    // this: the roads, the entrances, the landmarks, the castles and the
    // props all ask village_at.
    //
    // Where they stand is a preference with a floor, not luck and not a
    // quota. The rolls used to be uniform over the inland map with no biome
    // test, so a world's villages went wherever the dice fell and nothing
    // promised a snowfield or a desert one. Now every ground gets one first,
    // and each of the rest has its ground DRAWN from the table's weights --
    // the open flats most often, forest, desert and snow alike, the
    // wasteland least -- and is then given a site on that ground. Drawing
    // the ground first, rather than rolling a site and keeping it by its
    // ground, is what makes every split reachable: rolled sites fall two
    // thirds on the flats whatever the weights say, and a world with three
    // villages in the desert could never come up. Now it can, and the counts
    // differ from world to world; only the floor is fixed. The biome is what
    // biome_of() reads at the footprint's centre, before the stamp covers it.
    {
        struct VillageGround { int biome; int weight; };   // weight: share of the draws
        static const VillageGround GROUND[] = {
            { TILE_GRASS,    16 },   // open flat ground, meadow included
            { TILE_TREE,      4 },   // forest
            { TILE_SAND,      4 },
            { TILE_SNOW,      4 },
            { TILE_WASTELAND, 1 },
        };
        const int NG = (int)(sizeof(GROUND) / sizeof(GROUND[0]));
        const int TARGET_VILLAGES   = 12;
        const int MIN_VILLAGE_DIST  = 150; // village-to-village (TL corner distance)
        const int MIN_TOWN_VIL_DIST = 300; // village-to-town
        const int MARGIN = 450; // ocean band is up to ~420 tiles wide; keep villages inland
        static_assert(sizeof(map->villages) / sizeof(map->villages[0]) >= 12,
                      "the village array is smaller than TARGET_VILLAGES");

        // Ground a village can stand on: no water, no lava, no pond, no cliff
        // of any kind -- the tops by their ids, the faces by the mask, since a
        // face is drawn over ordinary ground and the id under it says nothing.
        auto village_footprint_ok = [&](int tx, int ty) -> bool {
            for (int dy = 0; dy < VILLAGE_H; dy++)
                for (int dx = 0; dx < VILLAGE_W; dx++) {
                    int bt = map->tiles[ty+dy][tx+dx];
                    if (bt == TILE_WATER || bt == TILE_RIVER ||
                        bt == TILE_LAVA  || bt == TILE_POND) return false;
                    if (is_cliff(bt)) return false;
                    if (tilemap_face_at(tx+dx, ty+dy)) return false;
                }
            return true;
        };
        // Every test but the ground's, with the clearances as given so the
        // floor below can relax them.
        auto site_ok = [&](int tx, int ty, int vil_dist, int town_dist) -> bool {
            if (tx < margin_x(1) || ty < margin_y(1) ||
                tx + VILLAGE_W > MAP_WIDTH  - margin_x(2) ||
                ty + VILLAGE_H > MAP_HEIGHT - margin_y(2))
                return false;
            int ddx = tx - cx, ddy = ty - cy;
            if (ddx*ddx + ddy*ddy <= (hw+VILLAGE_H)*(hw+VILLAGE_H)) return false;  // the hub
            if (!village_footprint_ok(tx, ty)) return false;
            for (int i = 0; i < 3; i++) {
                if (map->towns[i].x < 0) continue;
                int dx2 = wrap_dx(map->towns[i].x - tx), dy2 = wrap_dy(map->towns[i].y - ty);
                if (dx2*dx2 + dy2*dy2 < town_dist*town_dist) return false;
            }
            for (int i = 0; i < map->num_villages; i++) {
                int dx2 = wrap_dx(map->villages[i].x - tx), dy2 = wrap_dy(map->villages[i].y - ty);
                if (dx2*dx2 + dy2*dy2 < vil_dist*vil_dist) return false;
            }
            return true;
        };
        auto site_biome = [&](int tx, int ty) {
            return biome_of(map, tx + VILLAGE_W / 2, ty + VILLAGE_H / 2);
        };

        map->num_villages = 0;
        unsigned int vs = seed ^ 0xA71B4C03u;
        // The inland margin is about the ocean, so it is kept only off the
        // hard borders; along the joined axis a village may stand anywhere
        // it fits, the seam included.
        auto roll_site = [&](int margin, int& tx, int& ty) {
            vs = vs * 1664525u + 1013904223u;
            tx = roll_span(vs >> 16, MAP_WIDTH,  VILLAGE_W, margin_x(margin));
            vs = vs * 1664525u + 1013904223u;
            ty = roll_span(vs >> 16, MAP_HEIGHT, VILLAGE_H, margin_y(margin));
        };
        auto place = [&](int tx, int ty, int biome) { stamp_village(map, tx, ty, biome, seed); };
        // The caps (VILLAGE_CAP): a site whose pool is full is no site. Its pool
        // is read from the ground at its middle as stamp_village reads its set.
        auto pool_count = [&](int pool) {
            int n = 0;
            for (int i = 0; i < map->num_villages; i++) n += village_pool(&map->villages[i]) == pool;
            return n;
        };
        auto pool_full = [&](int pool) { return pool_count(pool) >= VILLAGE_CAP[pool]; };
        auto site_full = [&](int tx, int ty, int biome) {
            int G = map->tiles[ty + VILLAGE_H / 2][tx + VILLAGE_W / 2];
            int set = G == TILE_MEADOW ? VS_MEADOW : G == TILE_SAND ? VS_SAND : G == TILE_SNOW ? VS_SNOW
                    : G == TILE_WASTELAND ? VS_WASTE : VS_GRASS;
            return pool_full(pool_of(set, biome));
        };
        // whether a ground has a pool left to fill: the flats' plains or meadow
        auto ground_full = [&](int g) {
            int b = GROUND[g].biome;
            if (b == TILE_GRASS) return pool_full(VP_PLAINS) && pool_full(VP_MEADOW);
            if (b == TILE_TREE)  return pool_full(VP_FOREST) && pool_full(VP_MEADOW);
            return pool_full(b == TILE_SAND ? VP_SAND : b == TILE_SNOW ? VP_SNOW : VP_WASTE);
        };

        // A village on a given ground. Rolled first, so it lands somewhere as
        // random as the rest; if twenty thousand rolls never hit a footprint
        // that fits on that ground -- the wasteland is one blob, a tenth of
        // the map and half of it outside the inland margin -- walk
        // the whole map in shuffled 150-tile cells for the first site that
        // fits, and if none fits at the usual clearances, again at half and
        // at a quarter: the earlier biome guarantee only promises a patch,
        // not a wide one. Returns whether it found anywhere at all.
        auto place_on = [&](int g) -> bool {
            int want = GROUND[g].biome;
            for (int attempt = 0; attempt < 20000; attempt++) {
                int tx, ty; roll_site(MARGIN, tx, ty);
                if (site_biome(tx, ty) != want || site_full(tx, ty, want)) continue;
                if (!site_ok(tx, ty, MIN_VILLAGE_DIST, MIN_TOWN_VIL_DIST)) continue;
                place(tx, ty, want);
                return true;
            }
            const int CELL = 150, EDGE = 32;
            const int GW = (MAP_WIDTH - 2*EDGE) / CELL, GH = (MAP_HEIGHT - 2*EDGE) / CELL;
            std::vector<int> cells(GW * GH);
            for (int i = 0; i < GW * GH; i++) cells[i] = i;
            for (int i = GW * GH - 1; i > 0; i--) {
                vs = vs * 1664525u + 1013904223u;
                int j = (int)((vs >> 16) % (unsigned)(i + 1));
                std::swap(cells[i], cells[j]);
            }
            for (int relax = 0; relax < 3; relax++) {
                int vd = MIN_VILLAGE_DIST >> relax, td = MIN_TOWN_VIL_DIST >> relax;
                for (int ci : cells) {
                    int x0 = EDGE + (ci % GW) * CELL, y0 = EDGE + (ci / GW) * CELL;
                    for (int ty = y0; ty < y0 + CELL; ty += 3)
                        for (int tx = x0; tx < x0 + CELL; tx += 3) {
                            if (site_biome(tx, ty) != want || site_full(tx, ty, want)) continue;
                            if (!site_ok(tx, ty, vd, td)) continue;
                            place(tx, ty, want);
                            return true;
                        }
                }
            }
            return false;
        };

        // The floor: one on each ground, before anything is drawn.
        for (int g = 0; g < NG; g++) place_on(g);

        // The rest: draw the ground by weight, then find it a site. A ground
        // whose pools are full (VILLAGE_CAP), or with nowhere left to stand,
        // is out of the draw, and the rest share it, rather than leave the
        // world a village short; with every ground out the world has fewer.
        bool out[NG] = {};
        while (map->num_villages < TARGET_VILLAGES) {
            int total_w = 0;
            for (int g = 0; g < NG; g++) { out[g] = out[g] || ground_full(g); if (!out[g]) total_w += GROUND[g].weight; }
            if (!total_w) break;
            vs = vs * 1664525u + 1013904223u;
            int roll = (int)((vs >> 16) % (unsigned)total_w), g = -1;
            for (int i = 0; i < NG && g < 0; i++) if (!out[i] && (roll -= GROUND[i].weight) < 0) g = i;
            if (!place_on(g)) out[g] = true;
        }
    }

    GEN_STAGE(map, "before Castles");
    // --- Castles ---
    // castle[3] (dungeon) is left at {-1,-1,3} — placed externally via dungeon diving.
    {
        // -- Castle 0: ocean — all-water footprint inside the ocean band --
        {
            const int BAND = 520; // ocean is ~300-420 tiles wide; 520 gives safe margin
            bool placed = false;
            unsigned int cs = seed ^ 0xCA5710E1u;
            for (int attempt = 0; attempt < 200000 && !placed; attempt++) {
                cs = cs * 1664525u + 1013904223u; int r1 = (int)((cs >> 16) % (unsigned)MAP_WIDTH);
                cs = cs * 1664525u + 1013904223u; int r2 = (int)((cs >> 16) % (unsigned)MAP_HEIGHT);
                int tx, ty;
                if      (ocean_side == 0) { tx = r1 % (BAND - CASTLE_W);                              ty = r2 % (MAP_HEIGHT - CASTLE_H); }
                else if (ocean_side == 1) { tx = MAP_WIDTH  - BAND + r1 % (BAND - CASTLE_W);          ty = r2 % (MAP_HEIGHT - CASTLE_H); }
                else if (ocean_side == 2) { tx = r1 % (MAP_WIDTH - CASTLE_W);                         ty = r2 % (BAND - CASTLE_H); }
                else                      { tx = r1 % (MAP_WIDTH - CASTLE_W); ty = MAP_HEIGHT - BAND + r2 % (BAND - CASTLE_H); }
                if (tx < 0 || ty < 0 || tx + CASTLE_W > MAP_WIDTH || ty + CASTLE_H > MAP_HEIGHT) continue;
                bool all_water = true;
                for (int dy = 0; dy < CASTLE_H && all_water; dy++)
                    for (int dx = 0; dx < CASTLE_W && all_water; dx++)
                        if (map->tiles[ty+dy][tx+dx] != TILE_WATER) all_water = false;
                if (!all_water) continue;
                stamp_castle_blueprint(map, 0, tx, ty);
                placed = true;
            }
        }

        // -- Castle 1: mountain — nearest top-level footprint to cliff peak --
        // Collects all top-level plateau tiles, sorts by distance from
        // cliff_peak, then walks the sorted list — O(N log N) on just those
        // tiles rather than O((W+H)^2) ring expansion over the whole map.
        //
        // The top level is CLIFF_LEVELS, which is three. This asked for
        // elevation five, and elevation five is not a thing the world has: the
        // single site that writes a cliff body clamps its level to CLIFF_LEVELS,
        // so ids 4 and 5 of each family are never written and the list this
        // sorted was empty on every seed. The castle has therefore never once
        // placed, and map->castles[1] has always kept the {-1,-1} that phase1
        // leaves in it. Asking for the highest ground that exists is what makes
        // the feature do what its comment in include/castles.h says.
        {
            // cliff_peak is in tiles already. This divided it by TILE_SIZE
            // again, which put the target near the map's origin corner and
            // sent the castle to whatever high ground lay nearest THAT.
            float px = map->cliff_peak_x;
            float py = map->cliff_peak_y;

            // Open plateau surface, at one level. The tile id alone is not
            // enough: a level's band is drawn over the tops of the levels below
            // it, and the id of a tile says nothing about what lands on top of
            // it, so a footprint chosen on ids alone can sit half inside the
            // wall of the level above. tilemap_face_at is the low bits of the
            // face mask — every tile any part of a cliff could close.
            auto is_open_top = [&](int x, int y, int lvl) {
                return cliff_level_of(map->tiles[y][x]) == lvl && !tilemap_face_at(x, y);
            };

            // Walk down from the top of the world until a level can hold it.
            //
            // The top of the world alone is not enough ground. Level 3 exists on
            // every seed but it is small and ragged — measured across ten seeds,
            // between 900 and 6500 open tiles, and its largest square block of
            // open surface runs 10 to 14 tiles. A castle is 16x16, so it simply
            // does not fit, and asking only level 3 placed the castle on four
            // seeds in ten. Level 2 offers an 18x18 on every seed tried and
            // level 1 a 22x22, so stepping down finds a site essentially always
            // while still putting the castle on the highest ground that can
            // actually carry it — which is what "perched at the world's highest
            // peak" has to mean once the peak turns out to be a ridge.
            //
            // Widening the search instead — a smaller footprint, or allowing the
            // band to cross the walls — was the other way to make it fit, and
            // both change what the castle is rather than where it stands.
            for (int lvl = CLIFF_LEVELS; lvl >= 1 && map->castles[1].x < 0; lvl--) {
                std::vector<std::pair<float,std::pair<int,int>>> top_tiles;
                for (int y = 0; y < MAP_HEIGHT; y++) {
                    for (int x = 0; x < MAP_WIDTH; x++) {
                        if (!is_open_top(x, y, lvl)) continue;
                        float dx = wrap_dpx((x - px) * TILE_SIZE) / TILE_SIZE;
                        float dy2 = wrap_dpy((y - py) * TILE_SIZE) / TILE_SIZE;
                        top_tiles.push_back({ dx*dx + dy2*dy2, {x, y} });
                    }
                }
                std::sort(top_tiles.begin(), top_tiles.end());

                for (auto& entry : top_tiles) {
                    int tx = entry.second.first  - CASTLE_W / 2;
                    int ty = entry.second.second - CASTLE_H / 2;
                    if (tx < 0 || ty < 0 || tx + CASTLE_W > MAP_WIDTH || ty + CASTLE_H > MAP_HEIGHT) continue;
                    bool all_flat = true;
                    for (int cdy = 0; cdy < CASTLE_H && all_flat; cdy++)
                        for (int cdx = 0; cdx < CASTLE_W && all_flat; cdx++)
                            if (!is_open_top(tx + cdx, ty + cdy, lvl)) all_flat = false;
                    if (!all_flat) continue;
                    stamp_castle_blueprint(map, 1, tx, ty);
                    break;
                }
            }

            // No plateau holds it. The islands are Mother 1's, a dozen or
            // two tiles across with plateaus smaller than that, and the
            // library has no square of open top sixteen tiles on a side --
            // the drawings' walls cannot close round one. So the castle
            // stands on the flat among the islands instead, as near the
            // peak as open ground allows: the highest country there is,
            // if not the highest ground. Rings out from the peak, the
            // footprint's corner stepping four tiles at a time.
            if (map->castles[1].x < 0) {
                auto is_open_flat = [&](int x, int y) {
                    if (!in_world(&x, &y)) return false;
                    int t = map->tiles[y][x];
                    return (t == TILE_GRASS || t == TILE_SNOW || t == TILE_WASTELAND)
                        && !s_cliff_elev[y][x] && !tilemap_face_at(x, y) && !water_keepout[y][x]
                        && village_at(map, x, y) < 0;
                };
                int pcx = (int)px, pcy = (int)py;
                if (pcx < 0) pcx = 0; if (pcx >= MAP_WIDTH)  pcx = MAP_WIDTH - 1;
                if (pcy < 0) pcy = 0; if (pcy >= MAP_HEIGHT) pcy = MAP_HEIGHT - 1;
                bool done = false;
                for (int r = 0; r < MAP_WIDTH / 2 + MAP_HEIGHT / 2 && !done; r += 4) {
                    for (int dy = -r; dy <= r && !done; dy += 4)
                        for (int dx = -r; dx <= r && !done; dx += 4) {
                            if (dx != -r && dx != r && dy != -r && dy != r) continue;   // the ring only
                            int tx = pcx + dx - CASTLE_W / 2, ty = pcy + dy - CASTLE_H / 2;
                            if (tx < 0 || ty < 0 || tx + CASTLE_W > MAP_WIDTH || ty + CASTLE_H > MAP_HEIGHT) continue;
                            bool ok = true;
                            for (int cdy = 0; cdy < CASTLE_H && ok; cdy++)
                                for (int cdx = 0; cdx < CASTLE_W && ok; cdx++)
                                    if (!is_open_flat(tx + cdx, ty + cdy)) ok = false;
                            if (!ok) continue;
                            stamp_castle_blueprint(map, 1, tx, ty);
                            done = true;
                        }
                }
            }
        }

        // -- Castle 2: lava/wasteland --
        // Pass 0 (strict): entire footprint must be wasteland/lava.
        // Pass 1 (relaxed): fallback for seeds where wasteland is all uneven —
        //   accepts >= 75% wasteland/lava with no water.
        {
            std::vector<std::pair<int,int>> lava_tiles;
            for (int y = 0; y < MAP_HEIGHT; y++)
                for (int x = 0; x < MAP_WIDTH; x++)
                    if (map->tiles[y][x] == TILE_LAVA)
                        lava_tiles.push_back({x, y});
            // Everything the ring will lie on, and a two-tile skirt outside it,
            // has to be this biome's own ground — which is what MOAT_REACH is:
            // the ring's outer edge plus two. A site that fails this is one
            // where the lava runs off the wasteland and into the grass, or up
            // the side of a mountain, which is what the wasteland's cliffs are.
            //
            // Towns and villages are already stamped by now and castles 0 and 1
            // are placed above, so their tiles are on the map for this to see.
            // What comes after — dungeon entrances, then the trails — keeps
            // clear of the moat's reach on its own account.
            auto moat_site_clear = [&](int mx, int my) {
                for (int dy = -MOAT_REACH; dy <= MOAT_REACH; dy++)
                    for (int dx = -MOAT_REACH; dx <= MOAT_REACH; dx++) {
                        if (dx*dx + dy*dy > MOAT_REACH * MOAT_REACH) continue;
                        int nx = mx + dx, ny = my + dy;
                        if (!in_world(&nx, &ny)) return false;
                        int t = map->tiles[ny][nx];
                        if ((t != TILE_WASTELAND && t != TILE_LAVA) || village_at(map, nx, ny) >= 0) return false;
                    }
                return true;
            };

            bool placed = false;
            if (!lava_tiles.empty()) {
                // A third pass, and only if the first two find nowhere at all:
                // it drops the requirement above rather than leave the world
                // without its citadel. Nothing in the seeds tried has needed
                // it — a wasteland with lava in it has room for a ring
                // somewhere — but "no castle" is the worse failure of the two.
                for (int pass = 0; pass < 3 && !placed; pass++) {
                    unsigned int ls = seed ^ 0xA55A001Bu;
                    ls = ls * 1664525u + 1013904223u;
                    int start = (int)((ls >> 16) % (unsigned)lava_tiles.size());
                    for (int i = 0; i < (int)lava_tiles.size() && !placed; i++) {
                        int idx = (start + i) % (int)lava_tiles.size();
                        int tx = lava_tiles[idx].first  - CASTLE_W / 2;
                        int ty = lava_tiles[idx].second - CASTLE_H / 2;
                        if (tx < 0 || ty < 0 || tx + CASTLE_W > MAP_WIDTH || ty + CASTLE_H > MAP_HEIGHT) continue;
                        // Room for the whole moat, not just the castle. Placed
                        // against the edge of the world, the ring runs off it
                        // and the citadel ends up walled by the map boundary on
                        // that side instead of by lava — sealed, but only by
                        // accident, and it reads as a moat someone forgot to
                        // finish.
                        // The seam is not an edge: a ring may run over it.
                        if ((!wrapx() && (tx + CASTLE_W / 2 - MOAT_REACH < 0 ||
                                          tx + CASTLE_W / 2 + MOAT_REACH >= MAP_WIDTH)) ||
                            (!wrapy() && (ty + CASTLE_H / 2 - MOAT_REACH < 0 ||
                                          ty + CASTLE_H / 2 + MOAT_REACH >= MAP_HEIGHT))) continue;
                        int waste_count = 0; bool valid = true;
                        for (int dy = 0; dy < CASTLE_H && valid; dy++)
                            for (int dx = 0; dx < CASTLE_W && valid; dx++) {
                                int bt = map->tiles[ty+dy][tx+dx];
                                if (bt == TILE_WATER || bt == TILE_RIVER) { valid = false; break; }
                                if (is_cliff_slope(bt))                    { valid = false; break; }
                                if (bt == TILE_WASTELAND || bt == TILE_LAVA) waste_count++;
                                else if (pass == 0) { valid = false; break; }
                            }
                        if (!valid) continue;
                        if (pass >= 1 && waste_count * 4 < CASTLE_W * CASTLE_H * 3) continue;
                        // Last because it is the dearest: a couple of thousand
                        // tiles per candidate, where the tests above turn most
                        // of them away after a handful.
                        if (pass < 2 && !moat_site_clear(tx + CASTLE_W / 2,
                                                         ty + CASTLE_H / 2)) continue;
                        stamp_castle_blueprint(map, 2, tx, ty);
                        stamp_castle_moat(map, tx, ty, seed);
                        placed = true;
                    }
                }
            }
        }
    }

    GEN_STAGE(map, "before Unique places");
    if (s_gen_cancel) return;
    lay_pois(map, seed, ix0, iy0, ix1, iy1, cx, cy, hw);
    // The Giant's Boot is gone into by the hole in its heel (POI_BOOT_ROOM, poi.cpp's ENTER):
    // a door of no width, so nothing is walked into, for where they come back out -- before
    // the heel, the boot's foot row (poi_layout.inc lays it from tile 3, row 5).
    if (map->pois[POI_BOOT].laid && map->num_doors < MAX_INTERIOR_DOORS)
        map->doors[map->num_doors++] = { map->pois[POI_BOOT].x + 4, map->pois[POI_BOOT].y + 5, 0, POI_BOOT_ROOM };

    GEN_STAGE(map, "before Dungeon entrances");
    // --- Dungeon entrances ---
    if (s_gen_cancel) return;
    s_stub_overlay.clear();
    s_remote_yards.clear();
    s_yard_census[3] = s_yard_census[4] = 0;
    // Each entrance derives its type (and therefore interior architecture) from the
    // biome at its placement position, drawn among that biome's native types by
    // how far each is from its per-world target (include/dungeon_kinds.h).
    // Difficulty is the straight average of distance-from-center (0–1) and
    // elevation (0–1), computed once at world gen and stored on the entrance.
    // Grid-cell shuffle + MIN_DIST keeps all entrances well separated.
    {
        const int TARGET   = 300;
        const int MIN_DIST = 130; // minimum tile distance between any two top-left corners
        const int CELL     = 150; // one entrance attempted per CELL×CELL region
        const int MARGIN   = 6;   // clearance from map edges

        const int GW = (MAP_WIDTH  + CELL - 1) / CELL;
        const int GH = (MAP_HEIGHT + CELL - 1) / CELL;

        unsigned int es = seed ^ 0xD06E0015u;

        // Fisher-Yates shuffle of cell indices so placement isn't grid-aligned
        std::vector<int> cells;
        cells.reserve(GW * GH);
        for (int i = 0; i < GW * GH; i++) cells.push_back(i);
        for (int i = (int)cells.size() - 1; i > 0; i--) {
            es = es * 1664525u + 1013904223u;
            int j = (int)((es >> 16) % (unsigned)(i + 1));
            std::swap(cells[i], cells[j]);
        }

        // Returns true if a sz×sz stamp at (ex,ey) is valid ground, outside hub, far from others.
        // `min_lvl` is the lowest plateau storey whose top may carry a door, and
        // `near_from` is the first entrance index the MIN_DIST test applies to.
        //
        // Both exist for the cave systems and both default to today's behaviour.
        // A cave's mouths sit on the tops of levels 1 and 2 as well as 3, and
        // they sit on one mountain a few tiles apart — so against each other
        // MIN_DIST is exactly the wrong question, while against every entrance
        // placed before the system started it is still the right one. Passing
        // the index the system began at says that in one number.
        // `allow_tree` lets the footprint stand on ordinary forest trees. Only
        // the large tree asks for it: it IS a tree, so the ones it replaces
        // are the point rather than an obstacle, and without this a forest
        // that is 85% trees has almost nowhere to put one.
        auto door_ok_ex = [&](int ex, int ey, int sz, int min_lvl, int near_from,
                              bool allow_tree = false) -> bool {
            if (ex < margin_x(MARGIN) || ey < margin_y(MARGIN) ||
                ex + sz + margin_x(MARGIN) > MAP_WIDTH ||
                ey + sz + margin_y(MARGIN) > MAP_HEIGHT)
                return false;
            for (int dy = 0; dy < sz; dy++) {
                for (int dx = 0; dx < sz; dx++) {
                    int tx = ex + dx, ty = ey + dy;
                    int ddx = tx - cx, ddy = ty - cy;
                    if (ddx*ddx + ddy*ddy <= hw*hw) return false;
                    int base = map->tiles[ty][tx];
                    if (settled_at(map, tx, ty)) return false;     // a village's ground is its own, and a unique place's
                    if (base == TILE_BLUEPRINT || base == TILE_CASTLE_PLACEHOLDER) {
                        return false; // towns and castles don't
                    } else {
                        // Allow flat biome tiles and cliff tops at or above min_lvl
                        int blvl = cliff_level_of(base);
                        bool cliff_top = (blvl >= min_lvl && blvl > 0);
                        if (!cliff_top &&
                            base != TILE_GRASS     && base != TILE_MEADOW &&
                            base != TILE_SAND      && base != TILE_SNOW   &&
                            base != TILE_WASTELAND) return false;
                        int ovl = map->overlay[ty][tx];
                        if (ovl != 0 && !(allow_tree && ovl == TILE_TREE)) return false;
                    }
                }
            }
            for (int i = 0; i < near_from && i < map->num_dungeon_entrances; i++) {
                // A cave system is one dungeon with several ways in, so its
                // mouths do not each reserve a dungeon's worth of map. Counting
                // them separately is what emptied the world: two hundred mouths
                // times a 130-tile exclusion is most of the land, and ordinary
                // dungeons fell from about 290 to 170. They are still kept clear
                // by the sixteen-tile cliff keep-out, which every mouth sits
                // inside by construction.
                if (map->dungeon_entrances[i].cave_anchor_x >= 0) continue;
                int ddx = wrap_dx(map->dungeon_entrances[i].x - ex);
                int ddy = wrap_dy(map->dungeon_entrances[i].y - ey);
                if (ddx*ddx + ddy*ddy < MIN_DIST * MIN_DIST) return false;
            }
            // Reject positions inside any town footprint -- and any whose
            // surround would reach into one. The largest is a catacombs' yard
            // (stamp_graveyard_yard: from the door it runs out to the south
            // and west, its north fence as far east as half its span), and
            // one laid across a town's edge fenced off a house there.
            int yard_span, yard_h;
            graveyard_yard_size(DUNGEON_ENT_CATACOMBS, yard_span, yard_h);
            const int sx0 = ex - yard_span / 2 - yard_h - 1, sx1 = ex + sz + yard_span / 2 + 1;
            const int sy0 = ey - 2,                          sy1 = ey + sz + yard_h + 1;
            for (int i = 0; i < 3; i++) {
                if (map->towns[i].x < 0) continue;
                int bx0, by0, bx1, by1;
                town_box(map->towns[i], &bx0, &by0, &bx1, &by1);
                if (sx1 > bx0 && sx0 < bx1 &&
                    sy1 > by0 && sy0 < by1) return false;
            }
            for (int i = 0; i < POI_COUNT; i++) {       // and a unique place's
                const PoiPlacement& p = map->pois[i];
                if (p.laid && sx1 > p.x && sx0 < p.x + POIS[i].w && sy1 > p.y && sy0 < p.y + POIS[i].h) return false;
            }
            // and a village's footprint the same way: a catacombs' yard laid
            // across a hamlet walled off its street and a house (the user,
            // 2026-10-14: "depth problem with villages and dungeons")
            for (int i = 0; i < map->num_villages; i++) {
                const VillagePlacement& v = map->villages[i];
                if (sx1 > v.x && sx0 < v.x + VILLAGE_W &&
                    sy1 > v.y && sy0 < v.y + VILLAGE_H) return false;
            }
            // Reject positions inside any castle footprint
            for (int i = 0; i < 4; i++) {
                if (map->castles[i].x < 0) continue;
                int cax = map->castles[i].x, cay = map->castles[i].y;
                if (ex + sz > cax && ex < cax + CASTLE_W &&
                    ey + sz > cay && ey < cay + CASTLE_H) return false;
            }
            // And anywhere the wasteland citadel's moat reaches. An entrance
            // stamp writes over whatever is under it, so one landing on the
            // ring would cut a walkable gap through the one thing that is
            // supposed to have none — and one landing inside the ring would be
            // a dungeon nobody can reach until they can cross lava.
            if (map->castles[2].x >= 0) {
                int mx = map->castles[2].x + CASTLE_W / 2;
                int my = map->castles[2].y + CASTLE_H / 2;
                int nx = wrap_dx((ex + sz / 2) - mx), ny = wrap_dy((ey + sz / 2) - my);
                int keep = MOAT_REACH + sz;
                if (nx*nx + ny*ny <= keep * keep) return false;
            }
            return true;
        };
        // Every ordinary entrance: level-3 tops only, and MIN_DIST against all.
        auto door_ok = [&](int ex, int ey, int sz, DungeonEntranceType t) -> bool {
            // A yard stands on level ground: one laid across a cliff island
            // had floor up on the rock and the rock between the door and the
            // rest of the yard (the user, 2026-12-18: "cliff island prevents
            // me from entering graveyard"). The door is on the low ground
            // (hits_cliff), so the whole yard, walls and all, is too.
            if (t == DUNGEON_ENT_GRAVEYARD_LG || t == DUNGEON_ENT_CATACOMBS) {
                int span, H;
                graveyard_yard_size(t, span, H);
                const int L = ex - span / 2 - H, T = ey - 1, B = T + H;
                for (int ty = T; ty <= B; ty++)
                    for (int tx = L + (B - ty); tx <= L + span + (B - ty); tx++) {
                        int wx = tx, wy = ty;
                        if (!in_world(&wx, &wy)) continue;
                        if (s_cliff_elev[wy][wx] || tilemap_face_at(wx, wy)) return false;
                    }
                // and its fence closes round enough of it, with a gap that fits
                YardLayout Y;
                yard_layout(map, t, ex, ey, sz, &Y);
                if (!Y.valid) return false;
                bool gate = false;
                for (int w = 0; w < 3 && !gate; w++) {
                    YardGate g;
                    yard_gate(t, ex, ey, w, &g);
                    gate = yard_gate_fits(Y, g, w);
                }
                if (!gate) return false;
            }
            return door_ok_ex(ex, ey, sz, 3, map->num_dungeon_entrances,
                              t == DUNGEON_ENT_LARGE_TREE);
        };

        // ── Cave systems ────────────────────────────────────────────────────
        //
        // A mountain gets one cave, with a mouth cut into the foot of its
        // level-1 south wall and another on the top of each storey it has. All
        // of them open the same interior, because the seed is taken from the
        // landform rather than from each mouth — see cave_anchor_x in
        // include/tilemap.h and the branch in src/main.cpp.

        // Whether an entrance would sit in a hill rather than beside one.
        //
        // This was a sixteen-tile keep-out, and it was doing far more than the
        // job it was added for. Highland is about eight percent of the map, so a
        // sixteen-tile skirt round every scrap of it reserved something like a
        // quarter of the world: every one of six hundred hills became the centre
        // of a zone where nothing could spawn, while only eighty of them had a
        // cave. That is what made the place read as barren.
        //
        // What the rule is actually for is narrower. An entrance must not end up
        // inside the hill, and must not end up behind the wall hanging off it —
        // the band is never written to the map, so ground under a face still
        // reads TILE_GRASS and passes every test door_ok makes. Ask those two
        // questions and nothing else: s_cliff_elev for the hill itself, and
        // tilemap_face_at, which is the low face bits and answers exactly "is a
        // wall drawn on this tile". A graveyard may stand at the foot of a cliff
        // again; it just may not stand in one.
        auto hits_cliff = [&](int ex, int ey, int sz) -> bool {
            for (int py = ey; py < ey + sz; py++)
                for (int px = ex; px < ex + sz; px++) {
                    if (px < 0 || py < 0 || px >= MAP_WIDTH || py >= MAP_HEIGHT) continue;
                    if (s_cliff_elev[py][px]) return true;
                    if (tilemap_face_at(px, py)) return true;
                }
            return false;
        };

        // Whether the art a structure entrance stands up out of its stamp has
        // room: every cell of it with art on, the stamp aside (door_ok has
        // that), on open ground with nothing standing there -- the rows above
        // are walked behind and the cells beside are wall, so either one over
        // a hill, a road or a tree would be a wall in the wrong place.
        auto art_fits = [&](int ex, int ey, DungeonEntranceType t, int size, int biome) -> bool {
            const EntranceArt* a = entrance_art_for(t, size, biome);
            if (!a) return true;
            for (int cy = 0; cy < a->h; cy++)
                for (int cx = 0; cx < a->w; cx++) {
                    if (!a->has(cx, cy)) continue;
                    int x, y, id;
                    entrance_art_tile(*a, ex, ey, cx, cy, &x, &y, &id);
                    if (entrance_art_role(id) == ART_STAMP) continue;
                    if (!in_world(&x, &y)) return false;
                    if (settled_at(map, x, y)) return false;
                    int base = map->tiles[y][x];
                    if (base != TILE_GRASS && base != TILE_MEADOW && base != TILE_SAND &&
                        base != TILE_SNOW  && base != TILE_WASTELAND && base != TILE_PATH)
                        return false;
                    // The large tree stands in a forest, among the trees it
                    // replaces -- the same allowance door_ok gives its stamp.
                    int ov = map->overlay[y][x];
                    bool tree_ok = t == DUNGEON_ENT_LARGE_TREE && (ov == TILE_TREE || ov == TILE_DEAD_TREE);
                    if ((ov && !tree_ok) || map->route[y][x]) return false;
                    if (s_cliff_elev[y][x] || tilemap_face_at(x, y)) return false;
                }
            return true;
        };

        // Which landforms already carry a cave. s_cliff_scratch is dead by this
        // point in generation — the last pass to touch it was inside
        // place_cliffs — so it is free to mark up, and marking the landform's
        // own tiles is what makes "one system per mountain" true by
        // construction rather than by a distance test.
        s_cave_seen = s_cave_sealed = s_cave_placed = 0;
        s_cave_sealed_tiles = s_cave_placed_tiles = 0;
        for (int py = 0; py < MAP_HEIGHT; py++)
            for (int px = 0; px < MAP_WIDTH; px++)
                s_cliff_scratch[py][px] = 0;

        static int cave_cells[1 << 20];
        const int CAVE_CAP = (int)(sizeof cave_cells / sizeof *cave_cells);

        // The foot of the south wall below a plateau tile: the last row of
        // rock under it, or -1 where the wall below is not rock at all.
        // Bounded, since a band is a few rows deep, so this is a short walk
        // and not a search.
        auto rock_at = [&](int fx, int fy) -> bool {
            int c = (fx >= 0 && fy >= 0 && fx < MAP_WIDTH && fy < MAP_HEIGHT) ? (int)s_island_cell[fy][fx] : 0;
            return c && ISLAND_KIND[c] == 1;
        };
        auto face_foot = [&](int fx, int fy) -> int {
            int foot = -1;
            for (int d = 0; d <= 4; d++) {
                int ty = fy + d;
                if (ty >= MAP_HEIGHT || !rock_at(fx, ty)) break;
                foot = ty;
            }
            return foot;
        };

        // Cut a cave system into the mountain nearest (sx,sy), if there is one
        // worth cutting. Returns whether it placed anything.
        // Take one landform, decide whether it carries a cave, and cut the
        // mouths if it does. (bx,by) is any unvisited highland tile of it.
        auto cave_place = [&](Tilemap* m, int bx, int by) -> bool {
            // Walk the whole landform. Eight-connected, as the region cleanups
            // in place_cliffs are, so "one mountain" means the same thing here
            // as it does there. Marking every cell is what makes one system per
            // mountain true by construction rather than by a distance test.
            int n = 0, head = 0, top_lvl = 0, ax = bx, ay = by;
            bool holds_castle = false, sealed = false;
            s_cave_seen++;
            // The castle stamps map->tiles but never s_cliff_elev, so its
            // footprint is still part of the landform as far as this walk is
            // concerned — which is what lets the mountain be recognised as the
            // one the castle stands on.
            int c1x = m->castles[1].x, c1y = m->castles[1].y;
            cave_cells[n++] = by * MAP_WIDTH + bx;
            s_cliff_scratch[by][bx] = 1;
            while (head < n) {
                int v = cave_cells[head++], vy = v / MAP_WIDTH, vx = v % MAP_WIDTH;
                if (s_cliff_elev[vy][vx] > top_lvl) top_lvl = s_cliff_elev[vy][vx];
                if (s_cliff_face[vy][vx] & CLIFF_FACE_SEALED) sealed = true;
                if (vy < ay || (vy == ay && vx < ax)) { ax = vx; ay = vy; }
                if (c1x >= 0 && vx >= c1x && vx < c1x + CASTLE_W &&
                                vy >= c1y && vy < c1y + CASTLE_H) holds_castle = true;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        int px = vx + dx, py = vy + dy;
                        if (!in_world(&px, &py)) continue;
                        if (!s_cliff_elev[py][px] || s_cliff_scratch[py][px]) continue;
                        s_cliff_scratch[py][px] = 1;
                        if (n < CAVE_CAP) cave_cells[n++] = py * MAP_WIDTH + px;
                    }
            }
            // A cave carries the player between elevations. Every top of this
            // mountain has a way up on foot -- the library says so of the
            // landform, per pixel of its walls -- so there is nothing here to
            // carry them between, and no cave.
            if (!sealed) return false;
            s_cave_sealed++;
            s_cave_sealed_tiles += n;

            // Whether this mountain has a cave, by how many storeys it carries:
            // every three-storey mountain, half of the rest. Hashed off the world seed
            // and the landform's own anchor rather than drawn from the placement
            // RNG, so the answer is the same however the rolls around it fall,
            // and the same on every rebuild of the seed.
            //
            // And the mountain holding castle 1 always has one, whatever it
            // rolled: the cave is how the player gets up to the castle.
            unsigned int h = (unsigned int)seed
                           ^ ((unsigned int)ax * 0x9E3779B9u)
                           ^ ((unsigned int)ay * 0x85EBCA6Bu);
            h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12;
            int pct = (int)((h >> 8) % 10000u);
            // The chance grows with the mountain: its raised tiles over the
            // raised tiles of every sealed mountain, times CAVE_SYSTEMS_TARGET,
            // so the caves add up to the target over the world -- which is
            // what the kinds table asks of it, and no more: at half of the
            // mountains, the caves alone filled MAX_DUNGEON_ENTRANCES and every
            // other kind was starved -- and a tableland is far likelier to
            // carry one than a knoll. In hundredths of a percent: a share of
            // a few percent would lose a third of itself to whole-percent
            // rounding.
            long long want = s_island_sealed_tiles > 0
                           ? (10000LL * CAVE_SYSTEMS_TARGET * n) / s_island_sealed_tiles : 5000;
            if (want < 1) want = 1;
            if (want > 10000 || top_lvl >= 3) want = 10000;
            if (pct >= want && !holds_castle) return false;

            int first = m->num_dungeon_entrances;

            // The way in: the mouth, drawn over the foot of a level-1 south
            // wall -- a plateau tile with rock straight below it, the band
            // hanging off the island's edge. The mouth is three cells wide
            // and two tall, and the whole of it lies on rock: the middle
            // column is the one found, the columns either side must carry the
            // same wall to the same foot, and the ground under all three is
            // walkable, so the opening in the bottom middle can be walked
            // into. (mx, my) is that opening; the sprite's top-left is one
            // column left and one row up.
            int mx = -1, my = -1;
            for (int i = 0; i < n && mx < 0; i++) {
                int lx = cave_cells[i] % MAP_WIDTH, ly = cave_cells[i] / MAP_WIDTH;
                if (s_cliff_elev[ly][lx] != 1) continue;          // level-1 top only
                if (ly + 1 >= MAP_HEIGHT || s_cliff_elev[ly+1][lx] >= 1) continue;
                if (lx - 1 < 0 || lx + 1 >= MAP_WIDTH) continue;

                int foot = face_foot(lx, ly + 1);
                if (foot < 0) continue;
                if (foot - 1 <= ly) continue;                      // needs two rows of wall to sit on
                bool ok = true;
                for (int c = -1; c <= 1 && ok; c++) {
                    // the same foot in every column, and rock on both rows above it
                    if (face_foot(lx + c, ly + 1) != foot) ok = false;
                    else if (!rock_at(lx + c, foot - 1) || !rock_at(lx + c, foot)) ok = false;
                    // and the flat in front of it, two rows of it, walkable all
                    // along the sprite. The flat, not a top: a wall tile keeps
                    // elevation 0 wherever it stands, so the tile under a notch
                    // or a flank's foot inside a plateau passes every test
                    // above, and the ground in front of it is still plateau --
                    // or the line at its edge -- where no one arrives from below.
                    else for (int r = 1; r <= 2 && ok; r++) {
                        int gy = foot + r;
                        if (gy >= MAP_HEIGHT || s_cliff_elev[gy][lx + c] != 0 ||
                            !tilemap_is_walkable(map, lx + c, gy)) ok = false;
                    }
                }
                if (!ok) continue;

                if (!door_ok_ex(lx, foot, 1, 1, first)) continue;
                mx = lx; my = foot;
            }
            if (mx < 0) return false;   // no south wall to put a mouth in

            float fdx = (float)(mx - MAP_WIDTH / 2), fdy = (float)(my - MAP_HEIGHT / 2);
            float mdist = sqrtf((float)(MAP_WIDTH/2)*(MAP_WIDTH/2) +
                                (float)(MAP_HEIGHT/2)*(MAP_HEIGHT/2));
            // One difficulty for the whole system: the mouths open the same
            // cave, and difficulty is carried into its loot.
            float cave_diff = ((sqrtf(fdx*fdx + fdy*fdy) / mdist) + (float)top_lvl / 5.0f) * 0.5f;

            // Stamping a mouth: the tile, and then the cliff's own collision
            // bits cleared off it. The band is solid per pixel and is tested
            // before the tile id is ever looked at, so without this the player
            // is walled out of the mouth they are standing in.
            auto stamp_mouth = [&](int tx, int ty, int size, int lvl) {
                int s = size + 1;
                for (int r = 0; r < s; r++)
                    for (int c = 0; c < s; c++) {
                        m->tiles[ty + r][tx + c]   = TILE_DUNGEON_CAVE;
                        m->overlay[ty + r][tx + c] = 0;
                        s_island_cell[ty + r][tx + c] = 0;
                        s_cliff_face[ty + r][tx + c] &=
                            (unsigned char)~((1 << CLIFF_LEVELS) - 1);
                    }
                m->dungeon_entrances[m->num_dungeon_entrances++] = {
                    tx, ty, size, DUNGEON_ENT_CAVE, lvl, cave_diff, 0, -1, ax, ay,
                    biome_of(m, tx, ty)
                };
            };

            // The ground mouth: the opening is one tile, cut as above, and the
            // mound is laid over it and the five wall tiles round it as an
            // overlay. Those five keep their wall -- drawn and solid per pixel
            // -- so the rock the player sees beside the opening is rock.
            stamp_mouth(mx, my, 0, 1);
            for (int dy = 0; dy < CAVE_MOUTH_H; dy++)
                for (int dx = 0; dx < CAVE_MOUTH_W; dx++)
                    m->overlay[my - 1 + dy][mx - 1 + dx] = cave_mouth_cell(dx, dy);
            s_cave_placed++;
            s_cave_placed_tiles += n;

            // And one on the top of every storey the mountain has.
            for (int L = 1; L <= top_lvl; L++) {
                for (int i = 0; i < n; i++) {
                    int tx = cave_cells[i] % MAP_WIDTH, ty = cave_cells[i] / MAP_WIDTH;
                    if (cliff_level_of(m->tiles[ty][tx]) != L) continue;
                    if (tilemap_face_at(tx, ty)) continue;
                    if (!door_ok_ex(tx, ty, 1, 1, first)) continue;
                    stamp_mouth(tx, ty, 0, L);
                    break;
                }
            }
            return true;
        };

        // Every mountain, once, before any ordinary dungeon is rolled. Placing
        // the caves first is what lets the rolls keep MIN_DIST away from the
        // mouths rather than the other way round.
        for (int py = 0; py < MAP_HEIGHT; py++)
            for (int px = 0; px < MAP_WIDTH; px++) {
                if (s_cliff_scratch[py][px] || !s_cliff_elev[py][px]) continue;
                if (map->num_dungeon_entrances + 4 > MAX_DUNGEON_ENTRANCES) continue;
                cave_place(map, px, py);
            }

        // The ordinary rolls get their own budget. num_dungeon_entrances counts
        // the cave mouths too by now, so testing it against TARGET directly
        // would let a world full of mountains spend the whole allowance on
        // caves and leave no graveyards anywhere.
        // How many of each kind this world holds so far, by DUNGEON_KINDS row.
        // The draw reads it to weight each site's natives by how far they are
        // from target; place_entrance is the only writer, so the count and the
        // record can't disagree. Cave rows stay 0 here — cave systems are cut
        // by the pass above and never drawn — and the guarantee pass recounts
        // everything from the records anyway.
        int have_kind[DUNGEON_KIND_COUNT] = {0};

        // Stamp the ground, decorate around it, and record the entrance. Shared
        // by the ordinary rolls and the guarantee pass below so the two cannot
        // drift apart on what placing a dungeon means. The aggregate below is
        // positional and there are three more of them in this file — see the
        // warning on DungeonEntrance in tilemap.h.
        auto place_entrance = [&](int ex, int ey, DungeonEntranceType ent_type,
                                  int ent_size, int cliff_lvl, int biome) {
            int sz = ent_size + 1;

            // Difficulty: straight average of distance-from-center and elevation
            float fdx      = (float)(ex - MAP_WIDTH  / 2);
            float fdy      = (float)(ey - MAP_HEIGHT / 2);
            float dist     = sqrtf(fdx*fdx + fdy*fdy);
            float max_dist = sqrtf((float)(MAP_WIDTH/2)*(MAP_WIDTH/2) +
                                   (float)(MAP_HEIGHT/2)*(MAP_HEIGHT/2));
            float difficulty = ((dist / max_dist) + (float)cliff_lvl / 5.0f) * 0.5f;

            // GRAVEYARD_SM: entrance tile stays hidden under the biome tile.
            // It is revealed when the player destroys the hidden gravestone
            // resource node. All other types stamp their dungeon tile now.
            // Pairing has not run yet at this point; the one it links gets
            // stamped open there, where whether it has a partner is known.
            if (ent_type != DUNGEON_ENT_GRAVEYARD_SM) {
                int tile_id = entrance_tile_id(ent_type);
                for (int r = 0; r < sz; r++)
                    for (int c = 0; c < sz; c++) {
                        map->tiles[ey + r][ex + c]   = tile_id;
                        map->overlay[ey + r][ex + c] = 0;
                    }
            }
            const int gates = stamp_dungeon_surround(map, ent_type, biome, ex, ey, sz);
            // The way in is kept clear: nothing stands on the tiles straight in
            // front of the stamp -- a tree there hid the door under its crown.
            for (int c = 0; c < sz; c++) {
                int fx = ex + c, fy = ey + sz;
                if (in_world(&fx, &fy) && (map->overlay[fy][fx] == TILE_TREE ||
                    map->overlay[fy][fx] == TILE_DEAD_TREE || map->overlay[fy][fx] == TILE_ROCK))
                    map->overlay[fy][fx] = 0;
            }
            // Its art, cell by cell into the overlay; art_fits has made room.
            if (const EntranceArt* a = entrance_art_for(ent_type, ent_size, biome))
                for (int cy = 0; cy < a->h; cy++)
                    for (int cx = 0; cx < a->w; cx++) {
                        if (!a->has(cx, cy)) continue;
                        int x, y, id;
                        entrance_art_tile(*a, ex, ey, cx, cy, &x, &y, &id);
                        if (in_world(&x, &y)) map->overlay[y][x] = id;
                    }
            map->dungeon_entrances[map->num_dungeon_entrances++] = {
                ex, ey, ent_size, ent_type, cliff_lvl, difficulty, 0, -1, -1, -1, biome, gates
            };
            int k = dungeon_kind_for_type(ent_type);
            if (k >= 0) have_kind[k]++;
        };

        const int ordinary_first = map->num_dungeon_entrances;

        for (int ci : cells) {
            if (map->num_dungeon_entrances - ordinary_first >= TARGET) break;
            if (map->num_dungeon_entrances >= MAX_DUNGEON_ENTRANCES) break;
            int cellx = (ci % GW) * CELL;
            int celly = (ci / GW) * CELL;
            for (int attempt = 0; attempt < 12; attempt++) {
                es = es * 1664525u + 1013904223u;
                int ex = cellx + (int)((es >> 16) % (unsigned)CELL);
                es = es * 1664525u + 1013904223u;
                int ey = celly + (int)((es >> 16) % (unsigned)CELL);
                // Determine biome and cliff level at this position
                int base_tile = map->tiles[ey][ex];
                int cliff_lvl = cliff_level_of(base_tile);
                int biome     = biome_of(map, ex, ey);

                // Pick entrance type — also determines size for fixed-size
                // archetypes. No draw at all when everything native here is
                // already at target: the next attempt may land on other ground.
                DungeonEntranceType ent_type;
                int ent_size;
                es = es * 1664525u + 1013904223u;
                // A desert or wasteland cell whose own kinds are all at target
                // takes a flat kind instead: each is one blob of about 25
                // cells, and ruins and oases fill long before the cells do.
                if (!pick_entrance_type(biome, have_kind, es, ent_type, ent_size) &&
                    !((biome == TILE_SAND || biome == TILE_WASTELAND) &&
                      pick_entrance_type(TILE_GRASS, have_kind, es, ent_type, ent_size))) continue;
                int sz = ent_size + 1; // 1 = small, 2 = large

                // In a hill, not beside one. See hits_cliff.
                if (hits_cliff(ex, ey, sz)) continue;

                if (!door_ok(ex, ey, sz, ent_type)) continue;
                if (!art_fits(ex, ey, ent_type, ent_size, biome)) continue;

                place_entrance(ex, ey, ent_type, ent_size, cliff_lvl, biome);
                break;
            }
        }

        // ── Guarantee every KIND exists somewhere ─────────────────────
        // Which kinds a world gets is decided by which biomes its cells
        // happen to land in, and biome area is luck: measured across 32
        // worlds, three had no pyramid or no oasis at all. Desert is one
        // blob (the biome pass), and a world's 400 cells can simply miss
        // its kinds' turn. A world short a kind is
        // short a whole kind of dungeon, so anything that came out at zero is
        // placed here. Counted over the procedural records only: phase 1's
        // fixed pair would otherwise make a cave and a small graveyard
        // trivially present, which is not the question.
        //
        // A kind is a DUNGEON_KINDS row, so the seven cave materials are
        // seven things to guarantee. A material is a band of cave difficulty,
        // and the rarest band is a few percent of a world's systems — some
        // worlds grow none. There is no mountain to cut a new cave into on
        // demand, so a missing material takes over an existing system
        // instead: the one whose difficulty is nearest the band, moved to the
        // band's bottom edge on every mouth it has. Deterministic, no RNG.
        // Systems with two or more mouths are preferred because a single
        // mouth can be partnered later, and a pair opens at the HARDER end's
        // difficulty (dungeon_wiring_for), which would undo the move.
        //
        // For a non-cave kind: two rounds, and the split is the point. The
        // first considers only sites the type is native to, so a backfilled
        // oasis still stands in desert or snow whenever such a site is free.
        // The second drops that and takes any site that will hold it, which
        // is what makes this a guarantee rather than an attempt — it runs only
        // for a type with nowhere natural left to go.
        {
            int have[DUNGEON_KIND_COUNT] = {0};
            for (int i = DNG_FIXED_ENTRANCES; i < map->num_dungeon_entrances; i++) {
                int k = dungeon_kind_of(&map->dungeon_entrances[i]);
                if (k >= 0) have[k]++;
            }

            unsigned int bs = seed ^ 0x5EEDBAC7u;
            for (int k = 0; k < DUNGEON_KIND_COUNT; k++) {
                if (have[k]) continue;
                const DungeonKindDef& kind = DUNGEON_KINDS[k];

                if (kind.type == DUNGEON_ENT_CAVE) {
                    Material want_m = (Material)kind.material;
                    float lo = material_min_difficulty(want_m);
                    int best = -1; float best_d = 0.0f; bool best_multi = false;
                    for (int i = DNG_FIXED_ENTRANCES; i < map->num_dungeon_entrances; i++) {
                        const DungeonEntrance& e = map->dungeon_entrances[i];
                        if (e.type != DUNGEON_ENT_CAVE || e.cave_anchor_x < 0) continue;
                        // First mouth of its system only: the others carry the
                        // same anchor and difficulty and would tie with it.
                        bool first = true, multi = false;
                        for (int j = DNG_FIXED_ENTRANCES; j < map->num_dungeon_entrances; j++) {
                            if (j == i) continue;
                            const DungeonEntrance& o = map->dungeon_entrances[j];
                            if (o.cave_anchor_x != e.cave_anchor_x ||
                                o.cave_anchor_y != e.cave_anchor_y) continue;
                            multi = true;
                            if (j < i) { first = false; break; }
                        }
                        if (!first) continue;
                        float d = fabsf(e.difficulty - lo);
                        if (best < 0 || (multi && !best_multi) ||
                            (multi == best_multi && d < best_d)) {
                            best = i; best_d = d; best_multi = multi;
                        }
                    }
                    if (best < 0) continue;   // a world with no cave system at all
                    const DungeonEntrance& b = map->dungeon_entrances[best];
                    for (int j = DNG_FIXED_ENTRANCES; j < map->num_dungeon_entrances; j++) {
                        DungeonEntrance& o = map->dungeon_entrances[j];
                        if (o.cave_anchor_x == b.cave_anchor_x &&
                            o.cave_anchor_y == b.cave_anchor_y)
                            o.difficulty = lo;
                    }
                    have[k]++;
                    continue;
                }

                DungeonEntranceType want = kind.type;
                bool placed = false;
                for (int round = 0; round < 2 && !placed; round++) {
                    for (int tries = 0; tries < 4000 && !placed; tries++) {
                        if (map->num_dungeon_entrances >= MAX_DUNGEON_ENTRANCES) break;
                        bs = bs * 1664525u + 1013904223u;
                        int ex = margin_x(MARGIN) + (int)((bs >> 16) % (unsigned)(MAP_WIDTH  - 2*margin_x(MARGIN)));
                        bs = bs * 1664525u + 1013904223u;
                        int ey = margin_y(MARGIN) + (int)((bs >> 16) % (unsigned)(MAP_HEIGHT - 2*margin_y(MARGIN)));

                        int cliff_lvl = cliff_level_of(map->tiles[ey][ex]);
                        bs = bs * 1664525u + 1013904223u;
                        int ent_size = entrance_size_for(want, bs);
                        int sz = ent_size + 1;

                        // Cheapest rejections first: the biome scan is 289 tile
                        // reads and door_ok walks every entrance placed so far.
                        if (hits_cliff(ex, ey, sz)) continue;
                        int biome = biome_of(map, ex, ey);
                        if (round == 0 && !entrance_native_to_biome(biome, want)) continue;
                        if (!door_ok(ex, ey, sz, want)) continue;
                        if (!art_fits(ex, ey, want, ent_size, biome)) continue;

                        place_entrance(ex, ey, want, ent_size, cliff_lvl, biome);
                        placed = true;
                    }
                }
            }
        }
    }

    // ── Link a share of every archetype to its closest compatible neighbour ─
    //
    // The share is taken PER ARCHETYPE, as a quota of sites that may end up
    // linked. It used to be a single 25% coin flip per dungeon, and that made a
    // type's chance of a partner scale with its own scarcity twice over: a rare
    // archetype has few compatible sites to find, and each site got exactly one
    // roll and was never revisited. Measured over ten worlds that left the two
    // rarest — stonehenge and catacombs, six-odd sites apiece against eight
    // hundred caves — at 28% linked with three worlds in ten containing no
    // linked stonehenge at all, while the common types drifted up to 43%: the
    // flip fired once per site but a site could also be CHOSEN by a later one,
    // and only a type with hundreds of sites gets that second chance often.
    //
    // A quota says the thing the coin flip was trying to say and says it the
    // same way for every archetype. LINK_SHARE is 0.40 rather than the 0.25 the
    // flip was written for because 0.40 is what the flip actually produced for
    // the types numerous enough for the retries to work — common archetypes keep
    // the density they had, and the scarce ones come up to meet them.
    {
        int n = map->num_dungeon_entrances;
        // partner_idx already initialised to -1 above.

        // Shuffled processing order — deterministic from seed.
        uint32_t lrng = seed ^ 0xC0FFEE42u;
        auto lnext = [&]() -> uint32_t {
            lrng = lrng * 1664525u + 1013904223u;
            return (lrng >> 16) & 0x7FFF;
        };

        std::vector<int> order(n);
        for (int i = 0; i < n; i++) order[i] = i;
        for (int i = n - 1; i > 0; i--) {
            int j = (int)(lnext() % (unsigned)(i + 1));
            std::swap(order[i], order[j]);
        }

        // Dungeons within this tile radius of the map center stay solo
        // so the starting area doesn't have confusing cross-dungeon connections.
        const int START_ZONE_R = 300;

        auto near_start = [&](const DungeonEntrance* e) {
            int ddx = e->x - cx, ddy = e->y - cy;
            return ddx*ddx + ddy*ddy < START_ZONE_R * START_ZONE_R;
        };

        // A mountain with several mouths is already a network of ways in and
        // out of one cave, and a pair link on top of that is a second, louder
        // claim on the same thing: the interior seed comes from the mountain's
        // anchor so every mouth opens one cave, and the binding gives every
        // mouth its own way out, so neither has anywhere left to put a partner.
        // The link was not merely unused -- it used to win the seed, and a
        // partnered mouth opened a different cave from its own siblings. Rather
        // than leave a partner_idx sitting in the data that nothing acts on,
        // such a mouth is not offered for pairing at all. A cave with one mouth
        // pairs like anything else.
        //
        // Counted once here rather than asked per candidate: the scan below is
        // already quadratic in the entrance count and this need not be.
        std::vector<int> system_mouths(n, 1);
        for (int i = 0; i < n; i++) {
            const DungeonEntrance* ei = &map->dungeon_entrances[i];
            if (ei->cave_anchor_x < 0) continue;
            int cnt = 0;
            for (int j = 0; j < n; j++) {
                const DungeonEntrance* ej = &map->dungeon_entrances[j];
                if (ej->cave_anchor_x == ei->cave_anchor_x &&
                    ej->cave_anchor_y == ei->cave_anchor_y) cnt++;
            }
            system_mouths[i] = cnt;
        }

        auto pairable = [&](int idx) {
            const DungeonEntrance* e = &map->dungeon_entrances[idx];
            if (dungeon_is_starter(e)) return false;   // by name, not only by distance
            if (near_start(e)) return false;
            if (system_mouths[idx] >= 2) return false;
            if (e->type == DUNGEON_ENT_LARGE_TREE) return false;   // its hollow is its only way out (user)
            if (e->type == DUNGEON_ENT_CATACOMBS) return false;    // its church door likewise (user)
            return true;
        };

        // How much of each archetype ends up linked.
        const float LINK_SHARE = 0.40f;

        // Quota of linked SITES per archetype, not of pairs: a link across two
        // scales of the graveyard family spends one from each of the two, so a
        // cross-scale pair cannot quietly overdraw either type's share.
        int quota[DUNGEON_ENT_COUNT] = {0};
        {
            int eligible[DUNGEON_ENT_COUNT] = {0};
            for (int i = 0; i < n; i++) {
                const DungeonEntrance* e = &map->dungeon_entrances[i];
                int t = (int)e->type;
                if (t < 0 || t >= DUNGEON_ENT_COUNT) continue;
                if (!pairable(i)) continue;
                eligible[t]++;
            }
            for (int t = 0; t < DUNGEON_ENT_COUNT; t++) {
                quota[t] = (int)((float)eligible[t] * LINK_SHARE + 0.5f);
                // Two is what one link costs, so an archetype the share rounds
                // below that has no partner anywhere in the world however many
                // sites it grew. Floor at a single link for anything with two
                // sites to spend it on — that is the whole of what a rare
                // archetype needs and it is the same sentence for all nine.
                if (eligible[t] >= 2 && quota[t] < 2) quota[t] = 2;
            }
        }

        for (int oi = 0; oi < n; oi++) {
            int i = order[oi];
            DungeonEntrance* ei = &map->dungeon_entrances[i];
            if (ei->partner_idx != -1) continue;  // already paired
            if (!pairable(i)) continue;            // starting area, or a cave system
            if (quota[(int)ei->type] <= 0) continue;   // this archetype has had its share

            // Find closest unlinked compatible neighbour.
            int best_j = -1, best_d2 = INT_MAX;
            for (int j = 0; j < n; j++) {
                if (j == i) continue;
                DungeonEntrance* ej = &map->dungeon_entrances[j];
                if (ej->partner_idx != -1) continue;
                if (!pairable(j)) continue;        // same two reasons, from the other end
                // Compatible: same type, or any two of the graveyard family,
                // which pair across their three scales.
                bool compat = (ei->type == ej->type) ||
                              (dungeon_is_graveyard(ei->type) &&
                               dungeon_is_graveyard(ej->type));
                // Pyramids pair only with their own exterior: the desert's
                // sandstone tombs with each other, the step pyramids with
                // each other -- their insides differ (dungeon_wiring_for).
                if (ei->type == DUNGEON_ENT_PYRAMID && ej->type == DUNGEON_ENT_PYRAMID &&
                    (ei->biome == TILE_SAND) != (ej->biome == TILE_SAND))
                    compat = false;
                if (!compat) continue;
                // Same-type pairing spends two of one quota, so the partner has
                // to be affordable alongside the site already being spent for.
                int need = (ej->type == ei->type) ? 2 : 1;
                if (quota[(int)ej->type] < need) continue;
                int dx = wrap_dx(ei->x - ej->x), dy = wrap_dy(ei->y - ej->y);
                int d2 = dx*dx + dy*dy;
                if (d2 < best_d2) { best_d2 = d2; best_j = j; }
            }

            if (best_j < 0) continue;

            DungeonEntrance* ej = &map->dungeon_entrances[best_j];
            quota[(int)ei->type]--;
            quota[(int)ej->type]--;

            ei->partner_idx = best_j;
            ej->partner_idx = i;
        }

        // A small graveyard hides its mouth under one of its gravestones, and
        // the player is meant to find it by breaking one. That is a fine way IN
        // and no way at all to arrive: coming up the tunnel from its partner
        // put you on open ground with nothing to walk back into, and about half
        // of every catacombs link ends at one of these. A linked one is stamped
        // open here instead — the far end of a passage has to look like a way
        // through from both sides. Solo ones keep the gravestone over the door.
        for (int i = 0; i < n; i++) {
            DungeonEntrance* e = &map->dungeon_entrances[i];
            if (e->type != DUNGEON_ENT_GRAVEYARD_SM || e->partner_idx < 0) continue;
            map->tiles[e->y][e->x]   = TILE_DUNGEON_GRAVEYARD_SM;
            map->overlay[e->y][e->x] = 0;
        }
    }

    // Roads before trails, on purpose: a trail that reaches a road joins it
    // (route_network branches off track of either kind), and a side track
    // branches off the main road, not the main road off a side track. Only the
    // order changed; the moat below is still the last thing to write tiles.
    GEN_STAGE(map, "before Landmarks");
    // --- Landmarks: small places out in the country, each with one cache ---
    //
    // What fills the ground between the dungeons and the settlements: about
    // one to every LM_CELL tiles each way, so there is something to come upon
    // every half minute of walking. After the entrances, which they keep
    // clear of, and before the roads and the props: a landmark is entrance
    // art, so a road goes round it and the props keep off it.
    //
    // A site is the block's every drawn cell, and the row of ground in front
    // of it to come at the cache from, on bare dry ground of one kind, off
    // the hills, outside the towns and the start's ring. One try after
    // another in each cell of a grid, the same every time the seed is: a
    // landmark's index is its bit in the save.
    {
        const int LM_CELL = 90, LM_TRIES = 6, LM_APART = 40, LM_FROM_ENTRANCE = 10, LM_FROM_TOWN = 4, LM_SHORE = 5,
                  LM_SAME_APART = 300;      // tiles between two of the same design, where the ground has enough kinds
        const int kinds = (int)(sizeof LANDMARK_KINDS / sizeof *LANDMARK_KINDS);
        map->num_landmarks = 0;
        auto ground_at = [&](int x, int y) -> int {
            int t = map->tiles[y][x];
            if (t == TILE_SAND || t == TILE_GRASS || t == TILE_MEADOW)    // a shore: land with sea, river or pond a few tiles off
                for (int j = -LM_SHORE; j <= LM_SHORE; j++)
                    for (int i = -LM_SHORE; i <= LM_SHORE; i++)
                        if (in_bounds(x + i, y + j) && (map->tiles[y + j][x + i] == TILE_WATER || map->tiles[y + j][x + i] == TILE_RIVER
                                                       || map->tiles[y + j][x + i] == TILE_POND)) return LM_COAST;
            if (t == TILE_GRASS || t == TILE_MEADOW) return biome_of(map, x, y) == TILE_TREE ? LM_FOREST : LM_GRASS;
            return t == TILE_SAND ? LM_SAND : t == TILE_SNOW ? LM_SNOW : t == TILE_WASTELAND ? LM_WASTE : -1;
        };
        // A tree is no bar -- a forest has hardly a bare tile -- it is felled
        // when the landmark is laid (tree_at).
        auto tree_at = [&](int x, int y) {
            return in_bounds(x, y) && (map->overlay[y][x] == TILE_TREE || map->overlay[y][x] == TILE_DEAD_TREE);
        };
        auto bare = [&](int x, int y, int tile) {
            return x >= ix0 && x < ix1 && y >= iy0 && y < iy1 && map->tiles[y][x] == tile
                && (map->overlay[y][x] == 0 || tree_at(x, y)) && map->route[y][x] == ROUTE_NONE     // not on a village's gate road, laid before
                && !s_cliff_elev[y][x] && !tilemap_face_at(x, y) && overlay_site_dry(map, x, y)
                && !settled_at(map, x, y);
        };
        auto fits = [&](const LandmarkKind& k, const EntranceArt& a, int x, int y) {
            if (x < ix0 || y < iy0 || x + k.w >= ix1 || y + k.h + 1 >= iy1) return false;
            const int tile = map->tiles[y + k.h - 1][x];
            for (int cy = 0; cy < k.h; cy++)
                for (int cx = 0; cx < k.w; cx++)
                    if ((a.has(cx, cy) || (cx == k.cache_x && cy == k.cache_y)) && !bare(x + cx, y + cy, tile)) return false;
            for (int cx = -1; cx <= k.w; cx++)
                if (!bare(x + cx, y + k.h, tile)) return false;
            int ddx = x - cx, ddy = y - cy;
            if (ddx * ddx + ddy * ddy <= (hw + 8) * (hw + 8)) return false;
            for (const TownPlacement& t : map->towns) {
                int x0, y0, x1, y1;
                town_box(t, &x0, &y0, &x1, &y1);
                if (t.x >= 0 && x + k.w + LM_FROM_TOWN > x0 && x - LM_FROM_TOWN < x1
                             && y + k.h + LM_FROM_TOWN > y0 && y - LM_FROM_TOWN < y1) return false;
            }
            for (int i = 0; i < map->num_dungeon_entrances; i++)
                if (abs(map->dungeon_entrances[i].x - x) < LM_FROM_ENTRANCE &&
                    abs(map->dungeon_entrances[i].y - y) < LM_FROM_ENTRANCE) return false;
            for (int i = 0; i < map->num_landmarks; i++)
                if (abs(map->landmarks[i].x - x) < LM_APART && abs(map->landmarks[i].y - y) < LM_APART) return false;
            return true;
        };
        const float max_dist = sqrtf((float)(MAP_WIDTH / 2) * (MAP_WIDTH / 2) + (float)(MAP_HEIGHT / 2) * (MAP_HEIGHT / 2));
        for (int gy = 0; gy * LM_CELL < MAP_HEIGHT && !s_gen_cancel; gy++)
            for (int gx = 0; gx * LM_CELL < MAP_WIDTH; gx++)
                for (int t = 0; t < LM_TRIES && map->num_landmarks < MAX_LANDMARKS; t++) {
                    int x = gx * LM_CELL + tile_noise(gx * LM_TRIES + t, gy, (int)seed ^ 0x1A4D01) % LM_CELL;
                    int y = gy * LM_CELL + tile_noise(gx * LM_TRIES + t, gy, (int)seed ^ 0x1A4D02) % LM_CELL;
                    if (x < ix0 || y < iy0 || x >= ix1 || y >= iy1) continue;
                    const int ground = ground_at(x, y);
                    // One of the kinds that stand on this ground, by the site's own roll -- but not
                    // one already standing within LM_SAME_APART, so a design comes round again only
                    // after a walk (2026-12-20: sixty designs, repeats spread out). With every kind
                    // of the ground that near, the one whose nearest copy is farthest.
                    long nearest_of[64];
                    int of_ground = 0, kind = -1;
                    for (int k = 0; k < kinds && k < 64; k++) { nearest_of[k] = LONG_MAX; of_ground += LANDMARK_KINDS[k].ground == ground; }
                    if (!of_ground) continue;
                    for (int i = 0; i < map->num_landmarks; i++) {
                        const LandmarkPlacement& o = map->landmarks[i];
                        if (o.kind >= 64 || LANDMARK_KINDS[o.kind].ground != ground) continue;
                        const long ddx = wrap_dx(o.x - x), ddy = wrap_dy(o.y - y), d = ddx * ddx + ddy * ddy;
                        if (d < nearest_of[o.kind]) nearest_of[o.kind] = d;
                    }
                    int free_kinds = 0, farthest = -1;
                    for (int k = 0; k < kinds && k < 64; k++) {
                        if (LANDMARK_KINDS[k].ground != ground) continue;
                        if (nearest_of[k] >= (long)LM_SAME_APART * LM_SAME_APART) free_kinds++;
                        if (farthest < 0 || nearest_of[k] > nearest_of[farthest]) farthest = k;
                    }
                    if (free_kinds) {
                        int pick = tile_noise(x, y, (int)seed ^ 0x1A4D03) % free_kinds;
                        for (int k = 0; k < kinds && k < 64 && kind < 0; k++)
                            if (LANDMARK_KINDS[k].ground == ground && nearest_of[k] >= (long)LM_SAME_APART * LM_SAME_APART && pick-- == 0) kind = k;
                    } else {
                        kind = farthest;
                    }
                    const LandmarkKind& k = LANDMARK_KINDS[kind];
                    const EntranceArt* a = nullptr;
                    for (const EntranceArt& e : ENTRANCE_ART)
                        if (e.type == TOWN_HOUSE && e.col == k.col && e.row == k.row) a = &e;
                    if (!a || !fits(k, *a, x, y - k.h + 1)) continue;
                    y -= k.h - 1;                           // (x, y) was its bottom left; the block's top left from here
                    const int n = map->num_landmarks;
                    const bool opened = (s_landmark_opened[n / 8] >> (n % 8)) & 1;
                    for (int j = 0; j <= k.h + 1; j++)      // the trees on its ground and in front, and a row more: a crown is drawn a tile up
                        for (int i = -1; i <= k.w; i++)
                            if (tree_at(x + i, y + j)) map->overlay[y + j][x + i] = 0;
                    lay_art_block(map, k.col, k.row, k.w, k.h, x, y);
                    map->overlay[y + k.cache_y][x + k.cache_x] = opened ? CHEST_OPEN_CELL : CHEST_CELL;
                    float fdx = (float)(x - MAP_WIDTH / 2), fdy = (float)(y - MAP_HEIGHT / 2);
                    map->landmarks[n] = { (short)x, (short)y, (unsigned char)kind,
                                          (unsigned char)(255.0f * sqrtf(fdx * fdx + fdy * fdy) / max_dist * 0.5f) };
                    map->num_landmarks = n + 1;
                    break;
                }

        // ── Boss sites ──
        // Where the story's bosses stand (include/story.h STORY_BOSSES, one
        // row each; src/story.cpp draws them and starts their fights). Each is
        // laid on a patch of its ground -- the landmarks' grounds, the same
        // bare() test -- at least its distance out from the start, apart from
        // towns, entrances, landmarks and each other, by seeded rolls as the
        // landmarks are, so a seed always lays the same world. No site for the
        // sea boss (49, reached by boat) or the swarm (in the cave); Anaye's is
        // the starter cave's mouth.
        {
            struct Rule { int ground, min_tiles; };
            static const Rule RULES[BOSS_SITE_COUNT] = {
                { LM_GRASS, 350 }, { LM_SAND, 500 }, { -1, 0 }, { LM_SAND, 600 },   // 06 23 49 30
                { LM_SNOW, 500 }, { LM_COAST, 300 }, { LM_FOREST, 300 },             // 52 44 98
                { -1, 0 }, { -1, 0 } };                                              // 34 100
            const int SITE_W = 7, SITE_H = 5, SITE_FROM_TOWN = 8, SITE_FROM_ENTRANCE = 8, SITE_FROM_LANDMARK = 6, SITE_APART = 120;
            for (int i = 0; i < BOSS_SITE_COUNT; i++) map->boss_sites[i] = { -1, -1 };
            map->boss_sites[7] = { DNG_FIXED_CAVE_X, DNG_FIXED_CAVE_Y };   // Anaye, at the mouth
            auto site_fits = [&](int i, int x, int y, int min_tiles) {
                if (x - SITE_W / 2 < ix0 || x + SITE_W / 2 >= ix1 || y - SITE_H + 1 < iy0 || y + 1 >= iy1) return false;
                if (ground_at(x, y) != RULES[i].ground) return false;
                const int tile = map->tiles[y][x];
                for (int cy = y - SITE_H + 1; cy <= y; cy++)
                    for (int cx = x - SITE_W / 2; cx <= x + SITE_W / 2; cx++)
                        if (!bare(cx, cy, tile) || !tilemap_is_walkable(map, cx, cy)) return false;
                int sdx = wrap_dx(x - MAP_WIDTH / 2), sdy = wrap_dy(y - MAP_HEIGHT / 2);
                if (sdx * sdx + sdy * sdy < min_tiles * min_tiles) return false;
                for (const TownPlacement& t : map->towns) {
                    int x0, y0, x1, y1;
                    town_box(t, &x0, &y0, &x1, &y1);
                    if (t.x >= 0 && x + SITE_FROM_TOWN > x0 && x - SITE_FROM_TOWN < x1
                                 && y + SITE_FROM_TOWN > y0 && y - SITE_FROM_TOWN < y1) return false;
                }
                for (int e = 0; e < map->num_dungeon_entrances; e++)
                    if (abs(map->dungeon_entrances[e].x - x) < SITE_FROM_ENTRANCE &&
                        abs(map->dungeon_entrances[e].y - y) < SITE_FROM_ENTRANCE) return false;
                for (int l = 0; l < map->num_landmarks; l++)
                    if (abs(map->landmarks[l].x - x) < SITE_FROM_LANDMARK && abs(map->landmarks[l].y - y) < SITE_FROM_LANDMARK) return false;
                for (int j = 0; j < BOSS_SITE_COUNT; j++)
                    if (j != 7 && map->boss_sites[j].x >= 0 && abs(wrap_dx(map->boss_sites[j].x - x)) < SITE_APART
                                                             && abs(wrap_dy(map->boss_sites[j].y - y)) < SITE_APART) return false;
                return true;
            };
            // The sea boss (49, row 2): out on the ocean off the wharf's tip, as
            // far as a patch of open sea allows at 80, 60 or 40 tiles.
            if (map->wharf_tip.x >= 0) {
                static const int SEA_DX[4] = { -1, 1, 0, 0 }, SEA_DY[4] = { 0, 0, -1, 1 };
                const int side = map->ocean_side & 3;
                for (int out : { 80, 60, 40 }) {
                    int x = map->wharf_tip.x + SEA_DX[side] * out, y = map->wharf_tip.y + SEA_DY[side] * out;
                    bool open = in_world(&x, &y);
                    for (int cy = y - SITE_H + 1; cy <= y + 1 && open; cy++)
                        for (int cx = x - SITE_W / 2; cx <= x + SITE_W / 2 && open; cx++) {
                            int wx = cx, wy = cy;
                            open = in_world(&wx, &wy) && map->tiles[wy][wx] == TILE_WATER && map->overlay[wy][wx] == 0;
                        }
                    if (open) { map->boss_sites[2] = { (short)x, (short)y }; break; }
                }
            }
            // The worm (23, row 1): within reach of a sand village, whose people
            // set the errand that leads to it (src/story.cpp, the worm's errand) --
            // rolled round the sand villages first, the open rule below if none fits.
            {
                const int NEAR_VILLAGE = 150;
                int sand[15], ns = 0;
                for (int v = 0; v < map->num_villages; v++)
                    if (map->villages[v].biome == TILE_SAND || map->villages[v].ground == TILE_SAND) sand[ns++] = v;
                for (int pass = 0; pass < 4 && ns > 0 && map->boss_sites[1].x < 0 && !s_gen_cancel; pass++)
                    for (int t = 0; t < 40000 && map->boss_sites[1].x < 0; t++) {
                        const VillagePlacement& v = map->villages[sand[t % ns]];
                        int ox = tile_noise(t, 1, (int)seed ^ 0xB0553) % (2 * NEAR_VILLAGE + 1) - NEAR_VILLAGE;
                        int oy = tile_noise(t, 1, (int)seed ^ 0xB0554) % (2 * NEAR_VILLAGE + 1) - NEAR_VILLAGE;
                        if (ox * ox + oy * oy > NEAR_VILLAGE * NEAR_VILLAGE) continue;
                        int x = v.x + 15 + ox, y = v.y + 15 + oy;
                        if (!in_world(&x, &y) || !site_fits(1, x, y, RULES[1].min_tiles >> pass)) continue;
                        for (int cy = y - SITE_H + 1; cy <= y; cy++)
                            for (int cx = x - SITE_W / 2; cx <= x + SITE_W / 2; cx++)
                                if (tree_at(cx, cy)) map->overlay[cy][cx] = 0;
                        map->boss_sites[1] = { (short)x, (short)y };
                    }
            }
            for (int i = 0; i < BOSS_SITE_COUNT && !s_gen_cancel; i++) {
                if (RULES[i].ground < 0 || map->boss_sites[i].x >= 0) continue;
                // the distance eased by halves if no such ground lies that far out
                for (int pass = 0; pass < 4 && map->boss_sites[i].x < 0; pass++)
                    for (int t = 0; t < 40000 && map->boss_sites[i].x < 0; t++) {
                        int x = tile_noise(t, i, (int)seed ^ 0xB0551) % MAP_WIDTH;
                        int y = tile_noise(t, i, (int)seed ^ 0xB0552) % MAP_HEIGHT;
                        if (!site_fits(i, x, y, RULES[i].min_tiles >> pass)) continue;
                        for (int cy = y - SITE_H + 1; cy <= y; cy++)          // its trees felled, as a landmark's are
                            for (int cx = x - SITE_W / 2; cx <= x + SITE_W / 2; cx++)
                                if (tree_at(cx, cy)) map->overlay[cy][cx] = 0;
                        map->boss_sites[i] = { (short)x, (short)y };
                    }
            }
        }
    }

    GEN_STAGE(map, "before Roads");
    s_bridges_laid = s_bridges_short = 0;
    // --- Roads between the settlements ---
    //
    // The world is not short of things to find — a cave or a dungeon lies within
    // sixty tiles of anywhere — but nothing lay *between* them, so the fourteen
    // settlements outside the start sat alone on open ground with nothing
    // relating one to another and the place read as items scattered on a
    // field. A road gives travel a direction to follow and takes the player
    // past what they would otherwise walk by.
    //
    // Same router as the dungeon trails: a spanning tree over the settlements,
    // each edge a shortest path that goes round the mountains and bridges the
    // water, then worn into a track rather than ruled as a line.
    //
    // Town 0 is left out of that tree on purpose. It sits on the hub at map
    // centre, ringed by TILE_HUB out to MOAT_REACH, and that ring is not open
    // ground or bridgeable water to road_region/road_gap below — no route can
    // land on it or cross it. Leaving it out of the node list as well means no
    // edge is even aimed at it, so no road runs up to the ring and stops; the
    // starting island and the water around it stay untouched by the network,
    // not just unreachable through it.
    //
    // Since 2026-12-16 these are the country roads, the one kind of track
    // (the user: "they should just be all under one catagory. country roads.
    // and they should all follow how roads are drawn and formed"): the
    // dungeons and unique places the trails used to reach are nodes of the
    // same network, and the lanes to barns and camps (after the props, below)
    // keep these rules too.
    // A road wants less clearance from the edge of its region than a trail
    // does — the "region" here is all the open ground in the world, and its
    // border is the coast and the foot of every cliff, which is exactly
    // where a road has business going.
    const int ROAD_EDGE_CLEARANCE = 2;
    const int ROAD_ENDPOINT_FREE  = 24;   // settlements are wide; let it reach them
    // How far the search walks from a settlement's centre to find open
    // ground to start from. A town is 156 across, so its centre is 78 tiles
    // deep already. Kept generous rather than trimmed to that, since town 0
    // is the one settlement that would need more -- it sits behind its own
    // hub ring -- and it costs nothing to leave the margin sized for a
    // settlement this search will never actually be run on.
    const int ROAD_ANCHOR_SEARCH  = 120;
    // Ten is what a lava stream inside one wasteland needs. Rivers and lake
    // arms are wider than that, and this is the number that decides which
    // settlements are even in the same region: the flood joins ground across
    // a crossing it could build, so anything wider cuts the map in two and
    // the spanning tree is built over the pieces separately. At ten, four
    // seeds gave three to seven separate networks and settlements with no
    // road at all. This is how long a bridge may be, and therefore how much
    // water counts as passable.
    const int ROAD_BRIDGE_MAX = 24;
    // Ground a route must cover between one crossing and the next. Scaling
    // it with the longer span looked right and measured worse -- at ten,
    // two seeds of twenty-two grew a fused deck instead of one, because the
    // cooldown only governs one route's own crossings and what actually
    // fuses is two different roads reaching the same water beside each
    // other. Where three roads meet at a crossing their decks still merge
    // into a slab; it reads as a wide bridge head rather than a fault, and
    // narrowing it would mean refusing deck tiles a road needs to land on.
    const int ROAD_BRIDGE_GAP = 4;
    if (!s_gen_cancel) {

        const CastlePlacement& citadel2 = map->castles[2];
        int mcx = citadel2.x + CASTLE_W / 2, mcy = citadel2.y + CASTLE_H / 2;
        auto road_forbidden = [&](int x, int y) {
            if (citadel2.x < 0) return false;
            int dx = wrap_dx(x - mcx), dy = wrap_dy(y - mcy);
            return dx*dx + dy*dy <= MOAT_REACH * MOAT_REACH;
        };
        // Water is the gap a road bridges, and the void too since the
        // wasteland's rivers became void (2026-10-27): a void river some 13
        // wide would cut the roads apart, wider than a trail spans. Never the
        // citadel's ring (road_forbidden). Over the void the deck is a causeway.
        auto road_gap = [&](int x, int y) {
            int t = map->tiles[y][x];
            return t == TILE_WATER || t == TILE_RIVER || t == TILE_ROAD_BRIDGE
                || ((t == TILE_LAVA || t == TILE_WASTE_BRIDGE) && !road_forbidden(x, y));
        };
        auto road_raw_gap = [&](int x, int y) {
            int t = map->tiles[y][x];
            return t == TILE_WATER || t == TILE_RIVER || (t == TILE_LAVA && !road_forbidden(x, y));
        };
        // Ground a road may run on: open country, and nothing that is already
        // something. Cliffs are excluded outright — a road cannot climb a wall,
        // and a plateau is only enterable from its north side.
        // A town's ground is its own -- its green, its woods, the grass round
        // its houses -- and a road comes to it, not through it.
        auto in_town = [&](int x, int y) {
            for (const TownPlacement& t : map->towns) {
                int x0, y0, x1, y1;
                town_box(t, &x0, &y0, &x1, &y1);
                if (t.x >= 0 && x >= x0 && x < x1 && y >= y0 && y < y1) return true;
            }
            return false;
        };
        // The start island and its ring of water keep clear of every road
        // (the user, of the trails: "make sure starting island doesnt have any
        // of these trails going through them"), out to hw + 15.
        auto on_start_island = [&](int x, int y) {
            const int ISLAND_KEEP = hw + 15;
            int ix = wrap_dx(x - cx), iy = wrap_dy(y - cy);
            return ix * ix + iy * iy <= ISLAND_KEEP * ISLAND_KEEP;
        };
        auto road_region = [&](int x, int y) {
            int t = map->tiles[y][x];
            if (t != TILE_GRASS && t != TILE_MEADOW && t != TILE_SAND &&
                t != TILE_SNOW  && t != TILE_WASTELAND &&
                map->route[y][x] != ROUTE_ROAD) return false;
            if (in_town(x, y) || settled_at(map, x, y)) return false;
            if (s_cliff_elev[y][x] || tilemap_face_at(x, y)) return false;
            if (entrance_art_role(map->overlay[y][x]) != ART_NONE || is_yard_wall(map->overlay[y][x])) return false;
            return !on_start_island(x, y);
        };
        // The route stays off the faces (road_region), but the stroke is
        // three wide and its outer tiles land wherever the brush puts them --
        // under a wall, if the route runs a tile from one. Not there.
        auto road_paint_over = [&](int x, int y) {
            int t = map->tiles[y][x];
            if (tilemap_face_at(x, y) || in_town(x, y) || settled_at(map, x, y) || on_start_island(x, y)) return false;
            if (entrance_art_role(map->overlay[y][x]) != ART_NONE || is_yard_wall(map->overlay[y][x])) return false;
            return t == TILE_GRASS || t == TILE_MEADOW || t == TILE_SAND ||
                   t == TILE_SNOW  || t == TILE_WASTELAND;
        };

        // A town with streets is come to by its gate (town_gate): a run of
        // road is laid straight out from it along the street's two rows, as
        // far as the ground lets it, and the far end of that is what the
        // network joins -- so a road meets the street end on, whichever way
        // it came.
        //
        // The rest are aimed at the middle. There is nothing better to aim
        // at: every village blueprint is empty, so they
        // stamp a placeholder block and no interior. The anchor search then
        // walks out to the nearest open ground, which is the block's edge —
        // which is where a road should stop anyway.
        //
        // Town 0 starts the loop at 1, not 0: see the note above the router
        // call for why the starting island is not a node here.
        std::vector<std::pair<int,int>> places;
        for (int i = 1; i < 3; i++) {
            if (map->towns[i].x < 0) continue;
            int gx, gy, gdir;
            if (!town_gate(map, i, map->towns[i].x, map->towns[i].y, &gx, &gy, &gdir)) {
                places.push_back({ map->towns[i].x + TOWN_W / 2,
                                   map->towns[i].y + TOWN_H / 2 });
                continue;
            }
            int end = gx;
            for (int k = 0; k < TOWN_GATE_RUN; k++) {
                int x = gx + k * gdir;
                if (!in_bounds(x, gy) || !road_paint_over(x, gy) || !road_paint_over(x, gy + 1)) break;
                for (int row = 0; row < 2; row++) {
                    map->route[gy + row][x]   = ROUTE_ROAD;
                    map->overlay[gy + row][x] = 0;
                }
                end = x;
            }
            places.push_back({ end, gy });
        }
        // a village at its gate: the end of the run of road out of its lane (stamp_village)
        for (int i = 0; i < map->num_villages; i++)
            places.push_back({ map->villages[i].gx, map->villages[i].gy });

        // Only entrances a trail can deliver the player to: ones with level,
        // walkable ground against their footprint (a cave's mouths on top of a
        // storey cannot be reached from the ground). The tile found is where
        // the trail is aimed, the approach: the south row first, as a wall
        // mouth is entered from the south.
        // Each side from its middle out, so the road comes to the door in the
        // middle of a pyramid's front and not to the yard's corner (the user's
        // feedback, 2026-12-17). `dir` is the way out of that side, for the
        // road's designed approach (route_network's node_entry).
        auto on_ground = [&](const DungeonEntrance& e, int& ax, int& ay, int& dir) {
            static const int SIDE_DIR[4] = { 2, 6, 4, 0 };   // south, north, west, east
            int s = e.size + 1;
            for (int side = 0; side < 4; side++) {
                for (int kk = 0; kk <= s + 1; kk++) {
                    const int mid = (s - 1) / 2;
                    const int k = mid + ((kk & 1) ? -(kk + 1) / 2 : kk / 2);
                    if (k < -1 || k > s) continue;
                    int dx, dy;
                    if (side < 2) { dy = side == 0 ? s : -1; dx = k; }
                    else          { dx = side == 2 ? -1 : s; dy = k; if (k < 0 || k >= s) continue; }
                    int nx = e.x + dx, ny = e.y + dy;
                    if (!in_world(&nx, &ny)) continue;
                    if (s_cliff_elev[ny][nx] || tilemap_face_at(nx, ny)) continue;
                    if (!tilemap_is_walkable(map, nx, ny)) continue;
                    ax = nx; ay = ny; dir = SIDE_DIR[side];
                    return true;
                }
            }
            return false;
        };
        auto trailed = [](int type) {
            return type == DUNGEON_ENT_GRAVEYARD_SM || type == DUNGEON_ENT_GRAVEYARD_LG
                || type == DUNGEON_ENT_CATACOMBS    || type == DUNGEON_ENT_RUINS
                || type == DUNGEON_ENT_STONEHENGE   || type == DUNGEON_ENT_PYRAMID
                || type == DUNGEON_ENT_OASIS;
        };

        // Every trailed dungeon's approach: where its trail is aimed.
        struct Cand { int ax, ay; bool taken; int8_t dir; int yard = -1, w = -1; };   // yard: its entrance, gate w
        std::vector<Cand> cands;
        for (int i = 0; i < map->num_dungeon_entrances; i++) {
            const DungeonEntrance& e = map->dungeon_entrances[i];
            if (!trailed(e.type)) continue;
            int ax, ay, dir = 2;
            if (e.type == DUNGEON_ENT_GRAVEYARD_LG || e.type == DUNGEON_ENT_CATACOMBS) {
                // A yard is closed but for its gates (yard_gate): its
                // candidates, of which the waves take the one nearest the
                // roads, a road to the end of its road out from the way it
                // leaves; the rest are shut (shut_gate, below).
                if (e.yard_gates & GATE_BARE) continue;
                for (int w = 0; w < 3; w++) {
                    if (!(e.yard_gates & (1 << w))) continue;
                    YardGate g;
                    yard_gate(e.type, e.x, e.y, w, &g);
                    int gx = g.ax, gy = g.ay;
                    if (in_world(&gx, &gy)) cands.push_back({ gx, gy, false, g.dir, i, w });
                }
                continue;
            } else if (!on_ground(e, ax, ay, dir)) continue;
            cands.push_back({ ax, ay, false, (int8_t)dir });
        }
        // and the unique places people go to (include/poi.h): the trail comes to the middle
        // of the south side, outside its ground. The rest are stumbled on.
        for (int i = 0; i < POI_COUNT; i++)
            if (map->pois[i].laid && POIS[i].trail)
                cands.push_back({ map->pois[i].x + POIS[i].w / 2, map->pois[i].y + POIS[i].h, false, 2 });

        // Which get one, and in what order: outward from the roads in waves
        // (the user, 2026-11-09: "should be more expansive, so far they seem
        // to only connect to the dungeons closest to the roads" -- about two
        // thirds of them, the remotest left to be found). Wave 0 is every
        // dungeon within a trail's length of a road, over ground a trail may
        // take; each wave after is every dungeon within a trail's length of
        // one the wave before took, whose trail it will branch off. Searched
        // one wave at a time from that wave's sources only, out to the
        // longest trail, so a wave costs the ground round its sources. Nearest
        // first within a wave. COUNTRY_WAVES is how far out that goes.
        const int COUNTRY_WAVES = 4;      // as the trails had it: about two thirds of these places
        const int COUNTRY_MAX_LEN = 320;  // tiles a wave reaches out (TRAIL_REACH 240 + a third)
        const int ANCHOR_SEARCH = 8;      // round a place, for the wave that reached it
        std::vector<std::pair<int,int>> nodes;   // added to places below
        std::vector<int8_t> node_dirs;           // and each one's way in
        int wave_n[8] = { 0 };
        {
            const int DX4[4] = {1,-1,0,0}, DY4[4] = {0,0,1,-1};
            std::vector<uint16_t> dist((size_t)MAP_WIDTH * MAP_HEIGHT, 0xFFFF);
            std::vector<int> q, src;
            for (const auto& pl : places) {                // wave 0 from the towns' and villages' gates
                int px = pl.first, py = pl.second;
                if (in_world(&px, &py)) src.push_back(py * MAP_WIDTH + px);
            }
            for (int wave = 0; wave < COUNTRY_WAVES && !src.empty(); wave++) {
                q.clear();
                for (int t : src) if (dist[t] != 0) { dist[t] = 0; q.push_back(t); }
                for (size_t h = 0; h < q.size(); h++) {
                    int qx = q[h] % MAP_WIDTH, qy = q[h] / MAP_WIDTH, d = dist[q[h]];
                    if (d >= COUNTRY_MAX_LEN) continue;
                    for (int k = 0; k < 4; k++) {
                        int nx = qx + DX4[k], ny = qy + DY4[k];
                        if (!in_world(&nx, &ny)) continue;
                        size_t ni = (size_t)ny * MAP_WIDTH + nx;
                        if (dist[ni] != 0xFFFF) continue;
                        if (!road_region(nx, ny) && !(road_gap(nx, ny) && !road_forbidden(nx, ny))) continue;
                        dist[ni] = (uint16_t)(d + 1);
                        q.push_back((int)ni);
                    }
                }
                std::vector<std::pair<int,int>> took;          // distance, candidate
                for (size_t c = 0; c < cands.size(); c++) {
                    if (cands[c].taken) continue;
                    int best = 0xFFFF;
                    for (int dy = -ANCHOR_SEARCH; dy <= ANCHOR_SEARCH; dy++)
                        for (int dx = -ANCHOR_SEARCH; dx <= ANCHOR_SEARCH; dx++) {
                            int nx = cands[c].ax + dx, ny = cands[c].ay + dy;
                            if (in_world(&nx, &ny) && dist[(size_t)ny * MAP_WIDTH + nx] < best) best = dist[(size_t)ny * MAP_WIDTH + nx];
                        }
                    if (best != 0xFFFF) took.push_back({ best, (int)c });
                }
                for (int t : q) dist[t] = 0xFFFF;               // the next wave searches afresh
                std::stable_sort(took.begin(), took.end(),
                                 [](const std::pair<int,int>& a, const std::pair<int,int>& b) { return a.first < b.first; });
                src.clear();
                const size_t n0 = nodes.size();
                for (const auto& t : took) {
                    Cand& c = cands[t.second];
                    if (c.taken) continue;                     // a yard's other gate, nearer, went first
                    c.taken = true;
                    src.push_back(c.ay * MAP_WIDTH + c.ax);
                    if (c.yard >= 0) {                         // a yard: a wave's source, but no node (below)
                        for (Cand& o : cands) if (o.yard == c.yard) o.taken = true;
                        continue;
                    }
                    nodes.push_back({ c.ax, c.ay });
                    node_dirs.push_back(c.dir);
                }
                wave_n[wave] = (int)(nodes.size() - n0);
            }
        }
        if (getenv("ROUTE_STATS"))
            fprintf(stderr, "country road places: %d dungeons and unique places, waves %d %d %d %d\n",
                    (int)cands.size(), wave_n[0], wave_n[1], wave_n[2], wave_n[3]);
        // A yard is no place a road passes through, only one it goes to: its
        // gate is the end of a branch (the user, 2026-12-18: a trail should
        // not "wrap around a graveyard just to enter on the opposite side").
        // So every yard's candidate gates are walled up while the network is
        // laid; then each yard opens the one whose road out ends nearest the
        // network, and a branch is laid to it from the nearest road, as the
        // lanes are. A yard no branch reaches gets a bare opening at the end
        // (open_remote_yards). A candidate an earlier road already runs into
        // stays: that is the yard's gate.
        std::unordered_map<int, int> yard_cand;                  // entrance -> its candidate gates
        std::vector<int> yard_fixed(map->num_dungeon_entrances, -1);
        for (int i = 0; i < map->num_dungeon_entrances; i++) {
            DungeonEntrance* e = &map->dungeon_entrances[i];
            if (e->type != DUNGEON_ENT_GRAVEYARD_LG && e->type != DUNGEON_ENT_CATACOMBS) continue;
            if (e->yard_gates & GATE_BARE) continue;
            const int cand = e->yard_gates & 7;
            if (!cand) continue;
            yard_cand[i] = cand;
            for (int w = 0; w < 3; w++)
                if ((cand & (1 << w)) && yard_fixed[i] < 0 && stub_joined(map, e, w)) yard_fixed[i] = w;
            for (int w = 0; w < 3; w++)
                if ((cand & (1 << w)) && w != yard_fixed[i]) shut_gate(map, e, w);
        }
        // The ring road round the starting island (the user, 2026-12-21: "a
        // road ring close to the shore ring all the way around and branching
        // paths from there that connect. therefore the first thing the player
        // sees after starting island is the path"). RING_N points on a circle
        // just past the island's keep, each moved to the nearest ground a road
        // may take, join the network as places (last, after the dungeons):
        // neighbours are each other's nearest, so the spanning tree runs round
        // the ring and the roads out branch from it. They get their planned
        // edges but no retries (route_network's no_retry_from): a point in a
        // wedge of ground between the island's water and two rivers is never
        // joined, and the retries searched the whole map for it some two
        // hundred times (seed 463). A point with no ground near it (a lake, a
        // cliff) is left out.
        const int RING_N = 16, RING_R = hw + 15 + 6;
        std::vector<std::pair<int,int>> ring;
        // A river's mouth on the island's water opens wide: its banks are
        // taken BANK_OUT tiles further out, where it has narrowed to a bridge.
        const int BANK_OUT = 10;
        auto ring_snap = [&](float a, int* ox, int* oy, int out = 0) {   // the ground a road may take nearest the ring at angle a
            const int ix = cx + (int)lroundf(cosf(a) * (RING_R + out)), iy = cy + (int)lroundf(sinf(a) * (RING_R + out));
            int bx = -1, by = -1, best = 1 << 30;
            for (int dy = -10; dy <= 10; dy++)
                for (int dx = -10; dx <= 10; dx++) {
                    int x = ix + dx, y = iy + dy;
                    if (!in_world(&x, &y) || !road_region(x, y)) continue;
                    int rx = wrap_dx(x - cx), ry = wrap_dy(y - cy);
                    if (rx * rx + ry * ry < (RING_R - 3) * (RING_R - 3)) continue;   // never in toward the island
                    int d = dx * dx + dy * dy;
                    if (d < best) { best = d; bx = x; by = y; }
                }
            *ox = bx; *oy = by;
            return bx >= 0;
        };
        // Every river the ring crosses (it leaves the island's water and runs
        // out across the circle) gets a point on each bank, a few tiles back
        // from the water: each other's nearest, so the network bridges them.
        // Then the even points, where no bank point is near.
        {
            const int STEPS = 1440;                       // a quarter of a degree
            std::vector<uint8_t> wet(STEPS);
            for (int k = 0; k < STEPS; k++) {
                const float a = (float)k * 6.2831853f / STEPS;
                int x = cx + (int)lroundf(cosf(a) * (RING_R + BANK_OUT)), y = cy + (int)lroundf(sinf(a) * (RING_R + BANK_OUT));
                wet[k] = in_world(&x, &y) && road_gap(x, y);
            }
            int k0 = 0;
            while (k0 < STEPS && wet[k0]) k0++;              // start on dry ground
            const int BANK_BACK = 4 * 4;                   // ~ four tiles back from the water, in steps
            std::vector<float> banks;
            for (int j = 0; j < STEPS && k0 < STEPS; j++) {
                int k = (k0 + j) % STEPS, kn = (k + 1) % STEPS;
                if (!wet[k] && wet[kn]) banks.push_back((float)((k - BANK_BACK + STEPS) % STEPS));   // the near bank
                if (wet[k] && !wet[kn]) banks.push_back((float)((kn + BANK_BACK) % STEPS));         // the far bank
            }
            for (float b : banks) {
                int x, y;
                if (ring_snap(b * 6.2831853f / STEPS, &x, &y, BANK_OUT)) ring.push_back({ x, y });
            }
            for (int k = 0; k < RING_N; k++) {
                const float a = (float)k * 6.2831853f / RING_N;
                bool near_bank = false;
                for (float b : banks) {
                    float d = fabsf(b * 6.2831853f / STEPS - a);
                    d = fminf(d, 6.2831853f - d);
                    if (d * RING_R < 14.0f) near_bank = true;
                }
                int x, y;
                if (!near_bank && ring_snap(a, &x, &y)) ring.push_back({ x, y });
            }
            // round the circle in order, for the check of its links (RING_STATS)
            std::sort(ring.begin(), ring.end(), [&](const std::pair<int,int>& p, const std::pair<int,int>& q) {
                return atan2f((float)wrap_dy(p.second - cy), (float)wrap_dx(p.first - cx))
                     < atan2f((float)wrap_dy(q.second - cy), (float)wrap_dx(q.first - cx));
            });
        }
        // The towns' and villages' gates have their own straight run out; the
        // rest come in by a designed approach from their way in.
        std::vector<int8_t> entry(places.size(), -1);
        for (size_t i = 0; i < nodes.size(); i++) { places.push_back(nodes[i]); entry.push_back(node_dirs[i]); }
        const int ring_from = (int)places.size();      // the ring's points come last
        for (const auto& r : ring) { places.push_back(r); entry.push_back(-1); }

        std::vector<uint8_t> before((size_t)MAP_WIDTH * MAP_HEIGHT);
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++) before[(size_t)y * MAP_WIDTH + x] = map->route[y][x] != ROUTE_NONE;
        route_network(map, seed ^ 0x20AD5u, places,
                      road_region, road_gap, road_raw_gap, road_forbidden,
                      road_paint_over, road_paint_over,
                      ROUTE_ROAD, TILE_ROAD_BRIDGE,
                      ROAD_EDGE_CLEARANCE, ROAD_ENDPOINT_FREE, ROAD_ANCHOR_SEARCH,
                      ROAD_BRIDGE_MAX, ROAD_BRIDGE_GAP, true, 0, 4, &entry, ring_from);
        // How closed the ring came out (RING_STATS): neighbours joined by road
        // within its band, not the long way round. Where the spanning tree did
        // not bridge a river leaving the island's water, the ring has a gap;
        // routing each open pair on its own (2026-12-21) found the long way
        // round over roads already laid, or, kept to the band, never finished.
        if (getenv("RING_STATS")) {
            const int BAND_IN = RING_R - 8, BAND_OUT = RING_R + 40;
            auto in_band = [&](int x, int y) {
                int rx = wrap_dx(x - cx), ry = wrap_dy(y - cy), d2 = rx * rx + ry * ry;
                return d2 >= BAND_IN * BAND_IN && d2 <= BAND_OUT * BAND_OUT;
            };
            auto road_near = [&](int px, int py) {   // the road tile nearest a ring point, or -1
                for (int r = 0; r <= 8; r++)
                    for (int dy = -r; dy <= r; dy++)
                        for (int dx = -r; dx <= r; dx++) {
                            if (abs(dx) != r && abs(dy) != r) continue;
                            int x = px + dx, y = py + dy;
                            if (in_world(&x, &y) && map->route[y][x] == ROUTE_ROAD) return y * MAP_WIDTH + x;
                        }
                return -1;
            };
            const int DX8[8] = {1,-1,0,0,1,1,-1,-1}, DY8[8] = {0,0,1,-1,1,-1,1,-1};
            std::vector<uint8_t> seen((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
            std::vector<int> q;
            int ring_open = 0;
            // Joined: by road within the band, and not the long way round (no
            // more than three times as far as the two points are apart).
            std::vector<uint16_t> rdist((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
            auto joined = [&](const std::pair<int,int>& a, const std::pair<int,int>& b) {
                int sa = road_near(a.first, a.second), sb = road_near(b.first, b.second);
                if (sa < 0 || sb < 0) return false;
                const float ab = sqrtf((float)(wrap_dx(a.first - b.first) * wrap_dx(a.first - b.first)
                                             + wrap_dy(a.second - b.second) * wrap_dy(a.second - b.second)));
                const int far_ok = (int)(3.0f * ab) + 20;
                bool hit = false;
                q.clear(); q.push_back(sa); seen[sa] = 1; rdist[sa] = 0;
                for (size_t h = 0; h < q.size() && !hit; h++) {
                    if (q[h] == sb) { hit = true; break; }
                    if (rdist[q[h]] >= far_ok) continue;
                    int qx = q[h] % MAP_WIDTH, qy = q[h] / MAP_WIDTH;
                    for (int k = 0; k < 8; k++) {
                        int nx = qx + DX8[k], ny = qy + DY8[k];
                        if (!in_world(&nx, &ny)) continue;
                        int ni = ny * MAP_WIDTH + nx;
                        if (seen[ni] || (map->route[ny][nx] != ROUTE_ROAD && map->tiles[ny][nx] != TILE_ROAD_BRIDGE)) continue;
                        if (!in_band(nx, ny) && ni != sb) continue;
                        seen[ni] = 1; rdist[ni] = (uint16_t)(rdist[q[h]] + 1); q.push_back(ni);
                    }
                }
                for (int t : q) seen[t] = 0;
                return hit;
            };
            for (size_t i = 0; i < ring.size() && ring.size() >= 2; i++) {
                const auto& a = ring[i];
                const auto& b = ring[(i + 1) % ring.size()];
                if (joined(a, b)) continue;
                ring_open++;
                fprintf(stderr, "  ring link %d (%d,%d)-(%d,%d) open\n", (int)i, a.first, a.second, b.first, b.second);
            }
            fprintf(stderr, "island ring: %d points, %d links open\n", (int)ring.size(), ring_open);
        }
        // RING_PPM=out.ppm: the 340 tiles round the island, roads yellow, decks white,
        // the ring's points red (the ring's check, with RING_STATS).
        if (const char* pp = getenv("RING_PPM")) {
            FILE* f = fopen(pp, "wb");
            if (f) {
            const int S = 340; fprintf(f, "P6 %d %d 255\n", S, S);
            for (int y = 0; y < S; y++) for (int x = 0; x < S; x++) {
                int tx = cx - S/2 + x, ty = cy - S/2 + y; in_world(&tx, &ty);
                int t = map->tiles[ty][tx]; unsigned char c[3] = {60,120,60};
                if (t == TILE_WATER || t == TILE_RIVER || t == TILE_HUB) { c[0]=40;c[1]=60;c[2]=200; }
                if (s_cliff_elev[ty][tx]) { c[0]=120;c[1]=100;c[2]=80; }
                if (map->route[ty][tx] == ROUTE_ROAD) { c[0]=255;c[1]=200;c[2]=0; }
                if (t == TILE_ROAD_BRIDGE) { c[0]=255;c[1]=255;c[2]=255; }
                for (const auto& r : ring) if (abs(r.first - tx) <= 1 && abs(r.second - ty) <= 1) { c[0]=255;c[1]=0;c[2]=0; }
                fwrite(c, 1, 3, f);
            }
            fclose(f);
            }
        }
        std::vector<uint8_t> fresh((size_t)MAP_WIDTH * MAP_HEIGHT);
        for (size_t i = 0; i < fresh.size(); i++) fresh[i] = !before[i] && map->route[i / MAP_WIDTH][i % MAP_WIDTH] != ROUTE_NONE;
        fill_trail_holes(map, road_paint_over, fresh.data());

        // Each yard's gate: the candidate whose road out ends nearest a road,
        // walked over ground a road may take (so round the yard, not through it).
        const int YARD_REACH = 200;
        std::vector<std::pair<int,int>> ynodes;
        std::vector<int8_t> yentry;
        std::vector<std::pair<int,int>> ylist;                   // entrance, gate
        {
            std::vector<uint16_t> yd((size_t)MAP_WIDTH * MAP_HEIGHT, 0xFFFF);
            std::vector<int> yq;
            const int DX4[4] = {1,-1,0,0}, DY4[4] = {0,0,1,-1};
            for (int i = 0; i < map->num_dungeon_entrances; i++) {
                auto it = yard_cand.find(i);
                if (it == yard_cand.end()) continue;
                DungeonEntrance* e = &map->dungeon_entrances[i];
                if (yard_fixed[i] >= 0) { s_yard_gate_stats[0]++; continue; }
                int best = -1, best_d = INT_MAX;
                for (int w = 0; w < 3; w++) {
                    if (!(it->second & (1 << w))) continue;
                    YardGate g;
                    yard_gate(e->type, e->x, e->y, w, &g);
                    int sx0 = g.ax, sy0 = g.ay;
                    if (!in_world(&sx0, &sy0)) continue;
                    yq.clear();
                    yq.push_back(sy0 * MAP_WIDTH + sx0);
                    yd[yq[0]] = 0;
                    int found = INT_MAX;
                    for (size_t h = 0; h < yq.size() && found == INT_MAX; h++) {
                        const int qx = yq[h] % MAP_WIDTH, qy = yq[h] / MAP_WIDTH, d = yd[yq[h]];
                        if (map->route[qy][qx] != ROUTE_NONE) { found = d; break; }
                        if (d >= YARD_REACH) continue;
                        for (int k = 0; k < 4; k++) {
                            int nx = qx + DX4[k], ny = qy + DY4[k];
                            if (!in_world(&nx, &ny)) continue;
                            const size_t ni = (size_t)ny * MAP_WIDTH + nx;
                            if (yd[ni] != 0xFFFF) continue;
                            if (!road_region(nx, ny) && !(road_gap(nx, ny) && !road_forbidden(nx, ny))) continue;
                            yd[ni] = (uint16_t)(d + 1);
                            yq.push_back((int)ni);
                        }
                    }
                    for (int t : yq) yd[t] = 0xFFFF;
                    if (found < best_d) { best_d = found; best = w; }
                }
                if (best < 0) { s_remote_yards[i] = it->second; continue; }
                YardGate g;
                yard_gate(e->type, e->x, e->y, best, &g);
                ynodes.push_back({ g.ax, g.ay });
                yentry.push_back(g.dir);
                ylist.push_back({ i, best });
            }
        }
        // the branches, then the gates' roads out to them
        std::vector<uint8_t> ybefore((size_t)MAP_WIDTH * MAP_HEIGHT);
        for (size_t i = 0; i < ybefore.size(); i++) ybefore[i] = map->route[i / MAP_WIDTH][i % MAP_WIDTH] != ROUTE_NONE;
        if (!ynodes.empty())
            route_network(map, seed ^ 0x7A4D5u, ynodes,
                          road_region, road_gap, road_raw_gap, road_forbidden,
                          road_paint_over, road_paint_over,
                          ROUTE_ROAD, TILE_ROAD_BRIDGE,
                          ROAD_EDGE_CLEARANCE, ROAD_ENDPOINT_FREE, 6,
                          ROAD_BRIDGE_MAX, ROAD_BRIDGE_GAP, false, YARD_REACH, 0, &yentry);
        for (const auto& yl : ylist) {
            DungeonEntrance* e = &map->dungeon_entrances[yl.first];
            open_gate(map, e, yl.second);
            if (gate_leads_on(map, e, yl.second)) { s_yard_gate_stats[0]++; continue; }
            shut_gate(map, e, yl.second);                        // no branch came: a bare opening after all
            s_remote_yards[yl.first] = yard_cand[yl.first];
        }
        for (size_t i = 0; i < ybefore.size(); i++) ybefore[i] = !ybefore[i] && map->route[i / MAP_WIDTH][i % MAP_WIDTH] != ROUTE_NONE;
        fill_trail_holes(map, road_paint_over, ybefore.data());
    }

    // The citadel's moat, laid again over whatever has happened since it was
    // first drawn. It is stamped when the castle is placed, because everything
    // after that needs to see the lava — the trail router reads it, and the
    // entrances keep away from it — but a stamp is only as good as the last
    // thing to write those tiles, and plenty of passes between there and here
    // write tiles without asking what was underneath. One four-tile entrance
    // across the ring is a doorway.
    //
    // Drawing it twice from the same seed costs a thousand steps and makes the
    // ring the last word rather than the first, so the invariant holds no
    // matter what is added to generation later: there is no way to the castle
    // that does not cross lava.
    if (map->castles[2].x >= 0)
        stamp_castle_moat(map, map->castles[2].x, map->castles[2].y, seed);

    // The sandcastles' sand (the user, 2026-12-20: "add a perimeter of sand around it"): a soft
    // patch round each, laid after the roads so it keeps two tiles off them -- sand blends a
    // tile past itself, and under a road's edge it showed through.
    for (int n = 0; n < map->num_landmarks; n++) {
        const LandmarkPlacement& l = map->landmarks[n];
        if (l.kind != LMK_SANDCASTLE) continue;
        const LandmarkKind& k = LANDMARK_KINDS[l.kind];
        const float mx = l.x + k.w * 0.5f, my = l.y + k.h * 0.5f, rx = k.w * 0.5f + 2.5f, ry = k.h * 0.5f + 2.0f;
        for (int j = -3; j <= k.h + 2; j++)
            for (int i = -3; i <= k.w + 2; i++) {
                const int sx = l.x + i, sy = l.y + j;
                const float u = (sx + 0.5f - mx) / rx, v = (sy + 0.5f - my) / ry;
                if (u * u + v * v > 1.0f || !in_bounds(sx, sy)) continue;
                const int t = map->tiles[sy][sx];
                if ((t != TILE_GRASS && t != TILE_MEADOW) || s_cliff_elev[sy][sx] || tilemap_face_at(sx, sy)) continue;
                const bool own = i >= 0 && i < k.w && j >= 0 && j < k.h;   // its own cells: sand under it whatever, unless a road
                const int gap = own ? 0 : 2;
                bool road = false;
                for (int b = -gap; b <= gap && !road; b++)
                    for (int a = -gap; a <= gap && !road; a++)
                        road = in_bounds(sx + a, sy + b) && (map->route[sy + b][sx + a] != ROUTE_NONE
                                                             || map->tiles[sy + b][sx + a] == TILE_ROAD);
                if (road) continue;
                const int o = map->overlay[sy][sx];
                if (o == TILE_TREE || o == TILE_DEAD_TREE) map->overlay[sy][sx] = 0;
                if (map->overlay[sy][sx] == 0 || own) map->tiles[sy][sx] = TILE_SAND;
            }
    }

    GEN_STAGE(map, "before Props");
    lay_props(map, seed, ix0, iy0, ix1, iy1, cx, cy, hw);

    GEN_STAGE(map, "before Prop spurs");
    // --- Short trails to some of the country's places ---
    // A spur off a road or a trail to a place people go that is not a
    // dungeon: the desert's old trail, a woodcutter's camp, a farmstead, an
    // abandoned expedition camp (the user, 2026-11-09). Only where the track
    // already passes within SPUR_REACH, and only some of each: there are
    // hundreds of farmsteads and woodcutter's camps a world, and a lane to
    // every one would bury the trails that lead somewhere. A farmstead with a
    // barn is the likelier ("for those specifically it has a greater chance
    // for the trail to choose that one"). Laid after the props, so a spur goes
    // round them and every landmark: it clears trees only.
    {
        const int SPUR_REACH = 40;      // tiles off the track a spur looks (a box)
        auto chance = [&](const PropSite& g) {          // in a hundred
            switch (g.theme) {
                case TH_TRAIL:      return 100;
                case TH_EXPEDITION: return 100;
                case TH_CAMP:       return 50;
                case TH_FARM:       return g.barn ? 100 : 0;    // only to a barn, every one in reach (2026-11-16; lay_props sets how many)
                default:            return 0;
            }
        };
        const CastlePlacement& citadel = map->castles[2];
        int moat_cx = citadel.x + CASTLE_W / 2, moat_cy = citadel.y + CASTLE_H / 2;
        auto in_moat = [&](int x, int y) {
            if (citadel.x < 0) return false;
            int dx = wrap_dx(x - moat_cx), dy = wrap_dy(y - moat_cy);
            return dx*dx + dy*dy <= MOAT_REACH * MOAT_REACH;
        };
        // A lane is a country road and bridges what a road does: water and
        // the void, never the citadel's moat (road_gap above).
        auto is_lava  = [&](int x, int y) {
            int t = map->tiles[y][x];
            return t == TILE_WATER || t == TILE_RIVER || t == TILE_ROAD_BRIDGE
                || ((t == TILE_LAVA || t == TILE_WASTE_BRIDGE) && !in_moat(x, y));
        };
        auto raw_lava = [&](int x, int y) {
            int t = map->tiles[y][x];
            return t == TILE_WATER || t == TILE_RIVER || (t == TILE_LAVA && !in_moat(x, y));
        };
        auto in_town = [&](int x, int y) {
            for (const TownPlacement& t : map->towns) {
                int x0, y0, x1, y1;
                town_box(t, &x0, &y0, &x1, &y1);
                if (t.x >= 0 && x >= x0 && x < x1 && y >= y0 && y < y1) return true;
            }
            return false;
        };
        // As the dungeon trails' ground (open_ground), and nothing standing
        // on it but a tree: never through a prop, a landmark or a structure.
        auto open_ground = [&](int x, int y) {
            if (in_town(x, y) || settled_at(map, x, y)) return false;
            if (s_cliff_elev[y][x] || tilemap_face_at(x, y)) return false;
            int ov = map->overlay[y][x];
            // A one-tile prop -- a bale, a barrel, a tuft -- a lane takes up as
            // it does a tree: squeezed past them, a lane came down to one tile,
            // which the band draws as nothing (the user's feedback, 2026-12-16).
            int pk, pcx, pcy;
            const bool small_prop = prop_at(ov, &pk, &pcx, &pcy) && PROP_KINDS[pk].w * PROP_KINDS[pk].h == 1;
            if (ov != 0 && ov != TILE_TREE && ov != TILE_DEAD_TREE && !small_prop) return false;
            const int ISLAND_KEEP = hw + 15;
            int ix = wrap_dx(x - cx), iy = wrap_dy(y - cy);
            if (ix * ix + iy * iy <= ISLAND_KEEP * ISLAND_KEEP) return false;
            return true;
        };
        auto bare_ground = [&](int x, int y) {
            int t = map->tiles[y][x];
            return t == TILE_GRASS || t == TILE_MEADOW || t == TILE_SAND || t == TILE_SNOW || t == TILE_WASTELAND;
        };
        auto spur_region = [&](int x, int y) {
            if (map->route[y][x] != ROUTE_NONE) return true;   // the track it leaves
            return bare_ground(x, y) && open_ground(x, y);
        };
        auto spur_paint = [&](int x, int y) {
            return bare_ground(x, y) && map->route[y][x] == ROUTE_NONE && open_ground(x, y);
        };
        // Within a spur's length of the track, over ground it may take: one
        // search from every track tile at once.
        std::vector<uint16_t> dist((size_t)MAP_WIDTH * MAP_HEIGHT, 0xFFFF);
        {
            const int DX4[4] = {1,-1,0,0}, DY4[4] = {0,0,1,-1};
            std::vector<int> q;
            for (int y = 0; y < MAP_HEIGHT; y++)
                for (int x = 0; x < MAP_WIDTH; x++)
                    if (map->route[y][x] != ROUTE_NONE) { dist[(size_t)y * MAP_WIDTH + x] = 0; q.push_back(y * MAP_WIDTH + x); }
            const int CAP = SPUR_REACH + SPUR_REACH / 3;
            for (size_t h = 0; h < q.size(); h++) {
                int qx = q[h] % MAP_WIDTH, qy = q[h] / MAP_WIDTH, d = dist[q[h]];
                if (d >= CAP) continue;
                for (int k = 0; k < 4; k++) {
                    int nx = qx + DX4[k], ny = qy + DY4[k];
                    if (!in_world(&nx, &ny)) continue;
                    size_t ni = (size_t)ny * MAP_WIDTH + nx;
                    if (dist[ni] != 0xFFFF) continue;
                    if (!spur_region(nx, ny) && !(is_lava(nx, ny) && !in_moat(nx, ny))) continue;
                    dist[ni] = (uint16_t)(d + 1);
                    q.push_back((int)ni);
                }
            }
        }
        std::vector<std::pair<int, std::pair<int,int>>> found;   // distance, the group's middle
        std::vector<std::pair<int,int>> doors;                   // the barn doors a farm's lane ends at
        int by_theme[TH_COUNT] = {}, near_theme[TH_COUNT] = {};
        for (size_t i = 0; i < s_prop_sites.size(); i++) {
            const PropSite& g = s_prop_sites[i];
            int c = chance(g);
            if (!c) continue;
            // Aimed at the group's near side, the tile round it nearest the
            // track, not at its middle: aimed in among the props, a spur
            // wound round them to get there and closed a ring (2026-11-09).
            // A farm's lane runs up to its barn's doors (the user, 2026-11-16).
            int best = 0xFFFF, bx = g.x, by = g.y;
            if (g.theme == TH_FARM) {
                bx = g.door_x; by = g.door_y;                    // the lane runs straight out of the doors (route_network's node_entry)
                in_world(&bx, &by);
                best = dist[(size_t)by * MAP_WIDTH + bx];
            } else
                for (int dy = -6; dy <= 6; dy++)
                    for (int dx = -6; dx <= 6; dx++) {
                        int nx = g.x + dx, ny = g.y + dy;
                        if (in_world(&nx, &ny) && dist[(size_t)ny * MAP_WIDTH + nx] < best) {
                            best = dist[(size_t)ny * MAP_WIDTH + nx]; bx = nx; by = ny;
                        }
                    }
            if (best == 0xFFFF || best < 4) continue;       // out of reach, or on the track already
            near_theme[g.theme]++;
            if ((int)(tile_noise(g.x, g.y, (int)seed ^ 0x5B0E5) % 100) >= c) continue;
            by_theme[g.theme]++;
            found.push_back({ best, { bx, by } });
            if (g.theme == TH_FARM) doors.push_back({ g.door_x, g.door_y });
        }
        std::vector<uint16_t>().swap(dist);
        std::stable_sort(found.begin(), found.end(),
                         [](const std::pair<int, std::pair<int,int>>& a,
                            const std::pair<int, std::pair<int,int>>& b) { return a.first < b.first; });
        std::vector<std::pair<int,int>> nodes;
        std::vector<int8_t> entry;                                // a barn's lane leaves its doors southward
        for (const auto& f : found) {
            nodes.push_back(f.second);
            bool door = false;
            for (const auto& d : doors) door = door || (d.first == f.second.first && d.second == f.second.second);
            entry.push_back(door ? 2 : -1);
        }
        if (getenv("ROUTE_STATS"))
            fprintf(stderr, "prop spurs: old trail %d/%d, camp %d/%d, farm %d/%d, expedition %d/%d (taken/in reach)\n",
                    by_theme[TH_TRAIL], near_theme[TH_TRAIL], by_theme[TH_CAMP], near_theme[TH_CAMP],
                    by_theme[TH_FARM], near_theme[TH_FARM], by_theme[TH_EXPEDITION], near_theme[TH_EXPEDITION]);
        // Laid as a country road, by the road's rules: its clearance, its
        // bridges and its gap between them; each place joins the nearest road
        // (how a spanning tree grows from the network already there), from
        // ground found within six tiles of where it is aimed. What this pass
        // laid is `fresh`, for the barn doors, the scraps and the holes below.
        std::vector<uint8_t> fresh((size_t)MAP_WIDTH * MAP_HEIGHT);
        for (size_t i = 0; i < fresh.size(); i++) fresh[i] = map->route[i / MAP_WIDTH][i % MAP_WIDTH] != ROUTE_NONE;
        route_network(map, seed ^ 0x5B0E5u, nodes,
                      spur_region, is_lava, raw_lava, in_moat, spur_paint, spur_paint,
                      ROUTE_ROAD, TILE_ROAD_BRIDGE,
                      ROAD_EDGE_CLEARANCE, ROAD_ENDPOINT_FREE, 6, ROAD_BRIDGE_MAX, ROAD_BRIDGE_GAP,
                      false, SPUR_REACH, 0, &entry);
        for (size_t i = 0; i < fresh.size(); i++) fresh[i] = !fresh[i] && map->route[i / MAP_WIDTH][i % MAP_WIDTH] != ROUTE_NONE;
        // A barn's lane ends at its doors by its own shape (route_network's node_entry:
        // straight out of them, then at most one diagonal and one straight to the road);
        // the separate stub up to the doors that it replaces made hooks (2026-12-16).
        if (getenv("ROUTE_STATS") && getenv("ALL_DOORS"))
            for (const auto& d : doors) fprintf(stderr, "farm lane to a barn door at %d,%d\n", d.first, d.second);

        // A scrap of trail the network does not reach: where the brush was
        // refused at a prop or a landmark, the far side of the refusal can be
        // left standing alone, a dot of track by a camp. Any piece of trail
        // too small to be a trail and touching no road goes. Decks join.
        {
            const int SCRAP_MAX = 16;
            std::vector<uint8_t> seen((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
            std::vector<int> comp;
            auto joins = [&](int x, int y) {
                int t = map->tiles[y][x];
                return map->route[y][x] != ROUTE_NONE || t == TILE_WASTE_BRIDGE || t == TILE_ROAD_BRIDGE;
            };
            int scraps = 0;
            for (int y0 = 0; y0 < MAP_HEIGHT; y0++)
                for (int x0 = 0; x0 < MAP_WIDTH; x0++) {
                    size_t i0 = (size_t)y0 * MAP_WIDTH + x0;
                    if (seen[i0] || !fresh[i0]) continue;
                    comp.clear();
                    comp.push_back((int)i0);
                    seen[i0] = 1;
                    bool road = false;
                    for (size_t h = 0; h < comp.size(); h++) {
                        int qx = comp[h] % MAP_WIDTH, qy = comp[h] / MAP_WIDTH;
                        for (int dy = -1; dy <= 1; dy++)
                            for (int dx = -1; dx <= 1; dx++) {
                                int nx = qx + dx, ny = qy + dy;
                                if (!in_world(&nx, &ny) || !joins(nx, ny)) continue;
                                if (map->route[ny][nx] != ROUTE_NONE && !fresh[(size_t)ny * MAP_WIDTH + nx]) road = true;   // the network it left
                                size_t ni = (size_t)ny * MAP_WIDTH + nx;
                                if (seen[ni]) continue;
                                seen[ni] = 1;
                                comp.push_back((int)ni);
                            }
                    }
                    if (road || comp.size() > (size_t)SCRAP_MAX) continue;
                    for (int t : comp)
                        if (fresh[t]) { map->route[t / MAP_WIDTH][t % MAP_WIDTH] = ROUTE_NONE; fresh[t] = 0; }
                    scraps++;
                }
            if (getenv("ROUTE_STATS")) fprintf(stderr, "lane scraps taken away: %d\n", scraps);
        }
        fill_trail_holes(map, spur_paint, fresh.data());
    }

    open_remote_yards(map);   // a yard no road reaches: one bare opening, facing the nearest road
    lay_courts(map);   // the yards' ground given back, the gates' road ends laid, once every road is down

    // Last, after every pond, stream and town stamp has had its say.
    clear_overlays_near_liquid(map);
    if (getenv("ROUTE_STATS")) yard_census(map);
    dress_cave_entrances(map, seed);
    apply_destroyed(map);   // and over the whole world, once it is all there
    GEN_STAGE(map, "final");
    s_world_done = !s_gen_cancel;
}

static void draw_tile_ascii(SDL_Renderer* renderer, int tile_id,
    int screen_x, int screen_y, int draw_size) {
    if (tile_id < 0 || tile_id >= NUM_TILE_STYLES) return;

    const TileStyle* s = &tile_styles[tile_id];

    // Fill background
    fc_draw_color(renderer, s->bg_r, s->bg_g, s->bg_b, 255);
    SDL_Rect bg = { screen_x, screen_y, draw_size, draw_size };
    SDL_RenderFillRect(renderer, &bg);

    // Draw glyph only when tiles are big enough to be readable
    const int scale = draw_size / 8;
    if (scale < 1) return;
    fc_draw_color(renderer, s->fg_r, s->fg_g, s->fg_b, 255);
    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            if (s->glyph[row] & (0x80u >> col)) {
                SDL_Rect px = {
                    screen_x + col * scale,
                    screen_y + row * scale,
                    scale, scale
                };
                SDL_RenderFillRect(renderer, &px);
            }
        }
    }
}


// Paint one tile type into an SDL_Surface using the same bg+glyph logic as draw_tile_ascii.
// Works on any SDL2 backend — no render-to-texture needed.
static SDL_Surface* make_tile_surf(const TileStyle* s) {
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(
        0, TILE_SIZE, TILE_SIZE, 32, SDL_PIXELFORMAT_RGBA32);
    if (!surf) return nullptr;
    // On the palette like everything else drawn -- see fc_palette.h.
    SDL_Color bg = fc_snap(s->bg_r, s->bg_g, s->bg_b), fg = fc_snap(s->fg_r, s->fg_g, s->fg_b);
    SDL_FillRect(surf, NULL, SDL_MapRGB(surf->format, bg.r, bg.g, bg.b));
    const int scale = TILE_SIZE / 8;
    for (int row = 0; row < 8; row++) {
        for (int col = 0; col < 8; col++) {
            if (s->glyph[row] & (0x80u >> col)) {
                SDL_Rect px = { col * scale, row * scale, scale, scale };
                SDL_FillRect(surf, &px, SDL_MapRGB(surf->format, fg.r, fg.g, fg.b));
            }
        }
    }
    return surf;
}


// Defined with the rest of the ground-cover code, but needs the sheet surface
// while init still has it loaded.
static void build_edge_textures(SDL_Renderer* renderer, SDL_Surface* sheet);
// The same, for the cliff: the ground it closes is read back off the pixels it
// draws, so those pixels have to be kept somewhere the main thread can see.
static void cliff_build_solid(SDL_Surface* sheet);

void tilemap_init_tile_cache(SDL_Renderer* renderer) {
    for (int i = 0; i < TILE_CACHE_SIZE && i < NUM_TILE_STYLES; i++) {
        SDL_Surface* surf = make_tile_surf(&tile_styles[i]);
        if (!surf) continue;
        s_tile_tex[i] = SDL_CreateTextureFromSurface(renderer, surf);
        SDL_FreeSurface(surf);
    }
    {
        SDL_Surface* surf = IMG_Load("assets/tileset.png");
        if (!surf) { printf("tileset.png not found: %s\n", SDL_GetError()); }
        else {
            SDL_SetColorKey(surf, SDL_TRUE, SDL_MapRGB(surf->format, 255, 0, 0));
            s_town0_tex = SDL_CreateTextureFromSurface(renderer, surf);
            if (s_town0_tex) SDL_SetTextureBlendMode(s_town0_tex, SDL_BLENDMODE_BLEND);
        }
        // Runs whether or not the sheet loaded: the biomes with no art take
        // their colour from tile_styles either way.
        build_edge_textures(renderer, surf);
        cliff_build_solid(surf);
        if (surf) SDL_FreeSurface(surf);
    }
}

SDL_Texture* tilemap_get_town_tex(void) { return s_town0_tex; }

void tilemap_free_tile_cache(void) {
    for (int i = 0; i < TILE_CACHE_SIZE; i++) {
        if (s_tile_tex[i]) { SDL_DestroyTexture(s_tile_tex[i]); s_tile_tex[i] = nullptr; }
    }
    for (int c = 0; c < 256; c++) {
        for (int v = 0; v < EDGE_VARIANTS; v++)
            if (s_edge_tex[c][v]) { SDL_DestroyTexture(s_edge_tex[c][v]); s_edge_tex[c][v] = nullptr; }
        for (int v = 0; v < EDGE_VARIANTS; v++) {
            SDL_Texture** water[] = { &s_fill_tex[c][v], &s_shore_out_tex[c][v],
                                      &s_shore_in_tex[c][v] };
            for (int i = 0; i < 3; i++)
                if (*water[i]) { SDL_DestroyTexture(*water[i]); *water[i] = nullptr; }
        }
    }
    for (auto& side : s_track_tex)
        for (auto& part : side)
            for (SDL_Texture*& t : part)
                if (t) { SDL_DestroyTexture(t); t = nullptr; }
    for (auto& part : s_slant_tex)
        for (SDL_Texture*& t : part)
            if (t) { SDL_DestroyTexture(t); t = nullptr; }
    for (auto& cell : s_street_tex)
        for (SDL_Texture*& t : cell)
            if (t) { SDL_DestroyTexture(t); t = nullptr; }
    for (auto& cut : s_track_cut)
        if (cut.second) SDL_DestroyTexture(cut.second);
    s_track_cut.clear();
    if (s_town0_tex)          { SDL_DestroyTexture(s_town0_tex);          s_town0_tex          = nullptr; }
}

// Helper: copy a cached tile texture to the screen, falling back to immediate draw.
// Whether a deck at (x, y) is a causeway over the void (the wasteland
// overhaul, 2026-10-27): over a lava bridge's own tile, or anywhere on the
// wasteland's ground -- a bank's end of one. Drawing only.
static bool stone_deck_at(const Tilemap* map, int x, int y) {
    int t = map->tiles[y][x];
    return t == TILE_WASTE_BRIDGE || t == TILE_LAVA || t == TILE_WASTELAND
        || (t >= TILE_CLIFF_WASTE_1 && t <= TILE_CLIFF_WASTE_5);
}

static void blit_tile(SDL_Renderer* renderer, int tile_id,
                      int screen_x, int screen_y, int draw_size) {
    if (tile_id >= TILE_TOWN0_BASE && s_town0_tex) {
        int idx = tile_id - TILE_TOWN0_BASE;
        int col = idx % TOWN0_SHEET_COLS;
        int row = idx / TOWN0_SHEET_COLS;
        SDL_Rect src = { col * 16, row * 16, 16, 16 };
        SDL_Rect dst = { screen_x, screen_y, draw_size, draw_size };
        SDL_RenderCopy(renderer, s_town0_tex, &src, &dst);
    } else if (tile_id >= 0 && tile_id < TILE_CACHE_SIZE && s_tile_tex[tile_id]) {
        SDL_Rect dst = { screen_x, screen_y, draw_size, draw_size };
        SDL_RenderCopy(renderer, s_tile_tex[tile_id], NULL, &dst);
    } else {
        draw_tile_ascii(renderer, tile_id, screen_x, screen_y, draw_size);
    }
}

// The commonest open ground in a box: what a court is paved over.
static int court_ground(const Tilemap* map, int x0, int y0, int x1, int y1) {
    const int G[5] = { TILE_GRASS, TILE_MEADOW, TILE_SAND, TILE_SNOW, TILE_WASTELAND };
    int n[5] = { 0, 0, 0, 0, 0 };
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            int wx = x, wy = y;
            if (!in_world(&wx, &wy)) continue;
            for (int g = 0; g < 5; g++) n[g] += map->tiles[wy][wx] == G[g];
        }
    int best = 0;
    for (int g = 1; g < 5; g++) if (n[g] > n[best]) best = g;
    return n[best] ? G[best] : TILE_GRASS;
}

// A large graveyard's or catacombs' inside while the world is still being made
// (2: TILE_PATH from the stamp until lay_courts gives it back the ground
// round it), a yard's gate where its road ends (3), or 0. A yard has no court
// (the user, 2026-12-19), so nothing here is drawn as paving; `ground`, if
// asked, is the commonest open ground round the site -- what lay_courts will
// lay -- so the inside is drawn as that ground from the start.
static int court_at(const Tilemap* map, int x, int y, int* ground = nullptr) {
    static const Tilemap* s_for = nullptr;
    static int s_n = -1, s_epoch = -1;
    struct Court { int kind, L, T, span, H, ground; };
    static std::vector<Court> s_courts;
    static std::unordered_set<int> s_gates;              // a yard's two gate tiles, kind 3
    if (s_for != map || s_n != map->num_dungeon_entrances || s_epoch != s_yard_gate_epoch) {
        s_for = map; s_n = map->num_dungeon_entrances; s_epoch = s_yard_gate_epoch;
        s_courts.clear();
        s_gates.clear();
        for (int i = 0; i < map->num_dungeon_entrances; i++) {
            const DungeonEntrance& e = map->dungeon_entrances[i];
            if (e.type == DUNGEON_ENT_GRAVEYARD_LG || e.type == DUNGEON_ENT_CATACOMBS) {
                int span, H;
                graveyard_yard_size(e.type, span, H);
                s_courts.push_back({ 2, e.x - span / 2 - H, e.y - 1, span, H, 0 });
                for (int w = 0; w < 3; w++) {                // its gate's gap, where a road ends
                    if (!(e.yard_gates & (1 << w)) || (e.yard_gates & GATE_BARE)) continue;
                    YardGate g;
                    yard_gate(e.type, e.x, e.y, w, &g);
                    for (int t = 0; t < 2; t++) {
                        int x = g.gap[t][0], y = g.gap[t][1];
                        if (in_world(&x, &y)) s_gates.insert(y * MAP_WIDTH + x);
                    }
                }
            }
        }
        for (Court& c : s_courts)
            c.ground = court_ground(map, c.L - 2, c.T - 2, c.L + c.span + c.H + 2, c.T + c.H + 2);
    }
    if (!in_world(&x, &y) || is_yard_wall(map->overlay[y][x])) return 0;
    if (s_gates.count(y * MAP_WIDTH + x)) {               // paved last (lay_courts), drawn so from the start
        int t = map->tiles[y][x], ov = map->overlay[y][x];
        bool open = (t == TILE_GRASS || t == TILE_MEADOW || t == TILE_SAND || t == TILE_SNOW || t == TILE_WASTELAND)
                 && (ov == 0 || ov == TILE_TREE || ov == TILE_DEAD_TREE);
        return open || map->route[y][x] != ROUTE_NONE ? 3 : 0;
    }
    if (map->tiles[y][x] != TILE_PATH) return 0;          // a yard's inside, while the world is made
    for (const Court& c : s_courts) {
        int dy = wrap_dy(y - c.T), dx = wrap_dx(x - c.L);
        int lx = c.H - dy;                      // lay_yard's lx_at, from L
        bool in = dy > 0 && dy < c.H && dx > lx && dx < lx + c.span;
        if (in) { if (ground) *ground = c.ground; return c.kind; }
    }
    return 0;
}
// Whether (x, y) is one of a yard's two gate tiles.
static bool court_gate(const Tilemap* map, int x, int y) { return court_at(map, x, y) == 3; }

struct TrackPart { bool on, road; int config, biome, slant; };
static bool track_part(const Tilemap* map, int x, int y, TrackPart* out);

static const int TRACK_INSET = 4, TRACK_RIM = 2, TRACK_DROP = 4;
static void draw_biome_edges(SDL_Renderer* renderer, const Tilemap* map, int x, int y,
                             int sx, int sy, int size, bool hard_only);

// ── Ground cover variants ───────────────────────────────────────────────────
// Blocks of six 16px cells in assets/tileset.png, one per biome. Which cell a
// tile draws is purely a draw-time choice: the map still stores TILE_GRASS,
// TILE_SAND and the rest, so collision, the minimap and worldgen are untouched.
//
// The blocks do not all lay out the same way, so a cover says which kind it is
// and the picker follows the matching rule:
//
//   TUFTS  rows 2-3, three columns — grass at 18-20, meadow at 21-23, snow at
//          24-26. Cells 1 and 2 are one clump spanning two tiles and have to
//          stay together left to right; 3, 4 and 5 are lone tufts; 6 is plain.
//   DUNES  rows 0-1, cols 21-23 — cells 1 to 4 are one dune oval spread over a
//          2x2 and have to stay square and aligned; 5 and 6 are open sand.
//   ONE    a single cell that simply repeats, for water and lava.
static constexpr int sheet_cell(int col, int row) {
    return TILE_TOWN0_BASE + row * TOWN0_SHEET_COLS + col;
}

enum CoverKind { COVER_TUFTS, COVER_DUNES, COVER_SCATTER, COVER_ONE };

struct GroundCover {
    CoverKind kind;
    int v[8];      // the shaped cells; what they mean depends on kind
    int nv;        // how many of them this cover actually uses
    int plain;     // the featureless cell, and what the biome's colour samples
    int flat;      // stand-in tile when the sheet failed to load
};

static constexpr GroundCover cover_tufts(int clump_l, int clump_r, int tuft_a,
                                         int tuft_b, int tuft_c, int plain, int flat) {
    return { COVER_TUFTS, { clump_l, clump_r, tuft_a, tuft_b, tuft_c }, 5, plain, flat };
}
// Dune cells in reading order: top-left, top-right, bottom-left, bottom-right,
// then the speckled open sand. `plain` is the bare cell.
static constexpr GroundCover cover_dunes(int tl, int tr, int bl, int br,
                                         int speckled, int plain, int flat) {
    return { COVER_DUNES, { tl, tr, bl, br, speckled }, 5, plain, flat };
}
// Loose variants of one ground, no shape spanning more than a tile: pick per
// tile and be done.
static constexpr GroundCover cover_scatter(int a, int b, int plain, int flat) {
    return { COVER_SCATTER, { a, b }, 2, plain, flat };
}
static constexpr GroundCover cover_single(int cell, int flat) {
    return { COVER_ONE, { cell }, 0, cell, flat };
}

static constexpr GroundCover COVER_GRASS = cover_tufts(
    sheet_cell(18, 2), sheet_cell(19, 2),
    sheet_cell(20, 2), sheet_cell(18, 3), sheet_cell(19, 3),
    sheet_cell(20, 3), TILE_GRASS);

// Same six roles three columns right: mint base, pink blossoms.
static constexpr GroundCover COVER_MEADOW = cover_tufts(
    sheet_cell(21, 2), sheet_cell(22, 2),
    sheet_cell(23, 2), sheet_cell(21, 3), sheet_cell(22, 3),
    sheet_cell(23, 3), TILE_MEADOW);
// Three further right: white base, gold detail. Pixel for pixel the grass
// block's shapes recoloured, so the six roles line up exactly.
static constexpr GroundCover COVER_SNOW = cover_tufts(
    sheet_cell(24, 2), sheet_cell(25, 2),
    sheet_cell(26, 2), sheet_cell(24, 3), sheet_cell(25, 3),
    sheet_cell(26, 3), TILE_SNOW);
// Desert: the dune spans cols 21-22 over rows 0-1, with the two open sands
// stacked in col 23.
// Desert: the wasteland's sparse clods in sand, in the grass block's six roles
// (art/ground/sand_design.py; the user, 2026-10-27: "have the ground speckle
// pattern be the same for the desert" -- its grid of dots and dune swirls gone).
static constexpr GroundCover COVER_DESERT = cover_tufts(
    sheet_cell(21, 0), sheet_cell(22, 0),
    sheet_cell(23, 0), sheet_cell(21, 1), sheet_cell(22, 1),
    sheet_cell(23, 1), TILE_SAND);
// Wasteland: a flat red-brown in the grass block's six roles, a rare clod and
// no cracks (art/ground/wasteland_design.py; the user, 2026-10-27, the
// overhaul after the Yume Nikki references; its broad tan blocks taken out
// again the same day: "get rid of the light brown streaks/blobs").
static constexpr GroundCover COVER_WASTE = cover_tufts(
    sheet_cell(27, 4), sheet_cell(28, 4),
    sheet_cell(29, 4), sheet_cell(27, 5), sheet_cell(28, 5),
    sheet_cell(29, 5), TILE_WASTELAND);

// A ladder of covers, one shade paler per storey, used to live here for grass,
// snow and waste alike. It was there because a plateau whose top draws exactly
// what the country around it draws was held to be invisible — and it did work,
// but by making height read as a change of biome. The reference settles the
// question the other way: the plateau there is pixel for pixel the same grass
// as the field below it, and what says it is high is the band of rock on its
// edge and the beaded line along its back. Those now carry it, so the ladder
// is gone; cliff_top_cover() hands back the plain cover for the biome.
//
// The cells it drew from are still in the sheet at rows 12-14.

// Water: one tile, carrying its own ripples, and it repeats seamlessly.
static constexpr GroundCover COVER_WATER = cover_single(sheet_cell(14, 0), TILE_WATER);
// Lava, one cell to its right, same idea: dark base with its own hot speckle.
static constexpr GroundCover COVER_LAVA  = cover_single(sheet_cell(15, 0), TILE_LAVA);
// An oasis's pool: a flatter water of its own colour (oasis_water.aseprite).
static constexpr GroundCover COVER_OASIS = cover_single(OASIS_WATER_CELL, TILE_POND);

// ── Biome edge ──────────────────────────────────────────────────────────────
// Where two biomes meet the join is one straight line along the tile grid,
// which reads as a cut. Instead each tile scatters its neighbour's colour into
// the pixels nearest it, thinning inward, the way Mother 1 runs grass into
// desert: the shape of the border stays smooth and the only fine detail is a
// dotted fringe a few pixels deep.
//
// Smoothness comes from treating the tile grid as a field rather than as a set
// of sides. Each pixel asks how much of the surrounding neighbourhood is the
// other biome, weighted by distance. Along a straight run the two sides balance
// exactly on the tile line, so it stays straight; at a corner the surrounding
// tiles outvote it and the boundary curves. Nothing wanders, which is what
// separates this from a hand-wobbled line — the shape is the map's own shape,
// smoothed.
//
// The fringe is the only randomness. In the narrow band where coverage is
// undecided a pixel is lit by chance, with the odds tracking coverage, so the
// dots crowd at the boundary and peter out either side. Both tiles compute the
// same field from the same neighbourhood, so they agree about where the border
// lies and their fringes interlock instead of fighting.
//
// The tile keeps its own tufts underneath — this paints over a few pixels, it
// does not replace the tile. Generated rather than drawn into the sheet, so it
// stays in step with the palette and a new biome needs no new art.
static const float EDGE_KERNEL_R = 1.6f;   // smoothing radius, in tiles
static const float EDGE_FRINGE   = 0.10f;  // half-width of the undecided band
// Coverage, not pixels: the field falls about 0.03 per pixel across a straight
// shore, so this lands the shallows at one pixel. 0.07 is where it becomes two.
static const float SHORE_BAND    = 0.05f;
// A perfectly smooth waterline looks poured rather than worn. This nudges where
// the line falls, per pixel, by well under a pixel's worth of coverage — enough
// to rough it up without letting it wander off the shape the field describes.
static const float SHORE_JITTER  = 0.025f;

// Biomes that take part. Order is only a tie-break: the field decides which
// biome owns a pixel, and it is symmetric, so neither side of a border gives
// way. Liquids are in — the same treatment gives shorelines, riverbanks and the
// rim of a lava pool. Cliffs stay out; a cliff is a change in height rather than
// in ground, and wants real edge art rather than a softened outline.
//
// This is drawing only. Collision still reads the tile grid, so the walkable
// line and the drawn waterline disagree by the few pixels the fringe covers.
// A biome can cover several tile ids. Ocean, river, hub and pond are one water
// as far as edges go: they are the same blue, and treating them apart would put
// a border where a river runs into the sea and have it fringe against itself.
// A biome may also name a shore colour. Where one is set, both sides of that
// biome's borders fringe in it instead of in each other's ground colour: water
// gets a pale rim that reads as shallows and holds the waterline apart from
// whatever it runs along, rather than blue crumbling into green.
//
// The pale is tinted blue rather than pure white on purpose -- snow is very near
// white already, and an untinted rim would vanish along a snow coast.
// Three independent questions, one flag each:
//
//   hard_edge  the boundary is a clean outline rather than two grounds
//              stippled together, and it follows the smoothed field instead of
//              the tile grid.
//   own_edges  the biome's own art already draws its borders, so nothing is
//              laid over them — no stipple, no outline. None does now: a track
//              did while it was a ground of its own (it is a layer, draw_track).
//   solid      you cannot walk into it, and collision reads that same outline
//              so the edge you see is the edge you hit.
//   shore      a band drawn alongside the outline, in the given colour.
//
// Water is all three. Lava is hard-edged and solid with no shallows — a pale
// rim would read as surf, and molten rock has none.
//
// A ground also names the two tones a track worn into it is drawn in (the
// user, 2026-10-13: "trail colors need to match the biome they belong to"):
// its paving and the edge along the band, as a road, a trail and a town's
// street all are (draw_track). Grass's are the start town's street, read off
// the sheet at load; the rest are the overworld bible's trail materials
// (tools/overworld_style.py MATERIALS). 0 for a ground no track runs over.
#define MAX_BIOME_TILES 4
struct GroundBiome {
    int tiles[MAX_BIOME_TILES];  // TileIds this biome paints, -1 padded
    const GroundCover* cover;    // sheet block, or null for biomes with no art yet
    bool hard_edge;              // crisp outline, taken from the field
    bool solid;                  // impassable, and collision follows that outline
    bool own_edges;              // borders come from the art; add nothing
    uint8_t r, g, b;             // plain colour, filled in at load
    int sr, sg, sb;              // shore colour, or -1 for none
    uint32_t track[2];           // a track's tones over it: edge, paving; 0 for none
};
static GroundBiome s_biomes[] = {
    { { TILE_GRASS,     -1, -1, -1 },                  &COVER_GRASS,  false, false, false, 0,0,0,  -1,  -1,  -1, { 0xc0a850, 0xe8d880 } },   // pale sand (the restyle, 2026-12-22)
    { { TILE_MEADOW,    -1, -1, -1 },                  &COVER_MEADOW, false, false, false, 0,0,0,  -1,  -1,  -1, { 0xc0a850, 0xe8d880 } },   // the grass's: the meadow is its grass with flowers (the reference at 558 s, 2026-12-23)
    { { TILE_SAND,      -1, -1, -1 },                  &COVER_DESERT, false, false, false, 0,0,0,  -1,  -1,  -1, { 0xb29e5c, 0xcebe82 } },
    { { TILE_WASTELAND, -1, -1, -1 },                  &COVER_WASTE,  false, false, false, 0,0,0,  -1,  -1,  -1, { 0x110000, 0x2b190e } },   // a dark worn track (2026-10-27)
    { { TILE_SNOW,      -1, -1, -1 },                  &COVER_SNOW,   false, false, false, 0,0,0,  -1,  -1,  -1, { 0xa4aaba, 0xc6ccda } },
    { { TILE_WATER, TILE_RIVER, TILE_HUB, TILE_POND }, &COVER_WATER,  true,  true,  false, 0,0,0, 220, 240, 255, { 0, 0 } },
    { { TILE_LAVA,      -1, -1, -1 },                  &COVER_LAVA,   true,  true,  false, 0,0,0,  17,   0,   0, { 0, 0 } },   // the void: a 1px 110000 rim on the land side
    // No tile of its own: biome_at hands an oasis's marked pond tiles here.
    // Keep it last -- OASIS_BIOME is its index.
    { { -1,             -1, -1, -1 },                  &COVER_OASIS,  true,  true,  false, 0,0,0, 220, 240, 255, { 0, 0 } },
};
static const int NUM_GROUND_BIOMES = (int)(sizeof(s_biomes) / sizeof(s_biomes[0]));
static const int OASIS_BIOME = NUM_GROUND_BIOMES - 1;

static int biome_of_tile(int t) {
    for (int i = 0; i < NUM_GROUND_BIOMES; i++)
        for (int j = 0; j < MAX_BIOME_TILES && s_biomes[i].tiles[j] >= 0; j++)
            if (s_biomes[i].tiles[j] == t) return i;
    return -1;
}

// Index into s_biomes, or -1 for a tile that takes no part in biome edges.
static int biome_at(const Tilemap* map, int x, int y) {
    if (!in_world(&x, &y)) return -1;
    int t = map->tiles[y][x];
    // A deck stands over the water on posts: no ground of its own, so no bank
    // forms against it and the sea does not round into it (as a bridge).
    if (is_boardwalk(t)) return -1;
    if (t >= TILE_TOWN0_BASE) {          // a town's drawn cells stand on the town's ground (TOWN_GROUND)
        for (const TownPlacement& tp : map->towns)
            if (tp.x >= 0 && (unsigned)tp.index < 3u && x >= tp.x && x < tp.x + TOWN_W && y >= tp.y && y < tp.y + TOWN_H)
                return biome_of_tile(TOWN_GROUND[tp.index]);
        int vi = village_at(map, x, y);  // a village's streets stand on its ground the same way
        if (vi >= 0) return biome_of_tile(map->villages[vi].ground);
        return 0;                        // drawn cells outside any town: grass, as before
    }
    // A bridge stands in what it crosses: the water or the lava runs on under
    // its planks, and the bank it lands on is that liquid's shore, rounded as
    // anywhere else. (Left out of the table, a deck's tiles cut a square notch
    // in the shore at each end.) The feet never ask: a deck is walked on, and
    // tilemap_pixel_solid and tilemap_pixel_water answer for it first.
    if (t == TILE_ROAD_BRIDGE)  t = TILE_WATER;
    if (t == TILE_WASTE_BRIDGE) t = TILE_LAVA;
    if (t == TILE_POND && is_oasis_mark(map->overlay[y][x])) return OASIS_BIOME;
    if (t == TILE_PATH) {                // a court still waiting for lay_courts: its site's ground
        int g;
        if (court_at(map, x, y, &g)) { int b = biome_of_tile(g); return b >= 0 ? b : biome_of_tile(TILE_GRASS); }
    }
    // A structure entrance's stamp has no ground of its own: it stands in the
    // ground it was placed in (DungeonEntrance::biome), so the oasis's pool
    // rounds against its ladder as against any sand, instead of stopping
    // square where the stamp begins (a neighbour in no biome gives the shore
    // no corner to round). Stamps are rare, so the scan is nothing.
    if (t == TILE_DUNGEON || (t >= TILE_DUNGEON_CAVE && t <= TILE_DUNGEON_LARGE_TREE)) {
        for (int i = 0; i < map->num_dungeon_entrances; i++) {
            const DungeonEntrance& e = map->dungeon_entrances[i];
            if (x >= e.x && x <= e.x + e.size && y >= e.y && y <= e.y + e.size) {
                // One standing in its yard is of the yard's ground in front of
                // it, and a pyramid with its road run up under it of that road,
                // so no other ground fringes the ground round it.
                const bool yard = e.type == DUNGEON_ENT_GRAVEYARD_LG || e.type == DUNGEON_ENT_CATACOMBS;
                if (e.type == DUNGEON_ENT_PYRAMID || yard) {
                    int fx = e.x, fy = e.y + e.size + 1;
                    if (in_world(&fx, &fy) && (yard || map->route[fy][fx] != ROUTE_NONE || map->tiles[fy][fx] == TILE_PATH) &&
                        !(map->tiles[fy][fx] >= TILE_DUNGEON_CAVE && map->tiles[fy][fx] <= TILE_DUNGEON_LARGE_TREE))
                        return biome_at(map, fx, fy);
                }
                return biome_of_tile(e.biome);
            }
        }
        return -1;
    }
    // A plateau top is the ground it is a plateau of -- the same grass, snow
    // or waste as the field below, standing higher (cliff_top_cover draws it
    // so). Left out of the biome table it took no part in biome edges, and
    // two tops of different ground met at a hard staircase where the flat
    // ground beside them mixed with a fringe. biome_fringe keeps a top from
    // blending with the ground below its rim by comparing elevation.
    if (t == TILE_CLIFF || (t >= TILE_CLIFF_2 && t <= TILE_CLIFF_5))   t = TILE_GRASS;
    else if (t >= TILE_CLIFF_SNOW_1  && t <= TILE_CLIFF_SNOW_5)        t = TILE_SNOW;
    else if (t >= TILE_CLIFF_WASTE_1 && t <= TILE_CLIFF_WASTE_5)       t = TILE_WASTELAND;
    return biome_of_tile(t);
}

// Which block a tile draws its ground from, or null if it draws no ground.
static const GroundCover* tile_cover(const Tilemap* map, int x, int y) {
    int b = biome_at(map, x, y);
    return b < 0 ? nullptr : s_biomes[b].cover;
}

static inline unsigned int cover_hash(int x, int y, unsigned int salt);

// Neighbour ordering for a config byte: bit 0 is N, then clockwise.
static const int EDGE_NB[8][2] = {
    {0,-1}, {1,-1}, {1,0}, {1,1}, {0,1}, {-1,1}, {-1,0}, {-1,-1}
};

// Coverage of `other` at one pixel: the eight neighbours plus this tile, each
// weighted by how near its centre is, normalised to 0..1. Smoothing a binary
// tile grid this way is what rounds the corners — a run of straight edge stays
// straight because the two sides balance exactly on the tile line, while at a
// corner the surrounding tiles outvote it and the boundary curves.
// u, v: the point in the tile, 0..1 (a trail's half-size cells sample it finer).
static float edge_coverage_uv(int config, float u, float v) {
    float num = 0.0f, den = 0.0f;
    for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
            float ex = u - (dx + 0.5f), ey = v - (dy + 0.5f);
            float t = 1.0f - (ex * ex + ey * ey) / (EDGE_KERNEL_R * EDGE_KERNEL_R);
            if (t <= 0.0f) continue;
            float w = t * t;
            den += w;
            if (dx == 0 && dy == 0) continue;      // this tile is never the other biome
            for (int i = 0; i < 8; i++)
                if (EDGE_NB[i][0] == dx && EDGE_NB[i][1] == dy) {
                    if (config & (1 << i)) num += w;
                    break;
                }
        }
    }
    return den > 0.0f ? num / den : 0.0f;
}
static float edge_coverage(int config, int px, int py) {
    return edge_coverage_uv(config, (px + 0.5f) / 16.0f, (py + 0.5f) / 16.0f);
}

// Ground-to-ground mask: solid where the other biome clearly owns the pixel,
// clear where it clearly does not, and stippled in between. The stipple is the
// only high-frequency detail in the transition — it thins out with coverage,
// which is what turns the boundary into a dotted fringe a few pixels deep
// rather than a drawn line.
static void edge_mask(int config, int variant, bool* on) {
    for (int py = 0; py < 16; py++) {
        for (int px = 0; px < 16; px++) {
            float f = edge_coverage(config, px, py);
            bool lit;
            if      (f >= 0.5f + EDGE_FRINGE) lit = true;
            else if (f <= 0.5f - EDGE_FRINGE) lit = false;
            else {
                float p = (f - (0.5f - EDGE_FRINGE)) / (2.0f * EDGE_FRINGE);
                unsigned int h = cover_hash(px, py, 0xF2149E00u + (unsigned int)variant);
                lit = (float)(h % 1000u) / 1000.0f < p;
            }
            on[py * 16 + px] = lit;
        }
    }
}

// Where the waterline falls at one pixel. Half coverage, roughed up a little so
// the line is worn rather than poured. Both the masks and the collision test go
// through here, which is what keeps the shore you see and the shore you can
// walk to the same shore — the jitter would pull them apart otherwise.
static inline float shore_threshold(int px, int py, int variant) {
    unsigned int h = cover_hash(px, py, 0x54093E00u + (unsigned int)variant);
    return 0.5f + SHORE_JITTER * ((float)(h % 2001u) / 1000.0f - 1.0f);
}

// Solid mask for a window around that line, used to build the water treatment
// out of the same field. A waterline is not a fringe: it is a clean outline
// with shallows alongside, so these are hard-edged rather than stippled. The
// bounds are offsets from the threshold, so the shallows follow the outline
// wherever the jitter puts it instead of drifting off it.
//   0, +big  — the other biome's own body, giving the outline
//   -S, 0    — the band just outside it
//   0, +S    — the band just inside it
// Which of the last two a tile wants depends on which side of the water it is
// on: the shallows always sit on the land side, so a tile standing in water
// takes the inner band and one on the bank takes the outer.
static void band_mask(int config, int variant, float lo_off, float hi_off, bool* on) {
    for (int py = 0; py < 16; py++) {
        for (int px = 0; px < 16; px++) {
            float f = edge_coverage(config, px, py);
            float t = shore_threshold(px, py, variant);
            on[py * 16 + px] = (f >= t + lo_off && f < t + hi_off);
        }
    }
}

// Masks are white where the neighbouring biome laps over, clear elsewhere, and
// get colour-modulated at draw time — so one set serves every pair of biomes
// rather than needing a set per pair.
static SDL_Texture* mask_texture(SDL_Renderer* renderer, const bool* on) {
    SDL_Surface* out = SDL_CreateRGBSurfaceWithFormat(0, 16, 16, 32, SDL_PIXELFORMAT_RGBA32);
    if (!out) return nullptr;
    uint32_t* dp = (uint32_t*)out->pixels;
    int dpitch = out->pitch / 4;
    uint32_t lit   = SDL_MapRGBA(out->format, 255, 255, 255, 255);
    uint32_t clear = SDL_MapRGBA(out->format, 0, 0, 0, 0);
    for (int py = 0; py < 16; py++)
        for (int px = 0; px < 16; px++)
            dp[py * dpitch + px] = on[py * 16 + px] ? lit : clear;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(renderer, out);
    if (tex) SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
    SDL_FreeSurface(out);
    return tex;
}

static void build_edge_textures(SDL_Renderer* renderer, SDL_Surface* sheet) {
    // Each biome's plain colour: the commonest colour in its plain cell where it
    // has art, otherwise the flat style colour the tile already draws with.
    // Commonest rather than any one pixel — water's cell carries ripples, and
    // sampling its centre would have taken whatever happened to be there.
    SDL_Surface* src = sheet ? SDL_ConvertSurfaceFormat(sheet, SDL_PIXELFORMAT_RGBA32, 0) : nullptr;
    for (int i = 0; i < NUM_GROUND_BIOMES; i++) {
        GroundBiome* b = &s_biomes[i];
        if (b->cover && src) {
            int idx = b->cover->plain - TILE_TOWN0_BASE;
            int cx = (idx % TOWN0_SHEET_COLS) * 16, cy = (idx / TOWN0_SHEET_COLS) * 16;
            const uint32_t* sp = (const uint32_t*)src->pixels;
            int spitch = src->pitch / 4;
            uint32_t best = 0; int best_n = 0;
            for (int py = 0; py < 16; py++) {
                for (int px = 0; px < 16; px++) {
                    uint32_t c = sp[(cy + py) * spitch + cx + px];
                    int n = 0;
                    for (int qy = 0; qy < 16; qy++)
                        for (int qx = 0; qx < 16; qx++)
                            if (sp[(cy + qy) * spitch + cx + qx] == c) n++;
                    if (n > best_n) { best_n = n; best = c; }
                }
            }
            uint8_t a;
            SDL_GetRGBA(best, src->format, &b->r, &b->g, &b->b, &a);
        } else if (b->tiles[0] >= 0 && b->tiles[0] < NUM_TILE_STYLES) {
            const TileStyle& st = tile_styles[b->tiles[0]];
            SDL_Color c = fc_snap(st.bg_r, st.bg_g, st.bg_b);
            b->r = c.r; b->g = c.g; b->b = c.b;
        }
    }
    if (src) SDL_FreeSurface(src);
    build_track_textures(renderer, sheet);

    // 256 neighbourhoods, but only the ones with a neighbour in them can ever be
    // asked for; config 0 stays null and is skipped at draw time.
    bool on[16 * 16];
    for (int config = 1; config < 256; config++) {
        for (int v = 0; v < EDGE_VARIANTS; v++) {
            edge_mask(config, v, on);
            s_edge_tex[config][v] = mask_texture(renderer, on);
            band_mask(config, v, 0.0f, 2.0f, on);
            s_fill_tex[config][v] = mask_texture(renderer, on);
            band_mask(config, v, -SHORE_BAND, 0.0f, on);
            s_shore_out_tex[config][v] = mask_texture(renderer, on);
            band_mask(config, v, 0.0f, SHORE_BAND, on);
            s_shore_in_tex[config][v] = mask_texture(renderer, on);
        }
    }
}

static inline unsigned int cover_hash(int x, int y, unsigned int salt) {
    unsigned int h = (unsigned int)x * 73856093u ^ (unsigned int)y * 19349663u ^ salt;
    h ^= h >> 13; h *= 1274126177u; h ^= h >> 16;
    return h;
}

// Raw chance a clump begins at this tile. A start claims two tiles and is
// suppressed beside another start, so ~8% here lands near 15% of the field
// under clumps: 2 * p * (1-p) with p = 0.08.
static const unsigned int COVER_CLUMP_PCT = 8;
static inline bool cover_clump_raw(int x, int y) {
    return (cover_hash(x, y, 0x9e3779b9u) % 100u) < COVER_CLUMP_PCT;
}

static int tuft_variant(const Tilemap* map, int x, int y, const GroundCover* cover) {
    // Right half first: a start beside a start is suppressed, which is what
    // stops a run of raw starts from emitting a right half with no left half.
    // Both halves also have to sit on the same cover, or the pair straddles a
    // biome edge and a green half ends up against a pink one. The edge lip does
    // not enter into it — a lipped tile still draws its own variant underneath.
    auto pairs_with = [&](int nx) { return tile_cover(map, nx, y) == cover; };
    // The raw roll is read at the canonical tile, so the two tiles either side
    // of the seam agree about which of them starts the pair.
    auto raw = [&](int nx) { int ny = y; return in_world(&nx, &ny) && cover_clump_raw(nx, ny); };
    bool left_starts = pairs_with(x - 1) && raw(x - 1) && !raw(x - 2);
    if (left_starts) return cover->v[1];
    if (raw(x) && !raw(x - 1) && pairs_with(x + 1))
        return cover->v[0];

    // Of the tiles left over, ~53% plain and the rest split between the three
    // tufts, which comes out near the intended 45/40/15 plain/tuft/clump mix.
    unsigned int v = cover_hash(x, y, 0x85ebca6bu) % 100u;
    if (v < 53) return cover->plain;
    if (v < 69) return cover->v[2];
    if (v < 85) return cover->v[3];
    return cover->v[4];
}

// Raw chance a dune begins at this tile. A dune claims four tiles and starts
// are suppressed where they would overlap, so the ground actually covered comes
// out around three times this — 2 here leaves the desert mostly open sand.
static const unsigned int COVER_DUNE_PCT = 2;
static inline bool cover_dune_raw(int x, int y) {
    return (cover_hash(x, y, 0xD0E5A17Du) % 100u) < COVER_DUNE_PCT;
}

// A dune is one oval spread across a 2x2, so unlike a tuft it has to stay
// square and aligned — a stray quarter reads as a smear, not a dune.
//
// A start claims (x,y) and the three cells right and below, so two starts
// within one tile of each other on both axes would overlap. Where they do, the
// one earlier in reading order wins. That test is a pure function of the hash
// field, so every tile reaches the same answer without depending on scan order.
// It is slightly conservative — a start can be suppressed by a raw neighbour
// that was itself suppressed — which costs a few dunes and no correctness.
static bool cover_dune_start(const Tilemap* map, int x, int y, const GroundCover* cover) {
    if (!in_world(&x, &y) || !cover_dune_raw(x, y)) return false;
    // All four cells have to be drawing this same cover, or the dune runs off
    // the edge of the desert and leaves part of an oval on the grass. The
    // origin included: this is asked of neighbouring tiles too, and one of
    // those sitting on grass would otherwise anchor a dune it cannot draw.
    if (tile_cover(map, x,     y)     != cover) return false;
    if (tile_cover(map, x + 1, y)     != cover) return false;
    if (tile_cover(map, x,     y + 1) != cover) return false;
    if (tile_cover(map, x + 1, y + 1) != cover) return false;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            bool earlier = (dy < 0) || (dy == 0 && dx < 0);
            int nx = x + dx, ny = y + dy;
            if (earlier && in_world(&nx, &ny) && cover_dune_raw(nx, ny)) return false;
        }
    return true;
}

static int dune_variant(const Tilemap* map, int x, int y, const GroundCover* cover) {
    // At most one of these four can be a start — two starts that close would
    // overlap, and the suppression above rules that out — so no tile is ever
    // claimed by two dunes.
    if (cover_dune_start(map, x,     y,     cover)) return cover->v[0];
    if (cover_dune_start(map, x - 1, y,     cover)) return cover->v[1];
    if (cover_dune_start(map, x,     y - 1, cover)) return cover->v[2];
    if (cover_dune_start(map, x - 1, y - 1, cover)) return cover->v[3];

    // Everything else is open sand, speckled or bare.
    return (cover_hash(x, y, 0x5A4D0000u) % 100u) < 40u ? cover->v[4] : cover->plain;
}

// Mostly plain, with the loose variants sprinkled in and split evenly between
// them. Kept sparse on purpose: these variants carry a large light patch each,
// so even one tile in ten reads as a blotchy field rather than as texture.
static const unsigned int COVER_SCATTER_PCT = 8;   // share of tiles that get a variant
static int scatter_variant(int x, int y, const GroundCover* cover) {
    unsigned int v = cover_hash(x, y, 0x5CA77E00u) % 100u;
    if (v >= COVER_SCATTER_PCT || cover->nv <= 0) return cover->plain;
    return cover->v[(int)v * cover->nv / (int)COVER_SCATTER_PCT];
}

// ── Cliff art ───────────────────────────────────────────────────────────────
// Which layer a plateau tile is, or 0 for anything that is not plateau surface.
static int cliff_body_elev(int t) {
    switch (t) {
        case TILE_CLIFF:   case TILE_CLIFF_SNOW_1: case TILE_CLIFF_WASTE_1: return 1;
        case TILE_CLIFF_2: case TILE_CLIFF_SNOW_2: case TILE_CLIFF_WASTE_2: return 2;
        case TILE_CLIFF_3: case TILE_CLIFF_SNOW_3: case TILE_CLIFF_WASTE_3: return 3;
        case TILE_CLIFF_4: case TILE_CLIFF_SNOW_4: case TILE_CLIFF_WASTE_4: return 4;
        case TILE_CLIFF_5: case TILE_CLIFF_SNOW_5: case TILE_CLIFF_WASTE_5: return 5;
        default: return 0;
    }
}
static bool cliff_is_face_tile(int t) {
    return (t >= TILE_CLIFF_EDGE_1   && t <= TILE_CLIFF_EDGE_5)
        || (t >= TILE_CLIFF_SIDE_1   && t <= TILE_CLIFF_CORNER_NE_5)
        || (t >= TILE_CLIFF_SIDE_E_1 && t <= TILE_CLIFF_BACK_3);
}



// Returned instead of a cell for the ring of tiles around a plateau that
// generation fills with side, back and corner faces. The art puts the whole
// outline on the plateau's own edge tiles, so there is nothing left for the
// ring to draw: giving it anything made every plateau read a tile wider than
// it is.
//
// The ring still exists and is still impassable, so a cliff is walled as it
// always was; it just draws as the ground it stands in. Which does mean the
// wall is a tile further out than the drawn edge.
static const int CLIFF_ART_HIDDEN = -2;

// The islands' sprites -- see tools/gen_islands.py, which bakes them into
// the sheet from art/cliffs/islands/: one cell per distinct sprite of
// Mother 1's three island drawings and their mirror images, sprite i at row
// ISLAND_ROW0 + i / 256, column i % 256. A tile draws the cell the island
// stamped on it, s_island_cell, and nothing else: there are no cases and no
// variants to pick, because the island already chose every piece.
static inline int island_sheet_cell(int cell) {
    return sheet_cell(cell % TOWN0_SHEET_COLS, ISLAND_ROW0 + cell / TOWN0_SHEET_COLS);
}

// The cliff read back as ground rather than as a picture: one bit per pixel of
// every sprite, so that what closes the ground is the rock that was drawn and
// not the tile the rock happened to land in.
//
// The two are half a tile apart and always were. The line runs through the
// middle of its tile and the band's teeth bite into the top of theirs, and
// the ground was closed a tile at a time -- so up to half a tile of grass
// along every edge was walled off. Measured before this, in art pixels:
// coming down from the north the ground stopped the player 12.7 short of the
// rock, from the west 6.8, from the east 4.0, from the south 3.2. All
// positive, all invisible wall.
//
// Read off the sheet: the sprites are drawn by hand, so there is nothing else
// to work them out from, and the pixels are already there.
static unsigned short s_cliff_ink[ISLAND_SPRITES][16];
// Whether there are any pixels to read. Without the sheet there is no cliff on
// screen either, but there is still one in the ground, and an empty mask would
// quietly open every plateau. So say so, and fall back to the coarse answer.
static bool s_cliff_ink_ready = false;

// Fill the nicks out of one cell's edge: grow it a pixel, then shrink it back.
//
// A closing, and deliberately not an opening as well. The silhouette is toothed
// on purpose — a column of brown standing two or three pixels proud of the ones
// beside it, with a wedge of black driven down between them, which is what
// makes a face read as rock rather than as a torn edge. Walked along, the
// notch between two of those is a two-pixel slot for the feet to drop into
// and be held by. Growing then
// shrinking fills every slot that narrow and moves nothing wider, and because a
// closing can only ever add, it cannot rub out the beaded line, which is one
// pixel across and is the whole of the drop at the back of a height.
//
// What lies outside the cell is unknown — the tile next door draws a different
// sprite — so it is taken as empty when growing and as full when shrinking, which
// is the pair that leaves the cell's own border alone. Seams therefore do not
// move, and the sixteenth of the edge that lands on one goes unsmoothed.
static void cliff_close_cell(unsigned short* c) {
    unsigned short g[16];
    for (int y = 0; y < 16; y++) {
        unsigned short r = c[y];
        g[y] = (unsigned short)(r | (r << 1) | (r >> 1)
                                 | c[y > 0 ? y - 1 : y] | c[y < 15 ? y + 1 : y]);
    }
    for (int y = 0; y < 16; y++) {
        unsigned short r = g[y];
        c[y] = (unsigned short)(r & (unsigned short)((r << 1) | 1u)
                                  & (unsigned short)((r >> 1) | 0x8000u)
                                  & g[y > 0 ? y - 1 : y] & g[y < 15 ? y + 1 : y]);
    }
}

// The cave mouth's ink, one bit per pixel of each of its cells, read off the
// sheet with the cliff's. Its side columns carry rock jambs that reach the
// ground whatever the wall's teeth do, and what is drawn is what closes.
static unsigned short s_mouth_ink[CAVE_MOUTH_H][CAVE_MOUTH_W][16];

// The ground under a raised jamb: in a bottom side cell, the bottom
// CAVE_MOUTH_LIFT_AY rows, the whole width of the cell. The mouth is lifted
// that far up the wall, and the wall's foot is lifted with it across its side
// cells: a strip any narrower left teeth of the foot standing beside it, to
// read as spikes under the jambs. Columns [*c0, *c1); false for any other
// cell. Drawn as the ground in front and walked as it.
static bool cave_mouth_strip(int id, int* c0, int* c1) {
    int dx, dy;
    if (!cave_mouth_pos(id, &dx, &dy) || dy != CAVE_MOUTH_H - 1 || dx == 1) return false;
    *c0 = 0; *c1 = 16;
    return true;
}

// Whether pixel (ax, ay) of tile (tx, ty) is the wall's foot lifted to ground
// by a cave mouth: the strip under its side cells, and past each end of it a
// slope back down to the wall's own foot, a pixel lower per pixel out, so the
// wall beside a mouth does not stand on a sheer cut.
static bool cave_foot_lifted(const Tilemap* map, int tx, int ty, int ax, int ay) {
    int c0, c1, mdx, mdy;
    if (!in_world(&tx, &ty)) return false;
    if (cave_mouth_strip(map->overlay[ty][tx], &c0, &c1))
        return ay >= 16 - CAVE_MOUTH_LIFT_AY && ax >= c0 && ax < c1;
    for (int side = -1; side <= 1; side += 2) {
        int nx = tx - side, ny = ty;                 // side -1: the mouth is to the right
        if (!in_world(&nx, &ny) || !cave_mouth_pos(map->overlay[ny][nx], &mdx, &mdy) ||
            mdy != CAVE_MOUTH_H - 1 || mdx != (side < 0 ? 0 : CAVE_MOUTH_W - 1)) continue;
        int out = side < 0 ? 16 - ax : ax + 1;       // pixels out from the strip's end
        if (ay >= 16 - CAVE_MOUTH_LIFT_AY + out) return true;
    }
    return false;
}

// The column of the sheet a tree on tile (tx, ty) is drawn from.
static int tree_col_at(const Tilemap* map, int tx, int ty) {
    uint32_t h = (uint32_t)(tx * 2654435761u ^ (uint32_t)ty * 40503u) & 1;
    bool is_snow = (map->tiles[ty][tx] == TILE_SNOW);
    return is_snow ? (h ? 19 : 18) : (h ? 16 : 17);
}

static void cliff_build_solid(SDL_Surface* sheet) {
    memset(s_cliff_ink, 0, sizeof s_cliff_ink);
    memset(s_mouth_ink, 0, sizeof s_mouth_ink);
    s_cliff_ink_ready = false;
    if (!sheet) return;
    SDL_Surface* s = SDL_ConvertSurfaceFormat(sheet, SDL_PIXELFORMAT_RGBA32, 0);
    if (!s) return;
    for (int i = 1; i < ISLAND_SPRITES; i++) {
        int row = ISLAND_ROW0 + i / TOWN0_SHEET_COLS, col = i % TOWN0_SHEET_COLS;
        int y0 = row * 16, x0 = col * 16;
        if (y0 + 16 > s->h || x0 + 16 > s->w) break;
        for (int py = 0; py < 16; py++) {
            const unsigned char* rowp =
                (const unsigned char*)s->pixels + (size_t)(y0 + py) * s->pitch;
            unsigned short bits = 0;
            for (int px = 0; px < 16; px++) {
                // RGBA32 is byte order, so this reads the same either way
                // round. Everything the cliff drew is brown or ink; what it
                // left alone is the sheet's key, and shows the ground.
                const unsigned char* p = rowp + (size_t)(x0 + px) * 4;
                if (!(p[0] == 255 && p[1] == 0 && p[2] == 0))
                    bits |= (unsigned short)(1u << px);
            }
            s_cliff_ink[i][py] = bits;
        }
        cliff_close_cell(s_cliff_ink[i]);
    }
    for (int dy = 0; dy < CAVE_MOUTH_H; dy++)
        for (int dx = 0; dx < CAVE_MOUTH_W; dx++) {
            // Material 0's mouth: every material draws the same silhouette.
            int y0 = (CAVE_ENT_ROW0 + dy) * 16, x0 = dx * 16;
            if (y0 + 16 > s->h || x0 + 16 > s->w) continue;
            for (int py = 0; py < 16; py++) {
                const unsigned char* rowp =
                    (const unsigned char*)s->pixels + (size_t)(y0 + py) * s->pitch;
                unsigned short bits = 0;
                for (int px = 0; px < 16; px++) {
                    const unsigned char* q = rowp + (size_t)(x0 + px) * 4;
                    if (!(q[0] == 255 && q[1] == 0 && q[2] == 0))
                        bits |= (unsigned short)(1u << px);
                }
                s_mouth_ink[dy][dx][py] = bits;
            }
        }
    cliff_paint_load(s);
    SDL_FreeSurface(s);
    s_cliff_ink_ready = true;
}

// The cell the cliff draws over a tile, or 0 for none. Ground of a plateau
// is the ground at the bottom of it, pixel for pixel, as the drawings have
// it; what says it is high is the band hanging off its edge and the line
// along its back, and those are cells of the island stamped there.
static inline int cliff_cell_at(int x, int y) {
    return in_world(&x, &y) ? (int)s_island_cell[y][x] : 0;
}
#include "cliff_paint.inc"

// Up to six cells to draw over the tile's ground, in order. One, now: the
// island's cell. The count and the array are kept because the renderer was
// written for a stack of cases and still walks one.
static int cliff_art_layers(const Tilemap* map, int x, int y, int t, int out[6]) {
    if (!s_town0_tex) return 0;
    (void)map; (void)t;
    int c = cliff_cell_at(x, y);
    if (!c) return 0;
    out[0] = island_sheet_cell(c);
    return 1;
}

// Whether the cliff closes this pixel of this tile.
//
// What is drawn is what closes, and nothing else is. That is the whole rule:
// the cell the tile draws, asked whether it drew anything at this pixel --
// so the edge the player is stopped at is the edge they can see, pixel for
// pixel, rather than the tile that edge fell in. The scree is not tested and
// must not be: grains lying on open country below the foot of a wall,
// spilled there precisely so that you can walk among them.
static bool cliff_pixel_solid(int x, int y, int ax, int ay) {
    // No sheet, no pixels to be exact about: close the tile whole, which is
    // what this did before there was anything finer to say.
    if (!s_cliff_ink_ready) return true;
    int c = cliff_cell_at(x, y);
    if (!c || !ISLAND_KIND[c]) return false;
    return (s_cliff_ink[c][ay] >> ax) & 1;
}

// Behind an island. A plateau is raised, so its back outline is drawn higher
// on the screen than where that edge meets the ground: the real back edge is
// the straight line between the two places the outline meets rock (the user,
// 2026-11-03, drawing it in red). Someone on the low ground north of the island
// walks on past the outline, hidden by the island, until their feet reach that
// line. The ground back there is under the plateau's top, so the same pixels
// are two places, and only the player's state says which: they are behind from
// crossing the outline southward until their feet are clear of it again. Only
// the player: everyone else stops at the outline, as they always have.
static const int BEHIND_MIN_DEPTH = 8;    // art rows under the outline worth walking into
static const int BEHIND_MIN_RUN   = 8;    // art columns of outline
static const int BEHIND_RUN_CAP   = 60000;

struct BackRun {
    int x0 = 0, y0 = 0, n = 0, level = 0;   // art pixels; top and red relative to y0
    std::vector<int> top, red;              // per column: the outline, the real back edge
};
static BackRun s_behind;
static bool s_behind_on = false;
static long long s_behind_failed = -1;      // the outline pixel last found not to lead anywhere

static inline bool cliff_line_ink(int wx, int wy) {
    int tx = (wx >= 0 ? wx : wx - 15) / 16, ty = (wy >= 0 ? wy : wy - 15) / 16;
    int c = cliff_cell_at(tx, ty);
    return c && ISLAND_KIND[c] == 2 && ((s_cliff_ink[c][wy - ty * 16] >> (wx - tx * 16)) & 1);
}
static inline long long art_key(int wx, int wy) {
    int mw = MAP_WIDTH * 16, mh = MAP_HEIGHT * 16;
    return (long long)(((wy % mh) + mh) % mh) * mw + ((wx % mw) + mw) % mw;
}

// The outline through art pixel (sx, sy): every line pixel joined to it, and
// the line between its outermost meetings with rock. False if it has no such
// line to offer. seen, if given, collects the pixels walked.
static bool back_run_trace(const Tilemap* map, int sx, int sy, BackRun* out,
                           std::unordered_set<long long>* seen = nullptr) {
    std::unordered_set<long long> local;
    std::unordered_set<long long>& vis = seen ? *seen : local;
    std::vector<std::pair<int, int> > px, stack;
    if (!vis.insert(art_key(sx, sy)).second) return false;
    stack.push_back({ sx, sy });
    int cx0 = INT_MAX, cy0 = 0, cx1 = INT_MIN, cy1 = 0;
    bool capped = false;
    while (!stack.empty()) {
        std::pair<int, int> p = stack.back();
        stack.pop_back();
        if ((int)px.size() >= BEHIND_RUN_CAP) { capped = true; break; }
        px.push_back(p);
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                if (!dx && !dy) continue;
                int qx = p.first + dx, qy = p.second + dy;
                if (cliff_rock_ink(map, qx, qy)) {
                    if (p.first < cx0 || (p.first == cx0 && p.second > cy0)) { cx0 = p.first; cy0 = p.second; }
                    if (p.first > cx1 || (p.first == cx1 && p.second > cy1)) { cx1 = p.first; cy1 = p.second; }
                }
                if (cliff_line_ink(qx, qy) && vis.insert(art_key(qx, qy)).second) stack.push_back({ qx, qy });
            }
    }
    if (capped || cx0 == INT_MAX || cx1 - cx0 + 1 < BEHIND_MIN_RUN) return false;
    int n = cx1 - cx0 + 1;
    out->x0 = cx0; out->y0 = cy0; out->n = n;
    out->top.assign(n, INT_MAX);
    out->red.resize(n);
    for (int i = 0; i < n; i++)
        out->red[i] = (cy1 - cy0) * i / (n - 1);
    for (const std::pair<int, int>& p : px) {
        int i = p.first - cx0;
        if (i >= 0 && i < n) out->top[i] = std::min(out->top[i], p.second - cy0);
    }
    out->level = 0;
    for (int i = 0; i < n; i++) {
        if (out->top[i] == INT_MAX) { out->top[i] = out->red[i]; continue; }
        // The tile just inside the outline says what stands here.
        int ty_art = cy0 + out->top[i] + 2, tx_art = cx0 + i;
        int tx = (tx_art >= 0 ? tx_art : tx_art - 15) / 16, ty = (ty_art >= 0 ? ty_art : ty_art - 15) / 16;
        if (in_world(&tx, &ty)) out->level = std::max(out->level, (int)s_cliff_elev[ty][tx]);
    }
    return out->level > 0;
}

static inline int behind_col(float px) { return (int)floorf(wrap_dpx(px - s_behind.x0 * 2.0f) / 2.0f); }
static inline int behind_row(float py) { return (int)floorf(wrap_dpy(py - s_behind.y0 * 2.0f) / 2.0f); }

bool tilemap_behind_active(void) { return s_behind_on; }
void tilemap_behind_clear(void) { s_behind_on = false; s_behind_failed = -1; }

bool tilemap_behind_try_enter(const Tilemap* map, float x1, float x2, float y2) {
    if (s_behind_on) return true;
    int cx = (int)floorf((x1 + x2) * 0.25f), y = (int)floorf(y2 / 2.0f);
    static const int ORDER[7] = { 0, -1, 1, -2, 2, -3, 3 };
    for (int d = 0; d < 4; d++)
        for (int o : ORDER) {
            if (!cliff_line_ink(cx + o, y + d)) continue;
            long long key = art_key(cx + o, y + d);
            if (key == s_behind_failed) return false;
            BackRun r;
            if (back_run_trace(map, cx + o, y + d, &r)) {
                int i = cx - r.x0;
                if (i >= 0 && i < r.n && r.red[i] - r.top[i] >= BEHIND_MIN_DEPTH) {
                    s_behind = std::move(r);
                    s_behind_on = true;
                    return true;
                }
            }
            s_behind_failed = key;
            return false;
        }
    return false;
}

void tilemap_behind_update(float x1, float x2, float y2) {
    if (!s_behind_on) return;
    int c0 = behind_col(x1), c1 = behind_col(x2), row = behind_row(y2);
    bool in = false;
    for (int c = std::max(c0, 0); c <= std::min(c1, s_behind.n - 1) && !in; c++)
        in = row >= s_behind.top[c] - 1;
    if (!in) s_behind_on = false;
}

bool tilemap_behind_solid(const Tilemap* map, float px, float py) {
    int c = behind_col(px), r = behind_row(py);
    if (c >= 0 && c < s_behind.n) {
        if (r >= s_behind.red[c]) return true;
        if (r >= s_behind.top[c]) {
            int wx = (int)floorf(wrap_px(px) / 2.0f), wy = (int)floorf(wrap_py(py) / 2.0f);
            return cliff_rock_ink(map, wx, wy);
        }
    } else {
        // Past the ends of the run, nothing raised as high as this is open:
        // what lies round there is the plateau's own top.
        int tx = (int)floorf(wrap_px(px) / TILE_SIZE), ty = (int)floorf(wrap_py(py) / TILE_SIZE);
        if (in_world(&tx, &ty) && s_cliff_elev[ty][tx] >= s_behind.level) return true;
    }
    return tilemap_pixel_solid(map, px, py);
}

float tilemap_behind_safe_y(float x1, float x2, float y2) {
    if (!s_behind_on) return 0.0f;
    int c0 = std::max(behind_col(x1), 0), c1 = std::min(behind_col(x2), s_behind.n - 1);
    int row = behind_row(y2), up = 0;
    for (int c = c0; c <= c1; c++) up = std::max(up, row - (s_behind.top[c] - 2));
    return -2.0f * up;
}

// The ground a plateau's surface is made of. Each of the three cliff families
// belongs to a biome and that is the whole point of having three: the rim is
// drawn over grass, snow or waste rather than over a colour of its own.
//
// Every level of a family draws the *same* ground, deliberately. The tinted
// per-level covers this used to return said "you are one storey up" by making
// the grass yellower, and the reference says the opposite as plainly as it can:
// the top of the plateau there is pixel for pixel the grass at the bottom of
// it. What tells you the ground is high is the band of rock hanging off its
// edge and the beaded line along its back — not a change of colour, which at
// this size reads as a different biome rather than as a different height.
static const GroundCover* cliff_top_cover(int t) {
    if (t >= TILE_CLIFF_SNOW_1  && t <= TILE_CLIFF_SNOW_5)  return &COVER_SNOW;
    if (t >= TILE_CLIFF_WASTE_1 && t <= TILE_CLIFF_WASTE_5) return &COVER_WASTE;
    return &COVER_GRASS;
}

// What shows through the keyed-out corners, and what the hidden ring draws as.
// It should be the ground the cliff is standing in rather than a fixed guess —
// grass behind a snowfield cliff would read as a hole.
//
// A ring tile is level with whatever is on the far side of it from its own
// plateau, so that is asked first. Where two plateaus sit against each other
// the ground on that side is the lower one's surface, and taking the nearest
// non-cliff neighbour instead ran a strip of grass down between them.


static int cover_variant(const Tilemap* map, int x, int y, const GroundCover* cover) {
    if (!s_town0_tex) return cover->flat;  // sheet missing — keep the flat tile
    switch (cover->kind) {
        case COVER_ONE:       return cover->plain;
        case COVER_DUNES:     return dune_variant(map, x, y, cover);
        case COVER_SCATTER:   return scatter_variant(x, y, cover);
        default:              return tuft_variant(map, x, y, cover);
    }
}

// Which neighbouring biomes reach into this tile, and the neighbourhood shape
// each of them makes. Kept apart from the drawing so the decision can be
// inspected without a renderer.
//
// Every distinct neighbouring biome is handled separately, so a tile in a
// three-biome corner fringes each of them in its own colour rather than having
// to settle on one. Precedence does not come into it: the field is symmetric,
// so wherever this tile scatters a neighbour's colour inward, that neighbour is
// scattering this tile's colour back the other way by the same amount.
#define MAX_EDGE_NEIGHBOURS 4
struct EdgeFringe {
    int count;
    int biome[MAX_EDGE_NEIGHBOURS];   // index into s_biomes
    int config[MAX_EDGE_NEIGHBOURS];  // which of the eight neighbours hold it
    int variant;
};

static void biome_fringe(const Tilemap* map, int x, int y, EdgeFringe* out) {
    out->count = 0;
    out->variant = 0;
    int mine = biome_at(map, x, y);
    if (mine < 0) return;
    out->variant = (int)(cover_hash(x, y, 0xF7149E00u) % EDGE_VARIANTS);

    for (int i = 0; i < 8; i++) {
        int nx = x + EDGE_NB[i][0], ny = y + EDGE_NB[i][1];
        // Only ground on the same level mixes. Across a rim the wall is what
        // separates the two, and the rock art draws that join.
        if (in_world(&nx, &ny) && s_cliff_elev[ny][nx] != s_cliff_elev[y][x]) continue;
        int b = biome_at(map, nx, ny);
        if (b < 0 || b == mine) continue;
        int slot = -1;
        for (int j = 0; j < out->count; j++)
            if (out->biome[j] == b) { slot = j; break; }
        if (slot < 0) {
            if (out->count == MAX_EDGE_NEIGHBOURS) continue;  // more than four meeting here
            slot = out->count++;
            out->biome[slot] = b;
            out->config[slot] = 0;
        }
        out->config[slot] |= 1 << i;
    }
}

static inline bool biome_hard_edge(int b) { return b >= 0 && s_biomes[b].hard_edge; }
static inline bool biome_own_edges(int b) { return b >= 0 && s_biomes[b].own_edges; }
static inline bool biome_solid(int b)     { return b >= 0 && s_biomes[b].solid; }
static inline bool biome_has_shore(int b) { return b >= 0 && s_biomes[b].sr >= 0; }

// What gets laid over a tile at its borders, in order. Kept apart from the
// drawing so the decision can be inspected without a renderer.
//
// Two treatments. Ground against ground interleaves: a stippled fringe in the
// neighbour's own colour, dots crowding the boundary and petering out. Anything
// against water instead gets a hard outline plus a band of shallows, because a
// waterline wants to read as an edge rather than as two grounds mixing.
//
// The shallows always sit on the land side of that line. Which band gives that
// depends on where the tile stands: on the bank it is the ring just outside the
// water, and standing in the water it is the ring just inside the land that
// rounds into the tile. Both sides work from the same field, so the two halves
// meet as one continuous band.
enum EdgeMaskKind { MASK_FRINGE, MASK_FILL, MASK_SHORE_OUT, MASK_SHORE_IN };
struct EdgeLayer {
    int kind;
    int config;   // which surrounding tiles hold the other biome
    int variant;  // stipple pattern for a fringe, jitter pattern for a waterline
    uint8_t r, g, b;
};
#define MAX_EDGE_LAYERS (MAX_EDGE_NEIGHBOURS * 2)
struct EdgeLayers { int count; EdgeLayer v[MAX_EDGE_LAYERS]; };

static void push_layer(EdgeLayers* out, int kind, int config, int variant,
                       uint8_t r, uint8_t g, uint8_t b) {
    if (out->count >= MAX_EDGE_LAYERS) return;
    EdgeLayer* l = &out->v[out->count++];
    l->kind = kind; l->config = config; l->variant = variant;
    l->r = r; l->g = g; l->b = b;
}

// A neighbour's fringe is painted in its plain colour at any height. It used
// to be worked out through the elevation wash, so a dot matched its biome's
// washed surface a tile away; a storey is a dither of palette colours now, so
// the plain colour is already the surface's own, and it is on the palette.
static void biome_edge_layers(const Tilemap* map, int x, int y, EdgeLayers* out) {
    out->count = 0;
    int mine = biome_at(map, x, y);
    if (mine < 0) return;
    EdgeFringe fr;
    biome_fringe(map, x, y, &fr);

    for (int i = 0; i < fr.count; i++) {
        int other = fr.biome[i], cfg = fr.config[i];
        const GroundBiome& o = s_biomes[other];

        // One of the pair draws its own border, so leave the join alone rather
        // than laying a second one over the top of it.
        if (biome_own_edges(mine) || biome_own_edges(other)) continue;

        if (!biome_hard_edge(mine) && !biome_hard_edge(other)) {
            push_layer(out, MASK_FRINGE, cfg, fr.variant, o.r, o.g, o.b);
            continue;
        }
        push_layer(out, MASK_FILL, cfg, fr.variant, o.r, o.g, o.b);

        // Shallows only where the liquid in question has them. Lava is a liquid
        // with no shore colour, so it takes the outline and nothing more.
        bool other_hard = biome_hard_edge(other);
        int shore_of = other_hard ? other : mine;
        if (biome_has_shore(shore_of)) {
            const GroundBiome& s = s_biomes[shore_of];
            push_layer(out, other_hard ? MASK_SHORE_OUT : MASK_SHORE_IN,
                       cfg, fr.variant, (uint8_t)s.sr, (uint8_t)s.sg, (uint8_t)s.sb);
        }
    }
}

// Paint them. Runs after the tile has drawn itself, so everything here goes
// over the top — the tile keeps its tufts.
// The ring of stones round an oasis's pool (art/structures/pois/oasis_ring.py; the user,
// 2026-12-17: the oasis "pool" should have the hot spring's rocks). Only drawn: the pool
// is still pond tiles and the field's outline, water to every rule, and the stones lie on
// that outline. Seven cells by seven, the pool's middle (ex + 0.5, ey - 2.5) at the
// block's, so its cell (0, 0) is the tile (ex - 3, ey - 6). The sheet cell of it at
// (x, y), or 0. The oases are found once per world.
static int oasis_ring_cell(const Tilemap* map, int x, int y) {
    static const Tilemap* s_for = nullptr;
    static int s_n = -1;
    static std::vector<std::pair<int,int>> s_oases;
    if (s_for != map || s_n != map->num_dungeon_entrances) {
        s_for = map; s_n = map->num_dungeon_entrances;
        s_oases.clear();
        for (int i = 0; i < map->num_dungeon_entrances; i++)
            if (map->dungeon_entrances[i].type == DUNGEON_ENT_OASIS)
                s_oases.push_back({ map->dungeon_entrances[i].x, map->dungeon_entrances[i].y });
    }
    const PoiArtBlock& b = POI_ART[PA_OASIS_RING];
    for (const auto& o : s_oases) {
        int dx = wrap_dx(x - (o.first - 3)), dy = wrap_dy(y - (o.second - 6));
        if (dx < 0 || dy < 0 || dx >= b.w || dy >= b.h) continue;
        return TILE_TOWN0_BASE + (b.row + dy) * TOWN0_SHEET_COLS + b.col + dx;
    }
    return 0;
}

// hard_only: just the waterline (the liquid's body and its shallows), laid
// back over a yard's floor so the floor ends where the ground would.
static void draw_biome_edges(SDL_Renderer* renderer, const Tilemap* map, int x, int y,
                             int sx, int sy, int size, bool hard_only) {
    EdgeLayers ls;
    biome_edge_layers(map, x, y, &ls);
    SDL_Rect dst = { sx, sy, size, size };

    for (int i = 0; i < ls.count; i++) {
        const EdgeLayer& l = ls.v[i];
        if (hard_only && l.kind == MASK_FRINGE) continue;
        const int cfg = l.config;
        if (!cfg) continue;
        SDL_Texture* t = nullptr;
        switch (l.kind) {
            case MASK_FRINGE:    t = s_edge_tex[cfg][l.variant];      break;
            case MASK_FILL:      t = s_fill_tex[cfg][l.variant];      break;
            case MASK_SHORE_OUT: t = s_shore_out_tex[cfg][l.variant]; break;
            default:             t = s_shore_in_tex[cfg][l.variant]; break;
        }
        if (!t) continue;
        // The masks are white and hard-edged, so a palette colour here comes
        // out on screen exactly.
        SDL_Color c = fc_snap(l.r, l.g, l.b);
        SDL_SetTextureColorMod(t, c.r, c.g, c.b);
        SDL_RenderCopy(renderer, t, NULL, &dst);
    }
}

// ── Tracks ──────────────────────────────────────────────────────────────────
// A road between settlements, a trail across the wasteland: worn into ground
// that is still there in the tiles (map->route), and drawn over it as a layer.
//
// It is the town street's surface carried out into the country, so that a
// road and the street it runs into are one road (the user, 2026-10-13: "it
// needs to be thin enough to transition seemlessly"). A street across is 24
// art pixels deep, from 8 px below the top of its upper tile to the bottom of
// its lower one: three rows of its edge tone, twenty of paving, one of edge.
// A track is that, to the pixel, wherever it runs across -- and the same band
// bent wherever it does not.
//
// The stroke on the map is two tiles wide. Its shape is the coverage field's
// (edge_coverage, as a shoreline's), so it winds with the route and rounds at
// every bend; what is drawn is the field cut back from the stroke's edge:
// TRACK_INSET art pixels for the band, TRACK_RIM more for the paving inside
// it. The band goes down in the edge tone, TRACK_DROP pixels below its tiles,
// and the paving over it one pixel lower still -- which leaves the edge three
// deep along the top and one along the bottom, as the street has it, and a
// plain line down the sides. Nothing of it is drawn art. Its two tones are
// the ground's own trail tones (GroundBiome::track; the user, 2026-10-13:
// "trail colors need to match the biome they belong to"): grass's are read
// off the street's own cell, and a town's streets are drawn the same way, in
// the tones of the town's ground. Where a track crosses from one ground to
// the next it changes tone with the grounds' own stippled fringe (draw_banded).
//
// A bridge's deck is not drawn here. It is a boardwalk, laid as art with its
// floor on the band's own pixels (lay_bridge), and the band stops flat
// against that floor instead of rounding off.
// Every track is a country road since 2026-12-16; ROUTE_TRAIL, from older worlds, is drawn as a road is, the
// same band, from the start (the user, 2026-12-16: "trails should be exactly
// like roads"; before, a thinner band, and tried that day and turned down: thin
// dirt paths, a grassy band, stepping stones). Once laid they become roads.

static void build_track_textures(SDL_Renderer* renderer, SDL_Surface* sheet) {
    // Grass's tones are the start town's street: the commonest two colours of
    // its lower cell, "68". The street cells' masks are read by those tones.
    uint32_t paving = 0xd7a175, edge = 0x8d6b4f;
    if (SDL_Surface* src = sheet ? SDL_ConvertSurfaceFormat(sheet, SDL_PIXELFORMAT_RGBA32, 0) : nullptr) {
        const uint32_t* sp = (const uint32_t*)src->pixels;
        const int pitch = src->pitch / 4;
        auto rgb = [&](int px, int py) -> int32_t {           // -1 where the sheet is clear
            uint8_t r, g, b, a;
            SDL_GetRGBA(sp[py * pitch + px], src->format, &r, &g, &b, &a);
            return a ? (int32_t)((uint32_t)r << 16 | (uint32_t)g << 8 | b) : -1;
        };
        int32_t c[2] = { -1, -1 }; int n[2] = { 0, 0 };
        for (int i = 0; i < 256; i++) {
            int32_t v = rgb(6 * 16 + i % 16, 8 * 16 + i / 16);
            if (v < 0) continue;
            int k = (n[0] && v == c[0]) ? 0 : (n[1] && v == c[1]) ? 1 : !n[0] ? 0 : !n[1] ? 1 : -1;
            if (k >= 0) { c[k] = v; n[k]++; }
        }
        if (n[1] > n[0]) { std::swap(c[0], c[1]); std::swap(n[0], n[1]); }
        if (n[0]) paving = (uint32_t)c[0];
        if (n[1]) edge = (uint32_t)c[1];
        for (int cell = 0; cell < STREET_CELLS; cell++)
            for (int k = 0; k < 2; k++) {
                bool* on = s_street_on[cell][k];
                for (int i = 0; i < 256; i++)
                    on[i] = rgb((cell % STREET_COLS) * 16 + i % 16, (STREET_ROW0 + cell / STREET_COLS) * 16 + i / 16)
                            == (int32_t)(k ? paving : edge);
                s_street_tex[cell][k] = mask_texture(renderer, on);
            }
        SDL_FreeSurface(src);
    }
    GroundBiome& grass = s_biomes[biome_of_tile(TILE_GRASS)];
    grass.track[0] = edge;
    grass.track[1] = paving;
    // TEMP: TRACK_GRASS / TRACK_MEADOW / TRACK_SAND / TRACK_WASTELAND / TRACK_SNOW =
    // "rrggbb,rrggbb", paving and edge, to pick a ground's trail tones from a picture.
    static const char* ENV[] = { "TRACK_GRASS", "TRACK_MEADOW", "TRACK_SAND", "TRACK_WASTELAND", "TRACK_SNOW" };
    for (int i = 0; i < 5; i++)
        if (const char* e = getenv(ENV[i])) {
            unsigned f = 0, r = 0;
            if (sscanf(e, "%x,%x", &f, &r) == 2) { s_biomes[i].track[1] = f; s_biomes[i].track[0] = r; }
        }   // TEMP
    // How much of what lies round a pixel is not the stroke, at the depth the
    // band and the paving begin: measured down a straight edge (the row above
    // all other ground), halfway between one pixel row and the next.
    const int STRAIGHT = 1 << 0 | 1 << 1 | 1 << 7;          // N, NE, NW
    float cut[2];
    for (int k = 0; k < 2; k++) {
        int d = TRACK_INSET + k * TRACK_RIM;
        cut[k] = (edge_coverage(STRAIGHT, 8, d - 1) + edge_coverage(STRAIGHT, 8, d)) * 0.5f;
    }
    // Config 0 on the stroke -- nothing of the other side round it -- is all of
    // the tile, so one path draws every case.
    bool on[16 * 16];
    for (int config = 0; config < 256; config++)
        for (int k = 0; k < 2; k++) {
            bool any = false;
            for (int i = 0; i < 256; i++) any |= on[i] = edge_coverage(config, i % 16, i / 16) > 1.0f - cut[k];
            memcpy(s_track_on[0][k][config], on, sizeof on);
            s_track_tex[0][k][config] = any ? mask_texture(renderer, on) : nullptr;
            for (int i = 0; i < 256; i++) on[i] = edge_coverage(config, i % 16, i / 16) < cut[k];
            memcpy(s_track_on[1][k][config], on, sizeof on);
            s_track_tex[1][k][config] = mask_texture(renderer, on);
        }
    // The band slanted, as a street going back is drawn: a pixel over to the
    // right for every row up, 24 across, its paving leaving three of edge on
    // the far side and one on the near (the going-back street's make). In the
    // tile `part` columns right of the band's middle tile, as laid before the
    // drop draw_track gives it: the band where 3 <= 16 * part + x + y < 27,
    // the paving (dropped a pixel more) where that is 5 to 24. A deck lying
    // back is baked on the same line (tools/town1_layout.py bridge_back).
    for (int part = -1; part <= 1; part++)
        for (int k = 0; k < 2; k++) {
            for (int i = 0; i < 256; i++) {
                int v = 16 * part + i % 16 + i / 16;
                on[i] = k ? v >= 5 && v < 25 : v >= 3 && v < 27;
            }
            memcpy(s_slant_on[part + 1][k], on, sizeof on);
            s_slant_tex[part + 1][k] = mask_texture(renderer, on);
        }
}

// A town's street and a bridge's deck are the track carried on: the stroke
// does not round off against them.
static inline bool is_street_cell(int t) {
    int col = (t - TILE_TOWN0_BASE) % TOWN0_SHEET_COLS, row = (t - TILE_TOWN0_BASE) / TOWN0_SHEET_COLS;
    return t >= TILE_TOWN0_BASE && col < 15 && row >= 6 && row <= 10;   // the street pieces (tools/town1_layout.py)
}
// A cell of a bridge's deck with floor in it, as an overlay holds it
// (DECK_FLOOR: the cells with anything for the feet).
static bool is_deck_floor(int ov) {
    const int N = (int)(sizeof DECK_FLOOR / sizeof DECK_FLOOR[0]);
    static bool has[sizeof DECK_FLOOR / sizeof DECK_FLOOR[0]], known = false;
    if (!known) {
        for (int n = 0; n < N; n++)
            for (unsigned short row : DECK_FLOOR[n]) has[n] |= row != 0;
        known = true;
    }
    int n = ov - (TILE_TOWN0_BASE + TOWN1_DECK_ROW0 * TOWN0_SHEET_COLS);
    return n >= 0 && n < N && has[n];
}
// The ground at (x, y) if a track over it has tones of its own, else -1.
static int track_biome(const Tilemap* map, int x, int y) {
    int b = biome_at(map, x, y);
    return b >= 0 && s_biomes[b].track[1] ? b : -1;
}
// What tile (x, y) holds of the track: whether it is of the stroke, which of
// its neighbours are the other side (the stroke's, seen from other ground;
// from the stroke, those that are not), and the ground whose trail tones it
// is drawn in: its own, or where that has none (a path, a cliff's wall) the
// first stroke neighbour's that has.
//
// A tile of a slanted run-up (track_slant) is none of that: it holds a part
// of the slanted band and is drawn as that. To the stroke round it, it is
// track only where its band really crosses the line between them -- along
// its bottom in its sliver and its middle, along its top in its middle and
// its right part -- so the winding track ends flat against a run-up's end
// and rounds off beside one as beside any ground.
//
// The stroke is every road and trail tile.
// A slanted run-up out in the country, away from the towns: drawn as the
// country road's own 45-degree stretch, rounded and edged both sides, not as
// the town street going back (the user, 2026-12-21: the road onto a bridge
// "looks like a city road"). A town's wharf keeps the street.
static bool country_slant(const Tilemap* map, int x, int y) {
    if (track_slant(map->overlay[y][x]) == SLANT_NONE) return false;
    const int M = 24;                                   // the wharf runs out past the stamp
    for (const TownPlacement& t : map->towns)
        if (abs(wrap_dx(x - (t.x + TOWN_W / 2))) <= TOWN_W / 2 + M
            && abs(wrap_dy(y - (t.y + TOWN_H / 2))) <= TOWN_H / 2 + M) return false;
    return true;
}
static bool track_part(const Tilemap* map, int x, int y, TrackPart* out) {
    if (!in_world(&x, &y)) return false;
    auto stroke = [&](int tx, int ty) {
        if (!in_world(&tx, &ty)) return false;
        if (track_slant(map->overlay[ty][tx]) != SLANT_NONE) return country_slant(map, tx, ty);
        const int t = map->tiles[ty][tx];
        if (t == TILE_DUNGEON_PYRAMID) {               // the road to its door runs on up under it (its art covers that)
            int bx = tx, by = ty + 1;
            while (in_world(&bx, &by) && map->tiles[by][bx] == TILE_DUNGEON_PYRAMID) by++;
            return in_world(&bx, &by) && map->route[by][bx] != ROUTE_NONE;
        }
        if (map->route[ty][tx] == ROUTE_NONE && court_gate(map, tx, ty)) return true;   // a gate not yet paved (lay_courts)
        return map->route[ty][tx] != ROUTE_NONE;
    };
    out->slant = country_slant(map, x, y) ? SLANT_NONE : track_slant(map->overlay[y][x]);
    out->on = stroke(x, y);
    const bool wall = !out->on && is_yard_wall(map->overlay[y][x]);   // a post's band does not run on into its gate
    out->biome = track_biome(map, x, y);
    out->config = 0;
    out->road = false;
    if (out->slant != SLANT_NONE) {
        // A run-up cell over the bank's water has no trail tones of its own:
        // drawn in a neighbour's, or its part of the band was left out and the
        // road met the deck with a square bite out of it (the user's Ctrl+S
        // note, 2026-12-21: "missing pieces at transition part").
        for (int i = 0; i < 8 && out->biome < 0; i++)
            out->biome = track_biome(map, x + EDGE_NB[i][0], y + EDGE_NB[i][1]);
        return true;
    }
    bool same[8];
    for (int i = 0; i < 8; i++)
        same[i] = stroke(x + EDGE_NB[i][0], y + EDGE_NB[i][1]) &&
                  !(wall && court_gate(map, x + EDGE_NB[i][0], y + EDGE_NB[i][1]));
    // The four beside it, then the corners: a deck counts at a corner only
    // where the stroke runs on both sides of that corner, or the band would
    // flare toward a deck that merely passes it.
    for (int corner = 0; out->on && corner < 2; corner++)
        for (int i = corner; i < 8; i += 2) {
            int nx = x + EDGE_NB[i][0], ny = y + EDGE_NB[i][1];
            if (same[i] || !in_world(&nx, &ny)) continue;
            int slant = track_slant(map->overlay[ny][nx]);
            if (is_street_cell(map->tiles[ny][nx])) same[i] = true;
            else if (slant != SLANT_NONE) same[i] = corner ? same[i - 1] && same[(i + 1) & 7]
                                                           : (i == 0 && slant <= 0) || (i == 4 && slant >= 0);
            else if (is_deck_floor(map->overlay[ny][nx])) same[i] = !corner || (same[i - 1] && same[(i + 1) & 7]);
        }
    out->config = 0;
    for (int i = 0; i < 8; i++)
        if (same[i] != out->on) out->config |= 1 << i;
    for (int i = 0; i < 8 && out->biome < 0; i++)
        if (same[i]) out->biome = track_biome(map, x + EDGE_NB[i][0], y + EDGE_NB[i][1]);
    out->road = out->on || (out->config && s_track_tex[0][0][out->config]);
    return out->road;
}

// A mask cut by a neighbouring ground's fringe: the pixels of it the fringe
// gives that ground (edge_mask, the very stipple the grounds change by), so a
// track changes to the next ground's trail tones as the ground under it does
// (the user, 2026-10-13: "smooth trail transitions between biomes similar to
// how biome transitions currently are"). Built when first asked for and kept.
// ponytail: unbounded cache keyed by (mask, neighbourhood, variant) -- a few hundred entries over a session; bound it if that ever grows.
static SDL_Texture* track_cut_tex(SDL_Renderer* renderer, const bool* mask, uint32_t mask_id, int config, int variant) {
    uint32_t key = mask_id << 10 | (uint32_t)config << 2 | (uint32_t)variant;
    auto it = s_track_cut.find(key);
    if (it != s_track_cut.end()) return it->second;
    bool fringe[256], on[256];
    edge_mask(config, variant, fringe);
    bool any = false;
    for (int i = 0; i < 256; i++) any |= on[i] = mask[i] && fringe[i];
    return s_track_cut[key] = any ? mask_texture(renderer, on) : nullptr;
}

// One mask of a track over tile (x, y) -- its band or its paving (k), from
// the track's masks or a street cell's -- in the trail tones of the ground it
// lies on, then, where that ground's fringe gives pixels to a neighbouring
// ground, those pixels in the neighbour's. src and dst are the rows drawn, as
// draw_track places them.
static void draw_banded(SDL_Renderer* renderer, const Tilemap* map, int x, int y, int k,
                        SDL_Texture* tex, const bool* mask, uint32_t mask_id, int biome,
                        const SDL_Rect* src, const SDL_Rect* dst) {
    if (!tex || biome < 0) return;
    auto paint = [&](SDL_Texture* t, uint32_t rgb) {
        SDL_Color p = fc_snap(rgb >> 16 & 255, rgb >> 8 & 255, rgb & 255);
        SDL_SetTextureColorMod(t, p.r, p.g, p.b);
        SDL_RenderCopy(renderer, t, src, dst);
    };
    paint(tex, s_biomes[biome].track[k]);
    EdgeFringe fr;
    biome_fringe(map, x, y, &fr);
    for (int i = 0; i < fr.count; i++) {
        const GroundBiome& o = s_biomes[fr.biome[i]];
        if (!o.track[k]) continue;                          // a waterline is drawn as one, not as two grounds mixing
        if (SDL_Texture* t = track_cut_tex(renderer, mask, mask_id, fr.config[i], fr.variant)) paint(t, o.track[k]);
    }
}


// The track over tile (x, y), drawn at (sx, sy): the band, then the paving.
// Each lies lower than its tiles, so a tile shows the bottom rows of the tile
// above it and all but the bottom rows of its own.
static void draw_track(SDL_Renderer* renderer, const Tilemap* map, int x, int y, int sx, int sy, int size) {
    for (int k = 0; k < 2; k++) {                           // band, paving
        const int drop = TRACK_DROP + k;
        for (int part = 0; part < 2; part++) {              // the tile above's rows, then this one's
            TrackPart t;
            const int ty = y - 1 + part;
            int r0 = part ? 0 : 16 - drop, rows = part ? 16 - drop : drop, to = part ? drop : 0;
            SDL_Rect src = { 0, r0, 16, rows };
            SDL_Rect dst = { sx, sy + to * size / 16, size, (to + rows) * size / 16 - to * size / 16 };
            if (!track_part(map, x, ty, &t)) continue;
            if (t.slant != SLANT_NONE) {
                draw_banded(renderer, map, x, ty, k, s_slant_tex[t.slant + 1][k], s_slant_on[t.slant + 1][k],
                            2048u + (uint32_t)(t.slant + 1) * 2 + k, t.biome, &src, &dst);
                continue;
            }
            if (t.road)
                draw_banded(renderer, map, x, ty, k, s_track_tex[t.on][k][t.config], s_track_on[t.on][k][t.config],
                            (uint32_t)(t.on * 2 + k) * 256 + (uint32_t)t.config, t.biome, &src, &dst);
        }
    }
}
// A town's street cell at (x, y): its two tones drawn as the track's are,
// over the town's ground and its fringe. (The masks' ids follow the track's.)
static void draw_street(SDL_Renderer* renderer, const Tilemap* map, int x, int y, int tile, int sx, int sy, int size) {
    int idx = tile - TILE_TOWN0_BASE;
    int cell = (idx / TOWN0_SHEET_COLS - STREET_ROW0) * STREET_COLS + idx % TOWN0_SHEET_COLS;
    SDL_Rect dst = { sx, sy, size, size };
    for (int k = 0; k < 2; k++)
        draw_banded(renderer, map, x, y, k, s_street_tex[cell][k], s_street_on[cell][k],
                    1024u + (uint32_t)cell * 2 + k, track_biome(map, x, y), nullptr, &dst);
}

// depth_pass=false: draw all tiles except depth-marked ones.
// depth_pass=true:  draw only depth-marked tiles (call after player_draw).
void tilemap_jitter_tile(int tx, int ty) { s_tile_jitter[tile_key(tx, ty)] = world_ms(); }
int tilemap_shake_px(Uint64 hit_at, float z) {
    if (!hit_at) return 0;
    float elapsed = (world_ms() - hit_at) / 1000.0f;
    return elapsed < JITTER_DUR ? (int)(sinf(elapsed * 80.0f) * 4.0f * z) : 0;
}
// How far across a struck tile (tree, rock, yard wall) is drawn as it shakes.
static int tile_shake(int tx, int ty, float z) {
    auto jit = s_tile_jitter.find(tile_key(tx, ty));
    return jit == s_tile_jitter.end() ? 0 : tilemap_shake_px(jit->second, z);
}

static void tilemap_draw_impl(const Tilemap* map, const Camera* cam, SDL_Renderer* renderer,
                               bool depth_pass, const SDL_Rect* window = nullptr) {
    float z = cam->zoom;
    int draw_size = (int)(TILE_SIZE * z);
    if (draw_size < 1) draw_size = 1;

    int start_x = (int)floorf(cam->x / TILE_SIZE);
    int start_y = (int)floorf(cam->y / TILE_SIZE);
    int tiles_wide = (int)(cam->screen_w / z / TILE_SIZE) + 2;
    int tiles_tall = (int)(cam->screen_h / z / TILE_SIZE) + 2;
    int end_x = start_x + tiles_wide;
    int end_y = start_y + tiles_tall;

    // Clamped on the hard-border axis only. On the wrap axis the view runs
    // straight over the seam: the loop walks the unwrapped range, places each
    // tile by its unwrapped coordinate, and reads it by its canonical one.
    if (s_wrap_axis != WRAP_X) {
        if (start_x < 0)        start_x = 0;
        if (end_x > MAP_WIDTH)  end_x = MAP_WIDTH;
    }
    if (s_wrap_axis != WRAP_Y) {
        if (start_y < 0)        start_y = 0;
        if (end_y > MAP_HEIGHT) end_y = MAP_HEIGHT;
    }

    if (window) {       // only these tiles, unwrapped: the caller has set a clip
        start_x = window->x; end_x = window->x + window->w;
        start_y = window->y; end_y = window->y + window->h;
    }

    for (int uy = start_y; uy < end_y; uy++) {
        for (int ux = start_x; ux < end_x; ux++) {
            const int x = wrap_x(ux), y = wrap_y(uy);
            bool is_depth = (map->depth_layer[y][x] != 0);
            int screen_x = cam_px(cam, ux * TILE_SIZE);
            int screen_y = cam_py(cam, uy * TILE_SIZE);

            // Helper: how far a struck tile (tree, rock, yard wall) shakes
            // Which sheet column a tree draws from: two kinds on ordinary
            // ground (cols 16, 17), two conifers on snow (18, 19), half and
            // half by position. The canopy (row 0) and the trunk (row 1) are
            // drawn in different passes and must agree, so both ask here.
            auto tree_col = [&](int tx, int ty2) -> int { return tree_col_at(map, tx, ty2); };
            auto tree_jox = [&](int tx, int ty2) -> int { return tile_shake(tx, ty2, z); };

            // Helper: draw a 2-tile tree's canopy (top sprite) for the tile at (tx, ty2).
            // Canopy is rendered one tile above ty2 using dst_top.
            auto draw_tree_canopy = [&](int tx, int ty2, int sx, int sy) {
                int col = tree_col(tx, ty2);
                int jox = tree_jox(tx, ty2);
                SDL_Rect src_top = { col * 16, 0 * 16, 16, 16 };
                SDL_Rect dst_top = { sx + jox, sy, draw_size, draw_size };
                if (s_town0_tex) SDL_RenderCopy(renderer, s_town0_tex, &src_top, &dst_top);
            };

            if (depth_pass) {
                // Depth pass: town tile only — grass already drawn in base pass, before player
                if (is_depth) blit_tile(renderer, map->tiles[y][x], screen_x, screen_y, draw_size);
                // Draw canopy for any 2-tile tree whose trunk is in the row below (y+1).
                int bx = x, by = y + 1;
                bool below = in_world(&bx, &by);
                if (below && map->overlay[by][bx] == TILE_TREE) {
                    draw_tree_canopy(bx, by, screen_x, screen_y);
                }
                // Steam off a hot spring: the puff rising, each tile a quarter
                // turn of the loop off its neighbours so the water does not
                // breathe in step.
                if (is_steam_cell(map->overlay[y][x])) {
                    unsigned int phase = ((unsigned int)x * 2654435761u ^ (unsigned int)y * 40503u) >> 16;
                    int frame = (int)((world_ms() / AMBIENT_FRAME_MS + phase) % AMBIENT_FRAMES);   // the world's beat (core.h)
                    blit_tile(renderer, steam_cell(frame), screen_x, screen_y - draw_size, draw_size);   // rising off the water into the air
                }
                if (below && map->overlay[by][bx] == TILE_DEAD_TREE) {
                    int jox = tree_jox(bx, by);
                    SDL_Rect src_top = { 20 * 16, 0 * 16, 16, 16 };
                    SDL_Rect dst_top = { screen_x + jox, screen_y, draw_size, draw_size };
                    if (s_town0_tex) SDL_RenderCopy(renderer, s_town0_tex, &src_top, &dst_top);
                }
                // A crown is drawn over whatever shares its tile, but art that
                // stands in front of the tree -- a nearer limb of the great oak,
                // a wall -- goes back over it, as over the player: the tree's
                // feet are the foot of its trunk, the bottom of the tile below.
                if (below && (map->overlay[by][bx] == TILE_TREE || map->overlay[by][bx] == TILE_DEAD_TREE)) {
                    ArtAt art[3];
                    int n = art_cells_at(map, x, y, art);
                    for (int i = 0; i < n; i++)
                        tilemap_draw_cell_over(renderer, art[i].id,
                                               screen_x + tree_jox(art[i].shake_x, art[i].shake_y), screen_y,
                                               draw_size, ux * TILE_SIZE, uy * TILE_SIZE,
                                               ux * TILE_SIZE, uy * TILE_SIZE, TILE_SIZE, TILE_SIZE,
                                               (uy + 2) * TILE_SIZE, art_src(map, x, y, art[i].id));
                }
                continue;
            }

            // Base pass: grass background drawn here (before player) for all town tiles
            {
                int tile_id = map->tiles[y][x];
                // A cliff draws as ground with its piece of the silhouette laid
                // over: the corners of that art are keyed out, and what belongs
                // behind them is the terrain the cliff stands in.
                int layers[6];
                int n_layers = cliff_art_layers(map, x, y, tile_id, layers);
                bool is_ring  = (n_layers == CLIFF_ART_HIDDEN);
                bool is_body  = (cliff_body_elev(tile_id) > 0);
                // Open ground can carry one piece of cliff art — the arch over a
                // one-tile tip, which lands on the cell above the tip. It keeps
                // its own cover: it is still the field it always was, with a
                // piece of outline laid over the bottom of it.
                bool is_cliff = is_ring || is_body
                             || (n_layers > 0 && cliff_is_face_tile(tile_id));
                if (is_ring) n_layers = 0;
                // A plateau's surface is its biome's ground; everything else its
                // own cover.
                //
                // There used to be a third arm here, for a cliff that is not a
                // plateau body — a ring, or a face written into the map as a
                // tile — which hunted outward for the ground it was level with.
                // Neither can happen any more. A ring needs cliff_art_layers()
                // to answer CLIFF_ART_HIDDEN and it only ever answers 0 to 6,
                // and a face has not been a tile since the band became something
                // drawn over whatever it lands on. is_cliff is still read below.
                const GroundCover* cover = is_body ? cliff_top_cover(tile_id)
                                                   : tile_cover(map, x, y);
                // A deck has no ground of its own; the sea shows past its slanted edges.
                if (is_boardwalk(tile_id)) cover = &COVER_WATER;
                // A cave's tile has no ground of its own, only the cave
                // glyph, and neither of its drawings covers the whole cell:
                // the mouth is drawn lifted off it and the ladder hole has
                // ground round it. What shows is a neighbour's ground -- the
                // one below first, which for a mouth is the ground the player
                // walks up on. The first neighbour that is not itself part of
                // an entrance -- a 2x2 stamp's other tiles have no ground
                // either -- and its plain tile where it has no cover: a
                // pyramid's court is path, and path is drawn as a tile, so
                // stopping at "no cover" showed the entrance's black glyph
                // through every gap in the art.
                int ground = tile_id;
                if (!cover && (is_cave_opening_cell(map->overlay[y][x]) ||
                               is_cave_ladder_cell(map->overlay[y][x]) ||
                               tile_id == TILE_DUNGEON_GRAVEYARD_SM ||
                               entrance_art_role(map->overlay[y][x]) == ART_STAMP)) {
                    static const int nb[4][2] = { {0, 1}, {-1, 0}, {1, 0}, {0, -1} };
                    for (int i = 0; i < 4; i++) {
                        int nx = x + nb[i][0], ny = y + nb[i][1];
                        if (!in_world(&nx, &ny)) continue;
                        int nt = map->tiles[ny][nx];
                        if (nt == TILE_DUNGEON ||
                            (nt >= TILE_DUNGEON_CAVE && nt <= TILE_DUNGEON_LARGE_TREE)) continue;
                        cover = cliff_body_elev(nt) > 0 ? cliff_top_cover(nt)
                                                        : tile_cover(map, nx, ny);
                        ground = nt;
                        break;
                    }
                }
                bool is_town = (tile_id >= TILE_TOWN0_BASE);
                if (cover)
                    blit_tile(renderer, cover_variant(map, x, y, cover), screen_x, screen_y, draw_size);
                else if (!is_cliff)
                    blit_tile(renderer, ground, screen_x, screen_y, draw_size);
                // The fringe of neighbouring ground, and over the ground and
                // its fringe the track worn into it.
                draw_biome_edges(renderer, map, x, y, screen_x, screen_y, draw_size, false);
                draw_track(renderer, map, x, y, screen_x, screen_y, draw_size);
                // The island's cell, painted in its rock and ore (cliff_paint.inc).
                for (int li = 0; li < n_layers; li++)
                    if (!cliff_paint_draw(renderer, map, x, y, screen_x, screen_y, draw_size))
                        blit_tile(renderer, layers[li], screen_x, screen_y, draw_size);
                if (!is_cliff && is_town) {
                    // A street is the track carried on: drawn in its ground's trail tones, not from the sheet
                    if (is_street_cell(tile_id) && s_street_tex[0][1]) draw_street(renderer, map, x, y, tile_id, screen_x, screen_y, draw_size);
                    else blit_tile(renderer, tile_id, screen_x, screen_y, draw_size);
                }
                // A cave mouth is cut into a wall, so it has to be painted over
                // the wall. Every other tile is drawn before the cliff layers,
                // which is right for ground the band falls across and wrong for
                // the one hole that is supposed to show through it.
                // The cave mouth's mound replaces the glyph: it is lifted off
                // its cells, so the glyph would show beneath it.
                bool mouth = is_cave_mouth_cell(map->overlay[y][x]);
                if (!mouth && !is_cave_ladder_cell(map->overlay[y][x]) &&
                    entrance_art_role(map->overlay[y][x]) != ART_STAMP &&
                    (tile_id == TILE_DUNGEON ||
                    (tile_id >= TILE_DUNGEON_CAVE && tile_id <= TILE_DUNGEON_LARGE_TREE)))
                    // A small graveyard's way in is what is left under the
                    // gravestone that hid it: the cave's ladder down, in plain
                    // stone. It is drawn from the tile rather than laid in the
                    // overlay because the tile is all a broken stone writes.
                    blit_tile(renderer, tile_id == TILE_DUNGEON_GRAVEYARD_SM
                                        ? cave_ladder_cell(MAT_STONE) : tile_id,
                              screen_x, screen_y, draw_size);
                // The mound lies over the wall, raised CAVE_MOUTH_LIFT_AY art
                // rows; its key pixels let the band through round it. Under a
                // raised jamb, from its outer edge in to the opening, the
                // ground is laid first: the jamb's toothed foot stands on it,
                // rather than over the wall's dark foot it used to cover.
                if (mouth) {
                    int ov = map->overlay[y][x];
                    int c0, c1;
                    if (cave_mouth_strip(ov, &c0, &c1) && y + 1 < MAP_HEIGHT) {
                        const GroundCover* g = tile_cover(map, x, y + 1);
                        if (g) {
                            SDL_Rect clip = { screen_x + c0 * draw_size / 16,
                                              screen_y + (16 - CAVE_MOUTH_LIFT_AY) * draw_size / 16,
                                              (c1 - c0) * draw_size / 16,
                                              CAVE_MOUTH_LIFT_AY * draw_size / 16 };
                            SDL_Rect old; SDL_bool had = SDL_RenderIsClipEnabled(renderer);
                            SDL_RenderGetClipRect(renderer, &old);
                            SDL_RenderSetClipRect(renderer, &clip);
                            blit_tile(renderer, cover_variant(map, x, y, g), screen_x, screen_y, draw_size);
                            SDL_RenderSetClipRect(renderer, had ? &old : NULL);
                        }
                    }
                    blit_tile(renderer, ov, screen_x,
                              screen_y - CAVE_MOUTH_LIFT_AY * draw_size / 16, draw_size);
                }
            }
            if (is_depth) continue;

            // An oasis's stones, over its shore and under its palms
            if (int rc = oasis_ring_cell(map, x, y)) blit_tile(renderer, rc, screen_x, screen_y, draw_size);

            // Draw overlay (trees, rocks, gold ore) on top
            int ov = map->overlay[y][x];
            // Structure entrances and yard walls, all of it here, under the
            // player; tilemap_draw_over_player then lays over the player
            // what stands in front of them.
            {
                ArtAt art[3];
                int n = art_cells_at(map, x, y, art);
                for (int i = 0; i < n; i++)
                    blit_tile(renderer, art_src(map, x, y, art[i].id), screen_x + tree_jox(art[i].shake_x, art[i].shake_y),
                              screen_y, draw_size);
            }
            if (is_cave_mouth_cell(ov) || entrance_art_role(ov) != ART_NONE || is_yard_wall(ov) ||
                is_oasis_mark(ov) || is_node(ov)) {
                // already painted, over the cliff, or just above -- or drawn
                // in the depth pass, over the player
            } else if (ov == TILE_TREE) {
                // Each tree tile is fully independent.
                // Every tree is two tiles tall: the trunk here, the canopy in
                // the depth pass above. tree_col() picks the kind.
                int jox = tree_jox(x, y);
                SDL_Rect src_bot = { tree_col(x, y) * 16, 1 * 16, 16, 16 };
                SDL_Rect dst_bot = { screen_x + jox, screen_y, draw_size, draw_size };
                if (s_town0_tex) SDL_RenderCopy(renderer, s_town0_tex, &src_bot, &dst_bot);
            } else if (ov == TILE_DEAD_TREE) {
                // Always 2-tile tall. Trunk drawn here, canopy in depth pass above.
                int jox = tree_jox(x, y);
                SDL_Rect src_bot = { 20 * 16, 1 * 16, 16, 16 };
                SDL_Rect dst_bot = { screen_x + jox, screen_y, draw_size, draw_size };
                if (s_town0_tex) SDL_RenderCopy(renderer, s_town0_tex, &src_bot, &dst_bot);
            } else if (ov != 0) {
                // Anything else in the overlay -- the signpost and the like --
                // over the base, shaking when struck. A deck in the wasteland
                // is a causeway: the same cell in stone, a row down the sheet
                // (tools/stone_deck.py).
                int id = is_boardwalk(ov) && stone_deck_at(map, x, y) ? ov + TOWN0_SHEET_COLS : ov;
                blit_tile(renderer, id, screen_x + tree_jox(x, y), screen_y, draw_size);
            }
            // A tree, rock or ore drawn over art sharing its tile -- the top of
            // a yard wall rising into it from the tile below -- and the art
            // that stands in front of it goes back over it, as over the
            // player: the thing's foot is the bottom of its tile.
            if (ov != 0 && !is_cave_mouth_cell(ov) && entrance_art_role(ov) == ART_NONE &&
                !is_yard_wall(ov) && !is_oasis_mark(ov) && !is_node(ov)) {
                ArtAt art[3];
                int n = art_cells_at(map, x, y, art);
                for (int i = 0; i < n; i++)
                    tilemap_draw_cell_over(renderer, art[i].id,
                                           screen_x + tree_jox(art[i].shake_x, art[i].shake_y), screen_y,
                                           draw_size, ux * TILE_SIZE, uy * TILE_SIZE,
                                           ux * TILE_SIZE, uy * TILE_SIZE, TILE_SIZE, TILE_SIZE,
                                           (uy + 1) * TILE_SIZE, art_src(map, x, y, art[i].id));
            }
        }
    }
}

void tilemap_draw_base(const Tilemap* map, const Camera* cam, SDL_Renderer* renderer, float) {
    tilemap_draw_impl(map, cam, renderer, false);
}

void tilemap_draw_depth(const Tilemap* map, const Camera* cam, SDL_Renderer* renderer, float) {
    tilemap_draw_impl(map, cam, renderer, true);
}

void tilemap_draw_cell_over(SDL_Renderer* renderer, int id, int sx, int sy, int draw_size,
                            float wx, float wy, float x, float y, float w, float h, float feet_y, int src_id) {
    const ArtCellDepth* d = tilemap_art_depth(id);
    if (!d || !s_town0_tex) return;
    const float AP = TILE_SIZE / 16.0f;                          // world pixels an art pixel
    // the art rows and columns of the cell the sprite covers
    int ay0 = (int)floorf((y - wy) / AP), ay1 = (int)ceilf((y + h - wy) / AP);
    int ax0 = (int)floorf((x - wx) / AP), ax1 = (int)ceilf((x + w - wx) / AP);
    if (ay0 < 0) ay0 = 0;
    if (ay1 > 16) ay1 = 16;
    if (ax0 < 0) ax0 = 0;
    if (ax1 > 16) ax1 = 16;
    int rel = (src_id >= 0 ? src_id : id) - TILE_TOWN0_BASE;    // drawn from src_id, if given; its depth is id's
    int col = rel % TOWN0_SHEET_COLS, row = rel / TOWN0_SHEET_COLS;
    for (int ay = ay0; ay < ay1; ay++) {
        auto front = [&](int px) {
            int dr = d->drop[ay * 16 + px];
            return dr != 255 && wy + (ay + dr + 0.5f) * AP > feet_y;
        };
        for (int ax = ax0; ax < ax1; ) {
            if (!front(ax)) { ax++; continue; }
            int run = ax;
            while (ax < ax1 && front(ax)) ax++;
            SDL_Rect src = { col * 16 + run, row * 16 + ay, ax - run, 1 };
            SDL_Rect dst = { sx + run * draw_size / 16, sy + ay * draw_size / 16,
                             ax * draw_size / 16 - run * draw_size / 16,
                             (ay + 1) * draw_size / 16 - ay * draw_size / 16 };
            SDL_RenderCopy(renderer, s_town0_tex, &src, &dst);
        }
    }
}

// The rock of tile (tx, ty) -- at (ux, uy) in the box's frame, (sx, sy) on the
// screen -- that stands in front of feet at feet_y, over the box: every pixel
// whose column of rock ends nearer the viewer than the feet do. The foot of a
// wall is the bottom of its rock, not of the tile, and a wall runs on over the
// tiles below, so the column is followed down to wherever it ends.
static void cliff_draw_over(const Tilemap* map, SDL_Renderer* renderer, int tx, int ty, int ux, int uy,
                            int sx, int sy, int draw_size, float x, float y, float w, float h, float feet_y) {
    int c = s_island_cell[ty][tx];
    if (!c || ISLAND_KIND[c] != 1) return;
    const float AP = TILE_SIZE / 16.0f;
    float wx = ux * (float)TILE_SIZE, wy = uy * (float)TILE_SIZE;
    int ay0 = (int)floorf((y - wy) / AP), ay1 = (int)ceilf((y + h - wy) / AP);
    int ax0 = (int)floorf((x - wx) / AP), ax1 = (int)ceilf((x + w - wx) / AP);
    if (ay0 < 0) ay0 = 0;
    if (ay1 > 16) ay1 = 16;
    if (ax0 < 0) ax0 = 0;
    if (ax1 > 16) ax1 = 16;
    if (ax0 >= ax1 || ay0 >= ay1) return;
    static const int MAX_RUN = 16 * 12;        // no wall is deeper than this
    bool front[16][16] = {};
    for (int ax = ax0; ax < ax1; ax++) {
        int ax_w = tx * 16 + ax;
        int foot = -1;                         // art row, the world's, just past the rock
        for (int ay = ay1 - 1; ay >= ay0; ay--) {
            int ay_w = ty * 16 + ay;
            if (!cliff_rock_at(map, ax_w, ay_w)) { foot = -1; continue; }
            if (foot < 0) {
                foot = ay_w + 1;
                while (foot < ay_w + MAX_RUN && cliff_rock_at(map, ax_w, foot)) foot++;
            }
            front[ay][ax] = wy + (foot - ty * 16) * AP > feet_y;
        }
    }
    for (int ay = ay0; ay < ay1; ay++)
        for (int ax = ax0; ax < ax1; ) {
            if (!front[ay][ax]) { ax++; continue; }
            int run = ax;
            while (ax < ax1 && front[ay][ax]) ax++;
            cliff_paint_draw_run(renderer, map, tx, ty, run, ax, ay, sx, sy, draw_size);
        }
}

// Over the player -- the box (x, y, w, h) their sprite covers, in world
// pixels, their feet meeting the ground at feet_y -- every pixel of a
// structure entrance or a yard wall that stands in front of them: its ground
// line nearer the viewer than their feet. Only where the sprite is; elsewhere
// nothing is in front of anyone. Copied from the sheet a run at a time, at the
// place and scale the base pass drew them.
void tilemap_draw_over_player(const Tilemap* map, const Camera* cam, SDL_Renderer* renderer,
                              float x, float y, float w, float h, float feet_y) {
    float z = cam->zoom;
    int draw_size = (int)(TILE_SIZE * z);
    if (draw_size < 1) return;
    for (int uy = (int)floorf(y / TILE_SIZE); uy <= (int)floorf((y + h - 1) / TILE_SIZE); uy++) {
        for (int ux = (int)floorf(x / TILE_SIZE); ux <= (int)floorf((x + w - 1) / TILE_SIZE); ux++) {
            int tx = ux, ty = uy;
            if (!in_world(&tx, &ty)) continue;
            ArtAt art[3];
            int n = art_cells_at(map, tx, ty, art);
            int sx = cam_px(cam, ux * TILE_SIZE), sy = cam_py(cam, uy * TILE_SIZE);
            for (int i = 0; i < n; i++)
                tilemap_draw_cell_over(renderer, art[i].id, sx + tile_shake(art[i].shake_x, art[i].shake_y, z),
                                       sy, draw_size, ux * TILE_SIZE, uy * TILE_SIZE, x, y, w, h, feet_y,
                                       art_src(map, tx, ty, art[i].id));
            cliff_draw_over(map, renderer, tx, ty, ux, uy, sx, sy, draw_size, x, y, w, h, feet_y);
            // A trunk or a sign whose foot is nearer than the feet: only the
            // sprite's sides can reach one, the tile being solid.
            int ov = map->overlay[ty][tx];
            if ((ov == TILE_TREE || ov == TILE_DEAD_TREE || ov == SIGN_CELL) && (uy + 1) * TILE_SIZE > feet_y) {
                if (ov == SIGN_CELL) {
                    blit_tile(renderer, ov, sx + tile_shake(tx, ty, z), sy, draw_size);
                } else if (s_town0_tex) {
                    SDL_Rect src = { (ov == TILE_TREE ? tree_col_at(map, tx, ty) : 20) * 16, 1 * 16, 16, 16 };
                    SDL_Rect dst = { sx + tile_shake(tx, ty, z), sy, draw_size, draw_size };
                    SDL_RenderCopy(renderer, s_town0_tex, &src, &dst);
                }
            }
        }
    }
    // A cave mouth's jambs, whose foot is nearer than the feet. They are drawn
    // lifted, so a tile a row below the box can reach into it; the middle
    // column is the way in, and its dark is walked into rather than behind.
    for (int uy = (int)floorf(y / TILE_SIZE); uy <= (int)floorf((y + h - 1) / TILE_SIZE) + 1; uy++) {
        for (int ux = (int)floorf(x / TILE_SIZE); ux <= (int)floorf((x + w - 1) / TILE_SIZE); ux++) {
            int tx = ux, ty = uy, dx, dy;
            if (!in_world(&tx, &ty) || !cave_mouth_pos(map->overlay[ty][tx], &dx, &dy) || dx == 1) continue;
            float foot = (uy + CAVE_MOUTH_H - dy) * (float)TILE_SIZE - CAVE_MOUTH_LIFT_AY * TILE_SIZE / 16.0f;
            if (foot <= feet_y) continue;
            blit_tile(renderer, map->overlay[ty][tx], cam_px(cam, ux * TILE_SIZE),
                      cam_py(cam, uy * TILE_SIZE) - CAVE_MOUTH_LIFT_AY * draw_size / 16, draw_size);
        }
    }
}

// The island back over the player behind it: every pixel of the box, padded
// for the bicycle, from the outline down, as the ground pass drew it. Its top,
// the outline, the rock and whatever stands up there are all in that pass.
void tilemap_draw_behind_cover(const Tilemap* map, const Camera* cam, SDL_Renderer* renderer,
                               float x, float y, float w, float h) {
    if (!s_behind_on) return;
    x -= 10.0f; w += 20.0f; y -= 8.0f; h += 8.0f;
    int c0 = std::max(behind_col(x), 0), c1 = std::min(behind_col(x + w - 1), s_behind.n - 1);
    float bottom = y + h;
    float col0_x = x + wrap_dpx(s_behind.x0 * 2.0f - x);    // column 0, in the box's frame
    float row0_y = y + wrap_dpy(s_behind.y0 * 2.0f - y);
    for (int c = c0; c <= c1; ) {
        int run = c, top = s_behind.top[c];
        while (c <= c1 && s_behind.top[c] == top) c++;
        float wx0 = col0_x + run * 2.0f, wx1 = col0_x + c * 2.0f, wy0 = row0_y + top * 2.0f;
        if (wy0 >= bottom) continue;
        int sx0 = cam_px(cam, wx0), sy0 = cam_py(cam, wy0);
        SDL_Rect clip = { sx0, sy0, cam_px(cam, wx1) - sx0, cam_py(cam, bottom) - sy0 };
        int tx0 = (int)floorf(wx0 / TILE_SIZE), tx1 = (int)floorf((wx1 - 1) / TILE_SIZE);
        int ty0 = (int)floorf((wy0 - 16.0f) / TILE_SIZE), ty1 = (int)floorf((bottom - 1) / TILE_SIZE) + 1;
        SDL_Rect tiles = { tx0, ty0, tx1 - tx0 + 1, ty1 - ty0 + 1 };
        SDL_RenderSetClipRect(renderer, &clip);
        tilemap_draw_impl(map, cam, renderer, false, &tiles);
    }
    SDL_RenderSetClipRect(renderer, nullptr);
}

// Every outline in the world walked from its north, the feet flooded through
// the way behind it as the game moves them: none may come out on a plateau.
void tilemap_behind_audit(const Tilemap* map, BehindAudit* a) {
    *a = {};
    a->first_x = a->first_y = -1;
    const bool was = s_behind_on;
    std::unordered_set<long long> seen;
    const int FEET = (HB_X2 - HB_X1) / 2;
    for (int ty = 0; ty < MAP_HEIGHT; ty++)
        for (int tx = 0; tx < MAP_WIDTH; tx++) {
            int cell = s_island_cell[ty][tx];
            if (!cell || ISLAND_KIND[cell] != 2) continue;
            for (int ay = 0; ay < 16; ay++)
                for (int ax = 0; ax < 16; ax++) {
                    if (!((s_cliff_ink[cell][ay] >> ax) & 1)) continue;
                    int wx = tx * 16 + ax, wy = ty * 16 + ay;
                    if (seen.count(art_key(wx, wy))) continue;
                    BackRun r;
                    a->runs++;
                    if (!back_run_trace(map, wx, wy, &r, &seen)) continue;
                    s_behind = r;
                    s_behind_on = true;
                    int lo = 0, hi = 0;
                    for (int i = 0; i < r.n; i++) { lo = std::min(lo, r.top[i]); hi = std::max(hi, r.red[i]); }
                    const int PAD = 10;
                    int w = r.n + 2 * PAD, h = hi - lo + 2 * PAD;
                    int bx = r.x0 - PAD, by = r.y0 + lo - PAD;
                    std::vector<char> solid((size_t)w * h), fit((size_t)w * h, 0), reached((size_t)w * h, 0);
                    for (int y = 0; y < h; y++)
                        for (int x = 0; x < w; x++)
                            solid[(size_t)y * w + x] = tilemap_behind_solid(map, (bx + x) * 2.0f + 1.0f, (by + y) * 2.0f + 1.0f);
                    for (int y = 0; y + FEET <= h; y++)
                        for (int x = 0; x + FEET <= w; x++) {
                            bool ok = true;
                            for (int j = 0; j < FEET && ok; j++)
                                for (int i = 0; i < FEET && ok; i++) ok = !solid[(size_t)(y + j) * w + x + i];
                            fit[(size_t)y * w + x] = ok;
                        }
                    std::vector<int> stack;
                    for (int i = 0; i < r.n; i++) {        // feet just north of the outline, centred on column i
                        if (r.red[i] - r.top[i] < BEHIND_MIN_DEPTH) continue;
                        int x = i + PAD - FEET / 2, y = r.top[i] - lo + PAD - FEET;
                        if (x < 0 || y < 0 || x + FEET > w || y + FEET > h) continue;
                        size_t k = (size_t)y * w + x;
                        if (fit[k] && !reached[k]) { reached[k] = 1; stack.push_back((int)k); }
                    }
                    a->usable += !stack.empty();
                    bool escaped = false;
                    while (!stack.empty()) {
                        int k = stack.back();
                        stack.pop_back();
                        a->positions++;
                        int x = k % w, y = k / w;
                        // Clear of the run's columns on ground raised this high: out on the top.
                        int cl = bx + x - r.x0, cr = cl + FEET - 1;
                        int mx = bx + x + FEET / 2, my = by + y + FEET - 1;
                        int ttx = (mx >= 0 ? mx : mx - 15) / 16, tty = (my >= 0 ? my : my - 15) / 16;
                        if ((cr < 0 || cl >= r.n) && in_world(&ttx, &tty) && s_cliff_elev[tty][ttx] >= r.level) escaped = true;
                        // Clear of the outline again is the way out, and the flood stops.
                        bool in = false;
                        for (int c = std::max(cl, 0); c <= std::min(cr, r.n - 1) && !in; c++)
                            in = by + y + FEET - 1 - r.y0 >= r.top[c] - 1;
                        if (!in) continue;
                        const int q[4][2] = { { x - 1, y }, { x + 1, y }, { x, y - 1 }, { x, y + 1 } };
                        for (auto& n : q) {
                            if (n[0] < 0 || n[1] < 0 || n[0] >= w || n[1] >= h) continue;
                            size_t nk = (size_t)n[1] * w + n[0];
                            if (fit[nk] && !reached[nk]) { reached[nk] = 1; stack.push_back((int)nk); }
                        }
                    }
                    if (escaped) {
                        a->escapes++;
                        if (a->first_x < 0) { a->first_x = (r.x0 + r.n / 2) / 16; a->first_y = (r.y0 + lo) / 16; }
                    }
                }
        }
    s_behind_on = was;
}

// The tree crowns the depth pass draws over the box (x, y, w, h), world
// pixels, of trees standing behind feet at feet_y: the foot of the trunk,
// the bottom of the tile below the crown, higher up than the feet. Each a
// tile's world rect, unwrapped as the box is; up to max of them.
int tilemap_canopy_cells(const Tilemap* map, float x, float y, float w, float h, float feet_y,
                         SDL_Rect* out, int max) {
    int n = 0;
    for (int uy = (int)floorf(y / TILE_SIZE); uy <= (int)floorf((y + h - 1) / TILE_SIZE); uy++) {
        if ((uy + 2) * TILE_SIZE >= feet_y) break;   // this row's trees and all below stand in front
        for (int ux = (int)floorf(x / TILE_SIZE); ux <= (int)floorf((x + w - 1) / TILE_SIZE); ux++) {
            int bx = ux, by = uy + 1;
            if (!in_world(&bx, &by)) continue;
            int ov = map->overlay[by][bx];
            if (ov != TILE_TREE && ov != TILE_DEAD_TREE) continue;
            if (n < max) out[n++] = { ux * TILE_SIZE, uy * TILE_SIZE, TILE_SIZE, TILE_SIZE };
        }
    }
    return n;
}

// ── Public: debug tile-grid overlay ─────────────────────────────────────────
// Same idea as dungeon.cpp's version -- one box per TILE_SIZE cell in view --
// but the label here is the tileset (col,row) a tile draws from rather than
// its world (tx,ty), since that's the coordinate system assets/tileset.png
// edits are actually made in. Exact for anything stored directly as a
// TOWN0 sheet id (cliffs, roads, buildings, dungeon entrances). Ground
// cover (grass, sand, snow...) picks its exact cell per-position at draw
// time via GroundCover variants rather than from tile_id directly, so those
// fall back to the stored id's own naive col,row, which won't always be the
// specific variant actually drawn there.
void tilemap_draw_debug_grid(const Tilemap* map, const Camera* cam, SDL_Renderer* renderer) {
    float z   = cam->zoom;
    int   tsz = (int)(TILE_SIZE * z);
    if (tsz < 1) tsz = 1;

    int tx0 = (int)floorf(cam->x / TILE_SIZE) - 1;
    int ty0 = (int)floorf(cam->y / TILE_SIZE) - 1;
    int tx1 = tx0 + (int)(cam->screen_w / tsz) + 3;
    int ty1 = ty0 + (int)(cam->screen_h / tsz) + 3;
    // Clamped on the hard-border axis only, as the tile draw is: the cells
    // are placed unwrapped and their labels read from the canonical tile.
    if (s_wrap_axis != WRAP_X) {
        if (tx0 < 0) tx0 = 0;
        if (tx1 > MAP_WIDTH)  tx1 = MAP_WIDTH;
    }
    if (s_wrap_axis != WRAP_Y) {
        if (ty0 < 0) ty0 = 0;
        if (ty1 > MAP_HEIGHT) ty1 = MAP_HEIGHT;
    }

    fc_draw_color(renderer, 0, 255, 0, 110);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
    for (int ty = ty0; ty < ty1; ty++) {
        for (int tx = tx0; tx < tx1; tx++) {
            int sx = cam_px(cam, tx * TILE_SIZE);
            int sy = cam_py(cam, ty * TILE_SIZE);
            SDL_Rect r = { sx, sy, tsz, tsz };
            SDL_RenderDrawRect(renderer, &r);
        }
    }
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);

    if (tsz >= 24) {   // labels need room; skip them at small zoom rather than smear illegible text
        for (int ty = ty0; ty < ty1; ty++) {
            for (int tx = tx0; tx < tx1; tx++) {
                int sx = cam_px(cam, tx * TILE_SIZE);
                int sy = cam_py(cam, ty * TILE_SIZE);
                int tile_id = map->tiles[wrap_y(ty)][wrap_x(tx)];
                char buf[16];
                if (tile_id >= TILE_TOWN0_BASE) {
                    int idx = tile_id - TILE_TOWN0_BASE;
                    SDL_snprintf(buf, sizeof(buf), "%d:%d", idx % TOWN0_SHEET_COLS, idx / TOWN0_SHEET_COLS);
                } else {
                    SDL_snprintf(buf, sizeof(buf), "ID%d", tile_id);
                }
                draw_text(renderer, buf, sx + 1, sy + 1, 1, 60, 255, 60);
            }
        }
    }
}

    // Priority order for block sampling: higher = wins over lower tiles in block.
    // TREE and ROCK have priority 0 so they render as grass (not drawn separately).
    static const int tile_priority[] = {
        0, 3, 0, 2, 1, 0, 2, 2, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 2, // 0-22: GRASS..POND (PATH a track)
        0,                                                                         // 23: GOLD_ORE → hidden
        1, 1, 1, 1, 1,                                                            // 24-28: snow cliffs
        1, 1, 1, 1, 1,                                                            // 29-33: wasteland cliffs
        0, 0, 0, 0, 0,                                                            // 34-38: side tiles → hidden
        0, 0, 0, 0, 0,                                                            // 39-43: SW corners → hidden
        0, 0, 0, 0, 0,                                                            // 44-48: SE corners → hidden
        0, 0, 0, 0, 0,                                                            // 49-53: NW inner corners → hidden
        0, 0, 0, 0, 0,                                                            // 54-58: NE inner corners → hidden
        2,                                                                         // 59: DUNGEON → always show
        2,                                                                         // 60: BLUEPRINT → always show
        2,                                                                         // 61: VILLAGE_PLACEHOLDER → always show
        2,                                                                         // 62: CASTLE_PLACEHOLDER → always show
        // Both tables used to stop here, so anything past 62 sampled as grass.
        // A road network is most of what a map is for, so it wins its block
        // outright: three tiles wide sampled every few tiles would vanish more
        // often than not at any lower priority.
        0, 0, 0, 0, 0, 0, 0, 0,                                                   // 63-70: dungeon markers → hidden
        0,                                                                         // 71: DEAD_TREE → hidden
        3, 3,                                                                      // 72-73: waste trail and its deck
        0, 0, 0, 0, 0,                                                            // 74-78: legacy east sides → unused
        0, 0, 0,                                                                   // 79-81: legacy backs → unused
        4, 3,                                                                      // 82-83: ROAD (wins over a trail), ROAD_BRIDGE
    };
    static const SDL_Color tile_colors[] = {
        { 30,  90,  30, 255}, // GRASS  (dark green = dense forest)
        {150, 110,  70, 255}, // PATH   → a track, as ROAD (castle, graveyard and pyramid grounds)
        { 20,  70,  20, 255}, // TREE   → darker green
        { 30,  90, 200, 255}, // WATER
        {100,  95,  88, 255}, // CLIFF   elev 1
        { 30,  90,  30, 255}, // ROCK   → grass
        { 30,  90, 200, 255}, // RIVER
        { 30,  90, 200, 255}, // HUB
        {120, 113, 104, 255}, // CLIFF_2 elev 2
        {140, 132, 120, 255}, // CLIFF_3 elev 3
        {160, 150, 136, 255}, // CLIFF_4 elev 4
        {180, 168, 152, 255}, // CLIFF_5 elev 5
        { 60, 160,  60, 255}, // CLIFF_EDGE_1 → hidden (grass)
        { 60, 160,  60, 255}, // CLIFF_EDGE_2 → hidden
        { 60, 160,  60, 255}, // CLIFF_EDGE_3 → hidden
        { 60, 160,  60, 255}, // CLIFF_EDGE_4 → hidden
        { 60, 160,  60, 255}, // CLIFF_EDGE_5 → hidden
        {200, 170,  95, 255}, // SAND
        {220, 235, 255, 255}, // SNOW
        { 62,  28,  14, 255}, // WASTELAND (its fill, 3e1c0e)
        { 44,  12,  71, 255}, // LAVA (the void, 2c0c47)
        { 80, 160,  40, 255}, // MEADOW
        { 30,  90, 200, 255}, // POND
        { 60,  55,  50, 255}, // GOLD_ORE → hidden (dark)
        {130, 160, 195, 255}, // CLIFF_SNOW_1  (24)
        {122, 152, 188, 255}, // CLIFF_SNOW_2  (25)
        {114, 144, 180, 255}, // CLIFF_SNOW_3  (26)
        {106, 136, 173, 255}, // CLIFF_SNOW_4  (27)
        { 98, 128, 165, 255}, // CLIFF_SNOW_5  (28)
        { 52,  38,  28, 255}, // CLIFF_WASTE_1 (29)
        { 60,  44,  32, 255}, // CLIFF_WASTE_2 (30)
        { 68,  50,  36, 255}, // CLIFF_WASTE_3 (31)
        { 76,  56,  40, 255}, // CLIFF_WASTE_4 (32)
        { 85,  62,  44, 255}, // CLIFF_WASTE_5 (33)
        { 60, 160,  60, 255}, // CLIFF_SIDE_1    (34) → hidden
        { 60, 160,  60, 255}, // CLIFF_SIDE_2    (35) → hidden
        { 60, 160,  60, 255}, // CLIFF_SIDE_3    (36) → hidden
        { 60, 160,  60, 255}, // CLIFF_SIDE_4    (37) → hidden
        { 60, 160,  60, 255}, // CLIFF_SIDE_5    (38) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_SW_1 (39) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_SW_2 (40) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_SW_3 (41) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_SW_4 (42) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_SW_5 (43) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_SE_1 (44) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_SE_2 (45) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_SE_3 (46) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_SE_4 (47) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_SE_5 (48) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_NW_1 (49) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_NW_2 (50) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_NW_3 (51) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_NW_4 (52) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_NW_5 (53) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_NE_1 (54) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_NE_2 (55) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_NE_3 (56) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_NE_4 (57) → hidden
        { 60, 160,  60, 255}, // CLIFF_CORNER_NE_5 (58) → hidden
        {  5,   0,  15, 255}, // DUNGEON              (59) → dark purple dot
        {255,   0, 255, 255}, // BLUEPRINT            (60) → bright magenta
        {255, 140,   0, 255}, // VILLAGE_PLACEHOLDER  (61) → orange
        {255, 255, 255, 255}, // CASTLE_PLACEHOLDER   (62) → white
        { 30,  90,  30, 255}, // DUNGEON_CAVE         (63) → hidden
        { 30,  90,  30, 255}, // DUNGEON_RUINS        (64) → hidden
        { 30,  90,  30, 255}, // DUNGEON_GRAVEYARD_SM (65) → hidden
        { 30,  90,  30, 255}, // DUNGEON_GRAVEYARD_LG (66) → hidden
        { 30,  90,  30, 255}, // DUNGEON_OASIS        (67) → hidden
        { 30,  90,  30, 255}, // DUNGEON_PYRAMID      (68) → hidden
        { 30,  90,  30, 255}, // DUNGEON_STONEHENGE   (69) → hidden
        { 30,  90,  30, 255}, // DUNGEON_LARGE_TREE   (70) → hidden
        { 30,  90,  30, 255}, // DEAD_TREE            (71) → hidden
        {150, 110,  70, 255}, // WASTE_TRAIL          (72) → a trail: the road's colour, thinner on the ground
        {120,  95,  65, 255}, // WASTE_BRIDGE         (73)
        { 30,  90,  30, 255}, // CLIFF_SIDE_E_1       (74) → unused
        { 30,  90,  30, 255}, // CLIFF_SIDE_E_2       (75) → unused
        { 30,  90,  30, 255}, // CLIFF_SIDE_E_3       (76) → unused
        { 30,  90,  30, 255}, // CLIFF_SIDE_E_4       (77) → unused
        { 30,  90,  30, 255}, // CLIFF_SIDE_E_5       (78) → unused
        { 30,  90,  30, 255}, // CLIFF_BACK_1         (79) → unused
        { 30,  90,  30, 255}, // CLIFF_BACK_2         (80) → unused
        { 30,  90,  30, 255}, // CLIFF_BACK_3         (81) → unused
        {150, 110,  70, 255}, // ROAD                 (82) → light track, reads over forest
        {185, 150, 105, 255}, // ROAD_BRIDGE          (83) → lighter deck over water
    };
    static const int NUM_MM_COLORS = (int)(sizeof(tile_colors) / sizeof(tile_colors[0]));

// The map colour of the size x size block of tiles at (x, y): its
// highest-priority tile's.
static SDL_Color minimap_block_color(const Tilemap* map, int x, int y, int size) {
    int best_id = TILE_GRASS;
    int best_pri = -1;
    int x1 = x + size < MAP_WIDTH  ? x + size : MAP_WIDTH;
    int y1 = y + size < MAP_HEIGHT ? y + size : MAP_HEIGHT;
    for (int by = y; by < y1; by++) {
        for (int bx = x; bx < x1; bx++) {
            int id = map->tiles[by][bx];
            // A track is no longer written into the tile, so sample its
            // layer too -- at the priority the table already gives it,
            // which is the highest there is and deliberately so: three
            // tiles wide sampled every few tiles would vanish more often
            // than not at anything lower.
            if (map->route[by][bx])
                id = (map->route[by][bx] == ROUTE_ROAD) ? TILE_ROAD : TILE_WASTE_TRAIL;
            // A town's or a village's street is a town-sheet cell, past the
            // colour table, so it sampled as grass: it is road on the map.
            else if (is_street_cell(id))
                id = TILE_ROAD;
            if (id >= 0 && id < NUM_MM_COLORS && tile_priority[id] > best_pri) {
                best_pri = tile_priority[id];
                best_id  = id;
            }
        }
    }
    return tile_colors[best_id];
}

void explore_mark(uint8_t explored[EXPLORE_H][EXPLORE_W], float player_x, float player_y) {
    int cx = (int)(player_x / TILE_SIZE) / EXPLORE_CELL, cy = (int)(player_y / TILE_SIZE) / EXPLORE_CELL;
    for (int y = cy - 1; y <= cy + 1; y++)
        for (int x = cx - 1; x <= cx + 1; x++)
            if (x >= 0 && x < EXPLORE_W && y >= 0 && y < EXPLORE_H) explored[y][x] = 1;
}

// The player's map: a window of the world around them, a few pixels a tile,
// showing only the country they have been through. They are always its
// centre; px, the pixels a tile, is its zoom.
// ponytail: the window stops at the world's edge (black beyond) rather than
// wrapping across the seam; wrap the tile lookups if the seam is ever
// somewhere a player lingers.
SDL_Color minimap_mark_color(int kind) {
    static const SDL_Color C[3] = { {255, 255, 255, 255}, {255, 160, 40, 255}, {255, 80, 200, 255} };   // town, village, lead
    return C[kind >= 0 && kind < 3 ? kind : 2];
}
// A mark on its spot: a square in a black edge, a town's the largest; a lead
// flashes as the player's dot does. dim: a settlement already walked to.
static void minimap_mark_draw(SDL_Renderer* renderer, int cx, int cy, int kind, bool dim) {
    SDL_Color c = minimap_mark_color(kind);
    if (kind == MARK_LEAD && ((SDL_GetTicks() / MINIMAP_FLASH_MS) & 1)) c = { 255, 190, 235, 255 };   // paler, not a town's white
    if (dim) { c.r /= 2; c.g /= 2; c.b /= 2; }
    int h = kind == MARK_VILLAGE ? 2 : 3;
    fc_draw_color(renderer, 0, 0, 0, 255);
    SDL_Rect edge = { cx - h - 1, cy - h - 1, 2 * h + 3, 2 * h + 3 };
    SDL_RenderFillRect(renderer, &edge);
    fc_draw_color(renderer, c.r, c.g, c.b, 255);
    SDL_Rect body = { cx - h, cy - h, 2 * h + 1, 2 * h + 1 };
    SDL_RenderFillRect(renderer, &body);
}
// A mark off the map's window: a stepped arrow at (cx, cy) on the frame,
// pointing the way (ax, ay: one of the four, the mark's greater axis).
static void minimap_mark_arrow(SDL_Renderer* renderer, int cx, int cy, int ax, int ay, int kind, bool dim) {
    SDL_Color c = minimap_mark_color(kind);
    if (kind == MARK_LEAD && ((SDL_GetTicks() / MINIMAP_FLASH_MS) & 1)) c = { 255, 190, 235, 255 };   // paler, not a town's white
    if (dim) { c.r /= 2; c.g /= 2; c.b /= 2; }
    for (int pass = 0; pass < 2; pass++) {       // the black edge, then the arrow in it
        int n = pass ? 4 : 5, back = pass ? 0 : 1;
        if (pass) fc_draw_color(renderer, c.r, c.g, c.b, 255); else fc_draw_color(renderer, 0, 0, 0, 255);
        for (int i = 0; i < n; i++) {
            int half = n - 1 - i, along = (i - back) * 2;
            SDL_Rect r = ax ? SDL_Rect{ cx + ax * along - (ax < 0 ? 1 : 0), cy - half * 2 - 1, 2, half * 4 + 2 }
                            : SDL_Rect{ cx - half * 2 - 1, cy + ay * along - (ay < 0 ? 1 : 0), half * 4 + 2, 2 };
            SDL_RenderFillRect(renderer, &r);
        }
    }
}
static bool mark_walked(const MapMark& m, const uint8_t explored[EXPLORE_H][EXPLORE_W]) {
    return m.kind != MARK_LEAD && m.tx >= 0 && m.tx < MAP_WIDTH && m.ty >= 0 && m.ty < MAP_HEIGHT &&
           explored[m.ty / EXPLORE_CELL][m.tx / EXPLORE_CELL];
}

void minimap_draw_local(const Tilemap* map, SDL_Renderer* renderer,
                        int screen_w, int screen_h, float player_x, float player_y,
                        int px,
                        const uint8_t explored[EXPLORE_H][EXPLORE_W],
                        const MapMark* marks, int num_marks)
{
    const int PX = px, SPAN = 384 / px;   // pixels a tile, tiles across a 384px window
    const int mw = SPAN * PX, mh = SPAN * PX;
    int ox = (screen_w - mw) / 2, oy = (screen_h - mh) / 2;
    int ptx = (int)(player_x / TILE_SIZE), pty = (int)(player_y / TILE_SIZE);
    int tx0 = ptx - SPAN / 2, ty0 = pty - SPAN / 2;
    auto seen = [&](int tx, int ty) {
        return tx >= 0 && tx < MAP_WIDTH && ty >= 0 && ty < MAP_HEIGHT &&
               explored[ty / EXPLORE_CELL][tx / EXPLORE_CELL];
    };

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    draw_nes_panel(renderer, ox - 4, oy - 4, mw + 8, mh + 8);
    for (int y = 0; y < SPAN; y++) {
        for (int x = 0; x < SPAN; x++) {
            if (!seen(tx0 + x, ty0 + y)) continue;   // unexplored: the panel's black
            SDL_Color c = minimap_block_color(map, tx0 + x, ty0 + y, 1);
            fc_draw_color(renderer, c.r, c.g, c.b, 255);
            SDL_Rect r = { ox + x * PX, oy + y * PX, PX, PX };
            SDL_RenderFillRect(renderer, &r);
        }
    }
    // What has been found: dungeon mouths in red, as on the whole-world map.
    for (int i = 0; i < map->num_dungeon_entrances; i++) {
        const DungeonEntrance* e = &map->dungeon_entrances[i];
        int x = e->x - tx0, y = e->y - ty0;
        if (x < 1 || x >= SPAN - 1 || y < 1 || y >= SPAN - 1 || !seen(e->x, e->y)) continue;
        fc_draw_color(renderer, 255, 0, 0, 255);
        SDL_Rect d = { ox + x * PX - 2, oy + y * PX - 2, 7, 7 };
        SDL_RenderFillRect(renderer, &d);
    }
    // And the landmarks come upon: yellow while the cache is unopened, grey after.
    for (int i = 0; i < map->num_landmarks; i++) {
        const LandmarkPlacement& l = map->landmarks[i];
        int x = l.x - tx0, y = l.y - ty0;
        if (x < 1 || x >= SPAN - 1 || y < 1 || y >= SPAN - 1 || !seen(l.x, l.y)) continue;
        if ((s_landmark_opened[i / 8] >> (i % 8)) & 1) fc_draw_color(renderer, 120, 120, 120, 255);
        else                                           fc_draw_color(renderer, 255, 220, 60, 255);
        SDL_Rect d = { ox + x * PX - 1, oy + y * PX - 1, 5, 5 };
        SDL_RenderFillRect(renderer, &d);
    }
    // The places he has been told of: on the spot if the window reaches it,
    // else an arrow on the frame, the short way round the world.
    for (int i = 0; i < num_marks; i++) {
        const MapMark& m = marks[i];
        int dx = wrap_dx(m.tx - ptx), dy = wrap_dy(m.ty - pty);
        bool dim = mark_walked(m, explored);
        if (abs(dx) < SPAN / 2 - 1 && abs(dy) < SPAN / 2 - 1) {
            minimap_mark_draw(renderer, ox + (SPAN / 2 + dx) * PX + PX / 2, oy + (SPAN / 2 + dy) * PX + PX / 2, m.kind, dim);
            continue;
        }
        int big = abs(dx) > abs(dy) ? abs(dx) : abs(dy), reach = mw / 2 - 6;
        int ex = ox + mw / 2 + (int)((long)dx * reach / big), ey = oy + mh / 2 + (int)((long)dy * reach / big);
        bool horiz = abs(dx) >= abs(dy);
        minimap_mark_arrow(renderer, ex, ey, horiz ? (dx < 0 ? -1 : 1) : 0, horiz ? 0 : (dy < 0 ? -1 : 1), m.kind, dim);
    }
    // A unique place marked for them (the bottle's letter): a red cross on it, or at the map's
    // edge the way it lies when it is further off than the map shows.
    for (int i = 0; i < POI_COUNT; i++) {
        if (!map->pois[i].laid || !(poi_states()[i] & POI_MARKED)) continue;
        int w, h;
        poi_size(i, &w, &h);
        float dx = (float)wrap_dx(map->pois[i].x + w / 2 - ptx), dy = (float)wrap_dy(map->pois[i].y + h / 2 - pty);
        float lim = SPAN / 2 - 3.0f, f = fmaxf(fabsf(dx), fabsf(dy)) > lim ? lim / fmaxf(fabsf(dx), fabsf(dy)) : 1.0f;
        int cx = ox + (int)((SPAN / 2 + dx * f) * PX), cy = oy + (int)((SPAN / 2 + dy * f) * PX);
        fc_draw_color(renderer, 255, 40, 40, 255);
        for (int k = -4; k <= 4; k++) {
            SDL_Rect a = { cx + k - 1, cy + k - 1, 3, 3 }, b = { cx + k - 1, cy - k - 1, 3, 3 };
            SDL_RenderFillRect(renderer, &a);
            SDL_RenderFillRect(renderer, &b);
        }
    }
    if ((SDL_GetTicks() / MINIMAP_FLASH_MS) & 1) fc_draw_color(renderer, 0, 255, 255, 255);
    else                                         fc_draw_color(renderer, 255, 255, 255, 255);
    SDL_Rect dot = { ox + (SPAN / 2) * PX - 2, oy + (SPAN / 2) * PX - 2, 7, 7 };
    SDL_RenderFillRect(renderer, &dot);
}

// The whole world on the player's map. Its picture is kept and painted again
// only when what it shows has changed: more country explored, or another
// world (told by where its settlements lie).
void minimap_draw_world(const Tilemap* map, SDL_Renderer* renderer,
                        int screen_w, int screen_h, float player_x, float player_y,
                        const uint8_t explored[EXPLORE_H][EXPLORE_W],
                        const MapMark* marks, int num_marks)
{
    enum { STEP = 8, MW = MAP_WIDTH / STEP, MH = MAP_HEIGHT / STEP };
    static SDL_Texture*  tex = nullptr;
    static SDL_Renderer* tex_ren = nullptr;
    static uint32_t      tex_key = 0;
    int ox = (screen_w - MW) / 2, oy = (screen_h - MH) / 2;

    uint32_t key = 2166136261u;
    for (int y = 0; y < EXPLORE_H; y++)
        for (int x = 0; x < EXPLORE_W; x++) key = (key ^ explored[y][x]) * 16777619u;
    key = (key ^ (uint32_t)(map->towns[1].x * 3001 + map->towns[1].y)) * 16777619u;
    for (int v = 0; v < map->num_villages; v++) key = (key ^ (uint32_t)(map->villages[v].x * 3001 + map->villages[v].y)) * 16777619u;
    key |= 1u;   // never 0: 0 is "nothing painted"
    if (tex && tex_ren != renderer) { SDL_DestroyTexture(tex); tex = nullptr; }
    if (!tex) {
        tex = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, MW, MH);
        tex_ren = renderer; tex_key = 0;
    }
    if (tex && tex_key != key) {
        void* pixels; int pitch;
        if (SDL_LockTexture(tex, nullptr, &pixels, &pitch) == 0) {
            for (int y = 0; y < MH; y++) {
                uint32_t* row = (uint32_t*)((uint8_t*)pixels + y * pitch);
                for (int x = 0; x < MW; x++) {
                    int tx = x * STEP, ty = y * STEP;
                    if (!explored[ty / EXPLORE_CELL][tx / EXPLORE_CELL]) { row[x] = 0xFF000000u; continue; }
                    SDL_Color c = minimap_block_color(map, tx, ty, STEP);
                    c = fc_snap(c.r, c.g, c.b);
                    row[x] = 0xFF000000u | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
                }
            }
            SDL_UnlockTexture(tex);
            tex_key = key;
        }
    }

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    draw_nes_panel(renderer, ox - 4, oy - 4, MW + 8, MH + 8);
    if (tex) { SDL_Rect dst = { ox, oy, MW, MH }; SDL_RenderCopy(renderer, tex, nullptr, &dst); }
    for (int i = 0; i < num_marks; i++) {
        const MapMark& m = marks[i];
        if (m.tx < 0 || m.tx >= MAP_WIDTH || m.ty < 0 || m.ty >= MAP_HEIGHT) continue;
        minimap_mark_draw(renderer, ox + m.tx / STEP, oy + m.ty / STEP, m.kind, mark_walked(m, explored));
    }
    if ((SDL_GetTicks() / MINIMAP_FLASH_MS) & 1) fc_draw_color(renderer, 0, 255, 255, 255);
    else                                         fc_draw_color(renderer, 255, 255, 255, 255);
    SDL_Rect dot = { ox + (int)(player_x / TILE_SIZE) / STEP - 2, oy + (int)(player_y / TILE_SIZE) / STEP - 2, 5, 5 };
    SDL_RenderFillRect(renderer, &dot);
}

// The test-mode map's layers (minimap_draw), bottom to top, each toggled by its number key.
// Every mark has a black edge so it stands off any ground; the dense layers (props)
// are drawn first, the rare ones larger and on top.
struct DebugLayer { const char* name; Uint8 r, g, b; int size; };
static const DebugLayer DEBUG_LAYERS[MAP_LAYER_COUNT] = {
    { "TOWN",     255, 255, 255, 7 },
    { "CASTLE",   255, 240,   0, 5 },
    { "VILLAGE",  255, 130,   0, 5 },
    { "BOSS",     255,   0,   0, 7 },      // red ringed in white
    { "DUNGEON",  255,   0,   0, 3 },
    { "LANDMARK",   0, 255, 255, 3 },
    { "PLACE",    255, 105, 180, 3 },      // the unique places (poi.h)
    { "PROPS",    150, 255,   0, 3 },      // prop groups (lay_props)
};
// Raw colours, not the game's palette (fc_draw_color): a test map's marks have to be told
// apart at a glance, and the palette has no pure yellow or cyan.
static void debug_mark(SDL_Renderer* renderer, int x, int y, int layer) {
    const DebugLayer& L = DEBUG_LAYERS[layer];
    const int lo = -(L.size / 2), n = L.size;
    const bool boss = layer == MAP_LAYER_BOSS;
    SDL_SetRenderDrawColor(renderer, boss ? 255 : 0, boss ? 255 : 0, boss ? 255 : 0, 255);
    SDL_Rect e = { x + lo - 1, y + lo - 1, n + 2, n + 2 };
    SDL_RenderFillRect(renderer, &e);
    if (boss) { SDL_SetRenderDrawColor(renderer, 0, 0, 0, 255); SDL_Rect b = { x + lo, y + lo, n, n }; SDL_RenderFillRect(renderer, &b); }
    SDL_SetRenderDrawColor(renderer, L.r, L.g, L.b, 255);
    SDL_Rect r = boss ? SDL_Rect{ x + lo + 1, y + lo + 1, n - 2, n - 2 } : SDL_Rect{ x + lo, y + lo, n, n };
    SDL_RenderFillRect(renderer, &r);
}

void minimap_draw(const Tilemap* map, SDL_Renderer* renderer,
                  int screen_w, int screen_h,
                  float player_x, float player_y,
                  unsigned seed, unsigned layers)
{
    // Pick a step size so the minimap fits within 80% of the screen
    int max_dim = (screen_w < screen_h ? screen_w : screen_h) * 4 / 5;
    int step = 1;
    while (MAP_WIDTH / step > max_dim || MAP_HEIGHT / step > max_dim)
        step++;
    const int mw = (MAP_WIDTH  / step);
    const int mh = (MAP_HEIGHT / step);
    int ox = (screen_w - mw) / 2;
    int oy = (screen_h - mh) / 2;

    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    draw_nes_panel(renderer, ox - 4, oy - 4, mw + 8, mh + 8);

    // The ground, painted once a world into a texture (it was 140,000 rects a frame).
    static SDL_Texture* ground = nullptr;
    static SDL_Renderer* ground_ren = nullptr;
    static uint32_t ground_key = 0;
    const uint32_t key = ((uint32_t)map->towns[0].x * 3001u + (uint32_t)map->towns[0].y) ^ (seed * 2654435761u) ^ (uint32_t)map->num_villages << 28 | 1u;
    if (ground && ground_ren != renderer) { SDL_DestroyTexture(ground); ground = nullptr; }
    if (!ground) { ground = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, mw, mh); ground_ren = renderer; ground_key = 0; }
    if (ground && ground_key != key) {
        void* pixels; int pitch;
        if (SDL_LockTexture(ground, nullptr, &pixels, &pitch) == 0) {
            for (int y = 0; y < mh; y++) {
                uint32_t* row = (uint32_t*)((uint8_t*)pixels + y * pitch);
                for (int x = 0; x < mw; x++) {
                    SDL_Color c = minimap_block_color(map, x * step, y * step, step);
                    c = fc_snap(c.r, c.g, c.b);
                    row[x] = 0xFF000000u | ((uint32_t)c.r << 16) | ((uint32_t)c.g << 8) | c.b;
                }
            }
            SDL_UnlockTexture(ground);
            ground_key = key;
        }
    }
    if (ground) { SDL_Rect dst = { ox, oy, mw, mh }; SDL_RenderCopy(renderer, ground, nullptr, &dst); }

    int count[MAP_LAYER_COUNT] = {};
    auto mark = [&](int layer, int tx, int ty) {
        count[layer]++;
        if (layers >> layer & 1) debug_mark(renderer, ox + tx / step, oy + ty / step, layer);
    };
    // bottom to top: the dense layers first, the rare ones over them
    for (const PropSite& g : s_prop_sites) mark(MAP_LAYER_PROPS, g.x, g.y);
    for (int i = 0; i < map->num_landmarks; i++) {
        const LandmarkPlacement& l = map->landmarks[i];
        mark(MAP_LAYER_LANDMARK, l.x + LANDMARK_KINDS[l.kind].w / 2, l.y + LANDMARK_KINDS[l.kind].h / 2);
    }
    for (int i = 0; i < map->num_dungeon_entrances; i++)
        mark(MAP_LAYER_DUNGEON, map->dungeon_entrances[i].x + 1, map->dungeon_entrances[i].y + 1);
    for (int i = 0; i < POI_COUNT; i++) {
        if (!map->pois[i].laid) continue;
        int w, h;
        poi_size(i, &w, &h);
        mark(MAP_LAYER_POI, map->pois[i].x + w / 2, map->pois[i].y + h / 2);
    }
    for (int i = 0; i < map->num_villages; i++)
        if (map->villages[i].x >= 0) mark(MAP_LAYER_VILLAGE, map->villages[i].x + VILLAGE_W / 2, map->villages[i].y + VILLAGE_H / 2);
    for (int i = 0; i < BOSS_SITE_COUNT; i++)
        if (map->boss_sites[i].x >= 0) mark(MAP_LAYER_BOSS, map->boss_sites[i].x, map->boss_sites[i].y);
    for (int i = 0; i < 4; i++)
        if (map->castles[i].x >= 0) mark(MAP_LAYER_CASTLE, map->castles[i].x + CASTLE_W / 2, map->castles[i].y + CASTLE_H / 2);
    for (const TownPlacement& t : map->towns) {
        if (t.x < 0) continue;
        int x0, y0, x1, y1;
        town_box(t, &x0, &y0, &x1, &y1);
        mark(MAP_LAYER_TOWN, (x0 + x1) / 2, (y0 + y1) / 2);
    }

    // Player — a flashing 5×5 square. It alternates between two bright colours
    // rather than blinking to nothing, so the marker never disappears on a map
    // you opened to find yourself, and the movement is what catches the eye.
    int px = ox + (int)(player_x / TILE_SIZE) / step;
    int py = oy + (int)(player_y / TILE_SIZE) / step;
    fc_draw_color(renderer, 0, 0, 0, 255);
    SDL_Rect pe = { px - 3, py - 3, 7, 7 };
    SDL_RenderFillRect(renderer, &pe);
    if ((SDL_GetTicks() / MINIMAP_FLASH_MS) & 1)
        fc_draw_color(renderer, 0, 255, 255, 255);
    else
        fc_draw_color(renderer, 255, 255, 255, 255);
    SDL_Rect dot = { px - 2, py - 2, 5, 5 };
    SDL_RenderFillRect(renderer, &dot);

    // The key, down the left: number, swatch, name, how many. Grey when switched off.
    for (int k = 0; k < MAP_LAYER_COUNT; k++) {
        const bool on = layers >> k & 1;
        int y = oy + k * 16;
        char buf[32];
        snprintf(buf, sizeof buf, "%d", k + 1);
        draw_text(renderer, buf, 6, y, 1, on ? 255 : 90, on ? 255 : 90, on ? 255 : 90);
        if (on) debug_mark(renderer, 22, y + 3, k);
        snprintf(buf, sizeof buf, "%s %d", DEBUG_LAYERS[k].name, count[k]);
        const Uint8 c = on ? 255 : 90;
        draw_text(renderer, buf, 32, y, 1, c, c, c);
    }
    draw_text(renderer, "1-8 TOGGLE", 6, oy + MAP_LAYER_COUNT * 16 + 6, 1, 160, 160, 160);
    SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
}

bool minimap_click_to_world(int screen_w, int screen_h, int mx, int my,
                             float* out_world_x, float* out_world_y)
{
    // Mirror the step/offset calculation from minimap_draw exactly
    int max_dim = (screen_w < screen_h ? screen_w : screen_h) * 4 / 5;
    int step = 1;
    while (MAP_WIDTH / step > max_dim || MAP_HEIGHT / step > max_dim)
        step++;
    const int mw = MAP_WIDTH  / step;
    const int mh = MAP_HEIGHT / step;
    int ox = (screen_w - mw) / 2;
    int oy = (screen_h - mh) / 2;

    // Check the click is inside the minimap rectangle
    if (mx < ox || mx >= ox + mw || my < oy || my >= oy + mh)
        return false;

    int tile_x = (mx - ox) * step;
    int tile_y = (my - oy) * step;
    *out_world_x = (float)(tile_x * TILE_SIZE);
    *out_world_y = (float)(tile_y * TILE_SIZE);
    return true;
}

// ---------------------------------------------------------------------------
// Tile hit / destruction
// ---------------------------------------------------------------------------
// Only tracks tiles that have taken at least one hit (memory-efficient).
static std::unordered_map<uint32_t, int> s_tile_hp;

// Returns the bottom-tile key and HP for a tree/rock at (tx,ty).
// For tall trees the bottom tile is the key so both tiles share the same pool.
static int tile_max_hp(const Tilemap* map, int tx, int ty) {
    int t = map->overlay[ty][tx];
    if (t == TILE_ROCK || is_yard_wall(t)) return 3;
    if (t == SIGN_CELL)      return 2;
    if (t == CHEST_OPEN_CELL) return 3;
    if (t == TILE_GOLD_ORE)  return 5;
    if (t == TILE_DEAD_TREE) return 3;
    if (t == TILE_TREE) {
        int ax = tx, ay = ty - 1;
        bool paired = in_world(&ax, &ay) && map->overlay[ay][ax] == TILE_TREE;
        return paired ? 4 : 2;
    }
    return 0;
}

static bool tile_is_harvestable(int t) {
    return t == TILE_TREE || t == TILE_DEAD_TREE || t == TILE_ROCK || t == TILE_GOLD_ORE || is_yard_wall(t) ||
           t == SIGN_CELL || t == CHEST_OPEN_CELL || is_prop_cell(t);
}

static HarvestTarget tile_target(int t) {
    if (t == TILE_TREE || t == TILE_DEAD_TREE || t == YARD_FENCE_MARK || t == SIGN_CELL || t == CHEST_OPEN_CELL) return HARVEST_TREE;
    if (t == TILE_ROCK || t == YARD_WALL_MARK)                         return HARVEST_ROCK;
    if (t == TILE_GOLD_ORE)                    return HARVEST_ORE;
    return HARVEST_OTHER;
}

static int tile_award(int t) {
    if (t == TILE_TREE || t == TILE_DEAD_TREE || t == YARD_FENCE_MARK || t == SIGN_CELL || t == CHEST_OPEN_CELL) return (int)RESOURCE_TREE;
    if (t == TILE_ROCK || t == YARD_WALL_MARK)                         return (int)RESOURCE_ROCK;
    if (t == TILE_GOLD_ORE)                    return (int)RESOURCE_GOLD;
    return -1;
}

// Lay what the player destroyed (persist.h) back over a freshly grown world:
// harvestable overlay tiles cleared, and a small graveyard whose hiding stone
// was broken shown open, as breaking it did (overworld_update). Run at the end
// of each generation phase, so it is the last word on those tiles.
static void apply_destroyed(Tilemap* map) {
    persist_tiles_each([](uint32_t key, void* ctx) {
        Tilemap* m = (Tilemap*)ctx;
        int tx = (int)(key % MAP_WIDTH), ty = (int)(key / MAP_WIDTH);
        if (ty < MAP_HEIGHT && tile_is_harvestable(m->overlay[ty][tx])) m->overlay[ty][tx] = 0;
    }, map);
    for (int i = 0; i < map->num_dungeon_entrances; i++) {
        const DungeonEntrance& e = map->dungeon_entrances[i];
        if (e.type != DUNGEON_ENT_GRAVEYARD_SM || e.partner_idx >= 0) continue;
        if (!persist_tile_has(tile_key(e.x, e.y))) continue;
        map->tiles[e.y][e.x]   = TILE_DUNGEON_GRAVEYARD_SM;
        map->overlay[e.y][e.x] = 0;
    }
}

// Strike a prop, its block's top left at (ox, oy): one blow to the whole of
// it, however many of its cells the swing crosses -- a blade passes over a
// big prop's cells a frame apart, so a blow PROP_BLOW_MS after the last is
// the same one. Broken, every cell of it goes, each kept gone (persist.h),
// and it pays its drops.
static std::unordered_map<uint32_t, Uint32> s_prop_struck;   // when each prop last took a blow
static const Uint32 PROP_BLOW_MS = 200;
static int prop_strike(Tilemap* map, int k, int ox, int oy, Weapon weapon, HarvestResult* out) {
    const PropKind& p = PROP_KINDS[k];
    if (p.hp == 0) return 0;                  // a building (the barns): no blow takes it, nor shakes it
    const uint32_t key = tile_key(ox, oy);
    const Uint32 now = world_ms();
    auto last = s_prop_struck.find(key);
    if (last != s_prop_struck.end() && now - last->second < PROP_BLOW_MS) return 0;
    s_prop_struck[key] = now;
    const float cx = (ox + p.w * 0.5f) * TILE_SIZE, cy = (oy + p.h - 0.5f) * TILE_SIZE;
    auto it = s_tile_hp.find(key);
    int hp = (it == s_tile_hp.end() ? p.hp : it->second) - weapon_harvest_damage(weapon, p.target);
    if (hp > 0) {
        s_tile_hp[key] = hp;
        s_tile_jitter[key] = now;
        harvest_add(out, cx, cy, -1, 0);
        return 0;
    }
    s_tile_hp.erase(key);
    s_tile_jitter.erase(key);
    s_prop_struck.erase(key);
    for (int j = 0; j < p.h; j++)
        for (int i = 0; i < p.w; i++) {
            int x = ox + i, y = oy + j, pk, pox, poy;
            if (!prop_origin(map, x, y, &pox, &poy, &pk) || pk != k || pox != ox || poy != oy) continue;
            in_world(&x, &y);
            map->overlay[y][x] = 0;
            persist_tile_add(tile_key(x, y));   // for good: the regrown world clears it again (apply_destroyed)
        }
    bool paid = false;
    for (int d = 0; d < 2; d++)
        if (p.item[d] >= 0) {
            harvest_add_item(out, cx, cy - d * TILE_SIZE * 0.5f, p.item[d], p.n[d]);
            paid = true;
        }
    if (!paid) harvest_add(out, cx, cy, -1, 1);
    return 1;
}

// Strike one tile. Returns 1 if it was destroyed.
static int tilemap_strike(Tilemap* map, int tx, int ty, Weapon weapon, HarvestResult* out) {
    int t = map->overlay[ty][tx];
    uint32_t key = tile_key(tx, ty);
    int pk, pox, poy;
    if (prop_origin(map, tx, ty, &pox, &poy, &pk)) return prop_strike(map, pk, pox, poy, weapon, out);

    auto it = s_tile_hp.find(key);
    int hp = (it == s_tile_hp.end()) ? tile_max_hp(map, tx, ty) : it->second;
    hp -= weapon_harvest_damage(weapon, tile_target(t));

    float cx = (tx + 0.5f) * TILE_SIZE;
    float cy = (ty + 0.5f) * TILE_SIZE;

    if (hp <= 0) {
        s_tile_hp.erase(key);
        s_tile_jitter.erase(key);
        if (is_landmark_cache(t)) {         // opened, not cleared away; what it held is the game's to pay (tilemap_take_opened_landmark)
            landmark_open(map, tx, ty);
            harvest_add(out, cx, cy, -1, 1);
            return 1;
        }
        map->overlay[ty][tx] = 0;
        persist_tile_add(key);   // for good: the regrown world clears it again (apply_destroyed)
        harvest_add(out, cx, cy, tile_award(t), 1);
        if (t == SIGN_CELL) harvest_add(out, cx, cy - TILE_SIZE / 2, (int)RESOURCE_ROCK, 1);   // and stone
        return 1;
    }

    s_tile_hp[key] = hp;
    s_tile_jitter[key] = world_ms();
    harvest_add(out, cx, cy, tile_award(t), 0);
    return 0;
}

// The tile box `r` pixels around a point. Clamped only on the hard-border
// axis: on the wrap axis it is walked unwrapped, so every distance measured in
// it is in one frame, and each tile is read through in_world().
static void tile_box(float px, float py, int r,
                     int* tx0, int* ty0, int* tx1, int* ty1) {
    *tx0 = (int)floorf((px - r) / TILE_SIZE);
    *ty0 = (int)floorf((py - r) / TILE_SIZE);
    *tx1 = (int)floorf((px + r) / TILE_SIZE);
    *ty1 = (int)floorf((py + r) / TILE_SIZE);
    if (s_wrap_axis != WRAP_X) {
        if (*tx0 < 0)          *tx0 = 0;
        if (*tx1 >= MAP_WIDTH) *tx1 = MAP_WIDTH - 1;
    }
    if (s_wrap_axis != WRAP_Y) {
        if (*ty0 < 0)           *ty0 = 0;
        if (*ty1 >= MAP_HEIGHT) *ty1 = MAP_HEIGHT - 1;
    }
}

// A harvestable tile at an unwrapped position, with its canonical index.
static bool harvestable_at(const Tilemap* map, int ux, int uy, int* tx, int* ty) {
    *tx = ux; *ty = uy;
    return in_world(tx, ty) && tile_is_harvestable(map->overlay[*ty][*tx]);
}

int tilemap_sweep(Tilemap* map, float px, float py, float radius,
                  float start_ang, float rel0, float rel1,
                  Weapon weapon, HarvestResult* out) {
    int tx0, ty0, tx1, ty1;
    tile_box(px, py, (int)radius, &tx0, &ty0, &tx1, &ty1);

    int struck = 0;
    for (int uy = ty0; uy <= ty1; uy++) {
        for (int ux = tx0; ux <= tx1; ux++) {
            int tx, ty;
            if (!harvestable_at(map, ux, uy, &tx, &ty)) continue;
            float cx = (ux + 0.5f) * TILE_SIZE;
            float cy = (uy + 0.5f) * TILE_SIZE;
            float dx = cx - px, dy = cy - py;
            if (dx*dx + dy*dy > radius * radius) continue;
            float rel = sweep_relative_angle(start_ang, dx, dy);
            if (rel < rel0 || rel >= rel1) continue;
            tilemap_strike(map, tx, ty, weapon, out);
            struck++;
        }
    }
    return struck;
}

int tilemap_thrust(Tilemap* map, float px, float py, float angle,
                   float half_width, float from, float to,
                   Weapon weapon, HarvestResult* out) {
    int tx0, ty0, tx1, ty1;
    tile_box(px, py, (int)to + TILE_SIZE, &tx0, &ty0, &tx1, &ty1);

    int struck = 0;
    for (int uy = ty0; uy <= ty1; uy++) {
        for (int ux = tx0; ux <= tx1; ux++) {
            int tx, ty;
            if (!harvestable_at(map, ux, uy, &tx, &ty)) continue;
            float cx = (ux + 0.5f) * TILE_SIZE;
            float cy = (uy + 0.5f) * TILE_SIZE;
            float along, side;
            thrust_project(angle, cx - px, cy - py, &along, &side);
            if (along < from || along >= to) continue;
            if (side < -half_width || side > half_width) continue;
            tilemap_strike(map, tx, ty, weapon, out);
            struck++;
        }
    }
    return struck;
}

int tilemap_strike_point(Tilemap* map, float x, float y,
                         Weapon weapon, HarvestResult* out) {
    int tx, ty;
    if (!harvestable_at(map, (int)floorf(x / TILE_SIZE), (int)floorf(y / TILE_SIZE), &tx, &ty))
        return 0;
    tilemap_strike(map, tx, ty, weapon, out);
    return 1;
}

int tilemap_try_hit(Tilemap* map, float px, float py, int range,
                    Weapon weapon, HarvestResult* out) {
    int tx0, ty0, tx1, ty1;
    tile_box(px, py, range, &tx0, &ty0, &tx1, &ty1);

    // A sweeping weapon takes everything in the box; anything else takes only
    // the nearest tile, which is the original single-target behaviour.
    if (weapon_sweeps(weapon.type)) {
        int struck = 0;
        for (int uy = ty0; uy <= ty1; uy++) {
            for (int ux = tx0; ux <= tx1; ux++) {
                int tx, ty;
                if (!harvestable_at(map, ux, uy, &tx, &ty)) continue;
                tilemap_strike(map, tx, ty, weapon, out);
                struck++;
            }
        }
        return struck;
    }

    float best_dist2 = (float)(range * range) * 2.0f + 1.0f;
    int best_tx = -1, best_ty = -1;
    for (int uy = ty0; uy <= ty1; uy++) {
        for (int ux = tx0; ux <= tx1; ux++) {
            int tx, ty;
            if (!harvestable_at(map, ux, uy, &tx, &ty)) continue;
            float dx = (ux + 0.5f) * TILE_SIZE - px;
            float dy = (uy + 0.5f) * TILE_SIZE - py;
            float d2 = dx*dx + dy*dy;
            if (d2 < best_dist2) { best_dist2 = d2; best_tx = tx; best_ty = ty; }
        }
    }
    if (best_tx < 0) return 0;

    tilemap_strike(map, best_tx, best_ty, weapon, out);
    return 1;
}

void tilemap_update(float /*dt*/) {
    for (auto it = s_tile_jitter.begin(); it != s_tile_jitter.end(); ) {
        float elapsed = (world_ms() - it->second) / 1000.0f;
        if (elapsed >= JITTER_DUR) it = s_tile_jitter.erase(it);
        else ++it;
    }
}

// Whether a tile is one the cliff reaches. Exposed so a probe can check the one
// rule the terrain must never break: every such tile belongs to the edge of
// something raised.
//
// One bit per level: every tile an island put rock or line on. The exact
// answer, per pixel, is cliff_pixel_solid(); this is the coarse one.
bool tilemap_face_at(int x, int y) {
    return in_world(&x, &y) && (s_cliff_face[y][x] & ((1 << CLIFF_LEVELS) - 1)) != 0;
}

// Whether a tree or a rock may not stand on a tile because of the cliff: on
// a wall, or on the tile under one, where a crown rising into the tile above
// would cover the foot of the wall or its line.
static bool cliff_bars_overlay(int x, int y) {
    return tilemap_face_at(x, y) || tilemap_face_at(x, y - 1);
}

int tilemap_cliff_elev_at(int x, int y) {
    return in_world(&x, &y) ? (int)s_cliff_elev[y][x] : 0;
}

int tilemap_biome_at(const Tilemap* map, int x, int y) {
    return in_world(&x, &y) ? biome_of(map, x, y) : TILE_GRASS;
}

int tilemap_ground_at(const Tilemap* map, int x, int y) {
    int biome = biome_at(map, x, y);
    return biome < 0 ? -1 : s_biomes[biome].tiles[0];
}

bool tilemap_cave_hole_at(const Tilemap* map, int x, int y) {
    return in_world(&x, &y) && !is_cave_mouth_cell(map->overlay[y][x]);   // as dress_cave_entrances draws it
}

bool tilemap_cliff_sealed_at(int x, int y) {
    return in_world(&x, &y) && (s_cliff_face[y][x] & CLIFF_FACE_SEALED) != 0;
}

void tilemap_debug_cave_tally(int* seen, int* sealed, int* placed,
                              long* sealed_tiles, long* placed_tiles) {
    if (seen)         *seen         = s_cave_seen;
    if (sealed)       *sealed       = s_cave_sealed;
    if (placed)       *placed       = s_cave_placed;
    if (sealed_tiles) *sealed_tiles = s_cave_sealed_tiles;
    if (placed_tiles) *placed_tiles = s_cave_placed_tiles;
}

// What the island drew on the tile, reduced to the one thing a tile-by-tile
// check wants to know: rock, line, or nothing.
char tilemap_cliff_draw_at(int x, int y) {
    if (!in_world(&x, &y)) return ' ';
    int c = s_island_cell[y][x];
    if (!c) return '.';
    return ISLAND_KIND[c] == 1 ? 'R' : ISLAND_KIND[c] == 2 ? 'L' : '.';
}

// There is no facing any more: the island decided which way each wall looks
// when it was drawn. Kept for the tools that print it.
float tilemap_cliff_facing_at(int x, int y) {
    (void)x; (void)y;
    return -2.0f;
}

// Whether the tile's own ground can be stood on, with nothing said about what
// is drawn over it. Split out because the cliff has two answers — a coarse one
// per tile and an exact one per pixel — and they want the same ground under
// them.
static bool tile_ground_walkable(const Tilemap* map, int tile_x, int tile_y) {
    switch (map->tiles[tile_y][tile_x]) {
        case TILE_GRASS:
        case TILE_PATH:
        case TILE_SAND:
        case TILE_SNOW:
        case TILE_WASTELAND:
        case TILE_WASTE_TRAIL:
        case TILE_WASTE_BRIDGE:
        case TILE_ROAD:
        case TILE_ROAD_BRIDGE:
        case TILE_MEADOW:
        // Elevated terrain top surfaces — the top of a plateau is walked on,
        // like any other ground. A cliff face has no id of its own to list
        // beside them: it is drawn over whatever terrace it falls on, so the
        // ground under one is still grass, and what closes it is the art.
        case TILE_CLIFF:        case TILE_CLIFF_2:      case TILE_CLIFF_3:
        case TILE_CLIFF_4:      case TILE_CLIFF_5:
        case TILE_CLIFF_SNOW_1: case TILE_CLIFF_SNOW_2: case TILE_CLIFF_SNOW_3:
        case TILE_CLIFF_SNOW_4: case TILE_CLIFF_SNOW_5:
        case TILE_CLIFF_WASTE_1: case TILE_CLIFF_WASTE_2: case TILE_CLIFF_WASTE_3:
        case TILE_CLIFF_WASTE_4: case TILE_CLIFF_WASTE_5:
        // Town/village/castle footprints — part of the overworld, fully walkable
        case TILE_BLUEPRINT:
        case TILE_VILLAGE_PLACEHOLDER:
        case TILE_CASTLE_PLACEHOLDER:
        // Dungeon entrance tiles — player must be able to walk onto them
        case TILE_DUNGEON:
        case TILE_DUNGEON_CAVE:
        case TILE_DUNGEON_RUINS:
        case TILE_DUNGEON_GRAVEYARD_SM:
        case TILE_DUNGEON_GRAVEYARD_LG:
        case TILE_DUNGEON_OASIS:
        case TILE_DUNGEON_PYRAMID:
        case TILE_DUNGEON_STONEHENGE:
        case TILE_DUNGEON_LARGE_TREE:
            return true;
        default:
            // Sheet tiles are walkable unless the editor marked them as solid
            if (map->tiles[tile_y][tile_x] >= TILE_TOWN0_BASE &&
                map->tiles[tile_y][tile_x] <= TILE_TOWN0_END)
                return map->coll[tile_y][tile_x] == 0;
            return false;
    }
}

bool tilemap_is_walkable(const Tilemap* map, int tile_x, int tile_y) {
    if (!in_world(&tile_x, &tile_y)) return false;

    // The cliff, coarsely: any tile it reaches is refused whole. That is a good
    // deal more ground than it actually closes — the exact answer is per pixel
    // and lives in cliff_pixel_solid() — but this is what a caller holding
    // nothing but a tile can be told, and being wrong the safe way is what such
    // a caller wants. It is also why nothing here reads the tile's own id
    // first: a face is drawn over whatever terrace it falls on, so the ground
    // beneath one is still grass and would answer yes.
    if (s_cliff_face[tile_y][tile_x] & ((1 << CLIFF_LEVELS) - 1)) return false;
    // A structure entrance or a yard wall the same way: any tile it stands on
    // at all, where the exact answer is art_pixel_solid.
    if (entrance_art_role(map->overlay[tile_y][tile_x]) == ART_SOLID ||
        is_yard_wall(map->overlay[tile_y][tile_x])) return false;

    return tile_ground_walkable(map, tile_x, tile_y);
}

// Which biome the smoothed field hands this pixel to. Only the hard-edged
// liquid treatment counts: a stippled ground fringe is two grounds mixing and
// moves no line, so it owns nothing. Matches the order the layers paint in, so
// the answer here is the colour on screen.
static int field_owner_at(const Tilemap* map, int tx, int ty, float px, float py) {
    int mine = biome_at(map, tx, ty);
    if (mine < 0) return -1;
    EdgeFringe fr;
    biome_fringe(map, tx, ty, &fr);
    if (fr.count == 0) return mine;

    int ax = (int)((px - tx * TILE_SIZE) * 16.0f / TILE_SIZE);
    int ay = (int)((py - ty * TILE_SIZE) * 16.0f / TILE_SIZE);
    if (ax < 0) ax = 0; else if (ax > 15) ax = 15;
    if (ay < 0) ay = 0; else if (ay > 15) ay = 15;

    // Half coverage flat — deliberately not shore_threshold's jittered line.
    // The roughness is there to make the bank look worn, and a hitbox that
    // followed it would catch on bumps too small to see. The two therefore
    // disagree, but only ever inside the jitter band: under a pixel, and always
    // hugging the drawn line rather than wandering off it.
    int owner = mine;
    for (int i = 0; i < fr.count; i++) {
        if (!biome_hard_edge(mine) && !biome_hard_edge(fr.biome[i])) continue;
        if (edge_coverage(fr.config[i], ax, ay) >= 0.5f) owner = fr.biome[i];
    }
    return owner;
}

bool tilemap_pixel_water(const Tilemap* map, float px, float py) {
    px = wrap_px(px);
    py = wrap_py(py);
    int tx = (int)floorf(px / TILE_SIZE);
    int ty = (int)floorf(py / TILE_SIZE);
    if (!in_bounds(tx, ty)) return false;
    if (map->tiles[ty][tx] == TILE_ROAD_BRIDGE) return false;   // on its deck, not in the water under it
    int owner = field_owner_at(map, tx, ty, px, py);
    return owner >= 0 && (owner == OASIS_BIOME || s_biomes[owner].cover == &COVER_WATER);
}

bool tilemap_pixel_void(const Tilemap* map, float px, float py) {
    px = wrap_px(px);
    py = wrap_py(py);
    int tx = (int)floorf(px / TILE_SIZE);
    int ty = (int)floorf(py / TILE_SIZE);
    if (!in_bounds(tx, ty)) return false;
    int t = map->tiles[ty][tx];
    if (t == TILE_WASTE_BRIDGE || t == TILE_ROAD_BRIDGE) return false;   // on its deck, not in the void under it
    int owner = field_owner_at(map, tx, ty, px, py);
    return owner >= 0 && s_biomes[owner].cover == &COVER_LAVA;
}

bool tilemap_low_obstacle(const Tilemap* map, float px, float py) {
    int tx = (int)floorf(wrap_px(px) / TILE_SIZE), ty = (int)floorf(wrap_py(py) / TILE_SIZE);
    if (!in_bounds(tx, ty)) return false;
    int ov = map->overlay[ty][tx];
    return is_prop_cell(ov) || ov == TILE_TREE || ov == TILE_DEAD_TREE || ov == TILE_ROCK
        || ov == TILE_GOLD_ORE || is_node(ov);
}

bool tilemap_pixel_solid(const void* vmap, float px, float py) {
    const Tilemap* map = static_cast<const Tilemap*>(vmap);
    // Canonical first: the hitbox's samples run over the seam as the player
    // does, and the sub-tile arithmetic below wants the pixel and its tile in
    // the same frame. Off the hard border is solid; that is the border.
    px = wrap_px(px);
    py = wrap_py(py);
    int tx = (int)floorf(px / TILE_SIZE);
    int ty = (int)floorf(py / TILE_SIZE);
    if (!in_bounds(tx, ty)) return true;

    // Solid ground cover — water and lava — is drawn along the smoothed field
    // rather than the tile grid, so their collision reads that same field.
    // Without this the edge you can see and the edge you can walk to disagree
    // by up to half a tile wherever the outline rounds a corner, which is very
    // visible against a hard edge. Everything else keeps the tile-grid answer.
    // A bridge is the exception, and has to be tested before the field: it is
    // a deck laid over the gap and the banks, and the feet cross on its planks
    // -- the floor of its drawing, to the pixel (DECK_FLOOR), whatever lies
    // under it. The rest of a deck's tile is the water or the lava it stands
    // in. (The deck was walkable to its tile edges, which left the feet on
    // water beside a slanted one, and stopped on its planks where a shore
    // rounded in under its end.)
    {
        int n = map->overlay[ty][tx] - (TILE_TOWN0_BASE + TOWN1_DECK_ROW0 * TOWN0_SHEET_COLS);
        if (n >= 0 && n < (int)(sizeof DECK_FLOOR / sizeof DECK_FLOOR[0])) {
            int ax = (int)((px - tx * TILE_SIZE) * 16.0f / TILE_SIZE);
            int ay = (int)((py - ty * TILE_SIZE) * 16.0f / TILE_SIZE);
            if (ax >= 0 && ax < 16 && ay >= 0 && ay < 16 && (DECK_FLOOR[n][ay] >> ax & 1)) return false;
        }
    }

    // The cave mouth's opening: the feet walk in over the checkered floor and
    // a few rows into the dark beyond it, and no further -- still well inside
    // the mouth tile, so the way in is still offered.
    if (is_cave_opening_cell(map->overlay[ty][tx])) {
        int ay = (int)((py - ty * TILE_SIZE) * 16.0f / TILE_SIZE);
        if (ay < CAVE_MOUTH_FLOOR_AY - CAVE_MOUTH_LIFT_AY) return true;
    }

    // A structure entrance and a yard wall close the ground they stand on, to
    // the pixel; what is only drawn over the ground does not.
    {
        int ax = (int)((px - tx * TILE_SIZE) * 16.0f / TILE_SIZE);
        int ay = (int)((py - ty * TILE_SIZE) * 16.0f / TILE_SIZE);
        if (ax < 0) ax = 0; else if (ax > 15) ax = 15;
        if (ay < 0) ay = 0; else if (ay > 15) ay = 15;
        if (art_pixel_solid(map, tx, ty, ax, ay)) {
            // A house's door lets the feet a step into it, as a cave's mouth
            // does: DOOR_STEP up from its foot, the whole door across. That
            // step is the door's hitbox (tilemap_door_at).
            bool step = false;
            for (int i = 0; i < map->num_doors && !step && ay >= 16 - DOOR_STEP * 16 / TILE_SIZE; i++) {
                const InteriorDoor& d = map->doors[i];
                step = ty == d.y && tx >= d.x && tx < d.x + d.w;
            }
            if (!step) return true;
        }
    }

    // The cliff is drawn along a contour through the middle of a cell too, and
    // is asked the same way the water is: which pixel, not which tile. The
    // whole-tile answer is half a tile out along every edge and most of a tile
    // out down a flank, and it is out the same way every time — outward, into
    // the grass — so the player is walled off from ground they can see is clear.
    // tilemap_is_walkable() is deliberately not the question asked here: it
    // gives the coarse answer, which would close the tile again.
    if (s_cliff_face[ty][tx] & ((1 << CLIFF_LEVELS) - 1)) {
        int ax = (int)((px - tx * TILE_SIZE) * 16.0f / TILE_SIZE);
        int ay = (int)((py - ty * TILE_SIZE) * 16.0f / TILE_SIZE);
        if (ax < 0) ax = 0; else if (ax > 15) ax = 15;
        if (ay < 0) ay = 0; else if (ay > 15) ay = 15;
        // Under a raised jamb the wall's foot is drawn over with ground, and
        // is walked as ground.
        if (cave_foot_lifted(map, tx, ty, ax, ay)) return false;
        if (cliff_pixel_solid(tx, ty, ax, ay)) return true;
        // The cave mouth's jambs close the ground as the rock they draw.
        // Only its side columns: the middle one is the way in.
        int ov = map->overlay[ty][tx];
        int dx, dy;
        if (cave_mouth_pos(ov, &dx, &dy)) {
            // Drawn lifted, so this pixel shows the sprite's row ay + lift,
            // which may be in the cell below -- or below the sprite entirely.
            int sy = ay + CAVE_MOUTH_LIFT_AY;
            dy += sy / 16; sy %= 16;
            if (dx != 1 && dy < CAVE_MOUTH_H && ((s_mouth_ink[dy][dx][sy] >> ax) & 1)) return true;
        }
    }

    int mine  = biome_at(map, tx, ty);
    int owner = field_owner_at(map, tx, ty, px, py);
    bool mine_is_solid = biome_solid(mine);

    if (biome_solid(owner)) {
        // ...except on the track at a bridge's end: the tile of track a deck
        // lies on or against. Where a bank comes to a point the shore rounds
        // in from both sides under the band, which is drawn over it, and what
        // was left between was too narrow for the feet to reach the deck.
        bool at_deck = !mine_is_solid && map->route[ty][tx] != ROUTE_NONE && is_deck_floor(map->overlay[ty][tx]);
        static const int nb[4][2] = { {0, -1}, {0, 1}, {-1, 0}, {1, 0} };
        for (int i = 0; i < 4 && !at_deck && !mine_is_solid && map->route[ty][tx] != ROUTE_NONE; i++) {
            int nx = tx + nb[i][0], ny = ty + nb[i][1];
            at_deck = in_world(&nx, &ny) && is_deck_floor(map->overlay[ny][nx]);
        }
        if (!at_deck) return true;
    }
    // A solid tile whose pixel the field gave to walkable ground is standable; asking
    // tile_ground_walkable here would call the whole tile solid and undo that.
    if (!mine_is_solid && !tile_ground_walkable(map, tx, ty)) return true;

    // Trees and the signpost live in the overlay — they're also solid. A rock
    // or an ore vein closes only its foot, above (art_pixel_solid).
    int ov = map->overlay[ty][tx];
    return ov == TILE_TREE || ov == TILE_DEAD_TREE || ov == SIGN_CELL;
}

// The nodes a lazy spawner just added (from `from` on) that the player broke
// before, in this world (persist.h): gone again. A hiding stone's entrance is
// already open -- apply_destroyed stamped it.
static void cull_destroyed_nodes(ResourceNodeList* resources, int from) {
    for (int i = from; i < resources->count; i++) {
        ResourceNode* n = &resources->nodes[i];
        bool gone = n->site >= 0 ? persist_oilbloom_has(n->site)
                                 : persist_tile_has(tile_key((int)(n->x / TILE_SIZE), (int)(n->y / TILE_SIZE)));
        if (gone) { n->alive = 0; n->reveal_tx = -1; }
    }
}

void tilemap_spawn_graveyard_nodes(Tilemap* map, ResourceNodeList* resources,
                                   int entrance_idx, unsigned int seed) {
    DungeonEntrance* e = &map->dungeon_entrances[entrance_idx];
    if (e->type != DUNGEON_ENT_GRAVEYARD_SM || e->gravestones_spawned) return;
    e->gravestones_spawned = 1;
    const int first = resources->count;

    // Per-entrance RNG so every graveyard has a unique layout
    unsigned int rng = seed
        ^ ((unsigned int)e->x * 73856093u)
        ^ ((unsigned int)e->y * 19349663u);

    // Count: 5–10 gravestones
    rng = rng * 1664525u + 1013904223u;
    int count = 5 + (int)((rng >> 16) % 6);

    // The hidden entrance gravestone sits directly on the entrance tile.
    // Pixel position: top-left of the tile.
    //
    // Skipped on a linked graveyard: worldgen stamps that mouth open so the
    // partner's tunnel has something to come up into, and a stone standing on
    // an open door hides a way in that is no longer hidden. Its share of the
    // handful goes to the scatter below instead, so the yard is not a stone
    // short for having a passage under it.
    int placed = 0;
    if (e->partner_idx < 0) {
        resource_nodes_add_gravestone(resources,
            (float)(e->x * TILE_SIZE), (float)(e->y * TILE_SIZE),
            1, TILE_DUNGEON_GRAVEYARD_SM, e->x, e->y);
        placed = 1;
    }

    // Scatter the remaining gravestones in a ~3-tile radius around the entrance.
    const int RADIUS = 3;
    for (int attempt = 0; attempt < 80 && placed < count; attempt++) {
        rng = rng * 1664525u + 1013904223u;
        int dx = (int)((rng >> 16) % (unsigned)(RADIUS * 2 + 1)) - RADIUS;
        rng = rng * 1664525u + 1013904223u;
        int dy = (int)((rng >> 16) % (unsigned)(RADIUS * 2 + 1)) - RADIUS;
        if (dx == 0 && dy == 0) continue; // entrance position is already taken

        // Canonical, so a stone beside the seam lands on the far side of it.
        int tx = e->x + dx, ty = e->y + dy;
        if (!in_world(&tx, &ty)) continue;
        if (!tilemap_is_walkable(map, tx, ty)) continue;
        // Same bank clearance the overlays get — a gravestone standing in
        // the shallows reads as a mistake rather than as a graveyard.
        if (!overlay_site_dry(map, tx, ty)) continue;
        if (tile_is_route(map, tx, ty)) continue;

        // Reject if another gravestone is already at this tile
        float wx = (float)(tx * TILE_SIZE), wy = (float)(ty * TILE_SIZE);
        bool conflict = false;
        for (int i = 0; i < resources->count; i++) {
            const ResourceNode* n = &resources->nodes[i];
            if (n->type != RESOURCE_GRAVESTONE) continue;
            if (fabsf(wrap_dpx(n->x - wx)) < (float)TILE_SIZE * 0.5f &&
                fabsf(wrap_dpy(n->y - wy)) < (float)TILE_SIZE * 0.5f) {
                conflict = true;
                break;
            }
        }
        if (conflict) continue;

        resource_nodes_add_gravestone(resources, wx, wy, 0, 0, -1, -1);
        placed++;
    }
    cull_destroyed_nodes(resources, first);
}

bool tilemap_spawn_oilbloom(Tilemap* map, ResourceNodeList* resources, unsigned int seed,
                            int site, float px, float py) {
    unsigned int rng = (seed ^ 0x0B100Du) + (unsigned int)site * 2654435761u;
    rng = rng * 1664525u + 1013904223u;
    int sx = (int)((rng >> 8) % MAP_WIDTH);
    rng = rng * 1664525u + 1013904223u;
    int sy = (int)((rng >> 8) % MAP_HEIGHT);

    const float RANGE = 1000.0f;   // pixels, as the graveyards
    float dx = wrap_dpx(px - (sx + 0.5f) * TILE_SIZE), dy = wrap_dpy(py - (sy + 0.5f) * TILE_SIZE);
    if (dx * dx + dy * dy > RANGE * RANGE) return false;

    // Rings outward from the point: the first open meadow wins, else the
    // first open grass seen on the way.
    const int SEARCH = 12;
    int gx = -1, gy = -1;
    for (int r = 0; r <= SEARCH; r++)
        for (int oy = -r; oy <= r; oy++)
            for (int ox = -r; ox <= r; ox++) {
                if (abs(ox) != r && abs(oy) != r) continue;   // this ring only
                int tx = sx + ox, ty = sy + oy;
                if (!in_world(&tx, &ty)) continue;
                int base = map->tiles[ty][tx];
                if (base != TILE_MEADOW && base != TILE_GRASS) continue;
                if (map->overlay[ty][tx] || !tilemap_is_walkable(map, tx, ty)) continue;
                if (!overlay_site_dry(map, tx, ty) || tile_is_route(map, tx, ty)) continue;
                if (base == TILE_MEADOW) { gx = tx; gy = ty; goto found; }
                if (gx < 0) { gx = tx; gy = ty; }
            }
found:
    if (gx >= 0) {
        const int first = resources->count;
        resource_nodes_add(resources, RESOURCE_OILBLOOM, (float)(gx * TILE_SIZE), (float)(gy * TILE_SIZE));
        if (resources->count > first) resources->nodes[first].site = site;
        cull_destroyed_nodes(resources, first);
    }
    return true;
}

void tilemap_spawn_graveyard_lg_nodes(Tilemap* map, ResourceNodeList* resources,
                                      int entrance_idx, unsigned int seed) {
    DungeonEntrance* e = &map->dungeon_entrances[entrance_idx];
    // Both visible-yard scales come here; only GRAVEYARD_SM, which hides its
    // entrance under a scattered handful instead, has a spawner of its own.
    if (e->type == DUNGEON_ENT_GRAVEYARD_SM ||
        !dungeon_is_graveyard(e->type) || e->gravestones_spawned) return;
    e->gravestones_spawned = 1;
    const int first = resources->count;

    unsigned int rng = seed
        ^ ((unsigned int)e->x * 73856093u)
        ^ ((unsigned int)e->y * 19349663u);

    // As many stones as the ground inside the fence has room for (the user,
    // 2026-12-19: "the ammount depender on how much surface area the
    // perimeter takes up"): one to every TILES_PER_STONE tiles inside. A
    // whole large yard's ~204 come to ~23, the middle of the 18-28 it always
    // had; a catacombs' ~660 to ~73; a yard whose fence moved in round water
    // or a road (yard_layout) fewer, by as much ground as it lost.
    const int TILES_PER_STONE = 9;
    int span, H;
    graveyard_yard_size(e->type, span, H);
    const int L = e->x - span / 2 - H, T = e->y - 1, B = T + H, sz = e->size + 1;
    auto in_outline = [&](int x, int y) {                // unwrapped, the outline's own frame
        return y > T && y < B && x > L + (B - y) && x < L + span + (B - y);
    };
    // The inside: the ground a walk from the door reaches without crossing a
    // wall, within the yard's outline. Walked out now rather than kept, as a
    // wall can be broken.
    std::unordered_set<long long> inside;
    std::vector<std::pair<int, int>> q;
    auto push = [&](int x, int y) {
        if (!in_outline(x, y)) return;
        long long k = (long long)y * 100000 + x;
        if (inside.count(k)) return;
        int wx = x, wy = y;
        if (!in_world(&wx, &wy) || !tilemap_is_walkable(map, wx, wy) || tile_is_route(map, wx, wy)) return;
        if (map->tiles[wy][wx] == TILE_DUNGEON_GRAVEYARD_LG) return;
        inside.insert(k);
        q.push_back({ x, y });
    };
    push(e->x, e->y + sz);
    for (size_t i = 0; i < q.size(); i++) {
        const int x = q[i].first, y = q[i].second;
        push(x + 1, y); push(x - 1, y); push(x, y + 1); push(x, y - 1);
    }
    const int area = (int)q.size();
    // not in the way in: a tile off the gate's gap at least, and off the door's front
    auto by_gate = [&](int x, int y) {
        for (int w = 0; w < 3; w++) {
            if (!(e->yard_gates & (1 << w))) continue;
            YardGate g;
            yard_gate(e->type, e->x, e->y, w, &g);
            for (int t = 0; t < 2; t++)
                if (abs(x - g.gap[t][0]) <= 1 && abs(y - g.gap[t][1]) <= 1) return true;
        }
        return y == e->y + sz && x >= e->x && x < e->x + sz;
    };
    // Its slots: the inside cells on a 2-tile grid that shears a column a row
    // as the walls do, so the stones stand in the yard's own rows whatever
    // shape the fence closed round.
    std::vector<std::pair<int, int>> slots;
    for (const auto& c : q) {
        const int x = c.first, y = c.second, dy = y - e->y;
        if (dy < 2 || (dy & 1) || !((x - (L + (B - y))) & 1) || by_gate(x, y)) continue;
        int tx = x, ty = y;                              // canonical, for the stone
        if (!in_world(&tx, &ty) || !overlay_site_dry(map, tx, ty)) continue;   // not in the shallows
        slots.push_back({ x, y });
    }
    std::sort(slots.begin(), slots.end());               // the flood's order is the map's; the shuffle's start is fixed
    const int count = std::min((int)slots.size(), (area + TILES_PER_STONE / 2) / TILES_PER_STONE);

    // Fisher-Yates shuffle, so which slots take stones is the yard's own
    for (int i = (int)slots.size() - 1; i > 0; i--) {
        rng = rng * 1664525u + 1013904223u;
        int j = (int)((rng >> 16) % (unsigned)(i + 1));
        std::swap(slots[i], slots[j]);
    }
    for (int i = 0; i < count; i++) {
        int tx = slots[i].first, ty = slots[i].second;   // canonical, so a stone beside the seam lands on the far side of it
        in_world(&tx, &ty);
        resource_nodes_add_gravestone(resources, (float)(tx * TILE_SIZE), (float)(ty * TILE_SIZE), 0, 0, -1, -1);
    }
    cull_destroyed_nodes(resources, first);
}
