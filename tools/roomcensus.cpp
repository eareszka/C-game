// The villages' rooms over world after world (src/village_rooms.inc, the
// user's 2026-12-21 ask: "no two are the same"): per pool, how many villages
// and doors a world has against its cap and the rooms it is to have, and
// whether any room opens from two doors of one world. A pool whose rooms are
// not all drawn yet still opens the start town's rooms 2..6; it is listed as
// pending and its repeats are not counted.
//
//   roomcensus.exe [count [first_seed]]   # default: 200 worlds from seed 1
//
// Exits 1 if a pool's villages pass its cap, a village has more doors than its
// pool allows, or a dealt room repeats. Build: `make roomcensus`, run from the repo root.
//
// It links the traced tilemap object (GEN_TRACE, as coastprobe does) and stops
// each world at the stage after the villages: their houses and doors are all
// laid by then, and the passes after (the roads above all) are most of a world's time.
#include <SDL2/SDL.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include "tilemap.h"
#include "persist.h"
#include "towns.h"
#include "poi.h"

static Tilemap g_map;
struct Villages_laid {};
void gen_trace_stage(const Tilemap*, const char* stage) {
    if (!strcmp(stage, "before Castles")) throw Villages_laid{};
}
struct ShoreTally;
void gen_trace_shore(const ShoreTally*) {}

int main(int argc, char** argv) {
    int count = argc > 1 ? atoi(argv[1]) : 200;
    unsigned first = argc > 2 ? (unsigned)strtoul(argv[2], nullptr, 10) : 1;
    SDL_SetMainReady();
    SDL_Init(SDL_INIT_VIDEO);
    int bad = 0;
    int vmax[VP_COUNT] = {}, dmax[VP_COUNT] = {}, per_village_max[VP_COUNT] = {};
    long vsum[VP_COUNT] = {}, dsum[VP_COUNT] = {}, total_villages = 0;
    int fewest = 99;
    // by the house's width (4, 5, 6): the most doors of it a world has, and the mean
    int wmax[VP_COUNT][3] = {}; long wsum[VP_COUNT][3] = {};
    for (int w = 0; w < count; w++) {
        unsigned seed = first + (unsigned)w;
        persist_clear();
        memset(&g_map, 0, sizeof g_map);
        memset(poi_states(), 0, sizeof(uint16_t) * POI_COUNT);
        tilemap_build_overworld_phase1(&g_map, seed);
        try { tilemap_build_overworld_phase2(&g_map, seed); } catch (const Villages_laid&) {}
        int vc[VP_COUNT] = {}, dc[VP_COUNT] = {}, wc[VP_COUNT][3] = {};
        std::map<int, int> seen;      // dealt room -> doors opening it
        for (int v = 0; v < g_map.num_villages; v++) {
            const VillagePlacement& vp = g_map.villages[v];
            int pool = village_pool(&vp), doors = 0;
            vc[pool]++;
            for (int d = 0; d < g_map.num_doors; d++) {
                const InteriorDoor& dr = g_map.doors[d];
                if (dr.x < vp.x || dr.x >= vp.x + VILLAGE_W || dr.y < vp.y || dr.y >= vp.y + VILLAGE_H) continue;
                doors++;
                // the house's width from the door's cell on the sheet: a set's small house
                // has its door in column 0 or 1, the middle one's in 5, the large one's in 11
                int col = (g_map.overlay[dr.y][dr.x] - TILE_TOWN0_BASE) % TOWN0_SHEET_COLS;
                int wi = col <= 1 ? 0 : col == 5 ? 1 : col == 11 ? 2 : -1;
                if (wi < 0) printf("seed %u: a door at %d,%d on sheet column %d\n", seed, dr.x, dr.y, col);
                else wc[pool][wi]++;
                if (dr.interior_id >= 12) seen[dr.interior_id]++;
            }
            dc[pool] += doors;
            if (doors > per_village_max[pool]) per_village_max[pool] = doors;
            if (doors * VILLAGE_CAP[pool] > village_pool_target(pool)) {
                printf("seed %u: a %s village has %d doors, more than its pool allows\n", seed, village_pool_name(pool), doors);
                bad++;
            }
        }
        for (auto& [room, n] : seen)
            if (n > 1) { printf("seed %u: room %d opens from %d doors\n", seed, room, n); bad++; }
        for (int p = 0; p < VP_COUNT; p++) {
            if (vc[p] > VILLAGE_CAP[p]) { printf("seed %u: %d %s villages, cap %d\n", seed, vc[p], village_pool_name(p), VILLAGE_CAP[p]); bad++; }
            if (vc[p] > vmax[p]) vmax[p] = vc[p];
            if (dc[p] > dmax[p]) dmax[p] = dc[p];
            vsum[p] += vc[p]; dsum[p] += dc[p];
            for (int k = 0; k < 3; k++) { if (wc[p][k] > wmax[p][k]) wmax[p][k] = wc[p][k]; wsum[p][k] += wc[p][k]; }
        }
        total_villages += g_map.num_villages;
        if (g_map.num_villages < fewest) fewest = g_map.num_villages;
        fflush(stdout);
    }
    printf("\n%d worlds from seed %u; villages a world: mean %.2f, fewest %d\n\n", count, first, (double)total_villages / count, fewest);
    printf("%-10s %4s %9s %9s %10s %10s %10s %7s %s\n", "pool", "cap", "vil max", "vil mean", "doors max", "doors mean", "per vil", "rooms", "");
    for (int p = 0; p < VP_COUNT; p++)
        printf("%-10s %4d %9d %9.2f %10d %10.2f %10d %3d/%-3d %s\n", village_pool_name(p), VILLAGE_CAP[p], vmax[p], (double)vsum[p] / count,
               dmax[p], (double)dsum[p] / count, per_village_max[p], village_pool_rooms(p), village_pool_target(p),
               village_pool_rooms(p) >= village_pool_target(p) ? "dealt" : "pending");
    printf("\nby house width, doors a world: max (mean)\n%-10s %12s %12s %12s\n", "pool", "4 wide", "5 wide", "6 wide");
    for (int p = 0; p < VP_COUNT; p++)
        printf("%-10s %4d (%5.2f) %4d (%5.2f) %4d (%5.2f)\n", village_pool_name(p), wmax[p][0], (double)wsum[p][0] / count,
               wmax[p][1], (double)wsum[p][1] / count, wmax[p][2], (double)wsum[p][2] / count);
    printf("\n%s\n", bad ? "FAIL" : "ok");
    return bad ? 1 : 0;
}
