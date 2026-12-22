#include "courier.h"
#include "gardener.h"
// The story's state, people and boss sites. See include/story.h.
#include "core.h"
#include "story.h"
#include "fisher.h"
#include "sailor_fisher.h"
#include "resident.h"
#include "grandmother.h"
#include "woodcutter.h"
#include "mother.h"
#include "intro.h"      // intro_active: the dog not yet taken
#include "tilemap.h"
#include "towns.h"      // TOWN_W/H: is a door in a town's footprint
#include "interior.h"   // IMAP_TILE
#include "battle.h"     // enemy_sheet_info: a boss's idle sheet, drawn on the map
#include "camera.h"
#include "crafting.h"   // the keeper's wood and book
#include "dungeon.h"    // dungeon_wiring_for: the bat's tree
#include <SDL2/SDL_image.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

static_assert(BOSS_SITE_COUNT == STORY_BOSS_COUNT, "Tilemap::boss_sites is one row a story boss");

static StoryFlags s_flags;
StoryFlags* story_flags() { return &s_flags; }
static StoryMarks s_marks;
StoryMarks* story_marks_state() { return &s_marks; }
// Told of a boss's site: it goes on the map.
static void mark_lead(int boss) { int i = story_boss_index(boss); if (i >= 0) s_marks.leads |= (uint16_t)(1u << i); }
static void mark_village(int v) { if (v >= 0 && v < 15) s_marks.places |= 1u << (2 + v); }

int story_boss_index(int enemy_id) {
    for (int i = 0; i < STORY_BOSS_COUNT; i++)
        if (STORY_BOSSES[i] == enemy_id) return i;
    return -1;
}
bool story_beaten(int enemy_id) {
    int i = story_boss_index(enemy_id);
    return i >= 0 && ((s_flags.beaten >> i) & 1u);
}
void story_mark_beaten(int enemy_id) {
    int i = story_boss_index(enemy_id);
    if (i >= 0) s_flags.beaten |= 1u << i;
}

// The bits of each tier, in story order.
static const uint32_t TIER1_BITS = (1u << STORY_TIER1) - 1;                          // 06 23 49 30
static const uint32_t TIER2_BITS = ((1u << STORY_TIER2) - 1) << STORY_TIER1;         // 52 44 98
static const uint32_t ANAYE_BIT  = 1u << STORY_ANAYE;
static const uint32_t SWARM_BIT  = 1u << STORY_SWARM;

StoryStage story_stage() {
    uint32_t b = s_flags.beaten;
    if ((b & TIER1_BITS) != TIER1_BITS) return STORY_ARC1;
    if ((b & TIER2_BITS) != TIER2_BITS) return STORY_TURN;
    if (!(b & ANAYE_BIT))               return STORY_DESCENT;
    if (!(b & SWARM_BIT))               return STORY_OPEN;
    return STORY_AMNESIA;
}
void story_set_stage(StoryStage s) {
    static const uint32_t UP_TO[STORY_STAGE_COUNT] = {
        0, TIER1_BITS, TIER1_BITS | TIER2_BITS, TIER1_BITS | TIER2_BITS | ANAYE_BIT,
        TIER1_BITS | TIER2_BITS | ANAYE_BIT | SWARM_BIT };
    s_flags.beaten = UP_TO[s];
}
int story_tier2_kills() {
    int n = 0;
    for (int i = STORY_TIER1; i < STORY_TIER1 + STORY_TIER2; i++) n += (s_flags.beaten >> i) & 1u;
    return n;
}

// ── Boss sites ───────────────────────────────────────────────────────────────

bool story_site_active(const Tilemap* map, int i) {
    if (i < 0 || i >= STORY_BOSS_COUNT || map->boss_sites[i].x < 0) return false;
    if ((s_flags.beaten >> i) & 1u) return false;
    StoryStage st = story_stage();
    if (i == 1)                        return (s_flags.worm & STORY_W_RUNG) != 0;   // the worm: only once the bell has called it
    if (i < STORY_TIER1)               return true;
    if (i < STORY_TIER1 + STORY_TIER2) return st >= STORY_TURN;
    if (i == STORY_ANAYE)              return st == STORY_DESCENT;
    return false;
}

// The boss's idle sheet, frame 0, as its stand-in on the map: loaded once
// each, sized from the sheet's layout. w, h are art pixels, drawn at the
// camera's zoom. Nothing drawn yet = a red box.
struct SiteArt { SDL_Texture* tex; int w, h; bool tried; };
static SiteArt s_art[STORY_BOSS_COUNT];
static const SiteArt& site_art(SDL_Renderer* ren, int i) {
    SiteArt& a = s_art[i];
    if (!a.tried && ren) {
        a.tried = true;
        int frames = 1; bool rows = false;
        if (const char* path = enemy_sheet_info(STORY_BOSSES[i], &frames, &rows)) {
            a.tex = IMG_LoadTexture(ren, path);
            if (a.tex) {
                int tw = 0, th = 0;
                SDL_QueryTexture(a.tex, nullptr, nullptr, &tw, &th);
                a.w = tw / (frames > 0 ? frames : 1);
                a.h = rows ? th / 8 : th;
            }
        }
    }
    return a;
}
// A site's ground point: the tile's bottom middle, in world pixels.
static void site_foot(const Tilemap* map, int i, float* fx, float* fy) {
    *fx = (map->boss_sites[i].x + 0.5f) * TILE_SIZE;
    *fy = (map->boss_sites[i].y + 1.0f) * TILE_SIZE;
}

int story_site_touch(const Tilemap* map, float pcx, float pcy) {
    for (int i = 0; i < STORY_BOSS_COUNT; i++) {
        if (!story_site_active(map, i)) continue;
        float fx, fy;
        site_foot(map, i, &fx, &fy);
        // Its drawn body, or a tile of it before the sheet is known.
        const SiteArt& a = s_art[i];
        float hw = a.tex ? a.w * 0.5f : 16.0f, hh = a.tex ? a.h * 0.6f : 16.0f;
        float dx = wrap_dpx(pcx - fx), dy = wrap_dpy(pcy - fy);
        if (dx >= -hw - 6.0f && dx <= hw + 6.0f && dy >= -hh && dy <= 20.0f) return i;
    }
    return -1;
}

void story_site_flash_at(const Tilemap* map, int i, float* x, float* y) {
    float fx, fy;
    site_foot(map, i, &fx, &fy);
    const SiteArt& a = s_art[i];
    *x = fx;
    *y = fy - (a.tex ? a.h * 0.5f : 16.0f);
}

void story_sites_draw(SDL_Renderer* ren, const Camera* cam, const Tilemap* map) {
    for (int i = 0; i < STORY_BOSS_COUNT; i++) {
        if (!story_site_active(map, i)) continue;
        float fx, fy;
        site_foot(map, i, &fx, &fy);
        const SiteArt& a = site_art(ren, i);
        float z = cam->zoom;
        // ponytail: drawn at its canonical position only; a site at the seam
        // shows from one side. Wrap it like the tiles if one ever lands there.
        if (a.tex) {
            SDL_Rect src = { 0, 0, a.w, a.h };
            SDL_Rect dst = { cam_px(cam, fx) - (int)(a.w * z * 0.5f), cam_py(cam, fy) - (int)(a.h * z), (int)(a.w * z), (int)(a.h * z) };
            SDL_RenderCopy(ren, a.tex, &src, &dst);
        } else {
            SDL_Rect r = { cam_px(cam, fx) - (int)(16 * z), cam_py(cam, fy) - (int)(32 * z), (int)(32 * z), (int)(32 * z) };
            SDL_SetRenderDrawColor(ren, 200, 30, 30, 255);
            SDL_RenderFillRect(ren, &r);
        }
    }
}

// ── Leads ────────────────────────────────────────────────────────────────────

// The ground each boss's site is laid on (tilemap.cpp, the boss-site stage),
// as the leads say it. Story order.
static const char* const SITE_GROUND[STORY_BOSS_COUNT] = {
    "in the grass", "in the sand", "on the sea", "in the sand", "in the snow", "on the shore", "in the woods", "at the hole", "in the deep" };
static const char* const DIR8[8] = { "east", "south-east", "south", "south-west", "west", "north-west", "north", "north-east" };

// "north-east, far, <what>." for a tile offset (wrapped already); lower case,
// to sit inside a sentence.
static void dir_text(int dx, int dy, const char* what, char* buf, int n) {
    const float PI8 = 3.14159265f / 8.0f;
    int oct = (int)floorf((atan2f((float)dy, (float)dx) + PI8) / (2.0f * PI8));
    oct = ((oct % 8) + 8) % 8;
    float d = sqrtf((float)dx * dx + (float)dy * dy);
    const char* how_far = d < 150.0f ? "not far" : d < 400.0f ? "far" : "very far";
    if (what) snprintf(buf, n, "%s, %s, %s.", DIR8[oct], how_far, what);
    else      snprintf(buf, n, "%s, %s", DIR8[oct], how_far);
}
void story_dir_short(int dx, int dy, char* buf, int n) { dir_text(dx, dy, nullptr, buf, n); }

void story_lead(const Tilemap* map, int from_tx, int from_ty, int boss, char* buf, int n) {
    int i = story_boss_index(boss);
    if (i < 0 || map->boss_sites[i].x < 0) { snprintf(buf, n, "Where it is, nobody knows."); return; }
    dir_text(wrap_dx(map->boss_sites[i].x - from_tx), wrap_dy(map->boss_sites[i].y - from_ty), SITE_GROUND[i], buf, n);
    buf[0] = (char)toupper((unsigned char)buf[0]);   // a sentence of its own
}

// ── The lighthouse keeper's errand ───────────────────────────────────────────

int story_quest_tree(const Tilemap* map) {
    if (map->towns[1].x < 0) return -1;
    int cx = map->towns[1].x + TOWN_W / 2, cy = map->towns[1].y + TOWN_H / 2, best = -1;
    long best_d2 = 0;
    for (int i = 0; i < map->num_dungeon_entrances; i++) {
        const DungeonEntrance& e = map->dungeon_entrances[i];
        if (e.type != DUNGEON_ENT_LARGE_TREE) continue;
        long dx = wrap_dx(e.x - cx), dy = wrap_dy(e.y - cy), d2 = dx * dx + dy * dy;
        if (best < 0 || d2 < best_d2) { best = i; best_d2 = d2; }
    }
    return best;
}

