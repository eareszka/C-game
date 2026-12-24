// Offscreen overworld screenshot: builds a world and saves a PNG of a window
// onto it, without opening a window. Used to iterate on cliff art.
//
//   shot.exe <seed> <out.png> [tile_x tile_y] [tiles_w tiles_h]
//
// With no tile_x/tile_y it hunts for the densest patch of cliff face in the
// world and centres on that, which is what you want nine times out of ten.
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "tilemap.h"
#include "camera.h"
#include "towns.h"
#include "resource_node.h"
#include "collision.h"
#include "interior.h"
#include "combat.h"
#include "story.h"

static Tilemap g_map;

int main(int argc, char** argv)
{
    unsigned seed = (argc > 1) ? (unsigned)strtoul(argv[1], nullptr, 10) : 387u;
    const char* out = (argc > 2) ? argv[2] : "shot.png";
    int want_x = (argc > 4) ? atoi(argv[3]) : -1;
    int want_y = (argc > 4) ? atoi(argv[4]) : -1;
    int tw = (argc > 6) ? atoi(argv[5]) : 44;
    int th = (argc > 6) ? atoi(argv[6]) : 30;

    SDL_SetMainReady();
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { printf("SDL_Init: %s\n", SDL_GetError()); return 1; }
    IMG_Init(IMG_INIT_PNG);

    // SHOT_WALK=1 draws the whole world one pixel to the tile, black where the
    // ground cannot be crossed. Whether a plateau is sealed is a question about
    // a whole landform and its surroundings, and SHOT_MASK cannot answer it: a
    // tile that is both one level's surface and the next level's ring draws as
    // its own level there, so a ring lying on high ground is invisible.
    if (getenv("SHOT_WALK")) {
        SDL_Surface* m = SDL_CreateRGBSurfaceWithFormat(0, MAP_WIDTH, MAP_HEIGHT, 32,
                                                        SDL_PIXELFORMAT_RGBA32);
        SDL_Renderer* mr = SDL_CreateSoftwareRenderer(m);
        tilemap_init_tile_cache(mr);
        tilemap_build_overworld_phase1(&g_map, seed);
        tilemap_build_overworld_phase2(&g_map, seed);
        uint32_t* px = (uint32_t*)m->pixels;
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++)
                px[y * (m->pitch / 4) + x] =
                    tilemap_is_walkable(&g_map, x, y) ? 0xFFFFFFFFu : 0xFF000000u;
        IMG_SavePNG(m, out);
        printf("wrote %s (%dx%d, one pixel to the tile, black is solid) seed %u\n",
               out, MAP_WIDTH, MAP_HEIGHT, seed);
        return 0;
    }

    // SHOT_MASK=1 draws the whole world one pixel to the tile instead of a
    // window of it. The shape of a landform is a question about hundreds of
    // tiles at once, and a 44-tile window cannot answer it — every boundary
    // looks straight through a slot that narrow.
    if (getenv("SHOT_MASK")) {
        SDL_Surface* m = SDL_CreateRGBSurfaceWithFormat(0, MAP_WIDTH, MAP_HEIGHT, 32,
                                                        SDL_PIXELFORMAT_RGBA32);
        SDL_Renderer* mr = SDL_CreateSoftwareRenderer(m);
        tilemap_init_tile_cache(mr);
        tilemap_build_overworld_phase1(&g_map, seed);
        tilemap_build_overworld_phase2(&g_map, seed);
        uint32_t* px = (uint32_t*)m->pixels;
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++) {
                int t = g_map.tiles[y][x];
                int lv = 0;
                if (t == TILE_CLIFF || t == TILE_CLIFF_SNOW_1 || t == TILE_CLIFF_WASTE_1) lv = 1;
                if (t == TILE_CLIFF_2 || t == TILE_CLIFF_SNOW_2 || t == TILE_CLIFF_WASTE_2) lv = 2;
                if (t == TILE_CLIFF_3 || t == TILE_CLIFF_SNOW_3 || t == TILE_CLIFF_WASTE_3) lv = 3;
                uint32_t c = 0xFF201810u;
                if (lv == 1) c = 0xFF4090F0u;
                if (lv == 2) c = 0xFF40F0F0u;
                if (lv == 3) c = 0xFFFFFFFFu;
                else if (!lv && tilemap_face_at(x, y)) c = 0xFF3050A0u;
                // A sealed top -- no way up on foot, so a cave may be cut for
                // it -- reads darker than an open one of the same level.
                if (lv && lv < 3 && tilemap_cliff_sealed_at(x, y)) c = (lv == 1) ? 0xFF2050A0u : 0xFF20A0A0u;
                px[y * (m->pitch / 4) + x] = c;
            }
        IMG_SavePNG(m, out);
        printf("wrote %s (%dx%d, one pixel to the tile) seed %u\n", out,
               MAP_WIDTH, MAP_HEIGHT, seed);
        return 0;
    }

    // SHOT_TILES=1 writes the raw tile grid, four bytes to the tile, so two
    // builds can be compared exactly. Changing how a route is laid must not
    // change how the world it crosses was generated, and that is not something
    // a picture can be trusted to show: the routes are painted over terrain, so
    // a tile differing between builds is only meaningful once the tiles either
    // build painted a route on are set aside. tools/terrain_same.py does that.
    // SHOT_MOUTHS=1 lists every ground cave mouth (a 1x1 level-1 cave
    // entrance) with the overlay of the six tiles its sprite covers -- the
    // sheet cell, as col:row, or '-' where something else now lies -- and
    // counts how many mouths still carry the whole sprite.
    if (getenv("SHOT_MOUTHS")) {
        SDL_Surface* m = SDL_CreateRGBSurfaceWithFormat(0, 64, 64, 32, SDL_PIXELFORMAT_RGBA32);
        tilemap_init_tile_cache(SDL_CreateSoftwareRenderer(m));
        tilemap_build_overworld_phase1(&g_map, seed);
        tilemap_build_overworld_phase2(&g_map, seed);
        int total = 0, whole = 0;
        for (int i = 0; i < g_map.num_dungeon_entrances; i++) {
            const DungeonEntrance& e = g_map.dungeon_entrances[i];
            if (e.type != DUNGEON_ENT_CAVE || e.size != 0 || e.cliff_level != 1) continue;
            total++;
            int good = 0; char row[128]; int n = 0;
            for (int dy = -1; dy <= 0; dy++)
                for (int dx = -1; dx <= 1; dx++) {
                    int x = e.x + dx, y = e.y + dy;
                    int ov = in_world(&x, &y) ? g_map.overlay[y][x] : -1;
                    int rel = ov - TILE_TOWN0_BASE, col = rel % 256, r = rel / 256;
                    // Any material's mouth (tilemap.cpp's CAVE_ENT_ROW0 = 12,
                    // three cells to a material).
                    bool ok = ov >= TILE_TOWN0_BASE && col < 21 && col % 3 == 1 + dx && r == 13 + dy;
                    good += ok;
                    n += snprintf(row + n, sizeof row - n, ok ? " ok" : " %d", ov);
                }
            if (good == 6) whole++;
            int mrel = g_map.overlay[e.y][e.x] - TILE_TOWN0_BASE;   // its material: three cells each
            printf("mouth %d,%d tile %d mat %d:%s\n", e.x, e.y, g_map.tiles[e.y][e.x],
                   mrel >= 0 ? (mrel % 256) / 3 : -1, row);
        }
        printf("ground mouths %d, with the whole sprite %d\n", total, whole);
        return 0;
    }

    // SHOT_ENTART=1 counts the structure entrances that carry art and how many
    // still have all of it at the end of generation, then lists where every
    // entrance but the caves stands, by DungeonEntranceType, so one can be shot.
    if (getenv("SHOT_ENTART")) {
        SDL_Surface* m = SDL_CreateRGBSurfaceWithFormat(0, 64, 64, 32, SDL_PIXELFORMAT_RGBA32);
        tilemap_init_tile_cache(SDL_CreateSoftwareRenderer(m));
        tilemap_build_overworld_phase1(&g_map, seed);
        tilemap_build_overworld_phase2(&g_map, seed);
        int whole, n = tilemap_debug_entrance_art(&g_map, &whole);
        for (int i = 0; i < g_map.num_dungeon_entrances; i++) {
            const DungeonEntrance& e = g_map.dungeon_entrances[i];
            if (e.type != DUNGEON_ENT_CAVE)
                printf("type %d at %d,%d size %d biome %d gates %d\n", (int)e.type, e.x, e.y, e.size, e.biome, e.yard_gates);
        }
        printf("entrances with art %d, whole %d\n", n, whole);
        return 0;
    }

    // SHOT_VILLAGES=1 lists every village: where it stands, its building set
    // (src/village_houses.inc VillageSet) and its gate, so one can be shot.
    if (getenv("SHOT_VILLAGES")) {
        SDL_Surface* m = SDL_CreateRGBSurfaceWithFormat(0, 64, 64, 32, SDL_PIXELFORMAT_RGBA32);
        tilemap_init_tile_cache(SDL_CreateSoftwareRenderer(m));
        tilemap_build_overworld_phase1(&g_map, seed);
        tilemap_build_overworld_phase2(&g_map, seed);
        for (int i = 0; i < g_map.num_villages; i++) {
            const VillagePlacement& v = g_map.villages[i];
            printf("village %d at %d,%d set %d ground %d gate %d,%d\n", i, v.x, v.y, v.set, v.ground, v.gx, v.gy);
            for (int d = 0; d < g_map.num_doors; d++) {
                const InteriorDoor& dr = g_map.doors[d];
                if (dr.x >= v.x && dr.x < v.x + VILLAGE_W && dr.y >= v.y && dr.y < v.y + VILLAGE_H)
                    printf("  door %d at %d,%d w %d room %d\n", d, dr.x, dr.y, dr.w, dr.interior_id);
            }
        }
        return 0;
    }

    // SHOT_DOORS=1 lists every interior door (a barn's included): where it is and its room.
    if (getenv("SHOT_DOORS")) {
        SDL_Surface* m = SDL_CreateRGBSurfaceWithFormat(0, 64, 64, 32, SDL_PIXELFORMAT_RGBA32);
        tilemap_init_tile_cache(SDL_CreateSoftwareRenderer(m));
        tilemap_build_overworld_phase1(&g_map, seed);
        tilemap_build_overworld_phase2(&g_map, seed);
        for (int d = 0; d < g_map.num_doors; d++)
            printf("door %d at %d,%d room %d\n", d, g_map.doors[d].x, g_map.doors[d].y, g_map.doors[d].interior_id);
        return 0;
    }

    if (getenv("SHOT_TILES")) {
        tilemap_build_overworld_phase1(&g_map, seed);
        tilemap_build_overworld_phase2(&g_map, seed);
        FILE* f = fopen(out, "wb");
        if (!f) { printf("cannot write %s\n", out); return 1; }
        for (int y = 0; y < MAP_HEIGHT; y++)
            fwrite(g_map.tiles[y], sizeof(int), MAP_WIDTH, f);
        fclose(f);
        printf("wrote %s (%dx%d tile ids, %d bytes each) seed %u\n",
               out, MAP_WIDTH, MAP_HEIGHT, (int)sizeof(int), seed);
        return 0;
    }

    // SHOT_TRAIL=1 draws the whole world one pixel to the tile, colour-coded by
    // which route network a tile belongs to. Width is the question here, and it
    // is the one thing the existing views throw away: SHOT_MASK gives trail and
    // road no colour of their own, and genprof's ROADMAP_DIR reduces four tiles
    // to a pixel, where its own comment admits "a 3-wide road survives as a
    // hairline". One pixel to the tile is exact, and tools/trail_width.py reads
    // this straight back.
    if (getenv("SHOT_TRAIL")) {
        SDL_Surface* m = SDL_CreateRGBSurfaceWithFormat(0, MAP_WIDTH, MAP_HEIGHT, 32,
                                                        SDL_PIXELFORMAT_RGBA32);
        SDL_Renderer* mr = SDL_CreateSoftwareRenderer(m);
        tilemap_init_tile_cache(mr);
        tilemap_build_overworld_phase1(&g_map, seed);
        tilemap_build_overworld_phase2(&g_map, seed);
        uint32_t* px = (uint32_t*)m->pixels;
        // RGBA32 puts red in the LOW byte, so a literal written as 0xAARRGGBB
        // comes out with red and blue swapped -- which is why SHOT_MASK's
        // 0xFF4090F0 reads back as (240,144,64) in tools/outline_check.py.
        // Spell the channels out rather than leave the next reader to work it
        // out from a constant.
        auto rgba = [](int r, int g, int b) -> uint32_t {
            return 0xFF000000u | ((uint32_t)b << 16) | ((uint32_t)g << 8) | (uint32_t)r;
        };
        int n_trail = 0, n_road = 0, n_bridge = 0;
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++) {
                int t = g_map.tiles[y][x];
                uint8_t rt = g_map.route[y][x];
                uint32_t c = rgba(0, 0, 0);
                // The track lives in its own layer; only the deck is a tile.
                // With ROUTE_OWNER_TRACE=1 as well, a tile painted by more
                // than one edge of its network is red. A stroke that is too
                // wide and two strokes side by side look identical from above,
                // and they are different bugs: the width tool cannot tell them
                // apart, this can.
                const uint8_t* multi = tilemap_debug_route_multi();
                const uint8_t* old = tilemap_debug_old_stroke();
                if      (rt && old && old[(size_t)y * MAP_WIDTH + x]) { static const uint8_t OC[6][3] = {{0,0,0},{255,160,0},{255,255,0},{160,0,255},{255,0,255},{255,128,192}}; const uint8_t* q = OC[old[(size_t)y * MAP_WIDTH + x] % 6]; c = rgba(q[0], q[1], q[2]); n_road++; }
                else if (rt && multi && multi[(size_t)y * MAP_WIDTH + x]) { c = rgba(255, 0, 0); if (rt == ROUTE_TRAIL) n_trail++; else n_road++; }
                else if (rt == ROUTE_TRAIL)      { c = rgba(0, 255, 0);   n_trail++; }
                else if (rt == ROUTE_ROAD)       { c = rgba(0, 128, 255); n_road++;  }
                else if (t == TILE_WASTE_BRIDGE ||
                         t == TILE_ROAD_BRIDGE)  { c = rgba(0, 255, 255); n_bridge++; }
                // Context, so a narrow stretch can be told apart from a
                // clipped one. The stroke is refused wherever it would leave
                // its own region, and these are the grounds it is usually
                // refused against; without them on the map a track thinned by
                // its surroundings and one thinned by the brush look identical.
                else if (t >= TILE_TOWN0_BASE || t == TILE_BLUEPRINT ||
                         t == TILE_VILLAGE_PLACEHOLDER ||
                         t == TILE_CASTLE_PLACEHOLDER) c = rgba(255, 255, 0);
                else if (t == TILE_PATH)          c = rgba(255, 0, 255);
                // The trail's region is wasteland and nothing else, so the edge
                // of the wasteland is an edge the stroke gets refused at just
                // like a shoreline is.
                else if (t == TILE_WASTELAND)     c = rgba(120, 60, 30);
                else if (t == TILE_LAVA)          c = rgba(80, 0, 0);
                else if (t == TILE_WATER || t == TILE_RIVER ||
                         t == TILE_POND  || t == TILE_HUB)  c = rgba(0, 0, 80);
                px[y * (m->pitch / 4) + x] = c;
            }
        IMG_SavePNG(m, out);
        printf("wrote %s (%dx%d, one pixel to the tile) seed %u  "
               "trail %d, road %d, bridge %d\n",
               out, MAP_WIDTH, MAP_HEIGHT, seed, n_trail, n_road, n_bridge);

        // With a window given, also print what the ground is made of there. The
        // picture says how wide a stretch came out; only this says what it was
        // refused against, and the two questions kept getting confused for each
        // other -- a track thinned by the brush and one thinned by whatever it
        // was running alongside look exactly alike from above.
        if (want_x >= 0) {
            printf("tiles %d,%d %dx%d  R road T trail B bridge ~ water L lava "
                   "# cliff O structure p path . plain ? other\n",
                   want_x, want_y, tw, th);
            for (int y = want_y; y < want_y + th; y++) {
                printf("  %5d ", y);
                for (int ux = want_x; ux < want_x + tw; ux++) {
                    char ch = '?';
                    // Through the wrap, so a window laid over the seam prints
                    // the far side of the world where it belongs.
                    int x = ux, yy = y;
                    if (!in_world(&x, &yy)) { putchar(' '); continue; }
                    int t = g_map.tiles[yy][x];
                    uint8_t rt = g_map.route[yy][x];
                    // Under ROUTE_OWNER_TRACE the route tiles print the edge
                    // that painted them instead of R/T -- modulo 36, as
                    // 0-9a-z, so two strokes lying together read as two
                    // characters and edge 11 does not print as edge 1.
                    const uint16_t* owner = tilemap_debug_route_owner();
                    if (rt && owner) {
                        int o = (owner[(size_t)yy * MAP_WIDTH + x] - 1) % 36;
                        ch = (char)(o < 10 ? '0' + o : 'a' + (o - 10));
                    }
                    else if (rt == ROUTE_ROAD)          ch = 'R';
                    else if (rt == ROUTE_TRAIL)         ch = 'T';
                    else if (t == TILE_ROAD_BRIDGE ||
                             t == TILE_WASTE_BRIDGE)    ch = 'B';
                    else if (t == TILE_WATER || t == TILE_RIVER ||
                             t == TILE_POND  || t == TILE_HUB) ch = '~';
                    else if (t == TILE_LAVA)            ch = 'L';
                    else if (t == TILE_PATH)            ch = 'p';
                    else if (t == TILE_DUNGEON_CAVE)    ch = 'C';
                    else if (t >= TILE_TOWN0_BASE || t == TILE_BLUEPRINT ||
                             t == TILE_VILLAGE_PLACEHOLDER ||
                             t == TILE_CASTLE_PLACEHOLDER) ch = 'O';
                    else if (tilemap_face_at(x, yy)) ch = '#';
                    else if (t == TILE_GRASS || t == TILE_MEADOW || t == TILE_SAND ||
                             t == TILE_SNOW  || t == TILE_WASTELAND) ch = '.';
                    putchar(ch);
                }
                putchar('\n');
            }
        }
        return 0;
    }

    int W = tw * TILE_SIZE, H = th * TILE_SIZE;
    SDL_Surface* surf = SDL_CreateRGBSurfaceWithFormat(0, W, H, 32, SDL_PIXELFORMAT_RGBA32);
    SDL_Renderer* ren = SDL_CreateSoftwareRenderer(surf);
    if (!ren) { printf("renderer: %s\n", SDL_GetError()); return 1; }

    tilemap_init_tile_cache(ren);
    tilemap_build_overworld_phase1(&g_map, seed);
    tilemap_build_overworld_phase2(&g_map, seed);

    // SHOT_STORY=TURN (a stage's name or number): the world as that far into
    // the story -- the hole's wasteland, ring, portal and pages:
    //   SHOT_STORY=TURN shot.exe 387 hole.png 1478 1560 40 25
    if (const char* ss = getenv("SHOT_STORY")) {
        int s = atoi(ss);
        for (int i = 0; i < STORY_STAGE_COUNT; i++)
            if (strcmp(ss, STORY_STAGE_NAMES[i]) == 0) s = i;
        story_set_stage((StoryStage)(s < 0 ? 0 : s >= STORY_STAGE_COUNT ? STORY_STAGE_COUNT - 1 : s));
        story_hole_apply(&g_map);
        printf("story stage %s\n", STORY_STAGE_NAMES[story_stage()]);
    }

    // SHOT_MS=n: the world's clock that far on, so what moves on its beat
    // (core.h's ambient frames) is caught at that moment
    if (const char* ms = getenv("SHOT_MS")) world_advance((float)atof(ms) / 1000.0f);
    const char* kind = getenv("SHOT_KIND");
    if (want_x < 0 && kind && kind[0] == 't' && (kind[1] == '1' || kind[1] == '2')) {
        // Town 1 or 2 (SHOT_KIND=t2 is Xuelin), its footprint in the middle of the window.
        int n = kind[1] - '0';
        want_x = g_map.towns[n].x + TOWN_W / 2 - tw / 2;
        want_y = g_map.towns[n].y + TOWN_H / 2 - th / 2;
        printf("centred on town %d at %d,%d\n", n, g_map.towns[n].x, g_map.towns[n].y);
    }
    if (want_x < 0 && kind && kind[0] == 't') {
        // The spawn town, whose houses are the building art.
        want_x = g_map.towns[0].x + TOWN_W / 2 - tw / 2;
        want_y = g_map.towns[0].y + TOWN_H / 2 - th / 2;
        printf("centred on town 0 at %d,%d\n", g_map.towns[0].x, g_map.towns[0].y);
    }
    if (want_x < 0 && kind && kind[0] == 'c') {
        // The laid prop nearest the spawn town whose cells come from sheet column n of the props'
        // band (src/props.inc: a kind's col), in the middle of the window; its tile printed.
        int col = atoi(kind + 1), bx = -1, by = -1;
        long best = -1;
        const int sx = g_map.towns[0].x, sy = g_map.towns[0].y;
        for (int y = 0; y < MAP_HEIGHT; y++)
            for (int x = 0; x < MAP_WIDTH; x++) {
                int rel = g_map.overlay[y][x] - TILE_TOWN0_BASE;
                if (rel < 0 || rel % TOWN0_SHEET_COLS != col || rel / TOWN0_SHEET_COLS < 226 || rel / TOWN0_SHEET_COLS > 237) continue;
                long d = (long)(x - sx) * (x - sx) + (long)(y - sy) * (y - sy);
                if (best < 0 || d < best) { best = d; bx = x; by = y; }
            }
        if (bx >= 0) { want_x = bx - tw / 2; want_y = by - th / 2; printf("prop col %d at %d,%d\n", col, bx, by); }
        else printf("no prop of col %d laid\n", col);
    }
    if (want_x < 0 && kind && kind[0] == 'p') {
        // Unique place n (SHOT_KIND=p8; include/poi.h PoiId) in the middle of the window;
        // SHOT_POI=bits, what has been done there.
        int n = atoi(kind + 1), w, h;
        if (n < 0 || n >= POI_COUNT) n = 0;
        poi_size(n, &w, &h);
        if (const char* st = getenv("SHOT_POI")) { poi_states()[n] = (uint16_t)atoi(st); poi_refresh(&g_map, n); }
        want_x = g_map.pois[n].x + w / 2 - tw / 2;
        want_y = g_map.pois[n].y + h / 2 - th / 2;
        printf("centred on %s at %d,%d\n", poi_name(n), g_map.pois[n].x, g_map.pois[n].y);
    }
    if (want_x < 0 && kind && kind[0] == 'v') {
        // Village n (SHOT_KIND=v3), its footprint in the middle of the window.
        int n = atoi(kind + 1);
        if (n < 0 || n >= g_map.num_villages) n = 0;
        want_x = g_map.villages[n].x + VILLAGE_W / 2 - tw / 2;
        want_y = g_map.villages[n].y + VILLAGE_H / 2 - th / 2;
        printf("centred on village %d at %d,%d set %d\n", n, g_map.villages[n].x, g_map.villages[n].y, g_map.villages[n].set);
    }
    if (want_x < 0 && kind && (kind[0] == 'f' || kind[0] == 'F')) {
        // Densest block of trees; 'F' only counts trees standing on snow.
        int best = -1, bx = MAP_WIDTH / 2, by = MAP_HEIGHT / 2;
        for (int y = 0; y + th < MAP_HEIGHT; y += th / 2)
        for (int x = 0; x + tw < MAP_WIDTH;  x += tw / 2) {
            int n = 0;
            for (int j = y; j < y + th; j++)
            for (int i = x; i < x + tw; i++)
                if (g_map.overlay[j][i] == TILE_TREE &&
                    (kind[0] == 'f' || g_map.tiles[j][i] == TILE_SNOW)) n++;
            if (n > best) { best = n; bx = x; by = y; }
        }
        want_x = bx; want_y = by;
        printf("centred on tile %d,%d (%d trees)\n", bx, by, best);
    }
    if (want_x < 0 && kind && kind[0] == 'o') {
        // The things to mine: densest block of rocks, a gold ore vein worth ten.
        int best = -1, bx = MAP_WIDTH / 2, by = MAP_HEIGHT / 2;
        for (int y = 0; y + th < MAP_HEIGHT; y += th / 2)
        for (int x = 0; x + tw < MAP_WIDTH;  x += tw / 2) {
            int n = 0;
            for (int j = y; j < y + th; j++)
            for (int i = x; i < x + tw; i++)
                n += g_map.overlay[j][i] == TILE_GOLD_ORE ? 10 : g_map.overlay[j][i] == TILE_ROCK;
            if (n > best) { best = n; bx = x; by = y; }
        }
        want_x = bx; want_y = by;
        printf("centred on tile %d,%d (score %d)\n", bx, by, best);
    }
    if (want_x < 0) {
        // Densest block of cliff top, on a coarse grid. `kind` picks which
        // family to hunt for so the snow and wasteland sets can be looked at
        // without knowing where in a 3000-tile world they landed.
        int lo = TILE_CLIFF, hi = TILE_CLIFF_3;
        if (kind && kind[0] == 's') { lo = TILE_CLIFF_SNOW_1;  hi = TILE_CLIFF_SNOW_3; }
        if (kind && kind[0] == 'w') { lo = TILE_CLIFF_WASTE_1; hi = TILE_CLIFF_WASTE_3; }
        int best = -1, bx = MAP_WIDTH / 2, by = MAP_HEIGHT / 2;
        for (int y = 0; y + th < MAP_HEIGHT; y += th / 2)
        for (int x = 0; x + tw < MAP_WIDTH;  x += tw / 2) {
            int n = 0;
            for (int j = y; j < y + th; j += 2)
            for (int i = x; i < x + tw; i += 2) {
                int t = g_map.tiles[j][i];
                if (t >= lo && t <= hi) n++;
            }
            if (n > best) { best = n; bx = x; by = y; }
        }
        want_x = bx; want_y = by;
        printf("centred on tile %d,%d (%d cliff samples)\n", bx, by, best);
    }

    // SHOT_SOLID=1 draws the same window the picture covers, black where the
    // ground is closed — but one pixel to the art pixel rather than one to the
    // tile, which is what SHOT_WALK gives.
    //
    // Sixteen times finer, because the ground is no longer closed a tile at a
    // time. Comparing where the rock is drawn against where the player is
    // stopped is the whole of tools/collide_check.py, and a tile-resolution
    // answer cannot say anything about a disagreement that is now measured in
    // ones and twos of a pixel.
    //
    // Grey where something that is not the cliff closed the tile — a boulder, a
    // tree, a seam of ore. Those stop the player a whole tile at a time and
    // always have, and left as black they read as the cliff being a tile out:
    // one boulder standing off the foot of a face put sixteen pixels of error
    // into every column it stood in.
    if (getenv("SHOT_SOLID")) {
        int mw = tw * 16, mh = th * 16;
        SDL_Surface* m = SDL_CreateRGBSurfaceWithFormat(0, mw, mh, 32,
                                                        SDL_PIXELFORMAT_RGBA32);
        uint32_t* px = (uint32_t*)m->pixels;
        for (int j = 0; j < mh; j++)
            for (int i = 0; i < mw; i++) {
                // The middle of the art pixel, in world pixels — a tile is
                // sixteen of the one and thirty-two of the other.
                int tx = want_x + i / 16, ty = want_y + j / 16;
                float wx = ((float)(want_x * 16 + i) + 0.5f) * (TILE_SIZE / 16.0f);
                float wy = ((float)(want_y * 16 + j) + 0.5f) * (TILE_SIZE / 16.0f);
                int ov = g_map.overlay[ty][tx];
                bool other = ov == TILE_TREE || ov == TILE_DEAD_TREE
                          || ov == TILE_ROCK || ov == TILE_GOLD_ORE;
                uint32_t c = 0xFFFFFFFFu;
                if (tilemap_pixel_solid(&g_map, wx, wy)) c = other ? 0xFF808080u
                                                                   : 0xFF000000u;
                px[j * (m->pitch / 4) + i] = c;
            }
        IMG_SavePNG(m, out);
        printf("wrote %s (%dx%d, one pixel to the art pixel, black is solid,"
               " grey is solid for something other than the cliff) seed %u at %d,%d\n",
               out, mw, mh, seed, want_x, want_y);
        return 0;
    }

    Camera cam;
    cam.screen_w = W; cam.screen_h = H; cam.zoom = 1.0f;
    camera_place(&cam, (float)(want_x * TILE_SIZE), (float)(want_y * TILE_SIZE));

    // SHOT_BANK=1 also prints the window as one character per tile: what the
    // cliff draws there (tilemap_cliff_draw_at). A flank that flips between
    // bank classes shows here as a column of changing digits, which a picture
    // only suggests.
    // Three grids: what is drawn; the height of the ground; and the facing at
    // the edge, one character per tenth -- '0'..'9' for 0.0 to 0.9, 'a'..'j'
    // for -0.1 to -1.0, '+' for 1.0, '.' where no edge runs.
    if (getenv("SHOT_BANK")) {
        for (int ty = want_y; ty < want_y + th; ty++) {
            for (int tx = want_x; tx < want_x + tw; tx++)
                putchar(tilemap_cliff_draw_at(tx, ty));
            putchar('\n');
        }
        putchar('\n');
        for (int ty = want_y; ty < want_y + th; ty++) {
            for (int tx = want_x; tx < want_x + tw; tx++)
                putchar((char)('0' + tilemap_cliff_elev_at(tx, ty)));
            putchar('\n');
        }
        putchar('\n');
        for (int ty = want_y; ty < want_y + th; ty++) {
            for (int tx = want_x; tx < want_x + tw; tx++) {
                float f = tilemap_cliff_facing_at(tx, ty);
                int t = (int)floorf(f * 10.0f + 0.5f);
                putchar(f < -1.5f ? '.' : t >= 10 ? '+' : t >= 0 ? (char)('0' + t) : (char)('a' - 1 - t));
            }
            putchar('\n');
        }
        // SHOT_BANK=2 stops here, with no picture: a whole world can then be
        // scanned for a configuration and rendered where it is found. Out
        // through _exit, because the surface for a whole world is absurd and
        // was never going to be torn down cleanly.
        if (atoi(getenv("SHOT_BANK")) >= 2) { fflush(stdout); _exit(0); }
    }

    // SHOT_INTERIOR=<id> draws that interior instead, as the game does, the
    // players of SHOT_PLAYER standing in it (feet at screen pixels), and says
    // whether each one's feet fit. Give 20 15 for the tiles across and down.
    if (const char* si = getenv("SHOT_INTERIOR")) {
        static InteriorMap im;
        interior_load(&im, atoi(si));
        SDL_Texture* who = IMG_LoadTexture(ren, "assets/player_small.png");
        float fx, fy;
        int used;
        const char* sp = getenv("SHOT_PLAYER");
        SDL_SetRenderDrawColor(ren, 5, 5, 8, 255);
        SDL_RenderClear(ren);
        interior_draw(&im, ren, tilemap_get_town_tex());
        for (int i = 0; sp && sscanf(sp, "%f,%f%n", &fx, &fy, &used) == 2; i++) {
            float ox = fx - (HB_X1 + HB_X2) * 0.5f, oy = fy - (HB_Y1 + HB_Y2) * 0.5f;
            SDL_Rect src = { 0, 0, 14, 20 }, dst = { (int)ox, (int)oy, 28, 40 };
            SDL_RenderCopy(ren, who, &src, &dst);
            interior_draw_over_player(&im, ren, ox, oy, 28, 40, oy + HB_Y2);
            printf("player %d at %.0f,%.0f: %s\n", i, fx, fy,
                   interior_feet_fit(&im, ox, oy) ? "fits" : "blocked");
            sp += used;
            if (*sp != ';') break;
            sp++;
        }
        SDL_RenderPresent(ren);
        if (IMG_SavePNG(surf, out) != 0) { printf("save: %s\n", IMG_GetError()); return 1; }
        printf("wrote %s\n", out);
        return 0;
    }
    // SHOT_GRAVES=1 also spawns the gravestones of every graveyard in view, as
    // the game does when the player comes near, and draws them. They are
    // resource nodes, not tiles, so nothing else here would show them.
    static ResourceNodeList nodes;
    resource_nodes_init(&nodes);
    if (getenv("SHOT_GRAVES")) {
        for (int i = 0; i < g_map.num_dungeon_entrances; i++) {
            const DungeonEntrance& e = g_map.dungeon_entrances[i];
            if (e.x < want_x || e.y < want_y || e.x >= want_x + tw || e.y >= want_y + th) continue;
            tilemap_spawn_graveyard_nodes(&g_map, &nodes, i, seed);
            tilemap_spawn_graveyard_lg_nodes(&g_map, &nodes, i, seed);
        }
        printf("%d gravestones\n", nodes.count);
        for (int i = 0; i < nodes.count; i++)
            printf("gravestone at %.0f,%.0f\n", nodes.nodes[i].x, nodes.nodes[i].y);
    }
    // SHOT_PLAYER="x,y;x,y;..." stands the player with their feet at each of
    // those world pixels (the middle of the feet box), drawn as the game draws
    // them -- the sprite, then what stands in front of it -- and says whether
    // the feet fit there: all in the one picture, or with SHOT_EACH=1 one
    // picture each, <out>.<n>.png.
    float px[64], py[64];
    int np = 0;
    if (const char* sp = getenv("SHOT_PLAYER")) {
        int used;
        while (np < 64 && sscanf(sp, "%f,%f%n", &px[np], &py[np], &used) == 2) {
            np++;
            sp += used;
            if (*sp != ';') break;
            sp++;
        }
    }
    SDL_Texture* who = np ? IMG_LoadTexture(ren, "assets/player_small.png") : nullptr;
    // SHOT_SWING="weapon,ore,seconds,facing[,walk];..." also draws those players, one
    // entry each (the last serves the rest), facing that way and that far into
    // a swing of that weapon, as the game draws it (weapon_swing_body,
    // weapon_swing_draw): a sweep or a slash `seconds` in, or a throw with
    // `seconds` of its freeze left, the weapon 40px out. `walk` is the phase of
    // the walk they are in: 0 standing (the default), 1 or 2 a step.
    int sw_type[64], sw_ore[64], sw_face[64], sw_walk[64], nsw = 0;
    float sw_t[64];
    if (const char* sw = getenv("SHOT_SWING")) {
        int used;
        while (nsw < 64 && sscanf(sw, "%d,%d,%f,%d%n", &sw_type[nsw], &sw_ore[nsw], &sw_t[nsw], &sw_face[nsw], &used) == 4) {
            sw += used;
            sw_walk[nsw] = 0;
            if (sscanf(sw, ",%d%n", &sw_walk[nsw], &used) == 1) sw += used;
            nsw++;
            if (*sw != ';') break;
            sw++;
        }
    }
    // SHOT_WALK_S=n walks the first player n pixels south from where SHOT_PLAYER
    // put them, moving as the game does, in and out of behind an island, and
    // draws them where they stop. Negative walks north again from there.
    if (const char* ws = getenv("SHOT_WALK_S")) {
        static const auto solid = [](const void* m, float x, float y) {
            const Tilemap* t = (const Tilemap*)m;
            return tilemap_behind_active() ? tilemap_behind_solid(t, x, y) : tilemap_pixel_solid(t, x, y);
        };
        float ox = px[0] - (HB_X1 + HB_X2) * 0.5f, oy = py[0] - (HB_Y1 + HB_Y2) * 0.5f;
        int n = atoi(ws);
        for (int pass = 0; pass < 2; pass++) {
            int len = pass ? -abs(atoi(getenv("SHOT_WALK_N") ? getenv("SHOT_WALK_N") : "0")) : n;
            for (int k = 0; k < abs(len); k += 2) {
                float d = len > 0 ? 2.0f : -2.0f;
                if (d > 0) tilemap_behind_try_enter(&g_map, ox + HB_X1, ox + HB_X2, oy + HB_Y2);
                move_feet(&g_map, &ox, &oy, 0.0f, d, solid);
                tilemap_behind_update(ox + HB_X1, ox + HB_X2, oy + HB_Y2);
                if (k % 12 == 0) printf("walk y=%.0f %s\n", oy + HB_Y2, tilemap_behind_active() ? "behind" : "outside");
            }
        }
        px[0] = ox + (HB_X1 + HB_X2) * 0.5f; py[0] = oy + (HB_Y1 + HB_Y2) * 0.5f;
    }
    bool each = getenv("SHOT_EACH") != nullptr;
    // SHOT_AT="x,y;x,y;..." takes a window at each of those tiles (top left) from the one
    // world, written out.0.png, out.1.png ...: many places for one build of the world.
    int at_x[256], at_y[256], nat = 0;
    if (const char* at = getenv("SHOT_AT")) {
        int used;
        while (nat < 256 && sscanf(at, "%d,%d%n", &at_x[nat], &at_y[nat], &used) == 2) {
            nat++; at += used;
            if (*at != ';') break;
            at++;
        }
        each = false;
    }
    for (int pic = 0; pic < (nat ? nat : each && np ? np : 1); pic++) {
        if (nat) camera_place(&cam, (float)(at_x[pic] * TILE_SIZE), (float)(at_y[pic] * TILE_SIZE));
        SDL_SetRenderDrawColor(ren, 255, 0, 255, 255);
        SDL_RenderClear(ren);
        // SHOT_BENCH=N times N draws of this window (base and depth), for a before and after.
        if (const char* bn = getenv("SHOT_BENCH")) {
            Uint64 t0 = SDL_GetPerformanceCounter();
            int n = atoi(bn);
            for (int i = 0; i < n; i++) { tilemap_draw_base(&g_map, &cam, ren, 0); tilemap_draw_depth(&g_map, &cam, ren, 0); }
            printf("bench: %.2f ms a draw over %d\n",
                   (SDL_GetPerformanceCounter() - t0) * 1000.0 / SDL_GetPerformanceFrequency() / n, n);
        }
        tilemap_draw_base(&g_map, &cam, ren, 0);
        resource_nodes_draw(&nodes, &cam, ren, tilemap_get_town_tex());
        story_hole_draw(ren, &cam, &g_map, false);          // the hole's ring (nothing before the turn)
        // Optional resident integration review, using the game's placement and renderer.
        if (getenv("SHOT_NPCS")) {
            if (!story_people_init(ren)) return 1;
            Player resident_viewer = {};
            StoryWhere where = { STATE_OVERWORLD, &g_map, -1, -1, &resident_viewer, false };
            StoryNpcPos people[32];
            int count = story_npcs_here(where, people, 32);
            for (int i = 0; i < count; i++) story_npc_draw(people[i], ren, &cam);
            story_people_free();
            poi_draw_over(ren, &cam, &g_map);
        }
        for (int i = each ? pic : 0; i < (each ? pic + 1 : np); i++) {
            float ox = px[i] - (HB_X1 + HB_X2) * 0.5f, oy = py[i] - (HB_Y1 + HB_Y2) * 0.5f;
            int k = i < nsw ? i : nsw - 1;      // this player's swing, if any
            WeaponSwingState swing;
            if (nsw) {
                WeaponType w = (WeaponType)sw_type[k];
                float ang = facing_angle(sw_face[k]);
                swing.swing_weapon = { w, (Material)sw_ore[k] };
                if (weapon_sweeps(w))        { swing.swing_t = sw_t[k]; swing.swing_angle = ang + weapon_sweep_profile(w).start_offset; }
                else if (weapon_throws(w))   { swing.freeze_t = sw_t[k];
                                               swing.thrown[0].live = 1; swing.thrown[0].weapon = swing.swing_weapon;
                                               swing.thrown[0].dx = cosf(ang); swing.thrown[0].dy = sinf(ang);
                                               swing.thrown[0].x = px[i] + cosf(ang) * 40; swing.thrown[0].y = py[i] + sinf(ang) * 40; }
                else                         { swing.slash_t = sw_t[k]; swing.slash_angle = ang; }
                swing.body_frame = weapon_swing_body(&swing, sw_face[k], w, sw_walk[k]);
            }
            // a player who is not swinging stands or steps in their walk frame
            int frame = !nsw ? 0 : swing.body_frame >= 0 ? swing.body_frame
                      : sw_walk[k] == 0 ? sw_face[k] : sw_walk[k] == 1 ? sw_face[k] + 1
                      : sw_face[k] == FACE_RIGHT ? STRIDE2_RIGHT : sw_face[k] == FACE_LEFT ? STRIDE2_LEFT : sw_face[k] + 2;
            SDL_Rect src = { frame * 14, 0, 14, 20 };
            SDL_Rect dst = { cam_screen_x(&cam, ox), cam_screen_y(&cam, oy), 28, 40 };
            SDL_RenderCopy(ren, who, &src, &dst);
            tilemap_draw_over_player(&g_map, &cam, ren, ox, oy, 28, 40, oy + HB_Y2);
            resource_nodes_draw_over_player(&nodes, &cam, ren, ox, oy, 28, 40, oy + HB_Y2);
            if (i == 0) tilemap_draw_behind_cover(&g_map, &cam, ren, ox, oy, 28, 40);
            if (nsw) weapon_swing_draw(&swing, px[i], py[i], &cam, ren);
            int blocked = 0;
            for (int yy = HB_Y1; yy < HB_Y2; yy++)
                for (int xx = HB_X1; xx < HB_X2; xx++)
                    blocked += tilemap_pixel_solid(&g_map, ox + xx + 0.5f, oy + yy + 0.5f)
                            || resource_node_solid(&nodes, ox + xx + 0.5f, oy + yy + 0.5f);
            int tx = (int)floorf(px[i] / TILE_SIZE), ty = (int)floorf(py[i] / TILE_SIZE);
            int t = (in_world(&tx, &ty)) ? g_map.tiles[ty][tx] : 0;
            bool door = (t == TILE_DUNGEON || (t >= TILE_DUNGEON_CAVE && t <= TILE_DUNGEON_LARGE_TREE));
            printf("player %d at %.0f,%.0f: %s (%d of the feet's pixels solid)%s\n", i, px[i], py[i],
                   blocked ? "blocked" : "fits", blocked,
                   !door ? "" : tilemap_way_in(&g_map, px[i], py[i]) ? ", enters" : ", on the entrance tile, not its way in");
        }
        tilemap_draw_depth(&g_map, &cam, ren, 0);
        story_hole_draw(ren, &cam, &g_map, true);           // its portal and pages
        SDL_RenderPresent(ren);
        char name[512];
        if ((each && np) || nat) snprintf(name, sizeof name, "%s.%d.png", out, pic);
        else snprintf(name, sizeof name, "%s", out);
        if (IMG_SavePNG(surf, name) != 0) { printf("save: %s\n", IMG_GetError()); return 1; }
    }
    printf("wrote %s (%dx%d) seed %u at %d,%d\n", out, W, H, seed, want_x, want_y);
    return 0;
}
