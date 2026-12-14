// What the unique places do (include/poi.h). Where their pieces stand is worldgen's
// (src/poi_layout.inc); here is what is in reach, what Z does there, and what watches back.
#include "poi.h"
#include "tilemap.h"
#include "camera.h"
#include "core.h"
#include "audio.h"
#include "story.h"
#include "towns.h"
#include "sheet_sprites.inc"
#include <math.h>
#include <stdio.h>

// What is in reach at a place: the point stood near, in tiles from its ground's top left,
// and how near (world pixels). `unless`: gone once that bit is set.
enum { WHAT_TOUCH, WHAT_SIT, WHAT_RACK, WHAT_WRONG, WHAT_EAT, WHAT_BURNT, WHAT_HAT, WHAT_ROOK, WHAT_PIECE, WHAT_SOAK, WHAT_DIG, WHAT_READ };
struct Spot { int poi, what; float x, y; int r; uint16_t unless; const char* prompt; };
static const Spot SPOTS[] = {
    { POI_SAME_TREE,    WHAT_TOUCH,  8.5f, 3.9f, 40, POI_DONE, "TOUCH" },
    { POI_MUSHROOMS,    WHAT_SIT,    5.0f, 4.0f, 44, 0,        "SIT" },
    { POI_DUEL,         WHAT_RACK,   5.0f, 3.0f, 36, 0,        "LOOK" },
    { POI_DUEL,         WHAT_RACK,   9.0f, 3.0f, 36, 0,        "LOOK" },
    { POI_SCARECROWS,   WHAT_WRONG,  8.5f, 9.8f, 36, 0,        "LOOK" },
    { POI_TABLE,        WHAT_EAT,    4.0f, 4.6f, 60, 0,        "EAT" },
    { POI_TABLE,        WHAT_EAT,    7.5f, 4.6f, 60, 0,        "EAT" },
    { POI_TABLE,        WHAT_EAT,   11.0f, 4.6f, 60, 0,        "EAT" },
    { POI_TABLE,        WHAT_EAT,   14.5f, 4.6f, 60, 0,        "EAT" },
    { POI_TABLE,        WHAT_EAT,   18.0f, 4.6f, 60, 0,        "EAT" },
    { POI_WAGONS,       WHAT_BURNT,  3.5f, 5.0f, 44, 0,        "LOOK" },
    { POI_WAGONS,       WHAT_BURNT, 14.5f, 9.0f, 44, 0,        "LOOK" },
    { POI_CACTUS,       WHAT_HAT,    3.0f, 4.9f, 44, POI_DONE, "TAKE THE HAT" },
    { POI_CHESS,        WHAT_ROOK,   8.5f, 9.8f, 36, POI_DONE, "PUSH" },
    { POI_CHESS,        WHAT_PIECE,  2.5f, 4.8f, 36, POI_DONE, "LOOK" },
    { POI_CHESS,        WHAT_PIECE,  4.5f, 7.8f, 36, POI_DONE, "LOOK" },
    { POI_CHESS,        WHAT_PIECE,  5.5f, 5.8f, 36, POI_DONE, "LOOK" },
    { POI_SPRING,       WHAT_SOAK,   3.6f, 4.2f, 52, 0,        "SOAK" },      // its west and east sides and its back: the bather has the front
    { POI_SPRING,       WHAT_SOAK,   7.4f, 4.2f, 52, 0,        "SOAK" },
    { POI_SPRING,       WHAT_SOAK,   5.5f, 2.2f, 52, 0,        "SOAK" },
    { POI_FOOTPRINTS,   WHAT_DIG,   23.0f, 3.6f, 48, POI_DONE, "DIG" },
    { POI_CONGREGATION, WHAT_READ,   8.0f, 3.9f, 40, 0,        "READ" },
};

// From the feet to a point (tiles) of a place's ground, world pixels, the short way round.
static float reach(const PoiPlacement& p, float tx, float ty, float fx, float fy) {
    float dx = wrap_dpx(fx - (p.x + tx) * TILE_SIZE), dy = wrap_dpy(fy - (p.y + ty) * TILE_SIZE);
    return sqrtf(dx * dx + dy * dy);
}