bool story_boat_spot(const Tilemap* map, int* tx, int* ty) {
    if (map->wharf_tip.x < 0) return false;
    static const int SEA_DX[4] = { -1, 1, 0, 0 }, SEA_DY[4] = { 0, 0, -1, 1 };   // ocean_side: W E N S
    *tx = wrap_x(map->wharf_tip.x + SEA_DX[map->ocean_side & 3]);
    *ty = wrap_y(map->wharf_tip.y + SEA_DY[map->ocean_side & 3]);
    return true;
}
bool story_boat_ready(const Player* player) {
    return (s_flags.quest & STORY_Q_BOAT_WOOD) && player->sail > 0;
}

bool story_quest_pin(const Tilemap* map, unsigned map_seed, unsigned dungeon_seed, const Player* player) {
    if (!(s_flags.quest & STORY_Q_SAIL_TOLD) || player->sail > 0) return false;
    int tree = story_quest_tree(map);
    return tree >= 0 && dungeon_wiring_for(map, map_seed, tree).seed == dungeon_seed;
}

// What the keeper says in the first arc: the errand, step by step. The wood
// is taken and the book given on the talk that brings enough.
static const int KEEPER_WOOD = 250;
static void keeper_line(const StoryWhere& w, char* buf, int n) {
    Player* pl = w.player;
    int tx = MAP_WIDTH / 2, ty = MAP_HEIGHT / 2;   // the keeper's door, for directions
    if (w.door >= 0 && w.door < w.map->num_doors) { tx = w.map->doors[w.door].x; ty = w.map->doors[w.door].y; }
    char where[96] = "in a tree nobody has found.";
    if (int t = story_quest_tree(w.map); t >= 0)
        dir_text(wrap_dx(w.map->dungeon_entrances[t].x - tx), wrap_dy(w.map->dungeon_entrances[t].y - ty), "in the great tree", where, sizeof(where));
    if (!(s_flags.quest & STORY_Q_BOAT_WOOD)) {
        int wood = item_count(pl, ITEM_WOOD);
        if (wood < KEEPER_WOOD) {
            snprintf(buf, n, "The boat will not float as she is. Bring me %d wood and I will make her sound. You have %d.", KEEPER_WOOD, wood);
            return;
        }
        item_slot(pl, ITEM_WOOD) -= KEEPER_WOOD;
        s_flags.quest |= STORY_Q_BOAT_WOOD | STORY_Q_SAIL_TOLD;
        snprintf(buf, n, "That is wood enough. She will float. But she needs a sail. Buy a Sail Book at the book shop. The cloth is a wing: the great bat that roosts %s", where);
    } else if (pl->sail <= 0) {
        snprintf(buf, n, "The sail. The bat roosts %s Its wings, and a Sail Book from the book shop shows the rest.", where);
    } else if (!story_beaten(49)) {
        char sea[96];
        int fx = w.map->wharf_tip.x >= 0 ? w.map->wharf_tip.x : tx, fy = w.map->wharf_tip.x >= 0 ? w.map->wharf_tip.y : ty;
        story_lead(w.map, fx, fy, 49, sea, sizeof(sea));
        mark_lead(49);
        snprintf(buf, n, "She is ready at the end of the wharf. Out there something sinks boats. %s Go and see what it is.", sea);
    } else {
        snprintf(buf, n, "You came back. Nobody comes back from that. The sea is yours, boy.");
    }
}

// ── The sand village's errand: up to the worm ───────────────────────────────

int story_worm_village(const Tilemap* map) {
    const BossSite& s = map->boss_sites[1];
    if (s.x < 0) return -1;
    int best = -1; bool best_sand = false; long best_d2 = 0;
    for (int v = 0; v < map->num_villages; v++) {
        const VillagePlacement& vp = map->villages[v];
        bool sand = vp.biome == TILE_SAND || vp.ground == TILE_SAND;
        int tx, ty;
        story_village_npc_tile(map, v, &tx, &ty);
        long dx = wrap_dx(s.x - tx), dy = wrap_dy(s.y - ty), d2 = dx * dx + dy * dy;
        if (best < 0 || (sand && !best_sand) || (sand == best_sand && d2 < best_d2)) { best = v; best_sand = sand; best_d2 = d2; }
    }
    return best;
}

int story_worm_den(const Tilemap* map) {
    int v = story_worm_village(map);
    if (v < 0) return -1;
    int tx, ty, best = -1;
    long best_d2 = 0;
    story_village_npc_tile(map, v, &tx, &ty);
    for (int i = 0; i < map->num_dungeon_entrances; i++) {
        const DungeonEntrance& e = map->dungeon_entrances[i];
        if (e.type != DUNGEON_ENT_OASIS && e.type != DUNGEON_ENT_PYRAMID) continue;
        long dx = wrap_dx(e.x - tx), dy = wrap_dy(e.y - ty), d2 = dx * dx + dy * dy;
        if (best < 0 || d2 < best_d2) { best = i; best_d2 = d2; }
    }
    return best;
}

bool story_worm_pin(const Tilemap* map, unsigned map_seed, unsigned dungeon_seed) {
    if (!(s_flags.worm & STORY_W_ASKED) || (s_flags.worm & STORY_W_GLANDS)) return false;
    int den = story_worm_den(map);
    return den >= 0 && dungeon_wiring_for(map, map_seed, den).seed == dungeon_seed;
}

static bool nearest_walkable(const Tilemap* map, int* x, int* y, int r);
// The clues lie a quarter, a half and most of the way from the village's
// well to the soft sand, each on the nearest walkable tile.
bool story_worm_clue_tile(const Tilemap* map, int k, int* tx, int* ty) {
    static const float AT[STORY_WORM_CLUES] = { 0.25f, 0.5f, 0.85f };
    int v = story_worm_village(map);
    if (v < 0 || k < 0 || k >= STORY_WORM_CLUES) return false;
    int vx, vy;
    story_village_npc_tile(map, v, &vx, &vy);
    int dx = wrap_dx(map->boss_sites[1].x - vx), dy = wrap_dy(map->boss_sites[1].y - vy);
    *tx = wrap_x(vx + (int)(dx * AT[k])); *ty = wrap_y(vy + (int)(dy * AT[k]));
    return nearest_walkable(map, tx, ty, 8);
}

bool story_worm_can_ring(const Tilemap* map, float pcx, float pcy) {
    if ((s_flags.worm & (STORY_W_BELL | STORY_W_RUNG)) != STORY_W_BELL || story_beaten(23)) return false;
    const BossSite& s = map->boss_sites[1];
    if (s.x < 0) return false;
    // the site's 7x5 patch (tilemap.cpp, the boss-site stage), and a tile round it
    float dx = wrap_dpx(pcx - (s.x + 0.5f) * TILE_SIZE), dy = wrap_dpy(pcy - (s.y - 1.5f) * TILE_SIZE);
    return fabsf(dx) <= 4.5f * TILE_SIZE && fabsf(dy) <= 3.5f * TILE_SIZE;
}
void story_worm_ring() { s_flags.worm |= STORY_W_RUNG; }

// What the sand village's speaker says in the first arc: the errand, step by
// step. The glands are taken and the antidotes given on the talk that brings
// enough; the bell on the talk after the staff is found.
static const int WORM_ANTIDOTES = 2;
static void worm_line(const StoryWhere& w, int village, char* buf, int n) {
    Player* pl = w.player;
    uint8_t& q = s_flags.worm;
    int vx, vy;
    story_village_npc_tile(w.map, village, &vx, &vy);
    char where[96], site[96];
    story_lead(w.map, vx, vy, 23, site, sizeof(site));
    if (!(q & STORY_W_GLANDS)) {
        int have = item_count(pl, ITEM_POISON_GLAND);
        snprintf(where, sizeof(where), "in the desert ruins, somewhere.");
        if (int d = story_worm_den(w.map); d >= 0) {
            const DungeonEntrance& e = w.map->dungeon_entrances[d];
            dir_text(wrap_dx(e.x - vx), wrap_dy(e.y - vy), e.type == DUNGEON_ENT_OASIS ? "in the oasis" : "in the pyramid", where, sizeof(where));
        }
        if (have < STORY_WORM_GLANDS) {
            bool first = !(q & STORY_W_ASKED);
            q |= STORY_W_ASKED;
            if (first)
                snprintf(buf, n, "Last spring something went under the sand and the goats went with it, every one. Our herder went after them. He has not come back. "
                                 "Whatever it is, it spits like an asp. Bring me %d asp glands and I will make something against it. The asps nest %s",
                         STORY_WORM_GLANDS, where);
            else
                snprintf(buf, n, "%d asp glands, for the antidote. You have %d. The asps nest %s", STORY_WORM_GLANDS, have, where);
            return;
        }
        item_slot(pl, ITEM_POISON_GLAND) -= STORY_WORM_GLANDS;
        int& anti = item_slot(pl, ITEM_ANTIDOTE);
        anti = anti + WORM_ANTIDOTES > ITEM_MAX ? ITEM_MAX : anti + WORM_ANTIDOTES;
        q |= STORY_W_ASKED | STORY_W_GLANDS;
        int cx, cy;
        if (story_worm_clue_tile(w.map, 0, &cx, &cy)) dir_text(wrap_dx(cx - vx), wrap_dy(cy - vy), "at the edge of the dunes", where, sizeof(where));
        else snprintf(where, sizeof(where), "somewhere in the dunes.");
        snprintf(buf, n, "That is enough. Here, take two; you will need them. Now find the herder. His trail went out %s", where);
    } else if (!(q & STORY_W_CLUE3)) {
        int k = !(q & STORY_W_CLUE1) ? 0 : !(q & STORY_W_CLUE2) ? 1 : 2, cx, cy;
        if (story_worm_clue_tile(w.map, k, &cx, &cy)) dir_text(wrap_dx(cx - vx), wrap_dy(cy - vy), "out in the sand", where, sizeof(where));
        else snprintf(where, sizeof(where), "somewhere in the dunes.");
        snprintf(buf, n, k == 0 ? "The herder's trail. It went out %s" : "Keep on after him. The trail goes on %s", where);
    } else if (!(q & STORY_W_BELL)) {
        q |= STORY_W_BELL;
        snprintf(buf, n, "His staff. Then he is gone too. Take his bell. He rang it to call the goats home, and something under the sand heard it. "
                         "Ring it on the soft sand and it will come for you. %s", site);
    } else if (!(q & STORY_W_RUNG)) {
        snprintf(buf, n, "Ring the herder's bell on the soft sand. %s", site);
    } else {
        snprintf(buf, n, "It is up out of the sand. %s Go, before it goes back under.", site);
    }
}

