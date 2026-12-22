// The unique places (include/poi.h), laid: included by src/tilemap.cpp, whose blocks, props
// and chest they are made of. A place is a list of pieces, each by the tile of its block's
// bottom left corner from the top left of the place's ground.
#include "pois.inc"

// Two grounds of the places' own, past the props' biomes: the shore (land a few tiles from the
// ocean) and the sea just off it (the Lone Chair's island).
enum { PB_COAST = PB_COUNT, PB_SEA };
struct PoiInfo { const char* name; int w, h; int ground; int from_home; int lookalike; bool trail; };
// ground: the biome (PropBiome); from_home: least tiles from the start; lookalike: the prop
// groups kept POI_LOOKALIKE tiles off it, so the odd one is not lost among its like (-1 none).
static const PoiInfo POIS[POI_COUNT] = {
    { "CHARCOAL BURNER",      14,  9, PB_FOREST, 200, TH_CAMP,   true  },
    { "SAME TREE",            11, 11, PB_FOREST, 300, -1,        false },
    { "MUSHROOM COURT",       11, 10, PB_FOREST, 300, -1,        false },
    { "DUELLING GROUND",      13, 10, PB_PLAINS, 250, TH_FARM,   true  },
    { "SCARECROW CIRCLE",     13, 11, PB_PLAINS, 250, TH_FARM,   false },
    { "LONG TABLE",           22,  8, PB_PLAINS, 200, TH_FARM,   true  },
    { "WAGON RING",           17, 13, PB_DESERT,   0, TH_TRAIL,  false },
    { "CACTUS MAN",            7,  7, PB_DESERT,   0, -1,        false },
    { "GIANT CHESSBOARD",     15,  9, PB_DESERT,   0, -1,        false },
    { "HOT SPRING",           11,  9, PB_SNOW,     0, -1,        true  },
    { "ICE SCULPTOR",         19, 12, PB_SNOW,     0, -1,        true  },
    { "ONE SET OF FOOTPRINTS", 26, 12, PB_SNOW,    0, -1,        false },
    { "RED CONGREGATION",     17, 16, PB_WASTE,    0, TH_REMAINS, false },
    { "LANTERN PATH",         19, 17, PB_WASTE,    0, TH_REMAINS, false },
    { "EYE IN THE POOL",       8,  7, PB_WASTE,    0, -1,        false },
    { "PIANO",                 8,  6, PB_FOREST, 250, -1,        false },
    { "BATHTUB",               9,  6, PB_FOREST, 250, -1,        false },
    { "LAUNDRY LINE",         12,  6, PB_FOREST, 200, TH_CAMP,   false },
    { "BANDSTAND",             9,  8, PB_PLAINS, 200, -1,        true  },
    { "GIANT'S BOOT",         10,  7, PB_PLAINS, 250, -1,        true  },
    { "FALLEN BALLOON",       11,  6, PB_PLAINS, 250, -1,        false },
    { "BIRDHOUSE POLE",        6,  7, PB_PLAINS, 200, TH_FARM,   false },
    { "GLASS PATCH",          10,  8, PB_DESERT,   0, -1,        false },
    { "GIANT HOURGLASS",       6,  6, PB_DESERT,   0, -1,        false },
    { "RAIN CLOUD",            7,  7, PB_DESERT,   0, -1,        false },
    { "DOOR IN THE SNOW",      6,  5, PB_SNOW,     0, -1,        false },
    { "ICE FISHING HOLE",      9,  6, PB_SNOW,     0, TH_ICE,    false },
    { "SNOW GLOBE",           10,  8, PB_SNOW,     0, TH_EXPEDITION, true },
    { "STAIRCASE",             8,  8, PB_WASTE,    0, TH_RUBBLE, false },
    { "THE BLANK",             8,  8, PB_WASTE,    0, -1,        false },
    { "BOTTLE SHORE",         12,  5, PB_COAST,    0, -1,        true  },
    { "LONE CHAIR",            7,  7, PB_SEA,      0, -1,        false },
};
// The animated pieces: frame 0 is laid, and each cell is drawn as the beat has it.
static const int POI_ANIM[][3] = {
    { PA_LAUNDRY_LINE_F0, PA_LAUNDRY_LINE_F1, PA_LAUNDRY_LINE_F2 }, { PA_HOURGLASS_F0, PA_HOURGLASS_F1, PA_HOURGLASS_F2 },
    { PA_RAIN_CLOUD_F0, PA_RAIN_CLOUD_F1, PA_RAIN_CLOUD_F2 },       { PA_SNOW_GLOBE_F0, PA_SNOW_GLOBE_F1, PA_SNOW_GLOBE_F2 },
};
int poi_frame_cell(int id) {
    const int rel = id - TILE_TOWN0_BASE, row = rel / TOWN0_SHEET_COLS, col = rel % TOWN0_SHEET_COLS;
    if (rel < 0 || row < POI_BAND_ROW0 || row > POI_BAND_ROW1) return id;
    for (const auto& a : POI_ANIM) {
        const PoiArtBlock& b = POI_ART[a[0]];
        if (col < b.col || col >= b.col + b.w || row < b.row || row >= b.row + b.h) continue;
        const int f = (int)((world_ms() / AMBIENT_FRAME_MS) % 3);
        const PoiArtBlock& to = POI_ART[a[f]];
        return TILE_TOWN0_BASE + (to.row + row - b.row) * TOWN0_SHEET_COLS + to.col + col - b.col;
    }
    return id;
}
static const int POI_LOOKALIKE = 150;