bool poi_spot_at(const Tilemap* map, float fx, float fy, PoiSpot* out) {
    float best = 1e9f;
    for (const Spot& s : SPOTS) {
        const PoiPlacement& p = map->pois[s.poi];
        if (!p.laid || (poi_states()[s.poi] & s.unless)) continue;
        float d = reach(p, s.x, s.y, fx, fy);
        if (d >= s.r || d >= best) continue;
        best = d;
        if (out) *out = { s.poi, s.what, s.prompt };
    }
    return best < 1e9f;
}

static void set_state(Tilemap* map, int id, uint16_t st) {
    if (poi_states()[id] == st) return;
    poi_states()[id] = st;
    poi_refresh(map, id);
}

void poi_update(Tilemap* map, float fx, float fy) {
    uint16_t* st = poi_states();
    // The eye narrows as it is come to, and shuts at the edge of the pool.
    if (map->pois[POI_EYE].laid) {
        float d = reach(map->pois[POI_EYE], 4.0f, 3.5f, fx, fy) / TILE_SIZE;
        uint16_t lid = d < 4.0f ? POI_SHUT : d < 6.5f ? POI_HALF : 0;
        set_state(map, POI_EYE, (uint16_t)((st[POI_EYE] & ~(POI_SHUT | POI_HALF)) | lid));
    }
    // The congregation turns on whoever stands at the pulpit, and turns back when they have gone.
    if (map->pois[POI_CONGREGATION].laid) {
        const PoiPlacement& p = map->pois[POI_CONGREGATION];
        bool at = reach(p, 8.0f, 4.0f, fx, fy) < 1.6f * TILE_SIZE, gone = reach(p, 8.0f, 8.0f, fx, fy) > 17.0f * TILE_SIZE;
        uint16_t s = st[POI_CONGREGATION];
        set_state(map, POI_CONGREGATION, (uint16_t)(at ? s | POI_TURNED : gone ? s & ~POI_TURNED : s));
    }
    // A statue for each of the story's bosses beaten.
    if (map->pois[POI_SCULPTOR].laid) {
        uint16_t s = 0;
        for (int i = 0; i < 8; i++) if (story_beaten(STORY_BOSSES[i])) s |= (uint16_t)(1 << i);
        set_state(map, POI_SCULPTOR, s);
    }
}

// What a place gives, said under its line: "GOLD x6".
static char s_text[256];
static const char* give(Player* p, const char* text, Item a, int na, Item b = ITEM_COUNT, int nb = 0) {
    item_slot(p, a) += na;
    int n = snprintf(s_text, sizeof(s_text), "%s\n%s x%d", text, item_name(a), na);
    if (b != ITEM_COUNT) {
        item_slot(p, b) += nb;
        snprintf(s_text + n, sizeof(s_text) - n, "\n%s x%d", item_name(b), nb);
    }
    audio_play(SFX_PICKUP);
    return s_text;
}