// ── Boss 30's lead: the walking hill ─────────────────────────────────────────

int story_dajna_village(const Tilemap* map) {
    const BossSite& s = map->boss_sites[3];
    if (s.x < 0) return -1;
    int wv = story_worm_village(map), best = -1;
    long best_d2 = 0;
    for (int v = 0; v < map->num_villages; v++) {
        if (v == wv) continue;
        int tx, ty;
        story_village_npc_tile(map, v, &tx, &ty);
        long dx = wrap_dx(s.x - tx), dy = wrap_dy(s.y - ty), d2 = dx * dx + dy * dy;
        if (best < 0 || d2 < best_d2) { best = v; best_d2 = d2; }
    }
    return best;
}

// ── People ───────────────────────────────────────────────────────────────────

// Where a person stands: a room (arg = interior id, tx/ty its tile), or every
// village at once (by the well; one row, one speaker a village).
// SP_DEBUG: as SP_INTERIOR, in test mode only.
// SP_POI: a unique place (arg = its PoiId, tx/ty from its ground's top left).
enum { SP_INTERIOR, SP_VILLAGE, SP_DEBUG, SP_TOWN, SP_POI };
struct StoryNpc {
    int place, arg;
    int town;             // the town whose door the player must have come in by, -1 any
    int tx, ty;
    int lead;             // the boss this one points at, -1 none
    const char* name;     // for the debug dialogue list
    // What it says: 0 the lead (the direction is appended), 1 the lead once
    // its boss is beaten, 2 after the turn, 3 the descent and after, 4 after
    // the swarm (amnesia).
    const char* lines[5];
    int skin = -1;              // story_npc_sprite
    const Shop* shop = nullptr; // a shopkeeper's stock (story_npc_shop)
    float px = -1, py = -1;     // in a room: the sprite's top left in pixels, in place of the tile
    int pace_ms = 0;            // walks on the spot, a beat this long; 0 stands
};
// Town 0's book shop: the books the boy starts out needing.
static const Item TOWN0_BOOK_STOCK[] = { ITEM_RAFT_BOOK, ITEM_KNIFE_BOOK, ITEM_BAND_AID_BOOK };
static const Shop TOWN0_BOOKS = {
    "Every craft starts with a book. Read one and your hands will know the rest.",
    TOWN0_BOOK_STOCK, 3 };
// Town 2's (Xuelin's) book shop, the regional one: the bicycle, and the cold
// gear, halberd and katana. Its keeper stands behind a counter once the shop
// has a room (tools/town2_layout.py's 'book shop' lot); until then no one
// sells these.
static const Item TOWN2_BOOK_STOCK[] = { ITEM_BICYCLE_BOOK, ITEM_COLD_GEAR_BOOK, ITEM_HALBERD_BOOK, ITEM_KATANA_BOOK };
static const Shop TOWN2_BOOKS __attribute__((unused)) = {
    "Books from beyond the snow. Read one on the road and the road gets shorter.",
    TOWN2_BOOK_STOCK, 4 };
static const StoryNpc NPCS[] = {
    // The debug speaker, in the spawn house: a line long enough to page, for
    // working on the speech box
    { SP_DEBUG, 0, -1, 14, 8, -1, "DEBUG", {
        "Debug NPC. This is a test line for the speech box. It runs long on purpose, so that it wraps across several lines and scrolls. Commas breathe, full stops breathe longer... and so do these! Really? THE QUICK BROWN FOX JUMPS OVER THE LAZY DOG. The quick brown fox jumps over the lazy dog. 0123456789 .,!?'-",
        "", "", "", "" } },
    // The town hall keeper, coastal town, until the hall has a room of its own
    { SP_INTERIOR, 3, 1, 12, 8, 6, "HALL KEEPER", {
        "Something has been tearing up the farms at night. Nobody here will go near it. Go and see what it is.",
        "You went out there? The farms have been quiet since. I did not think anyone would.",
        "You killed it. Why would you do that. It was meant to be there. Everything is.",
        "What comes is meant to come. It is written. Go home, boy.",
        "Do I know you? The farms? The farms are fine. They have always been fine." } },
    // The lighthouse keeper, coastal town, in the lighthouse's own room (LIGHTHOUSE_ROOM):
    // the errand (keeper_line) in the first arc, these after
    { SP_INTERIOR, LIGHTHOUSE_ROOM, 1, 8, 10, 49, "LIGHTHOUSE", {
        "",
        "",
        "You took my boat out and killed it. It was meant to sink us. Everything is meant.",
        "The light is out. What comes is meant to come. It is written. Go home, boy.",
        "A boat? I never had a boat. Who are you?" } },
    // The villager by the well, in every village: the first one asked gives the lead
    { SP_VILLAGE, 0, -1, 0, 0, 23, "VILLAGER", {
        "Something went under the sand last spring and the goats went with it. Nobody digs there now. Go and see what it is.",
        "The sand is still again. The goats are not coming back, but thank you.",
        "You dug it up and killed it. It was meant to be there. The goats were meant to go.",
        "What comes is meant to come. It is written. There is nothing for you here.",
        "Goats? We never kept goats. Who are you?" } },
    { SP_TOWN, 1, 0, 80, 74, -1, "FARMER", {
        "I like watching everyone pass through town.",
        "", "It has been awfully quiet today.", "Are you going out again?", "Hello! Are you new here?" }, 1 },
    { SP_TOWN, 2, 0, 87, 74, -1, "GLASSES", {
        "There is always something new to notice around here.",
        "", "Something about this place has changed.", "Look after yourself.", "I do not think we have met." }, 2 },
    // The book shop's owner (the elder), town 0, just behind his
    // counter, pacing on the spot slowly: talked to across it, he offers
    // SHOP / TALK / LEAVE.
    { SP_INTERIOR, 1, 0, 9, 7, -1, "BOOK SHOP", {
        "Welcome to the book shop! What can I do for you?",
        "", "Books. What is written is written. Buy, if you must.", "Still here? Buy something or go.",
        "Have we met? Welcome!" }, 0, &TOWN0_BOOKS, 293, 237, 400 },
    // The unique places' people (include/poi.h). Lines are drafts for the user.
    { SP_POI, POI_CHARCOAL, -1, 7, 6, -1, "HERMIT", {
        "Keep back from the mound. It has burned nine days and it must not breathe.",
        "", "The smoke has been leaning the wrong way. I don't look where it leans.",
        "Still burning. Still here. That is all I will say about it.", "Mind the mound. Do I know you?" }, 3 },
    { SP_POI, POI_DUEL, -1, 6, 5, -1, "SWORDSMAN", {
        "I have an appointment. He is late. He has been late for eleven years.",
        "", "If he is out there in this, he has a good excuse at last.",
        "I will wait. It is what I said I would do.", "Are you him? No. You are too short." }, 4 },
    { SP_POI, POI_SCULPTOR, -1, 11, 7, -1, "SCULPTOR", { "", "", "", "", "" }, 5 },
    { SP_POI, POI_SPRING, -1, 5, 4, -1, "BATHER", {
        "Shut the door, you're letting the cold in. There's no door? Then get in.",
        "", "Everyone is shouting about something. You can't hear it from in here.",
        "I'm not getting out. You can't make me.", "Is it still winter? Good." }, 6 },
};
static const int NPC_COUNT = (int)(sizeof(NPCS) / sizeof(NPCS[0]));

int story_npc_sprite(const StoryNpcPos& p) {
    return p.idx >= 0 && p.idx < NPC_COUNT ? NPCS[p.idx].skin : -1;
}

const Shop* story_npc_shop(const StoryNpcPos& p) {
    return p.idx >= 0 && p.idx < NPC_COUNT ? NPCS[p.idx].shop : nullptr;
}
const char* const STORY_DOG_ASK = "Where's my dog?";
static const char* const WHERE_AM_I = "Where am I?";

// Too busy for "Where's my dog?": asleep, off to bed, or on the way somewhere
// and saying so ("Sorry i'm busy", "please leave me", "Get out of my house").
static bool npc_busy(const StoryNpcPos& p) {
    if (p.idx == RESIDENT_STORY_ID)  return resident_save().phase != RES_WORK;
    if (p.idx == WOODCUTTER_ID) { int ph = woodcutter_save().phase; return ph == WC_SLEEP || ph == WC_TO_BED || ph == WC_COUCH_TO_BED; }
    if (p.idx == FISHER_ID)        return fisher_view().phase == FI_SLEEP;
    if (p.idx == SAILOR_FISHER_ID) return sailor_fisher_view().phase == SF_SLEEP;
    if (p.idx == COURIER_ID)       return courier_save().phase == CR_SLEEP;
    return false;
}

bool story_npc_can_ask(const StoryNpcPos& p) {
    if (intro_active()) return false;                                   // the dog's still here
    if (p.idx >= 0 && p.idx < NPC_COUNT && NPCS[p.idx].place == SP_DEBUG) return false;
    return !npc_busy(p);
}

// ── Finding the way: the sailor's marks, the book shop owner's pointer ───────

bool story_bookshop_pick(const Tilemap* map, int* village, int* tx, int* ty) {
    // The port town and the villages, one of them by the lie of this world
    // (where its settlements fell), so the same one every time he is asked.
    int n = map->num_villages + (map->towns[1].x >= 0 ? 1 : 0);
    if (n <= 0) return false;
    unsigned h = 2166136261u;
    for (int v = 0; v < map->num_villages; v++) h = (h ^ (unsigned)(map->villages[v].x * 3001 + map->villages[v].y)) * 16777619u;
    h = (h ^ (unsigned)(map->towns[1].x * 3001 + map->towns[1].y)) * 16777619u;
    int k = (int)((h >> 8) % (unsigned)n);
    if (map->towns[1].x >= 0 && k == n - 1) {
        *village = -1; *tx = map->towns[1].x + TOWN_W / 2; *ty = map->towns[1].y + TOWN_H / 2;
    } else {
        *village = k; *tx = map->villages[k].x + VILLAGE_W / 2; *ty = map->villages[k].y + VILLAGE_H / 2;
    }
    return true;
}