static uint16_t s_poi_state[POI_COUNT];
static int s_poi_just_opened = -1;
uint16_t* poi_states() { return s_poi_state; }
int poi_take_opened() { int i = s_poi_just_opened; s_poi_just_opened = -1; return i; }
void poi_size(int id, int* w, int* h) { *w = POIS[id].w; *h = POIS[id].h; }
const char* poi_name(int id) { return POIS[id].name; }

int poi_at(const Tilemap* map, int x, int y, int margin) {
    for (int i = 0; i < POI_COUNT; i++) {
        const PoiPlacement& p = map->pois[i];
        if (p.laid && x >= p.x - margin && x < p.x + POIS[i].w + margin
                   && y >= p.y - margin && y < p.y + POIS[i].h + margin) return i;
    }
    return -1;
}
// A village's ground or a unique place's: no road, entrance, landmark or prop on it.
static inline bool settled_at(const Tilemap* map, int x, int y) {
    return village_at(map, x, y) >= 0 || poi_at(map, x, y) >= 0;
}

// Every piece of place `id` as its state `st` has it, to fn(sheet col, row, w, h, dx, dy):
// the block at that cell of the sheet, its bottom left on tile (dx, dy) of the ground.
template <class Fn> static void poi_pieces(int id, uint16_t st, Fn fn) {
    auto art = [&](int a, int dx, int dy) { const PoiArtBlock& b = POI_ART[a]; fn(b.col, b.row, b.w, b.h, dx, dy); };
    auto prop = [&](const char* name, int dx, int dy) {
        int k = prop_kind_named(name);
        if (k >= 0) fn(PROP_KINDS[k].col, PROP_KINDS[k].row, PROP_KINDS[k].w, PROP_KINDS[k].h, dx, dy);
    };
    auto chest = [&](int dx, int dy) { fn(CHEST_COL + (st & POI_OPENED ? 1 : 0), CHEST_ROW, 1, 1, dx, dy); };
    const bool done = (st & POI_DONE) != 0;
    switch (id) {
    case POI_CHARCOAL:
        art(PA_CHARCOAL_MOUND, 1, 4); art(PA_CHARCOAL_MOUND, 5, 3);
        prop("lean_to", 10, 4); prop("woodpile", 1, 7); prop("woodpile", 4, 7); prop("axe_stump", 8, 7);
        break;
    case POI_SAME_TREE:     // the odd one is like the others once it has been touched
        for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++)
            art(i == 2 && j == 0 && !done ? PA_ODD_TREE : PA_SAME_TREE, 2 + i * 3, 3 + j * 3);
        break;
    case POI_MUSHROOMS:
        art(PA_STUMP_THRONE, 4, 3);
        for (int j = 0; j < 3; j++) { art(PA_TALL_MUSHROOM, 2, 4 + j * 2); art(PA_TALL_MUSHROOM, 7, 4 + j * 2); }
        prop("mushrooms", 1, 2); prop("mushrooms", 8, 2); prop("mushrooms", 3, 2); prop("mushrooms", 1, 7); prop("mushrooms", 8, 7);
        break;
    case POI_DUEL:
        for (int i = 0; i < 3; i++) { art(PA_ROPE_POST, 2 + i * 4, 3); art(PA_ROPE_POST, 2 + i * 4, 8); }
        art(PA_WEAPON_RACK, 4, 2); art(PA_WEAPON_RACK, 8, 2);
        break;
    case POI_SCARECROWS: {
        static const signed char AT[12][2] = { {0,-4},{3,-3},{5,-1},{5,1},{4,3},{2,4},{0,5},{-2,4},{-4,3},{-5,1},{-5,-1},{-3,-3} };
        for (int i = 0; i < 12; i++) {
            if (i == 5) art(PA_SCARECROW_WRONG, 6 + AT[i][0], 5 + AT[i][1]);
            else prop("scarecrow", 6 + AT[i][0], 5 + AT[i][1]);
        }
        break;
    }
    case POI_TABLE:
        // three tables end to end, laid for thirty
        for (int i = 0; i < 9; i++) { art(PA_CHAIR, 2 + i * 2, 2); art(PA_CHAIR, 3 + i * 2, 6); }
        for (int i = 0; i < 3; i++) art(PA_LONG_TABLE, 2 + i * 6, 4);
        break;
    case POI_WAGONS:
        prop("wagon_covered", 7, 2); art(PA_WAGON_BURNT, 2, 4); prop("wagon_covered", 12, 4);
        art(PA_WAGON_TIPPED, 1, 8); art(PA_WAGON_BURNT, 13, 8); prop("wagon_covered", 4, 11); art(PA_WAGON_TIPPED, 10, 11);
        prop("campfire", 7, 7); prop("cattle_skull", 10, 5);
        break;
    case POI_CACTUS:
        if (done) prop("saguaro", 2, 4); else art(PA_CACTUS_MAN, 2, 4);
        break;
    case POI_CHESS:         // White to move: the rook up the h file mates. One oblique board a state (chess_oblique.py)
        art(done ? PA_CHESS_BOARD_SOLVED : PA_CHESS_BOARD, 1, 7);
        if (done) chest(0, 7);   // on the sand by the board's front corner
        break;
    case POI_SPRING:
        art(PA_HOT_SPRING, 3, 5);
        prop("snow_boulder", 1, 2); prop("snow_boulder", 8, 2); prop("skis", 9, 6); prop("crate", 1, 6);
        break;
    case POI_SCULPTOR: {
        static const signed char AT[8][2] = { {1,4},{5,4},{12,4},{16,4},{1,10},{5,10},{12,10},{16,10} };
        for (int i = 0; i < 8; i++) art(st >> i & 1 ? PA_STATUE_0 + i : PA_PEDESTAL, AT[i][0], AT[i][1]);
        art(PA_ICE_BENCH, 8, 6); prop("ice_block", 10, 3); prop("ice_block", 8, 9);
        break;
    }
    case POI_FOOTPRINTS: {
        int x = 0, y = 9;
        for (const char* p = "EEEEJEEJJEEEEJEEENNEEEE"; *p; p++) {
            art(*p == 'E' ? PA_PRINTS_E : *p == 'J' ? PA_PRINTS_NE : PA_PRINTS_N, x, y);
            if (*p != 'N') x++;
            if (*p != 'E') y--;
        }
        if (done) chest(x + 1, y); else art(PA_SNOW_MOUND, x + 1, y);
        break;
    }
    case POI_CONGREGATION:
        art(PA_PULPIT, 7, 3);
        for (int j = 0; j < 5; j++) for (int i = 0; i < 6; i++) {      // thirty, an aisle up the middle
            int dx = i < 3 ? 1 + i * 2 : 4 + i * 2;
            if (st & POI_TURNED) art(PA_RED_FIGURE_TURNED, dx, 6 + j * 2); else prop("red_figure", dx, 6 + j * 2);
        }
        break;
    case POI_LANTERNS: {
        // a spiral in to the chest
        static const signed char AT[22][2] = { {12,10},{10,12},{7,11},{5,9},{6,6},{9,5},{12,4},{14,5},{16,8},{16,10},{15,13},
                                               {13,14},{10,15},{7,15},{5,14},{3,12},{2,10},{2,7},{3,5},{5,3},{7,1},{10,1} };
        for (const auto& a : AT) prop("void_lantern", a[0], a[1]);
        chest(10, 9);
        break;
    }
    case POI_EYE:
        art(st & POI_SHUT ? PA_EYE_POOL_SHUT : st & POI_HALF ? PA_EYE_POOL_HALF : PA_EYE_POOL, 2, 4);
        break;
    case POI_PIANO:      art(PA_PIANO, 3, 4); break;
    case POI_BATHTUB:    art(PA_BATHTUB, 3, 4); break;
    case POI_LAUNDRY:    art(PA_LAUNDRY_LINE_F0, 2, 4); break;
    case POI_BANDSTAND:  art(PA_BANDSTAND, 2, 6); break;
    case POI_BOOT:       art(PA_GIANT_BOOT, 3, 5); chest(2, 5); break;
    case POI_BALLOON:    art(PA_FALLEN_BALLOON, 3, 4); break;
    case POI_BIRDHOUSES: art(PA_BIRDHOUSE_POLE, 2, 5); break;
    case POI_GLASS:      art(PA_GLASS_PATCH, 2, 6); break;
    case POI_HOURGLASS:  art(PA_HOURGLASS_F0, 2, 4); if (done) chest(4, 4); break;
    case POI_RAIN:       art(PA_RAIN_CLOUD_F0, 2, 5); break;
    case POI_DOOR:       art(PA_SNOW_DOOR, 2, 3); break;
    case POI_FISHING:    art(PA_FISHING_HOLE, 3, 4); break;
    case POI_GLOBE:      art(PA_SNOW_GLOBE_F0, 2, 6); break;
    case POI_STAIRCASE:  art(PA_STAIRCASE, 2, 6); break;
    case POI_BLANK:
        for (int j = 1; j < 7; j++) for (int i = 1; i < 7; i++)
            if (!((i == 1 || i == 6) && (j == 1 || j == 6))) art(PA_BLANK_CELL, i, j);   // its corners left off
        break;
    case POI_BOTTLES:
    {
        // every bottle with a note in it till it is read (poi.cpp's SPOTS stand at the same cells)
        static const signed char AT[POI_BOTTLE_COUNT][2] = { {2,2}, {5,3}, {7,2}, {10,3}, {8,3}, {3,3} };
        for (int k = 0; k < POI_BOTTLE_COUNT; k++)
            art(st & (POI_BOTTLE_READ << k) ? (k & 1 ? PA_BOTTLE_B : PA_BOTTLE_A) : PA_BOTTLE_LETTER, AT[k][0], AT[k][1]);
        break;
    }
    case POI_CHAIR:      art(PA_ARMCHAIR, 3, 3); break;
    }
}