void poi_use(const PoiSpot& spot, Tilemap* map, Player* player, PoiUi ui) {
    const int id = spot.poi;
    const bool done = (poi_states()[id] & POI_DONE) != 0;
    auto finish = [&]() { set_state(map, id, (uint16_t)(poi_states()[id] | POI_DONE)); };
    switch (spot.what) {
    case WHAT_TOUCH:
        finish();
        ui.say(give(player, "This one is warm. Something drops out of its leaves. When you look up, they are all the same.", ITEM_WOOD, 8, ITEM_ESSENCE, 3));
        break;
    case WHAT_SIT:
        if (done) { ui.say("You sit. They were waiting for you to."); break; }
        finish();
        ui.say(give(player, "You sit. Every mushroom leans in to listen. You have nothing to say, and they seem pleased with it.", ITEM_FLOWER, 6, ITEM_ESSENCE, 3));
        break;
    case WHAT_RACK:  ui.say("Three swords. All of them have been used."); break;
    case WHAT_WRONG: ui.say("This one has eyes. The others all face it."); break;
    case WHAT_EAT:
        if (done) { ui.say("The plates are clean. Nobody has come to clear them."); break; }
        finish();
        player->stats.hp = player->stats.max_hp;
        audio_play(SFX_DONE);
        ui.say("Thirty places are set and nobody is here. The food is still hot. You eat.\nYour health is full.");
        break;
    case WHAT_BURNT: ui.say("It burned from the inside. The others are pulled up around it, facing out."); break;
    case WHAT_HAT:
        finish();
        ui.say(give(player, "You lift the hat and gold falls out of it. You look up to say sorry. It is only a cactus.", ITEM_GOLD, 6));
        break;
    case WHAT_PIECE: ui.say("It will not move. It is white's turn, and one move ends it."); break;
    case WHAT_ROOK:
        ui.ask("The rook slides if you put your shoulder to it. Which way?", { "Up", "Left", "Leave it" }, [map, ui](int pick) {
            if (pick == 0) {
                set_state(map, POI_CHESS, (uint16_t)(poi_states()[POI_CHESS] | POI_DONE));
                audio_play(SFX_DONE);
                ui.say("Checkmate. The black king goes down into the sand, and something comes up beside where he stood.");
            } else if (pick == 1) {
                ui.say("The black king steps out of reach. You blink, and every piece is back where it was.");
            }
        });
        break;
    case WHAT_SOAK:
        player->stats.hp = player->stats.max_hp;
        audio_play(SFX_DONE);
        ui.say("The heat goes all the way in.\nYour health is full.");
        break;
    case WHAT_DIG:
        finish();
        audio_play(SFX_NODE_BREAK);
        ui.say("The prints stop here. There is a chest under the snow, and nobody with it.");
        break;
    case WHAT_READ: ui.say("Every page is blank. You look up, and they have all turned to hear it."); break;
    }
}

bool poi_person_at(const Tilemap* map, int poi, int tx, int ty, float* x, float* y) {
    const PoiPlacement& p = map->pois[poi];
    if (!p.laid) return false;
    *x = (p.x + tx) * (float)TILE_SIZE + 2.0f;
    *y = (p.y + ty + 1) * (float)TILE_SIZE - 40.0f;
    return true;
}

const char* poi_hermit_trade(Player* player) {
    const int WOOD = 10;
    if (item_count(player, ITEM_WOOD) < WOOD) return "Ten wood. That is the price. The trees are right there.";
    if (item_count(player, ITEM_CAMPFIRE) >= item_limit(ITEM_CAMPFIRE)) return "You can't carry another fire. Go and light one.";
    item_slot(player, ITEM_WOOD) -= WOOD;
    return give(player, "Good wood. Here. This will light in any weather.", ITEM_CAMPFIRE, 1);
}

const char* poi_sculptor_line() {
    int n = 0;
    for (int i = 0; i < 8; i++) n += story_beaten(STORY_BOSSES[i]);
    if (n == 0) return "Eight stands and nothing to put on them. I only carve what is finished. Come back when something is.";
    if (n == 8) return "That is all of them. I never saw one alive. Did I get the eyes right?";
    snprintf(s_text, sizeof(s_text), "I dream about a thing the night it dies, and then I carve it. That makes %d. I have stands for eight.", n);
    return s_text;
}

void poi_draw_over(SDL_Renderer* renderer, const Camera* cam, const Tilemap* map) {
    const PoiPlacement& p = map->pois[POI_SPRING];
    SDL_Texture* sheet = tilemap_get_town_tex();
    if (!p.laid || !sheet) return;
    static const float AT[3][2] = { { 4.0f, 2.9f }, { 5.1f, 2.6f }, { 6.1f, 3.1f } };
    for (int i = 0; i < 3; i++) {
        int f = (int)((world_ms() / 260 + i * 2) % STEAM_COUNT);
        SDL_Rect src = { (STEAM_SHEET_COL + f) * 16, STEAM_SHEET_ROW * 16, 16, 16 };
        float x = (p.x + AT[i][0]) * TILE_SIZE, y = (p.y + AT[i][1]) * TILE_SIZE;
        SDL_Rect dst = { cam_screen_x(cam, x), cam_screen_y(cam, y), (int)(TILE_SIZE * cam->zoom), (int)(TILE_SIZE * cam->zoom) };
        SDL_RenderCopy(renderer, sheet, &src, &dst);
    }
}