static const StorySailorStep SAILOR_STEPS[STORY_SAILOR_STEPS] = {
    { "Your dog? Since when do you have a dog? Never seen you with one.",
      { "Maybe I dreamed it.", "He's real. I'm going to find him.", "Forget it." }, 1 },
    { "Find him where? There's no dog on this island. I'd have seen it from the water.",
      { "Then he's across the water.", "Someone here is hiding him.", "I don't know." }, 0 },
    { "Across the water, on a raft. And what will you do when you run out of people you know?",
      { "Fight whatever took him.", "Ask everyone I meet.", "Come home." }, 1 },
};
static bool sailor_marked() { return (s_marks.places & 1u) != 0 && (s_marks.places & 2u) != 0; }
bool story_sailor_open(const StoryNpcPos& p) {
    return p.idx == SAILOR_FISHER_ID && story_npc_can_ask(p) && !sailor_marked();
}
const StorySailorStep* story_sailor_step(int k) { return k >= 0 && k < STORY_SAILOR_STEPS ? &SAILOR_STEPS[k] : nullptr; }
const char* story_sailor_wrong() { return "Hm. Go home, kid."; }
const char* story_sailor_mark(const Tilemap* map) {
    // bit 1: he has done it (the port town's own bit, 0, can come from the
    // book shop's owner too)
    s_marks.places |= 1u | 2u;
    for (int v = 0; v < map->num_villages; v++) mark_village(v);
    return "Stubborn. Fine. Give me that map. Here is the port, where the big boats stop. These are the villages, each by its well. Somebody out there has seen something.";
}

const char* story_npc_dog_answer(const StoryNpcPos& p, const StoryWhere* w) {
    switch (p.idx) {    // the island's people: he never had a dog
    case BOOKSHOP_CLERK_ID: return "A dog? You've been coming in here since you were small. Never once with a dog.";
    case GRANDMOTHER_ID:    return "A dog, dear? You've never had a dog. Are you feeling alright?";
    case SAILOR_FISHER_ID:  return sailor_marked() ? "I marked your map. The rest is your legs."
                                                   : "Your dog? Since when do you have a dog? Never seen you with one.";
    case COURIER_ID:        return "I know every house on this island and who lives in it. No dog at yours. Never was.";
    case GARDENER_ID:       return "A dog would have dug up my plants. I'd remember a dog. You never had one.";
    case FISHER_ID:         return "A dog? You never had a dog. Now hush.";
    case WOODCUTTER_ID:     return "You? A dog? Never. Go bother someone else, kid.";
    case MOTHER_ID:         return "A dog? I've known you since you were born. You've never had a dog.";
    case RESIDENT_STORY_ID: return "a dog? you never had a dog. are you ok?";
    }
    if (p.idx < 0 || p.idx >= NPC_COUNT) return "A dog? You never had a dog.";
    const StoryNpc& n = NPCS[p.idx];
    if (n.shop) {
        // The book shop's owner: and the way to one settlement over the
        // water, whichever this world gave him, from his own door.
        int village, tx, ty;
        if (!w || !w->map || !story_bookshop_pick(w->map, &village, &tx, &ty))
            return "A dog? In all my years I've never seen you with a dog, boy.";
        int fx = w->map->towns[0].x + TOWN_W / 2, fy = w->map->towns[0].y + TOWN_H / 2;
        if (w->door >= 0 && w->door < w->map->num_doors) { fx = w->map->doors[w->door].x; fy = w->map->doors[w->door].y; }
        char where[96];
        static char line[320];
        dir_text(wrap_dx(tx - fx), wrap_dy(ty - fy), "over the water", where, sizeof(where));
        if (village < 0) s_marks.places |= 1u; else mark_village(village);
        snprintf(line, sizeof(line), "A dog? In all my years I've never seen you with a dog, boy. If you mean to go looking out there, there are people %s "
                                     "I sent a crate of books that way once. Never heard back.", where);
        return line;
    }
    if (n.skin == 1)         return "A dog? I watch everyone come through town. Never saw you with a dog.";
    if (n.skin == 2)         return "I notice everything around here. I've never noticed a dog with you.";
    // Past the island: dogs are the monsters out there.
    if (n.lead == 49)        return "Dogs? They come down off the rocks at night. Why would anyone want one?";
    if (n.place == SP_VILLAGE) return "Why would you ever want a dog? They're so dangerous. Keep away from them.";
    return "A dog? Why would you ever want one? They're so dangerous.";
}

// A talk menu: their topic, "Where's my dog?" when they'll hear it, "Where am I?", No.
static bool is_hermit(const StoryNpcPos& p) {
    return p.idx >= 0 && p.idx < NPC_COUNT && NPCS[p.idx].place == SP_POI && NPCS[p.idx].arg == POI_CHARCOAL;
}
static const StoryNpcConversation* with_dog(StoryNpcConversation* c, const StoryNpcPos& p, const char* prompt, const char* topic) {
    int n = 0;
    *c = { prompt, { nullptr, nullptr, nullptr, nullptr } };
    c->choices[n++] = topic;
    if (story_npc_can_ask(p)) c->choices[n++] = STORY_DOG_ASK;
    c->choices[n++] = WHERE_AM_I;
    c->choices[n++] = "No";
    return c;
}
const StoryNpcConversation* story_npc_conversation(const StoryNpcPos& p) {
    static StoryNpcConversation c;
    if(p.idx==SAILOR_FISHER_ID) {
        if(sailor_fisher_view().phase==SF_SLEEP||!sailor_fisher_line())return nullptr;
        return with_dog(&c,p,sailor_fisher_line(),"What's there to do in town?");
    }
    if(p.idx==COURIER_ID){
        if(courier_save().phase==CR_SLEEP)return nullptr;
        return with_dog(&c,p,courier_line(),"Delivering letters?");
    }
    if(p.idx==GARDENER_ID)return with_dog(&c,p,gardener_line(),"Why water them?");
    if(is_hermit(p))return with_dog(&c,p,NPCS[p.idx].lines[story_stage()],"Trade 10 wood");
    if(p.idx==GRANDMOTHER_ID)return with_dog(&c,p,"Good day deer, what do you need?","What's there to do in town?");
    if(p.idx==BOOKSHOP_CLERK_ID)return with_dog(&c,p,"Just restocking shelfs, need anything?","Why do I need books?");
    return nullptr;
}
const char* story_npc_answer(const StoryNpcPos& p,const StoryWhere& w,const char* choice) {
    const StoryNpcConversation* c=story_npc_conversation(p);
    if(!c||!choice)return nullptr;
    if(choice==STORY_DOG_ASK)return story_npc_dog_answer(p,&w);
    if(choice==WHERE_AM_I)return story_where_am_i(p,w);
    if(choice==c->choices[0]) {
        if(is_hermit(p))return poi_hermit_trade(w.player);
        if(p.idx==COURIER_ID)return "Every front door gets a visit. Then it is back to my couch.";
        if(p.idx==GARDENER_ID)return "Someone has to look after this street. A little green makes the walk nicer.";
        if(p.idx==SAILOR_FISHER_ID)return "I usually spend a little time fishing by the river, then head home for a rest. But if you're looking for a little adventure, there's a small cave south of town and a graveyard to the northwest.";
        if(p.idx==GRANDMOTHER_ID)return "I usually pick out a good book from the library and go back home and read. But for a young one like yourself, there's a small cave south of town and a graveyard to the northwest, if you're looking for a little adventure.";
        return "Without these books you wouldn't be able to build anything or go anywhere. What's the point of these books is like asking what's the purpose of life.";
    }
    return nullptr;
}
void story_npc_resume(const StoryNpcPos& p) {
    if(p.idx==GARDENER_ID)gardener_resume();
    if(p.idx==COURIER_ID)courier_resume();
    if(p.idx==BOOKSHOP_CLERK_ID)bookshop_clerk_resume();
    if(p.idx==GRANDMOTHER_ID)grandmother_resume();
}
// Not while fading through a door.
bool story_npc_can_talk(const StoryNpcPos& p) {
    if(p.idx==SAILOR_FISHER_ID)return sailor_fisher_line()!=nullptr;
    if(p.idx==FISHER_ID)return fisher_line()!=nullptr;
    if(p.idx==GRANDMOTHER_ID)return grandmother_save().flash==0;
    if(p.idx==WOODCUTTER_ID)return woodcutter_save().flash==0;
    if(p.idx==COURIER_ID)return courier_save().flash==0;
    if(p.idx==MOTHER_ID)return mother_save().flash==0;
    return true;
}

void story_npc_talk_point(const StoryNpcPos& p, float* x, float* y) {
    *x = p.x + 14.0f;
    *y = p.y + 40.0f + (story_npc_shop(p) ? (float)IMAP_TILE : 0.0f);
    if (p.idx >= 0 && p.idx < NPC_COUNT && NPCS[p.idx].place == SP_POI && NPCS[p.idx].arg == POI_SPRING) *y += 20.0f;   // from the rim, over the water
}

static SDL_Texture* resident_art[7];

void story_people_free() {
    resident_art_free();
    for (SDL_Texture*& texture : resident_art) {
        SDL_DestroyTexture(texture);
        texture = nullptr;
    }
}

bool story_people_init(SDL_Renderer* renderer) {
    story_people_free();
    if (!resident_art_init(renderer)) return false;
    static const char* const paths[] = {
        "assets/npcs/elder.png", "assets/npcs/farmer.png", "assets/npcs/glasses.png",
        "assets/npcs/hermit.png", "assets/npcs/swordsman.png", "assets/npcs/sculptor.png", "assets/npcs/bather.png"
    };
    for (int i = 0; i < 7; i++) {
        resident_art[i] = IMG_LoadTexture(renderer, paths[i]);
        if (!resident_art[i]) {
            fprintf(stderr, "Failed to load %s: %s\n", paths[i], IMG_GetError());
            story_people_free();
            return false;
        }
        SDL_SetTextureScaleMode(resident_art[i], SDL_ScaleModeNearest);
    }
    return true;
}