// A cell of the sheet a place may have laid: what poi_refresh takes up before laying again.
static bool is_poi_cell(int ov) {
    int row = (ov - TILE_TOWN0_BASE) / TOWN0_SHEET_COLS;
    return ov >= TILE_TOWN0_BASE && ((row >= POI_BAND_ROW0 && row <= POI_BAND_ROW1) || is_prop_cell(ov)
                                     || ov == CHEST_CELL || ov == CHEST_OPEN_CELL);
}
// What the player broke there stays gone: a piece is laid only if the tile its foot is on
// has not been broken (persist.h) -- whichever of its drawings the state asks for.
static bool poi_piece_gone(int x, int y) { return in_world(&x, &y) && persist_tile_has(tilemap_tile_key(x, y)); }

void poi_refresh(Tilemap* map, int id) {
    const PoiPlacement& p = map->pois[id];
    if (!p.laid) return;
    for (int y = p.y; y < p.y + POIS[id].h; y++)
        for (int x = p.x; x < p.x + POIS[id].w; x++)
            if (is_poi_cell(map->overlay[y][x])) map->overlay[y][x] = 0;
    poi_pieces(id, s_poi_state[id], [&](int col, int row, int w, int h, int dx, int dy) {
        if (poi_piece_gone(p.x + dx, p.y + dy)) return;
        lay_art_block(map, col, row, w, h, p.x + dx, p.y + dy - h + 1);
    });
}
bool poi_whole(const Tilemap* map, int id) {
    const PoiPlacement& p = map->pois[id];
    if (!p.laid) return false;
    // what each tile should end up with: a later piece is laid over an earlier one's cell
    std::unordered_map<int, int> want;
    poi_pieces(id, s_poi_state[id], [&](int col, int row, int w, int h, int dx, int dy) {
        const EntranceArt* a = nullptr;
        for (const EntranceArt& e : ENTRANCE_ART)
            if (e.type == TOWN_HOUSE && e.col == col && e.row == row) a = &e;
        for (int cy = 0; cy < h; cy++)
            for (int cx = 0; cx < w; cx++)
                if (!a || a->has(cx, cy))
                    want[(p.y + dy - h + 1 + cy) * MAP_WIDTH + p.x + dx + cx] = TILE_TOWN0_BASE + (row + cy) * TOWN0_SHEET_COLS + col + cx;
    });
    for (const auto& t : want) {
        int x = t.first % MAP_WIDTH, y = t.first / MAP_WIDTH;
        if (map->overlay[y][x] != t.second) return false;
        if (x < p.x || y < p.y || x >= p.x + POIS[id].w || y >= p.y + POIS[id].h) return false;   // and all of it on its ground
    }
    return true;
}

