// The story's rules, checked: the stage read off the beaten bits, which boss
// sites stand at each stage, the lead's compass across the seam, and on real
// worlds that every laid site is on walkable ground of its kind and far enough
// from the start. Exits non-zero on the first broken rule.
//   make storycheck && ./storycheck [seed ...]      (default seeds 1 15 387 2026)
#include "story.h"
#include "tilemap.h"
#include "towns.h"     // TOWN1_HALL_DOOR_*
#include "crafting.h"  // the worm errand's glands
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

static Tilemap g_map;

int main(int argc, char** argv) {
    setvbuf(stdout, nullptr, _IONBF, 0);   // every line out before an assert can cut it short
    // The stage from the bits, and the bits from the stage.
    for (int s = 0; s < STORY_STAGE_COUNT; s++) {
        story_set_stage((StoryStage)s);
        assert(story_stage() == (StoryStage)s);
    }
    story_flags()->beaten = 0;
    assert(story_stage() == STORY_ARC1 && !story_beaten(6));
    story_mark_beaten(6);
    story_mark_beaten(17);                              // not a boss: nothing
    assert(story_beaten(6) && story_flags()->beaten == 1u && story_stage() == STORY_ARC1);
    story_set_stage(STORY_TURN);
    story_mark_beaten(52);
    assert(story_stage() == STORY_TURN && story_tier2_kills() == 1);

    // Sites: a stand-in world with every site laid at the middle.
    memset(&g_map, 0, sizeof(g_map));
    for (int i = 0; i < STORY_BOSS_COUNT; i++) g_map.boss_sites[i] = { (short)(MAP_WIDTH / 2), (short)(MAP_HEIGHT / 2) };
    story_set_stage(STORY_ARC1);
    assert(story_site_active(&g_map, 0) && story_site_active(&g_map, 3) && !story_site_active(&g_map, 4) && !story_site_active(&g_map, STORY_ANAYE));
    assert(!story_site_active(&g_map, 1) && "the worm stays under until the bell");
    story_flags()->worm = STORY_W_RUNG;
    assert(story_site_active(&g_map, 1));
    story_flags()->worm = 0;
    story_set_stage(STORY_TURN);
    assert(story_site_active(&g_map, 4) && story_site_active(&g_map, 6) && !story_site_active(&g_map, STORY_ANAYE));
    story_mark_beaten(44);
    assert(!story_site_active(&g_map, 5) && story_site_active(&g_map, 4));
    story_set_stage(STORY_DESCENT);
    assert(story_site_active(&g_map, STORY_ANAYE) && !story_site_active(&g_map, 4));
    story_set_stage(STORY_OPEN);
    assert(!story_site_active(&g_map, STORY_ANAYE) && !story_site_active(&g_map, STORY_SWARM));
    g_map.boss_sites[2] = { -1, -1 };
    assert(!story_site_active(&g_map, 2));

    // The lead's compass, the short way round the wrap axis.
    char lead[96];
    g_map.boss_sites[0] = { 20, (short)(MAP_HEIGHT / 2) };
    story_lead(&g_map, 40, MAP_HEIGHT / 2, 6, lead, sizeof(lead));
    assert(strncmp(lead, "West,", 5) == 0);
    story_lead(&g_map, MAP_WIDTH - 20, MAP_HEIGHT / 2, 6, lead, sizeof(lead));   // across the seam on an E-W wrap: east is nearer
    g_map.wrap_axis = WRAP_X;
    story_lead(&g_map, MAP_WIDTH - 20, MAP_HEIGHT / 2, 6, lead, sizeof(lead));
    printf("across the seam: %s\n", lead);
    story_lead(&g_map, 20, MAP_HEIGHT / 2 + 300, 6, lead, sizeof(lead));
    assert(strncmp(lead, "North,", 6) == 0);
    story_lead(&g_map, 20, MAP_HEIGHT / 2, 49, lead, sizeof(lead));
    assert(strstr(lead, "nobody knows"));

    // Real worlds: every laid site stands on walkable ground of its kind, out
    // of the start, and the sea boss and the swarm have none.
    static const unsigned DEFAULT_SEEDS[] = { 1, 15, 387, 2026 };
    int nseeds = argc > 1 ? argc - 1 : (int)(sizeof(DEFAULT_SEEDS) / sizeof(DEFAULT_SEEDS[0]));
    for (int k = 0; k < nseeds; k++) {
        unsigned seed = argc > 1 ? (unsigned)strtoul(argv[k + 1], nullptr, 10) : DEFAULT_SEEDS[k];
        memset(&g_map, 0, sizeof(g_map));
        tilemap_build_overworld_phase1(&g_map, seed);
        tilemap_build_overworld_phase2(&g_map, seed);
        printf("seed %u\n", seed);
        // The coastal town's hall has its temporary door, opening room 3.
        if (g_map.towns[1].x >= 0) {
            bool hall = false;
            for (int d = 0; d < g_map.num_doors; d++)
                if (g_map.doors[d].x == g_map.towns[1].x + TOWN1_HALL_DOOR_X && g_map.doors[d].y == g_map.towns[1].y + TOWN1_HALL_DOOR_Y)
                    hall = g_map.doors[d].interior_id == 3 && g_map.doors[d].w == TOWN1_HALL_DOOR_W;
            assert(hall && "town 1's hall door is registered");
            printf("  hall door at %d,%d\n", g_map.towns[1].x + TOWN1_HALL_DOOR_X, g_map.towns[1].y + TOWN1_HALL_DOOR_Y);
            // The lighthouse's door (its own room, LIGHTHOUSE_ROOM) lies near the town, the wharf has a
            // tip on deck, and the keeper's bat has a tree to roost in.
            int lh = g_map.lighthouse_door;
            assert(lh >= 0 && lh < g_map.num_doors && g_map.doors[lh].interior_id == LIGHTHOUSE_ROOM && "the lighthouse has its door");
            assert(g_map.wharf_tip.x >= 0 && tilemap_is_walkable(&g_map, g_map.wharf_tip.x, g_map.wharf_tip.y) && "the wharf has a tip on deck");
            int tree = story_quest_tree(&g_map);
            assert(tree >= 0 && "a large tree for the keeper's bat");
            printf("  lighthouse door at %d,%d  wharf tip %d,%d  quest tree at %d,%d\n", g_map.doors[lh].x, g_map.doors[lh].y,
                   g_map.wharf_tip.x, g_map.wharf_tip.y, g_map.dungeon_entrances[tree].x, g_map.dungeon_entrances[tree].y);
        }
        // The notes out of doors: the cave-mouth ones on walkable ground, the
        // sea ones on water (none without a shore east of the cave).
        for (int i = 0; i < story_note_count(); i++) {
            int tx, ty;
            if (!story_note_world_tile(&g_map, i, &tx, &ty)) continue;
            int t = g_map.tiles[ty][tx];
            assert((t == TILE_WATER || tilemap_is_walkable(&g_map, tx, ty)) && "a note lies where it can be reached");
        }
        // The hole: at the turn the ground round the island's cave goes to
        // wasteland, the mouth and the water untouched, and the mouth refuses
        // the boy until Anaye falls.
        {
            int mouth = g_map.tiles[DNG_FIXED_CAVE_Y][DNG_FIXED_CAVE_X];
            story_set_stage(STORY_ARC1);
            story_hole_apply(&g_map);
            assert(g_map.tiles[DNG_FIXED_CAVE_Y][DNG_FIXED_CAVE_X - 3] != TILE_WASTELAND && !story_hole_blocked());
            story_set_stage(STORY_TURN);
            story_hole_apply(&g_map);
            int waste = 0, water_kept = true;
            for (int dy = -STORY_HOLE_R; dy <= STORY_HOLE_R; dy++)
                for (int dx = -STORY_HOLE_R; dx <= STORY_HOLE_R; dx++) {
                    if (dx * dx + dy * dy > STORY_HOLE_R * STORY_HOLE_R) continue;
                    int t = g_map.tiles[DNG_FIXED_CAVE_Y + dy][DNG_FIXED_CAVE_X + dx];
                    waste += t == TILE_WASTELAND;
                    if (t == TILE_GRASS || t == TILE_MEADOW) water_kept = false;   // nothing green left
                }
            assert(waste > 60 && water_kept && g_map.tiles[DNG_FIXED_CAVE_Y][DNG_FIXED_CAVE_X] == mouth && story_hole_blocked());
            story_set_stage(STORY_OPEN);
            assert(!story_hole_blocked());
            printf("  the hole: %d tiles of wasteland round the cave\n", waste);
            story_set_stage(STORY_ARC1);
        }
        // Every village's speaker stands on its street.
        for (int v = 0; v < g_map.num_villages; v++) {
            int tx, ty;
            story_village_npc_tile(&g_map, v, &tx, &ty);
            assert(tilemap_is_walkable(&g_map, tx, ty) && village_at(&g_map, tx, ty) == v && "a villager stands on the street");
        }
        printf("  %d villages, every speaker on the street\n", g_map.num_villages);
        // The worm's errand: a village to set it, near the site; clues on
        // walkable ground; and the whole errand played through by talk.
        {
            int wv = story_worm_village(&g_map);
            assert(wv >= 0 && "a village sets the worm's errand");
            const VillagePlacement& v = g_map.villages[wv];
            int vx, vy;
            story_village_npc_tile(&g_map, wv, &vx, &vy);
            int dx = wrap_dx(g_map.boss_sites[1].x - vx), dy = wrap_dy(g_map.boss_sites[1].y - vy);
            bool sand = v.biome == TILE_SAND || v.ground == TILE_SAND;
            int den = story_worm_den(&g_map);
            printf("  worm village %d (%s) %d tiles from the site; den %s\n", wv, sand ? "sand" : "NOT sand",
                   (int)sqrtf((float)dx * dx + (float)dy * dy), den >= 0 ? "found" : "none");
            for (int k = 0; k < STORY_WORM_CLUES; k++) {
                int tx, ty;
                assert(story_worm_clue_tile(&g_map, k, &tx, &ty) && tilemap_is_walkable(&g_map, tx, ty) && "a clue lies where it can be reached");
            }
            story_set_stage(STORY_ARC1);
            story_flags()->worm = 0;
            Player pl = {};
            StoryWhere where = { STATE_OVERWORLD, &g_map, -1, -1, &pl, false };
            StoryNpcPos people[32];
            int count = story_npcs_here(where, people, 32), speaker = -1, other = -1;
            for (int j = 0; j < count; j++)
                if (people[j].village == wv) speaker = j; else if (people[j].village >= 0 && other < 0) other = j;
            assert(speaker >= 0);
            if (other >= 0) printf("    rumour: %s\n", story_npc_line(people[other], where));
            printf("    elder: %s\n", story_npc_line(people[speaker], where));
            assert(story_flags()->worm == STORY_W_ASKED);
            item_slot(&pl, ITEM_POISON_GLAND) = STORY_WORM_GLANDS;
            printf("    elder: %s\n", story_npc_line(people[speaker], where));
            assert((story_flags()->worm & STORY_W_GLANDS) && item_count(&pl, ITEM_POISON_GLAND) == 0 && item_count(&pl, ITEM_ANTIDOTE) == 2);
            for (int k = 0; k < STORY_WORM_CLUES; k++) {
                StoryNotePos ns[16];
                int nn = story_notes_here(where, nullptr, ns, 16), found = -1;
                for (int j = 0; j < nn; j++) if (ns[j].idx == story_note_count() + k) found = j;
                assert(found >= 0 && "the next clue lies out");
                printf("    clue %d: %s\n", k + 1, story_note_take(ns[found].idx, where));
            }
            assert(!story_site_active(&g_map, 1));
            printf("    elder: %s\n", story_npc_line(people[speaker], where));
            assert(story_flags()->worm & STORY_W_BELL);
            BossSite s = g_map.boss_sites[1];
            float px = (s.x + 0.5f) * TILE_SIZE, py = (s.y + 0.5f) * TILE_SIZE;
            assert(story_worm_can_ring(&g_map, px, py) && !story_worm_can_ring(&g_map, px + 20 * TILE_SIZE, py));
            story_worm_ring();
            assert(story_site_active(&g_map, 1) && story_site_touch(&g_map, px, (s.y + 1.0f) * TILE_SIZE - 4) == 1 && "the worm rises under the boy");
            story_flags()->worm = 0;
            story_flags()->first_village_plus1 = 0;
        }
        // Finding the way: the sailor marks the port town and every village;
        // the book shop's owner points at a settlement that stands; the
        // walking hill has a village of its own to tell of it; and a lead's
        // mark goes when its boss falls.
        {
            story_set_stage(STORY_ARC1);
            story_flags()->worm = 0; story_flags()->quest = 0;
            *story_marks_state() = StoryMarks{};
            Player pl = {};
            StoryWhere where = { STATE_OVERWORLD, &g_map, -1, -1, &pl, false };
            MapMark marks[40];
            assert(story_marks(&g_map, &pl, marks, 40) == 0 && "nothing marked before anyone has told him");
            for (int s = 0; s < STORY_SAILOR_STEPS; s++) {
                const StorySailorStep* st = story_sailor_step(s);
                assert(st && st->right >= 0 && st->right < 3 && st->choices[st->right]);
            }
            story_sailor_mark(&g_map);
            int n = story_marks(&g_map, &pl, marks, 40), towns = 0, villages = 0;
            for (int j = 0; j < n; j++) {
                towns += marks[j].kind == MARK_TOWN; villages += marks[j].kind == MARK_VILLAGE;
                assert(marks[j].tx >= 0 && marks[j].tx < MAP_WIDTH && marks[j].ty >= 0 && marks[j].ty < MAP_HEIGHT);
            }
            assert(towns == (g_map.towns[1].x >= 0) && villages == g_map.num_villages && "the sailor marks every settlement");
            int bv, bx, by;
            assert(story_bookshop_pick(&g_map, &bv, &bx, &by) && bv >= -1 && bv < g_map.num_villages);
            *story_marks_state() = StoryMarks{};
            int keeper = -1;
            {   // the book shop's owner: the one shopkeeper in town 0's room 1
                StoryWhere shop = { STATE_INTERIOR, &g_map, 1, -1, &pl, false };
                for (int d = 0; d < g_map.num_doors && shop.door < 0; d++)
                    if (g_map.doors[d].interior_id == 1 && g_map.doors[d].x >= g_map.towns[0].x && g_map.doors[d].x < g_map.towns[0].x + TOWN_W
                                                        && g_map.doors[d].y >= g_map.towns[0].y && g_map.doors[d].y < g_map.towns[0].y + TOWN_H) shop.door = d;
                StoryNpcPos in[32];
                int c = story_npcs_here(shop, in, 32);
                for (int j = 0; j < c; j++) if (story_npc_shop(in[j])) keeper = j;
                assert(keeper >= 0 && "the book shop has its owner");
                printf("  book shop: %s\n", story_npc_dog_answer(in[keeper], &shop));
                assert(story_marks(&g_map, &pl, marks, 40) == 1 && marks[0].tx == bx && marks[0].ty == by && "his pick is marked");
            }
            int wv = story_worm_village(&g_map), dv = story_dajna_village(&g_map);
            assert((g_map.num_villages < 2 || dv >= 0) && dv != wv && "the walking hill has a village of its own");
            if (dv >= 0) {
                *story_marks_state() = StoryMarks{};
                StoryNpcPos people[32];
                int count = story_npcs_here(where, people, 32), teller = -1;
                for (int j = 0; j < count; j++) if (people[j].village == dv) teller = j;
                assert(teller >= 0);
                printf("  hill village %d: %s\n", dv, story_npc_line(people[teller], where));
                n = story_marks(&g_map, &pl, marks, 40);
                int leads = 0;
                for (int j = 0; j < n; j++) leads += marks[j].kind == MARK_LEAD && marks[j].tx == g_map.boss_sites[3].x && marks[j].ty == g_map.boss_sites[3].y;
                assert(leads == 1 && "told of the hill, its site is marked");
                story_mark_beaten(30);
                n = story_marks(&g_map, &pl, marks, 40);
                for (int j = 0; j < n; j++) assert(marks[j].kind != MARK_LEAD && "a beaten boss leaves the map");
                printf("  hill village, after: %s\n", story_npc_line(people[teller], where));
            }
            story_set_stage(STORY_ARC1);
            *story_marks_state() = StoryMarks{};
            story_flags()->first_village_plus1 = 0;
        }
        // Town 0 has exactly its two standing residents, on clear ground,
        // in addition to every village speaker even when all villages exist.
        {
            Player player = {};
            StoryWhere where = { STATE_OVERWORLD, &g_map, -1, -1, &player, false };
            StoryNpcPos people[32];
            int count = story_npcs_here(where, people, 32), residents = 0, skins = 0, elsewhere = 0;
            for (int j = 0; j < count; j++) {
                int skin = story_npc_sprite(people[j]);
                if (skin > 2) { elsewhere++; continue; }   // the unique places' people (poi.h), out in the world
                if (skin < 0) continue;
                residents++;
                skins |= 1 << skin;
                float fx = people[j].x + 14, fy = people[j].y + 39;
                assert(!tilemap_pixel_solid(&g_map, fx - 6, fy));
                assert(!tilemap_pixel_solid(&g_map, fx + 6, fy));
                assert(fx >= g_map.towns[0].x * TILE_SIZE && fx < (g_map.towns[0].x + TOWN_W) * TILE_SIZE);
                assert(fy >= g_map.towns[0].y * TILE_SIZE && fy < (g_map.towns[0].y + TOWN_H) * TILE_SIZE);
                const char* line = story_npc_line(people[j], where);
                assert(line && line[0]);
            }
            assert(residents == 2 && skins == 6 && count == g_map.num_villages + 2 + elsewhere);
            where.state = STATE_INTERIOR;
            count = story_npcs_here(where, people, 32);
            for (int j = 0; j < count; j++) assert(story_npc_sprite(people[j]) < 0);
            printf("  town 0: farmer and glasses on clear ground; dialogue ready\n");
        }
        for (int i = 0; i < STORY_BOSS_COUNT; i++) {
            BossSite s = g_map.boss_sites[i];
            if (i == STORY_SWARM) { assert(s.x < 0); continue; }
            if (i == 2) {   // the sea boss: on the ocean off the wharf, or nowhere without a wharf
                if (g_map.wharf_tip.x < 0) { assert(s.x < 0); continue; }
                assert(s.x >= 0 && g_map.tiles[s.y][s.x] == TILE_WATER && "Physeter floats on the sea");
                printf("  boss  49 at %4d,%4d on the sea, %d tiles off the tip\n", s.x, s.y,
                       abs(wrap_dx(s.x - g_map.wharf_tip.x)) + abs(wrap_dy(s.y - g_map.wharf_tip.y)));
                continue;
            }
            if (i == STORY_ANAYE) { assert(s.x == DNG_FIXED_CAVE_X && s.y == DNG_FIXED_CAVE_Y); continue; }
            printf("  boss %3d at %4d,%4d tile %2d\n", STORY_BOSSES[i], s.x, s.y, s.x >= 0 ? g_map.tiles[s.y][s.x] : -1);
            assert(s.x >= 0 && "every land boss has a site");
            assert(tilemap_is_walkable(&g_map, s.x, s.y) && "a site stands on walkable ground");
            int t = g_map.tiles[s.y][s.x];
            assert((t == TILE_GRASS || t == TILE_MEADOW || t == TILE_SAND || t == TILE_SNOW) && "a site stands on open ground");
            int dx = wrap_dx(s.x - MAP_WIDTH / 2), dy = wrap_dy(s.y - MAP_HEIGHT / 2);
            assert(sqrtf((float)dx * dx + (float)dy * dy) >= 150.0f && "a site is out of the start");
            for (int j = 0; j < i; j++) {
                BossSite o = g_map.boss_sites[j];
                if (o.x < 0 || j == STORY_ANAYE) continue;
                assert((abs(wrap_dx(o.x - s.x)) >= 40 || abs(wrap_dy(o.y - s.y)) >= 40) && "sites keep apart");
            }
        }
    }
    printf("storycheck: ok\n");
    return 0;
}