bool story_npc_draw(const StoryNpcPos& p, SDL_Renderer* renderer, const Camera* cam) {
    if (resident_draw(p, renderer, cam)) return true;
    int skin = story_npc_sprite(p);
    if (skin < 0 || !resident_art[skin]) return false;
    // Column 0 is standing; one who paces steps through the walk on the
    // world clock, so it stops when the world does.
    int facing = story_npc_facing(p), pace = p.idx >= 0 && p.idx < NPC_COUNT ? NPCS[p.idx].pace_ms : 0;
    int col = pace ? npc_walk_col(facing, (int)(world_ms() / (Uint32)pace)) : 0;
    SDL_Rect src = { col * 14, npc_sheet_row(facing) * 20, 14, 20 };
    SDL_Rect dst = { cam_screen_x(cam, p.x), cam_screen_y(cam, p.y),
                     (int)(28 * cam->zoom), (int)(40 * cam->zoom) };
    SDL_RenderCopy(renderer, resident_art[skin], &src, &dst);
    return true;
}

static int npc_facing[NPC_COUNT];   // 0 = FACE_DOWN, until spoken to

void story_npc_face(const StoryNpcPos& p, float dx, float dy) {
    int f = fabsf(dx) > fabsf(dy) ? (dx < 0 ? FACE_LEFT : FACE_RIGHT) : (dy < 0 ? FACE_UP : FACE_DOWN);
    if (p.idx == RESIDENT_STORY_ID) resident_face(f);
    else if (p.idx == BOOKSHOP_CLERK_ID) bookshop_clerk_face(f);
    else if (p.idx == GRANDMOTHER_ID) grandmother_face(f);
    else if (p.idx == WOODCUTTER_ID) woodcutter_face(f);
    else if (p.idx == COURIER_ID) courier_face(f);
    else if (p.idx == GARDENER_ID) gardener_face(f);
    else if (p.idx == MOTHER_ID) mother_face(f);
    else if (p.idx >= 0 && p.idx < NPC_COUNT) npc_facing[p.idx] = f;
}

// Nothing open: shopkeepers face forward again (they turn to the player
// only while being spoken to); the rest keep facing where they turned.
void story_npcs_idle() {
    for (int i = 0; i < NPC_COUNT; i++) if (NPCS[i].shop) npc_facing[i] = FACE_DOWN;
}

int story_npc_facing(const StoryNpcPos& p) {
    if(p.idx==SAILOR_FISHER_ID)return sailor_fisher_view().facing;
    if(p.idx==FISHER_ID)return fisher_view().facing;
    if(p.idx==BOOKSHOP_CLERK_ID)return bookshop_clerk_facing();
    if(p.idx==GRANDMOTHER_ID)return grandmother_facing();
    if(p.idx==WOODCUTTER_ID)return woodcutter_facing();
    if(p.idx==COURIER_ID)return courier_facing();
    if(p.idx==GARDENER_ID)return gardener_facing();
    if(p.idx==MOTHER_ID)return mother_facing();
    return p.idx >= 0 && p.idx < NPC_COUNT ? npc_facing[p.idx] : FACE_DOWN;
}

// Is door d (map->doors) inside town t's footprint.
static bool door_in_town(const Tilemap* map, int d, int t) {
    if (!map || d < 0 || d >= map->num_doors || t < 0 || t > 2 || map->towns[t].x < 0) return false;
    if (t == 1 && d == map->lighthouse_door) return true;   // on the wharf, outside the footprint
    const InteriorDoor& dr = map->doors[d];
    const TownPlacement& tp = map->towns[t];
    return dr.x >= tp.x && dr.x < tp.x + TOWN_W && dr.y >= tp.y && dr.y < tp.y + TOWN_H;
}

const char* story_world_name(){return "Vaalbara";}
const char* story_town_name(int town) {
    static const char* names[]={"Bloom",nullptr,"Xuelin"};
    return town>=0&&town<3?names[town]:nullptr;
}
const char* story_where_am_i(const StoryNpcPos& p,const StoryWhere& w) {
    int town=-1;
    if(w.map)for(int i=0;i<3;i++) {
        if(w.state==STATE_INTERIOR) {
            if(door_in_town(w.map,w.door,i)){town=i;break;}
        } else if(w.state==STATE_OVERWORLD && w.map->towns[i].x>=0) {
            // NPC origins are world pixels outdoors. Normalize wrap at the map edge.
            int tx=((int)floorf((p.x+14)/TILE_SIZE)%MAP_WIDTH+MAP_WIDTH)%MAP_WIDTH;
            int ty=((int)floorf((p.y+40)/TILE_SIZE)%MAP_HEIGHT+MAP_HEIGHT)%MAP_HEIGHT;
            const auto& t=w.map->towns[i];
            if(tx>=t.x&&tx<t.x+TOWN_W&&ty>=t.y&&ty<t.y+TOWN_H){town=i;break;}
        }
    }
    static char line[256];
    const char* name=story_town_name(town);
    if(name)snprintf(line,sizeof(line),town==0 ?
        "You're in the town of %s, right in the heart of our world we call %s." :
        "You're in the town of %s, in our world, %s.",name,story_world_name());
    else snprintf(line,sizeof(line),"You're in our world, %s.",story_world_name());
    return line;
}

void story_village_npc_tile(const Tilemap* map, int village, int* tx, int* ty) {
    // the street's upper row (tilemap.cpp stamp_village: ly = ty + 18), a
    // tile right of the well's two columns (tx + 14, 15)
    *tx = map->villages[village].x + 16;
    *ty = map->villages[village].y + 18;
}

int story_npcs_here(const StoryWhere& w, StoryNpcPos out[], int max) {
    int n = 0;
    if (max > 0 && resident_here(w, &out[n])) ++n;
    if (n < max && sailor_fisher_here(w, &out[n])) ++n;
    if (n < max && fisher_here(w, &out[n])) ++n;
    if (n < max && bookshop_clerk_here(w, &out[n])) ++n;
    if (n < max && grandmother_here(w, &out[n])) ++n;
    if (n < max && woodcutter_here(w, &out[n])) ++n;
    if (n < max && mother_here(w, &out[n])) ++n;
    if (n < max && gardener_here(w, &out[n])) ++n;
    if (n < max && courier_here(w, &out[n])) ++n;
    for (int i = 0; i < NPC_COUNT && n < max; i++) {
        const StoryNpc& p = NPCS[i];
        if (p.place == SP_INTERIOR || p.place == SP_DEBUG) {
            if (p.place == SP_DEBUG && !w.debug) continue;
            if (w.state != STATE_INTERIOR || w.room != p.arg) continue;
            if (p.town >= 0 && !door_in_town(w.map, w.door, p.town)) continue;
            // a player-sized frame (28x40) standing on the tile: feet on its bottom
            if (p.px >= 0) out[n++] = { i, p.px, p.py, -1 };
            else out[n++] = { i, p.tx * (float)IMAP_TILE + 2.0f, (p.ty + 1) * (float)IMAP_TILE - 40.0f, -1 };
        } else if (p.place == SP_TOWN) {
            if (w.state != STATE_OVERWORLD || w.map->towns[p.town].x < 0) continue;
            const TownPlacement& town = w.map->towns[p.town];
            int tx = town.x + p.tx, ty = town.y + p.ty;
            out[n++] = { i, tx * (float)TILE_SIZE + 2.0f, (ty + 1) * (float)TILE_SIZE - 40.0f, -1 };
        } else if (p.place == SP_POI) {
            float x, y;
            if (w.state == STATE_OVERWORLD && poi_person_at(w.map, p.arg, p.tx, p.ty, &x, &y)) out[n++] = { i, x, y, -1 };
        } else if (p.place == SP_VILLAGE) {
            if (w.state != STATE_OVERWORLD) continue;
            for (int v = 0; v < w.map->num_villages && n < max; v++) {
                int tx, ty;
                story_village_npc_tile(w.map, v, &tx, &ty);
                out[n++] = { i, tx * (float)TILE_SIZE + 2.0f, (ty + 1) * (float)TILE_SIZE - 40.0f, v };
            }
        }
    }
    for (int i = 0; i < n; i++) { out[i].x = art_snap(out[i].x); out[i].y = art_snap(out[i].y); }   // on the tiles' art grid
    return n;
}

// ── The hole ─────────────────────────────────────────────────────────────────

bool story_hole_tile(int tx, int ty) { return tx == DNG_FIXED_CAVE_X && ty == DNG_FIXED_CAVE_Y; }

bool story_hole_blocked() {
    StoryStage st = story_stage();
    return st == STORY_TURN || st == STORY_DESCENT;
}

void story_hole_apply(Tilemap* map) {
    if (story_stage() < STORY_TURN) return;
    for (int dy = -STORY_HOLE_R; dy <= STORY_HOLE_R; dy++)
        for (int dx = -STORY_HOLE_R; dx <= STORY_HOLE_R; dx++) {
            if (dx * dx + dy * dy > STORY_HOLE_R * STORY_HOLE_R || (dx == 0 && dy == 0)) continue;
            int x = DNG_FIXED_CAVE_X + dx, y = DNG_FIXED_CAVE_Y + dy;
            if (!in_world(&x, &y)) continue;
            int t = map->tiles[y][x];
            // ground only: the sea, ponds, cliffs and what is built stay
            if (t != TILE_GRASS && t != TILE_MEADOW && t != TILE_SAND && t != TILE_SNOW && t != TILE_PATH) continue;
            map->tiles[y][x]   = TILE_WASTELAND;
            map->overlay[y][x] = 0;
        }
}

// The hole's art, art/structures/hole/hole_design.py: sheet resolution,
// drawn at 2x like the tileset. The ring is 3x3 tiles with the mouth its
// middle cell, so drawn over the mouth it covers the ladder hole; the portal
// is its frames side by side; the page its two, flat and turning.
enum { HOLE_RING = 48, HOLE_PORTAL_W = 128, HOLE_PORTAL_H = 32, HOLE_PORTAL_FRAMES = 4,
       HOLE_PAGE_W = 6, HOLE_PAGE_H = 8, HOLE_PAGES = 40, HOLE_PORTAL_UP = 5 };
