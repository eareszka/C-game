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
enum { WHAT_TOUCH, WHAT_SIT, WHAT_RACK, WHAT_WRONG, WHAT_EAT, WHAT_BURNT, WHAT_HAT, WHAT_ROOK, WHAT_PIECE, WHAT_SOAK, WHAT_DIG, WHAT_READ,
       WHAT_PLAY, WHAT_REACH, WHAT_POCKET, WHAT_STANDS, WHAT_BASKET, WHAT_BIRDHOUSE, WHAT_GLASS, WHAT_FLIP, WHAT_RAIN,
       WHAT_DOOR, WHAT_FISH, WHAT_GLOBE, WHAT_STAIRS, WHAT_ARMCHAIR, WHAT_HEEL,
       WHAT_BOTTLE };   // the last: WHAT_BOTTLE + k is bottle k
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
    { POI_CHESS,        WHAT_ROOK,   8.9f, 7.2f, 36, POI_DONE, "PUSH" },      // where they stand on the oblique board
    { POI_CHESS,        WHAT_PIECE,  5.4f, 4.7f, 36, POI_DONE, "LOOK" },
    { POI_CHESS,        WHAT_PIECE,  5.9f, 6.2f, 36, POI_DONE, "LOOK" },
    { POI_CHESS,        WHAT_PIECE,  7.9f, 5.2f, 36, POI_DONE, "LOOK" },
    { POI_SPRING,       WHAT_SOAK,   3.6f, 4.2f, 52, 0,        "SOAK" },      // its west and east sides and its back: the bather has the front
    { POI_SPRING,       WHAT_SOAK,   7.4f, 4.2f, 52, 0,        "SOAK" },
    { POI_SPRING,       WHAT_SOAK,   5.5f, 2.2f, 52, 0,        "SOAK" },
    { POI_FOOTPRINTS,   WHAT_DIG,   23.0f, 3.6f, 48, POI_DONE, "DIG" },
    { POI_CONGREGATION, WHAT_READ,   8.0f, 3.9f, 40, 0,        "READ" },
    { POI_PIANO,        WHAT_PLAY,   4.0f, 4.7f, 40, 0,        "PLAY" },
    { POI_BATHTUB,      WHAT_REACH,  4.5f, 4.6f, 44, POI_DONE, "REACH IN" },
    { POI_LAUNDRY,      WHAT_POCKET, 4.6f, 4.6f, 40, POI_DONE, "LOOK" },
    { POI_BANDSTAND,    WHAT_STANDS, 4.5f, 7.0f, 40, 0,        "LOOK" },
    { POI_BALLOON,      WHAT_BASKET, 3.6f, 4.6f, 40, POI_DONE, "LOOK" },
    { POI_BIRDHOUSES,   WHAT_BIRDHOUSE, 3.0f, 5.6f, 36, POI_DONE, "LOOK" },
    { POI_GLASS,        WHAT_GLASS,  5.0f, 5.0f, 30, 0,        "LOOK" },
    { POI_HOURGLASS,    WHAT_FLIP,   3.0f, 4.7f, 36, POI_TURNED | POI_DONE, "FLIP" },
    { POI_RAIN,         WHAT_RAIN,   3.5f, 5.3f, 36, 0,        "LOOK" },
    { POI_DOOR,         WHAT_DOOR,   3.0f, 3.7f, 32, 0,        "OPEN" },
    { POI_FISHING,      WHAT_FISH,   4.6f, 4.4f, 40, POI_DONE, "FISH" },
    { POI_GLOBE,        WHAT_GLOBE,  5.0f, 6.6f, 48, 0,        "LOOK" },
    { POI_STAIRCASE,    WHAT_STAIRS, 4.0f, 6.6f, 44, 0,        "LOOK" },
    { POI_BOTTLES,      WHAT_BOTTLE + 0,  2.5f, 2.6f, 22, POI_BOTTLE_READ << 0, "READ" },   // the cells poi_layout.inc lays them at
    { POI_BOTTLES,      WHAT_BOTTLE + 1,  5.5f, 3.6f, 22, POI_BOTTLE_READ << 1, "READ" },
    { POI_BOTTLES,      WHAT_BOTTLE + 2,  7.5f, 2.6f, 22, POI_BOTTLE_READ << 2, "READ" },
    { POI_BOTTLES,      WHAT_BOTTLE + 3, 10.5f, 3.6f, 22, POI_BOTTLE_READ << 3, "READ" },
    { POI_BOTTLES,      WHAT_BOTTLE + 4,  8.5f, 3.6f, 22, POI_BOTTLE_READ << 4, "READ" },
    { POI_BOTTLES,      WHAT_BOTTLE + 5,  3.5f, 3.6f, 22, POI_BOTTLE_READ << 5, "READ" },
    { POI_CHAIR,        WHAT_ARMCHAIR, 3.5f, 3.6f, 24, 0,      "SIT" },
    { POI_BOOT,         WHAT_HEEL,   3.9f, 5.8f, 30, 0,        "ENTER" },   // the hole worn in its heel (giant_boot art x 8-20 from tile 3)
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