// The place's chest on tile (x, y), shut, or -1.
static int poi_chest_at(const Tilemap* map, int x, int y) {
    return map->overlay[y][x] == CHEST_CELL ? poi_at(map, x, y) : -1;
}
static void poi_chest_open(Tilemap* map, int id, int x, int y) {
    s_poi_state[id] |= POI_OPENED;
    map->overlay[y][x] = CHEST_OPEN_CELL;
    s_poi_just_opened = id;
}

// --- The unique places ---
// After the towns, the villages and the castles and before everything else, which then
// fills in round them (poi_at). Seeded rolls like the boss sites': on ground of the one
// kind, level and dry the whole way across, clear of what is already there and of each
// other, the distances eased by halves when a world has no such ground that far out.
static void lay_pois(Tilemap* map, unsigned seed, int ix0, int iy0, int ix1, int iy1, int cx, int cy, int hw) {
    const int APART = 120, FROM_PLACE = 20;
    for (int i = 0; i < POI_COUNT; i++) map->pois[i] = { 0, 0, 0 };
    auto tree = [](int ov) { return ov == TILE_TREE || ov == TILE_DEAD_TREE; };
    // Everywhere a villager could walk to from a village street, as poicensus asks: a place
    // is laid only where its front row is in it, never on ground cut off by cliffs or water.
    std::vector<uint8_t> reach((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
    {
        std::vector<int> q;
        auto add = [&](int x, int y) {
            if (!in_world(&x, &y) || reach[(size_t)y * MAP_WIDTH + x] || !tilemap_is_walkable(map, x, y)) return;
            reach[(size_t)y * MAP_WIDTH + x] = 1;
            q.push_back(y * MAP_WIDTH + x);
        };
        for (int v = 0; v < map->num_villages; v++)
            for (int j = 0; j < VILLAGE_H; j++) for (int i = 0; i < VILLAGE_W; i++) add(map->villages[v].x + i, map->villages[v].y + j);
        for (size_t h = 0; h < q.size() && !s_gen_cancel; h++) {
            const int x = q[h] % MAP_WIDTH, y = q[h] / MAP_WIDTH;
            add(x + 1, y); add(x - 1, y); add(x, y + 1); add(x, y - 1);
        }
    }
    auto on = [&](int t, int ground) {
        switch (ground) {
            case PB_DESERT: return t == TILE_SAND;
            case PB_SNOW:   return t == TILE_SNOW;
            case PB_WASTE:  return t == TILE_WASTELAND;
            case PB_COAST:  return t == TILE_GRASS || t == TILE_MEADOW || t == TILE_SAND;
            case PB_SEA:    return t == TILE_WATER;
            default:        return t == TILE_GRASS || t == TILE_MEADOW;
        }
    };
    auto fits = [&](int i, int x, int y, int pass) {
        const PoiInfo& k = POIS[i];
        const bool sea = k.ground == PB_SEA;
        if (x - 1 < ix0 || y - 1 < iy0 || x + k.w + 1 > ix1 || y + k.h + 2 > iy1) return false;
        const int mx = x + k.w / 2, my = y + k.h / 2;
        if (!on(map->tiles[my][mx], k.ground)) return false;
        int dx = wrap_dx(mx - cx), dy = wrap_dy(my - cy);
        const int home = k.from_home >> pass, ring = hw + 30;
        if (dx * dx + dy * dy < home * home || dx * dx + dy * dy < ring * ring) return false;
        const int apart = APART >> (pass / 2);
        for (int j = 0; j < POI_COUNT; j++) {
            if (!map->pois[j].laid) continue;
            int ax = wrap_dx(map->pois[j].x + POIS[j].w / 2 - mx), ay = wrap_dy(map->pois[j].y + POIS[j].h / 2 - my);
            if (ax * ax + ay * ay < apart * apart) return false;
        }
        // a box already taken, FROM_PLACE off it
        auto over = [&](int x0, int y0, int x1, int y1) {
            return x + k.w + FROM_PLACE > x0 && x - FROM_PLACE < x1 && y + k.h + FROM_PLACE > y0 && y - FROM_PLACE < y1;
        };
        for (const TownPlacement& t : map->towns) {
            if (t.x < 0) continue;
            int x0, y0, x1, y1;
            town_box(t, &x0, &y0, &x1, &y1);
            if (over(x0, y0, x1, y1)) return false;
        }
        for (int v = 0; v < map->num_villages; v++)
            if (over(map->villages[v].x, map->villages[v].y, map->villages[v].x + VILLAGE_W, map->villages[v].y + VILLAGE_H)) return false;
        for (int c = 0; c < 3; c++)
            if (map->castles[c].x >= 0 && over(map->castles[c].x - MOAT_REACH, map->castles[c].y - MOAT_REACH,
                                               map->castles[c].x + CASTLE_W + MOAT_REACH, map->castles[c].y + CASTLE_H + MOAT_REACH)) return false;
        for (int e = 0; e < map->num_dungeon_entrances; e++)
            if (over(map->dungeon_entrances[e].x, map->dungeon_entrances[e].y, map->dungeon_entrances[e].x + 2, map->dungeon_entrances[e].y + 2)) return false;
        for (int ty = y - 1; ty <= y + k.h + 1; ty++)
            for (int tx = x - 1; tx <= x + k.w; tx++) {
                int ov = map->overlay[ty][tx];
                if (map->tiles[ty][tx] != map->tiles[my][mx] || (ov != 0 && !tree(ov)) || map->route[ty][tx] != ROUTE_NONE
                    || s_cliff_elev[ty][tx] || tilemap_face_at(tx, ty) || (!sea && !overlay_site_dry(map, tx, ty))) return false;
            }
        if (k.ground == PB_COAST || sea) {
            // the ocean's own water, not a lake's: within its band off the ocean edge
            auto ocean = [&](int tx, int ty) {
                if (!in_bounds(tx, ty) || map->tiles[ty][tx] != TILE_WATER) return false;
                const int edge = map->ocean_side == 0 ? tx : map->ocean_side == 1 ? MAP_WIDTH - 1 - tx
                               : map->ocean_side == 2 ? ty : MAP_HEIGHT - 1 - ty;
                return edge < 460;
            };
            if (sea) {
                // a few tiles off a shore a walker reaches, so a raft can get there
                bool all = true, shore = false;
                for (int ty = y - 1; ty <= y + k.h + 1 && all; ty++)
                    for (int tx = x - 1; tx <= x + k.w; tx++) all &= ocean(tx, ty);
                for (int ty = my - 9; ty <= my + 9 && all && !shore; ty++)
                    for (int tx = mx - 9; tx <= mx + 9 && !shore; tx++)
                        shore = in_bounds(tx, ty) && reach[(size_t)ty * MAP_WIDTH + tx];
                return all && shore;
            }
            bool wet = false;                                    // the shore: the sea within four tiles, whichever side it lies
            for (int ty = y - 5; ty <= y + k.h + 5 && !wet; ty++)
                for (int tx = x - 5; tx <= x + k.w + 4 && !wet; tx++) wet = ocean(tx, ty);
            if (!wet) return false;
        }
        if (sea) return true;
        bool reached = false;
        for (int tx = x; tx < x + k.w && !reached; tx++) reached = reach[(size_t)(y + k.h) * MAP_WIDTH + tx] != 0;
        if (!reached) return false;
        const bool wooded = biome_of(map, mx, my) == TILE_TREE;
        return k.ground == PB_FOREST ? wooded : k.ground == PB_PLAINS ? !wooded : true;
    };
    for (int i = 0; i < POI_COUNT && !s_gen_cancel; i++)
        for (int pass = 0; pass < 5 && !map->pois[i].laid; pass++)
            for (int t = 0; t < 60000; t++) {
                int x = tile_noise(t, i, (int)seed ^ 0x901A1) % MAP_WIDTH;
                int y = tile_noise(t, i, (int)seed ^ 0x901A2) % MAP_HEIGHT;
                if (!fits(i, x, y, pass)) continue;
                for (int ty = y; ty <= y + POIS[i].h + 1; ty++)      // a clearing, and the rows in front: a crown is drawn a tile up
                    for (int tx = x; tx < x + POIS[i].w; tx++)
                        if (tree(map->overlay[ty][tx])) map->overlay[ty][tx] = 0;
                map->pois[i] = { (short)x, (short)y, 1 };
                if (POIS[i].ground == PB_SEA)        // the chair's island: a little sand, the chair in its middle
                    for (int ty = y + 2; ty <= y + 4; ty++)
                        for (int tx = x + 2; tx <= x + 4; tx++) map->tiles[ty][tx] = TILE_SAND;
                poi_refresh(map, i);
                break;
            }
}
// A group of props too like a place to stand near it (PoiInfo lookalike).
static bool poi_lookalike_near(const Tilemap* map, int x, int y, int theme) {
    for (int i = 0; i < POI_COUNT; i++) {
        if (!map->pois[i].laid || POIS[i].lookalike != theme) continue;
        int dx = wrap_dx(map->pois[i].x + POIS[i].w / 2 - x), dy = wrap_dy(map->pois[i].y + POIS[i].h / 2 - y);
        if (dx * dx + dy * dy < POI_LOOKALIKE * POI_LOOKALIKE) return true;
    }
    return false;
}