static SDL_Texture* hole_tex(SDL_Renderer* ren, int i) {     // loaded once each, as site_art is
    static const char* const PATH[3] = { "art/structures/hole/ring.png", "art/structures/hole/portal.png", "art/structures/hole/page.png" };
    static SDL_Texture* tex[3];
    static bool tried[3];
    if (!tried[i] && ren) { tried[i] = true; tex[i] = IMG_LoadTexture(ren, PATH[i]); }
    return tex[i];
}
// A piece of the art with its top left at a world point, 2x and the zoom.
static void hole_blit(SDL_Renderer* ren, const Camera* cam, SDL_Texture* t, SDL_Rect src, float wx, float wy) {
    float z = cam->zoom;
    SDL_Rect dst = { cam_screen_x(cam, wx), cam_screen_y(cam, wy), (int)(src.w * 2 * z), (int)(src.h * 2 * z) };
    SDL_RenderCopy(ren, t, &src, &dst);
}

void story_hole_draw(SDL_Renderer* ren, const Camera* cam, const Tilemap* map, bool air) {
    (void)map;
    if (story_stage() < STORY_TURN) return;
    float mx = (DNG_FIXED_CAVE_X + 0.5f) * TILE_SIZE, my = (DNG_FIXED_CAVE_Y + 0.5f) * TILE_SIZE;   // the mouth's middle
    if (!air) {
        if (SDL_Texture* t = hole_tex(ren, 0))
            hole_blit(ren, cam, t, { 0, 0, HOLE_RING, HOLE_RING }, mx - HOLE_RING, my - HOLE_RING);
        return;
    }
    if (!story_hole_blocked()) return;
    uint32_t ms = world_ms();
    float px = mx, py = my - HOLE_PORTAL_UP * TILE_SIZE;        // the portal's middle
    if (SDL_Texture* t = hole_tex(ren, 1)) {
        int f = (int)((ms / 120) % HOLE_PORTAL_FRAMES);
        hole_blit(ren, cam, t, { f * HOLE_PORTAL_W, 0, HOLE_PORTAL_W, HOLE_PORTAL_H }, px - HOLE_PORTAL_W, py - HOLE_PORTAL_H);
    }
    if (SDL_Texture* t = hole_tex(ren, 2)) {
        // Each page is a phase of its own drop, from under the portal to the
        // hole, drawn in toward the hole and fluttering on the way; the
        // phases come off the clock, so there is nothing to keep.
        float top = py + HOLE_PORTAL_H - 8.0f, bottom = my - 8.0f;
        for (int i = 0; i < HOLE_PAGES; i++) {
            float speed = 0.8f + 0.45f * ((i * 7) % 5) / 4.0f;              // drops a second
            float ph = fmodf(ms / 1000.0f * speed + i / (float)HOLE_PAGES, 1.0f);
            float x0 = px + ((i * 11) % 21 - 10) * 8.0f;                     // where it leaves the portal
            float x = x0 + (px - x0) * 0.6f * ph + 10.0f * sinf(ph * 9.0f + i);
            float y = top + (bottom - top) * ph;
            int frame = ((int)(ph * 8) + i) & 1;
            hole_blit(ren, cam, t, { frame * HOLE_PAGE_W, 0, HOLE_PAGE_W, HOLE_PAGE_H }, x - HOLE_PAGE_W, y - HOLE_PAGE_H);
        }
    }
}

// ── Notes ────────────────────────────────────────────────────────────────────
// Where a page lies: a room's tile (arg = interior id; town = the town whose
// door the player came in by, -1 any); a world tile off the starter cave's
// mouth (tx, ty the offset; the nearest walkable tile to it); the starter
// cave's floor by its first portal; the sea just east of the starter cave's
// mouth (tx tiles further out). A lead note names a tier-2 boss's direction
// from where it lay.
enum { NP_INTERIOR, NP_OVERWORLD, NP_CAVE, NP_WATER };
struct StoryNote { int place, arg, town, tx, ty; StoryStage min_stage; int min_kills; int lead; bool strike; const char* text; };
static const StoryNote NOTES[] = {
    { NP_CAVE,      0, -1,  2, 0, STORY_ARC1,    0, -1, false, "Scratch that." },
    // the turn: the three they sent, one page each, left where the boy has been
    { NP_INTERIOR,  1, -1,  9, 8, STORY_TURN,    0, 52, false, "We put the one that stares where it will find it." },
    { NP_INTERIOR,  0, -1, 10, 8, STORY_TURN,    0, 44, false, "The hand goes where it walks. It walks everywhere." },
    { NP_OVERWORLD, 0, -1,  3, 0, STORY_TURN,    0, 98, false, "The river snake, then. It goes to the water sooner or later." },
    // the writers to each other, washing up on the sea by the cave as the three fall
    { NP_WATER,     0, -1,  0, 0, STORY_TURN,    0, -1, false, "Where did it come from. It is not in the script. None of us wrote it. Check the earlier drafts." },
    { NP_WATER,     0, -1,  1, 0, STORY_TURN,    1, -1, false, "It killed the first one we sent. Send the others. Send everything at once." },
    { NP_WATER,     0, -1,  2, 0, STORY_TURN,    2, -1, false, "Two down. It does not tire and it does not read. We cannot write it out. It is not in here." },
    { NP_OVERWORLD, 0, -1, -3, 0, STORY_DESCENT, 0, -1, false, "Nothing left to send. One of ours goes down to stand in the door. If it reaches the centre we lose this world." },
    // a page of the script itself, in the hall: the keeper's line, crossed out at the turn, rewritten by the descent
    { NP_INTERIOR,  3,  1, 10, 10, STORY_TURN,   0, -1, true,  "Page 41. The keeper: Something has been tearing up the farms at night. Nobody here will go near it. Go and see what it is." },
    { NP_INTERIOR,  3,  1, 10, 10, STORY_DESCENT, 0, -1, false, "Page 41. The keeper: You killed it. Why would you do that. It was meant to be there. Everything is." },
};
static const int NOTE_COUNT = (int)(sizeof(NOTES) / sizeof(NOTES[0]));
static_assert(NOTE_COUNT <= 32, "StoryFlags::notes has a bit per note");
int story_note_count() { return NOTE_COUNT; }

static bool note_shown(int i) {
    const StoryNote& n = NOTES[i];
    return story_stage() >= n.min_stage && story_tier2_kills() >= n.min_kills && !((s_flags.notes >> i) & 1u);
}

// The nearest walkable tile to (x, y) within r, into x, y; false if none.
static bool nearest_walkable(const Tilemap* map, int* x, int* y, int r) {
    for (int d = 0; d <= r; d++)
        for (int dy = -d; dy <= d; dy++)
            for (int dx = -d; dx <= d; dx++) {
                if (abs(dx) != d && abs(dy) != d) continue;
                int nx = *x + dx, ny = *y + dy;
                if (in_world(&nx, &ny) && tilemap_is_walkable(map, nx, ny)) { *x = nx; *y = ny; return true; }
            }
    return false;
}

bool story_note_world_tile(const Tilemap* map, int idx, int* tx, int* ty) {
    if (idx >= NOTE_COUNT) return story_worm_clue_tile(map, idx - NOTE_COUNT, tx, ty);
    const StoryNote& n = NOTES[idx];
    if (n.place == NP_OVERWORLD) {
        *tx = DNG_FIXED_CAVE_X + n.tx; *ty = DNG_FIXED_CAVE_Y + n.ty;
        return nearest_walkable(map, tx, ty, 4);
    }
    if (n.place == NP_WATER) {
        for (int x = DNG_FIXED_CAVE_X + 1; x < DNG_FIXED_CAVE_X + 80 && x < MAP_WIDTH; x++)
            if (map->tiles[DNG_FIXED_CAVE_Y][x] == TILE_WATER) { *tx = x + n.tx; *ty = DNG_FIXED_CAVE_Y; return *tx < MAP_WIDTH; }
    }
    return false;
}

// The worm's clues, as notes after the real ones (idx NOTE_COUNT + k): each
// out once the one before is found, until found itself; their bits are the
// errand's (StoryFlags::worm), not the notes'.
static const uint8_t CLUE_BIT[STORY_WORM_CLUES] = { STORY_W_CLUE1, STORY_W_CLUE2, STORY_W_CLUE3 };
static bool clue_shown(int k) {
    uint8_t before = k == 0 ? STORY_W_GLANDS : CLUE_BIT[k - 1];
    return (s_flags.worm & before) && !(s_flags.worm & CLUE_BIT[k]) && !story_beaten(23);
}

int story_notes_here(const StoryWhere& w, const DungeonMap* dmap, StoryNotePos out[], int max) {
    int n = 0;
    for (int k = 0; k < STORY_WORM_CLUES && n < max && w.state == STATE_OVERWORLD; k++) {
        int tx, ty;
        if (clue_shown(k) && story_worm_clue_tile(w.map, k, &tx, &ty))
            out[n++] = { NOTE_COUNT + k, (tx + 0.5f) * TILE_SIZE, (ty + 0.5f) * TILE_SIZE, false };
    }
    for (int i = 0; i < NOTE_COUNT && n < max; i++) {
        const StoryNote& p = NOTES[i];
        if (!note_shown(i)) continue;
        if (p.place == NP_INTERIOR) {
            if (w.state != STATE_INTERIOR || w.room != p.arg) continue;
            if (p.town >= 0 && !door_in_town(w.map, w.door, p.town)) continue;
            out[n++] = { i, (p.tx + 0.5f) * IMAP_TILE, (p.ty + 0.5f) * IMAP_TILE, p.strike };
        } else if (p.place == NP_CAVE) {
            if (w.state != STATE_DUNGEON || !dmap || !dmap->starter || dmap->type != DUNGEON_ENT_CAVE || dmap->num_portals < 1) continue;
            int tx = dmap->portals[0].tx + p.tx, ty = dmap->portals[0].ty + p.ty, bx = -1, by = -1;
            for (int d = 0; d <= 4 && bx < 0; d++)   // the nearest floor to the spot
                for (int dy = -d; dy <= d && bx < 0; dy++)
                    for (int dx = -d; dx <= d && bx < 0; dx++) {
                        if (abs(dx) != d && abs(dy) != d) continue;
                        int cx = tx + dx, cy = ty + dy;
                        if (cx >= 0 && cy >= 0 && cx < DMAP_W && cy < DMAP_H && dmap->tiles[cy][cx] == DNG_FLOOR) { bx = cx; by = cy; }
                    }
            if (bx < 0) continue;
            out[n++] = { i, (bx + 0.5f) * DMAP_TILE, (by + 0.5f) * DMAP_TILE, p.strike };
        } else {
            if (w.state != STATE_OVERWORLD) continue;
            int tx, ty;
            if (!story_note_world_tile(w.map, i, &tx, &ty)) continue;
            out[n++] = { i, (tx + 0.5f) * TILE_SIZE, (ty + 0.5f) * TILE_SIZE, p.strike };
        }
    }
    return n;
}