// The hourglass's sand: when it was flipped (world_ms), 0 before.
static Uint32 s_flipped;
static const Uint32 HOURGLASS_MS = 30000;
// The sound the places ask for, and the sunset over the frame while sat in the chair (0..1).
static const char* s_song;
static float s_sunset, s_sunset_want;

// Inside a place's ground, the feet: (fx, fy) world pixels, margin tiles round it.
static bool inside(const Tilemap* map, int id, float fx, float fy, float margin) {
    const PoiPlacement& p = map->pois[id];
    int w, h;
    poi_size(id, &w, &h);
    float dx = wrap_dpx(fx - (p.x + w * 0.5f) * TILE_SIZE), dy = wrap_dpy(fy - (p.y + h * 0.5f) * TILE_SIZE);
    return p.laid && fabsf(dx) < (w * 0.5f + margin) * TILE_SIZE && fabsf(dy) < (h * 0.5f + margin) * TILE_SIZE;
}

const char* poi_song() { return s_song; }

void poi_update(Tilemap* map, float fx, float fy) {
    uint16_t* st = poi_states();
    for (int i = 0; i < POI_COUNT; i++)                 // seen: come within a few tiles of it
        if (!(st[i] & POI_SEEN) && inside(map, i, fx, fy, 4.0f)) st[i] |= POI_SEEN;
    // The Blank is silent; the bandstand plays to whoever comes up its steps.
    s_song = inside(map, POI_BLANK, fx, fy, -1.0f) ? "" : inside(map, POI_BANDSTAND, fx, fy, 1.5f) ? "dawn" : nullptr;
    // The hourglass, flipped, runs out, and what was under it comes up.
    if ((st[POI_HOURGLASS] & POI_TURNED) && !(st[POI_HOURGLASS] & POI_DONE)) {
        if (!s_flipped) s_flipped = world_ms() ? world_ms() : 1;      // flipped before a load: from now
        if (world_ms() - s_flipped >= HOURGLASS_MS) {
            set_state(map, POI_HOURGLASS, (uint16_t)(st[POI_HOURGLASS] | POI_DONE));
            audio_play(SFX_DONE);
        }
    }
    // The chair's sunset fades out as soon as they stand up and walk off.
    if (!inside(map, POI_CHAIR, fx, fy, -2.4f)) s_sunset_want = 0.0f;
    s_sunset += (s_sunset_want - s_sunset) * 0.02f;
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
    case WHAT_PLAY: {
        // five notes, never the same tune twice, each a little out of tune
        static const float SCALE[8] = { 1.0f, 1.122f, 1.26f, 1.335f, 1.498f, 1.682f, 1.888f, 2.0f };
        for (int k = 0; k < 5; k++)
            audio_play_after(SFX_TEXT_BLIP, k * 0.28f, 1.0f, SCALE[(world_ms() / 7 + k * 3 + k * k) % 8] * 0.5f);
        ui.say(done ? "You play it again. Somewhere off in the trees, someone plays it back."
                    : "Every key is out of tune but one. You play it again, and somewhere off in the trees, someone hums along.");
        finish();
        break;
    }
    case WHAT_REACH:
        finish();
        audio_play(SFX_PICKUP);
        ui.say("You reach down through the rainwater. The frogs watch. At the bottom there is a key, cold as the snow.\nYou have the DOOR KEY.");
        break;
    case WHAT_POCKET:
        finish();
        ui.say(give(player, "The washing is still damp, as if it had just been hung. There is something in the coat's pocket.", ITEM_GOLD, 5));
        break;
    case WHAT_STANDS: ui.say("The music on the stands is for a band of four. The fourth part is missing."); break;
    case WHAT_BASKET:
        finish();
        ui.say(give(player, "The pilot's things are still in the basket, packed for a long way. Nobody came to fetch them.", ITEM_FEATHER, 4, ITEM_GOLD, 4));
        break;
    case WHAT_BIRDHOUSE:
        finish();
        ui.say(give(player, "Every house has a bird but one. In that one, something shiny.", ITEM_GOLD, 7));
        break;
    case WHAT_GLASS: ui.say("Your reflection is a moment late. It catches up when you stand still."); break;
    case WHAT_FLIP:
        s_flipped = world_ms() ? world_ms() : 1;
        set_state(map, id, (uint16_t)(poi_states()[id] | POI_TURNED));
        audio_play(SFX_CONFIRM);
        ui.say("You put your back to it and it turns over. The sand starts to run.");
        break;
    case WHAT_RAIN:
        if (done) { ui.say("It has rained here for a long time. Nowhere else."); break; }
        finish();
        ui.say(give(player, "It has rained here for a long time. Nowhere else. The flowers do not mind you taking some.", ITEM_FLOWER, 6));
        break;
    case WHAT_DOOR: {
        if (!(poi_states()[POI_BATHTUB] & POI_DONE)) { audio_play(SFX_DENY); ui.say("It is locked. There is no house to be locked out of."); break; }
        // through it, to a place not yet seen; when all are, any other
        int to = -1, n = 0;
        for (int i = 0; i < POI_COUNT; i++)
            if (i != POI_DOOR && i != POI_CHAIR && map->pois[i].laid && !(poi_states()[i] & POI_SEEN) && (n++ == 0 || (int)(world_ms() % n) == 0)) to = i;
        for (int i = 0; to < 0 && i < POI_COUNT; i++)
            if (i != POI_DOOR && i != POI_CHAIR && map->pois[i].laid && (int)(world_ms() / 13 % POI_COUNT) <= i) to = i;
        int tx, ty;
        if (to < 0 || !poi_arrival(map, to, &tx, &ty)) { ui.say("The key turns. Behind the door is more snow."); break; }
        finish();
        audio_play(SFX_DOOR_OPEN);
        if (ui.go) ui.go(tx, ty);
        break;
    }
    case WHAT_FISH:
        finish();
        ui.say(give(player, "You sit a long while. Something takes the line, and what comes up is not a fish.", ITEM_GILLS, 2, ITEM_GOLD, 3));
        break;
    case WHAT_GLOBE: ui.say("Inside it is snowing on a village that is on no map. One window is lit."); break;
    case WHAT_STAIRS: ui.say("The steps go up and stop. The top one is worn smooth, as if someone stood there a long time."); break;
    case WHAT_ARMCHAIR:
        s_sunset_want = 1.0f;
        ui.say("You sit down. The sun goes down slowly, the way it only does when somebody is watching.");
        break;
    case WHAT_HEEL:
        audio_play(SFX_CONFIRM);
        if (ui.enter) ui.enter(POI_BOOT_ROOM);
        break;
    default:
        if (spot.what >= WHAT_BOTTLE && spot.what < WHAT_BOTTLE + POI_BOTTLE_COUNT) {
            // Each bottle's note marks a place they have neither seen nor had marked, picked at
            // random; the bottle is empty after.
            const int k = spot.what - WHAT_BOTTLE;
            static const char* NOTES[POI_BOTTLE_COUNT] = {
                "A note, rolled tight. It says: if you find this, go to the %s. I never did.",
                "A note in a child's hand: there is something at the %s. Nobody believes me.",
                "A note, the ink run with seawater: ...the %s... wait for me there...",
                "A note: I left it at the %s. If you are reading this, it is yours now.",
                "A note, very neat: the %s is real. I have drawn the way.",
                "A note, written in a hurry: do not go to the %s alone. I went alone.",
            };
            int pick = -1, n = 0;
            for (int i = 0; i < POI_COUNT; i++) {
                if (i == POI_BOTTLES || !map->pois[i].laid || (poi_states()[i] & (POI_SEEN | POI_MARKED))) continue;
                Uint32 h = (SDL_GetTicks() ^ ((Uint32)k * 0x9E3779B9u) ^ ((Uint32)n * 0x85EBCA6Bu)) * 0xC2B2AE35u;
                h ^= h >> 15;
                if (h % (Uint32)++n == 0) pick = i;      // one of them at random, each as likely
            }
            uint16_t st = (uint16_t)(poi_states()[id] | (POI_BOTTLE_READ << k));
            bool all = true;
            for (int b = 0; b < POI_BOTTLE_COUNT; b++) all = all && (st & (POI_BOTTLE_READ << b));
            set_state(map, id, all ? (uint16_t)(st | POI_DONE) : st);
            if (pick < 0) { audio_play(SFX_PICKUP); ui.say("A note, rolled tight. It says: you have been everywhere I meant to go."); break; }
            poi_states()[pick] |= POI_MARKED;
            audio_play(SFX_DONE);
            int len = snprintf(s_text, sizeof(s_text), NOTES[k], poi_name(pick));
            snprintf(s_text + len, sizeof(s_text) - len, " There is a map on the back.\nIt is marked on your map.");
            ui.say(s_text);
        }
        break;
    }
}

