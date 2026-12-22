// The unique places (include/poi.h), over world after world: every one laid exactly once,
// whole, on its own ground, apart from the others, and reached on foot from a settlement.
//
//   poicensus.exe [seed ...]        # default: the eight test seeds
//
// Exits 1 on any failure. Build: `make poicensus`, run from the repo root.
#include <SDL2/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <vector>
#include "tilemap.h"
#include "persist.h"
#include "towns.h"

static Tilemap g_map;

int main(int argc, char** argv) {
    std::vector<unsigned> seeds;
    for (int i = 1; i < argc; i++) seeds.push_back((unsigned)strtoul(argv[i], nullptr, 10));
    if (seeds.empty()) seeds = { 387, 1, 12345, 777, 2026, 42, 9, 31337 };
    SDL_SetMainReady();
    SDL_Init(SDL_INIT_VIDEO);
    int bad = 0;
    for (unsigned seed : seeds) {
        persist_clear();
        memset(&g_map, 0, sizeof g_map);
        memset(poi_states(), 0, sizeof(uint16_t) * POI_COUNT);
        tilemap_build_overworld_phase1(&g_map, seed);
        tilemap_build_overworld_phase2(&g_map, seed);
        // everywhere a villager could walk to: from each village's street, four ways
        std::vector<uint8_t> seen((size_t)MAP_WIDTH * MAP_HEIGHT, 0);
        std::vector<int> q;
        for (int v = 0; v < g_map.num_villages; v++)
            for (int j = 0; j < VILLAGE_H; j++) for (int i = 0; i < VILLAGE_W; i++) {
                int x = g_map.villages[v].x + i, y = g_map.villages[v].y + j;
                if (in_world(&x, &y) && tilemap_is_walkable(&g_map, x, y) && !seen[(size_t)y * MAP_WIDTH + x]) { seen[(size_t)y * MAP_WIDTH + x] = 1; q.push_back(y * MAP_WIDTH + x); }
            }
        for (size_t h = 0; h < q.size(); h++) {
            static const int DX[4] = { 1, -1, 0, 0 }, DY[4] = { 0, 0, 1, -1 };
            for (int k = 0; k < 4; k++) {
                int x = q[h] % MAP_WIDTH + DX[k], y = q[h] / MAP_WIDTH + DY[k];
                if (!in_world(&x, &y) || seen[(size_t)y * MAP_WIDTH + x] || !tilemap_is_walkable(&g_map, x, y)) continue;
                seen[(size_t)y * MAP_WIDTH + x] = 1;
                q.push_back(y * MAP_WIDTH + x);
            }
        }
        printf("seed %u\n", seed);
        for (int i = 0; i < POI_COUNT; i++) {
            const PoiPlacement& p = g_map.pois[i];
            int w, h;
            poi_size(i, &w, &h);
            if (!p.laid) { printf("  %-22s MISSING\n", poi_name(i)); bad++; continue; }
            bool whole = poi_whole(&g_map, i), reached = false, clean = true, trail = false;
            for (int x = p.x; x < p.x + w; x++) reached |= seen[(size_t)(p.y + h) * MAP_WIDTH + x] != 0;
            const bool sea = i == POI_CHAIR;     // on its island in the sea: a raft from a shore a walker reaches
            if (sea)
                for (int y = p.y - 6; y < p.y + h + 6 && !reached; y++) for (int x = p.x - 6; x < p.x + w + 6; x++) {
                    int a = x, b = y;
                    if (in_world(&a, &b) && seen[(size_t)b * MAP_WIDTH + a]) { reached = true; break; }
                }
            int tile = g_map.tiles[p.y][p.x];
            for (int y = p.y; y < p.y + h; y++) for (int x = p.x; x < p.x + w; x++) {
                int t = g_map.tiles[y][x];
                clean &= t == tile || (sea && y >= p.y + 2 && y <= p.y + 4 && x >= p.x + 2 && x <= p.x + 4) || ((t == TILE_GRASS || t == TILE_MEADOW) && (tile == TILE_GRASS || tile == TILE_MEADOW));
                clean &= g_map.route[y][x] == ROUTE_NONE;
            }
            for (int y = p.y - 3; y < p.y + h + 4; y++) for (int x = p.x - 3; x < p.x + w + 3; x++) { int a = x, b = y; trail |= in_world(&a, &b) && g_map.route[b][a] != ROUTE_NONE; }
            float near = 1e9f;
            for (int j = 0; j < POI_COUNT; j++) if (j != i && g_map.pois[j].laid)
                near = fminf(near, hypotf((float)wrap_dx(g_map.pois[j].x - p.x), (float)wrap_dy(g_map.pois[j].y - p.y)));
            float home = hypotf((float)wrap_dx(p.x - MAP_WIDTH / 2), (float)wrap_dy(p.y - MAP_HEIGHT / 2));
            bool ok = whole && reached && clean && near >= 50;
            bad += !ok;
            printf("  %-22s %4d,%4d  home %4.0f  nearest place %4.0f  %s%s%s%s%s\n", poi_name(i), p.x, p.y, home, near,
                   trail ? "trail" : "-", whole ? "" : "  NOT WHOLE", reached ? "" : "  NOT REACHED", clean ? "" : "  GROUND BROKEN", near >= 50 ? "" : "  CROWDED");
        }
        fflush(stdout);
    }
    printf("%d failures over %d worlds\n", bad, (int)seeds.size());
    return bad != 0;
}