const char* story_note_take(int idx, const StoryWhere& w) {
    static char buf[512];
    if (idx >= NOTE_COUNT) {   // a clue on the herder's trail: it points on to the next, the last home
        int k = idx - NOTE_COUNT, tx = 0, ty = 0, nx = 0, ny = 0;
        s_flags.worm |= CLUE_BIT[k];
        story_worm_clue_tile(w.map, k, &tx, &ty);
        char next[96] = "";
        if (k + 1 < STORY_WORM_CLUES) {
            if (story_worm_clue_tile(w.map, k + 1, &nx, &ny)) dir_text(wrap_dx(nx - tx), wrap_dy(ny - ty), k == 0 ? "into the dunes" : "toward the soft sand", next, sizeof(next));
        } else if (int v = story_worm_village(w.map); v >= 0) {
            story_village_npc_tile(w.map, v, &nx, &ny);
            dir_text(wrap_dx(nx - tx), wrap_dy(ny - ty), "to the village", next, sizeof(next));
        }
        static const char* const CLUE_TEXT[STORY_WORM_CLUES] = {
            "Goat tracks, a whole herd, and a man's boot prints among them. They run on %s",
            "A goat bell's strap, torn through, half buried. Past it the boot prints go on alone, %s",
            "The herder's staff, stood upright in the sand. Scratched into it: HE RANG FOR THEM. SOMETHING RANG BACK. Take it back %s" };
        snprintf(buf, sizeof(buf), CLUE_TEXT[k], next);
        return buf;
    }
    const StoryNote& p = NOTES[idx];
    s_flags.notes |= 1u << idx;
    if (p.lead < 0) { snprintf(buf, sizeof(buf), "%s", p.text); return buf; }
    // from where it lay: its own tile, or the door the room was entered by
    int tx = MAP_WIDTH / 2, ty = MAP_HEIGHT / 2;
    if (p.place == NP_INTERIOR) { if (w.door >= 0 && w.door < w.map->num_doors) { tx = w.map->doors[w.door].x; ty = w.map->doors[w.door].y; } }
    else story_note_world_tile(w.map, idx, &tx, &ty);
    char lead[96];
    story_lead(w.map, tx, ty, p.lead, lead, sizeof(lead));
    mark_lead(p.lead);
    snprintf(buf, sizeof(buf), "%s %s", p.text, lead);
    return buf;
}

const char* story_npc_line(const StoryNpcPos& pos, const StoryWhere& w) {
    if(pos.idx==COURIER_ID)return courier_line();
    if(pos.idx==SAILOR_FISHER_ID)return sailor_fisher_line();
    if(pos.idx==FISHER_ID)return fisher_line();
    if (pos.idx == RESIDENT_STORY_ID) return resident_line();
    if (pos.idx == WOODCUTTER_ID) return woodcutter_line();
    if (pos.idx == MOTHER_ID) return mother_line();
    if (const auto* conversation=story_npc_conversation(pos))return conversation->prompt;
    static char buf[512];
    const StoryNpc& p = NPCS[pos.idx];
    StoryStage st = story_stage();
    if (p.place == SP_VILLAGE && s_flags.first_village_plus1 == 0) s_flags.first_village_plus1 = (uint8_t)(pos.village + 1);
    if (p.place == SP_DEBUG) return nullptr;   // the dialogue list instead
    if (p.place == SP_POI && p.arg == POI_SCULPTOR) return poi_sculptor_line();
    if (st == STORY_ARC1 && p.lead == 49) { keeper_line(w, buf, sizeof(buf)); return buf; }
    // The worm: the sand village nearest it sets the errand; every other
    // village sends the boy there.
    // The walking hill (30): the village nearest it tells of it, and that
    // is its whole lead. Every other village sends the boy to whichever of
    // the two is nearer and still has something to tell.
    if (pos.village >= 0) mark_village(pos.village);   // he has been here: it is on his map
    if (st == STORY_ARC1 && p.lead == 23 && pos.village >= 0) {
        int wv = story_worm_village(w.map), dv = story_dajna_village(w.map);
        int fx, fy;
        story_village_npc_tile(w.map, pos.village, &fx, &fy);
        if (dv >= 0 && pos.village == dv) {
            if (story_beaten(30)) { snprintf(buf, sizeof(buf), "The thunder has stopped. The hill is only a hill now. Thank you."); return buf; }
            char lead[96];
            story_lead(w.map, fx, fy, 30, lead, sizeof(lead));
            mark_lead(30);
            snprintf(buf, sizeof(buf), "There is a hill in the dunes with a stone house on its back. It was not there last year, and it is not where it was last week. "
                                       "When it walks, it thunders. Go and see what it is. %s", lead);
            return buf;
        }
        if (wv >= 0 && pos.village == wv) {
            if (story_beaten(23)) snprintf(buf, sizeof(buf), "The sand is still again. The herder's bell can rest with him. Thank you.");
            else worm_line(w, wv, buf, sizeof(buf));
            return buf;
        }
        // A rumour: the nearer of the two villages with a beast still standing.
        int to = -1; long to_d2 = 0;
        for (int v : { wv, dv }) {
            if (v < 0 || story_beaten(v == wv ? 23 : 30)) continue;
            int tx, ty;
            story_village_npc_tile(w.map, v, &tx, &ty);
            long dx = wrap_dx(tx - fx), dy = wrap_dy(ty - fy), d2 = dx * dx + dy * dy;
            if (to < 0 || d2 < to_d2) { to = v; to_d2 = d2; }
        }
        if (to >= 0) {
            int tx, ty;
            story_village_npc_tile(w.map, to, &tx, &ty);
            char where[96];
            dir_text(wrap_dx(tx - fx), wrap_dy(ty - fy), "by their well", where, sizeof(where));
            mark_village(to);
            snprintf(buf, sizeof(buf), to == wv ? "Something under the sand has been taking goats. Not ours: the sand village's. Ask there, %s"
                                                : "The traders say a hill got up and walked, out in the dunes. Not near us. Ask the village that can see it, %s", where);
            return buf;
        }
        if (wv >= 0 || dv >= 0) { snprintf(buf, sizeof(buf), "%s", p.lines[1]); return buf; }
    }
    if (st == STORY_ARC1) {
        if (p.lead >= 0 && !story_beaten(p.lead)) {
            // measured from the door the player came in by, or the villager's
            // own village; from the map's middle otherwise
            int tx = MAP_WIDTH / 2, ty = MAP_HEIGHT / 2;
            if (pos.village >= 0) story_village_npc_tile(w.map, pos.village, &tx, &ty);
            else if (w.door >= 0 && w.door < w.map->num_doors) { tx = w.map->doors[w.door].x; ty = w.map->doors[w.door].y; }
            char lead[96];
            story_lead(w.map, tx, ty, p.lead, lead, sizeof(lead));
            mark_lead(p.lead);
            snprintf(buf, sizeof(buf), "%s %s", p.lines[0], lead);
        } else
            snprintf(buf, sizeof(buf), "%s", p.lines[p.lead >= 0 ? 1 : 0]);
    } else
        snprintf(buf, sizeof(buf), "%s", p.lines[st == STORY_TURN ? 2 : st == STORY_AMNESIA ? 4 : 3]);
    // After the turn the script speaks through them: each recites where one
    // of the writers' ambushes waits -- a tier-2 boss still standing, the
    // speakers sharing them out -- as a thing that is meant to be, from where
    // they stand. Hostile, and still a lead.
    if (st == STORY_TURN) {
        static const char* const EPITHET[STORY_TIER2] = { "the one that stares", "the hand", "the river snake" };   // 52 44 98
        int standing[STORY_TIER2], ns = 0;
        for (int i = 0; i < STORY_TIER2; i++)
            if (story_site_active(w.map, STORY_TIER1 + i)) standing[ns++] = i;
        if (ns > 0) {
            int k = standing[(pos.idx + (pos.village >= 0 ? pos.village : 0)) % ns];
            int tx = MAP_WIDTH / 2, ty = MAP_HEIGHT / 2;
            if (pos.village >= 0) story_village_npc_tile(w.map, pos.village, &tx, &ty);
            else if (w.door >= 0 && w.door < w.map->num_doors) { tx = w.map->doors[w.door].x; ty = w.map->doors[w.door].y; }
            char where[96];
            story_lead(w.map, tx, ty, STORY_BOSSES[STORY_TIER1 + k], where, sizeof(where));
            mark_lead(STORY_BOSSES[STORY_TIER1 + k]);
            size_t len = strlen(buf);
            snprintf(buf + len, sizeof(buf) - len, " It is written that %s waits for you. %s", EPITHET[k], where);
        }
    }
    return buf;
}

// ── The marks on the map ─────────────────────────────────────────────────────

