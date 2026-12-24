#include <algorithm>  // stable_sort: the overworld's sprites by their feet
#include <stdio.h>
#include <stdlib.h>   // strtoul, for the seed argument
#include <string.h>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include <SDL2/SDL_image.h>
#include <unistd.h>   // chdir: run from game.exe's own folder

#include "fc_palette.h"
#include "game_state.h"
#include "battle.h"
#include "dungeon.h"
#include "dungeon_kinds.h"
#include "platform.h"
#include "core.h"
#include "feedback.h"
#include "input.h"
#include "overworld.h"
#include "interior.h"
#include "collision.h"
#include "camera.h"
#include "tilemap.h"
#include "resource_node.h"
#include "floattext.h"
#include "crafting.h"
#include "game_menu.h"
#include "save.h"
#include "story.h"
#include "intro.h"
#include "ready.h"
#include "playtest.h"   // F4: the difficulty trials
#include "version.h"
#include "persist.h"     // nothing beaten or broken comes back
#include "wilds.h"       // the overworld's packs, off the roads
#include "chase_path.h"  // a walking chaser's way to the player
#include "tumbleweed.h"  // the desert's, blowing by
#include "resident.h"
#include "bookshop.h"
#include "towns.h"      // TOWN1_HALL_DOOR_*: the debug warp to the hall
#include "audio.h"
#include "music.h"
#include "settings.h"   // settings.txt: volumes, fullscreen


// How many whole pixels of frame there are to a logical pixel: as many as the
// window has room for. One is the floor, so a window smaller than the logical
// screen still gets a frame, just a downscaled one.
static int frame_scale_for(SDL_Renderer* renderer, int lw, int lh) {
    int ow = lw, oh = lh;
    SDL_GetRendererOutputSize(renderer, &ow, &oh);
    int s = ow / lw;
    if (oh / lh < s) s = oh / lh;
    return s < 1 ? 1 : s;
}

// Snap 0..1 to `levels` hard steps (rounding down; 1 stays 1), the way the
// NES fades and moves: a few distinct states, nothing in between.
static float nes_steps(float a, int levels) {
    if (a <= 0.0f) return 0.0f;
    if (a >= 1.0f) return 1.0f;
    return (float)(int)(a * levels) / levels;
}

#include "landmarks.inc"    // LANDMARK_KINDS: the ground each kind of landmark stands on

static const int CHEST_ICON_MAX = 4;

// What a landmark's cache holds, paid when it is struck open: 2 to 4 of the
// ore the caves about it hold -- so the farther out, the better -- 1 to 3 of
// a common drop by its ground, an essence or two, and in one cache in ten an
// oilbloom. Nothing here is found nowhere else. `roll` is the landmark's own:
// the same cache holds the same things whenever it is opened. Writes what
// it paid, for the chest's speech.
static void landmark_pay(Player* p, const LandmarkPlacement& l, unsigned roll,
                         Item* icons, int* counts, int* ni) {
    static const Item COMMON[] = { ITEM_VINE, ITEM_FEATHER, ITEM_BONE, ITEM_HIDE, ITEM_BONE, ITEM_VINE };   // by LandmarkGround
    auto next = [&]() { roll = roll * 1664525u + 1013904223u; return roll >> 16; };
    const Item ore = ore_item(material_for_difficulty(l.difficulty / 255.0f));
    const Item common = COMMON[LANDMARK_KINDS[l.kind].ground];
    const int ores = 2 + (int)(next() % 3), commons = 1 + (int)(next() % 3), essence = 1 + (int)(next() % 2);
    const bool bloom = next() % 10 == 0;
    item_slot(p, ore) += ores;
    item_slot(p, common) += commons;
    item_slot(p, ITEM_ESSENCE) += essence;
    if (bloom) item_slot(p, ITEM_OILBLOOM) += 1;
    *ni = 0;
    icons[(*ni)++] = ore;
    icons[(*ni)++] = common;
    icons[(*ni)++] = ITEM_ESSENCE;
    if (bloom) icons[(*ni)++] = ITEM_OILBLOOM;
    counts[0] = ores;
    counts[1] = commons;
    counts[2] = essence;
    if (bloom) counts[3] = 1;
}

// The door of map->doors the player last walked into, for the way back out.
static int entered_door = -1;
// A door gone through by a unique place's prompt (the Giant's Boot's heel): its doors index
// till the fade goes black, else -1.
static int poi_door = -1;
// --room N (run.bat --room N): start inside room N (set up after the debug start,
// which it replaces: see there). -1 once done.
static int start_room = -1;
static int start_at_x = -1, start_at_y = -1;   // --at X Y: a debug run starts on the overworld at that tile

static const char* overworld_song(const Tilemap* map, const Overworld& ow) {
    if (const char* s = poi_song()) return s;   // the Blank's silence, the bandstand's tune
    const int x = wrap_x((int)floorf((ow.x + (HB_X1 + HB_X2) * 0.5f) / TILE_SIZE));
    const int y = wrap_y((int)floorf((ow.y + (HB_Y1 + HB_Y2) * 0.5f) / TILE_SIZE));
    switch (tilemap_ground_at(map, x, y)) {
        case TILE_SNOW: return "snow";
        case TILE_SAND: return "desert";
        default: return "overworld";
    }
}

// Named encounters take priority over the tier's song.
static const char* battle_song(int enemy_id, bool intro_fight) {
    if (enemy_id == 44) return intro_fight ? "hand_intro" : "hand";
    EnemyTier t = enemy_tier(enemy_id);
    if (t == T_STARTER || t == T_LOW) return "battle1";
    if (t == T_MEDIUM) return "battle2";
    if (t == T_UPPER) return "battle3";
    if (t == T_HARD || t == T_SEVERE) return "battle4";
    if (t == T_BOSS1) return "boss1";
    return t == T_ELITE ? "battle5" : "";
}

// The hall and lighthouse borrow homes' rooms, so identify them by their doors.
// The hall has the only door in the coastal town.
static const char* interior_song(const Tilemap* map, int room) {
    if (room == BOOKSHOP_ROOM) return "shop";
    if (entered_door < 0) return "house";   // spawn house
    if (entered_door == map->lighthouse_door) return "";
    const InteriorDoor& d = map->doors[entered_door];
    const TownPlacement& t = map->towns[1];
    if (d.x >= t.x && d.x < t.x + TOWN_W && d.y >= t.y && d.y < t.y + TOWN_H) return "";
    return "house";
}

// Each enemy's own way of chasing on the map: its speed as a share of the
// chase pace (CHASER_SPEED, the player's run), t seconds into the chase
// (tools/minis.py chase_speed() draws each one). Walking away from one fails,
// running only holds a steady one off and a burst closes on you; the bike
// gets away (the user, 2026-10-28: too easy to avoid).
static float chase_speed(int enemy_id, float t) {
    switch (enemy_id) {
        case 2:  return fmodf(t, 0.55f) < 0.3f ? 1.5f : 0.0f;    // Treesqueak darts: a scurry, a freeze
        case 65: return fmodf(t, 0.55f) < 0.3f ? 1.5f : 0.0f;    // the Mice That Eat Iron scurry off with their beam, then freeze
        case 7:  return fmodf(t, 0.9f) < 0.5f ? 1.3f : 0.4f;      // Alber swoops: a glide, then wingbeats
        case 10: return fmodf(t, 0.9f) < 0.5f ? 1.3f : 0.4f;      // the Grand'Goule swoops: a glide, then wingbeats
        case 8:  return fmodf(t, 0.6f) < 0.3f ? 1.7f : 0.2f;      // Snawfus bounds: a leap, a landing
        case 9:  return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Questing Beast dashes straight at you, then a breath
        case 11: return fmodf(t, 0.85f) < 0.5f ? 0.0f : 2.3f;     // the Paoxiao lies in wait, then pounces
        case 12: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Ebigane dashes in low, then a breath
        case 13: return 0.8f;                                     // the Beast of the Charred Forests plods, a furnace on legs
        case 14: return fmodf(t, 0.55f) < 0.25f ? 2.4f : 0.0f;    // the Lodsilungur flops, then lies there
        case 40: return fmodf(t, 0.55f) < 0.25f ? 2.4f : 0.0f;    // the Slide-Rock Bolter, stranded, flops at you, then lies there
        case 15: return 1.0f + 0.5f * sinf(t * 6.2831853f / 0.9f);  // the Ofuguggi meanders, its pace rising and falling
        case 16: return fmodf(t, 0.8f) < 0.35f ? 2.0f : 0.6f;     // the Kamaitachi gusts at you, then whirls
        case 17: return 0.9f;                                     // the Qiqirn flees (chase_bend), a little slower than you run
        case 19: return 0.8f;                                     // the Skeljaskrimsli plods, slow and steady
        case 20: return 0.8f;                                     // the Sermilik lumbers at you, an iced bear, slow and heavy
        case 35: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Lomie, hunted, runs: straight at you, then a breath
        case 36: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Cu Sith, the silent hunter: a lope straight at you, then a breath
        case 90: return 0.8f;                                     // the Chipekwe plods at you, slow and heavy
        case 38: return 0.8f;                                     // the Igtuk lumbers at you on its long stilted legs
        case 92: return fmodf(t, 0.85f) < 0.5f ? 0.0f : 2.3f;     // the Siehnam stands and watches, then lunges
        case 37: return fmodf(t, 0.85f) < 0.5f ? 0.0f : 2.3f;     // the Celestial Stag begs the miners, then, refused, lunges
        case 41: return 0.8f;                                     // the Sasnalkahi lumbers at you, slow and heavy
        case 42: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Nykur gallops at you, as it runs riders into the water, then a breath
        case 43: return 0.8f;                                     // the Sazae-oni creeps at you, a sea snail, slow and steady
        case 84: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Kigutilik strides at you on its long stilts, then a breath
        case 46: return fmodf(t, 1.0f) < 0.4f ? 2.0f : 0.2f;      // the Lusca jets: a lunge of its arms, then a glide
        case 85: return fmodf(t, 1.0f) < 0.4f ? 2.0f : 0.2f;      // the Nanabolele lunges at you under the water, its lights and horns breaking the surface, then glides
        case 93: return fmodf(t, 1.0f) < 0.4f ? 2.0f : 0.2f;      // the Chipique surges at you under the water, canoe and all, then glides
        case 94: return fmodf(t, 1.0f) < 0.4f ? 2.0f : 0.2f;      // the Trochus rolls up out of the water at you, then sinks to a glide
        case 95: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Wendigo dashes straight at you, then a breath: it never stops hunting
        case 96: return fmodf(t, 1.0f) < 0.4f ? 2.0f : 0.2f;      // the Bregdi surges at you through the water, jaws open, then glides
        case 86: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Leucrocotta gallops at you on its stag's legs, then a breath
        case 87: return fmodf(t, 1.1f) < 0.8f ? 1.3f : 1.8f;      // the Corocotta circles round you, calling in a man's voice, then darts in
        case 88: return fmodf(t, 0.85f) < 0.5f ? 0.0f : 2.3f;     // the Amixsak lurks under the water, then lunges up to seize
        case 47: return fmodf(t, 0.55f) < 0.25f ? 2.4f : 0.0f;    // the Moha-Moha flops along out of the sea, then lies there
        case 53: return fmodf(t, 0.6f) < 0.4f ? 1.6f : -0.3f;     // the Come-at-a-body rushes at you, halts short and draws back (the lore)
        case 48: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Bjarndyrakongur lumbers, then rushes straight at you
        case 54: return fmodf(t, 0.6f) < 0.3f ? 1.7f : 0.2f;      // the Billdad bounds on its kangaroo legs: a leap, a landing
        case 55: return fmodf(t, 0.6f) < 0.35f ? 1.5f : 0.2f;     // the Wapaloosie inches: reaching out, then humped up gathering
        case 89: return fmodf(t, 0.6f) < 0.35f ? 1.5f : 0.2f;     // the Cuero creeps as a flat hide must: reaching out, then gathering
        case 56: return 1.15f;                                    // the Moskitto buzzes in, weaving (chase_bend)
        case 57: return fmodf(t, 0.9f) < 0.5f ? 1.3f : 0.4f;      // the Dingbat swoops: a glide, then wingbeats
        case 58: return fmodf(t, 0.85f) < 0.5f ? 0.0f : 2.3f;     // the Agropelter lies in wait, then pounces
        case 31: return 1.7f - 1.5f * fmodf(t, 1.0f);             // the Man-Eating Boulder heaves off fast, rolling out
        case 29: return 1.0f + 0.5f * sinf(t * 6.2831853f / 0.9f);  // the Karnabo creeps, its pace rising and falling
        case 62: return 1.0f + 0.5f * sinf(t * 6.2831853f / 0.9f);  // the Hugag wanders on its stilts, its pace rising and falling
        case 63: return fmodf(t, 1.1f) < 0.8f ? 1.3f : 1.8f;      // the Hidebehind circles round you, then darts in
        case 64: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Dungavenhooter dashes at you, its club swinging, then a breath
        case 66: return 1.7f - 1.5f * fmodf(t, 1.0f);             // the Ayotochtli kicks off in its ball, rolls out, kicks off again
        case 26: return fmodf(t, 0.9f) < 0.5f ? 1.3f : 0.4f;      // the Akhekh swoops on its blue wings: a glide, then wingbeats
        case 45: return fmodf(t, 0.9f) < 0.5f ? 1.3f : 0.4f;      // Kusa Kap swoops: a glide, then wingbeats
        case 83: return fmodf(t, 0.9f) < 0.5f ? 1.3f : 0.4f;      // the Beast of Barrisdale swoops on its fan wings: a glide, then wingbeats
        case 67: return fmodf(t, 0.9f) < 0.5f ? 1.3f : 0.4f;      // the Lagopus swoops off its perch: a glide, then wingbeats
        case 68: return fmodf(t, 0.9f) < 0.5f ? 1.3f : 0.4f;      // the Shuyu swoops on its red wings: a glide, then wingbeats
        case 69: return fmodf(t, 0.9f) < 0.5f ? 1.3f : 0.4f;      // Bes Chem swoops down out of the branches: a glide, then wingbeats
        case 70: return 0.7f;                                     // the Trollgadda, so great it can barely move, swims slow
        case 71: return 0.8f;                                     // the Namungumi crawls heavily out of its lake
        case 73: return fmodf(t, 0.85f) < 0.6f ? 0.5f : 2.0f;     // the Liderc drifts like a marsh light, then streaks like a shooting star
        case 74: return fmodf(t, 0.85f) < 0.5f ? 0.0f : 2.3f;     // Bes Rap crouches at the roots, then pounces
        case 75: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Makalala sprints at you on its long legs, then a breath
        case 77: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Hoga charges like the bull it half is, then a breath
        case 78: return fmodf(t, 0.6f) < 0.3f ? 1.7f : 0.2f;      // Zankallala's jerboa bounds: a leap, a landing
        case 79: return 0.8f;                                     // the Ugjuknarpak lumbers at you upright, slow and heavy
        case 80: return 0.8f;                                     // Bes Kotak floats at you, a heavy box drifting slow
        case 81: return 1.2f;                                     // the Ieltxu flits at you, darting (chase_bend)
        case 82: return 1.0f;                                     // the Nadubi skitters at you on its four legs, never stopping (chase_bend)
        case 76: return fmodf(t, 1.0f) < 0.4f ? 2.0f : 0.2f;      // the Loch Oich monster surges through its loch in humps, then glides
        case 22: return 1.0f + 0.5f * sinf(t * 6.2831853f / 0.9f);  // the Cactus Cat, drunk on the cacti's sap, meanders
        case 24: return fmodf(t, 0.9f) < 0.55f ? 0.0f : 2.5f;     // the Zoureg coils, still, then is thrown straight at you
        case 25: return 1.0f;                                     // the Myrmecoleon scuttles like an ant, never stopping (chase_bend)
        case 28: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Opimachus, small but bold, dashes straight at you, then trots
        case 33: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Tse'nagahi rolls after you, fast, then grinding slow, never stopping
        case 39: return fmodf(t, 1.0f) < 0.5f ? 1.5f : 0.5f;      // the Ajaju stalks on its stilts, a long stride, then a slow one
        default: return 1.0f;                                     // straight at the player
    }
}
// How long it can chase before it must stop and rest, sweating, as an animal
// does after a run, and how long it rests: seconds, by how it chases (chase_speed).
static void chase_stamina(int enemy_id, float* run, float* rest) {
    switch (enemy_id) {
        case 13: case 19: case 20: case 38: case 41: case 43: case 70: case 71: case 79: case 80: case 90:
            *run = 7.0f; *rest = 1.5f; return;                    // plodders: slow, and slow to tire
        case 11: case 24: case 37: case 58: case 74: case 88: case 92:
            *run = 3.0f; *rest = 2.5f; return;                    // pouncers: all in on a few lunges
        case 2: case 14: case 40: case 47: case 65:
            *run = 3.0f; *rest = 2.0f; return;                    // scurriers and floppers
        case 7: case 10: case 26: case 45: case 57: case 67: case 68: case 69: case 83:
            *run = 5.0f; *rest = 1.5f; return;                    // swoopers ride the air
        case 25: case 33: case 82: case 95:
            *run = 8.0f; *rest = 1.0f; return;                    // the ones that never stop, nearly
        default:
            *run = 4.0f; *rest = 2.0f; return;
    }
}
// Which of its mini's two frames its chase shows, or -1 to step between them
// every 150 ms (tools/minis.py chase_frame()).
static int chase_frame(int enemy_id, float t) {
    switch (enemy_id) {
        case 8:  return fmodf(t, 0.6f) < 0.3f ? 0 : 1;            // Snawfus: stretched out in the leap, gathered landing
        case 78: return fmodf(t, 0.6f) < 0.3f ? 0 : 1;            // Zankallala's jerboa: stretched out in the leap, crouched landing
        case 54: return fmodf(t, 0.6f) < 0.3f ? 0 : 1;            // the Billdad: up off its hind legs in the leap, crouched landing
        case 55: return fmodf(t, 0.6f) < 0.35f ? 1 : 0;           // the Wapaloosie: stretched out reaching, arched gathering
        case 89: return fmodf(t, 0.6f) < 0.35f ? 1 : 0;           // the Cuero: stretched out reaching, gathered up
        case 58: return fmodf(t, 0.85f) < 0.5f ? 0 : 1;           // the Agropelter: crouched in the wait, in the air in the pounce
        case 74: return fmodf(t, 0.85f) < 0.5f ? 0 : 1;           // Bes Rap: crouched in the wait, sprung in the pounce
        case 11: return fmodf(t, 0.85f) < 0.5f ? 0 : 1;           // the Paoxiao: standing in the wait, in the air in the pounce
        case 88: return fmodf(t, 0.85f) < 0.5f ? 0 : 1;           // the Amixsak: lurking in the wait, flippers flung up in the lunge
        case 92: return fmodf(t, 0.85f) < 0.5f ? 0 : 1;           // the Siehnam: standing in the wait, stepped out in the lunge
        case 37: return fmodf(t, 0.85f) < 0.5f ? 0 : 1;           // the Celestial Stag: standing in the wait, stepped out in the lunge
        case 94: return fmodf(t, 1.0f) < 0.4f ? 1 : 0;            // the Trochus: risen out of the water in the lunge, low in the glide
        case 14: return fmodf(t, 0.55f) < 0.25f ? 1 : 0;          // the Lodsilungur: in the air in the flop, lying between
        case 40: return fmodf(t, 0.55f) < 0.25f ? 1 : 0;          // the Slide-Rock Bolter: heaved up jaws agape in the flop, slumped between
        case 24: return fmodf(t, 0.9f) < 0.55f ? 0 : 1;           // the Zoureg: coiled while it waits, uncoiled in the thrust
        case 47: {                                                // the Moha-Moha (three frames): heaved up, flopping down, lying flat
            float u = fmodf(t, 0.55f);
            return u < 0.1f ? 1 : u < 0.25f ? 2 : 0;
        }
        default: return -1;
    }
}
// How far its heading turns off the line to the player, radians (tools/minis.py chase_bend()).
static float chase_bend(int enemy_id, float t) {
    switch (enemy_id) {
        case 3:  return 0.9f * sinf(t * 6.2831853f / 0.7f);       // Qique zigzags, a weave every 0.7 s
        case 5:  return 0.6f * sinf(t * 6.2831853f / 0.35f);      // the Cobra wiggles, a quick slither
        case 81: return fmodf(t, 0.5f) < 0.25f ? 0.8f : -0.8f;    // the Ieltxu flits as it does in battle, off one side then the other
        case 14: return fmodf(t, 1.1f) < 0.55f ? 0.7f : -0.7f;    // each of the Lodsilungur's flops veers the other way
        case 47: return fmodf(t, 1.1f) < 0.55f ? 0.7f : -0.7f;    // and each of the Moha-Moha's
        case 40: return fmodf(t, 1.1f) < 0.55f ? 0.7f : -0.7f;    // and each of the Slide-Rock Bolter's
        case 56: return 0.8f * sinf(t * 6.2831853f / 0.45f);      // the Moskitto weaves side to side as it buzzes in
        case 62: return 0.7f * sinf(t * 6.2831853f / 1.3f);       // the Hugag wanders the woods, curving one way then the other
        case 63: return fmodf(t, 1.1f) < 0.8f ? 1.2f : 0.0f;      // circling wide behind you, then straight in
        case 87: return fmodf(t, 1.1f) < 0.8f ? 1.2f : 0.0f;      // circling you as it calls, then straight in
        case 70: return 0.4f * sinf(t * 6.2831853f / 1.6f);       // the Trollgadda's slow swim weaving a little
        case 91: return 0.6f * sinf(t * 6.2831853f / 0.35f);      // the Kurrea slithers in an S
        case 72: return 0.6f * sinf(t * 6.2831853f / 0.35f);      // the Mahwot swims fast, weaving in an S
        case 15: return 0.7f * sinf(t * 6.2831853f / 1.3f);       // the Ofuguggi meanders, curving one way then the other
        case 17: return 3.14159265f;                              // the Qiqirn, terrified of people, runs straight away from you
        case 22: return 0.7f * sinf(t * 6.2831853f / 1.3f);       // the Cactus Cat staggers drunk, curving one way then the other
        case 25: return 0.35f * sinf(t * 6.2831853f / 0.5f);      // the Myrmecoleon weaves a little on its long ant legs
        case 82: return 0.35f * sinf(t * 6.2831853f / 0.5f);      // the Nadubi weaves a little as it skitters
        case 21: return 0.6f * sinf(t * 6.2831853f / 0.35f);      // the Asp slithers, weaving side to side (a snake: the user)
        case 27: return 0.6f * sinf(t * 6.2831853f / 0.35f);      // the Grootslang slithers, weaving side to side
        case 32: return 0.6f * sinf(t * 6.2831853f / 0.35f);      // the Angont slithers out of its swamp, weaving side to side
        case 16: {                                                // the Kamaitachi: a gust straight at you, then one loop round
            float u = fmodf(t, 0.8f);
            return u < 0.35f ? 0.0f : 6.2831853f * (u - 0.35f) / 0.45f;
        }
        default: return 0.0f;
    }
}

// How many frames a view its mini has in its own strip (minis_NN.png): two,
// or three for one that needs them (tools/minis.py; the strip is 4 views of them).
static int mini_frames(int enemy_id) {
    return enemy_id == 47 || enemy_id == 60 || enemy_id == 71 || enemy_id == 72 ? 3 : 2;   // the Moha-Moha's flop: lying, heaved up, flopping down; the Rumptifusel's wave;
                                                                  // the Namungumi's crawl, a pair of legs up, all down, the other pair up; the Mahwot's swim
}
// A mini only ever seen from the side: going up or down it shows the side it
// last faced, left or right (DungeonChaser::side). It still goes all four ways.
static bool mini_sideways(int enemy_id) {
    return enemy_id == 60 || enemy_id == 72 || enemy_id == 93 || enemy_id == 96;                      // the Rumptifusel: its front looked awkward (the user); the Mahwot: drawn side on only; the Chipique: never turns (the user)
}
// A mini that walks backwards: it shows the view opposite the way it goes,
// tail first, chasing or wandering (tools/minis.py chase_gif(backwards=)).
static bool mini_backwards(int enemy_id) {
    return enemy_id == 50;                                        // the Teakettler walks backwards by choice (the lore; the user, 2026-10-28)
}
// A flier's mini hovers (the user: "hover + ground shadow"): drawn HOVER_UP
// art px over its shadow, bobbing a pixel with its wingbeat, its wings never
// still. Returns its shadow's half width, art px, or 0 for one on the ground
// (tools/minis.py chase_gif(hover=)). Those drawn standing before this stay so.
static const int HOVER_UP = 6;
static int mini_hover(int enemy_id) {
    switch (enemy_id) {
        case 10: return 11;                                       // the Grand'Goule: a gargoyle on the wing
        case 56: return 6;                                        // the Moskitto: it never lands
        case 57: return 7;                                        // the Dingbat: always in the air
        case 26: return 7;                                        // the Akhekh: on the wing, as it hangs in the air in battle
        case 81: return 6;                                        // the Ieltxu: a night bird on the wing
        case 80: return 7;                                        // Bes Kotak: a box spirit that floats, never walks
        case 67: return 7;                                        // the Lagopus: on the wing, as it flies between perches in battle
        case 68: return 6;                                        // the Shuyu: on the wing (the user: "Have the mini fly")
        case 69: return 6;                                        // Bes Chem: on the wing, never landing
        case 73: return 6;                                        // the Liderc: a wisp, a burning hen in the air
        case 45: return 11;                                       // Kusa Kap: on the wing, its dugong in its talons
        case 83: return 11;                                       // the Beast of Barrisdale: on the wing, as it flies in battle (the user: "this is a flier")
        default: return 0;
    }
}