bool poi_arrival(const Tilemap* map, int id, int* tx, int* ty) {
    const PoiPlacement& p = map->pois[id];
    if (!p.laid) return false;
    int w, h, best = 1 << 30;
    poi_size(id, &w, &h);
    for (int dy = -12; dy <= 12; dy++)
        for (int dx = -12; dx <= 12; dx++) {
            int x = wrap_x(p.x + w / 2 + dx), y = wrap_y(p.y + h + dy);
            if (dx * dx + dy * dy >= best || !tilemap_is_walkable(map, x, y)) continue;
            best = dx * dx + dy * dy; *tx = x; *ty = y;
        }
    return best < (1 << 30);
}

void poi_draw_reflection(SDL_Renderer* renderer, const Camera* cam, const Tilemap* map,
                         SDL_Texture* sprite, float x, float y, int frame, int w, int h) {
    // where they were half a second ago, a frame a step
    static const int N = 32;
    static struct { float x, y; int f; Uint32 t; } hist[N];
    static int at = 0;
    hist[at] = { x, y, frame, SDL_GetTicks() };
    at = (at + 1) % N;
    const PoiPlacement& p = map->pois[POI_GLASS];
    if (!p.laid || !sprite) return;
    int k = (at - 1 + N) % N;
    for (int n = 0; n < N - 1; n++) {
        int j = (at - 1 - n + 2 * N) % N;
        if (SDL_GetTicks() - hist[j].t > 450) break;
        k = j;
    }
    // the glass: its piece's ground, tiles 2..8 across and 2..6 down
    float gx0 = (p.x + 2) * (float)TILE_SIZE, gy0 = (p.y + 3) * (float)TILE_SIZE, gx1 = (p.x + 8) * (float)TILE_SIZE, gy1 = (p.y + 7) * (float)TILE_SIZE;
    float rx = gx0 + wrap_dpx(hist[k].x - gx0), feet = gy0 + wrap_dpy(hist[k].y + h - gy0);
    if (rx + w < gx0 || rx > gx1 || feet < gy0 || feet > gy1 + 4) return;
    SDL_Rect clip = { cam_screen_x(cam, gx0), cam_screen_y(cam, gy0), (int)((gx1 - gx0) * cam->zoom), (int)((gy1 - gy0) * cam->zoom) };
    SDL_Rect src = { hist[k].f * 14, 0, 14, 20 };
    SDL_Rect dst = { cam_screen_x(cam, rx), cam_screen_y(cam, feet), (int)(w * cam->zoom), (int)(h * cam->zoom) };
    SDL_RenderSetClipRect(renderer, &clip);
    SDL_SetTextureAlphaMod(sprite, 130);
    SDL_SetTextureColorMod(sprite, 150, 230, 170);
    SDL_RenderCopyEx(renderer, sprite, &src, &dst, 0.0, nullptr, SDL_FLIP_VERTICAL);
    SDL_SetTextureAlphaMod(sprite, 255);
    SDL_SetTextureColorMod(sprite, 255, 255, 255);
    SDL_RenderSetClipRect(renderer, nullptr);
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
    if (s_sunset > 0.01f) {                     // the chair's sunset: orange, going to violet
        float t = s_sunset;
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(renderer, (Uint8)(236 - 60 * t), (Uint8)(132 - 70 * t), (Uint8)(118 + 30 * t), (Uint8)(110 * t));
        SDL_Rect all = { 0, 0, cam->screen_w, cam->screen_h };
        SDL_RenderFillRect(renderer, &all);
        SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
    }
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