int story_marks(const Tilemap* map, const Player* player, MapMark out[], int max) {
    int n = 0;
    auto add = [&](int tx, int ty, int kind, const char* name) {
        if (n < max && tx >= 0) out[n++] = { tx, ty, (uint8_t)kind, name };
    };
    if ((s_marks.places & 1u) && map->towns[1].x >= 0)
        add(map->towns[1].x + TOWN_W / 2, map->towns[1].y + TOWN_H / 2, MARK_TOWN, "PORT TOWN");
    for (int v = 0; v < map->num_villages && v < 15; v++)
        if (s_marks.places & (1u << (2 + v)))
            add(map->villages[v].x + VILLAGE_W / 2, map->villages[v].y + VILLAGE_H / 2, MARK_VILLAGE, "VILLAGE");
    // The errands' own places, while each step is the one to do.
    if (story_stage() == STORY_ARC1) {
        if ((s_flags.quest & STORY_Q_SAIL_TOLD) && player && player->sail <= 0)
            if (int t = story_quest_tree(map); t >= 0)
                add(map->dungeon_entrances[t].x, map->dungeon_entrances[t].y, MARK_LEAD, "THE BAT'S TREE");
        uint8_t q = s_flags.worm;
        if (!story_beaten(23)) {
            int tx, ty;
            if ((q & STORY_W_ASKED) && !(q & STORY_W_GLANDS)) {
                if (int d = story_worm_den(map); d >= 0)
                    add(map->dungeon_entrances[d].x, map->dungeon_entrances[d].y, MARK_LEAD, "THE ASPS' NEST");
            } else if ((q & STORY_W_GLANDS) && !(q & STORY_W_CLUE3)) {
                int k = !(q & STORY_W_CLUE1) ? 0 : !(q & STORY_W_CLUE2) ? 1 : 2;
                if (story_worm_clue_tile(map, k, &tx, &ty)) add(tx, ty, MARK_LEAD, "THE HERDER'S TRAIL");
            } else if (q & STORY_W_BELL) {
                add(map->boss_sites[1].x, map->boss_sites[1].y, MARK_LEAD, "THE SOFT SAND");
            }
        }
    }
    // The beasts he has been told of, each until it falls.
    static const char* const LEAD_NAME[STORY_BOSS_COUNT] = {
        "THE FARMS", nullptr, "THE SEA", "THE WALKING HILL", "THE ONE THAT STARES", "THE HAND", "THE RIVER SNAKE", nullptr, nullptr };
    for (int i = 0; i < STORY_BOSS_COUNT; i++)
        if (LEAD_NAME[i] && (s_marks.leads & (1u << i)) && story_site_active(map, i))
            add(map->boss_sites[i].x, map->boss_sites[i].y, MARK_LEAD, LEAD_NAME[i]);
    return n;
}

// ── Debug: the dialogue list ─────────────────────────────────────────────────

// Every line the people and the notes can say, each as the situation that
// brings it on: a person (a = NPCS row) at a stage (b: 0 the lead, 1 the lead
// beaten, 2 the turn, 3 the descent, 4 amnesia), the keeper's errand at step
// b (in place of his stage 0), the worm's errand at step b (the villager's
// stage 0: the sand village's steps, then another village's rumour), or note a.
// DLG_WAY: finding the way (b: 0 the walking hill's lead, 1 it beaten, 2 its
// rumour from another village, 3-5 the sailor's questions, 6 a wrong answer,
// 7 he marks the map, 8 asked again after, 9 the book shop's owner).
enum { DLG_PERSON, DLG_ERRAND, DLG_WORM, DLG_NOTE, DLG_WAY };
static const char* const DLG_WAY_NAME[10] = { "HILL LEAD", "HILL BEATEN", "HILL RUMOUR", "SAILOR ASKS 1", "SAILOR ASKS 2", "SAILOR ASKS 3",
                                              "SAILOR WRONG", "SAILOR MARKS", "SAILOR AFTER", "BOOK SHOP DOG" };
struct DlgCase { int kind, a, b; };
static const char* const DLG_STAGE[5]   = { "ARC1", "ARC1 DONE", "TURN", "DESCENT", "AMNESIA" };
static const char* const DLG_STEP[4]    = { "BRING WOOD", "WOOD ENOUGH", "THE SAIL", "BOAT READY" };
static const char* const DLG_WSTEP[7]   = { "ASKS GLANDS", "GLANDS SHORT", "GLANDS ENOUGH", "THE TRAIL", "THE STAFF", "RING IT", "RUMOUR" };
enum { DLG_MAX = 96 };
static int dlg_cases(DlgCase out[DLG_MAX]) {
    int n = 0;
    auto add = [&](int k, int a, int b) { if (n < DLG_MAX) out[n++] = { k, a, b }; };
    for (int i = 0; i < NPC_COUNT; i++) {
        if (NPCS[i].place == SP_DEBUG) { add(DLG_PERSON, i, 0); continue; }
        for (int v = 0; v < 5; v++) {
            if (v == 0 && NPCS[i].lead == 49) { for (int s = 0; s < 4; s++) add(DLG_ERRAND, i, s); continue; }
            if (v == 0 && NPCS[i].lead == 23) { for (int s = 0; s < 7; s++) add(DLG_WORM, i, s); continue; }
            add(DLG_PERSON, i, v);
        }
    }
    for (int i = 0; i < NOTE_COUNT + STORY_WORM_CLUES; i++) add(DLG_NOTE, i, 0);
    for (int b = 0; b < 10; b++) add(DLG_WAY, 0, b);
    return n;
}
static DlgCase s_dlg[DLG_MAX];
static const int s_dlg_n = dlg_cases(s_dlg);

int story_dialogue_count() { return s_dlg_n; }

const char* story_dialogue(int i, const StoryWhere& w, const char** label, bool* strike) {
    static char lbl[48];
    const DlgCase& c = s_dlg[i];
    *label  = lbl;
    *strike = false;
    // the real lines, with the flags and the player forced to the case and
    // put back after: taking the keeper's wood, a villager marking the first
    // village and a note's taken bit all undo
    StoryFlags keep_flags  = s_flags;
    StoryMarks keep_marks  = s_marks;
    Player     keep_player = *w.player;
    const char* text;
    if (c.kind == DLG_WAY) {
        snprintf(lbl, sizeof(lbl), "%s", DLG_WAY_NAME[c.b]);
        story_set_stage(STORY_ARC1);
        s_flags.worm = 0;
        int villager = 0;
        while (villager < NPC_COUNT && NPCS[villager].place != SP_VILLAGE) villager++;
        int wv = story_worm_village(w.map), dv = story_dajna_village(w.map);
        if (c.b <= 2) {
            int v = dv;
            if (c.b == 1) story_mark_beaten(30);
            if (c.b == 2) {   // a third village, the worm fallen: the hill is what is left to tell of
                story_mark_beaten(23);
                for (v = 0; v < w.map->num_villages && (v == wv || v == dv); v++) {}
                if (v >= w.map->num_villages) v = -1;
            }
            StoryNpcPos pos = { villager, 0.0f, 0.0f, v };
            text = v >= 0 && dv >= 0 ? story_npc_line(pos, w) : "(this world has no village for it)";
        } else if (c.b <= 5) text = SAILOR_STEPS[c.b - 3].prompt;
        else if (c.b == 6)   text = story_sailor_wrong();
        else if (c.b == 7)   text = story_sailor_mark(w.map);
        else if (c.b == 8) { story_sailor_mark(w.map); text = story_npc_dog_answer({ SAILOR_FISHER_ID, 0.0f, 0.0f, -1 }, &w); }
        else {
            int keeper = 0;
            while (keeper < NPC_COUNT && !NPCS[keeper].shop) keeper++;
            text = story_npc_dog_answer({ keeper, 0.0f, 0.0f, -1 }, &w);
        }
    } else if (c.kind == DLG_NOTE) {
        if (c.a < NOTE_COUNT) { snprintf(lbl, sizeof(lbl), "NOTE %d", c.a); *strike = NOTES[c.a].strike; }
        else snprintf(lbl, sizeof(lbl), "WORM CLUE %d", c.a - NOTE_COUNT + 1);
        text = story_note_take(c.a, w);
    } else {
        const StoryNpc& p = NPCS[c.a];
        int village = p.place == SP_VILLAGE && w.map->num_villages > 0 ? 0 : -1;
        if (c.kind == DLG_WORM) {
            snprintf(lbl, sizeof(lbl), "%s %s", p.name, DLG_WSTEP[c.b]);
            story_set_stage(STORY_ARC1);
            static const uint8_t TRAIL = STORY_W_ASKED | STORY_W_GLANDS, CLUES = TRAIL | STORY_W_CLUE1 | STORY_W_CLUE2 | STORY_W_CLUE3;
            static const uint8_t STEP_BITS[6] = { 0, STORY_W_ASKED, STORY_W_ASKED, TRAIL | STORY_W_CLUE1, CLUES, CLUES | STORY_W_BELL };
            s_flags.worm = c.b < 6 ? STEP_BITS[c.b] : 0;
            item_slot(w.player, ITEM_POISON_GLAND) = c.b == 1 ? 1 : c.b == 2 ? STORY_WORM_GLANDS : 0;
            int wv = story_worm_village(w.map);
            village = c.b < 6 ? wv : (wv == 0 && w.map->num_villages > 1 ? 1 : 0);
        } else if (c.kind == DLG_ERRAND) {
            snprintf(lbl, sizeof(lbl), "%s %s", p.name, DLG_STEP[c.b]);
            story_set_stage(STORY_ARC1);
            s_flags.quest = c.b < 2 ? 0 : STORY_Q_BOAT_WOOD | STORY_Q_SAIL_TOLD;
            item_slot(w.player, ITEM_WOOD) = c.b == 1 ? KEEPER_WOOD : 0;
            w.player->sail = c.b == 3;
        } else {
            snprintf(lbl, sizeof(lbl), "%s %s", p.name, p.place == SP_DEBUG ? "PAGING" : DLG_STAGE[c.b]);
            story_set_stage(c.b <= 1 ? STORY_ARC1 : c.b == 2 ? STORY_TURN : c.b == 3 ? STORY_DESCENT : STORY_AMNESIA);
            if (c.b == 1) story_mark_beaten(p.lead);
        }
        StoryNpcPos pos = { c.a, 0.0f, 0.0f, village };
        text = p.place == SP_DEBUG ? p.lines[0] : story_npc_line(pos, w);
    }
    s_flags     = keep_flags;
    s_marks     = keep_marks;
    *w.player   = keep_player;
    return text;
}