int main(int argc, char *argv[])
{
    // Assets and save.dat are relative paths: resolve them beside game.exe,
    // however it was launched (a shortcut, another folder's prompt).
    if (char* base = SDL_GetBasePath()) {
        chdir(base);
        SDL_free(base);
    }
    settings_load();   // settings.txt beside the exe: the volumes and fullscreen

    // Two modes. Play, for players: a title screen, saving, none of the test
    // keys. Test (--debug): straight into the spawn house with the practice
    // enemy, and F1/F2/F3, B, R in battle and click-to-warp on the map.
    bool debug = false;
    const char* seed_arg = nullptr;
    int preview_battle = -1;   // --battle ID: test mode, straight into that enemy's fight (reviewing a pattern)
    bool preview_intro = false; // --intro: ...as the intro's forced loss (3 bars, no bombs)
    bool raft_start = false;    // --raft: test mode, as a player stands just after making the raft on the starting island
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--debug") == 0) debug = true;
        else if (strcmp(argv[i], "--battle") == 0 && i + 1 < argc) { debug = true; preview_battle = atoi(argv[++i]); }
        else if (strcmp(argv[i], "--intro") == 0) preview_intro = true;
        else if (strcmp(argv[i], "--raft") == 0) { debug = true; raft_start = true; }
        else if (strcmp(argv[i], "--room") == 0 && i + 1 < argc) { debug = true; start_room = atoi(argv[++i]); }
        else if (strcmp(argv[i], "--at") == 0 && i + 2 < argc) { debug = true; start_at_x = atoi(argv[++i]); start_at_y = atoi(argv[++i]); }
        else                                 seed_arg = argv[i];
    }
    BattleScene::debug_keys = debug;
    BattleScene::real_gear  = raft_start;   // --raft fights with the weapon as it is

    // One logical screen, drawn at one pixel to the pixel and scaled to the
    // window exactly once, at present time.
    static const int LOGICAL_W = 640, LOGICAL_H = 480;

    Platform plat;
    if (!platform_init(&plat, "Four Castle Chronicles", LOGICAL_W, LOGICAL_H)) {
        return 1;
    }
    if (settings()->fullscreen) SDL_SetWindowFullscreen(plat.window, SDL_WINDOW_FULLSCREEN_DESKTOP);

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    SDL_RenderSetLogicalSize(plat.renderer, LOGICAL_W, LOGICAL_H);

    // Everything the game draws goes here first, and this one finished picture
    // goes to the window.
    //
    // Drawing straight at the window sent every tile quad through the
    // logical-size scale -- 2.25 in a 1920x1080 window -- so a tile edge could
    // land on a half pixel. The outermost row of such a quad has its centre
    // exactly on the boundary of the source cell, and nearest rounding takes it
    // one texel into the neighbouring cell: tileset.png is packed sixteen to
    // the cell with no gutter, and what sits above the grass block is the tree
    // row, keyed background with two black pixels along the foot of a trunk.
    // That came out as a one-pixel dark dash along the top of the tile, walking
    // over the ground as the camera moved it in and out of the half-pixel
    // phase.
    //
    // Compositing first makes every quad edge whole, so no sample can reach a
    // cell boundary. That is a property of the frame rather than of any sheet,
    // tile or draw site, so it holds at every zoom and every window size, and
    // nothing downstream has to know about it.
    // The frame is a whole multiple of the logical screen rather than the
    // logical screen itself. At one to one a source texel gets
    // (int)(32*zoom)/16 pixels to live in, which is half a pixel at 0.25x and
    // one and a half at 0.75x: the first throws every other texel away and the
    // second lands them alternately one and two wide, and the window then
    // magnifies whichever it got. Drawing at the largest whole multiple the
    // window has room for gives those zooms their pixels back, and keeps the
    // scale inside the frame a whole number, which is the part that closes the
    // seam.
    SDL_Texture* frame_tex   = NULL;
    int          frame_scale = 0;
    const bool   can_target  = (SDL_RenderTargetSupported(plat.renderer) == SDL_TRUE);
    if (!can_target) printf("No render target: drawing straight at the window, seams and all.\n");

    if (!(IMG_Init(IMG_INIT_PNG) & IMG_INIT_PNG)) 
    {
        printf("SDL_image init failed: %s\n", IMG_GetError());
        platform_shutdown(&plat);
        return 1;
    }

    tilemap_init_tile_cache(plat.renderer);

    // The player, on the maps and in battle: 14x20 art pixels a frame
    // (assets/player_small.aseprite), drawn at 2x.
    SDL_Texture* player_sprite = IMG_LoadTexture(plat.renderer, "assets/player_small.png");
    if (!player_sprite) {
        printf("Failed to load sprite: %s\n", IMG_GetError());
        tilemap_free_tile_cache();
        IMG_Quit();
        platform_shutdown(&plat);
        return 1;
    }
    // The player on the bicycle (assets/player_bike.png, 24x24 frames): drawn
    // in place of the walk wherever they are riding. Missing, they walk.
    SDL_Texture* bike_sprite = IMG_LoadTexture(plat.renderer, "assets/player_bike.png");
    if (!bike_sprite) printf("No bike sheet: %s\n", IMG_GetError());

    if (!intro_init(plat.renderer)) printf("No intro area: assets/story/intro_area.png\n");
    if (!story_people_init(plat.renderer)) {
        SDL_DestroyTexture(player_sprite);
        tilemap_free_tile_cache();
        IMG_Quit();
        platform_shutdown(&plat);
        return 1;
    }

    GameState state = STATE_OVERWORLD;

    // The player a new game starts with.
    Player player = {0};
    auto fresh_player = [&]() {
        player = Player{};
        player.level             = 1;
        player.stats.max_hp      = 3 * HP_PER_BAR;  player.stats.hp = 3 * HP_PER_BAR;   // 3 bars (the user); levels add more
        player.stats.max_spd     = 10;  player.stats.spd     = 10;
        player.stats.max_attack  = 18;  player.stats.attack  = 18;
        player.stats.max_mag     = 12;  player.stats.mag     = 12;
        player.stats.max_luck    = 30;  player.stats.luck    = 30;
        player.stats.max_iq      = 8;   player.stats.iq      = 8;
        // Keep items whose functionality is being tested ready in debug runs.
        if (debug) {
            if (preview_battle < 0) player.stats.hp = 1; // Start injured for healing-item tests (not when reviewing a fight).
            const Item test_items[] = { ITEM_ESCAPE_CHARM, ITEM_BAND_AID, ITEM_MEDKIT, ITEM_ANTIDOTE, ITEM_BICYCLE, ITEM_DIVING_FINS };
            for (Item it : test_items) {
                item_slot(&player, it) = (it==ITEM_BAND_AID||it==ITEM_MEDKIT||it==ITEM_ANTIDOTE)?5:1;
                item_mark_found(&player, it);
            }
            item_equip_bike(&player, true);
        }
    };
    fresh_player();

    BattleScene* battle_scene = nullptr;
    // The oasis's air: 1 full, 0 gone. It runs out over 16 s under water and
    // fills again at a surface; once gone, the swimmer drowns a bar of HP
    // every 2 s, never below 1 HP. A fight stops the clock (user).
    float oxygen = 1.0f, oxy_hurt_t = 0.0f;
    float drown_t = 9.0f;      // seconds since drowning last hurt: the fight's shake and red flash
    GameState    state_after_battle = STATE_OVERWORLD;
    int          battle_queue[3]             = {};
    int          battle_queue_chaser_idx[3] = { -1, -1, -1 };
    int          battle_queue_count = 0;
    int          battle_queue_idx   = 0;
    // Whether a fight with enemy_id is queued already: one more of a kind that
    // caught you with it steps back instead of the same fight again (the user).
    auto battle_queued = [&](int enemy_id) {
        for (int q = 0; q < battle_queue_count; q++)
            if (battle_queue[q] == enemy_id) return true;
        return false;
    };
    struct FlashEntry { float x, y; int id = -1, face = 0; };   // id, face: the chaser's mini, -1 for none
    FlashEntry   flash_entries[3]   = {};
    int          flash_count        = 0;
    float        pre_battle_timer   = -1.0f;  // -1 = inactive
    float        post_battle_t      = 0.0f;   // back on the map: fade-in, chasers hold
    // A door, stair or entrance taken: the screen fades to black as a battle
    // does, the room changes while it is black, and it fades back up.
    float        room_t             = -1.0f;  // seconds into that; -1 = inactive
    bool         room_swap          = false;  // the one frame it has gone black: change rooms now
    // Walking onto a door takes it, so the one you arrive on must not take you
    // straight back: it is live only once the player has stood off every door.
    bool         room_armed         = false;

    // Sound: the mixer and its clips (audio.h), at settings.txt's volumes.
    audio_init();
    settings_apply_audio();
    // Test enemies in the spawn house: the enemy being tuned (swap in each new
    // one as its patterns are done; more entries fight as a pack). Armed
    // again once the player steps off them.
    // How near the middle of the player's frame comes to an actor to touch it.
    const float  ACTOR_TOUCH        = 22.0f;
    struct TestEnemy { int id; float x, y; };
    // The practice dummies stand on the starting house's floor (interior 0,
    // whose walkable floor starts at row 7), across the room from where the
    // player wakes, so they can be walked into but are not touched at once.
    TestEnemy    test_enemies[]     = {
        { 86, 10.0f * IMAP_TILE, 8.5f * IMAP_TILE },  // 86 Leucrocotta
    };
    const int    TEST_N             = 0;   // taken out of the room (user, 2026-11-06); the table kept for when one is wanted again
    // Beside the plant, against the back wall: where the dog's bowl stands on the
    // intro's night (art/interiors_nes/house0_intro_design.py, art pixels
    // 94-109 x 54-69 of the room; screen = 2 * (art + the frame's 32, 49)).
    const int    DEBUG_CHEST_X = 2 * (94 + 32), DEBUG_CHEST_Y = 2 * (54 + 49);
    bool         test_armed         = true;
    bool         site_armed         = true;   // a boss site on the map: once per approach, as the dummies
    bool         boat_armed         = false;  // docking: only once the boy has sailed clear of the tip

    // Floating +N resource text — one active at a time above the last hit node.
    // Shared by the overworld and every dungeon (include/floattext.h).
    FloatText cur_float;

    Overworld ow;

    Tilemap* map = new Tilemap();
    // Print the seed, and take one on the command line. Worlds were seeded from
    // the clock and never recorded, so a world you noticed something wrong in
    // was gone the moment you closed the game and there was no way to get back
    // to it. Pass the number back in to regenerate that exact world.
    // In play the world is the save's, when there is one, so CONTINUE has
    // nothing to build; a seed on the command line is for testing.
    unsigned int map_seed = (unsigned int)SDL_GetTicks();
    Player saved_player = {0};
    float  saved_x = 0.0f, saved_y = 0.0f;
    bool   has_save = false;
    // Where the player has been, for their map (play mode); saved.
    static uint8_t explored[EXPLORE_H][EXPLORE_W] = {};
    // The open map's zoom, as pixels a tile: the game's own three steps,
    // 0.75x / 1x / 1.5x of 4 (128, 96 and 64 tiles across).
    static const int MAP_PX[] = { 0, 3, 4, 6 };   // 0: the whole world (minimap_draw_world)
    int map_zoom = 2;
    if (debug) {
        if (seed_arg) map_seed = (unsigned int)strtoul(seed_arg, nullptr, 10);
    } else {
        unsigned int s;
        has_save = save_read(&s, &saved_x, &saved_y, &saved_player, explored);
        if (has_save) map_seed = s;
    }
    printf("World seed: %u   (re-run with: game.exe %u)\n", map_seed, map_seed);
    fflush(stdout);
    tilemap_build_overworld_phase1(map, map_seed);

    // Spawn directly in front of the spawn house's front door. Phase 1 only
    // stamps town 0, and the stamp scans top-to-bottom, so the first
    // interior-0 door registered is the spawn house -- and stays the first
    // while the phase-2 thread appends doors from the other towns.
    auto place_at_start = [&]() {
        float start_x = 47916.0f;
        float start_y = 46528.0f;   // fallback if the door lookup fails
        for (int i = 0; i < map->num_doors; i++) {
            const InteriorDoor& d = map->doors[i];
            if (d.interior_id != 0) continue;
            // Feet centred under the door, one tile row below it; the -8 mirrors
            // the door-detection bias in overworld_update.
            start_x = (d.x + d.w * 0.5f) * TILE_SIZE - 8.0f - (HB_X1 + HB_X2) * 0.5f;
            start_y = (d.y + 1) * TILE_SIZE + TILE_SIZE * 0.5f - (HB_Y1 + HB_Y2) * 0.5f;
            break;
        }
        overworld_init(&ow, &player, start_x, start_y);
    };
    place_at_start();

    std::thread gen_thread(tilemap_build_overworld_phase2, map, map_seed);

    //initializes resources
    ResourceNodeList resources;
    resource_nodes_init(&resources);

    resource_nodes_add(&resources, RESOURCE_FLOWER, 320, 224);
    bool oilbloom_done[OILBLOOM_SITES] = {};   // which of the world's sites are placed


    Input in = {0};

    // Zoom levels where TILE_SIZE(32) * zoom is always a whole number of pixels
    static const float zoom_levels[] = { 0.25f, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f };
    static const int   zoom_count    = (int)(sizeof(zoom_levels) / sizeof(zoom_levels[0]));
    int zoom_idx = 3; // default: 1.0x
    // The game itself has three steps, 0.75x to 1.5x; the rest are for testing.
    const int zoom_min = debug ? 0 : 2, zoom_max = debug ? zoom_count - 1 : 4;

    Camera cam = {0};
    cam.screen_w = LOGICAL_W;
    cam.screen_h = LOGICAL_H;
    cam.zoom = zoom_levels[zoom_idx];

    bool running = true;

    // ── Debug menu ───────────────────────────────────────────────────────────
    static const char* DBG_TYPE_NAMES[] = {
        "CAVE", "RUINS", "GRAVEYARD", "GRAVEYARD LG",
        "OASIS", "PYRAMID", "STONEHENGE", "LARGE TREE", "CATACOMBS"
    };
    static const int DBG_TYPE_COUNT = DUNGEON_ENT_COUNT;

    // The warp list is "any cave" and then every kind of dungeon, commonest
    // first, straight from DUNGEON_KINDS (include/dungeon_kinds.h) -- the one
    // table the spawn rates come from, so the menu reads in the order the
    // world is populated in. A cave is one type but seven entries there: which
    // of MATERIALS (src/dungeon.cpp) a cave holds is picked from its
    // DungeonEntrance difficulty, and that material is the whole of the
    // difference, so it is what the menu has to name to warp you to a
    // particular kind of cave.
    //
    // Index layout: 0 = any cave, 1.. = DUNGEON_KINDS[index - 1].
    static const int DBG_TARGET_COUNT = 1 + DUNGEON_KIND_COUNT;
    auto dbg_target_type = [&](int i) -> DungeonEntranceType {
        return i == 0 ? DUNGEON_ENT_CAVE : DUNGEON_KINDS[i - 1].type;
    };
    // Which material this target insists on, or -1 for "whatever it holds".
    auto dbg_target_ore = [&](int i) {
        return i == 0 ? -1 : DUNGEON_KINDS[i - 1].material;
    };
    // Does this overworld entrance answer to the selected target?
    auto dbg_target_matches = [&](int i, const DungeonEntrance* e) {
        if (e->type != dbg_target_type(i)) return false;
        int ore = dbg_target_ore(i);
        return ore < 0 || (int)material_for_difficulty(e->difficulty) == ore;
    };
    // "CAVE", "CAVE: DRAVIUM", "RUINS", ... Material names come from
    // dungeon.cpp's table and are upper-cased here, because core.cpp's bitmap
    // font only carries ASCII 32-90 and draws lowercase as blanks.
    auto dbg_target_name = [&](int i, char* out, size_t n) {
        int ore = dbg_target_ore(i);
        if (ore < 0) {
            SDL_snprintf(out, n, "%s", DBG_TYPE_NAMES[dbg_target_type(i)]);
            return;
        }
        SDL_snprintf(out, n, "CAVE: %s", material_name((Material)ore));
        for (char* c = out; *c; c++)
            if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
    };
    // Every separate place the target could warp you to, as indices into
    // dungeon_entrances[], in array order. Every mouth of one mountain opens
    // the same cave and they all share its anchor, so a system contributes its
    // first mouth and no more -- otherwise a four-mouthed mountain is three
    // wasted steps of the tour and reads as four caves in the count.
    //
    // The row's count and the tour both walk this one list, so "12 FOUND" and
    // twelve presses of ENTER land on twelve different caves by construction.
    auto dbg_target_list = [&](int i, int* out, int max_out) {
        int n = 0;
        for (int a = 0; a < map->num_dungeon_entrances && n < max_out; a++) {
            const DungeonEntrance* e = &map->dungeon_entrances[a];
            if (!dbg_target_matches(i, e)) continue;
            bool listed = false;
            if (e->cave_anchor_x >= 0)
                for (int b = 0; b < a && !listed; b++)
                    listed = map->dungeon_entrances[b].cave_anchor_x == e->cave_anchor_x &&
                             map->dungeon_entrances[b].cave_anchor_y == e->cave_anchor_y;
            if (!listed) out[n++] = a;
        }
        return n;
    };
    // Scratch for the above, sized to the entrance array so no target can
    // overflow it. static rather than a local: 8KB is more than a stack frame
    // wants, and it is rebuilt from scratch on every call anyway.
    static int dbg_list[MAX_DUNGEON_ENTRANCES];
    // Where the tour has got to: index into dbg_list of the one you were last
    // put outside, or -1 before the first press.
    int  dbg_tour     = -1;

    bool dbg_open     = false;
    float ow_swap_t   = 99.0f;   // seconds since Q / E swapped weapons outside battle, for the weapon box
    bool dbg_readout  = false;   // F1: FPS, current-area coordinates and game time
    // 0=target, 1=enter, 2=regen, 3=noclip, 4=show all, 5=weapon, 6=grid, 7=seam, 13=chase test room, 14=unique places
    static const int DBG_ROW_COUNT = 15;
    // The rows in two columns: the world (0-4, 6, 7, 13, 14) on the left, the player
    // (5, 8-10) on the right. dbg_sel is a row's id; UP/DOWN step through this
    // order, down the left column and on into the right.
    static const int DBG_ORDER[DBG_ROW_COUNT] = { 0, 1, 14, 13, 2, 3, 4, 6, 7,   5, 8, 9, 10, 11, 12 };
    static const int DBG_PLAYER_AT = 9;   // where the player column starts in DBG_ORDER
    auto dbg_pos = [&](int id) { int i = 0; while (DBG_ORDER[i] != id) i++; return i; };
    int  dbg_sel      = 0;
    int  dbg_target   = 0;
    int  dbg_story_go = 0;   // row 12: the story's places to warp to -- its boss sites, then the hall
    bool dbg_poi_open = false;   // row 14's list of the unique places (poi.h), dropped down
    int  dbg_poi      = 0;       // the one picked in it
    bool dbg_noclip   = false;
    bool dbg_show_all = false;
    bool dbg_grid     = false;
    // The chase test room (row 13): a two-storey cave with nobody in it, where
    // [ ] pick an enemy, P lets one loose on your floor and O on the other, so
    // each one's chase (chase_speed / chase_frame / chase_bend) can be watched.
    // A touch only counts, unless N has turned battles on; nothing is saved.
    // [ ] go through the enemies whose mini is done (the user, 2026-10-30) in
    // difficulty order (2026-10-29): tier by tier, STARTER first, ids rising
    // within a tier, the unset last -- the finished sheet's order. Filled once
    // the minis are loaded (mini_done, below); chase_test_pos is the place in it.
    bool chase_test         = false;
    int  chase_test_id      = 0;
    int  chase_test_pos     = 0;
    int  chase_test_n       = 0;
    int  chase_test_order[ENEMY_COUNT];
    bool chase_test_battle  = false;
    int  chase_test_touches = 0;
    GameMenu menu;            // the TAB menu: crafting and items
    // The speech box (draw_speech): what a person or a note says, typing out
    // part by part (dlg_part: the presses at its stops so far; dlg_t: seconds
    // into this part). While it is up the world sees no input, as with the
    // TAB menu; dlg_state is the box's own, set as it draws.
    const char* dlg_text   = nullptr;
    int         dlg_part   = 0;
    float       dlg_t      = 0.0f;
    SpeechState dlg_state  = SPEECH_TYPING;
    bool        dlg_strike = false;
    Item        dlg_icons[CHEST_ICON_MAX] = {};   // a chest's: the icon on speech line i + 1
    int         dlg_icon_n = 0;
    // Choices under a line (ask): once it has typed out, up/down pick one and
    // Z takes it -- dlg_pick(i) after the box closes; X is the last (LEAVE).
    const char* dlg_choices[4] = {};
    int         dlg_choice_n = 0, dlg_choice = 0;
    std::function<void(int)> dlg_pick;
    std::function<void()> dlg_after;
    auto say = [&](const char* text, bool strike = false) {
        dlg_text = text; dlg_part = 0; dlg_t = 0.0f; dlg_state = SPEECH_TYPING; dlg_strike = strike;
        dlg_icon_n = 0;   // chests set dlg_icons after say
        dlg_choice_n = 0;
        dlg_after = nullptr;
    };
    auto ask = [&](const char* text, std::initializer_list<const char*> choices, std::function<void(int)> pick) {
        say(text);
        for (const char* c : choices) if (dlg_choice_n < 4) dlg_choices[dlg_choice_n++] = c;
        dlg_choice = 0;
        dlg_pick = pick;
    };
    bool topic_active=false;
    StoryNpcPos topic_npc={};
    StoryWhere topic_where={};
    std::function<void(const char*)> topic_menu;
    std::function<void(int)> sailor_ask;
    topic_menu=[&](const char* prompt) {
        const auto* conversation=story_npc_conversation(topic_npc);
        if(!conversation)return;
        say(prompt);
        for(const char* c:conversation->choices) if(c&&dlg_choice_n<4) dlg_choices[dlg_choice_n++]=c;
        dlg_choice=0;
        int last=dlg_choice_n-1;   // No: leaves (and X)
        dlg_pick=[&,last](int choice) {
            if(choice==last) {
                topic_active=false;story_npc_resume(topic_npc);return;
            }
            const char* picked=dlg_choices[choice];
            // The sailor, asked after the dog: his three questions back
            // (story_sailor_step), and the map marked for the right answers.
            if(picked==STORY_DOG_ASK&&story_sailor_open(topic_npc)){sailor_ask(0);return;}
            say(story_npc_answer(topic_npc,topic_where,picked));
            dlg_after=[&](){topic_menu("Need anything?");};
        };
    };
    sailor_ask=[&](int k) {
        const StorySailorStep* s=story_sailor_step(k);
        ask(s->prompt,{s->choices[0],s->choices[1],s->choices[2]},[&,k](int pick) {
            if(pick!=story_sailor_step(k)->right)say(story_sailor_wrong());
            else if(k+1<STORY_SAILOR_STEPS){sailor_ask(k+1);return;}
            else {say(story_sailor_mark(map));audio_play(SFX_CONFIRM);}
            dlg_after=[&](){topic_menu("Need anything?");};
        });
    };
    // Someone with only a line to say: the line, and "Where's my dog?" under
    // it when they'll hear it (story_npc_can_ask) -- else the line alone.
    auto say_or_ask_dog=[&](const StoryNpcPos& npc,const char* t) {
        if(t&&story_npc_can_ask(npc))
            ask(t,{STORY_DOG_ASK,"No"},[&,npc](int pick){ if(pick==0) say(story_npc_dog_answer(npc)); });
        else say(t);
    };
    // The debug speaker's list of every line (story_dialogue): -1 closed,
    // else the cursor. Each shows in the speech box; the list is back when
    // it closes. Its StoryWhere is the room's, kept from the talk.
    int        dlg_list  = -1;
    StoryWhere dlg_where = {};
    // The story's notes on whichever map (src/story.cpp): drawn where they lie
    // -- a white page with a fold, until they have a picture -- and TAKE NOTE
    // beside one, unless another prompt has the box. Call before the player
    // is drawn, with the feet's middle.
    // A TAKE NOTE prompt is drawn late, with the speech box -- over the
    // world's last layers (the intro's night and fog wall), not under them
    // (the user: the fog mustn't lie over the menus).
    const char* late_prompt = nullptr;
    auto notes_tick = [&](const StoryWhere& w, const DungeonMap* dm, const Camera* c, float fcx, float fcy, bool prompt_free, const Input* gin) {
        StoryNotePos ns[8];
        int n = story_notes_here(w, dm, ns, 8);
        for (int i = 0; i < n; i++) {
            float z = c->zoom;
            SDL_Rect page = { cam_px(c, ns[i].x) - (int)(6 * z), cam_py(c, ns[i].y) - (int)(5 * z), (int)(12 * z), (int)(10 * z) };
            fc_draw_color(plat.renderer, 40, 40, 40, 255);
            SDL_Rect shade = { page.x + 1, page.y + 1, page.w, page.h };
            SDL_RenderFillRect(plat.renderer, &shade);
            fc_draw_color(plat.renderer, 252, 252, 252, 255);
            SDL_RenderFillRect(plat.renderer, &page);
            fc_draw_color(plat.renderer, 160, 160, 160, 255);
            SDL_Rect fold = { page.x + (int)(2 * z), page.y + (int)(4 * z), page.w - (int)(4 * z), (int)(1 * z) > 0 ? (int)(1 * z) : 1 };
            SDL_RenderFillRect(plat.renderer, &fold);
        }
        if (!prompt_free || dlg_text) return;
        for (int i = 0; i < n; i++) {
            float ndx = fcx - ns[i].x, ndy = fcy - ns[i].y;
            if (w.state == STATE_OVERWORLD) { ndx = wrap_dpx(ndx); ndy = wrap_dpy(ndy); }
            if (ndx * ndx + ndy * ndy >= 40.0f * 40.0f) continue;
            late_prompt = "TAKE NOTE";
            if (input_pressed(gin, SDL_SCANCODE_RETURN) ||
                input_pressed(gin, SDL_SCANCODE_Z)      ||
                input_pressed(gin, SDL_SCANCODE_SPACE)) {
                say(story_note_take(ns[i].idx, w), ns[i].strike);
                input_consume(&in, SDL_SCANCODE_Z);
                input_consume(&in, SDL_SCANCODE_RETURN);
                input_consume(&in, SDL_SCANCODE_SPACE);
            }
            break;
        }
    };
    // A line that answers a short pickup ("GOT RAFT BOOK"), and how long it stays.
    // Chest loot uses the speech box instead (say_chest).
    int  item_last[ITEM_COUNT] = {};   // last frame's item counts, for items_note_gains
    bool items_primed = false;
    const char* pickup_note   = nullptr;
    float       pickup_note_t = 0.0f;
    bool map_open         = false;
    bool battle_list_open = false;
    int  battle_list_sel  = 0;        // position in the filtered list
    char battle_query[24] = "";       // typed search: part of a name, or an id
    // F4, the difficulty run (src/playtest.cpp): its menu, then the trials
    // one after another in the sheet's order.
    bool trial_open = false, trial_running = false;
    bool trial_reverse = false, trial_warmup = true;
    bool trial_check = false;         // only the enemies in playtest/recheck.txt
    int  trial_ids[ENEMY_COUNT], trial_n = 0, trial_start = 0, trial_pos = 0;
    char trial_run[32] = "";
    GameState trial_return = STATE_OVERWORLD;

    static const char* ENEMY_NAMES[] = {
        // Grassland 0–6
        "SKVADER", "WOLPERTINGER", "TREESQUEAK", "QIQUE", "LILI",
        "CROWING CRESTED COBRA", "WAKMANGGANCHI ARAGONDI",
        // Forest 7–13
        "ALBER", "SNAWFUS", "QUESTING BEAST", "GRAND'GOULE", "PAOXIAO",
        "EBIGANE", "BEAST OF THE CHARRED FORESTS",
        // Snow 14–20
        "LODSILUNGUR", "OFUGUGGI", "KAMAITACHI", "QIQIRN", "VATNAORMUR",
        "SKELJASKRIMSLI", "SERMILIK",
        // Desert 21–27
        "ASP", "CACTUS CAT", "OLGOI-KHORKHOI", "ZOUREG", "MYRMECOLEON",
        "AKHEKH", "GROOTSLANG",
        // Wasteland 28–34
        "OPIMACHUS", "KARNABO", "DAJNA", "MAN-EATING BOULDER", "ANGONT",
        "TSE'NAGAHI", "ANAYE",
        // Mountains 35–41
        "LOMIE", "CU SITH", "CELESTIAL STAG", "IGTUK", "AJAJU",
        "SLIDE-ROCK BOLTER", "SASNALKAHI",
        // Ocean 42–49
        "NYKUR", "SAZAE-ONI", "ITQIIRPAK", "KUSA KAP", "LUSCA",
        "MOHA-MOHA", "BJARNDYRAKONGUR", "PHYSETER",
        // Later cryptids, 50 on
        "TEAKETTLER", "ASPIDOCHELONE", "SANNAJA",
        "COME-AT-A-BODY", "BILLDAD", "WAPALOOSIE", "MOSKITTO", "DINGBAT", "AGROPELTER", "TRIPODERO", "RUMPTIFUSEL", "ROPERITE", "HUGAG", "HIDEBEHIND", "DUNGAVENHOOTER",
        // Folklore creatures, 65-99
        "MICE THAT EAT IRON", "AYOTOCHTLI", "LAGOPUS", "SHUYU", "BES CHEM",
        "TROLLGADDA", "NAMUNGUMI", "MAHWOT", "LIDERC", "BES RAP",
        "MAKALALA", "LOCH OICH MONSTER", "HOGA", "ZANKALLALA", "UGJUKNARPAK",
        "BES KOTAK", "IELTXU", "NADUBI", "BEAST OF BARRISDALE", "KIGUTILIK",
        "NANABOLELE", "LEUCROCOTTA", "COROCOTTA", "AMIXSAK", "CUERO",
        "CHIPEKWE", "KURREA", "SIEHNAM", "CHIPIQUE", "TROCHUS",
        "WENDIGO", "BREGDI", "RO", "BOIUNA", "FAD FELEN",
        // The final boss, 100
        "FLESH PLANET",
    };
    static_assert(sizeof(ENEMY_NAMES) / sizeof(ENEMY_NAMES[0]) == ENEMY_COUNT, "a name per enemy in the roster");

    // Static: the map is megabytes (its tiles, sight and the pyramid's art),
    // far past what main's stack holds.
    static DungeonMap dmap = {};
    DungeonPlayer dplayer = {};

    InteriorMap    imap    = {};
    InteriorPlayer iplayer = {};

    // A game begins inside the spawn house, standing mid-room on the floor,
    // by the bed. Exiting the doormat drops the player onto the overworld in
    // front of its door (place_at_start).
    auto wake_at_home = [&]() {
        chase_test = false;
        entered_door = -1;   // out through the spawn house's own door, not the last one used
        interior_load(&imap, 0);
        interior_player_init(&iplayer, &player, &imap);
        iplayer.x = IMAP_W * IMAP_TILE * 0.5f - (HB_X1 + HB_X2) * 0.5f;
        iplayer.y = 10 * IMAP_TILE + IMAP_TILE * 0.5f - (HB_Y1 + HB_Y2) * 0.5f;
        player.facing = FACE_DOWN;  // toward the door
        state = STATE_INTERIOR;
    };
    wake_at_home();
    // The map minis (tools/minis.py): each chaser's own small sprite, cells of
    // 40x28 art px, 5 enemies a row, 8 cells each: D1 D2 U1 U2 L1 L2 R1 R2. An
    // enemy whose cells are empty is not confirmed yet and stays a square; one
    // with second frames steps between them as it moves, the rest hop.
    SDL_Texture* minis_tex = NULL, *minis_white = NULL;   // white: its hit flash (load_with_white)
    bool mini_done[100] = {}, mini_two[100] = {};
    // mini_top: art px from the top of its cell down to its head, facing down (where its sweat shows)
    int mini_top[100] = {};
    auto top_row = [](SDL_Surface* m, int x0, int y0, int w, int h) {   // RGBA32
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                if (((Uint8*)m->pixels)[(y0 + y) * m->pitch + (x0 + x) * 4 + 3]) return y;
        return 0;
    };
    if (SDL_Surface* ms = IMG_Load("assets/enemies/minis.png")) {
        if (SDL_Surface* m = SDL_ConvertSurfaceFormat(ms, SDL_PIXELFORMAT_RGBA32, 0)) {
            auto drawn = [m](int id, int cell) {
                for (int i = 0; i < 40 * 28; i++)
                    if (((Uint8*)m->pixels)[((id / 5) * 28 + i / 40) * m->pitch + (((id % 5) * 8 + cell) * 40 + i % 40) * 4 + 3]) return true;
                return false;
            };
            for (int id = 0; id < 100 && (id / 5 + 1) * 28 <= m->h; id++) {
                mini_done[id] = drawn(id, 0);
                mini_two[id]  = drawn(id, 1);
                mini_top[id]  = top_row(m, (id % 5) * 8 * 40, (id / 5) * 28, 40, 28);
            }
            SDL_FreeSurface(m);
        }
        SDL_FreeSurface(ms);
        minis_tex = load_with_white(plat.renderer, "assets/enemies/minis.png", &minis_white);
    }
    // A mini too big for the sheet's cells, or with three frames a view, has a strip of its own (minis_NN.png):
    // its cells side by side (4 views of mini_frames() each), drawn at the same scale, feet where a chaser's are.
    SDL_Texture* mini_big[100] = {}, *mini_big_white[100] = {};
    int mini_big_w[100] = {}, mini_big_h[100] = {};
    for (int id = 0; id < 100; id++) {
        char path[40];
        SDL_snprintf(path, sizeof path, "assets/enemies/minis_%02d.png", id);
        if ((mini_big[id] = load_with_white(plat.renderer, path, &mini_big_white[id]))) {
            SDL_QueryTexture(mini_big[id], NULL, NULL, &mini_big_w[id], &mini_big_h[id]);
            mini_big_w[id] /= 4 * mini_frames(id);
            mini_done[id] = mini_two[id] = true;
            if (SDL_Surface* bs = IMG_Load(path)) {
                if (SDL_Surface* m = SDL_ConvertSurfaceFormat(bs, SDL_PIXELFORMAT_RGBA32, 0)) {
                    mini_top[id] = top_row(m, 0, 0, mini_big_w[id], mini_big_h[id]);
                    SDL_FreeSurface(m);
                }
                SDL_FreeSurface(bs);
            }
        }
    }
    // The chase test room's list: the done minis, easiest first; every enemy
    // if no minis loaded, so the room still has something to let loose.
    for (int id = 0; id < ENEMY_COUNT; id++)
        if (id < 100 && mini_done[id]) chase_test_order[chase_test_n++] = id;
    if (chase_test_n == 0)
        for (int id = 0; id < ENEMY_COUNT; id++) chase_test_order[chase_test_n++] = id;
    std::stable_sort(chase_test_order, chase_test_order + chase_test_n, [](int a, int b) {
        auto rank = [](int id) { EnemyTier t = enemy_tier(id); return t == T_UNSET ? 99 : (int)t; };
        return rank(a) < rank(b);
    });
    chase_test_id = chase_test_order[0];

    if (!debug) state = STATE_TITLE;

    // face: its mini's view, 0-3 D U L R, and the way it ambles; t: how long it
    // has run at you; ax, ay: the middle of its amble; pause: a stop at a turn;
    // hx, hy: the leg it is on (one of 8 ways); poll: seconds to its next re-aim.
    // spawner: its dungeon spawner, beaten for good when it loses (persist.h); -1 for none.
    // sx, sy: where the chase test room let it loose; flash: seconds of white left after a touch there.
    // A walker's way to the player (chase_aim): route, its waypoints in the
    // chaser's own frame, next the one it heads for, via whether it follows
    // them (else it goes straight at the player); reach, whether there is a
    // way at all; look, seconds to its next look for one.
    struct DungeonChaser { float x, y; int enemy_id; bool active; bool chasing; float aggro_timer; int face; float t; float ax, ay, pause; float hx, hy, poll; int spawner; float sx = 0, sy = 0, flash = 0; int side = 2; float tired = 0; float shy = 0;   // side: the last way it faced of L R (2 3), for mini_sideways(); tired: seconds of rest left (chase_stamina); shy: seconds it stands still and can't start a fight (just got away from it, ESCAPE_GRACE)
                           std::vector<ResidentPoint> route; size_t next = 0; bool via = false, reach = false; float look = 0; };
    static const int MAX_CHASERS = DMAP_MAX_SPAWNERS;   // one a spawner, the catacombs' 64 too
    DungeonChaser chasers[MAX_CHASERS] = {};
    int num_chasers = 0;
    // The wilds' packs (wilds.h), let loose a square at a time as it comes near
    // the screen and put away again once it is well behind: chasers as in a
    // dungeon, spawner the member's wild_key. wild_live: the squares let loose.
    static const int MAX_WILD = 24;
    DungeonChaser wild[MAX_WILD] = {};
    int num_wild = 0;
    std::unordered_set<int> wild_live;
    // What the walkers have asked of the ground looking for their ways
    // (chase_path.h), one a map: the overworld's, and the dungeon's now.
    ChaseCache ow_chase_cache, dng_chase_cache;
    auto wild_reset = [&]() { num_wild = 0; wild_live.clear(); ow_chase_cache.clear(); };
    // The test house's enemies: drawn as chasers (draw_chaser), standing still
    // on their spots, facing down, in their first frame.
    DungeonChaser test_ch[sizeof(test_enemies) / sizeof(test_enemies[0])] = {};
    auto test_home = [&]() {
        for (int i = 0; i < TEST_N; i++)
            test_ch[i] = { test_enemies[i].x, test_enemies[i].y, test_enemies[i].id, true, false, 0.0f,
                           0, 0.0f, test_enemies[i].x, test_enemies[i].y, 1.0f, 0.0f, 0.0f, 0.0f, -1 };   // pause > 0: still
    };
    test_home();

    std::unordered_map<uint32_t, std::vector<uint8_t>> dungeon_explored_cache;
    char pickup_buf[192] = "";
    // A chest struck open: "chest was opened." in the speech box, then a
    // line for each thing in it, its icon beside it; `after`, a last line of its own.
    auto say_chest = [&](const Item* items, const int* counts, int n, const char* after = nullptr) {
        audio_play(SFX_CHEST);
        SDL_strlcpy(pickup_buf, "chest was opened.", sizeof(pickup_buf));
        for (int i = 0; i < n; i++) {
            char ln[40];
            SDL_snprintf(ln, sizeof(ln), "\n%s x%d", item_name(items[i]), counts[i]);
            SDL_strlcat(pickup_buf, ln, sizeof(pickup_buf));
        }
        if (after) { SDL_strlcat(pickup_buf, "\n", sizeof(pickup_buf)); SDL_strlcat(pickup_buf, after, sizeof(pickup_buf)); }
        say(pickup_buf);
        dlg_icon_n = n;
        for (int i = 0; i < n; i++) dlg_icons[i] = items[i];
    };
    uint32_t current_dng_seed = 0;
    int      dng_story_spawner = 0;       // spawners 0..n-1 hold the story's enemies (the bat, the asps, the swarm), kept by the story, not persist.h
    float dng_arrival_x = 0, dng_arrival_y = 0;
    bool dng_arrival_valid = false;

    // Portal state: which overworld tiles DNG_ENTRY / DNG_EXIT map back to.
    // Set when entering a dungeon; both default to the entrance tile if there
    // is no connected partner dungeon.
    int dng_entry_portal_x = -1, dng_entry_portal_y = -1;
    int dng_exit_portal_x  = -1, dng_exit_portal_y  = -1;
    // In at the way the player stands before (dungeon_player_init already run):
    // where a stuck player is put back, a fresh breath, and the dungeon state.
    auto dmap_arrive = [&]() {
        dungeon_stand_before_way(&dmap, &dplayer);
        dng_arrival_x = dplayer.x; dng_arrival_y = dplayer.y;
        dng_arrival_valid = dungeon_player_fits(&dmap, &dplayer);
        state = STATE_DUNGEON;
        oxygen = 1.0f; oxy_hurt_t = 0.0f;          // a breath at the top of the shaft
        dplayer.vx = dplayer.vy = 0.0f;
    };
    // Into the chase test room (debug: where a run starts, and F2's row 13).
    // A cave from no mountain: two floors, a way out on each, ladders up the
    // band between (carve_cave_terraces); both ways lead back to where you
    // stood outside. No spawners, no story -- the room is empty until you let
    // something loose in it.
    auto enter_chase_test = [&]() {
        if (!chase_test) {
            dng_entry_portal_x = dng_exit_portal_x = wrap_x((int)((ow.x + player.width  * 0.5f) / TILE_SIZE));
            dng_entry_portal_y = dng_exit_portal_y = wrap_y((int)((ow.y + player.height - 8.0f) / TILE_SIZE));
        }
        DungeonWiring w = {};
        w.seed = 0xC4A5Eu; w.difficulty = 0.5f; w.type = DUNGEON_ENT_CAVE;
        w.connect_angle = NAN; w.my_mouth = -1;
        dungeon_want(&dmap, &w);
        dungeon_generate(&dmap, w.type, w.difficulty, w.seed);
        current_dng_seed = w.seed;
        dng_story_spawner = 0;
        dmap.num_spawners = 0;
        int mx[2] = { dng_entry_portal_x, dng_exit_portal_x }, my[2] = { dng_entry_portal_y, dng_exit_portal_y };
        dungeon_bind_cave_mouths(&dmap, mx, my, 2);
        dungeon_player_init(&dplayer, &player, &dmap, 0);
        num_chasers = 0;
        dng_chase_cache.clear();
        chase_test = true;
        chase_test_touches = 0;
        dmap_arrive();
    };
    // A debug run starts in it; out either way is in front of the spawn house.
    // Not with --room: that run starts in the room asked for, by its door on the
    // overworld (two starts fought over where the player was).
    if (debug && start_room < 0 && !raft_start && start_at_x < 0) enter_chase_test();
    if (start_at_x >= 0) {             // --at X Y: on the overworld, standing on that tile
        ow.x  = start_at_x * TILE_SIZE + TILE_SIZE * 0.5f - (HB_X1 + HB_X2) * 0.5f;
        ow.y  = start_at_y * TILE_SIZE + TILE_SIZE * 0.5f - (HB_Y1 + HB_Y2) * 0.5f;
        state = STATE_OVERWORLD;
    }
    // --room N: straight into room N, as though come in by its door in the world (so out
    // is outside it) -- or, an upstairs or a stairwell with no door of its own, by the
    // door of the room whose stairs reach it and then up them (a breadth-first walk).
    if (start_room >= 0) {
        enum { ROOMS = 1280 };                       // interior.cpp's MAX_NES_ROOMS
        int from[ROOMS], q[ROOMS], qn = 0;           // from: the room before, or -1001 - the door
        for (int k = 0; k < ROOMS; k++) from[k] = -2;
        for (int i = 0; i < map->num_doors; i++) {
            int r = map->doors[i].interior_id;
            if (r >= 0 && r < ROOMS && from[r] == -2) { from[r] = -1001 - i; q[qn++] = r; }
        }
        for (int h = 0; h < qn && start_room < ROOMS && from[start_room] == -2; h++) {
            int to; float ax, ay;
            for (int k = 0; interior_stairs_info(q[h], k, &to, &ax, &ay); k++)
                if (to >= 0 && to < ROOMS && from[to] == -2 && qn < ROOMS) { from[to] = q[h]; q[qn++] = to; }
        }
        if (start_room < ROOMS && from[start_room] != -2) {
            int r = start_room;
            while (from[r] >= 0) r = from[r];        // back to the room with the door
            entered_door = -1001 - from[r];
            const InteriorDoor& d = map->doors[entered_door];
            overworld_init(&ow, &player, (d.x + d.w * 0.5f) * TILE_SIZE - 8.0f - (HB_X1 + HB_X2) * 0.5f,
                           (d.y + 1) * TILE_SIZE + TILE_SIZE * 0.5f - (HB_Y1 + HB_Y2) * 0.5f);   // before its door
            interior_load(&imap, d.interior_id);
            interior_player_init(&iplayer, &player, &imap);
            if (r != start_room) {                   // then the last flight in
                int to; float ax, ay;
                for (int k = 0; interior_stairs_info(from[start_room], k, &to, &ax, &ay); k++)
                    if (to == start_room) {
                        interior_load(&imap, start_room);
                        iplayer.x = ax - (HB_X1 + HB_X2) * 0.5f;
                        iplayer.y = ay - (HB_Y1 + HB_Y2) * 0.5f;
                        iplayer.at_exit = 0;
                        break;
                    }
            }
            chase_test = false;
            state = STATE_INTERIOR;
        }
        else if (start_room < ROOMS) {
            // A room whose door the world lays later (phase 2: the villages', the barns'):
            // straight in, at its own way in, or else where some room's stairs arrive in it;
            // out is in front of the spawn house.
            place_at_start();
            entered_door = -1;
            for (int i = 0; i < map->num_doors && entered_door < 0; i++)
                if (map->doors[i].interior_id == 0) entered_door = i;
            interior_load(&imap, start_room);
            interior_player_init(&iplayer, &player, &imap);
            if (imap.id != start_room) fprintf(stderr, "--room %d: no such room\n", start_room);
            bool placed = false;                     // a room with a way out starts at it
            for (int ty = 0; ty < IMAP_H && !placed; ty++)
                for (int tx = 0; tx < IMAP_W && !placed; tx++) placed = imap.tiles[ty][tx] == INT_EXIT;
            for (int r = SDL_max(0, start_room - 4); r < SDL_min(ROOMS, start_room + 5) && !placed; r++) {   // its neighbours: a house's rooms are numbered together
                int to; float ax, ay;
                for (int k = 0; !placed && interior_stairs_info(r, k, &to, &ax, &ay); k++)
                    if (to == start_room && r != start_room) {
                        iplayer.x = ax - (HB_X1 + HB_X2) * 0.5f;
                        iplayer.y = ay - (HB_Y1 + HB_Y2) * 0.5f;
                        iplayer.at_exit = 0;
                        placed = true;
                    }
            }
            chase_test = false;
            state = STATE_INTERIOR;
        }
        else fprintf(stderr, "--room %d: no door or stairs in the world reach it\n", start_room);
        start_room = -1;
    }
    // --intro on its own (after the debug start, which it replaces): straight into the foggy night at home (docs/story.md).
    // With --battle 44 it is that fight's forced-loss version instead.
    if (preview_intro && preview_battle < 0) {
        intro_begin(); place_at_start(); wake_at_home();
        // On foot that night, debug run or not (the user): no bicycle to ride.
        item_equip_bike(&player, false);
        item_slot(&player, ITEM_BICYCLE) = 0;
        const char* from = getenv("INTRO_OUTSIDE");
        if (from && !strcmp(from, "morning")) { intro_skip_opening(); intro_test_morning(); wake_at_home(); }   // testing, INTRO_OUTSIDE=morning: in bed, the morning after
        else if (from) { state = STATE_OVERWORLD; intro_skip_opening(); }   // testing: start at the door, up, the dog already out
        float note_x, note_y;   // testing, INTRO_OUTSIDE=note: start three tiles south of the page by the water
        if (const char* o = getenv("INTRO_OUTSIDE"))
            if ((!strcmp(o, "note") || !strcmp(o, "hand") || !strcmp(o, "taken")) && intro_page_land(map, &note_x, &note_y)) {
                if (!strcmp(o, "hand")) intro_test_read();    // INTRO_OUTSIDE=hand: the page read, the hand coming
                if (!strcmp(o, "taken")) intro_test_taken();  // INTRO_OUTSIDE=taken: the fight over, the dog taken
                ow.x = note_x - (HB_X1 + HB_X2) * 0.5f;
                ow.y = note_y + 3 * TILE_SIZE - (HB_Y1 + HB_Y2) * 0.5f;
            }
    }

    // --raft: a test run as a real game would be right after the raft is made on the
    // starting island: the night and the opening chest behind him, the stone knife
    // made from the chest, the raft book bought from town 0 (30 Gold), the raft made
    // and worn (craft_make wears it at once); none of the debug kit, full health, out
    // in front of the spawn house.
    if (raft_start) {
        player = Player{};
        player.level            = 1;
        player.stats.max_hp     = 3 * HP_PER_BAR;  player.stats.hp = 3 * HP_PER_BAR;
        player.stats.max_spd    = 10;  player.stats.spd    = 10;
        player.stats.max_attack = 18;  player.stats.attack = 18;
        player.stats.max_mag    = 12;  player.stats.mag    = 12;
        player.stats.max_luck   = 30;  player.stats.luck   = 30;
        player.stats.max_iq     = 8;   player.stats.iq     = 8;
        story_flags()->home |= STORY_H_CHEST;
        player.owned[WEAPON_KNIFE] = true;
        player.arsenal[WEAPON_KNIFE].material = MAT_STONE;
        player.equipped = WEAPON_KNIFE;
        const Item kept[] = { ITEM_KNIFE_BOOK, ITEM_RAFT_BOOK, ITEM_RAFT };
        for (Item it : kept) { item_slot(&player, it) = 1; item_mark_found(&player, it); }
        item_mark_found(&player, ITEM_WOOD); item_mark_found(&player, ITEM_STONE);
        item_mark_found(&player, ITEM_VINE); item_mark_found(&player, ITEM_GOLD);
        item_equip_raft(&player, true);
        chase_test = false;
        entered_door = -1;
        place_at_start();
        player.facing = FACE_DOWN;
        state = STATE_OVERWORLD;
    }

    float esc_hold_time = 0.f;

    // Throw the world away and grow another from seed: the debug menu's REGEN
    // MAP, and a new game started over a save's world.
    auto rebuild_world = [&](unsigned int seed) {
        dng_arrival_valid = false;
        tilemap_cancel_gen();
        gen_thread.join();
        tilemap_reset_gen_cancel();
        map_seed = seed;
        printf("World seed: %u   (re-run with: game.exe --debug %u)\n", map_seed, map_seed);
        fflush(stdout);
        delete map;
        map = new Tilemap();
        memset(tilemap_landmarks_opened(), 0, MAX_LANDMARKS / 8);   // another world: none of its landmarks opened
        memset(poi_states(), 0, sizeof(uint16_t) * POI_COUNT);   // nor anything done at its unique places
        memset(dungeon_chest_records(), 0, sizeof(DungeonChestRecord) * MAX_DUNGEON_CHEST_RECORDS);   // nor its dungeons' chests
        persist_clear();   // nor anything taken out of it
        memset(story_flags(), 0, sizeof(StoryFlags));   // and its story not begun
        *story_marks_state() = StoryMarks{};            // nor anything marked on its map
        resident_reset();
        tilemap_build_overworld_phase1(map, map_seed);
        gen_thread = std::thread(tilemap_build_overworld_phase2, map, map_seed);
        resource_nodes_init(&resources);
        for (bool& b : oilbloom_done) b = false;
        dungeon_explored_cache.clear();
        dbg_tour = -1;   // new world, new set of entrances to tour
        wild_reset();    // and none of its packs
        tumble_clear();  // nor tumbleweeds
    };

    // The title screen (play mode only).
    enum { TITLE_NEW, TITLE_CONTINUE, TITLE_OPTIONS, TITLE_QUIT, TITLE_COUNT };
    enum { TPAGE_MAIN, TPAGE_OPTIONS, TPAGE_ERASE };
    int  title_sel     = has_save ? TITLE_CONTINUE : TITLE_NEW;
    int  title_page    = TPAGE_MAIN;
    bool title_erase   = false;   // ERASE SAVE? -- the cursor, on NO first
    bool title_loading = false, title_loading_drawn = false;   // LOADING goes up a frame before the new world is built

    // Shared actor pause rule. All movement, AI, encounter checks and future
    // actor updates must use this gate; UI keeps using real frame time.
    // Read it dynamically so dialogue opened mid-frame pauses later actors too.
    auto actors_paused = [&]() {
        return dbg_open || menu.open || map_open || battle_list_open || trial_open || dlg_text || dlg_list >= 0;
    };

    // Manual 60 fps frame cap — more consistent than SDL_RENDERER_PRESENTVSYNC on WSL2
    const Uint64 PERF_FREQ      = SDL_GetPerformanceFrequency();
    const Uint64 FRAME_TICKS    = PERF_FREQ / 60;
    Uint64       frame_deadline = SDL_GetPerformanceCounter() + FRAME_TICKS;

    // ── Battle entry, shared by every map that starts fights ─────────────────
    // Each queued enemy flashes once in fight order, the screen blinks white,
    // and black stripes wipe the map away; the battle then fades up with
    // everyone in place. c is the map's camera.
    static const float FLASH_STEP = ACTOR_FLASH_STEP;
    static const float FLASH_ON   = ACTOR_FLASH_ON;
    static const float HOLD       = 0.24f; // the screen flashes, after the enemy flashes
    static const float FADE       = 0.24f; // stripe wipe to black
    auto pre_battle_tick = [&](float step, GameState back) {
        pre_battle_timer += step;
        if (pre_battle_timer < flash_count * FLASH_STEP + HOLD + FADE) return;
        pre_battle_timer = -1.0f;
        delete battle_scene;
        battle_scene = new BattleScene(&player, battle_queue[0]);
        battle_scene->set_more_after(battle_queue_count > 1);
        if (intro_stage() == INTRO_FIGHT) battle_scene->set_intro();   // the night's forced loss
        state_after_battle = back;
        state = STATE_BATTLE;
    };
    // Black over the screen in the NES's four steps, not a smooth ramp: its
    // fades are palette swaps, a few brightness levels and nothing between.
    auto veil = [&](float a) {
        if (a <= 0.0f) return;
        a = a >= 1.0f ? 1.0f : (float)(int)(a * 4.0f + 0.999f) / 4.0f;  // round up: starts fully black
        SDL_SetRenderDrawBlendMode(plat.renderer, SDL_BLENDMODE_BLEND);
        fc_draw_color(plat.renderer, 0, 0, 0, (Uint8)(255 * a));
        SDL_Rect r = { 0, 0, 640, 480 };
        SDL_RenderFillRect(plat.renderer, &r);
        SDL_SetRenderDrawBlendMode(plat.renderer, SDL_BLENDMODE_NONE);
    };
    auto chaser_rect = [&](const Camera* c, float wx, float wy) {
        int sz = (int)(14 * c->zoom);
        return SDL_Rect{ cam_px(c, wx) - sz / 2, cam_py(c, wy) - sz / 2, sz, sz };
    };
    // A chaser on the map: its mini at the player's scale, feet on the bottom of
    // its square; while it moves it steps to its second frame every other 150 ms
    // (or the one its chase picks), or hops a pixel if it has none. A square
    // until its mini is confirmed.
    // An enemy with no mini stands in on the map as its battle sheet (draw_chaser),
    // loaded the first time it is needed.
    struct SheetFallback { SDL_Texture* tex; SDL_Texture* white; int w, h, frames; bool rows, tried; };
    static SheetFallback fallbacks[ENEMY_COUNT] = {};
    auto sheet_fallback = [&](int id) -> const SheetFallback* {
        if (id < 0 || id >= ENEMY_COUNT) return nullptr;
        SheetFallback& fb = fallbacks[id];
        if (!fb.tried) {
            fb.tried = true;
            int frames = 3; bool rows = false;
            if (const char* path = enemy_sheet_info(id, &frames, &rows)) {
                if ((fb.tex = load_with_white(plat.renderer, path, &fb.white))) {
                    int tw = 0, th = 0;
                    SDL_QueryTexture(fb.tex, nullptr, nullptr, &tw, &th);
                    fb.frames = frames > 0 ? frames : 1;
                    fb.rows   = rows;
                    fb.w = rows ? tw / fb.frames : tw / (8 * fb.frames);
                    fb.h = rows ? th / 8 : th;
                }
            }
        }
        return fb.tex && fb.w > 0 && fb.h > 0 ? &fb : nullptr;
    };
    // A resting chaser's sweat (chase_stamina): two drops off its head, one a
    // side, taking turns every 200 ms and running a pixel down. cx: its middle,
    // head: the screen row of the top of its head, s: screen px an art px.
    auto draw_sweat = [&](int cx, int head, float s) {
        int ph = (int)(world_ms() / 200 % 4);
        int side = ph % 2 ? 1 : -1, run = ph / 2;
        int x = cx + (int)(side * 7 * s), y = head + (int)((1 + run) * s);
        SDL_Rect hi = { x, y, (int)s, (int)s }, lo = { x, y + (int)s, (int)s, (int)s };
        fc_draw_color(plat.renderer, 132, 167, 233, 255);   // #84a7e9
        SDL_RenderFillRect(plat.renderer, &hi);
        fc_draw_color(plat.renderer, 92, 148, 252, 255);    // #5c94fc
        SDL_RenderFillRect(plat.renderer, &lo);
    };
    auto draw_chaser = [&](const Camera* c, const DungeonChaser& ch, bool white = false) {
        int id = ch.enemy_id, face = ch.face;
        bool sweats = ch.chasing && ch.tired > 0.0f;
        static const int SPIN[4] = { 0, 3, 1, 2 };                  // D R U L
        if (id == 16) face = SPIN[world_ms() / 120 % 4];        // the Kamaitachi spins, whichever way it goes
        if (mini_sideways(id) && face < 2) face = ch.side;          // going up or down, still side on
        if (mini_backwards(id)) face ^= 1;                          // D U, L R: the other way, tail first
        float wx = art_snap(ch.x), wy = art_snap(ch.y);   // on the tiles' art grid
        bool running = ch.chasing && ch.aggro_timer <= 0.0f && !sweats;
        bool moving = ch.chasing ? running && chase_speed(id, ch.t) != 0.0f : ch.pause <= 0.0f;
        int frame = running ? chase_frame(id, ch.t) : -1;
        if (id < 0 || id >= 100 || !mini_done[id] || (!minis_tex && !mini_big[id])) {
            // No mini yet: its battle sheet's first frame for that way (D U L R
            // are sheet directions 0 4 6 2), shrunk to a mini's size, hopping.
            if (const SheetFallback* fb = sheet_fallback(id)) {
                static const int DIR[4] = { 0, 4, 6, 2 };
                int d = DIR[face & 3];
                SDL_Rect src = fb->rows ? SDL_Rect{ 0, d * fb->h, fb->w, fb->h }
                                        : SDL_Rect{ d * fb->frames * fb->w, 0, fb->w, fb->h };
                float k = fminf(1.0f, fminf(28.0f / fb->h, 48.0f / fb->w)) * 2.0f * c->zoom;
                int hop = moving && (world_ms() / 150) % 2 ? (int)(2.0f * c->zoom) : 0;
                SDL_Rect dst = { cam_px(c, wx) - (int)(fb->w * k / 2), cam_py(c, wy + 7.0f) - (int)(fb->h * k) - hop,
                                 (int)(fb->w * k), (int)(fb->h * k) };
                SDL_RenderCopy(plat.renderer, white && fb->white ? fb->white : fb->tex, &src, &dst);
                if (sweats) draw_sweat(cam_px(c, wx), dst.y, 2.0f * c->zoom);
                return;
            }
            SDL_Rect cr = chaser_rect(c, wx, wy);
            fc_draw_color(plat.renderer, 200, 30, 30, 255);
            SDL_RenderFillRect(plat.renderer, &cr);
            fc_draw_color(plat.renderer, 255, 80, 80, 255);
            SDL_RenderDrawRect(plat.renderer, &cr);
            return;
        }
        float s = 2.0f * c->zoom;
        int n = mini_big[id] ? mini_frames(id) : mini_two[id] ? 2 : 1;   // frames a view; one hops
        int hover = mini_hover(id);
        int step = moving || hover ? (int)(world_ms() / 150 % (n > 1 ? n : 2)) : 0;
        if (n > 1 && frame >= 0) step = frame;                      // its chase picks the frame
        int hop = step && n == 1 ? (int)s : 0;
        int cell = n > 1 ? face * n + step : face * 2, cw = 40, chh = 28;
        SDL_Rect src = { ((id % 5) * 8 + cell) * 40, (id / 5) * 28, 40, 28 };
        if (mini_big[id]) { cw = mini_big_w[id]; chh = mini_big_h[id]; src = { cell * cw, 0, cw, chh }; }
        SDL_Rect dst = { cam_px(c, wx) - (int)(cw / 2 * s), cam_py(c, wy + 7.0f) - (int)(chh * s) - hop, (int)(cw * s), (int)(chh * s) };
        if (hover) {
            // its shadow under it: an ellipse hover art px across each way and
            // 2 down, half its pixels black by the dither (no alpha: every
            // pixel stays on the palette)
            int gx = cam_px(c, wx), gy = cam_py(c, wy + 7.0f) - (int)(2 * s);
            fc_draw_color(plat.renderer, 0, 0, 0, 255);
            for (int y = -2; y <= 2; y++)
                for (int x = -hover; x <= hover; x++)
                    if (x * x * 4 + y * y * hover * hover <= hover * hover * 4 && fc_bayer(x + hover, y + 2) < 8) {
                        SDL_Rect px = { gx + (int)(x * s), gy + (int)(y * s), (int)s, (int)s };
                        SDL_RenderFillRect(plat.renderer, &px);
                    }
            dst.y -= (int)((HOVER_UP - (n > 1 ? step : 0)) * s);
        }
        SDL_Texture* tex = mini_big[id] ? (white ? mini_big_white[id] : mini_big[id]) : (white ? minis_white : minis_tex);
        SDL_RenderCopy(plat.renderer, tex, &src, &dst);
        if (sweats) draw_sweat(cam_px(c, wx), dst.y + (int)(mini_top[id] * s), s);
    };
    // One chaser's turn, in a dungeon or the test house. Unseen, it ambles: one
    // way at random up to PATROL_R from the middle of its beat (ax, ay), a stop,
    // another way. Seen, it turns to look and holds 12 frames -- none if one
    // near it is already running (alerted) -- then runs at (cdx, cdy) its own
    // way, re-aiming every 4 frames: the line to you, bent. EarthBound's 8-way
    // snap and 8-frame re-aim are gone on purpose (the user, 2026-10-28: too
    // easy to sidestep). Returns its speed along (hx, hy); fits(ch, wx, wy)
    // says where it may stand.
    const float CHASER_SPEED = 1.1f * PLAYER_RUN_SPEED;   // a little past your run: it tires (chase_stamina), you don't
    const float ALERT_R = 6.0f * TILE_SIZE;        // one running this near alerts the rest
    auto chase_tick = [&](DungeonChaser& ch, bool seen, bool alerted, float cdx, float cdy, float dt, auto fits) -> float {
        const float NOTICE_T = 12.0f / 60.0f, POLL_T = 4.0f / 60.0f;
        if (ch.tired > 0.0f) ch.tired -= dt;   // rests ambling too
        if (!ch.chasing) {
            if (!seen) {
                const float PATROL_SPEED = 0.3f * PLAYER_RUN_SPEED, PATROL_R = 2.0f * DMAP_TILE;
                if (ch.pause > 0.0f) { ch.pause -= dt; return 0.0f; }
                static const float FX[4] = { 0, 0, -1, 1 }, FY[4] = { 1, -1, 0, 0 };
                float nx = ch.x + FX[ch.face] * PATROL_SPEED * dt, ny = ch.y + FY[ch.face] * PATROL_SPEED * dt;
                if (fabsf(nx - ch.ax) <= PATROL_R && fabsf(ny - ch.ay) <= PATROL_R && fits(ch, nx, ny)) {
                    ch.x = nx; ch.y = ny;
                } else {
                    ch.face  = rand() % 4;
                    if (ch.face >= 2) ch.side = ch.face;
                    ch.pause = 0.4f + (rand() % 100) * 0.01f;
                }
                return 0.0f;
            }
            ch.chasing = true;
            ch.aggro_timer = alerted ? 0.0f : NOTICE_T;
            ch.t = 0.0f;
            ch.poll = 0.0f;
            ch.face = fabsf(cdx) > fabsf(cdy) ? (cdx < 0 ? 2 : 3) : (cdy < 0 ? 1 : 0);
            if (cdx != 0.0f) ch.side = cdx < 0 ? 2 : 3;
        }
        if (ch.aggro_timer > 0.0f) { ch.aggro_timer -= dt; return 0.0f; }
        if (ch.tired > 0.0f) return 0.0f;   // stopped, sweating (draw_chaser)
        float run, rest;
        chase_stamina(ch.enemy_id, &run, &rest);
        if (ch.t >= run) { ch.tired = rest; ch.t = 0.0f; return 0.0f; }   // its rhythm starts over after
        ch.t += dt;
        ch.poll -= dt;
        if (ch.poll <= 0.0f) {
            ch.poll += POLL_T;
            float dist = sqrtf(cdx * cdx + cdy * cdy);
            float mx = cdx / dist, my = cdy / dist;
            float bend = ch.via ? 0.0f : chase_bend(ch.enemy_id, ch.t), bc = cosf(bend), bs = sinf(bend);   // round a corner, no jinking
            ch.hx = mx * bc - my * bs; ch.hy = mx * bs + my * bc;
            ch.face = fabsf(ch.hx) > fabsf(ch.hy) ? (ch.hx < 0 ? 2 : 3) : (ch.hy < 0 ? 1 : 0);   // it looks the way it runs
            if (fabsf(ch.hx) > 0.01f) ch.side = ch.hx < 0 ? 2 : 3;
        }
        return CHASER_SPEED * chase_speed(ch.enemy_id, ch.t);
    };
    // A chaser's look before its turn (chase_path.h; the user, 2026-10-28: a
    // walker finds its way to the player, and one with no way to them -- an
    // island, another level -- does not go for them at all). seen: whether it
    // sees them; (pcx, pcy): the player; (cdx, cdy): from it to them, turned
    // into the way to head -- the next waypoint when the straight walk is
    // blocked. Returns whether it may go for them: seen, and a way there.
    // A flier flies straight over everything, as before. A walker looks again
    // every 8 frames (its re-aim); only one search runs a frame on a map
    // (*searched), and one cut short (CHASE_UNSURE) goes on the next. One
    // chasing with no way left gives up and ambles where it stands.
    const float LOOK_T = 8.0f / 60.0f;
    auto chase_aim = [&](DungeonChaser& ch, bool seen, float pcx, float pcy, float& cdx, float& cdy,
                         float half_w, float half_h, float dt, ChaseCache* cache, bool* searched,
                         const std::function<bool(float, float)>& fits) -> bool {
        if (enemy_flies(ch.enemy_id)) { ch.via = false; return seen; }
        if (!ch.chasing && !seen) {   // ambling, nothing to look for
            ch.route.clear(); ch.via = false; ch.reach = false; ch.look = 0.0f;
            return false;
        }
        float sx = pcx - cdx, sy = pcy - cdy;   // the chaser in the player's frame
        ch.look -= dt;
        if (ch.look <= 0.0f) {
            ch.look = LOOK_T;
            if (chase_straight(sx, sy, pcx, pcy, fits)) {
                ch.reach = true; ch.via = false; ch.route.clear();
            } else if (*searched) {
                ch.look = 0.0f;   // another's search this frame: its turn next frame
            } else {
                *searched = true;
                ChaseWay r = chase_route(cache, sx, sy, pcx, pcy, half_w, half_h, fits, ch.route, CHASE_ASKS);
                if (r == CHASE_UNSURE) ch.look = 0.0f;   // not sure yet: on with it next frame, as it was meanwhile
                else {
                    ch.reach = ch.via = r == CHASE_WAY;
                    for (ResidentPoint& p : ch.route) { p.x += ch.x - sx; p.y += ch.y - sy; }   // into its own frame
                    ch.next = 0;
                    ch.poll = 0.0f;   // re-aim along it now
                }
            }
        }
        if (ch.chasing && !ch.reach) {   // no way left: it gives up
            ch.chasing = false;
            ch.ax = ch.x; ch.ay = ch.y;
            ch.route.clear(); ch.via = false;
            return false;
        }
        if (ch.via) {
            // On to the next waypoint once at it, or once past it along the leg.
            while (ch.next < ch.route.size()) {
                float wx = ch.route[ch.next].x - ch.x, wy = ch.route[ch.next].y - ch.y;
                bool ahead = (ch.hx == 0.0f && ch.hy == 0.0f) || wx * ch.hx + wy * ch.hy > 0.0f;
                if (wx * wx + wy * wy > 10.0f * 10.0f && ahead) break;
                ch.next++;
                ch.poll = 0.0f;
            }
            if (ch.next >= ch.route.size()) ch.via = false;   // the last leg: straight at them
            else { cdx = ch.route[ch.next].x - ch.x; cdy = ch.route[ch.next].y - ch.y; }
        }
        return seen && ch.reach;
    };
    // Where a chaser running straight at the player (no waypoint) heads instead:
    // ahead of them along (pvx, pvy), their velocity, by up to the time it
    // would take to get there (0.75 s at most). A third of a pack runs at you,
    // a third half as far ahead, a third all the way, so they fan out and cut
    // you off. The Qiqirn, running away, does not lead.
    auto chase_lead = [&](const DungeonChaser& ch, float pvx, float pvy, float& cdx, float& cdy) {
        if (ch.via || ch.enemy_id == 17) return;
        static const float SHARE[3] = { 0.0f, 0.5f, 1.0f };
        float share = SHARE[(unsigned)ch.spawner % 3];
        float lead = share * fminf(sqrtf(cdx * cdx + cdy * cdy) / CHASER_SPEED, 0.75f);
        cdx += pvx * lead; cdy += pvy * lead;
    };
    // Whether another of chs (n of them) within ALERT_R of ch is running at the
    // player already: then ch need not stop to look. delta measures between two.
    auto chase_alerted = [&](const DungeonChaser& ch, const DungeonChaser* chs, int n, auto delta) {
        for (int i = 0; i < n; i++) {
            const DungeonChaser& o = chs[i];
            if (&o == &ch || !o.active || !o.chasing || o.aggro_timer > 0.0f || o.tired > 0.0f) continue;
            float dx, dy;
            delta(o.x - ch.x, o.y - ch.y, dx, dy);
            if (dx * dx + dy * dy <= ALERT_R * ALERT_R) return true;
        }
        return false;
    };
    // The player's velocity from where their middle was last frame (dx, dy
    // since then); nothing after a jump of more than 32 px (a warp, a load, a
    // new map).
    struct PlayerTrack { float x = 0, y = 0; };
    auto player_vel = [](PlayerTrack& tr, float dx, float dy, float px, float py, float dt, float& vx, float& vy) {
        vx = vy = 0.0f;
        if (dt > 0.0f && dx * dx + dy * dy <= 32.0f * 32.0f) { vx = dx / dt; vy = dy / dt; }
        tr.x = px; tr.y = py;
    };
    PlayerTrack ow_track, dng_track;
    // The wilds' turn on the overworld (wilds.h). Squares coming within a
    // square of the screen are let loose, those two squares past it put away
    // (a pack on your heels keeps its square). Then each chaser as in a
    // dungeon, with the whole screen for its sight and the world wrapping;
    // touching one starts the fight. pcx, pcy: the middle of the player.
    auto wild_tick = [&](float pcx, float pcy, float dt) {
        const int   CPX  = WILD_CHUNK * TILE_SIZE;
        const float z    = cam.zoom > 0.5f ? cam.zoom : 0.5f;
        const float hw   = LOGICAL_W * 0.5f / z, hh = LOGICAL_H * 0.5f / z;
        auto chunk_of = [](int key) { return key / WILD_PACK_MAX; };
        auto chunk_near = [&](int chunk, float margin) {
            int cx = chunk % WILD_CHUNKS_X, cy = chunk / WILD_CHUNKS_X;
            float mx = (cx + 0.5f) * CPX, my = (cy + 0.5f) * CPX;
            return fabsf(wrap_dpx(mx - pcx)) <= hw + CPX * 0.5f + margin &&
                   fabsf(wrap_dpy(my - pcy)) <= hh + CPX * 0.5f + margin;
        };
        // Put away what is far behind, unless one of its pack is after you.
        for (auto it = wild_live.begin(); it != wild_live.end();) {
            int chunk = *it;
            bool keep = chunk_near(chunk, 2.0f * CPX);
            for (int i = 0; i < num_wild && !keep; i++)
                if (chunk_of(wild[i].spawner) == chunk && wild[i].active && wild[i].chasing) keep = true;
            if (keep) { ++it; continue; }
            int k = 0;
            for (int i = 0; i < num_wild; i++)
                if (chunk_of(wild[i].spawner) != chunk) wild[k++] = wild[i];
            num_wild = k;
            it = wild_live.erase(it);
        }
        // Let loose what is coming near. Only once the world is all laid: the
        // roads a pack keeps away from are phase 2's.
        if (tilemap_world_done()) {
            int cx0 = (int)floorf((pcx - hw - CPX) / CPX), cx1 = (int)floorf((pcx + hw + CPX) / CPX);
            int cy0 = (int)floorf((pcy - hh - CPX) / CPX), cy1 = (int)floorf((pcy + hh + CPX) / CPX);
            for (int gy = cy0; gy <= cy1; gy++)
                for (int gx = cx0; gx <= cx1; gx++) {
                    int cx = gx, cy = gy;
                    if (map->wrap_axis == WRAP_X) cx = (cx % WILD_CHUNKS_X + WILD_CHUNKS_X) % WILD_CHUNKS_X;
                    else                          cy = (cy % WILD_CHUNKS_Y + WILD_CHUNKS_Y) % WILD_CHUNKS_Y;
                    if (cx < 0 || cy < 0 || cx >= WILD_CHUNKS_X || cy >= WILD_CHUNKS_Y) continue;
                    int chunk = cy * WILD_CHUNKS_X + cx;
                    if (!wild_live.insert(chunk).second) continue;
                    WildPack pack;
                    wild_pack(map, map_seed, cx, cy, &pack);
                    for (int s = 0; s < pack.n && num_wild < MAX_WILD; s++) {
                        uint32_t key = wild_key(cx, cy, s);
                        if (persist_wild_has(key)) continue;   // beaten for good
                        float x = pack.x[s], y = pack.y[s];
                        // Not on top of the player: a load or a warp lands among them.
                        float ddx = wrap_dpx(x - pcx), ddy = wrap_dpy(y - pcy);
                        if (ddx * ddx + ddy * ddy < 6.0f * TILE_SIZE * 6.0f * TILE_SIZE) continue;
                        if (!enemy_flies(pack.enemy[s])) {
                            float fx = x - (HB_X1 + HB_X2) * 0.5f, fy = y - (HB_Y1 + HB_Y2) * 0.5f;
                            unwedge_feet(map, &fx, &fy, tilemap_pixel_solid);
                            x = fx + (HB_X1 + HB_X2) * 0.5f; y = fy + (HB_Y1 + HB_Y2) * 0.5f;
                        }
                        wild[num_wild++] = { x, y, pack.enemy[s], true, false, 0.0f,
                                             (int)(key % 4), 0.0f, x, y, 0.0f, 0.0f, 0.0f, 0.0f, (int)key };
                    }
                }
        }
        if (player.at_sea) return;   // nothing out here swims after the boat

        const float TRIGGER_DIST2 = ACTOR_TOUCH * ACTOR_TOUCH;
        const float SEE_W = LOGICAL_W * 0.5f, SEE_H = LOGICAL_H * 0.5f;
        const float LOSE_W = SEE_W * 1.5f, LOSE_H = SEE_H * 1.6f;
        auto in_box = [&](const DungeonChaser& c, float w, float h) {
            return fabsf(wrap_dpx(pcx - c.x)) <= w && fabsf(wrap_dpy(pcy - c.y)) <= h;
        };
        auto sees = [&](const DungeonChaser& c) { return in_box(c, SEE_W, SEE_H); };
        auto fits = [&](const DungeonChaser& c, float wx, float wy) {
            if (enemy_flies(c.enemy_id))   // anywhere short of the hard border
                return map->wrap_axis == WRAP_X ? wy >= 0 && wy < MAP_HEIGHT * TILE_SIZE
                                                : wx >= 0 && wx < MAP_WIDTH  * TILE_SIZE;
            return can_occupy(map, wx - (HB_X1 + HB_X2) * 0.5f, wy - (HB_Y1 + HB_Y2) * 0.5f, tilemap_pixel_solid);
        };
        bool searched = false;   // one way searched for a frame (chase_aim)
        float pvx, pvy;
        player_vel(ow_track, wrap_dpx(pcx - ow_track.x), wrap_dpy(pcy - ow_track.y), pcx, pcy, dt, pvx, pvy);
        auto wrap_delta = [&](float x, float y, float& dx, float& dy) { dx = wrap_dpx(x); dy = wrap_dpy(y); };
        for (int ci = 0; ci < num_wild; ci++) {
            DungeonChaser& ch = wild[ci];
            if (!ch.active) continue;
            if (ch.shy > 0.0f) { ch.shy -= dt; continue; }   // just got away from it: it stands
            if (ch.chasing && !in_box(ch, LOSE_W, LOSE_H)) {   // lost you: it ambles where it stands
                ch.chasing = false;
                ch.ax = ch.x; ch.ay = ch.y;
            }
            float cdx = wrap_dpx(pcx - ch.x), cdy = wrap_dpy(pcy - ch.y);
            if (cdx * cdx + cdy * cdy < TRIGGER_DIST2) {
                // The one touched first, then up to two more of the wilds after you.
                ch.active = false;
                battle_queue_count = 0;
                battle_queue_idx   = 0;
                battle_queue_chaser_idx[0] = battle_queue_chaser_idx[1] = battle_queue_chaser_idx[2] = -1;
                auto enlist = [&](int i) {
                    DungeonChaser& o = wild[i];
                    o.active = false;
                    flash_entries[battle_queue_count] = { pcx - wrap_dpx(pcx - o.x), pcy - wrap_dpy(pcy - o.y), o.enemy_id, o.face };
                    battle_queue_chaser_idx[battle_queue_count] = i;
                    battle_queue[battle_queue_count++] = o.enemy_id;
                };
                enlist(ci);
                for (int pass = 0; pass < 2 && battle_queue_count < 3; pass++) {
                    int best = -1; float bd2 = 0.0f;
                    for (int cj = 0; cj < num_wild; cj++) {
                        const DungeonChaser& o = wild[cj];
                        if (!o.active || !o.chasing || !sees(o) || battle_queued(o.enemy_id)) continue;
                        float odx = wrap_dpx(pcx - o.x), ody = wrap_dpy(pcy - o.y), d2 = odx * odx + ody * ody;
                        if (best < 0 || d2 < bd2) { best = cj; bd2 = d2; }
                    }
                    if (best >= 0) enlist(best);
                }
                // Everyone else in sight steps back, so one fight does not chain into the next.
                for (int cj = 0; cj < num_wild; cj++)
                    if (wild[cj].active && sees(wild[cj])) wild[cj].active = false;
                flash_count      = battle_queue_count;
                pre_battle_timer = 0.0f;
                audio_play(SFX_BATTLE_START);
                return;
            }
            bool seen = chase_aim(ch, sees(ch), pcx, pcy, cdx, cdy, LOSE_W, LOSE_H, dt, &ow_chase_cache, &searched,
                                  [&](float x, float y) { return fits(ch, x, y); });
            chase_lead(ch, pvx, pvy, cdx, cdy);
            float sp = chase_tick(ch, seen, seen && chase_alerted(ch, wild, num_wild, wrap_delta), cdx, cdy, dt, fits);
            if (!ch.chasing || ch.aggro_timer > 0.0f) continue;
            float dx = ch.hx * sp * dt, dy = ch.hy * sp * dt;
            if (enemy_flies(ch.enemy_id)) {
                if (fits(ch, ch.x + dx, ch.y + dy)) { ch.x += dx; ch.y += dy; }
            } else {
                float fx = ch.x - (HB_X1 + HB_X2) * 0.5f, fy = ch.y - (HB_Y1 + HB_Y2) * 0.5f;
                move_feet(map, &fx, &fy, dx, dy, tilemap_pixel_solid);
                ch.x = fx + (HB_X1 + HB_X2) * 0.5f; ch.y = fy + (HB_Y1 + HB_Y2) * 0.5f;
            }
            ch.x = wrap_px(ch.x);
            ch.y = wrap_py(ch.y);
        }
    };
    // The world box draw_chaser covers for c, as it draws it: its mini (2 world
    // px an art px), its battle sheet shrunk, or the square; a pixel or two
    // over, for the hop and the hover, rather than short.
    auto chaser_box = [&](const DungeonChaser& c, float* x, float* y, float* w, float* h) {
        int id = c.enemy_id;
        float bw = 14.0f, bh = 14.0f, bottom = c.y + 7.0f, lift = 0.0f;
        if (id < 0 || id >= 100 || !mini_done[id] || (!minis_tex && !mini_big[id])) {
            if (const SheetFallback* fb = sheet_fallback(id)) {
                float k = fminf(1.0f, fminf(28.0f / fb->h, 48.0f / fb->w)) * 2.0f;
                bw = fb->w * k; bh = fb->h * k; lift = 2.0f;
            }
        } else {
            int cw = mini_big[id] ? mini_big_w[id] : 40, chh = mini_big[id] ? mini_big_h[id] : 28;
            bw = cw * 2.0f; bh = chh * 2.0f;
            lift = mini_hover(id) ? HOVER_UP * 2.0f : 2.0f;
        }
        *w = bw; *h = bh + lift;
        *x = c.x - bw * 0.5f; *y = bottom - bh - lift;
    };
    // Drawn over the map: the flashes and fade going in, the fade-in coming back.
    auto battle_veil_draw = [&](const Camera* c) {
        if (pre_battle_timer >= 0.0f) {
            int cur_step = (int)(pre_battle_timer / FLASH_STEP);
            float local_t = pre_battle_timer - cur_step * FLASH_STEP;
            for (int fi = 0; fi < flash_count; fi++) {
                const FlashEntry& fe = flash_entries[fi];
                if (fe.id >= 0 && fe.id < 100 && mini_done[fe.id]) {
                    // One with a mini flashes in it: solid white in its turn,
                    // as a fight's enemy flashes when hit; dim until then,
                    // itself after.
                    SDL_Texture* tex = mini_big[fe.id] ? mini_big[fe.id] : minis_tex;
                    DungeonChaser still = {};
                    still.x = fe.x; still.y = fe.y; still.enemy_id = fe.id; still.face = fe.face; still.pause = 1.0f;
                    if (fi > cur_step) SDL_SetTextureColorMod(tex, 110, 110, 110);
                    draw_chaser(c, still, fi == cur_step && local_t < FLASH_ON);
                    SDL_SetTextureColorMod(tex, 255, 255, 255);
                    continue;
                }
                SDL_Rect cr = chaser_rect(c, fe.x, fe.y);
                if (fi == cur_step && local_t < FLASH_ON) {
                    // Currently flashing — bright yellow
                    fc_draw_color(plat.renderer, 255, 220, 50, 255);
                    SDL_RenderFillRect(plat.renderer, &cr);
                    fc_draw_color(plat.renderer, 255, 255, 255, 255);
                    SDL_RenderDrawRect(plat.renderer, &cr);
                } else if (fi > cur_step) {
                    // Not yet reached — shown dim
                    fc_draw_color(plat.renderer, 80, 20, 20, 255);
                    SDL_RenderFillRect(plat.renderer, &cr);
                    fc_draw_color(plat.renderer, 120, 40, 40, 255);
                    SDL_RenderDrawRect(plat.renderer, &cr);
                } else {
                    // Flashed already: back to its own red, there until the wipe.
                    fc_draw_color(plat.renderer, 200, 30, 30, 255);
                    SDL_RenderFillRect(plat.renderer, &cr);
                    fc_draw_color(plat.renderer, 255, 80, 80, 255);
                    SDL_RenderDrawRect(plat.renderer, &cr);
                }
            }
            // After the flashes: the whole screen blinks white, the old
            // encounter flash, then black stripes slide in from alternate
            // sides a tile at a time until nothing is left.
            float flash_end = flash_count * FLASH_STEP;
            if (pre_battle_timer >= flash_end) {
                float t = pre_battle_timer - flash_end;
                if (t < HOLD) {
                    if ((int)(t / 0.04f) % 2 == 0) {
                        SDL_SetRenderDrawBlendMode(plat.renderer, SDL_BLENDMODE_BLEND);
                        fc_draw_color(plat.renderer, 255, 255, 255, 170);
                        SDL_Rect r = { 0, 0, 640, 480 };
                        SDL_RenderFillRect(plat.renderer, &r);
                        SDL_SetRenderDrawBlendMode(plat.renderer, SDL_BLENDMODE_NONE);
                    }
                } else {
                    float k = (t - HOLD) / FADE;
                    int cols = (int)(nes_steps(k > 1.0f ? 1.0f : k, 10) * 20.0f + 0.5f);  // of 20 32px tiles
                    fc_draw_color(plat.renderer, 0, 0, 0, 255);
                    for (int row = 0; row < 30; row++) {          // 16px stripes
                        int w = cols * 32;
                        SDL_Rect r = { row % 2 ? 640 - w : 0, row * 16, w, 16 };
                        SDL_RenderFillRect(plat.renderer, &r);
                    }
                }
            }
        }
        // Back from a fight: the map steps up out of black.
        if (post_battle_t > 0.6f) veil((post_battle_t - 0.6f) / 0.4f);
    };

    while (running)
    {
        double dt_d = time_delta_seconds();
        if (dt_d > 0.05) dt_d = 0.05; // cap at 50 ms — prevents big jumps on stalled frames
        float dt = (float)dt_d;
        room_swap = false;
        if (room_t >= 0.0f) {
            room_swap = room_t < BATTLE_FADE_T && room_t + dt >= BATTLE_FADE_T;
            room_t += dt;
            if (room_t >= 2.0f * BATTLE_FADE_T) room_t = -1.0f;
        }

        input_begin_frame(&in);

        SDL_Event e;
        bool want_feedback = false;
        while (SDL_PollEvent(&e)) {
            input_handle_event(&in, &e);
            if (feedback_wanted(&e)) want_feedback = true;
        }
        if (want_feedback) input_consume(&in, SDL_SCANCODE_S);   // Ctrl+S takes no step
        if (in.quit) running = false;
        // Block shortcuts as well as movement from the morning door fade
        // through dawn. INTRO_DAWN begins on the first outdoor update.
        const bool leaving_home = intro_stage() == INTRO_MORNING &&
            (state == STATE_OVERWORLD || (state == STATE_INTERIOR && iplayer.at_exit && room_t >= 0.0f));
        if (leaving_home || intro_stage() == INTRO_DAWN)
            in = Input{};   // held keys need a fresh press after the jingle

        if (input_down(&in, SDL_SCANCODE_ESCAPE)) {
            esc_hold_time += dt;
            if (esc_hold_time >= 3.f) running = false;
        } else {
            esc_hold_time = 0.f;
        }

        // Bound before any state draws, so the RenderClear each of them opens
        // with clears the frame rather than the window. Sized here too, since
        // the window is resizable and F11 changes it out from under us.
        if (can_target) {
            int fs = frame_scale_for(plat.renderer, LOGICAL_W, LOGICAL_H);
            if (fs != frame_scale || !frame_tex) {
                if (frame_tex) SDL_DestroyTexture(frame_tex);
                frame_tex = SDL_CreateTexture(plat.renderer, SDL_PIXELFORMAT_RGBA8888,
                                              SDL_TEXTUREACCESS_TARGET,
                                              LOGICAL_W * fs, LOGICAL_H * fs);
                if (frame_tex) SDL_SetTextureBlendMode(frame_tex, SDL_BLENDMODE_NONE);
                frame_scale = fs;
            }
        }
        if (frame_tex) {
            SDL_SetRenderTarget(plat.renderer, frame_tex);
            // Explicit: binding a target resets the logical size, and this is
            // what makes the scale inside the frame exactly frame_scale.
            SDL_RenderSetLogicalSize(plat.renderer, LOGICAL_W, LOGICAL_H);
        }

        if (debug && input_pressed(&in, SDL_SCANCODE_F1))
            dbg_readout = !dbg_readout;

        if (input_pressed(&in, SDL_SCANCODE_F11)) {
            Uint32 flags = SDL_GetWindowFlags(plat.window);
            SDL_SetWindowFullscreen(plat.window,
                (flags & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
            settings()->fullscreen = (flags & SDL_WINDOW_FULLSCREEN_DESKTOP) ? 0 : 1;
            settings_save();
        }

        // ── Debug menu toggle / navigation ───────────────────────────────────
        if (debug && input_pressed(&in, SDL_SCANCODE_F2)) {
            dbg_open = !dbg_open;
            dbg_sel  = 0;
            dbg_poi_open = false;
        }
        if (dbg_open && dbg_poi_open) {
            // Row 14's list: W/S or the arrows pick, Z goes there, X or ESC folds it up.
            if (input_pressed(&in, SDL_SCANCODE_W) || input_pressed(&in, SDL_SCANCODE_UP))   dbg_poi = (dbg_poi + POI_COUNT - 1) % POI_COUNT;
            if (input_pressed(&in, SDL_SCANCODE_S) || input_pressed(&in, SDL_SCANCODE_DOWN)) dbg_poi = (dbg_poi + 1) % POI_COUNT;
            if (input_pressed(&in, SDL_SCANCODE_X) || input_pressed(&in, SDL_SCANCODE_ESCAPE)) dbg_poi_open = false;
            const PoiPlacement& p = map->pois[dbg_poi];
            if ((input_pressed(&in, SDL_SCANCODE_RETURN) || input_pressed(&in, SDL_SCANCODE_Z)) && p.laid) {
                int bx, by;
                if (poi_arrival(map, dbg_poi, &bx, &by)) {
                    ow.x = bx * TILE_SIZE + TILE_SIZE * 0.5f - (HB_X1 + HB_X2) * 0.5f;
                    ow.y = by * TILE_SIZE + TILE_SIZE * 0.5f - (HB_Y1 + HB_Y2) * 0.5f;
                    player.at_sea = 0;
                    chase_test = false;
                    state = STATE_OVERWORLD;
                    dbg_open = dbg_poi_open = false;
                }
            }
        } else if (dbg_open) {
            // W/S up and down a column, wrapping; A/D across to the other
            // column, on the same line or its last. Q/E step the selected
            // row's value back and on, or flip it if it is on/off.
            {
                int pos   = dbg_pos(dbg_sel);
                int right = pos >= DBG_PLAYER_AT;
                int first = right ? DBG_PLAYER_AT : 0;
                int len   = right ? DBG_ROW_COUNT - DBG_PLAYER_AT : DBG_PLAYER_AT;
                int line  = pos - first;
                if (input_pressed(&in, SDL_SCANCODE_W)) line = (line + len - 1) % len;
                if (input_pressed(&in, SDL_SCANCODE_S)) line = (line + 1) % len;
                if (input_pressed(&in, SDL_SCANCODE_A) || input_pressed(&in, SDL_SCANCODE_D)) {
                    right = !right;
                    first = right ? DBG_PLAYER_AT : 0;
                    len   = right ? DBG_ROW_COUNT - DBG_PLAYER_AT : DBG_PLAYER_AT;
                    if (line >= len) line = len - 1;
                }
                dbg_sel = DBG_ORDER[first + line];
            }
            int  dbg_step   = input_pressed(&in, SDL_SCANCODE_E) - input_pressed(&in, SDL_SCANCODE_Q);
            bool dbg_toggle = input_pressed(&in, SDL_SCANCODE_E) || input_pressed(&in, SDL_SCANCODE_Q);

            if (dbg_sel == 0) {
                int was = dbg_target;
                dbg_target = (dbg_target + dbg_step + DBG_TARGET_COUNT) % DBG_TARGET_COUNT;
                // A different target is a different tour. Carrying the position
                // over would start the Dravium caves at the third one purely
                // because that is where the Kharvite tour had got to.
                if (dbg_target != was) dbg_tour = -1;
            }

            // Weapon: applied straight to the player so the change is visible
            // immediately — it drives both battle damage and the overworld tool
            // cooldown, with no confirm step to forget.
            // Row 8 does the same for the ore it is made of.
            {
                int step = dbg_step;
                if (dbg_sel == 5 && step) {
                    // Debug hands over the weapon outright: owned from here on.
                    player.equipped = (WeaponType)(((int)player.equipped + step + WEAPON_COUNT) % WEAPON_COUNT);
                    player.owned[player.equipped] = true;
                }
                Weapon& eq = equipped_weapon(&player);
                if (dbg_sel == 8)
                    eq.material = (Material)(((int)eq.material + step + MAT_COUNT) % MAT_COUNT);
                // Row 11: the story, as far as a stage (its beaten bits set to there)
                if (dbg_sel == 11 && step)
                    story_set_stage((StoryStage)((story_stage() + step + STORY_STAGE_COUNT) % STORY_STAGE_COUNT));
                if (dbg_sel == 12 && step)   // the sites, the hall, the worm's village, the lighthouse, the bat's tree, the wharf's tip, the starter cave and graveyard
                    dbg_story_go = (dbg_story_go + step + STORY_BOSS_COUNT + 7) % (STORY_BOSS_COUNT + 7);
            }

            bool dbg_confirm = input_pressed(&in, SDL_SCANCODE_RETURN) ||
                               input_pressed(&in, SDL_SCANCODE_Z);
            bool dbg_flip    = dbg_confirm || dbg_toggle;   // the on/off rows take either

            if (dbg_sel == 1 && dbg_confirm) {
                // Step to the NEXT place answering the target, not the nearest:
                // pressing this repeatedly walks every one of them in turn,
                // which is how you find out where they all are. Array order, so
                // press number three always lands on the same cave.
                //
                // The menu deliberately stays open. Touring is the point, and
                // an F2 between every hop is three keys where one will do; the
                // world still draws around the panel, and the minimap (M) is
                // the thing you are reading anyway.
                int n = dbg_target_list(dbg_target, dbg_list, MAX_DUNGEON_ENTRANCES);
                if (n > 0) {
                    // Modulo, not ++: the gen thread is still appending
                    // entrances early on, so the list can grow or shrink under
                    // a tour already in progress.
                    dbg_tour = (dbg_tour + 1) % n;
                    // Feet in the middle of the entrance tile, the same way the
                    // spawn-door placement above does it. Landing the sprite
                    // origin on the tile instead puts the feet a tile south of
                    // the mouth, which is far enough off that the entrance
                    // prompt never appears and a key press mines the rock in
                    // front of you rather than taking you in.
                    const DungeonEntrance& e = map->dungeon_entrances[dbg_list[dbg_tour]];
                    ow.x  = e.x * TILE_SIZE + TILE_SIZE * 0.5f - (HB_X1 + HB_X2) * 0.5f;
                    ow.y  = e.y * TILE_SIZE + TILE_SIZE * 0.5f - (HB_Y1 + HB_Y2) * 0.5f;
                    state = STATE_OVERWORLD;
                }
            }

            if (dbg_sel == 14 && dbg_confirm) dbg_poi_open = true;

            // Row 12: to a story place -- three tiles south of a boss's site, or
            // two below the coastal town's hall door -- so it is in view, not
            // underfoot.
            if (dbg_sel == 12 && dbg_confirm) {
                int tx = -1, ty = -1;
                if (dbg_story_go < STORY_BOSS_COUNT) {
                    tx = map->boss_sites[dbg_story_go].x; ty = map->boss_sites[dbg_story_go].y + 3;
                } else if (dbg_story_go == STORY_BOSS_COUNT) {
                    if (map->towns[1].x >= 0) { tx = map->towns[1].x + TOWN1_HALL_DOOR_X; ty = map->towns[1].y + TOWN1_HALL_DOOR_Y + 2; }
                } else if (dbg_story_go == STORY_BOSS_COUNT + 1) {
                    if (map->num_villages > 0) {   // the worm's village (village 0 without one): the street's lower row, a step from the speaker
                        int v = story_worm_village(map);
                        story_village_npc_tile(map, v >= 0 ? v : 0, &tx, &ty); ty += 1;
                    }
                } else if (dbg_story_go == STORY_BOSS_COUNT + 2) {
                    if (map->lighthouse_door >= 0)   // onto the lighthouse's door foot: it takes you in
                        { tx = map->doors[map->lighthouse_door].x; ty = map->doors[map->lighthouse_door].y; }
                } else if (dbg_story_go == STORY_BOSS_COUNT + 3) {
                    if (int t = story_quest_tree(map); t >= 0) { tx = map->dungeon_entrances[t].x; ty = map->dungeon_entrances[t].y + 2; }
                } else if (dbg_story_go == STORY_BOSS_COUNT + 5) {   // two below the starter cave's hole
                    tx = DNG_FIXED_CAVE_X; ty = DNG_FIXED_CAVE_Y + 2;
                } else if (dbg_story_go == STORY_BOSS_COUNT + 6) {   // two below the starting graveyard's way in
                    tx = DNG_FIXED_GRAVE_X; ty = DNG_FIXED_GRAVE_Y + 2;
                } else {
                    if (map->wharf_tip.x >= 0) { tx = map->wharf_tip.x; ty = map->wharf_tip.y; }
                }
                if (tx >= 0) {
                    ow.x  = tx * TILE_SIZE + TILE_SIZE * 0.5f - (HB_X1 + HB_X2) * 0.5f;
                    ow.y  = ty * TILE_SIZE + TILE_SIZE * 0.5f - (HB_Y1 + HB_Y2) * 0.5f;
                    state = STATE_OVERWORLD;
                    dbg_open = false;
                }
            }

            if (dbg_sel == 2 && dbg_confirm) {
                // Regenerate the entire overworld with a new seed
                rebuild_world((unsigned int)SDL_GetTicks());
                ow.x = (MAP_WIDTH  / 2.0f) * TILE_SIZE;
                ow.y = (MAP_HEIGHT / 2.0f) * TILE_SIZE;
                state    = STATE_OVERWORLD;
                dbg_open = false;
            }

            // Row 13: into the chase test room, from outside (or afresh from in it).
            if (dbg_sel == 13 && dbg_confirm && (state == STATE_OVERWORLD || chase_test)) {
                enter_chase_test();
                dbg_open = false;
            }

            if (dbg_sel == 3 && dbg_flip)
                dbg_noclip = !dbg_noclip;

            if (dbg_sel == 4 && dbg_flip)
                dbg_show_all = !dbg_show_all;

            if (dbg_sel == 6 && dbg_flip)
                dbg_grid = !dbg_grid;

            // Row 7: stand three tiles short of the seam, on the nearest
            // walkable tile to the middle of it, so the crossing can be tried
            // in seconds. The seam is the far edge of the wrap axis.
            // Row 9: ten of every material, and every book and special part,
            // to try every recipe. Never the raft (making it is the opening)
            // nor crafted equipment (its ingredients are here to make it).
            if (dbg_sel == 9 && dbg_confirm)
                for (int it = 0; it < ITEM_COUNT; it++) {
                    if (item_is_material((Item)it))      item_slot(&player, (Item)it) = ITEM_MAX;   // the most of every material (user: that is what GIVE ALL means)
                    else if ((item_is_book((Item)it) || (it >= ITEM_OLD_SPEARHEAD && it <= ITEM_REAPERS_EDGE)) && item_count(&player, (Item)it) == 0)   // made things are made
                        item_slot(&player, (Item)it) = 1;
                }

            // Row 10: every weapon held, as good as it gets -- the best ore,
            // FASTER and MORE SHOTS at their tops.
            if (dbg_sel == 10 && dbg_confirm)
                for (int w = 0; w < WEAPON_COUNT; w++) {
                    if (!player.owned[w]) continue;
                    player.arsenal[w].material = (Material)(MAT_COUNT - 1);
                    player.arsenal[w].oil      = WEAPON_OIL_MAX;
                    player.arsenal[w].echo     = WEAPON_ECHO_MAX;
                }

            if (dbg_sel == 7 && dbg_confirm && state == STATE_OVERWORLD) {
                int sx = MAP_WIDTH / 2, sy = MAP_HEIGHT / 2;
                if (map->wrap_axis == WRAP_X) sx = MAP_WIDTH  - 4;
                else                          sy = MAP_HEIGHT - 4;
                for (int d = 0; d < MAP_WIDTH / 2; d++) {
                    int ax = sx, ay = sy;
                    if (map->wrap_axis == WRAP_X) ay = MAP_HEIGHT / 2 + ((d & 1) ? d / 2 : -(d / 2));
                    else                          ax = MAP_WIDTH  / 2 + ((d & 1) ? d / 2 : -(d / 2));
                    if (!tilemap_is_walkable(map, ax, ay)) continue;
                    ow.x = ax * TILE_SIZE + TILE_SIZE * 0.5f - (HB_X1 + HB_X2) * 0.5f;
                    ow.y = ay * TILE_SIZE + TILE_SIZE * 0.5f - (HB_Y1 + HB_Y2) * 0.5f;
                    break;
                }
                dbg_open = false;
            }

            if (input_pressed(&in, SDL_SCANCODE_ESCAPE))
                dbg_open = false;
        }

        // Whatever was gained since last frame now counts as found; the first
        // frame only takes stock, so what the game started with is not.
        items_note_gains(&player, item_last, !items_primed);
        items_primed = true;

        // ── The TAB menu (src/game_menu.cpp) ──────────────────────────────────
        // Opens anywhere but the title; in a battle it pauses the fight. Handled before anything else reads a key, so while it is open
        // the world sees none: game_in below is blank, and each raw key that
        // reaches into the world (zoom, map, leaving a room or dungeon, the
        // battle list) checks menu.open itself.
        {
            bool menu_ok  = state != STATE_TITLE && !dlg_text && dlg_list < 0;   // nor under the speech box
            // Pursuit remains available to future item restrictions.
            menu.chased = state == STATE_BATTLE;
            menu.save_block = debug ? "NOT IN DEBUG" : state == STATE_BATTLE ? "NOT IN A FIGHT" : nullptr;
            if (state == STATE_DUNGEON)
                for (int ci = 0; ci < num_chasers; ci++)
                    if (chasers[ci].active && chasers[ci].chasing) menu.chased = true;
            // In a fight the charm ends it with no winner (not the intro's, nor a trial).
            menu.escape_block = state == STATE_BATTLE ? (battle_scene && battle_scene->can_escape() ? nullptr : "NOT IN THIS FIGHT")
                : state != STATE_DUNGEON || !dng_arrival_valid ? "ONLY IN A DUNGEON"
                : pre_battle_timer >= 0.0f ? "BATTLE IS STARTING"
                : room_t >= 0.0f ? "TRANSITION IN PROGRESS" : nullptr;
            // The raft stays on while it holds you up: off over water, you would sink.
            // Any corner of the feet in water counts: the box would be wedged.
            {
                bool wet = ow.sailing;
                const bool lava_ok = item_count(&player, ITEM_LAVA_CHARM) > 0;   // the void holds a raft up too
                for (int k = 0; k < 4 && !wet; k++) {
                    float cx = ow.x + ((k & 1) ? HB_X2 : HB_X1), cy = ow.y + ((k & 2) ? HB_Y2 : HB_Y1);
                    wet = tilemap_pixel_water(map, cx, cy) || (lava_ok && tilemap_pixel_void(map, cx, cy));
                }
                menu.raft_block = state == STATE_OVERWORLD && !player.at_sea && wet ? "CAN'T WHILE ON WATER" : nullptr;
                // The bike neither comes out nor goes away on water or in a fight.
                menu.bike_block = state == STATE_BATTLE ? "NOT IN A FIGHT" : menu.raft_block;
            }
            menu.healing_block = state == STATE_BATTLE ? "EXPLORATION ONLY"
                : pre_battle_timer >= 0.0f ? "BATTLE IS STARTING"
                : room_t >= 0.0f ? "TRANSITION IN PROGRESS" : nullptr;
            bool was_open = menu.open;
            if (input_pressed(&in, SDL_SCANCODE_TAB) && !dbg_open && menu_ok) game_menu_toggle(&menu);
            else if (menu.open && menu_ok) game_menu_update(&menu, &player, &in, dt);
            if (menu.escape_request) {
                menu.escape_request = false;
                if (state == STATE_BATTLE) {
                    // The fight ends ESCAPED; the way back is the post-battle's.
                    if (!menu.escape_block && item_count(&player, ITEM_ESCAPE_CHARM) > 0 &&
                        battle_scene && battle_scene->request_escape()) {
                        menu.open = false;
                    } else game_menu_say(&menu, menu.escape_block ? menu.escape_block : "CANNOT ESCAPE");
                } else if (!menu.escape_block && item_count(&player, ITEM_ESCAPE_CHARM) > 0 &&
                    dungeon_escape_to(&dplayer, &player, &dmap, dng_arrival_x, dng_arrival_y)) {
                    menu.open = false;
                    map_open = false;
                    room_armed = false;
                    post_battle_t = 1.0f;
                    for (int ci = 0; ci < num_chasers; ci++) {
                        auto& ch = chasers[ci];
                        ch.chasing = false;
                        ch.aggro_timer = 0;
                        ch.ax = ch.x; ch.ay = ch.y;
                        ch.hx = ch.hy = ch.poll = 0;
                    }
                    camera_follow(&cam, dplayer.x, dplayer.y, (float)player.width, (float)player.height);
                    dungeon_frame_camera(&dmap, &cam);
                } else game_menu_say(&menu, menu.escape_block ? menu.escape_block : "CANNOT RETURN HERE");
            }
            // SAVE. The overworld spot is right wherever the player is: it
            // does not move while they are in a house or a dungeon, so a save
            // made inside loads outside that door, or at that dungeon's mouth.
            if (menu.save_request && intro_active()) {   // the night isn't saved: it plays through once
                menu.save_request = false;
                game_menu_say(&menu, "NOT NOW");
            }
            if (menu.save_request) {
                menu.save_request = false;
                // Behind an island is a state, and a save keeps only the place:
                // saved there, they load outside it rather than on its top.
                float save_y = ow.y + tilemap_behind_safe_y(ow.x + HB_X1, ow.x + HB_X2, ow.y + HB_Y2);
                bool ok = save_write(map_seed, ow.x, save_y, player, explored);
                has_save = has_save || ok;
                game_menu_say(&menu, ok ? "SAVED" : "COULD NOT SAVE");
            }
            // The key that closed it (Z on CLOSE) is still held next frame;
            // without this it would swing at whatever stands in front.
            if (was_open && !menu.open) {
                input_consume(&in, SDL_SCANCODE_RETURN);
                input_consume(&in, SDL_SCANCODE_Z);
                input_consume(&in, SDL_SCANCODE_SPACE);
                if (state == STATE_BATTLE && battle_scene) battle_scene->sync_weapon();
            }
        }

        // ── The speech box ────────────────────────────────────────────────────
        // Z while it types shows the part whole; stopped, Z goes on; at the
        // end, Z closes it. The key is spent so nothing below acts on it (the
        // prompt that opened it would reopen it).
        if (dlg_text) dlg_t += dt;
        bool dlg_ok = input_pressed(&in, SDL_SCANCODE_Z) || input_pressed(&in, SDL_SCANCODE_RETURN) ||
                      input_pressed(&in, SDL_SCANCODE_SPACE);
        if(topic_active && (input_pressed(&in,SDL_SCANCODE_ESCAPE)||input_pressed(&in,SDL_SCANCODE_X))) {
            topic_active=false;dlg_text=nullptr;dlg_choice_n=0;dlg_after=nullptr;
            story_npc_resume(topic_npc);
            input_consume(&in,SDL_SCANCODE_ESCAPE);input_consume(&in,SDL_SCANCODE_X);
        }
        else if (dlg_text && dlg_choice_n && dlg_state == SPEECH_END) {
            if (input_pressed(&in, SDL_SCANCODE_UP)   || input_pressed(&in, SDL_SCANCODE_W)) dlg_choice = (dlg_choice + dlg_choice_n - 1) % dlg_choice_n;
            if (input_pressed(&in, SDL_SCANCODE_DOWN) || input_pressed(&in, SDL_SCANCODE_S)) dlg_choice = (dlg_choice + 1) % dlg_choice_n;
            bool leave = input_pressed(&in, SDL_SCANCODE_X);
            if (dlg_ok || leave) {
                int pick = leave ? dlg_choice_n - 1 : dlg_choice;
                dlg_text = nullptr; dlg_choice_n = 0;
                auto picked = dlg_pick;   // a copy: the pick may ask() again and replace it
                picked(pick);             // may say() or open the shop
            }
            input_consume(&in, SDL_SCANCODE_Z);
            input_consume(&in, SDL_SCANCODE_RETURN);
            input_consume(&in, SDL_SCANCODE_SPACE);
            input_consume(&in, SDL_SCANCODE_X);
        }
        else if (dlg_text && dlg_ok) {
            if (dlg_state == SPEECH_TYPING)    dlg_t = 1e9f;
            else if (dlg_state == SPEECH_WAIT) { dlg_part++; dlg_t = 0.0f; dlg_state = SPEECH_TYPING; }
            else {
                dlg_text = nullptr; dlg_icon_n = 0;
                auto after=std::move(dlg_after);dlg_after=nullptr;
                if(after)after();
            }
            input_consume(&in, SDL_SCANCODE_Z);
            input_consume(&in, SDL_SCANCODE_RETURN);
            input_consume(&in, SDL_SCANCODE_SPACE);
        }
        // The debug dialogue list, under the speech box: up/down, Z shows
        // one, ESC or X closes (spent, or ESC would leave the room too).
        else if (dlg_list >= 0 && !dlg_text) {
            int n = story_dialogue_count();
            if (input_pressed(&in, SDL_SCANCODE_UP)   || input_pressed(&in, SDL_SCANCODE_W)) dlg_list = (dlg_list + n - 1) % n;
            if (input_pressed(&in, SDL_SCANCODE_DOWN) || input_pressed(&in, SDL_SCANCODE_S)) dlg_list = (dlg_list + 1) % n;
            if (input_pressed(&in, SDL_SCANCODE_Z) || input_pressed(&in, SDL_SCANCODE_RETURN) ||
                input_pressed(&in, SDL_SCANCODE_SPACE)) {
                const char* lbl;
                bool strike;
                const char* t = story_dialogue(dlg_list, dlg_where, &lbl, &strike);
                say(t, strike);
            }
            if (input_pressed(&in, SDL_SCANCODE_ESCAPE) || input_pressed(&in, SDL_SCANCODE_X) || state != STATE_INTERIOR)
                dlg_list = -1;
            input_consume(&in, SDL_SCANCODE_Z);
            input_consume(&in, SDL_SCANCODE_RETURN);
            input_consume(&in, SDL_SCANCODE_SPACE);
            input_consume(&in, SDL_SCANCODE_ESCAPE);
            input_consume(&in, SDL_SCANCODE_X);
        }

        // A pattern review (--battle ID): into that fight as soon as the game is up.
        if (preview_battle >= 0 && preview_battle < ENEMY_COUNT && state != STATE_TITLE && state != STATE_BATTLE) {
            delete battle_scene;
            battle_scene = new BattleScene(&player, preview_battle);
            if (preview_intro) battle_scene->set_intro();
            state_after_battle = state;
            state = STATE_BATTLE;
            audio_play(SFX_BATTLE_START);
            preview_battle = -1;
        }

        // ── Battle test list (F3) ─────────────────────────────────────────────
        if (debug && input_pressed(&in, SDL_SCANCODE_F3) && !dbg_open && !menu.open && state != STATE_BATTLE)
            battle_list_open = !battle_list_open;

        // The list runs easiest to hardest (the user): by tier, and within a
        // tier by id -- the same order the EXP climbs in (enemy_defeat_exp).
        // Its number is that rank, not the id. Filtered by what's typed:
        // letters match anywhere in the name, a number matches the rank (its
        // digits from the start).
        static int battle_order[ENEMY_COUNT], battle_rank[ENEMY_COUNT];
        static bool battle_ordered = false;
        if (!battle_ordered) {
            battle_ordered = true;
            int n = 0;
            for (int t = T_UNSET; t <= T_BOSS3; t++)
                for (int e = 0; e < ENEMY_COUNT; e++)
                    if (enemy_tier(e) == t) { battle_rank[e] = n; battle_order[n++] = e; }
        }
        int battle_hits[ENEMY_COUNT], battle_n = 0;
        for (int r = 0; r < ENEMY_COUNT; r++) {
            int e = battle_order[r];
            char id[8];
            SDL_snprintf(id, sizeof(id), "%02d", r);
            bool digits = battle_query[0] >= '0' && battle_query[0] <= '9';
            bool hit = digits ? (SDL_strncmp(id, battle_query, SDL_strlen(battle_query)) == 0 ||
                                 SDL_atoi(battle_query) == r)
                              : SDL_strstr(ENEMY_NAMES[e], battle_query) != nullptr;
            if (hit) battle_hits[battle_n++] = e;
        }
        if (battle_list_sel >= battle_n) battle_list_sel = battle_n > 0 ? battle_n - 1 : 0;

        if (battle_list_open) {
            // Typing: A-Z, 0-9, space, - and ' (names like COME-AT-A-BODY,
            // GRAND'GOULE); backspace takes one off. Enter fights.
            size_t ql = SDL_strlen(battle_query);
            auto type = [&](char c) {
                if (ql + 1 < sizeof(battle_query)) { battle_query[ql++] = c; battle_query[ql] = 0; battle_list_sel = 0; }
            };
            for (int k = 0; k < 26; k++)
                if (input_pressed(&in, (SDL_Scancode)(SDL_SCANCODE_A + k))) type((char)('A' + k));
            for (int k = 0; k < 10; k++)   // SDL lists 1..9 then 0
                if (input_pressed(&in, (SDL_Scancode)(SDL_SCANCODE_1 + k))) type((char)(k == 9 ? '0' : '1' + k));
            if (input_pressed(&in, SDL_SCANCODE_SPACE))      type(' ');
            if (input_pressed(&in, SDL_SCANCODE_MINUS))      type('-');
            if (input_pressed(&in, SDL_SCANCODE_APOSTROPHE)) type('\'');
            if (input_pressed(&in, SDL_SCANCODE_BACKSPACE) && ql > 0) { battle_query[--ql] = 0; battle_list_sel = 0; }

            if (battle_n > 0) {
                if (input_pressed(&in, SDL_SCANCODE_UP))
                    battle_list_sel = (battle_list_sel + battle_n - 1) % battle_n;
                if (input_pressed(&in, SDL_SCANCODE_DOWN))
                    battle_list_sel = (battle_list_sel + 1) % battle_n;
                if (input_pressed(&in, SDL_SCANCODE_RETURN)) {
                    delete battle_scene;
                    battle_scene = new BattleScene(&player, battle_hits[battle_list_sel]);
                    state = STATE_BATTLE;
                    audio_play(SFX_BATTLE_START);
                    battle_list_open = false;
                }
            }
            if (input_pressed(&in, SDL_SCANCODE_ESCAPE)) {
                if (ql > 0) { battle_query[0] = 0; battle_list_sel = 0; }   // first clears the search
                else battle_list_open = false;
            }
        }

        // ── Difficulty run (F4) ───────────────────────────────────────────────
        // The enemies in the sheet's order, each a timed trial that can't be
        // lost; the menu picks where to start (the first not yet logged by
        // today's pass), the direction and a warm-up against Skvader.
        // trial_seq(i): the run's i-th enemy, forward or reversed.
        auto trial_seq = [&](int i) { return trial_ids[trial_reverse ? trial_n - 1 - i : i]; };
        auto trial_resume = [&]() {
            playtest_run_label(trial_run, sizeof(trial_run), trial_reverse, trial_check);
            trial_start = 0;
            while (trial_start < trial_n && playtest_logged(trial_run, trial_seq(trial_start))) trial_start++;
            if (trial_start >= trial_n) trial_start = 0;
        };
        // The run's enemies: the whole sheet, or (check only) the ones to recheck.
        auto trial_load = [&]() {
            trial_n = playtest_order(trial_ids, ENEMY_COUNT);
            if (trial_check) trial_n = playtest_recheck(trial_ids, trial_n);
            trial_resume();
        };
        auto trial_fight = [&](int id) {
            delete battle_scene;
            battle_scene = new BattleScene(&player, id);
            battle_scene->set_trial(TRIAL_DRAIN_SECS, playtest_gear(id));
            state = STATE_BATTLE;
            audio_play(SFX_BATTLE_START);
        };
        if (debug && input_pressed(&in, SDL_SCANCODE_F4) && !dbg_open && !menu.open && !battle_list_open && state != STATE_BATTLE) {
            trial_open = !trial_open;
            if (trial_open) trial_load();
        }
        if (trial_open && input_pressed(&in, SDL_SCANCODE_C)) { trial_check = !trial_check; trial_load(); }
        if (trial_open && trial_n > 0) {
            if (input_pressed(&in, SDL_SCANCODE_LEFT))  trial_start = (trial_start + trial_n - 1) % trial_n;
            if (input_pressed(&in, SDL_SCANCODE_RIGHT)) trial_start = (trial_start + 1) % trial_n;
            // Up/down: a whole tier at a time, to the first enemy of the next or this/previous one.
            auto tier_at = [&](int i) { return enemy_tier(trial_seq(i)); };
            if (input_pressed(&in, SDL_SCANCODE_DOWN)) {
                int t = tier_at(trial_start);
                while (trial_start + 1 < trial_n && tier_at(trial_start) == t) trial_start++;
            }
            if (input_pressed(&in, SDL_SCANCODE_UP)) {
                if (trial_start > 0 && tier_at(trial_start - 1) != tier_at(trial_start)) trial_start--;
                int t = tier_at(trial_start);
                while (trial_start > 0 && tier_at(trial_start - 1) == t) trial_start--;
            }
            if (input_pressed(&in, SDL_SCANCODE_R)) { trial_reverse = !trial_reverse; trial_resume(); }
            if (input_pressed(&in, SDL_SCANCODE_W)) trial_warmup = !trial_warmup;
            if (input_pressed(&in, SDL_SCANCODE_RETURN)) {
                trial_open    = false;
                trial_running = true;
                trial_return  = state;
                trial_pos     = trial_warmup ? -1 : trial_start;   // -1: the warm-up, then trial_start
                trial_fight(trial_pos < 0 ? 0 : trial_seq(trial_pos));
            }
        }
        if (trial_open && input_pressed(&in, SDL_SCANCODE_ESCAPE)) trial_open = false;

        // Advance simulation only while no modal UI is open. UI animations
        // and dialogue typing continue to use dt independently.
        if (!actors_paused()) {
            if ((state == STATE_OVERWORLD || state == STATE_DUNGEON || state == STATE_INTERIOR) &&
                room_t < 0.0f && pre_battle_timer < 0.0f && post_battle_t <= 0.0f)
                player_poison_tick(&player, dt);
            world_advance(dt);
            story_npcs_idle();   // the talk is over: shopkeepers face forward
            if (post_battle_t > 0.0f) post_battle_t -= dt;
            drown_t += dt;
            if (state == STATE_DUNGEON && dmap.type == DUNGEON_ENT_OASIS) {
                if (dungeon_breathing(&dmap, &dplayer)) oxygen = SDL_min(1.0f, oxygen + dt * 1.5f);
                else oxygen = SDL_max(0.0f, oxygen - dt / 16.0f);
                if (oxygen > 0.0f) oxy_hurt_t = 0.0f;
                else if ((oxy_hurt_t += dt) >= 2.0f) {
                    oxy_hurt_t -= 2.0f;
                    player.stats.hp = SDL_max(1, player.stats.hp - HP_PER_BAR);
                    drown_t = 0.0f;
                }
            }
            tilemap_update(dt);
        }

        // Block input as well as actor updates while modal UI is open.
        Input in_blank = {0};
        const Input* game_in = (actors_paused() || room_t >= 0.0f || intro_holds_player())   // asleep on the night, the morning after: still
                                ? &in_blank : &in;
        // The note read and its box gone, the hand rising: he stands looking
        // north, out to sea (the user) -- not while the note is still up.
        if (intro_active() && (intro_stage() == INTRO_READ || intro_stage() == INTRO_EMERGE) && !actors_paused())
            player.facing = FACE_UP;
        // Standing on a door, stair or entrance: called every frame the player
        // is on one. Stepping onto it starts the fade, and this is true once
        // the screen is black -- the caller changes rooms then. The player
        // stands still meanwhile, so they are still on it.
        bool on_room = false;
        auto room_taken = [&](Sfx going) {
            on_room = true;
            if (room_t < 0.0f && room_armed) {
                room_armed = false;
                room_t = 0.0f;
                audio_play(going);
            }
            return room_swap;
        };


        // The debug grid's hitboxes. The ways in and out, green: every place
        // the feet's centre takes one and the feet can stand, an art pixel at
        // a time (nothing is finer). The player at (px, py), yellow: the feet box, which is what
        // meets the ground and the ways, and the middle of the frame, which is
        // what an actor is touched with.
        auto draw_hitboxes = [&](const Camera* c, float px, float py, auto way) {
            const float S = 2.0f;
            SDL_SetRenderDrawBlendMode(plat.renderer, SDL_BLENDMODE_BLEND);
            SDL_SetRenderDrawColor(plat.renderer, 0, 255, 0, 150);
            float xa = floorf(c->x / S) * S, xb = c->x + c->screen_w / c->zoom;
            float ya = floorf(c->y / S) * S, yb = c->y + c->screen_h / c->zoom;
            for (float y = ya; y < yb; y += S)
                for (float x = xa; x < xb; x += S) {
                    if (!way(x + 1, y + 1)) continue;
                    float e = x + S;
                    while (e < xb && way(e + 1, y + 1)) e += S;        // one rect a run
                    SDL_Rect r = { cam_px(c, x), cam_py(c, y), cam_px(c, e) - cam_px(c, x),
                                   cam_py(c, y + S) - cam_py(c, y) };
                    SDL_RenderFillRect(plat.renderer, &r);
                    x = e;
                }
            SDL_Rect feet = { cam_px(c, px + HB_X1), cam_py(c, py + HB_Y1),
                              cam_px(c, px + HB_X2) - cam_px(c, px + HB_X1),
                              cam_py(c, py + HB_Y2) - cam_py(c, py + HB_Y1) };
            SDL_SetRenderDrawColor(plat.renderer, 255, 255, 0, 255);
            SDL_RenderDrawRect(plat.renderer, &feet);
            int mx = cam_px(c, px + player.width * 0.5f), my = cam_py(c, py + player.height * 0.5f);
            SDL_RenderDrawLine(plat.renderer, mx - 3, my, mx + 3, my);
            SDL_RenderDrawLine(plat.renderer, mx, my - 3, mx, my + 3);
        };
        // An actor's, magenta: the ring ACTOR_TOUCH round it that the middle of
        // the player's frame has to come inside.
        auto draw_actor_hitbox = [&](const Camera* c, float ax, float ay) {
            SDL_SetRenderDrawColor(plat.renderer, 255, 0, 255, 255);
            SDL_Point ring[33];
            for (int i = 0; i <= 32; i++)
                ring[i] = { cam_px(c, ax + ACTOR_TOUCH * cosf(i * 6.2831853f / 32)),
                            cam_py(c, ay + ACTOR_TOUCH * sinf(i * 6.2831853f / 32)) };
            SDL_RenderDrawLines(plat.renderer, ring, 33);
        };

        if (debug && input_pressed(&in, SDL_SCANCODE_B) && !dbg_open && !menu.open && state != STATE_BATTLE) {
            delete battle_scene;
            battle_scene = new BattleScene(&player, 0);
            state = STATE_BATTLE;
            audio_play(SFX_BATTLE_START);
        }

        // Mouse wheel steps through pixel-perfect zoom levels
        // scroll up (+y) = zoom in = higher index; scroll down = zoom out = lower index
        if (in.mouse_wheel != 0 && state != STATE_BATTLE && !menu.open && !(map_open && !debug)) {
            zoom_idx += in.mouse_wheel;
            if (zoom_idx < zoom_min) zoom_idx = zoom_min;
            if (zoom_idx > zoom_max) zoom_idx = zoom_max;
            cam.zoom = zoom_levels[zoom_idx];
        }

        // Q / E swap weapons on the map and in dungeons too (battle does its
        // own, in BattleScene::_cycle).
        ow_swap_t += dt;
        if ((state == STATE_OVERWORLD || state == STATE_DUNGEON) && !actors_paused())
            for (int dir : { -1, 1 })
                if (input_pressed(&in, dir < 0 ? SDL_SCANCODE_Q : SDL_SCANCODE_E)) {
                    player.equipped = owned_neighbour(&player, dir);
                    ow_swap_t = 0.0f;   // the box shows even with only one weapon
                }

        // Interactions keep their original input; movement/weapon updates get
        // a copy with attack keys removed whenever a prompt is in reach.
        Input world_input = *game_in;
        bool interaction_near = false;
        bool chest_prompt = false;
        if (state == STATE_OVERWORLD || state == STATE_DUNGEON || state == STATE_INTERIOR) {
            float px = state == STATE_OVERWORLD ? ow.x : state == STATE_DUNGEON ? dplayer.x : iplayer.x;
            float py = state == STATE_OVERWORLD ? ow.y : state == STATE_DUNGEON ? dplayer.y : iplayer.y;
            float fx = px + (HB_X1 + HB_X2) * 0.5f, fy = py + (HB_Y1 + HB_Y2) * 0.5f;
            auto near = [&](float x, float y, float radius) {
                float dx = fx - x, dy = fy - y;
                if (state == STATE_OVERWORLD) { dx = wrap_dpx(dx); dy = wrap_dpy(dy); }
                return dx * dx + dy * dy < radius * radius;
            };
            int town = state == STATE_INTERIOR ? entered_door : -1;
            StoryWhere where = { state, map, state == STATE_INTERIOR ? imap.id : -1, town, &player, debug };
            StoryNpcPos np[32]; int nn = story_npcs_here(where, np, 32);
            for (int i = 0; i < nn; i++)
            {
                if (!story_npc_can_talk(np[i])) continue;
                float tx, ty;
                story_npc_talk_point(np[i], &tx, &ty);
                interaction_near |= near(tx, ty, 40);
            }
            if (state == STATE_OVERWORLD && !player.at_sea) interaction_near |= poi_spot_at(map, fx, fy, nullptr);
            StoryNotePos ns[16]; int count = story_notes_here(where, state == STATE_DUNGEON ? &dmap : nullptr, ns, 16);
            for (int i = 0; i < count; i++) interaction_near |= near(ns[i].x, ns[i].y, 40);
            bool confirm = input_pressed(game_in, SDL_SCANCODE_Z) || input_pressed(game_in, SDL_SCANCODE_RETURN) || input_pressed(game_in, SDL_SCANCODE_SPACE);
            if (!interaction_near && game_in == &in && pre_battle_timer < 0.0f) {
                if (state == STATE_OVERWORLD) chest_prompt = tilemap_interact_chest(map, fx, fy, confirm);
                if (state == STATE_DUNGEON) {
                    for (int i = 0; i < dmap.num_loot; i++) {
                        auto& lo = dmap.loot[i];
                        if (lo.collected || lo.node < 0 || !near((lo.tx + 0.5f) * DMAP_TILE, (lo.ty + 0.5f) * DMAP_TILE, 48)) continue;
                        chest_prompt = true;
                        if (confirm) dmap.dungeon_rocks.nodes[lo.node].alive = 0;
                        break;
                    }
                }
                // A barn's chest (every barn has one, tools/barn_variants.py): opened once for
                // good, kept by the barn's door; it pays as a meadow landmark's cache does, and gold.
                float chx, chy;
                if (state == STATE_INTERIOR && entered_door >= 0 && entered_door < map->num_doors &&
                    interior_chest(&imap, &chx, &chy)) {
                    const InteriorDoor& bd = map->doors[entered_door];
                    const uint32_t key = tilemap_tile_key(bd.x, bd.y);
                    if (!persist_barn_chest_has(key) && near(chx, chy, 36)) {
                        chest_prompt = true;
                        if (confirm) {
                            persist_barn_chest_open(key);
                            LandmarkPlacement l = { bd.x, bd.y, 0, 0 };
                            for (int k = 0; k < (int)(sizeof LANDMARK_KINDS / sizeof *LANDMARK_KINDS); k++)
                                if (LANDMARK_KINDS[k].ground == LM_GRASS) { l.kind = (unsigned char)k; break; }
                            float dx = (float)(l.x - MAP_WIDTH / 2), dy = (float)(l.y - MAP_HEIGHT / 2);
                            l.difficulty = (unsigned char)(255.0f * sqrtf(dx * dx + dy * dy) / sqrtf(MAP_WIDTH * 0.5f * MAP_WIDTH * 0.5f + MAP_HEIGHT * 0.5f * MAP_HEIGHT * 0.5f) * 0.5f);
                            Item icons[CHEST_ICON_MAX + 1]; int counts[CHEST_ICON_MAX + 1], ni = 0;
                            landmark_pay(&player, l, map_seed ^ key * 2654435761u, icons, counts, &ni);
                            if (ni < CHEST_ICON_MAX) { item_slot(&player, ITEM_GOLD) += 3; icons[ni] = ITEM_GOLD; counts[ni++] = 3; }
                            say_chest(icons, counts, ni);
                        }
                    }
                }
                interaction_near |= chest_prompt;
                if (chest_prompt && confirm) {
                    input_consume(&in, SDL_SCANCODE_Z);
                    input_consume(&in, SDL_SCANCODE_RETURN);
                    input_consume(&in, SDL_SCANCODE_SPACE);
                }
            }
            if (state == STATE_OVERWORLD) {
                int bx, by;
                if (!player.at_sea && story_boat_spot(map, &bx, &by))
                    interaction_near |= near((map->wharf_tip.x + 0.5f) * TILE_SIZE, (map->wharf_tip.y + 0.5f) * TILE_SIZE, 40);
            }
        }
        interaction_near |= dlg_text != nullptr || room_t >= 0.0f;
        if (state == STATE_OVERWORLD) interaction_near |= ow.at_interior_door || ow.at_dungeon_entrance;
        if (state == STATE_DUNGEON) interaction_near |= dplayer.at_entry || dplayer.at_exit || dplayer.at_link >= 0;
        if (interaction_near) {
            world_input.keys[SDL_SCANCODE_Z] = KEY_UP;
            world_input.keys[SDL_SCANCODE_RETURN] = KEY_UP;
            world_input.keys[SDL_SCANCODE_SPACE] = KEY_UP;
            if (state == STATE_OVERWORLD) ow.swing = WeaponSwingState();
            if (state == STATE_DUNGEON) dplayer.swing = WeaponSwingState();
        }

        GameState state_before = state;

        // One persistent 30-minute world day, on the world clock: it stops
        // whenever the world does (actors_paused), and only the maps run it --
        // a battle freezes the day.
        if (!actors_paused() &&
            (state == STATE_OVERWORLD || state == STATE_DUNGEON || state == STATE_INTERIOR)) {
            if (debug && state == STATE_OVERWORLD && post_battle_t <= 0.0f && input_pressed(&in, SDL_SCANCODE_T)) {
                resident_advance_hour(map);
                pickup_note = "1 HOUR LATER";
                pickup_note_t = 1.5f;
                input_consume(&in, SDL_SCANCODE_T);
            }
            if (!intro_active()) resident_tick(map, dt);   // the foggy night: the day stands still, no one comes
        }

        // The music for where we are; "" is silence, until a place has its song
        // (docs/music.md). It changes as Mother 1's does: a door's song plays on
        // at full while the screen darkens and cuts at the black, where the room
        // changes; an encounter cuts it at once, before the flashes; the next
        // starts from its top, and the one already on just plays on. Only the
        // title fades, under NEW GAME's LOADING.
        static const float MUSIC_CUT = 0.01f;   // a cut, but no click
        music_play(state == STATE_TITLE && !title_loading ? "title"
                 : pre_battle_timer >= 0.0f ? battle_song(battle_queue[0], intro_stage() == INTRO_FIGHT)
                 : state == STATE_OVERWORLD && intro_stage() == INTRO_EMERGE ? "hand_intro"
                 : state == STATE_OVERWORLD && intro_stage() == INTRO_DAWN ? "dawn"
                 : state == STATE_OVERWORLD && !intro_active() ? overworld_song(map, ow)
                 : state == STATE_DUNGEON && dmap.starter && dmap.type == DUNGEON_ENT_CAVE ? "cave1"
                 : state == STATE_DUNGEON && dmap.type == DUNGEON_ENT_RUINS ? "ruins"
                 : state == STATE_DUNGEON && (dungeon_is_graveyard(dmap.type) || dmap.type == DUNGEON_ENT_STONEHENGE) ? "graveyard"
                 : state == STATE_INTERIOR && !intro_active() ? interior_song(map, imap.id)
                 : state == STATE_BATTLE && battle_scene && battle_scene->victory_music() ? "victory"
                 : state == STATE_BATTLE && battle_scene && battle_scene->get_phase() == BATTLE_PHASE_DEFEAT ? "gameover"
                 : state == STATE_BATTLE && battle_scene
                   && battle_scene->get_phase() != BATTLE_PHASE_TRIAL_END ? battle_song(battle_scene->enemy_id(), battle_scene->is_intro()) : "",
                   state == STATE_TITLE ? 0.8f : MUSIC_CUT);

        switch (state) {
            case STATE_TITLE:
                fc_draw_color(plat.renderer, 0, 0, 0, 255);
                SDL_RenderClear(plat.renderer);
                break;

            case STATE_OVERWORLD: {
                // Lazy-spawn graveyard resource nodes when player gets within range.
                // Done here (main thread) so resource nodes are never touched by gen thread.
                {
                    const float SPAWN_RANGE = 1000.0f; // pixels
                    float px = ow.x + player.width  * 0.5f;
                    float py = ow.y + player.height * 0.5f;
                    for (int i = 0; i < map->num_dungeon_entrances; i++) {
                        DungeonEntrance* e = &map->dungeon_entrances[i];
                        if (!dungeon_is_graveyard(e->type)) continue;
                        if (e->gravestones_spawned) continue;
                        float ex = (float)(e->x * TILE_SIZE + TILE_SIZE / 2);
                        float ey = (float)(e->y * TILE_SIZE + TILE_SIZE / 2);
                        float ddx = wrap_dpx(px - ex), ddy = wrap_dpy(py - ey);
                        if (ddx*ddx + ddy*ddy < SPAWN_RANGE * SPAWN_RANGE) {
                            // SM hides its entrance under one of a scattered
                            // handful; the two larger scales lay theirs out in
                            // rows across a visible yard.
                            if (e->type == DUNGEON_ENT_GRAVEYARD_SM)
                                tilemap_spawn_graveyard_nodes(map, &resources, i, map_seed);
                            else
                                tilemap_spawn_graveyard_lg_nodes(map, &resources, i, map_seed);
                        }
                    }
                }

                // Oilblooms, on the same lazy rule as the graveyards.
                for (int s = 0; s < OILBLOOM_SITES; s++)
                    if (!oilbloom_done[s])
                        oilbloom_done[s] = tilemap_spawn_oilbloom(map, &resources, map_seed, s,
                            ow.x + player.width * 0.5f, ow.y + player.height * 0.5f);

                HarvestResult harvest = {};
                story_hole_apply(map);   // the ground round the island's cave, once the turn has come
                StoryWhere  ow_where = { STATE_OVERWORLD, map, -1, -1, &player };
                StoryNpcPos ow_npcs[32];
                int         ow_nn = 0, ow_talk = -1;   // who stands out here, and the one in reach
                const char* ow_prompt = nullptr;      // the boat's word, when beside it
                if (pre_battle_timer >= 0.0f) {
                    pre_battle_tick(actors_paused() ? 0.0f : dt, STATE_OVERWORLD);   // a boss site touched: the flashes, the wipe, the fight
                } else {
                    if (!actors_paused()) {
                        float was_x = ow.x, was_y = ow.y;
                        overworld_update(&ow, &player, &world_input, dt, &resources, map, &cam, dbg_noclip, &harvest);
                        intro_confine(map, &ow, was_x, was_y);   // the foggy night: kept inside the drawn area
                    }
                    // The story's people out of doors: standing by one, TALK.
                    ow_nn = story_npcs_here(ow_where, ow_npcs, 32);
                    {
                        float fcx = ow.x + (HB_X1 + HB_X2) * 0.5f, fcy = ow.y + (HB_Y1 + HB_Y2) * 0.5f;
                        for (int i = 0; i < ow_nn && !dlg_text; i++) {
                            if (!story_npc_can_talk(ow_npcs[i])) continue;
                            float tx, ty;
                            story_npc_talk_point(ow_npcs[i], &tx, &ty);
                            float ndx = wrap_dpx(fcx - tx), ndy = wrap_dpy(fcy - ty);
                            if (ndx * ndx + ndy * ndy >= 40.0f * 40.0f) continue;
                            ow_talk = i;
                            if (input_pressed(game_in, SDL_SCANCODE_RETURN) ||
                                input_pressed(game_in, SDL_SCANCODE_Z)      ||
                                input_pressed(game_in, SDL_SCANCODE_SPACE)) {
                                player.facing = facing_toward(-ndx, -ndy);   // the two turn to each other
                                story_npc_face(ow_npcs[i], ndx, ndy);
                                if(const auto* conversation=story_npc_conversation(ow_npcs[i])) {
                                    topic_active=true;topic_npc=ow_npcs[i];topic_where=ow_where;
                                    topic_menu(conversation->prompt);
                                } else say_or_ask_dog(ow_npcs[i], story_npc_line(ow_npcs[i], ow_where));
                                input_consume(&in, SDL_SCANCODE_Z);
                                input_consume(&in, SDL_SCANCODE_RETURN);
                                input_consume(&in, SDL_SCANCODE_SPACE);
                            }
                            break;
                        }
                    }
                    // The boat at the wharf's tip: SET SAIL from beside it once it
                    // is sound and has a sail; at sea, coming back to the tip docks.
                    {
                        int btx, bty;
                        float fcx = ow.x + (HB_X1 + HB_X2) * 0.5f, fcy = ow.y + (HB_Y1 + HB_Y2) * 0.5f;
                        if (story_boat_spot(map, &btx, &bty)) {
                            float tipx = (map->wharf_tip.x + 0.5f) * TILE_SIZE, tipy = (map->wharf_tip.y + 0.5f) * TILE_SIZE;
                            float tdx = wrap_dpx(fcx - tipx), tdy = wrap_dpy(fcy - tipy), td2 = tdx * tdx + tdy * tdy;
                            if (player.at_sea) {
                                if (td2 > 96.0f * 96.0f) boat_armed = true;
                                else if (boat_armed && td2 < 48.0f * 48.0f && !dlg_text) {
                                    player.at_sea = 0;   // docked: feet on the tip
                                    ow.x = wrap_px(tipx - (HB_X1 + HB_X2) * 0.5f);
                                    ow.y = wrap_py(tipy - (HB_Y1 + HB_Y2) * 0.5f);
                                    pickup_note = "DOCKED"; pickup_note_t = 1.5f;
                                }
                            } else if (td2 < 40.0f * 40.0f && !dlg_text && ow_talk < 0) {
                                bool ready = story_boat_ready(&player);
                                ow_prompt = ready ? "SET SAIL" : (story_flags()->quest & STORY_Q_BOAT_WOOD) ? "NO SAIL" : "NOT SEAWORTHY";
                                if (ready && (input_pressed(game_in, SDL_SCANCODE_RETURN) ||
                                              input_pressed(game_in, SDL_SCANCODE_Z)      ||
                                              input_pressed(game_in, SDL_SCANCODE_SPACE))) {
                                    player.at_sea = 1;
                                    boat_armed = false;
                                    ow.x = wrap_px((btx + 0.5f) * TILE_SIZE - (HB_X1 + HB_X2) * 0.5f);
                                    ow.y = wrap_py((bty + 0.5f) * TILE_SIZE - (HB_Y1 + HB_Y2) * 0.5f);
                                    input_consume(&in, SDL_SCANCODE_Z);
                                    input_consume(&in, SDL_SCANCODE_RETURN);
                                    input_consume(&in, SDL_SCANCODE_SPACE);
                                }
                            }
                        }
                    }
                    // The herder's bell, on the worm's soft sand: rung, the site stands
                    // and the boy is on it, so the fight comes straight on (src/story.cpp).
                    if (!player.at_sea && !dlg_text && ow_talk < 0 && !ow_prompt &&
                        story_worm_can_ring(map, ow.x + player.width * 0.5f, ow.y + player.height * 0.5f)) {
                        ow_prompt = "RING THE BELL";
                        if (input_pressed(game_in, SDL_SCANCODE_RETURN) ||
                            input_pressed(game_in, SDL_SCANCODE_Z)      ||
                            input_pressed(game_in, SDL_SCANCODE_SPACE)) {
                            story_worm_ring();
                            site_armed = true;
                            pickup_note = "THE SAND RINGS BACK..."; pickup_note_t = 2.0f;
                            input_consume(&in, SDL_SCANCODE_Z);
                            input_consume(&in, SDL_SCANCODE_RETURN);
                            input_consume(&in, SDL_SCANCODE_SPACE);
                        }
                    }
                    // The unique places (src/poi.cpp): what is in reach, and Z.
                    {
                        float fcx = ow.x + (HB_X1 + HB_X2) * 0.5f, fcy = ow.y + (HB_Y1 + HB_Y2) * 0.5f;
                        if (!intro_active()) poi_update(map, fcx, fcy);
                        PoiSpot spot;
                        if (!player.at_sea && !dlg_text && ow_talk < 0 && !ow_prompt && poi_spot_at(map, fcx, fcy, &spot)) {
                            ow_prompt = spot.prompt;
                            if (input_pressed(game_in, SDL_SCANCODE_RETURN) ||
                                input_pressed(game_in, SDL_SCANCODE_Z)      ||
                                input_pressed(game_in, SDL_SCANCODE_SPACE)) {
                                poi_use(spot, map, &player, { [&](const char* t) { say(t); }, ask,
                                    [&](int tx, int ty) {   // the door in the snow: out at another place
                                        ow.x = tx * TILE_SIZE + TILE_SIZE * 0.5f - (HB_X1 + HB_X2) * 0.5f;
                                        ow.y = ty * TILE_SIZE + TILE_SIZE * 0.5f - (HB_Y1 + HB_Y2) * 0.5f;
                                    },
                                    [&](int room) {          // the boot's heel: in, by its door of no width
                                        for (int i = 0; i < map->num_doors; i++)
                                            if (map->doors[i].interior_id == room && map->doors[i].w == 0) poi_door = i;
                                    } });
                                input_consume(&in, SDL_SCANCODE_Z);
                                input_consume(&in, SDL_SCANCODE_RETURN);
                                input_consume(&in, SDL_SCANCODE_SPACE);
                            }
                        }
                    }
                    // The story's bosses stand on the map (src/story.cpp): walk
                    // into one and it fights, once per approach as the dummies.
                    int hit = story_site_touch(map, ow.x + player.width * 0.5f, ow.y + player.height * 0.5f);
                    if (hit < 0) {
                        site_armed = true;
                    } else if (!actors_paused() && site_armed && post_battle_t <= 0.0f && room_t < 0.0f) {
                        site_armed = false;
                        float fx, fy;
                        story_site_flash_at(map, hit, &fx, &fy);
                        if (!debug && !enemy_ready(STORY_BOSSES[hit])) {   // not finished: no fight yet
                            pickup_note = "SOMETHING STIRS HERE... NOT YET.";
                            pickup_note_t = 2.0f;
                        } else {
                            battle_queue[0]            = STORY_BOSSES[hit];
                            battle_queue_chaser_idx[0] = -1;
                            flash_entries[0]           = { fx, fy };
                            battle_queue_count = flash_count = 1;
                            battle_queue_idx   = 0;
                            pre_battle_timer   = 0.0f;
                            audio_play(SFX_BATTLE_START);   // with the first flash
                        }
                    }
                    // The wilds: hold still while the world does, just back
                    // from a fight, or on a door.
                    if (!actors_paused() && pre_battle_timer < 0.0f && post_battle_t <= 0.0f && room_t < 0.0f) {
                        wild_tick(ow.x + player.width * 0.5f, ow.y + player.height * 0.5f, dt);
                        tumble_tick(map, &cam, ow.x + player.width * 0.5f, ow.y + player.height * 0.5f,
                                    resident_save().world_seconds, dt);   // the desert's, blowing by
                    }
                }
                floattext_spawn_from_harvest(&cur_float, &harvest);
                for (int i = 0; i < harvest.count; i++)   // a tree or a prop gone: the ground the walkers knew is out of date
                    if (harvest.hits[i].destroyed) { ow_chase_cache.clear(); break; }
                // A unique place's chest: as a landmark's of its ground, and gold with it.
                if (int pi = poi_take_opened(); pi >= 0) {
                    Item icons[CHEST_ICON_MAX + 1]; int counts[CHEST_ICON_MAX + 1], ni = 0;
                    static const int GROUND[3] = { LM_SAND, LM_SNOW, LM_WASTE };   // the chessboard, the footprints, the lanterns
                    const int ground = GROUND[pi == POI_CHESS ? 0 : pi == POI_FOOTPRINTS ? 1 : 2];
                    LandmarkPlacement l = { map->pois[pi].x, map->pois[pi].y, 0, 0 };
                    for (int k = 0; k < (int)(sizeof LANDMARK_KINDS / sizeof *LANDMARK_KINDS); k++)
                        if (LANDMARK_KINDS[k].ground == ground) l.kind = (unsigned char)k;
                    float dx = (float)(l.x - MAP_WIDTH / 2), dy = (float)(l.y - MAP_HEIGHT / 2);
                    l.difficulty = (unsigned char)(255.0f * sqrtf(dx * dx + dy * dy) / sqrtf(MAP_WIDTH * 0.5f * MAP_WIDTH * 0.5f + MAP_HEIGHT * 0.5f * MAP_HEIGHT * 0.5f) * 0.5f);
                    landmark_pay(&player, l, map_seed ^ (unsigned)(pi + 1) * 2654435761u, icons, counts, &ni);
                    if (ni < CHEST_ICON_MAX) { item_slot(&player, ITEM_GOLD) += 4; icons[ni] = ITEM_GOLD; counts[ni++] = 4; }
                    say_chest(icons, counts, ni);
                }
                // A landmark's cache struck open: speech box + menu icons.
                if (int lm = tilemap_take_opened_landmark(); lm >= 0 && lm < map->num_landmarks) {
                    Item icons[CHEST_ICON_MAX]; int counts[CHEST_ICON_MAX], ni = 0;
                    landmark_pay(&player, map->landmarks[lm], map_seed ^ (unsigned)lm * 2654435761u,
                                 icons, counts, &ni);
                    say_chest(icons, counts, ni);
                }

                camera_follow(&cam, ow.x, ow.y, (float)player.width, (float)player.height);

                fc_draw_color(plat.renderer, 10, 10, 20, 255);
                SDL_RenderClear(plat.renderer);
                

                tilemap_draw_base(map, &cam, plat.renderer);
                resource_nodes_draw(&resources, &cam, plat.renderer, tilemap_get_town_tex());
                // Afloat: the raft under the player's feet, the menu's own
                // picture of it at 2x, while their feet are on water.
                {
                    float fx = ow.x + (HB_X1 + HB_X2) * 0.5f, fy = ow.y + (HB_Y1 + HB_Y2) * 0.5f;
                    if (item_raft_worn(&player) && !player.at_sea &&
                        (tilemap_pixel_water(map, fx, fy) ||
                         (item_count(&player, ITEM_LAVA_CHARM) > 0 && tilemap_pixel_void(map, fx, fy)))) {
                        int size = (int)(32 * cam.zoom);
                        game_menu_draw_item(&menu, plat.renderer, ITEM_RAFT,
                                            cam_screen_x(&cam, fx) - size / 2,
                                            cam_screen_y(&cam, fy) - size / 2, size);
                    }
                    // The boat: under the boy at sea, else moored off the wharf's
                    // tip. The raft's picture at half again, until a boat is drawn.
                    int btx, bty;
                    if (story_boat_spot(map, &btx, &bty)) {
                        float bx = player.at_sea ? fx : (btx + 0.5f) * TILE_SIZE, by = player.at_sea ? fy : (bty + 0.5f) * TILE_SIZE;
                        int size = (int)(48 * cam.zoom);
                        game_menu_draw_item(&menu, plat.renderer, ITEM_RAFT,
                                            cam_screen_x(&cam, bx) - size / 2,
                                            cam_screen_y(&cam, by) - size / 2, size);
                    }
                }
                story_hole_draw(plat.renderer, &cam, map, false);   // the hole's ring, on the ground
                story_sites_draw(plat.renderer, &cam, map);   // the story's bosses, where they were put
                notes_tick(ow_where, nullptr, &cam, ow.x + (HB_X1 + HB_X2) * 0.5f, ow.y + (HB_Y1 + HB_Y2) * 0.5f,
                           ow_talk < 0 && !ow_prompt && pre_battle_timer < 0.0f, game_in);
                // The intro's page by the water, the dog barking at it (src/intro.cpp).
                intro_draw_note(plat.renderer, &cam, map);
                {   // the hand risen: the fight
                    float hx, hy;
                    if (pre_battle_timer < 0.0f && intro_take_fight(map, &hx, &hy)) {
                        battle_queue[0]            = 44;   // Itqiirpak, the hand
                        battle_queue_chaser_idx[0] = -1;
                        flash_entries[0]           = { hx, hy };
                        battle_queue_count = flash_count = 1;
                        battle_queue_idx   = 0;
                        pre_battle_timer   = 0.0f;
                        audio_play(SFX_BATTLE_START);
                    }
                }
                {
                    float nx, ny;
                    if (intro_note_spot(map, &nx, &ny) && ow_talk < 0 && !ow_prompt && pre_battle_timer < 0.0f && !dlg_text) {
                        float ndx = wrap_dpx(ow.x + (HB_X1 + HB_X2) * 0.5f - nx), ndy = wrap_dpy(ow.y + (HB_Y1 + HB_Y2) * 0.5f - ny);
                        if (ndx * ndx + ndy * ndy < 40.0f * 40.0f) {
                            late_prompt = "TAKE NOTE";
                            if (input_pressed(game_in, SDL_SCANCODE_RETURN) || input_pressed(game_in, SDL_SCANCODE_Z) ||
                                input_pressed(game_in, SDL_SCANCODE_SPACE)) {
                                say(intro_note_take());
                                input_consume(&in, SDL_SCANCODE_Z);
                                input_consume(&in, SDL_SCANCODE_RETURN);
                                input_consume(&in, SDL_SCANCODE_SPACE);
                            }
                        }
                    }
                }
                // Town 0's approved residents; village speakers keep their placeholder.
                // The player walks through everyone: whoever's feet are lower is in front.
                // The player, the residents and the wilds (each at its image nearest
                // the player) in one pass, by where their feet meet the ground, the
                // nearer over the farther; each followed by the art standing in
                // front of it, over the box its sprite covers.
                struct OwSprite { float feet; int kind, idx; DungeonChaser ch; float x, y, w, h; };   // kind: 0 player, 1 resident, 2 wild, 3 tumbleweed, 4 the intro's dog
                std::vector<OwSprite> sprites;
                sprites.push_back({ ow.y + HB_Y2, 0, 0, {}, ow.x, ow.y, (float)player.width, (float)player.height });
                intro_dog_update(map, -1, ow.x + (HB_X1 + HB_X2) * 0.5f, ow.y + HB_Y2, actors_paused() ? 0.0f : dt);
                if (intro_take_morning()) wake_at_home();   // the black after the dog was taken: home, in bed
                {
                    float dfx, dfy;
                    if (intro_dog_feet(&dfx, &dfy)) sprites.push_back({ dfy, 4, 0, {}, dfx - 12.0f, dfy - 24.0f, 24.0f, 24.0f });
                }
                for (int i = 0; i < ow_nn; i++)
                    sprites.push_back({ ow_npcs[i].y + HB_Y2, 1, i, {}, ow_npcs[i].x, ow_npcs[i].y, 28, 40 });
                {
                    float pcx = ow.x + player.width * 0.5f, pcy = ow.y + player.height * 0.5f;
                    for (int i = 0; i < num_wild; i++) {
                        if (!wild[i].active) continue;
                        OwSprite s = { 0, 2, i, wild[i] };
                        s.ch.x = pcx - wrap_dpx(pcx - s.ch.x);
                        s.ch.y = pcy - wrap_dpy(pcy - s.ch.y);
                        s.feet = s.ch.y + (HB_Y2 - HB_Y1) * 0.5f;
                        chaser_box(s.ch, &s.x, &s.y, &s.w, &s.h);
                        sprites.push_back(s);
                    }
                    for (int i = 0; i < TUMBLE_MAX; i++) {
                        OwSprite s = { 0, 3, i, {} };
                        if (tumble_sprite(i, pcx, pcy, &s.feet, &s.x, &s.y, &s.w, &s.h)) sprites.push_back(s);
                    }
                }
                std::stable_sort(sprites.begin(), sprites.end(), [](const OwSprite& a, const OwSprite& b) {
                    // Behind an island the player is under everything, its top's people too.
                    if (tilemap_behind_active() && (a.kind == 0) != (b.kind == 0)) return a.kind == 0;
                    return a.feet != b.feet ? a.feet < b.feet : a.kind > b.kind;   // a tie: the player last
                });
                if (!(bike_sprite && overworld_riding(&ow, &player, map)))   // the glass patch's late reflection, under everyone
                    poi_draw_reflection(plat.renderer, &cam, map, player_sprite, ow.x, ow.y,
                                        ow.swing.body_frame >= 0 ? ow.swing.body_frame : player_frame(&player), (int)player.width, (int)player.height);
                auto draw_sprite = [&](const OwSprite& s) {
                    if (s.kind == 0) {
                        if (intro_draw_fallen(plat.renderer, &cam, ow.x + (HB_X1 + HB_X2) * 0.5f, ow.y + HB_Y2)) {}   // after the fight: out cold where he stood
                        else if (bike_sprite && overworld_riding(&ow, &player, map))
                            player_draw_bike(&player, ow.x, ow.y, &cam, plat.renderer, bike_sprite);
                        else player_draw(&player, ow.x, ow.y, &cam, plat.renderer, player_sprite, ow.swing.body_frame);
                        overworld_draw_swing(&ow, &cam, plat.renderer);
                    } else if (s.kind == 1) {
                        SDL_SetTextureColorMod(player_sprite, 255, 190, 110);
                        if (!story_npc_draw(ow_npcs[s.idx], plat.renderer, &cam))
                            player_draw(&player, ow_npcs[s.idx].x, ow_npcs[s.idx].y, &cam, plat.renderer, player_sprite,
                                        story_npc_facing(ow_npcs[s.idx]));
                        SDL_SetTextureColorMod(player_sprite, 255, 255, 255);
                    } else if (s.kind == 2) draw_chaser(&cam, s.ch);
                    else if (s.kind == 4) intro_dog_draw(plat.renderer, &cam);
                    else tumble_draw_one(plat.renderer, &cam, tilemap_get_town_tex(), s.idx);
                    tilemap_draw_over_player(map, &cam, plat.renderer, s.x, s.y, s.w, s.h, s.feet);
                    resource_nodes_draw_over_player(&resources, &cam, plat.renderer, s.x, s.y, s.w, s.h, s.feet);
                    if (s.kind == 0) tilemap_draw_behind_cover(map, &cam, plat.renderer, s.x, s.y, s.w, s.h);
                };
                for (const OwSprite& s : sprites) draw_sprite(s);
                poi_draw_over(plat.renderer, &cam, map);   // the hot spring's steam
                tumble_draw_bursts(plat.renderer, &cam);   // a broken one's twigs, over everyone
                tilemap_draw_depth(map, &cam, plat.renderer);
                // The crowns of trees behind someone were just laid over them: back
                // over those crowns goes the sprite (and what stands in front of it).
                for (const OwSprite& s : sprites) {
                    if (s.kind == 0 && tilemap_behind_active()) continue;   // the island's crowns are over them
                    SDL_Rect cells[16];
                    int n = tilemap_canopy_cells(map, s.x, s.y, s.w, s.h, s.feet, cells, 16);
                    for (int i = 0; i < n; i++) {
                        int x0 = cam_px(&cam, (float)cells[i].x), y0 = cam_py(&cam, (float)cells[i].y);
                        SDL_Rect clip = { x0, y0, cam_px(&cam, (float)(cells[i].x + cells[i].w)) - x0,
                                                  cam_py(&cam, (float)(cells[i].y + cells[i].h)) - y0 };
                        SDL_RenderSetClipRect(plat.renderer, &clip);
                        draw_sprite(s);
                    }
                    if (n) SDL_RenderSetClipRect(plat.renderer, nullptr);
                }
                story_hole_draw(plat.renderer, &cam, map, true);    // the portal and its pages, in the air
                if (dbg_grid) {
                    tilemap_draw_debug_grid(map, &cam, plat.renderer);
                    draw_hitboxes(&cam, ow.x, ow.y,
                        [&](float x, float y) { return overworld_entrance_at(map, x, y) &&
                                                      can_occupy(map, x - (HB_X1 + HB_X2) * 0.5f, y - (HB_Y1 + HB_Y2) * 0.5f, tilemap_pixel_solid); });
                    // A house door's is a box of its own, taken when the feet box touches it.
                    SDL_SetRenderDrawColor(plat.renderer, 0, 255, 0, 150);
                    for (int i = 0; i < map->num_doors; i++) {
                        const InteriorDoor& d = map->doors[i];
                        float x0 = d.x * (float)TILE_SIZE, y1 = (d.y + 1) * (float)TILE_SIZE;
                        SDL_Rect r = { cam_screen_x(&cam, x0), cam_screen_y(&cam, y1 - DOOR_STEP),
                                       cam_screen_x(&cam, x0 + d.w * TILE_SIZE) - cam_screen_x(&cam, x0),
                                       cam_screen_y(&cam, y1) - cam_screen_y(&cam, y1 - DOOR_STEP) };
                        SDL_RenderFillRect(plat.renderer, &r);
                    }
                }

                // The foggy night (docs/story.md): the frame darkened, then the fog wall over it.
                intro_draw_night(plat.renderer, LOGICAL_W, LOGICAL_H, false);
                intro_draw_fog(plat.renderer, &cam, map);

                // --- Weapon cooldown bar ---
                {
                    // Same source the swing uses, so the bar always spans the
                    // cooldown this weapon actually sets rather than its raw
                    // fire rate — which several weapons no longer go by.
                    float max_cd = weapon_cooldown_seconds(equipped_weapon(&player));
                    float ready  = (max_cd > 0.0f && ow.swing.tool_cd > 0.0f)
                                 ? 1.0f - ow.swing.tool_cd / max_cd : 1.0f;
                    if (ready < 0.0f) ready = 0.0f;
                    if (ready > 1.0f) ready = 1.0f;
                    const int BAR_W = 160, BAR_H = 5;
                    const int BAR_X = (640 - BAR_W) / 2, BAR_Y = 480 - 12;
                    fc_draw_color(plat.renderer, 40, 40, 40, 200);
                    SDL_Rect track = { BAR_X, BAR_Y, BAR_W, BAR_H };
                    SDL_RenderFillRect(plat.renderer, &track);
                    fc_draw_color(plat.renderer, 255, 220, 0, 255);
                    SDL_Rect fill = { BAR_X, BAR_Y, (int)(BAR_W * ready), BAR_H };
                    SDL_RenderFillRect(plat.renderer, &fill);
                }

                // --- Floating resource text ---
                floattext_update_draw(&cur_float, dt, &cam, plat.renderer);


                if (ow_talk >= 0 && !dlg_text) draw_textbox(plat.renderer, "TALK", 255, 255, 255);
                else if (ow_prompt && !dlg_text) draw_textbox(plat.renderer, ow_prompt, 255, 255, 255);
                battle_veil_draw(&cam);   // a boss site touched: the flashes and the wipe

                // The island's cave, while the pages pour into it: the boy is pushed
                // back off its mouth instead of going in (src/story.cpp).
                if (ow.at_dungeon_entrance && story_hole_blocked() &&
                    story_hole_tile(wrap_x((int)((ow.x + player.width * 0.5f) / TILE_SIZE)), wrap_y((int)((ow.y + player.height - 8.0f) / TILE_SIZE)))) {
                    ow.at_dungeon_entrance = 0;
                    ow.y = wrap_py(ow.y + 12.0f);
                    pickup_note   = "THE PAGES PUSH BACK";
                    pickup_note_t = 1.0f;
                }
                // Dungeon entry — walking onto an entrance goes in.
                if (ow.at_dungeon_entrance) {
                    if (room_taken(SFX_STAIRS)) {
                        int etx = wrap_x((int)((ow.x + player.width  * 0.5f) / TILE_SIZE));
                        int ety = wrap_y((int)((ow.y + player.height - 8.0f) / TILE_SIZE));

                        // Find the DungeonEntrance record we're standing on.
                        int cur_ent_idx = -1;
                        for (int ci = 0; ci < map->num_dungeon_entrances; ci++) {
                            DungeonEntrance* ce = &map->dungeon_entrances[ci];
                            int stamp = (ce->size == 0) ? 1 : 2;
                            if (etx >= ce->x && etx < ce->x + stamp &&
                                ety >= ce->y && ety < ce->y + stamp) {
                                cur_ent_idx = ci; break;
                            }
                        }

                        // Which dungeon this is, how hard, and where its stairs
                        // come out. One answer with its precedence written down,
                        // in dungeon.cpp where a tool can reach it -- as four
                        // last-writer-wins blocks out here, the partner rule
                        // silently beat the cave-system rule and a mountain
                        // could hide two different caves.
                        DungeonWiring w = dungeon_wiring_for(map, map_seed, cur_ent_idx);

                        dng_entry_portal_x = w.entry_ow_x; dng_entry_portal_y = w.entry_ow_y;
                        dng_exit_portal_x  = w.exit_ow_x;  dng_exit_portal_y  = w.exit_ow_y;
                        int   from_exit     = w.from_exit;
                        float connect_angle = w.connect_angle;
                        int   n_cave_mouth  = w.n_mouths;
                        int   my_mouth      = w.my_mouth;

                        dungeon_want(&dmap, &w);

                        dungeon_generate(&dmap, w.type, w.difficulty, w.seed);
                        current_dng_seed = w.seed;
                        // The lighthouse keeper's bat roosts in the tree it named (src/story.cpp)
                        dng_story_spawner = 0;
                        if (dmap.num_spawners > 0 && story_quest_pin(map, map_seed, w.seed, &player)) {
                            dmap.spawners[0].enemy_id = 12;
                            dmap.spawners[0].dead = false;   // whatever stood there before, the bat is new
                            dng_story_spawner = 1;
                        }
                        // The sand village's asps nest in the desert dungeon nearest it while
                        // their glands are asked for: one asp a gland, back each time in
                        if (dmap.num_spawners > 0 && story_worm_pin(map, map_seed, w.seed)) {
                            dng_story_spawner = dmap.num_spawners < STORY_WORM_GLANDS ? dmap.num_spawners : STORY_WORM_GLANDS;
                            for (int si = 0; si < dng_story_spawner; si++) {
                                dmap.spawners[si].enemy_id = 21;
                                dmap.spawners[si].dead = false;
                            }
                        }
                        // Once Anaye has fallen at its mouth, the island's cave leads to the
                        // swarm: nothing else is inside, only the planet's core (src/story.cpp).
                        if (dmap.num_spawners > 0 && dmap.starter && dmap.type == DUNGEON_ENT_CAVE &&
                            story_stage() >= STORY_OPEN && !story_beaten(100)) {
                            dmap.spawners[0].enemy_id = 100;
                            dmap.spawners[0].dead = false;
                            dmap.num_spawners = 1;
                            dng_story_spawner = 1;
                        }
                        // A treasure is found once: every dungeon of its kind
                        // holds it until the player has picked one up anywhere.
                        for (int li = 0; li < dmap.num_loot; li++)
                            if (dmap.loot[li].item >= 0 && item_found(&player, (Item)dmap.loot[li].item)) {
                                dmap.loot[li].collected = true;        // its chest stands open
                                if (dmap.loot[li].node >= 0) { auto& node = dmap.dungeon_rocks.nodes[dmap.loot[li].node]; node.chest = 2; node.type = RESOURCE_TREE; node.hp = 3; }
                            }
                        {
                            auto exp_it = dungeon_explored_cache.find(current_dng_seed);
                            if (exp_it != dungeon_explored_cache.end())
                                SDL_memcpy(dmap.explored, exp_it->second.data(), DMAP_H * DMAP_W);
                        }

                        // Where the stairs let out. The three cases and the
                        // invariant they keep live in dungeon.cpp, next to the
                        // code that carved the stairs — out here they were
                        // somewhere tools/dngportals.cpp could not check them.
                        if (n_cave_mouth >= 2) {
                            dungeon_bind_cave_mouths(&dmap, w.mouth_ow_x, w.mouth_ow_y,
                                                     n_cave_mouth);
                        } else if (!isnan(connect_angle)) {
                            dungeon_bind_pair(&dmap, connect_angle,
                                              dng_entry_portal_x, dng_entry_portal_y, w.entry_type,
                                              dng_exit_portal_x,  dng_exit_portal_y,  w.exit_type);
                        } else {
                            dungeon_bind_solo(&dmap, dng_entry_portal_x, dng_entry_portal_y);
                        }

                        dungeon_player_init(&dplayer, &player, &dmap, from_exit);
                        // Come in by the mouth you actually used. Otherwise every
                        // way into a mountain drops you at the same chamber and
                        // the cave stops being a route through it.
                        if (n_cave_mouth >= 2 && my_mouth >= 0 &&
                            my_mouth < dmap.num_portals) {
                            dplayer.x = (float)(dmap.portals[my_mouth].tx * DMAP_TILE);
                            dplayer.y = (float)(dmap.portals[my_mouth].ty * DMAP_TILE
                                                + DMAP_TILE / 2 - 24);
                        }
                        chase_test = false;
                        num_chasers = 0;
                        dng_chase_cache.clear();
                        for (int si = 0; si < dmap.num_spawners && num_chasers < MAX_CHASERS; si++) {
                            DungeonSpawner& sp = dmap.spawners[si];
                            if (sp.dead) continue;   // beaten before: gone for good
                            float cx = sp.tx * DMAP_TILE + DMAP_TILE * 0.5f, cy = sp.ty * DMAP_TILE + DMAP_TILE * 0.5f;
                            if (!enemy_flies(sp.enemy_id)) {   // a walker starts where its feet fit the drawn floor
                                float fx = cx - (HB_X1 + HB_X2) * 0.5f, fy = cy - (HB_Y1 + HB_Y2) * 0.5f;
                                unwedge_feet(&dmap, &fx, &fy, dungeon_solid_at);
                                cx = fx + (HB_X1 + HB_X2) * 0.5f; cy = fy + (HB_Y1 + HB_Y2) * 0.5f;
                            }
                            chasers[num_chasers++] = { cx, cy, sp.enemy_id, true, false, 0.0f,
                                                       si % 4, 0.0f, cx, cy, 0.0f, 0.0f, 0.0f, 0.0f, si };   // ambles set off different ways
                        }
                        dmap_arrive();
                    }
                }
                // Building door — walking into it enters the interior.
                else if (ow.at_interior_door || poi_door >= 0) {
                    if (room_taken(SFX_DOOR_OPEN)) {
                        int di = poi_door >= 0 ? poi_door : ow.interior_door_idx;
                        poi_door = -1;
                        const InteriorDoor& d = map->doors[di];
                        entered_door = di;
                        interior_load(&imap, d.interior_id);
                        interior_player_init(&iplayer, &player, &imap);
                        state = STATE_INTERIOR;
                    }
                }


                explore_mark(explored, ow.x, ow.y);
                // Not while typing in the battle list (an M in LOMIE opened the
                // map behind it, and the open map paused the fight it started).
                if (input_pressed(&in, SDL_SCANCODE_M) && !dbg_open && !menu.open && !battle_list_open && !trial_open)
                    map_open = !map_open;

                if (map_open) {
                    // Test mode sees the whole world; a player sees the
                    // country round them, as far as they have explored it.
                    if (debug) {
                        // 1-8 switch the test map's layers (tilemap.h MAP_LAYER_*)
                        // the props start hidden: shown, they bury the rest
                        static unsigned layers = ((1u << MAP_LAYER_COUNT) - 1) & ~(1u << MAP_LAYER_PROPS);
                        for (int k = 0; k < MAP_LAYER_COUNT; k++)
                            if (input_pressed(&in, (SDL_Scancode)(SDL_SCANCODE_1 + k))) layers ^= 1u << k;
                        minimap_draw(map, plat.renderer, 640, 480, ow.x, ow.y, map_seed, layers);
                    }
                    else {
                        // Locked on the player; the wheel, or up and down,
                        // zooms it (the world gets neither while it is open).
                        map_zoom += in.mouse_wheel
                                  + (input_pressed(&in, SDL_SCANCODE_UP)   || input_pressed(&in, SDL_SCANCODE_W))
                                  - (input_pressed(&in, SDL_SCANCODE_DOWN) || input_pressed(&in, SDL_SCANCODE_S));
                        if (map_zoom < 0) map_zoom = 0;
                        if (map_zoom > 3) map_zoom = 3;
                        // The places he has been told of (story_marks): on
                        // the map, and listed beside it with the way there.
                        MapMark marks[40];
                        int nm = story_marks(map, &player, marks, 40);
                        int ptx = (int)(ow.x / TILE_SIZE), pty = (int)(ow.y / TILE_SIZE);
                        if (MAP_PX[map_zoom]) minimap_draw_local(map, plat.renderer, 640, 480, ow.x, ow.y, MAP_PX[map_zoom], explored, marks, nm);
                        else                  minimap_draw_world(map, plat.renderer, 640, 480, ow.x, ow.y, explored, marks, nm);
                        if (nm > 0) {
                            // Right of the map: the port town and the leads by
                            // name, each with its way from here; the villages
                            // have no names and stay arrows.
                            int ly = 52;
                            for (int i = 0; i < nm && ly < 400; i++) {
                                if (marks[i].kind == MARK_VILLAGE) continue;
                                char way[48];
                                story_dir_short(wrap_dx(marks[i].tx - ptx), wrap_dy(marks[i].ty - pty), way, sizeof(way));
                                for (char* c = way; *c; c++) *c = (char)toupper((unsigned char)*c);
                                SDL_Color c = minimap_mark_color(marks[i].kind);
                                draw_text(plat.renderer, marks[i].name, 522, ly, 1, c.r, c.g, c.b);
                                draw_text(plat.renderer, way, 522, ly + 10, 1, 200, 200, 200);
                                ly += 26;
                            }
                            // Under it: what the colours are.
                            static const char* const KEY[3] = { "TOWN", "VILLAGE", "LEAD" };
                            int kx = 128;
                            for (int k = 0; k < 3; k++) {
                                SDL_Color c = minimap_mark_color(k);
                                fc_draw_color(plat.renderer, c.r, c.g, c.b, 255);
                                SDL_Rect sw = { kx, 442, 7, 7 };
                                SDL_RenderFillRect(plat.renderer, &sw);
                                draw_text(plat.renderer, KEY[k], kx + 11, 442, 1, 255, 255, 255);
                                kx += 11 + text_width(KEY[k], 1) + 16;
                            }
                        }
                    }

                    if (debug && in.mouse_left_pressed) {   // click to warp: testing only
                        float wx, wy;
                        if (minimap_click_to_world(640, 480, in.mouse_x, in.mouse_y, &wx, &wy)) {
                            ow.x = wx;
                            ow.y = wy;
                            map_open = false;
                        }
                    }
                }
                break;
            }

            case STATE_BATTLE:
                if (battle_scene) {
                    if (!actors_paused()) battle_scene->update(game_in, dt);
                    battle_scene->draw(plat.renderer, player_sprite);
                    if (battle_scene->is_done() && battle_scene->is_trial()) {
                        // A difficulty trial: log it, then the next in the run
                        // -- or back where the run started.
                        const TrialStats& ts = battle_scene->trial();
                        int id = trial_pos < 0 ? 0 : trial_seq(trial_pos);
                        int order_index = -1;
                        for (int i = 0; trial_pos >= 0 && i < trial_n; i++) if (trial_ids[i] == id) order_index = i;
                        playtest_log(trial_run, order_index, id, ENEMY_NAMES[id], ts);
                        bool quit = ts.quit;
                        delete battle_scene;
                        battle_scene = nullptr;
                        trial_pos = trial_pos < 0 ? trial_start : trial_pos + 1;
                        if (trial_running && !quit && trial_pos < trial_n) {
                            trial_fight(trial_seq(trial_pos));
                        } else {
                            trial_running = false;
                            state = trial_return;
                            post_battle_t = 1.0f;
                        }
                    } else if (battle_scene->is_done()) {
                        {
                            bool victory = battle_scene->get_phase() == BATTLE_PHASE_VICTORY;
                            bool defeat  = battle_scene->get_phase() == BATTLE_PHASE_DEFEAT;
                            bool escaped = battle_scene->get_phase() == BATTLE_PHASE_ESCAPED;
                            bool by_charm = battle_scene->escaped_by_charm();
                            if (victory) story_mark_beaten(battle_queue[battle_queue_idx]);   // a story boss down: the stage moves
                            // A dungeon enemy beaten is beaten for good -- each win of a
                            // pack, even one lost later (the user). Not the story's own.
                            if (victory && state_after_battle == STATE_DUNGEON) {
                                int cidx = battle_queue_chaser_idx[battle_queue_idx];
                                if (cidx >= 0 && cidx < num_chasers) {
                                    int si = chasers[cidx].spawner;
                                    if (si >= 0 && si >= dng_story_spawner && !chase_test) {
                                        persist_spawner_beaten(dmap.seed, si);
                                        dmap.spawners[si].dead = true;
                                    }
                                }
                            }
                            // And one of the wilds, the same: its square never holds it again.
                            if (victory && state_after_battle == STATE_OVERWORLD) {
                                int cidx = battle_queue_chaser_idx[battle_queue_idx];
                                if (cidx >= 0 && cidx < num_wild) persist_wild_beaten((uint32_t)wild[cidx].spawner);
                            }
                            float last_x = battle_scene->player_x(), last_y = battle_scene->player_y();
                            BattleSpoils spoils = battle_scene->spoils();   // the pack's so far, for the last fight's rewards
                            delete battle_scene;
                            battle_scene = nullptr;
                            if (victory && battle_queue_idx + 1 < battle_queue_count) {
                                battle_queue_idx++;
                                battle_scene = new BattleScene(&player, battle_queue[battle_queue_idx],
                                                               true, last_x, last_y);
                                battle_scene->set_more_after(battle_queue_idx + 1 < battle_queue_count);
                                battle_scene->carry_spoils(spoils);
                            } else {
                                post_battle_t = 1.0f;
                                // Re-activate any queued enemies that were never fought --
                                // and, got away from, the one fought too: it stays, whole.
                                // Those stand shy a while (ESCAPE_GRACE), so the player
                                // can walk off before any of them can start a fight again.
                                const float ESCAPE_GRACE = 4.0f;
                                for (int qi = battle_queue_idx + (escaped ? 0 : 1); qi < battle_queue_count; qi++) {
                                    int cidx = battle_queue_chaser_idx[qi];
                                    DungeonChaser* ch = state_after_battle == STATE_OVERWORLD
                                        ? (cidx >= 0 && cidx < num_wild    ? &wild[cidx]    : nullptr)
                                        : (cidx >= 0 && cidx < num_chasers ? &chasers[cidx] : nullptr);
                                    if (!ch) continue;
                                    ch->active = true;
                                    if (escaped) {
                                        ch->shy = ESCAPE_GRACE;
                                        ch->chasing = false;
                                        ch->aggro_timer = 0;
                                        ch->ax = ch->x; ch->ay = ch->y;
                                        ch->hx = ch->hy = ch->poll = 0;
                                    }
                                }
                                // The charm in a dungeon: back inside the entrance used,
                                // every chaser's chase called off, as the charm does outside a fight.
                                if (escaped && by_charm && state_after_battle == STATE_DUNGEON &&
                                    dng_arrival_valid &&
                                    dungeon_escape_to(&dplayer, &player, &dmap, dng_arrival_x, dng_arrival_y)) {
                                    for (int ci = 0; ci < num_chasers; ci++) {
                                        auto& ch = chasers[ci];
                                        ch.chasing = false;
                                        ch.aggro_timer = 0;
                                        ch.ax = ch.x; ch.ay = ch.y;
                                        ch.hx = ch.hy = ch.poll = 0;
                                    }
                                    camera_follow(&cam, dplayer.x, dplayer.y, (float)player.width, (float)player.height);
                                    dungeon_frame_camera(&dmap, &cam);
                                }
                                battle_queue_count = 0;
                                battle_queue_idx   = 0;
                                state = state_after_battle;
                                state_after_battle = STATE_OVERWORLD;
                                // Beaten: wake at home, whole again and cured. Nothing
                                // is lost (user); the dungeon regrows on the next visit.
                                // The night's fight, however it went: he lies out cold by
                                // the water while the hand takes the dog, then black and
                                // the next morning, in bed (INTRO_TAKEN, the user).
                                bool night_over = intro_stage() == INTRO_FIGHT;
                                if (night_over) intro_taken_begin();
                                if (defeat || night_over) {
                                    player.stats.hp     = player.stats.max_hp;
                                    player.poisoned     = 0;
                                    player.poison_timer = 0.0f;
                                    oxygen = 1.0f; oxy_hurt_t = 0.0f;
                                    if (night_over) player.facing = FACE_DOWN;
                                    else wake_at_home();
                                    if (!night_over) {
                                        pickup_note = "YOU WAKE UP AT HOME";
                                        pickup_note_t = 2.0f;
                                    }
                                }
                            }
                        }
                    }
                }
                break;

            case STATE_DUNGEON: {
                if (!actors_paused() && pre_battle_timer < 0.0f) {
                    HarvestResult dng_harvest = {};
                    dungeon_player_update(&dplayer, &player, &world_input, dt, &dmap, &cam, dbg_noclip, &dng_harvest);
                    floattext_spawn_from_harvest(&cur_float, &dng_harvest);
                    for (int i = 0; i < dng_harvest.count; i++)   // a vein or a rock broken open
                        if (dng_harvest.hits[i].destroyed) { dng_chase_cache.clear(); break; }
                    if (dplayer.picked_item >= 0 || dplayer.picked_gold > 0) {
                        Item it = dplayer.picked_item >= 0 ? (Item)dplayer.picked_item : ITEM_GOLD;
                        int  n  = dplayer.picked_item >= 0 ? 1 : dplayer.picked_gold;
                        say_chest(&it, &n, 1);
                    }
                }

                float dpcx = dplayer.x + player.width  * 0.5f;
                float dpcy = dplayer.y + player.height * 0.5f;
                cam.zoom = dmap.type == DUNGEON_ENT_OASIS ? 1.0f : zoom_levels[zoom_idx];   // the oasis is one screen tall
                camera_follow(&cam, dplayer.x, dplayer.y, (float)player.width, (float)player.height);
                dungeon_frame_camera(&dmap, &cam);

                if (pre_battle_timer >= 0.0f) {
                    pre_battle_tick(actors_paused() ? 0.0f : dt, STATE_DUNGEON);
                } else if (actors_paused() || post_battle_t > 0.0f || room_t >= 0.0f) {
                    // Just back from a fight, or on the stairs: everyone holds a beat, so the
                    // next battle can't start before the player can move.
                } else {
                    // Update chasers, EarthBound's way. One ambles until you are inside
                    // the shipped screen (1.0x: 320x240 px either way from you, whatever
                    // the test zoom shows), turns to look and holds 12 frames (none if
                    // one near it is running already), then runs at you, leading you
                    // (chase_lead), re-aiming every 4 frames, and forgets you
                    // once you are a quarter screen past its edge. Touching any one,
                    // ambling or not, starts the fight.
                    const float TRIGGER_DIST2 = ACTOR_TOUCH * ACTOR_TOUCH;
                    const float SEE_W  = LOGICAL_W * 0.5f, SEE_H  = LOGICAL_H * 0.5f;
                    const float LOSE_W = SEE_W * 1.5f,     LOSE_H = SEE_H * 1.6f;   // EB forgets ~25% W / 30% H past the edge
                    // Chasers are drawn 14px wide; keep their centres this far
                    // apart so a pack never stacks into a single square.
                    const float CHASER_SEP    = 16.0f;

                    auto in_box = [&](const DungeonChaser& c, float w, float h) {
                        return fabsf(dpcx - c.x) <= w && fabsf(dpcy - c.y) <= h;
                    };
                    auto on_lit = [&](const DungeonChaser& c) {
                        int tx = (int)(c.x / DMAP_TILE), ty = (int)(c.y / DMAP_TILE);
                        return tx >= 0 && tx < DMAP_W && ty >= 0 && ty < DMAP_H && dmap.visible[ty][tx];
                    };
                    // Seen: on screen and in a lit region, so one behind the next
                    // room's wall never locks on.
                    auto sees = [&](const DungeonChaser& c) { return on_lit(c) && in_box(c, SEE_W, SEE_H); };
                    // Where a chaser may stand: a walker's feet are the player's box
                    // (its centre is the box's), asked of the same drawn ground; a
                    // flier only has to be on the map.
                    auto fits = [&](const DungeonChaser& c, float wx, float wy) {
                        if (enemy_flies(c.enemy_id))
                            return wx >= 0 && wx < DMAP_W * DMAP_TILE && wy >= 0 && wy < DMAP_H * DMAP_TILE;
                        return can_occupy(&dmap, wx - (HB_X1 + HB_X2) * 0.5f, wy - (HB_Y1 + HB_Y2) * 0.5f, dungeon_solid_at);
                    };
                    // A step of (dx, dy): a walker slides along walls as the player does.
                    auto step = [&](DungeonChaser& c, float dx, float dy) {
                        if (enemy_flies(c.enemy_id)) {
                            if (!fits(c, c.x + dx, c.y + dy)) return false;
                            c.x += dx; c.y += dy;
                            return true;
                        }
                        float fx = c.x - (HB_X1 + HB_X2) * 0.5f, fy = c.y - (HB_Y1 + HB_Y2) * 0.5f;
                        bool moved = move_feet(&dmap, &fx, &fy, dx, dy, dungeon_solid_at);
                        c.x = fx + (HB_X1 + HB_X2) * 0.5f; c.y = fy + (HB_Y1 + HB_Y2) * 0.5f;
                        return moved;
                    };

                    bool searched = false;   // one way searched for a frame (chase_aim)
                    float pvx, pvy;
                    player_vel(dng_track, dpcx - dng_track.x, dpcy - dng_track.y, dpcx, dpcy, dt, pvx, pvy);
                    auto flat_delta = [](float x, float y, float& dx, float& dy) { dx = x; dy = y; };
                    for (int ci = 0; ci < num_chasers; ci++) {
                        DungeonChaser& ch = chasers[ci];
                        if (!ch.active) continue;
                        if (ch.shy > 0.0f) { ch.shy -= dt; continue; }   // just got away from it: it stands

                        // Lost you: it ambles where it stands.
                        if (ch.chasing && !(on_lit(ch) && in_box(ch, LOSE_W, LOSE_H))) {
                            ch.chasing = false;
                            ch.ax = ch.x; ch.ay = ch.y;
                        }

                        float cdx = dpcx - ch.x, cdy = dpcy - ch.y;
                        float dist2 = cdx*cdx + cdy*cdy;

                        if (dist2 < TRIGGER_DIST2 && chase_test && !chase_test_battle) {
                            // The test room: counted, a flash, and back where it was let loose.
                            if (ch.flash <= 0.0f) chase_test_touches++;
                            ch.flash = 0.3f;
                            ch.x = ch.ax = ch.sx; ch.y = ch.ay = ch.sy;
                            ch.chasing = false;
                            ch.pause = 0.5f;
                            continue;
                        }
                        if (dist2 < TRIGGER_DIST2) {
                            ch.active = false;

                            // Snapshot queue: touching enemy first, then up to 2 nearest
                            // other chasers that can see the player.
                            battle_queue_count = 0;
                            battle_queue_idx   = 0;
                            battle_queue_chaser_idx[0] = battle_queue_chaser_idx[1] = battle_queue_chaser_idx[2] = -1;
                            battle_queue_chaser_idx[0] = ci;   // so its win is recorded (persist.h)
                            battle_queue[battle_queue_count++] = ch.enemy_id;
                            flash_entries[0] = { ch.x, ch.y, ch.enemy_id, ch.face };

                            struct { float d2; int enemy_id; int idx; } cands[MAX_CHASERS];
                            int nc = 0;
                            for (int cj = 0; cj < num_chasers; cj++) {
                                if (cj == ci) continue;
                                DungeonChaser& o = chasers[cj];
                                if (!o.active || !o.chasing || !sees(o)) continue;
                                float odx = dpcx - o.x, ody = dpcy - o.y;
                                cands[nc++] = { odx*odx + ody*ody, o.enemy_id, cj };
                            }
                            for (int a = 1; a < nc; a++) {
                                auto tmp = cands[a];
                                int b = a - 1;
                                while (b >= 0 && cands[b].d2 > tmp.d2) { cands[b+1] = cands[b]; b--; }
                                cands[b+1] = tmp;
                            }
                            for (int k = 0; k < nc && battle_queue_count < 3; k++) {
                                if (battle_queued(cands[k].enemy_id)) continue;   // the same fight twice: it steps back
                                const DungeonChaser& o = chasers[cands[k].idx];
                                flash_entries[battle_queue_count] = { o.x, o.y, o.enemy_id, o.face };
                                battle_queue_chaser_idx[battle_queue_count] = cands[k].idx;
                                battle_queue[battle_queue_count++] = cands[k].enemy_id;
                                chasers[cands[k].idx].active = false;
                            }

                            // Clear every other active chaser that can see the player,
                            // not just the ones joining this fight, so finishing this
                            // encounter doesn't immediately chain into another one with
                            // whoever else was standing nearby.
                            for (int cj = 0; cj < num_chasers; cj++) {
                                if (cj == ci) continue;
                                DungeonChaser& o = chasers[cj];
                                if (o.active && sees(o)) o.active = false;
                            }

                            flash_count       = battle_queue_count;
                            pre_battle_timer  = 0.0f;
                            audio_play(SFX_BATTLE_START);   // with the first flash
                            break;
                        }

                        bool seen = chase_aim(ch, sees(ch), dpcx, dpcy, cdx, cdy, LOSE_W, LOSE_H, dt, &dng_chase_cache, &searched,
                                              [&](float x, float y) { return fits(ch, x, y); });
                        chase_lead(ch, pvx, pvy, cdx, cdy);
                        float sp = chase_tick(ch, seen, seen && chase_alerted(ch, chasers, num_chasers, flat_delta), cdx, cdy, dt, fits);
                        if (!ch.chasing || ch.aggro_timer > 0.0f) continue;
                        // The leg, blended with a short-range push away from any other
                        // chaser it is crowding, so they flow around each other instead
                        // of merging.
                        float mvx = ch.hx, mvy = ch.hy;
                        for (int cj = 0; cj < num_chasers; cj++) {
                            if (cj == ci) continue;
                            const DungeonChaser& o = chasers[cj];
                            if (!o.active) continue;
                            float sx = ch.x - o.x, sy = ch.y - o.y;
                            float sd2 = sx*sx + sy*sy;
                            if (sd2 >= CHASER_SEP * CHASER_SEP) continue;
                            if (sd2 < 0.0001f) { sx = 1.0f; sy = 0.0f; sd2 = 1.0f; }
                            float sd = sqrtf(sd2);
                            float w  = (CHASER_SEP - sd) / CHASER_SEP;  // 1 when coincident
                            mvx += (sx / sd) * w * 1.5f;
                            mvy += (sy / sd) * w * 1.5f;
                        }
                        float mvl = sqrtf(mvx*mvx + mvy*mvy);
                        if (mvl > 0.0001f) { mvx /= mvl; mvy /= mvl; }

                        step(ch, mvx * sp * dt, mvy * sp * dt);
                    }

                    // Hard separation: push overlapping pairs apart until nothing
                    // overlaps, so what gets drawn this frame never shows two
                    // chasers merged. This is a relaxation, and one sweep only
                    // propagates a correction one link along a chain -- a pack
                    // crammed into a corridor needs many sweeps to spread out, so
                    // the cap is high and the loop exits as soon as it is clean.
                    // In the common case (nothing touching) that costs one sweep.
                    if (pre_battle_timer < 0.0f) {
                        // Slide per-axis, so a corridor wall blocking one
                        // component doesn't discard the whole correction.
                        auto shove = [&](DungeonChaser& C, float dx, float dy) {
                            if (fits(C, C.x + dx, C.y + dy)) {
                                C.x += dx; C.y += dy; return true;
                            }
                            bool moved = false;
                            if (dx != 0.0f && fits(C, C.x + dx, C.y)) { C.x += dx; moved = true; }
                            if (dy != 0.0f && fits(C, C.x, C.y + dy)) { C.y += dy; moved = true; }
                            return moved;
                        };

                        for (int pass = 0; pass < 32; pass++) {
                            bool overlapped = false;
                            for (int a = 0; a < num_chasers; a++) {
                                if (!chasers[a].active) continue;
                                for (int b = a + 1; b < num_chasers; b++) {
                                    if (!chasers[b].active) continue;
                                    DungeonChaser& A = chasers[a];
                                    DungeonChaser& B = chasers[b];
                                    float sx = B.x - A.x, sy = B.y - A.y;
                                    float d2 = sx*sx + sy*sy;
                                    if (d2 >= CHASER_SEP * CHASER_SEP) continue;
                                    overlapped = true;
                                    float d = sqrtf(d2);
                                    if (d < 0.0001f) {
                                        // Coincident: vary the direction by index so
                                        // a whole stack doesn't unfold along one axis.
                                        float ang = (float)((a * 7 + b) % 16) / 16.0f * 6.28318f;
                                        sx = cosf(ang); sy = sinf(ang); d = 1.0f;
                                    }
                                    float ux = sx / d, uy = sy / d;
                                    float half = (CHASER_SEP - d) * 0.5f;
                                    bool a_moved = shove(A, -ux * half, -uy * half);
                                    bool b_moved = shove(B,  ux * half,  uy * half);
                                    // Whatever one side couldn't take, give to the other.
                                    if (!a_moved) shove(B,  ux * half,  uy * half);
                                    if (!b_moved) shove(A, -ux * half, -uy * half);
                                }
                            }
                            if (!overlapped) break;
                        }
                    }
                }
                if (state == STATE_BATTLE) break;

                // Background matches wall colour so map edges blend in
                fc_draw_color(plat.renderer, 5, 5, 8, 255);
                SDL_RenderClear(plat.renderer);

                SDL_Rect drown_vp;
                hurt_shake_begin(plat.renderer, drown_t, &drown_vp);     // drowning: hurt as a fight shows it
                dungeon_draw(&dmap, &dplayer, &cam, plat.renderer);
                if (dbg_grid) {
                    dungeon_draw_debug_grid(&dmap, &cam, plat.renderer);
                    draw_hitboxes(&cam, dplayer.x, dplayer.y,
                        [&](float x, float y) { return dungeon_way_at(&dmap, x, y) >= 0 &&
                                                      can_occupy(&dmap, x - (HB_X1 + HB_X2) * 0.5f, y - (HB_Y1 + HB_Y2) * 0.5f, dungeon_solid_at); });
                    for (int ci = 0; ci < num_chasers; ci++)
                        if (chasers[ci].active) draw_actor_hitbox(&cam, chasers[ci].x, chasers[ci].y);
                }
                {
                    StoryWhere dw = { STATE_DUNGEON, map, -1, -1, &player };
                    notes_tick(dw, &dmap, &cam, dplayer.x + (HB_X1 + HB_X2) * 0.5f, dplayer.y + (HB_Y1 + HB_Y2) * 0.5f,
                               pre_battle_timer < 0.0f && post_battle_t <= 0.0f, game_in);
                }
                if (!dungeon_draw_swimmer(&dmap, &dplayer, &player, &cam, plat.renderer)) {
                    if (bike_sprite && item_bike_worn(&player) && !dplayer.climbing)
                        player_draw_bike(&player, dplayer.x, dplayer.y, &cam, plat.renderer, bike_sprite);
                    else player_draw(&player, dplayer.x, dplayer.y, &cam, plat.renderer, player_sprite, dplayer.swing.body_frame);
                }
                dungeon_draw_front(&dmap, &dplayer, &cam, plat.renderer);
                dungeon_draw_swing(&dplayer, &cam, plat.renderer);

                // --- Floating resource text ---
                floattext_update_draw(&cur_float, dt, &cam, plat.renderer);

                // Draw active chasers
                for (int ci = 0; ci < num_chasers; ci++) {
                    if (chasers[ci].active) draw_chaser(&cam, chasers[ci], chasers[ci].flash > 0.0f);
                    if (chasers[ci].flash > 0.0f) chasers[ci].flash -= dt;
                }
                hurt_shake_end(plat.renderer, &drown_vp);
                hurt_flash(plat.renderer, drown_t, 640, 480);

                battle_veil_draw(&cam);

                // The chase test room's picker: [ ] the enemy, of those with a
                // done mini, easiest first (chase_test_order; Shift by tens), P one
                // let loose on your floor, O on the other, BACKSPACE clears, N
                // battles on a touch or not. A spot is a floor tile at least four
                // away, the nearest ring that has any, one of them at random.
                if (chase_test && !dbg_open && !menu.open && !dlg_text && pre_battle_timer < 0.0f) {
                    int tens = (input_down(&in, SDL_SCANCODE_LSHIFT) || input_down(&in, SDL_SCANCODE_RSHIFT)) ? 10 : 1;
                    int step = input_pressed(&in, SDL_SCANCODE_RIGHTBRACKET) - input_pressed(&in, SDL_SCANCODE_LEFTBRACKET);
                    chase_test_pos = ((chase_test_pos + step * tens) % chase_test_n + chase_test_n) % chase_test_n;
                    chase_test_id = chase_test_order[chase_test_pos];
                    if (input_pressed(&in, SDL_SCANCODE_N)) chase_test_battle = !chase_test_battle;
                    if (input_pressed(&in, SDL_SCANCODE_BACKSPACE)) num_chasers = 0;
                    bool here = input_pressed(&in, SDL_SCANCODE_P), there = input_pressed(&in, SDL_SCANCODE_O);
                    if ((here || there) && num_chasers < MAX_CHASERS) {
                        auto tier_at = [&](int tx, int ty) {
                            if (tx < 0 || tx >= DMAP_W || ty < 0 || ty >= DMAP_H) return -1;
                            int r = dmap.region[ty][tx] - 1;
                            return r >= 0 && r < dmap.num_tree_floors ? (int)dmap.tree_floors[r].t : -1;
                        };
                        int ptx = (int)(dpcx / DMAP_TILE), pty = (int)(dpcy / DMAP_TILE);
                        int mine = tier_at(ptx, pty);
                        bool flies = enemy_flies(chase_test_id);
                        int cand[256][2], nc = 0;
                        for (int rad = 4; rad < 60 && nc == 0; rad++)
                            for (int dy = -rad; dy <= rad; dy++)
                                for (int dx = -rad; dx <= rad; dx++) {
                                    if (abs(dx) != rad && abs(dy) != rad) continue;   // the ring only
                                    int tx = ptx + dx, ty = pty + dy, t = tier_at(tx, ty);
                                    if (t < 0 || (here ? t != mine : t == mine)) continue;
                                    float cx = tx * DMAP_TILE + DMAP_TILE * 0.5f, cy = ty * DMAP_TILE + DMAP_TILE * 0.5f;
                                    if (!flies && !can_occupy(&dmap, cx - (HB_X1 + HB_X2) * 0.5f, cy - (HB_Y1 + HB_Y2) * 0.5f, dungeon_solid_at)) continue;
                                    if (nc < 256) { cand[nc][0] = tx; cand[nc][1] = ty; nc++; }
                                }
                        if (nc > 0) {
                            int k = rand() % nc;
                            float cx = cand[k][0] * DMAP_TILE + DMAP_TILE * 0.5f, cy = cand[k][1] * DMAP_TILE + DMAP_TILE * 0.5f;
                            DungeonChaser c = { cx, cy, chase_test_id, true, false, 0.0f,
                                                rand() % 4, 0.0f, cx, cy, 0.0f, 0.0f, 0.0f, 0.0f, -1 };
                            c.sx = cx; c.sy = cy;
                            chasers[num_chasers++] = c;
                        }
                    }
                }

                // The catacombs' holes and ladders, taken by walking onto them.
                if (dungeon_link_name(&dmap, &dplayer)) {
                    if (room_taken(SFX_STAIRS)) {
                        dungeon_take_link(&dmap, &dplayer);
                        camera_follow(&cam, dplayer.x, dplayer.y, (float)player.width, (float)player.height);
                    }
                }

                // DNG_ENTRY tile — exit back to the overworld entrance we came from.
                if (dplayer.at_entry) {
                    if (room_taken(SFX_STAIRS)) {
                        if (!chase_test)
                            dungeon_explored_cache[current_dng_seed].assign(
                                &dmap.explored[0][0], &dmap.explored[0][0] + DMAP_H * DMAP_W);
                        chase_test = false;
                        // Leave by the portal walked into. A cave has one
                        // per mouth, so which one you are on is the whole question,
                        // and the old pair of destinations could only answer it for
                        // two. Falls back to the pair when a portal carries no
                        // destination of its own.
                        int land_x = dng_entry_portal_x, land_y = dng_entry_portal_y;
                        if (dplayer.at_way >= 0 && dmap.portals[dplayer.at_way].ow_x >= 0) {
                            land_x = dmap.portals[dplayer.at_way].ow_x;
                            land_y = dmap.portals[dplayer.at_way].ow_y;
                        }
                        overworld_stand_before_entrance(&ow, &player, map, land_x, land_y);
                        state = STATE_OVERWORLD;
                    }
                }

                // DNG_EXIT tile — exit to the connected overworld entrance (or back if none).
                if (dplayer.at_exit) {
                    if (room_taken(SFX_STAIRS)) {
                        if (!chase_test)
                            dungeon_explored_cache[current_dng_seed].assign(
                                &dmap.explored[0][0], &dmap.explored[0][0] + DMAP_H * DMAP_W);
                        chase_test = false;
                        // Leave by the portal walked into. A cave has one
                        // per mouth, so which one you are on is the whole question,
                        // and the old pair of destinations could only answer it for
                        // two. Falls back to the pair when a portal carries no
                        // destination of its own.
                        int land_x = dng_exit_portal_x, land_y = dng_exit_portal_y;
                        if (dplayer.at_way >= 0 && dmap.portals[dplayer.at_way].ow_x >= 0) {
                            land_x = dmap.portals[dplayer.at_way].ow_x;
                            land_y = dmap.portals[dplayer.at_way].ow_y;
                        }
                        overworld_stand_before_entrance(&ow, &player, map, land_x, land_y);
                        state = STATE_OVERWORLD;
                    }
                }


                if (chase_test) {
                    // What is picked and how the room stands, down the bottom left.
                    const int id = chase_test_id;
                    char l1[96], l2[96], l3[96];
                    SDL_snprintf(l1, sizeof(l1), "CHASE TEST  [ ] PICK  P HERE  O OTHER FLOOR  BKSP CLEAR  N BATTLE");
                    static const char* const TIER_LABEL[] = { "UNSET", "STARTER", "LOW", "MEDIUM", "UPPER",
                                                              "HARD", "SEVERE", "ELITE", "BOSS 1", "BOSS 2", "BOSS 3" };
                    SDL_snprintf(l2, sizeof(l2), "#%d %s   %s   %s   %s", id, ENEMY_NAMES[id],
                                 TIER_LABEL[enemy_tier(id)],
                                 enemy_flies(id) ? "FLIES" : "WALKS",
                                 id < 100 && mini_done[id] ? "MINI" : "NO MINI: SHEET");
                    SDL_snprintf(l3, sizeof(l3), "BATTLE ON TOUCH: %s   TOUCHES: %d   OUT: %d",
                                 chase_test_battle ? "ON" : "OFF", chase_test_touches, num_chasers);
                    SDL_SetRenderDrawBlendMode(plat.renderer, SDL_BLENDMODE_BLEND);
                    fc_draw_color(plat.renderer, 0, 0, 0, 200);
                    SDL_Rect bg = { 0, 432, 640, 48 };
                    SDL_RenderFillRect(plat.renderer, &bg);
                    SDL_SetRenderDrawBlendMode(plat.renderer, SDL_BLENDMODE_NONE);
                    draw_text(plat.renderer, l1, 6, 436, 1, 180, 180, 180);
                    draw_text(plat.renderer, l2, 6, 450, 1, 255, 255, 80);
                    draw_text(plat.renderer, l3, 6, 464, 1, chase_test_battle ? 255 : 180, chase_test_battle ? 120 : 180, chase_test_battle ? 120 : 180);
                }

                if (input_pressed(&in, SDL_SCANCODE_M) && !menu.open && !battle_list_open && !trial_open)   // as above
                    map_open = !map_open;

                if (map_open) {
                    dungeon_minimap_draw(&dmap, &dplayer, plat.renderer, 640, 480, dbg_show_all);

                    if (debug && in.mouse_left_pressed) {   // click to warp: testing only
                        float wx, wy;
                        if (dungeon_minimap_click_to_world(&dmap, 640, 480, in.mouse_x, in.mouse_y,
                                                           dbg_show_all, &wx, &wy)) {
                            dplayer.x = wx;
                            dplayer.y = wy;
                            map_open = false;
                        }
                    }
                }

                // ESC out of a dungeon or a house from anywhere: a test shortcut.
                if (debug && !dbg_open && !menu.open && input_pressed(&in, SDL_SCANCODE_ESCAPE)) {
                    if (!chase_test)
                        dungeon_explored_cache[current_dng_seed].assign(
                            &dmap.explored[0][0], &dmap.explored[0][0] + DMAP_H * DMAP_W);
                    chase_test = false;
                    state = STATE_OVERWORLD;
                }
                break;
            }

            case STATE_INTERIOR: {
                // Interior fills the screen 1:1 — identity camera.
                Camera icam = {};
                icam.zoom = 1.0f;
                icam.screen_w = LOGICAL_W;
                icam.screen_h = LOGICAL_H;

                if (pre_battle_timer >= 0.0f) {
                    pre_battle_tick(actors_paused() ? 0.0f : dt, STATE_INTERIOR);
                    if (state == STATE_BATTLE) break;
                } else if (!actors_paused()) {
                    interior_player_update(&iplayer, &player, game_in, dt, &imap);
                    // Test enemies: they stand on their spots, facing you, each in
                    // its mini (the user: "dont have the enemies move in the
                    // house"). Walk into one and they all fight, as a dungeon pack
                    // does -- the one touched first, then by distance, each
                    // flashing in that order. Armed again once the player is off
                    // all of them.
                    float pcx = iplayer.x + player.width  * 0.5f;
                    float pcy = iplayer.y + player.height * 0.5f;
                    auto d2 = [&](const DungeonChaser& te) {
                        return (pcx - te.x) * (pcx - te.x) + (pcy - te.y) * (pcy - te.y);
                    };
                    int hit = -1;
                    for (int i = 0; i < TEST_N && imap.id == 0; i++)   // the starting house only
                        if (d2(test_ch[i]) < ACTOR_TOUCH * ACTOR_TOUCH) hit = i;
                    if (hit < 0) {
                        test_armed = true;
                    } else if (test_armed && post_battle_t <= 0.0f) {
                        test_armed = false;
                        int order[3] = { 0, 1, 2 };       // a pack is at most 3
                        int n = TEST_N < 3 ? TEST_N : 3;
                        for (int a = 0; a < n; a++)       // nearest first: the touched one leads
                            for (int b = a + 1; b < n; b++)
                                if (d2(test_ch[order[b]]) < d2(test_ch[order[a]]))
                                    { int t = order[a]; order[a] = order[b]; order[b] = t; }
                        for (int q = 0; q < n; q++) {
                            const DungeonChaser& te = test_ch[order[q]];
                            battle_queue[q]            = te.enemy_id;
                            battle_queue_chaser_idx[q] = -1;
                            flash_entries[q]           = { te.x, te.y, te.enemy_id, te.face };
                        }
                        battle_queue_count = flash_count = n;
                        battle_queue_idx   = 0;
                        pre_battle_timer   = 0.0f;
                        audio_play(SFX_BATTLE_START);   // with the first flash
                    }
                }

                fc_draw_color(plat.renderer, 5, 5, 8, 255);
                SDL_RenderClear(plat.renderer);

                {                                    // a barn's chest stands open once opened
                    float chx, chy;
                    interior_set_chest_open(entered_door >= 0 && entered_door < map->num_doors && interior_chest(&imap, &chx, &chy) &&
                                            persist_barn_chest_has(tilemap_tile_key(map->doors[entered_door].x, map->doors[entered_door].y)));
                }
                interior_draw(&imap, plat.renderer, tilemap_get_town_tex());
                // The opening chest, beside the plant: the makings of the boy's
                // first knife (he starts with none; the user, 2026-11-08), and
                // a nudge to make it. Opened once a game (StoryFlags::home).
                // Not on the intro's night: the dog's bowl stands there
                // (house0_intro_design.py).
                bool chest_opened = (story_flags()->home & STORY_H_CHEST) != 0;
                if (imap.id == 0 && !intro_night()) {
                    SDL_Rect src = { (CHEST_COL + (chest_opened ? 1 : 0)) * 16, CHEST_ROW * 16, 16, 16 };
                    SDL_Rect dst = { DEBUG_CHEST_X, DEBUG_CHEST_Y, IMAP_TILE, IMAP_TILE };
                    if (SDL_Texture* sheet = tilemap_get_town_tex())
                        SDL_RenderCopy(plat.renderer, sheet, &src, &dst);
                    float dx = iplayer.x + (HB_X1 + HB_X2) * 0.5f - (DEBUG_CHEST_X + IMAP_TILE * 0.5f);
                    float dy = iplayer.y + (HB_Y1 + HB_Y2) * 0.5f - (DEBUG_CHEST_Y + IMAP_TILE * 0.5f);
                    if (!chest_opened && !dlg_text && pre_battle_timer < 0.0f && dx * dx + dy * dy < 48.0f * 48.0f) {
                        draw_textbox(plat.renderer, "OPEN", 255, 255, 255);
                        if (input_pressed(game_in, SDL_SCANCODE_Z) || input_pressed(game_in, SDL_SCANCODE_RETURN) ||
                            input_pressed(game_in, SDL_SCANCODE_SPACE)) {
                            story_flags()->home |= STORY_H_CHEST;
                            // The knife's recipe (craft_catalog.inc): 2 wood, 3 of an ore (stone is
                            // one), and its book to know how.
                            const Item items[] = { ITEM_WOOD, ITEM_STONE, ITEM_KNIFE_BOOK };
                            const int counts[] = { 2, 3, 1 };
                            const int n = (int)(sizeof items / sizeof items[0]);
                            for (int i = 0; i < n; i++) { item_slot(&player, items[i]) += counts[i]; item_mark_found(&player, items[i]); }
                            say_chest(items, counts, n, "Someone left these out for you.");
                            input_consume(&in, SDL_SCANCODE_Z);
                            input_consume(&in, SDL_SCANCODE_RETURN);
                            input_consume(&in, SDL_SCANCODE_SPACE);
                        }
                    }
                }


                // The story's people in this room (src/story.cpp): the player's
                // own sprite in another colour until they have faces of their own.
                StoryWhere  where = { STATE_INTERIOR, map, imap.id, entered_door, &player, debug };
                StoryNpcPos npcs[4];
                int         nn = story_npcs_here(where, npcs, 4);
                // The player walks through everyone: whoever's feet are lower is in front.
                auto draw_npcs = [&](bool in_front) {
                    SDL_SetTextureColorMod(player_sprite, 255, 190, 110);
                    for (int i = 0; i < nn; i++) {
                        // one asleep in a bed is as deep as the bed's front edge, not where they got in
                        float bed_y, key = resident_in_bed(npcs[i], &bed_y) ? bed_y - HB_Y2 : npcs[i].y;
                        if ((key > iplayer.y) != in_front) continue;
                        if (!story_npc_draw(npcs[i], plat.renderer, &icam))
                            player_draw(&player, npcs[i].x, npcs[i].y, &icam, plat.renderer, player_sprite,
                                        story_npc_facing(npcs[i]));
                        interior_draw_over_player(&imap, plat.renderer, npcs[i].x, npcs[i].y,
                                                  28, 40, npcs[i].y + HB_Y2);
                    }
                    SDL_SetTextureColorMod(player_sprite, 255, 255, 255);
                };
                draw_npcs(false);
                {
                    float nfx = iplayer.x + (HB_X1 + HB_X2) * 0.5f, nfy = iplayer.y + (HB_Y1 + HB_Y2) * 0.5f;
                    bool near_person = false;
                    for (int i = 0; i < nn; i++) {
                        if (!story_npc_can_talk(npcs[i])) continue;
                        float tx, ty;
                        story_npc_talk_point(npcs[i], &tx, &ty);
                        float ndx = nfx - tx, ndy = nfy - ty;
                        if (ndx * ndx + ndy * ndy < 40.0f * 40.0f) near_person = true;
                    }
                    notes_tick(where, nullptr, &icam, nfx, nfy, !near_person && !iplayer.at_exit && pre_battle_timer < 0.0f, game_in);
                }
                for (int i = 0; i < TEST_N && pre_battle_timer < 0.0f && imap.id == 0; i++)   // the flashes draw them; the starting house only
                    draw_chaser(&icam, test_ch[i]);
                // The intro's dog: behind the boy or in front, by whose feet are lower.
                float dog_fx, dog_fy;
                intro_dog_update(map, imap.id, iplayer.x + (HB_X1 + HB_X2) * 0.5f, iplayer.y + HB_Y2, actors_paused() ? 0.0f : dt);
                bool dog_here = intro_dog_feet(&dog_fx, &dog_fy);
                float wake_fx, wake_fy;
                if (intro_take_wake(&wake_fx, &wake_fy)) {   // he wakes: up, beside his bed
                    iplayer.x = wake_fx - (HB_X1 + HB_X2) * 0.5f;
                    iplayer.y = wake_fy - HB_Y2;
                    player.facing = FACE_DOWN;
                }
                auto draw_dog = [&]() {
                    intro_dog_draw(plat.renderer, &icam);
                    interior_draw_over_player(&imap, plat.renderer, dog_fx - 12.0f, dog_fy - 24.0f, 24.0f, 24.0f, dog_fy);
                };
                if (dog_here && dog_fy <= iplayer.y + HB_Y2) draw_dog();
                float boy_fx, boy_fy, boy_lift;
                int   boy_frame;
                if (intro_boy_scripted(&boy_fx, &boy_fy, &boy_lift, &boy_frame)) {   // the night: out of bed
                    iplayer.x = boy_fx - (HB_X1 + HB_X2) * 0.5f;
                    iplayer.y = boy_fy - HB_Y2;
                    player_draw(&player, iplayer.x, iplayer.y - boy_lift, &icam, plat.renderer, player_sprite, boy_frame);
                }
                else if (intro_holds_player()) intro_draw_sleeper(plat.renderer, &icam);   // asleep in his bed
                else if (bike_sprite && item_bike_worn(&player))
                    player_draw_bike(&player, iplayer.x, iplayer.y, &icam, plat.renderer, bike_sprite);
                else player_draw(&player, iplayer.x, iplayer.y, &icam, plat.renderer, player_sprite);
                draw_npcs(true);
                interior_draw_over_player(&imap, plat.renderer, iplayer.x, iplayer.y,
                                          (float)player.width, (float)player.height, iplayer.y + HB_Y2);
                if (dog_here && dog_fy > iplayer.y + HB_Y2) draw_dog();
                intro_draw_night(plat.renderer, LOGICAL_W, LOGICAL_H, true);   // the foggy night, indoors until he wakes
                if (dbg_grid) {
                    draw_hitboxes(&icam, iplayer.x, iplayer.y,
                        [&](float x, float y) { return interior_at_exit(&imap, x, y); });   // the whole box, to the wall
                    for (int i = 0; i < TEST_N && imap.id == 0; i++)   // the starting house only
                        draw_actor_hitbox(&icam, test_ch[i].x, test_ch[i].y);
                }
                battle_veil_draw(&icam);

                // The door — out to the overworld, before the house's door.
                if (iplayer.at_exit) {
                    if (room_taken(SFX_DOOR_CLOSE)) {
                        // out at the door walked in by: a room is shared by every
                        // village house that opens it, so the room cannot say which
                        if (entered_door >= 0) overworld_stand_before_door_idx(&ow, &player, map, entered_door);
                        else overworld_stand_before_door(&ow, &player, map, imap.id);
                        state = STATE_OVERWORLD;
                    }
                }
                // Stairs: up or down to the house's other floor, by the fade the
                // overworld's stairs take; the feet arrive clear of the stairs there.
                else {
                    float sx = iplayer.x + (HB_X1 + HB_X2) * 0.5f, sy = iplayer.y + (HB_Y1 + HB_Y2) * 0.5f, ax, ay;
                    int face = FACE_DOWN;
                    int to = interior_stairs(&imap, sx, sy, &ax, &ay, &face);
                    if (to >= 0 && room_taken(SFX_STAIRS)) {
                        interior_load(&imap, to);
                        iplayer.x = ax - (HB_X1 + HB_X2) * 0.5f;
                        iplayer.y = ay - (HB_Y1 + HB_Y2) * 0.5f;
                        iplayer.at_exit = 0;
                        player.facing = face;   // away from the door come in by, into the room
                    }
                }

                float fcx = iplayer.x + (HB_X1 + HB_X2) * 0.5f;
                float fcy = iplayer.y + (HB_Y1 + HB_Y2) * 0.5f;
                // Standing by one of the story's people: TALK, and what they say
                // for the stage goes up in the speech box.
                for (int i = 0; i < nn && !dlg_text && !iplayer.at_exit; i++) {
                    if (!story_npc_can_talk(npcs[i])) continue;
                    float tx, ty;
                    story_npc_talk_point(npcs[i], &tx, &ty);
                    float ndx = fcx - tx, ndy = fcy - ty;
                    if (ndx * ndx + ndy * ndy >= 40.0f * 40.0f) continue;
                    draw_textbox(plat.renderer, "TALK", 255, 255, 255);
                    if (input_pressed(game_in, SDL_SCANCODE_RETURN) ||
                        input_pressed(game_in, SDL_SCANCODE_Z)      ||
                        input_pressed(game_in, SDL_SCANCODE_SPACE)) {
                        player.facing = facing_toward(-ndx, -ndy);   // the two turn to each other
                        story_npc_face(npcs[i], ndx, ndy);
                        const char* t = story_npc_line(npcs[i], where);
                        if(const auto* conversation=story_npc_conversation(npcs[i])) {
                            topic_active=true;topic_npc=npcs[i];topic_where=where;
                            topic_menu(conversation->prompt);
                        }
                        else if (const Shop* shop = story_npc_shop(npcs[i])) {  // a shopkeeper: what will it be
                            StoryNpcPos keeper = npcs[i];
                            if (story_npc_can_ask(keeper))      // the dog gone: asking after it in place of his chat (the user)
                            {
                                topic_where = where;   // kept past this frame, for the answer
                                ask(t, { "SHOP", "WHERE'S MY DOG?", "LEAVE" }, [&, shop, keeper](int pick) {
                                    if (pick == 0) game_menu_open_shop(&menu, shop->stock, shop->n);
                                    if (pick == 1) say(story_npc_dog_answer(keeper, &topic_where));   // and the way to somewhere over the water
                                });
                            }
                            else
                                ask(t, { "SHOP", "TALK", "LEAVE" }, [&, shop](int pick) {
                                    if (pick == 0) game_menu_open_shop(&menu, shop->stock, shop->n);
                                    if (pick == 1) say(shop->chat);
                                });
                        }
                        else if (t) say_or_ask_dog(npcs[i], t);
                        else { dlg_list = 0; dlg_where = where; }   // the debug speaker
                        input_consume(&in, SDL_SCANCODE_Z);
                        input_consume(&in, SDL_SCANCODE_RETURN);
                        input_consume(&in, SDL_SCANCODE_SPACE);
                    }
                    break;
                }

                if (debug && !dbg_open && !menu.open && input_pressed(&in, SDL_SCANCODE_ESCAPE))
                    state = STATE_OVERWORLD;
                break;
            }
        }

        if (chest_prompt && !dlg_text) draw_textbox(plat.renderer, "OPEN", 255, 255, 255);

        // Short pickup flash (docked, raft book, …). Chest loot uses speech below.
        if (pickup_note_t > 0.0f) {
            pickup_note_t -= dt;
            draw_textbox(plat.renderer, pickup_note, 255, 255, 80,
                         state == STATE_BATTLE && battle_scene && battle_scene->textbox_low());
        }
        if (late_prompt) {                         // TAKE NOTE, over the fog
            if (!dlg_text) draw_textbox(plat.renderer, late_prompt, 255, 255, 255);
            late_prompt = nullptr;
        }
        SDL_Rect dlg_box = {};
        if (dlg_text)
            dlg_box = draw_speech(plat.renderer, dlg_text, dlg_part, dlg_t, &dlg_state, dlg_strike, 0,
                        [&](int line, int x, int y) {
                            if (line < 1 || line > dlg_icon_n) return 0;
                            game_menu_draw_item(&menu, plat.renderer, dlg_icons[line - 1], x, y - 4, 24);
                            return 32;
                        });
        // Its choices, once it has typed out: a panel on the box's top right,
        // the main menu's cursor and yellow.
        if (dlg_text && dlg_choice_n && dlg_state == SPEECH_END) {
            draw_speech_choices(plat.renderer,dlg_box,dlg_choices,dlg_choice_n,dlg_choice);
        }

        // A scene change consumes the key that caused it. The prompts confirm on
        // input_pressed, but the overworld tool swings on input_down, so without
        // this the key is still held on the next frame and the press that walked
        // you out of a dungeon or closed a battle also swings at whatever
        // resource happens to be standing next to the door.
        // Any arrival (a door, a battle ending, a debug warp) starts unarmed.
        if (state != state_before) room_armed = false;
        else if (!on_room)         room_armed = true;

        if (state != state_before) {
            input_consume(&in, SDL_SCANCODE_RETURN);
            input_consume(&in, SDL_SCANCODE_Z);
            input_consume(&in, SDL_SCANCODE_SPACE);
        }

        // ── Top HUD bar, every state ──────────────────────────────────────────
        // Left: health, the stamina meter (the weapon refilling after an
        // attack) and EXP. Right: the enemy's name and health in battle, the
        // zoom slider everywhere else. Drawn last, so it stays up through the
        // battle transitions too.
        {
            float hp = (float)player.stats.hp, max_hp = (float)player.stats.max_hp;
            float stamina = 1.0f;
            const Enemy* foe = nullptr;
            const WeaponSwingState* sw = state == STATE_OVERWORLD ? &ow.swing
                                       : state == STATE_DUNGEON   ? &dplayer.swing : nullptr;
            bool poisoned = player.poisoned != 0;
            if (state == STATE_BATTLE && battle_scene) {
                poisoned = battle_scene->hud_poisoned();   // a trial's own poison, not the save's
                hp      = battle_scene->hud_hp();
                max_hp  = battle_scene->hud_max_hp();
                stamina = battle_scene->hud_stamina();
                foe     = battle_scene->hud_enemy();
            } else if (sw) {
                float cd = weapon_cooldown_seconds(equipped_weapon(&player));
                stamina = cd > 0.0f ? 1.0f - sw->tool_cd / cd : 1.0f;
            }
            if (stamina < 0.0f) stamina = 0.0f;
            if (stamina > 1.0f) stamina = 1.0f;

            fc_draw_color(plat.renderer, 0, 0, 0, 255);
            SDL_Rect hud_bg = {0, 0, 640, ARENA_TOP};
            SDL_RenderFillRect(plat.renderer, &hud_bg);

            draw_text(plat.renderer, "HP", NES_PAD + 2, 7, 1, 255, 255, 255);
            // Health in segments, Zelda II style: one per HP_PER_BAR, green
            // while held, black once lost, in a white box.
            {
                int bars = (int)max_hp / HP_PER_BAR;
                int full = (int)ceilf(hp / HP_PER_BAR);
                fc_draw_color(plat.renderer, 255, 255, 255, 255);
                SDL_Rect box = { 27, 5, bars * 9 + 3, 10 };
                SDL_RenderDrawRect(plat.renderer, &box);
                for (int b = 0; b < bars; b++) {
                    if (b < full) {
                        if (poisoned) fc_draw_color(plat.renderer, 183, 74, 220, 255);
                        else fc_draw_color(plat.renderer, 78, 220, 74, 255);
                    }
                    else          fc_draw_color(plat.renderer, 0, 0, 0, 255);
                    SDL_Rect seg = { 29 + b * 9, 7, 8, 6 };
                    SDL_RenderFillRect(plat.renderer, &seg);
                }
            }
            draw_bar(plat.renderer, 28, 17, 110, 5, stamina, 1.0f, 255, 220, 0);
            if (poisoned) draw_text(plat.renderer, "POISON", 144, 20, 1, 183, 74, 220);
            // In battle, the bombs to hand (X): red for a moment when X found none.
            if (state == STATE_BATTLE && battle_scene) {
                char bb[16];
                SDL_snprintf(bb, sizeof(bb), "BOMB %d", battle_scene->hud_bombs());
                float nb = battle_scene->hud_no_bomb_t();
                bool deny = nb < 0.6f && (int)(nb * 10.0f) % 2 == 0;
                if (deny) draw_text(plat.renderer, bb, 196, 20, 1, 248, 56, 0);
                else      draw_text(plat.renderer, bb, 196, 20, 1, 252, 252, 252);
            }
            char buf[24];
            // Level and EXP, just right of the HP box (it grows a bar a level).
            // In battle the score climbs live with this fight's hits and
            // grazes; levels are only applied when the fight is won.
            int exp_shown = player.stats.exp + ((state == STATE_BATTLE && battle_scene) ? battle_scene->hud_exp() : 0);
            SDL_snprintf(buf, sizeof(buf), "LV%d EXP:%d", player.level, exp_shown);
            draw_text(plat.renderer, buf, 27 + ((int)max_hp / HP_PER_BAR) * 9 + 12, 10, 1, 255, 255, 255);

            // The weapon in hand, in the item menu's own box and pictures: a
            // textbox hanging from the bar, the icon at 2x with ore and name
            // beside it as the menu writes them, and -- with more than one
            // owned -- the previous and next, dimmed, with the keys that reach
            // them in the menu's grey hint style. The outline blinks the menu's
            // selection yellow for a moment after a swap. Shown only then:
            // up for WEAPON_BOX_T after a swap (Q / E), then gone.
            const float WEAPON_BOX_T = 1.5f;
            float swap_t = (state == STATE_BATTLE && battle_scene) ? battle_scene->hud_swap_t() : ow_swap_t;
            if (swap_t < WEAPON_BOX_T) {
                const int WX = 245, WY = 2, WW = 150, WH = 40;
                const Weapon& eq = equipped_weapon(&player);
                if (swap_t < 0.3f && (int)(swap_t * 20.0f) % 2 == 0)
                    draw_nes_panel(plat.renderer, WX, WY, WW, WH, 255, 255, 80);
                else
                    draw_nes_panel(plat.renderer, WX, WY, WW, WH);
                game_menu_draw_weapon(&menu, plat.renderer, eq.type, eq.material, WX + 6, WY + 4, 32);
                draw_text(plat.renderer, weapon_name(eq.type), WX + 44, WY + 10, 1, 252, 252, 252);
                draw_text(plat.renderer, game_menu_ore_name(eq.material), WX + 44, WY + 22, 1, 120, 120, 120);

                int owned_n = 0;
                for (int w = 0; w < WEAPON_COUNT; w++) owned_n += player.owned[w];
                if (owned_n > 1) {
                    int pw = owned_neighbour(&player, -1), nw = owned_neighbour(&player, 1);
                    game_menu_draw_weapon(&menu, plat.renderer, (WeaponType)pw, player.arsenal[pw].material,
                                          WX - 20, WY + 6, 16, 110);
                    game_menu_draw_weapon(&menu, plat.renderer, (WeaponType)nw, player.arsenal[nw].material,
                                          WX + WW + 4, WY + 6, 16, 110);
                    draw_text(plat.renderer, "Q", WX - 16, WY + 26, 1, 120, 120, 120);
                    draw_text(plat.renderer, "E", WX + WW + 8, WY + 26, 1, 120, 120, 120);
                }
            }

            if (state == STATE_BATTLE) {
                if (foe) {
                    const char* nm = battle_scene->hud_enemy_name();   // ??? in the intro
                    draw_text(plat.renderer, nm, 600 - text_width(nm, 1), 3, 1, 220, 220, 220);
                    draw_bar(plat.renderer, 420, 14, 180, 8, foe->hp, foe->max_hp, 220, 60, 60);
                }
                // The clock (BATTLE_TIME_LIMIT): out, and the enemy gets away. Shown
                // only for the last fifteen seconds (the user); red and blinking
                // for the last ten.
                float tl = battle_scene->hud_time_left();
                if (tl >= 0.0f && tl <= 15.0f) {
                    int left = (int)ceilf(tl);
                    char clk[12];
                    SDL_snprintf(clk, sizeof(clk), "%d:%02d", left / 60, left % 60);
                    bool hurry = left <= 10;
                    if (!hurry || (SDL_GetTicks() / 250) % 2)
                        draw_text(plat.renderer, clk, 636 - text_width(clk, 1), 14, 1,
                                  hurry ? 248 : 188, hurry ? 56 : 188, hurry ? 0 : 188);
                }
            } else if (state == STATE_DUNGEON && dmap.type == DUNGEON_ENT_OASIS) {
                // In the oasis the zoom is held, and its air goes where the slider was
                dungeon_draw_oxygen(plat.renderer, oxygen, 452, 6);
            } else {
                // Zoom slider
                const int SL_W  = 120;
                const int SL_X  = 480 - SL_W / 2 + 40;
                const int TRK_Y = 12;
                const int TRK_H = 3;

                fc_draw_color(plat.renderer, 80, 80, 80, 255);
                SDL_Rect track = { SL_X, TRK_Y, SL_W, TRK_H };
                SDL_RenderFillRect(plat.renderer, &track);

                int hx = SL_X + (zoom_idx - zoom_min) * SL_W / (zoom_max - zoom_min);
                fc_draw_color(plat.renderer, 255, 255, 255, 255);
                SDL_Rect fill = { SL_X, TRK_Y, hx - SL_X, TRK_H };
                SDL_RenderFillRect(plat.renderer, &fill);

                for (int i = zoom_min; i <= zoom_max; i++) {
                    int tx = SL_X + (i - zoom_min) * SL_W / (zoom_max - zoom_min);
                    fc_draw_color(plat.renderer, 180, 180, 180, 255);
                    SDL_Rect tick = { tx - 1, TRK_Y - 2, 2, TRK_H + 4 };
                    SDL_RenderFillRect(plat.renderer, &tick);
                }

                fc_draw_color(plat.renderer, 255, 255, 255, 255);
                SDL_Rect knob = { hx - 3, 5, 6, 18 };
                SDL_RenderFillRect(plat.renderer, &knob);
                fc_draw_color(plat.renderer, 0, 0, 0, 255);
                SDL_Rect knob_inner = { hx - 1, 7, 2, 14 };
                SDL_RenderFillRect(plat.renderer, &knob_inner);
            }
        }

        // ── Crafting menu overlay ─────────────────────────────────────────────
        // ── The TAB menu (src/game_menu.cpp) ─────────────────────────────────
        game_menu_draw(&menu, &player, plat.renderer);

        // ── Title screen (play mode) ─────────────────────────────────────────
        if (state == STATE_TITLE) {
            SDL_Renderer* ren = plat.renderer;
            fc_draw_color(ren, 0, 0, 0, 255);
            SDL_Rect all = { 0, 0, 640, 480 };
            SDL_RenderFillRect(ren, &all);
            draw_text(ren, "FOUR CASTLE", (640 - text_width("FOUR CASTLE", 4)) / 2, 96, 4, 252, 252, 252);
            draw_text(ren, "CHRONICLES",  (640 - text_width("CHRONICLES", 4)) / 2, 136, 4, 252, 252, 252);
            // The beta's small print: which build, and where to say what broke.
            draw_text(ren, "BETA: SAVES MAY BE WIPED BETWEEN VERSIONS",
                      (640 - text_width("BETA: SAVES MAY BE WIPED BETWEEN VERSIONS", 1)) / 2, 420, 1, 120, 120, 120);
            draw_text(ren, "REPORT BUGS IN THE ITCH.IO PAGE COMMENTS",
                      (640 - text_width("REPORT BUGS IN THE ITCH.IO PAGE COMMENTS", 1)) / 2, 436, 1, 120, 120, 120);
            draw_text(ren, "V" GAME_VERSION, 8, 464, 1, 120, 120, 120);

            bool up   = input_pressed(&in, SDL_SCANCODE_UP)   || input_pressed(&in, SDL_SCANCODE_W);
            bool down = input_pressed(&in, SDL_SCANCODE_DOWN) || input_pressed(&in, SDL_SCANCODE_S);
            bool ok   = input_pressed(&in, SDL_SCANCODE_Z) || input_pressed(&in, SDL_SCANCODE_RETURN) ||
                        input_pressed(&in, SDL_SCANCODE_SPACE);
            bool back = input_pressed(&in, SDL_SCANCODE_X);
            bool fullscreen = (SDL_GetWindowFlags(plat.window) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0;

            // A new game: the player as they start, at home. Over a save's
            // world it first grows a new one, a frame after LOADING is drawn.
            auto begin_new = [&]() {
                fresh_player();
                resident_reset();
                memset(explored, 0, sizeof(explored));
                *story_flags() = StoryFlags{};     // nothing done yet: the opening chest unopened, no boss beaten
                *story_marks_state() = StoryMarks{};   // and nothing marked on the map
                place_at_start();
                // A new game opens on the foggy night (docs/story.md): asleep at
                // home, on foot (no bicycle, as --intro).
                intro_begin();
                wake_at_home();
                item_equip_bike(&player, false);
                item_slot(&player, ITEM_BICYCLE) = 0;
                items_primed = false;
                input_consume(&in, SDL_SCANCODE_RETURN);
                input_consume(&in, SDL_SCANCODE_Z);
                input_consume(&in, SDL_SCANCODE_SPACE);
            };

            const int BX = 220, BY = 220, BW = 200, BH = 120;
            auto row = [&](int i, const char* label, bool on, bool grey) {
                int y = BY + 12 + i * 24;
                if (on) draw_text(ren, GLYPH_CURSOR, BX + 10, y, 2, 255, 255, 80);
                if (grey)    draw_text(ren, label, BX + 28, y, 2, 120, 120, 120);
                else if (on) draw_text(ren, label, BX + 28, y, 2, 255, 255, 80);
                else         draw_text(ren, label, BX + 28, y, 2, 252, 252, 252);
            };

            if (title_loading) {
                draw_text(ren, "LOADING", (640 - text_width("LOADING", 2)) / 2, 260, 2, 252, 252, 252);
                if (title_loading_drawn) {
                    rebuild_world((unsigned int)SDL_GetTicks());
                    title_loading = title_loading_drawn = false;
                    begin_new();
                } else {
                    title_loading_drawn = true;
                }
            } else if (title_page == TPAGE_MAIN) {
                static const char* NAMES[TITLE_COUNT] = { "NEW GAME", "CONTINUE", "OPTIONS", "QUIT" };
                draw_nes_panel(ren, BX, BY, BW, BH);
                for (int i = 0; i < TITLE_COUNT; i++)
                    row(i, NAMES[i], title_sel == i, i == TITLE_CONTINUE && !has_save);
                if (!has_save && save_refused_old_world()) {
                    const char* note = "SAVE IS FROM AN OLDER WORLD. NEW GAME REPLACES IT.";
                    draw_text(ren, note, (640 - text_width(note, 1)) / 2, BY + BH + 10, 1, 120, 120, 120);
                }
                if (up)   title_sel = (title_sel + TITLE_COUNT - 1) % TITLE_COUNT;
                if (down) title_sel = (title_sel + 1) % TITLE_COUNT;
                if (up || down) audio_play(SFX_CURSOR);
                if (ok) audio_play(title_sel == TITLE_CONTINUE && !has_save ? SFX_DENY : SFX_CONFIRM);
                if (ok && title_sel == TITLE_NEW) {
                    if (has_save) { title_page = TPAGE_ERASE; title_erase = false; }
                    else          begin_new();
                } else if (ok && title_sel == TITLE_CONTINUE && has_save) {
                    // The world is already the save's (built from its seed at
                    // launch); the player and where they stood come back.
                    player = saved_player;
                    ow.x = saved_x;
                    ow.y = saved_y;
                    tilemap_behind_clear();
                    items_primed = false;
                    state = STATE_OVERWORLD;
                    input_consume(&in, SDL_SCANCODE_RETURN);
                    input_consume(&in, SDL_SCANCODE_Z);
                    input_consume(&in, SDL_SCANCODE_SPACE);
                } else if (ok && title_sel == TITLE_OPTIONS) {
                    title_page = TPAGE_OPTIONS;
                } else if (ok && title_sel == TITLE_QUIT) {
                    running = false;
                }
            } else if (title_page == TPAGE_OPTIONS) {
                // Four rows: fullscreen, and the three volumes, 0-10, as rows of
                // blocks. Up/down picks a row; left/right (or Z) changes it. A
                // volume change plays the cursor at the new level, to be heard.
                bool left  = input_pressed(&in, SDL_SCANCODE_LEFT)  || input_pressed(&in, SDL_SCANCODE_A);
                bool right = input_pressed(&in, SDL_SCANCODE_RIGHT) || input_pressed(&in, SDL_SCANCODE_D);
                enum { OPT_FULLSCREEN, OPT_MASTER, OPT_MUSIC, OPT_SFX, OPT_COUNT };
                static int opt_sel = 0;
                if (up)   { opt_sel = (opt_sel + OPT_COUNT - 1) % OPT_COUNT; audio_play(SFX_CURSOR); }
                if (down) { opt_sel = (opt_sel + 1) % OPT_COUNT;             audio_play(SFX_CURSOR); }
                draw_nes_panel(ren, BX - 60, BY, BW + 120, 136);
                char buf[40];
                auto opt_label = [&](int i, const char* label) {
                    int y = BY + 12 + i * 24;
                    bool on = opt_sel == i;
                    if (on) draw_text(ren, GLYPH_CURSOR, BX - 50, y, 2, 255, 255, 80);
                    draw_text(ren, label, BX - 32, y, 2, on ? 255 : 252, on ? 255 : 252, on ? 80 : 252);
                    return y;
                };
                auto volume_row = [&](int i, const char* label, int v) {
                    int y = opt_label(i, label);
                    bool on = opt_sel == i;
                    for (int b = 0; b < 10; b++) {   // ten blocks, lit up to v
                        if (b < v) fc_draw_color(ren, on ? 255 : 252, on ? 255 : 252, on ? 80 : 252, 255);
                        else       fc_draw_color(ren, 80, 80, 80, 255);
                        SDL_Rect blk = { BX + 92 + b * 9, y + 2, 7, 12 };
                        SDL_RenderFillRect(ren, &blk);
                    }
                };
                SDL_snprintf(buf, sizeof(buf), "FULLSCREEN: %s", fullscreen ? "ON" : "OFF");
                opt_label(OPT_FULLSCREEN, buf);
                volume_row(OPT_MASTER, "MASTER", settings()->master_volume);
                volume_row(OPT_MUSIC,  "MUSIC",  settings()->music_volume);
                volume_row(OPT_SFX,    "SOUND",  settings()->sfx_volume);
                draw_text(ren, "LEFT/RIGHT: CHANGE  X: BACK", BX - 32, BY + 112, 1, 120, 120, 120);
                int step = right ? 1 : left ? -1 : 0;
                if (opt_sel == OPT_FULLSCREEN && (ok || step)) {
                    SDL_SetWindowFullscreen(plat.window, fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
                    settings()->fullscreen = !fullscreen;
                    settings_save();
                    audio_play(SFX_CONFIRM);
                } else if (opt_sel != OPT_FULLSCREEN && (step || ok)) {
                    int& v  = opt_sel == OPT_MASTER ? settings()->master_volume
                            : opt_sel == OPT_MUSIC  ? settings()->music_volume : settings()->sfx_volume;
                    int  nv = step ? v + step : (v + 1) % 11;   // Z alone steps up, and round
                    nv = nv < 0 ? 0 : nv > 10 ? 10 : nv;
                    if (nv != v) { v = nv; settings_apply_audio(); settings_save(); }
                    audio_play(SFX_CURSOR);
                }
                if (back) { title_page = TPAGE_MAIN; audio_play(SFX_BACK); }
            } else {   // TPAGE_ERASE
                // The save is only replaced by the new game's first SAVE.
                draw_nes_panel(ren, BX - 40, BY, BW + 80, 96);
                draw_text(ren, "START OVER?", BX - 12, BY + 12, 2, 252, 252, 252);
                for (int i = 0; i < 2; i++) {
                    bool on = title_erase == (i == 1);
                    if (on) draw_text(ren, GLYPH_CURSOR, BX - 30, BY + 40 + i * 24, 2, 255, 255, 80);
                    if (on) draw_text(ren, i ? "YES" : "NO", BX - 12, BY + 40 + i * 24, 2, 255, 255, 80);
                    else    draw_text(ren, i ? "YES" : "NO", BX - 12, BY + 40 + i * 24, 2, 252, 252, 252);
                }
                if (up || down) { title_erase = !title_erase; audio_play(SFX_CURSOR); }
                if (back || (ok && !title_erase)) { title_page = TPAGE_MAIN; audio_play(SFX_BACK); }
                else if (ok) { title_page = TPAGE_MAIN; title_loading = true; audio_play(SFX_CONFIRM); }
            }
        }

        // ── Debug menu overlay ───────────────────────────────────────────────
        if (dbg_open) {
            // The TAB menu's windows: the two groups, WORLD and PLAYER, in the
            // command window (A/D switches), the active group's rows in the
            // list, small font, and the keys in the preview box.
            int group = dbg_pos(dbg_sel) >= DBG_PLAYER_AT;
            draw_nes_panel(plat.renderer, CMD_X, CMD_Y, CMD_W, CMD_H);
            draw_nes_panel(plat.renderer, PRE_X, PRE_Y, PRE_W, PRE_H);
            draw_nes_panel(plat.renderer, LST_X, LST_Y, LST_W, LST_H);
            static const char* GROUPS[2] = { "WORLD", "PLAYER" };
            for (int i = 0; i < 2; i++) {
                int y = CMD_Y + 12 + i * 24;
                if (i == group) draw_text(plat.renderer, GLYPH_CURSOR, CMD_X + 10, y, 2, 255, 255, 80);
                if (i == group) draw_text(plat.renderer, GROUPS[i], CMD_X + 28, y, 2, 255, 255, 80);
                else            draw_text(plat.renderer, GROUPS[i], CMD_X + 28, y, 2, 252, 252, 252);
            }
            draw_text(plat.renderer, "DEBUG", CMD_X + 28, CMD_Y + 12 + 2 * 24, 2, 120, 120, 120);
            static const char* KEYS[4] = { "WASD: MOVE", "Q/E: CHANGE", "Z: SELECT", "F2: CLOSE" };
            for (int i = 0; i < 4; i++)
                draw_text(plat.renderer, KEYS[i], PRE_X + 14, PRE_Y + 16 + i * 18, 1, 180, 180, 180);
            draw_text(plat.renderer, GROUPS[group], LST_X + 12, LST_Y + 12, 2, 120, 120, 120);
            auto draw_row = [&](int row, const char* label, bool selected) {
                int pos = dbg_pos(row), right = pos >= DBG_PLAYER_AT;
                if (right != group) return;
                int rx  = LST_X;
                int ry  = LST_Y + 44 + (pos - right * DBG_PLAYER_AT) * 24;
                Uint8 r = selected ? 255 : 180;
                Uint8 g = selected ? 255 : 180;
                Uint8 b = selected ? 80  : 180;
                if (selected)
                    draw_text(plat.renderer, GLYPH_CURSOR, rx + 10, ry, 1, r, g, b);
                draw_text(plat.renderer, label, rx + 22, ry, 1, r, g, b);
            };

            // Row 0: warp target selector
            {
                char name[48], full[80];
                dbg_target_name(dbg_target, name, sizeof(name));
                SDL_snprintf(full, sizeof(full), "WARP: < %s >", name);
                draw_row(0, full, dbg_sel == 0);
            }

            // Row 1: the tour. Before the first press it reads how many of the
            // target this world holds -- a target as narrow as one ore band can
            // legitimately have none, and without that an empty result is
            // indistinguishable from a dead key. Once touring it reads which of
            // them you are standing outside, so you know when you have been
            // round them all.
            {
                char buf[48];
                int  n = dbg_target_list(dbg_target, dbg_list, MAX_DUNGEON_ENTRANCES);
                if (n <= 0)
                    SDL_snprintf(buf, sizeof(buf), "ENTER DUNGEON: NONE FOUND");
                else if (dbg_tour < 0)
                    SDL_snprintf(buf, sizeof(buf), "ENTER DUNGEON: %d FOUND", n);
                else
                    SDL_snprintf(buf, sizeof(buf), "ENTER DUNGEON: %d OF %d",
                                 (dbg_tour % n) + 1, n);
                draw_row(1, buf, dbg_sel == 1);
            }

            draw_row(2, "REGEN MAP", dbg_sel == 2);
            draw_row(13, chase_test ? "CHASE TEST ROOM (AFRESH)" : "CHASE TEST ROOM", dbg_sel == 13);

            // Row 3: noclip toggle
            {
                const char* nc = dbg_noclip ? "NOCLIP: ON " : "NOCLIP: OFF";
                draw_row(3, nc, dbg_sel == 3);
            }

            // Row 4: show all tiles toggle
            {
                const char* sa = dbg_show_all ? "SHOW ALL: ON " : "SHOW ALL: OFF";
                draw_row(4, sa, dbg_sel == 4);
            }

            // Row 5: equipped weapon selector
            {
                char wbuf[64];
                SDL_snprintf(wbuf, sizeof(wbuf), "WEAPON: < %s >",
                             weapon_name(equipped_weapon(&player).type));
                draw_row(5, wbuf, dbg_sel == 5);
            }

            // Row 6: tile-grid overlay toggle
            {
                const char* gr = dbg_grid ? "GRID: ON " : "GRID: OFF";
                draw_row(6, gr, dbg_sel == 6);
            }

            // Row 7: warp to the seam, and which way the world wraps
            {
                static const char* SIDE[4] = { "W", "E", "N", "S" };
                char sb[64];
                SDL_snprintf(sb, sizeof(sb), "WARP TO SEAM (OCEAN %s, WRAP %s)",
                             SIDE[map->ocean_side & 3],
                             map->wrap_axis == WRAP_X ? "E-W" : "N-S");
                draw_row(7, sb, dbg_sel == 7);
            }

            // Row 8: what the equipped weapon is made of
            {
                char obuf[64];
                SDL_snprintf(obuf, sizeof(obuf), "ORE: < %s >",
                             material_name(equipped_weapon(&player).material));
                SDL_strupr(obuf);   // the menu font has capitals only
                draw_row(8, obuf, dbg_sel == 8);
            }

            // Row 9: give all
            draw_row(9, "GIVE ALL", dbg_sel == 9);
            draw_row(10, "MAX OUT WEAPONS", dbg_sel == 10);
            // Row 11: the story's stage
            {
                char sbuf[48];
                SDL_snprintf(sbuf, sizeof(sbuf), "STORY: < %s >", STORY_STAGE_NAMES[story_stage()]);
                draw_row(11, sbuf, dbg_sel == 11);
            }
            // Row 12: warp to a story place
            {
                char gbuf[64];
                if (dbg_story_go < STORY_BOSS_COUNT)
                    SDL_snprintf(gbuf, sizeof(gbuf), "GO: < BOSS %02d AT %d,%d >", STORY_BOSSES[dbg_story_go],
                                 map->boss_sites[dbg_story_go].x, map->boss_sites[dbg_story_go].y);
                else if (dbg_story_go == STORY_BOSS_COUNT)
                    SDL_snprintf(gbuf, sizeof(gbuf), "GO: < TOWN 1 HALL >");
                else if (dbg_story_go == STORY_BOSS_COUNT + 1)
                    SDL_snprintf(gbuf, sizeof(gbuf), "GO: < WORM VILLAGE %d >", story_worm_village(map));
                else if (dbg_story_go == STORY_BOSS_COUNT + 2)
                    SDL_snprintf(gbuf, sizeof(gbuf), "GO: < TOWN 1 LIGHTHOUSE >");
                else if (dbg_story_go == STORY_BOSS_COUNT + 3)
                    SDL_snprintf(gbuf, sizeof(gbuf), "GO: < QUEST TREE >");
                else if (dbg_story_go == STORY_BOSS_COUNT + 5)
                    SDL_snprintf(gbuf, sizeof(gbuf), "GO: < STARTER CAVE >");
                else if (dbg_story_go == STORY_BOSS_COUNT + 6)
                    SDL_snprintf(gbuf, sizeof(gbuf), "GO: < STARTER GRAVEYARD >");
                else
                    SDL_snprintf(gbuf, sizeof(gbuf), "GO: < WHARF TIP >");
                draw_row(12, gbuf, dbg_sel == 12);
            }
            // Row 14: the unique places, and its list dropped down over the rows below
            draw_row(14, dbg_poi_open ? "UNIQUE PLACES: PICK ONE" : "UNIQUE PLACES...", dbg_sel == 14);
            if (dbg_poi_open) {
                // a window of VIEW rows that scrolls with the pick
                const int ROW = 18, VIEW = 15, x = LST_X + 22, y = LST_Y + 44 + dbg_pos(14) * 24 + 14;
                const int top = SDL_max(0, SDL_min(dbg_poi - VIEW / 2, POI_COUNT - VIEW));
                draw_nes_panel(plat.renderer, x, y, LST_W - 36, VIEW * ROW + 16);
                for (int i = top; i < top + VIEW && i < POI_COUNT; i++) {
                    const bool on = i == dbg_poi;
                    const int ry = y + 12 + (i - top) * ROW;
                    const Uint8 c = !map->pois[i].laid ? 90 : on ? 255 : 180;   // grey: this world has none
                    if (on) draw_text(plat.renderer, GLYPH_CURSOR, x + 10, ry, 1, 255, 255, 80);
                    draw_text(plat.renderer, poi_name(i), x + 22, ry, 1, c, c, on && map->pois[i].laid ? 80 : c);
                }
                if (top > 0) draw_text(plat.renderer, "^", x + LST_W - 60, y + 6, 1, 180, 180, 180);
                if (top + VIEW < POI_COUNT) draw_text(plat.renderer, "V", x + LST_W - 60, y + VIEW * ROW + 2, 1, 180, 180, 180);
            }

        }

        // ── Debug dialogue list overlay ───────────────────────────────────────
        // As the battle test list; hidden while the line it shows is up.
        if (dlg_list >= 0 && !dlg_text) {
            const int ROW = 20, VIEW = (LST_H - 24) / ROW, n = story_dialogue_count();
            draw_nes_panel(plat.renderer, CMD_X, CMD_Y, CMD_W, CMD_H);
            draw_nes_panel(plat.renderer, PRE_X, PRE_Y, PRE_W, PRE_H);
            draw_nes_panel(plat.renderer, LST_X, LST_Y, LST_W, LST_H);
            draw_text(plat.renderer, "DIALOGUE TEST", CMD_X + 14, CMD_Y + 14, 1, 252, 252, 252);
            char count[24];
            SDL_snprintf(count, sizeof(count), "%d OF %d", dlg_list + 1, n);
            draw_text(plat.renderer, count, CMD_X + 14, CMD_Y + 40, 1, 255, 255, 80);
            static const char* KEYS[3] = { "UP/DN: SELECT", "Z: SHOW", "ESC: CLOSE" };
            for (int i = 0; i < 3; i++)
                draw_text(plat.renderer, KEYS[i], PRE_X + 14, PRE_Y + 16 + i * 18, 1, 180, 180, 180);
            int top = dlg_list - VIEW / 2;
            if (top > n - VIEW) top = n - VIEW;
            if (top < 0)        top = 0;
            for (int i = 0; i < VIEW && top + i < n; i++) {
                int  li  = top + i;
                bool sel = li == dlg_list;
                int  ry  = LST_Y + 12 + i * ROW;
                Uint8 cr = sel ? 255 : 180, cg = sel ? 255 : 180, cb = sel ? 80 : 180;
                if (sel) draw_text(plat.renderer, GLYPH_CURSOR, LST_X + 10, ry, 2, cr, cg, cb);
                const char* lbl;
                bool strike;
                story_dialogue(li, dlg_where, &lbl, &strike);
                int sc = text_width(lbl, 2) <= LST_W - 40 ? 2 : 1;
                draw_text(plat.renderer, lbl, LST_X + 28, ry + (2 - sc) * 4, sc, cr, cg, cb);
            }
        }

        // ── Difficulty run menu (F4) ─────────────────────────────────────────
        if (trial_open) {
            draw_nes_panel(plat.renderer, 120, 110, 400, 260);
            draw_text(plat.renderer, "DIFFICULTY RUN", 320 - text_width("DIFFICULTY RUN", 2) / 2, 128, 2, 252, 252, 252);
            char ln[96];
            if (trial_n == 0) {
                draw_text(plat.renderer, trial_check ? "NOTHING IN PLAYTEST/RECHECK.TXT" : "NO ENEMIES: RUN TOOLS/PLAYTEST_ORDER.PY",
                          140, 170, 1, 255, 120, 120);
                draw_text(plat.renderer, "C: CHECK ONLY OFF   ESC: CLOSE", 140, 302, 1, 150, 150, 150);
            } else {
                int left = 0;
                for (int i = 0; i < trial_n; i++) if (!playtest_logged(trial_run, trial_seq(i))) left++;
                SDL_snprintf(ln, sizeof(ln), "%d ENEMIES, %d LEFT IN %s", trial_n, left, trial_run);
                draw_text(plat.renderer, ln, 140, 164, 1, 200, 200, 200);
                SDL_snprintf(ln, sizeof(ln), "KNIFE, GEAR BY TIER. ABOUT %d MIN", (int)((trial_n - trial_start) * 40.0f / 60.0f));
                draw_text(plat.renderer, ln, 140, 182, 1, 200, 200, 200);
                int id = trial_seq(trial_start);
                SDL_snprintf(ln, sizeof(ln), "START AT #%d  %02d %s", trial_start + 1, id, ENEMY_NAMES[id]);
                draw_text(plat.renderer, ln, 140, 210, 1, 255, 255, 80);
                SDL_snprintf(ln, sizeof(ln), "ORDER: %s", trial_reverse ? "REVERSED (HARDEST FIRST)" : "SHEET ORDER");
                draw_text(plat.renderer, ln, 140, 228, 1, 252, 252, 252);
                SDL_snprintf(ln, sizeof(ln), "WARM-UP VS SKVADER: %s", trial_warmup ? "ON" : "OFF");
                draw_text(plat.renderer, ln, 140, 246, 1, 252, 252, 252);
                SDL_snprintf(ln, sizeof(ln), "CHECK ONLY: %s", trial_check ? "ON (NEEDING WORK)" : "OFF");
                draw_text(plat.renderer, ln, 140, 264, 1, trial_check ? 255 : 252, trial_check ? 200 : 252, trial_check ? 80 : 252);
                static const char* KEYS[4] = { "LEFT/RIGHT: START  UP/DN: TIER","R: REVERSE  W: WARM-UP  C: CHECK",
                                               "ENTER: GO   ESC: CLOSE", "IN THE CARD: 1-5 RATE, ESC ENDS RUN" };
                for (int i = 0; i < 4; i++)
                    draw_text(plat.renderer, KEYS[i], 140, 290 + i * 16, 1, 150, 150, 150);
            }
        }

        // ── Battle test list overlay ──────────────────────────────────────────
        if (battle_list_open) {
            // The TAB menu's windows: title and search in the command window,
            // the list beside it, the keys in the preview box.
            const int ROW = 20, VIEW = (LST_H - 24) / ROW;
            draw_nes_panel(plat.renderer, CMD_X, CMD_Y, CMD_W, CMD_H);
            draw_nes_panel(plat.renderer, PRE_X, PRE_Y, PRE_W, PRE_H);
            draw_nes_panel(plat.renderer, LST_X, LST_Y, LST_W, LST_H);
            draw_text(plat.renderer, "BATTLE TEST", CMD_X + 14, CMD_Y + 14, 1, 252, 252, 252);

            // The search line, then the filtered list -- all ENEMY_COUNT of
            // them with nothing typed.
            char qline[40];
            SDL_snprintf(qline, sizeof(qline), "FIND:%s_", battle_query);
            draw_text(plat.renderer, qline, CMD_X + 14, CMD_Y + 40, 1, 255, 255, 80);
            static const char* KEYS[5] = { "TYPE: FIND", "UP/DN: SELECT", "ENTER: FIGHT", "ESC: CLEAR", "F3: CLOSE" };
            for (int i = 0; i < 5; i++)
                draw_text(plat.renderer, KEYS[i], PRE_X + 14, PRE_Y + 16 + i * 18, 1, 180, 180, 180);

            int top = battle_list_sel - VIEW / 2;
            if (top > battle_n - VIEW) top = battle_n - VIEW;
            if (top < 0)               top = 0;

            for (int i = 0; i < VIEW; i++) {
                int li = top + i;
                if (li >= battle_n) break;
                int idx = battle_hits[li];
                bool sel = (li == battle_list_sel);
                int ry = LST_Y + 12 + i * ROW;
                Uint8 cr = sel ? 255 : 180, cg = sel ? 255 : 180, cb = sel ? 80 : 180;
                if (sel) draw_text(plat.renderer, GLYPH_CURSOR, LST_X + 10, ry, 2, cr, cg, cb);
                char label[40];
                SDL_snprintf(label, sizeof(label), "%02d  %s", battle_rank[idx], ENEMY_NAMES[idx]);
                // The longest names only fit in the small font.
                int sc = text_width(label, 2) <= LST_W - 40 ? 2 : 1;
                draw_text(plat.renderer, label, LST_X + 28, ry + (2 - sc) * 4, sc, cr, cg, cb);
            }
            if (battle_n == 0)
                draw_text(plat.renderer, "NO MATCH", LST_X + 28, LST_Y + 12, 2, 180, 180, 180);
        }

        if (dbg_readout) {
            float dbg_px = state == STATE_INTERIOR ? iplayer.x : state == STATE_DUNGEON ? dplayer.x : ow.x;
            float dbg_py = state == STATE_INTERIOR ? iplayer.y : state == STATE_DUNGEON ? dplayer.y : ow.y;
            draw_fps(plat.renderer, dt, dbg_px, dbg_py);
            const unsigned long long seconds = (unsigned long long)resident_save().world_seconds;
            char clock[64];
            SDL_snprintf(clock, sizeof(clock), "DAY %llu %02d:%02d:%02d", seconds / 86400 + 1,
                         (int)(seconds / 3600 % 24), (int)(seconds / 60 % 60), (int)(seconds % 60));
            draw_text(plat.renderer, clock, 4, 40, 2, 255, 220, 0);
        }

        if (esc_hold_time > 0.f) {
            const int BAR_W = 80;
            const int BAR_H = 6;
            const int BX = 4, BY = 34;
            draw_text(plat.renderer, "HOLD ESC TO QUIT", BX, BY - 12, 1, 255, 255, 80);
            fc_draw_color(plat.renderer, 60, 60, 60, 255);
            SDL_Rect track = { BX, BY, BAR_W, BAR_H };
            SDL_RenderFillRect(plat.renderer, &track);
            int fill_w = (int)(esc_hold_time / 3.f * BAR_W);
            if (fill_w > BAR_W) fill_w = BAR_W;
            fc_draw_color(plat.renderer, 255, 80, 80, 255);
            SDL_Rect fill = { BX, BY, fill_w, BAR_H };
            SDL_RenderFillRect(plat.renderer, &fill);
        }

        // A door or stair: black over everything, down and back up.
        if (room_t >= 0.0f)
            veil(room_t < BATTLE_FADE_T ? room_t / BATTLE_FADE_T : 2.0f - room_t / BATTLE_FADE_T);
        {   // The intro: black after the dog is taken, "THE NEXT MORNING" on it.
            const char* card;
            veil(intro_blackout(&card));
            if (card) draw_text(plat.renderer, card, (640 - text_width(card, 2)) / 2, 232, 2, 255, 255, 255);
        }

        // Ctrl+S: this frame, as drawn, and a note on what is wrong with it
        // (playtest/feedback/, src/feedback.cpp). The game waits meanwhile.
        if (want_feedback) {
            static const char* STATE_NAMES[] = { "title", "overworld", "battle", "dungeon", "interior" };
            float px = state == STATE_INTERIOR ? iplayer.x : state == STATE_DUNGEON ? dplayer.x : ow.x;
            float py = state == STATE_INTERIOR ? iplayer.y : state == STATE_DUNGEON ? dplayer.y : ow.y;
            char context[256];
            SDL_snprintf(context, sizeof(context), "state %s\nseed %u\nplayer px %d,%d tile %d,%d%s",
                         (int)state >= 0 && (int)state < 5 ? STATE_NAMES[state] : "?", map_seed,
                         (int)px, (int)py, (int)(px / TILE_SIZE), (int)(py / TILE_SIZE),
                         state == STATE_DUNGEON ? " (in the dungeon's own map)" : state == STATE_INTERIOR ? " (in the room)" : "");
            feedback_take(plat.renderer, frame_tex, LOGICAL_W, LOGICAL_H, context);
            if (frame_tex) {                            // back to the frame, as the code below expects
                SDL_SetRenderTarget(plat.renderer, frame_tex);
                SDL_RenderSetLogicalSize(plat.renderer, LOGICAL_W, LOGICAL_H);
            }
            in = Input{};                               // nothing typed carries into play
            frame_deadline = SDL_GetPerformanceCounter() + FRAME_TICKS;   // no catching up on the wait
        }

        // The one place the window scale is applied. RenderClear ignores the
        // viewport, so this paints the letterbox bars as well.
        if (frame_tex) {
            SDL_SetRenderTarget(plat.renderer, NULL);
            SDL_RenderSetLogicalSize(plat.renderer, LOGICAL_W, LOGICAL_H);
            fc_draw_color(plat.renderer, 10, 10, 20, 255);
            SDL_RenderClear(plat.renderer);
            SDL_RenderCopy(plat.renderer, frame_tex, NULL, NULL);
        }
        SDL_RenderPresent(plat.renderer);

        // Precise frame cap: sleep most of the wait, spin the last ~1 ms
        {
            Uint64 now = SDL_GetPerformanceCounter();
            // GAME_FPSLOG=secs: print the work each frame took (before the cap's wait), a line
            // a second, and quit after that many seconds. For measuring a slowdown unattended.
            static const char* fpslog = getenv("GAME_FPSLOG");
            if (fpslog) {
                static Uint64 t_first = now, t_line = now; static double work = 0, worst = 0; static int frames = 0;
                double ms = (double)(now - (frame_deadline - FRAME_TICKS)) * 1000.0 / PERF_FREQ;
                work += ms; if (ms > worst) worst = ms; frames++;
                if (now - t_line >= PERF_FREQ) {
                    printf("fps %d, work %.2f ms a frame, worst %.2f, state %d\n", frames, work / frames, worst, (int)state);
                    fflush(stdout);
                    t_line = now; work = worst = 0; frames = 0;
                }
                if (now - t_first >= (Uint64)atoi(fpslog) * PERF_FREQ) running = false;
            }
            if (now < frame_deadline) {
                Uint32 sleep_ms = (Uint32)((frame_deadline - now) * 1000 / PERF_FREQ);
                if (sleep_ms > 1) SDL_Delay(sleep_ms - 1);
                while (SDL_GetPerformanceCounter() < frame_deadline) {}
            }
            frame_deadline += FRAME_TICKS; // next frame target (self-correcting)
        }
    }

    // Gone at once. Joining the world builder held the frozen window open for
    // seconds, and there is nothing left to write: saves, settings and records
    // are each written and closed as they happen. The map and the textures go
    // back to the system with the process.
    SDL_HideWindow(plat.window);
    audio_shutdown();
    tilemap_cancel_gen();
    platform_exit_now();
}
