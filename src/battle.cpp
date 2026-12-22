#include "loot.h"
#include "fc_palette.h"
#include "battle.h"
#include "core.h"
#include "dungeon.h"   // material_color
#include "crafting.h"  // Item, item_slot, part_item
#include "audio.h"
#include "playtest.h"   // playtest_gear: a debug fight's knife, the F4 run's by tier
#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <math.h>
#include <string.h>
#include <stdlib.h>
#include <filesystem>
#include <string>

static const float PI  = 3.14159265f;
static const float TAU = 6.28318530f;

static const float ENEMY_FLASH_T   = 0.07f;  // seconds the enemy flashes white after a hit
// At most one flash this often: a full-oil weapon lands a hit every few
// frames, and flashing on each would hold the enemy solid white.
static const float ENEMY_FLASH_GAP = 0.2f;
// A piercing shot still inside the enemy strikes again after this long.
static const float PIERCE_REHIT_T  = 0.07f;
// The bomb (X): its ring of hitbox marks covers the screen in BOMB_T s (the
// player unhittable meanwhile) and takes BOMB_DMG of the enemy's max HP.
static const float BOMB_T          = 0.6f;
static const float BOMB_DMG        = 0.08f;
// Every shot flies at one speed: the one that crosses the gap the fight opens
// at (player 400, enemy ~160) in BULLET_TRAVEL_T. Fixed, so a shot's pace
// never depends on where it was fired from.
static const float BULLET_TRAVEL_T = 0.48f;

// See battle.h. A halberd at 0.6 a second goes 0.6, 0.83, 1.1 ... 11, 15;
// a dagger at 2.2 a second, 2.4 ... 15 -- each its own same step.
float faster_fire_rate(float base_rate, int level) {
    return base_rate * powf(TOUHOU_FIRE_RATE / base_rate, (float)level / WEAPON_OIL_MAX);
}

// rate x damage = base rate x base damage x FASTER_DPS_AT_MAX ^ (level/max),
// so the damage takes whatever the rate does not.
float faster_damage(float base_rate, float base_damage, int level) {
    return base_damage * powf(FASTER_DPS_AT_MAX * base_rate / TOUHOU_FIRE_RATE,
                              (float)level / WEAPON_OIL_MAX);
}
static const float BULLET_SPEED    = 240.0f / BULLET_TRAVEL_T;
static const float SHOT_FADE       = 0.4f;   // fade-out stretch, as a share of the sprite's reach   // seconds from firing to reaching the enemy



// ── Weapon profiles ───────────────────────────────────────────────────────────

ProjectileProfile weapon_profile(WeaponType type) {
    // {damage, fire_rate, count, spread_deg, radius, pierces}
    // One shot a volley for every weapon; more come from upgrades (not built
    // yet), which fan them across the weapon's spread.
    switch (type) {
        case WEAPON_KNIFE:   return {  8.0f, 1.8f, 1,  0.0f, 3.0f };
        case WEAPON_CLUB:    return { 14.0f, 0.8f, 1,  0.0f, 7.0f };
        case WEAPON_DAGGER:  return {  6.0f, 2.2f, 1,  0.0f, 3.0f };
        case WEAPON_AXE:     return { 18.0f, 0.7f, 1, 60.0f, 5.0f };
        case WEAPON_HALBERD: return { 16.0f, 0.6f, 1,  0.0f, 4.0f, true };
        case WEAPON_KATANA:  return { 13.0f, 1.4f, 1, 15.0f, 4.0f };
        case WEAPON_SCYTHE:  return { 24.0f, 0.9f, 1, 30.0f, 4.0f, true };   // the strongest, by a clear step
        default:             return {  6.0f, 2.2f, 1,  0.0f, 3.0f };
    }
}

const char* weapon_name(WeaponType type) {
    switch (type) {
        case WEAPON_KNIFE:   return "KNIFE";
        case WEAPON_CLUB:    return "CLUB";
        case WEAPON_DAGGER:  return "DAGGER";
        case WEAPON_AXE:     return "AXE";
        case WEAPON_HALBERD: return "HALBERD";
        case WEAPON_KATANA:  return "KATANA";
        case WEAPON_SCYTHE:  return "SCYTHE";
        default:             return "UNKNOWN";
    }
}

// ── Helpers ───────────────────────────────────────────────────────────────────

// A sheet as plain RGBA32 bytes, for the copies below that edit its pixels;
// null if it will not load.
static SDL_Surface* load_rgba(const char* path) {
    SDL_Surface* raw = IMG_Load(path);
    if (!raw) return nullptr;
    SDL_Surface* s = SDL_ConvertSurfaceFormat(raw, SDL_PIXELFORMAT_RGBA32, 0);
    SDL_FreeSurface(raw);
    return s;
}

// An .aseprite saved after its PNG is exported first (tools/enemy_sheet.py),
// so art edited in Aseprite shows in the next battle. Only where the tools
// are: a shipped game has neither the .aseprite nor the script.
static void export_if_edited(const char* png) {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path ase = fs::path(png).replace_extension(".aseprite");
    if (!fs::exists(ase, ec) || !fs::exists("tools/enemy_sheet.py", ec)) return;
    if (fs::exists(png, ec) && fs::last_write_time(ase, ec) <= fs::last_write_time(png, ec)) return;
    std::string cmd = "python tools/enemy_sheet.py export \"" + ase.string() + "\"";
    if (system(cmd.c_str()) != 0) SDL_Log("enemy sheet %s: could not export its .aseprite", png);
}

// Load a sheet, and the same sheet as a solid white silhouette in *white:
// every opaque pixel turned the palette's white, alpha kept. SDL can only
// darken a texture with a colour mod, so the flash needs its own copy.
SDL_Texture* load_with_white(SDL_Renderer* ren, const char* path, SDL_Texture** white) {
    *white = nullptr;
    export_if_edited(path);
    SDL_Surface* s = load_rgba(path);
    if (!s) return nullptr;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(ren, s);
    for (int y = 0; y < s->h; y++) {
        Uint8* p = (Uint8*)s->pixels + y * s->pitch;
        for (int x = 0; x < s->w; x++, p += 4)
            p[0] = p[1] = p[2] = 252;
    }
    *white = SDL_CreateTextureFromSurface(ren, s);
    SDL_FreeSurface(s);
    return tex;
}

void draw_actor_appearance(SDL_Renderer* ren, SDL_Texture* texture,
                           const SDL_Rect& src, const SDL_Rect& dst,
                           float progress, bool mirror) {
    progress = fminf(fmaxf(progress, 0.0f), 1.0f);
    float fill = fminf(1.0f, (int)(progress * 8.0f) / 8.0f + 0.125f);
    int sw = (int)(src.w * fill);
    for (int row = 0, band = 0; row < src.h; row += 2, band++) {
        int rh = src.h - row < 2 ? src.h - row : 2;
        int sx = band % 2 ? src.w - sw : 0;
        SDL_Rect bs = { src.x + sx, src.y + row, sw, rh };
        int shown_x = mirror ? src.w - sx - sw : sx;
        int x0 = shown_x * dst.w / src.w, x1 = (shown_x + sw) * dst.w / src.w;
        int y0 = row * dst.h / src.h, y1 = (row + rh) * dst.h / src.h;
        SDL_Rect bd = { dst.x + x0, dst.y + y0, x1 - x0, y1 - y0 };
        SDL_RenderCopyEx(ren, texture, &bs, &bd, 0.0, nullptr,
                         mirror ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE);
    }
}

// Load a sheet, and in fade[i] the same sheet keeping only the pixels whose
// fc_bayer() rank is below 12, 8 and 4: a fade as an ordered dither, the way
// the game does every fade, so no pixel is ever a blend off the palette.
static SDL_Texture* load_with_fades(SDL_Renderer* ren, const char* path, SDL_Texture* fade[3]) {
    SDL_Surface* s = load_rgba(path);
    if (!s) return nullptr;
    SDL_Texture* tex = SDL_CreateTextureFromSurface(ren, s);
    for (int i = 0; i < 3; i++) {
        int keep = 12 - 4 * i;
        for (int y = 0; y < s->h; y++) {
            Uint8* p = (Uint8*)s->pixels + y * s->pitch;
            for (int x = 0; x < s->w; x++, p += 4)
                if (fc_bayer(x, y) >= keep) p[3] = 0;
        }
        fade[i] = SDL_CreateTextureFromSurface(ren, s);   // each step thins the last
    }
    SDL_FreeSurface(s);
    return tex;
}

static bool circles_overlap(float ax, float ay, float ar,
                             float bx, float by, float br) {
    float dx = ax - bx, dy = ay - by, rsum = ar + br;
    return dx*dx + dy*dy < rsum*rsum;
}

// The point of a shot's middle nearest (x, y): its centre, or for a log the
// nearest point of the line it lies along.
static void bullet_nearest(const Bullet& bl, float x, float y, float* nx, float* ny) {
    *nx = bl.x; *ny = bl.y;
    if (bl.half_len <= 0.0f) return;
    float ux = cosf(bl.ang), uy = sinf(bl.ang);
    float t = fminf(fmaxf((x - bl.x) * ux + (y - bl.y) * uy, -bl.half_len), bl.half_len);
    *nx = bl.x + ux * t; *ny = bl.y + uy * t;
}

// An enemy shot touching a circle: round shots as circles, logs as capsules.
static bool bullet_touches(const Bullet& bl, float x, float y, float r) {
    float nx, ny;
    bullet_nearest(bl, x, y, &nx, &ny);
    return circles_overlap(nx, ny, bl.radius, x, y, r);
}

// ── Enemy sprites ─────────────────────────────────────────────────────────────

// Sheets built by tools/build_enemy.py: one row, 8 directions
// (D DR R UR U UL L DL) x `frames` idle frames each. Three frames play in
// `loop` order; more (big creatures, smoother motion) play straight through
// as a cycle, STEP_MS each -- the same timings as the preview GIFs. Enemies past the end of the table have no
// sprite yet and draw as a box.
// flap: an optional sheet played while the enemy moves (Enemy::flap_phase) --
// Qique's wingbeat, the cobra's slither -- laid out like the idle (one row, or
// one row a direction with `rows`) with FLAP_FRAMES frames a direction.
struct EnemySheet { const char* path; Uint8 loop[4]; int frames = 3; bool rows = false;   // rows: one row per direction
                    const char* flap = nullptr;
                    const char* alt  = nullptr;      // alt: the idle in another pose (Enemy::alt_pose), same layout
                    const char* log  = nullptr;      // log: its log bullet, drawn lying flat (BulletSpawn::half_len) --
                    int log_frames   = 1;            // a row of this many frames, rolling, LOG_MS each
                    int log_rows     = 1;            // 3: rows flat / right end up / right end down, stepped 0 1 0 2 to rock
                    const char* marks = nullptr;     // ground marks (footprints): a row of frames, Enemy::marks picks one
                    int step_ms = 0;                 // ms a frame of a longer (not 3-frame) idle; 0 = STEP_MS
                    const char* parts = nullptr;     // pieces drawn over it on their own (Enemy::parts): cells cut by the enemy
                    const char* spawner = nullptr;   // its spawners (Enemy::spawners): one row of square frames
                    int alt_frames = 0; };           // frames a direction in the alt sheet (its own count: a walk); 0 = frames
static const int FLAP_FRAMES = 4;   // wings up, mid, down, mid
static const EnemySheet ENEMY_SHEETS[] = {
    { "assets/enemies/00_skvader.png",                {}, 4, false, "assets/enemies/00_skvader_hop.png", "assets/enemies/00_skvader_attack.png" },  // 20x21, four views (art/enemies/anim/00_skvader/build.py): sit idle rest, stretch, wing flick, squash at 260 ms; alt = the attack pose, one step a fan; flap = the hop: crouch, launch, air, land
    { "assets/enemies/01_wolpertinger.png",           {}, 4, false, "assets/enemies/01_wolpertinger_hop.png", "assets/enemies/01_wolpertinger_attack.png" },  // 20x23, four views (art/enemies/anim/01_wolpertinger/build.py), Skvader's set: sit idle at 260 ms; alt = the attack pose, one step a volley; flap = the hop: crouch, launch, air, land
    { "assets/enemies/02_treesqueak.png",             {}, 4, false, nullptr, "assets/enemies/02_treesqueak_attack.png" },  // 20x23, four views (art/enemies/anim/02_treesqueak/build.py): idle rest, stretch, ears perked, squash at 260 ms; alt = the squeak, one step a volley
    { "assets/enemies/03_qique.png",                  {}, 4, false, "assets/enemies/03_qique_flap.png", "assets/enemies/03_qique_peck.png" },  // 20x20, four views (art/enemies/anim/03_qique/build.py): perched rest, stretch, wing shake, squash at 260 ms; alt = the peck, held through a burst; flap = the flight: take-off, air, land (3 frames)
    { "assets/enemies/04_lili.png",                   {}, 4 },  // 28x22, 4 dirs (D R U, L mirrored; art/enemies/anim/04_lili/build.py): pink many-legged scuttler; frames 0-2 its run (Lili::anim_frame steps 0 1 2 1 at 260 ms), 3 the pinch: braced, ears in
    { "assets/enemies/05_crowing_crested_cobra.png",  {}, 4, false, "assets/enemies/05_crowing_crested_cobra_slither.png", "assets/enemies/05_crowing_crested_cobra_hiss.png" },  // 26x24, four views (art/enemies/anim/05_crowing_crested_cobra/build.py): coiled rest, rear, tail curl, low at 260 ms; alt = the hiss, one step a volley; flap = phase 2: the uncoiling hiss, then the 4-pose slither wave (5 frames)
    { "assets/enemies/redraws/06_wakmangganchi_aragondi.png", {}, 8, true, nullptr, nullptr, nullptr, 1, 1, nullptr, 0, "assets/enemies/redraws/06_wakmangganchi_aragondi_bite.png" },   // giant, the Dajna's size (302x166), one view: seven roaring heads, mouths snapping, drool, rivers running, bamboo swaying; one row per direction; its two lowest heads are parts (the bite sheet), not on this one
    { "assets/enemies/07_alber.png",                  {}, 3, false, nullptr, nullptr, nullptr, 1, 1, nullptr, 0 },   // big (frame 72x64), 4 dirs (front, side, back; left mirrored): its one animation, flying -- a 3-frame wingbeat x 260 ms (cut from 6: 0 2 4)
    { "assets/enemies/08_snawfus.png",                {}, 4, false, "assets/enemies/08_snawfus_gallop.png", "assets/enemies/08_snawfus_volley.png" },  // 44x44, four views, PixelLab (art/enemies/anim/08_snawfus/build.py): idle breathing 4 x 260 ms; flap = the gallop, 4 big poses (130 ms fast, 260 slow; the user asked for it quicker); alt = reared, the volley
    { "assets/enemies/09_questing_beast.png",         {}, 4, false, "assets/enemies/09_questing_beast_gallop.png", "assets/enemies/09_questing_beast_throw.png" },  // 44x44, four views, PixelLab (art/enemies/anim/09_questing_beast/build.py): idle neck sway 4 x 260 ms; flap = 8 a direction, all its walk: 0-3 played at 130 ms for the dash, 4-7 at 260 ms for the slow walk; alt = the braced shake, a spot volley
    { "assets/enemies/redraws/10_grand_goule.png",            {0, 1, 0, 2} },   // big (frame 98x65), one view in all 8 dirs: gaunt blue bat-winged gargoyle, long beak; 1 head drawn back, 2 beak gaping: the frame its ring leaves on
    { "assets/enemies/11_paoxiao.png",                {}, 5, false,
      "assets/enemies/11_paoxiao_leap.png", "assets/enemies/11_paoxiao_shut.png",
      nullptr, 1, 1, nullptr, 0, nullptr, "assets/enemies/11_paoxiao_spawner.png" },  // 56x52, four views, PixelLab (art/enemies/anim/11_paoxiao/build.py): idle 5 x 260 ms, the CRY on frame 2, the flank eye rolling and swelling; alt = phase 2: the front view, its flank eye gone (always faces forward); flap = 0-3 the sprint, 4-5 the eye snapping open (the warning), 130 ms a pose
    { "assets/enemies/redraws/12_ebigane.png",                {0, 1, 0, 2}, 3, false, nullptr },   // big (frame 104x68), left view, right-hand directions mirrored: rat-bodied predator, peach fins, ringed tail; 1 fins flared (the pentagram), 2 jaws wide (the screech); fly = running through the air
    { "assets/enemies/redraws/13_beast_of_the_charred_forests.png", {0, 1, 0, 1} },   // big (frame 98x68), one view in all 8 dirs: eyeless coal beast looking down at you, orange gullet; idle 0 and 1, pose 2 reared with an ember ring, held as a shot leaves its mouth
    { "assets/enemies/14_lodsilungur.png",            {}, 5, false, "assets/enemies/14_lodsilungur_dash.png", "assets/enemies/14_lodsilungur_flick.png" },  // 48x48, four views, PixelLab (art/enemies/anim/14_lodsilungur/build.py): swim 5 x 260 ms, the INHALE on frame 1; alt = the beard flick; flap = 0-3 the dash (130 ms), 4 the slam squash at the wall
    { "assets/enemies/15_ofuguggi.png",               {}, 5, false, "assets/enemies/15_ofuguggi_swim.png" },  // 48x48, four views, PixelLab (art/enemies/anim/15_ofuguggi/build.py): TAIL FIRST -- each column faces away from that way; swim sheet always on: 0-3 the swim (260 ms, 160 in phase 2), 4 fins flared (the fans), 5 belly swollen (the swell); idle = the clock for the fans (frame 1)
    { "assets/enemies/redraws/16_kamaitachi.png",     {}, 5, false, nullptr, "assets/enemies/redraws/16_kamaitachi_move.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 9 },  // 47x55, a white kawaii cat in a water tornado (art/enemies/anim/16_kamaitachi/build.py, PixelLab), front only: rest, paws coming up, PAWS UP (2), held, paws PAT the water (4); alt (53x56) = 0-1 crouched, 2-3 the dash (mirrored going left), 4 braking, 5-8 the spin; 260 ms a pose on its own clock (Kamaitachi::anim_frame)
    { "assets/enemies/redraws/17_qiqirn.png",         {}, 5, false, "assets/enemies/redraws/17_qiqirn_run.png" },  // 52x52, four views, PixelLab (art/enemies/anim/17_qiqirn/build.py): the fit, 5 x 260 ms, the convulsion on frame 1 (the ring); flap = the frightened gallop, 130 ms a pose
    { "assets/enemies/redraws/18_vatnaormur.png",     {}, 8 },         // 66x52, front only, no water (art/enemies/anim/18_vatnaormur/build.py, PixelLab + the still): 0-3 rest, body HEAVED (1), head drawn down, AGAPE (3); 4-7 the spew, its head swung left to right; 260 ms a pose on its own clock (Vatnaormur::anim_frame)
    { "assets/enemies/redraws/19_skeljaskrimsli.png",         {}, 5 },  // 67x61, front only, NO TAIL (art/enemies/anim/19_skeljaskrimsli/build.py, PixelLab): rest, plates BRISTLING (1), settling, MOUTH WIDE and lit (3), jaw shut; 260 ms a pose on its own clock (Skeljaskrimsli::anim_frame)
    { "assets/enemies/redraws/20_sermilik.png",       {}, 5, false, nullptr, "assets/enemies/redraws/20_sermilik_paw.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 4 },  // 64x75, front only (art/enemies/anim/20_sermilik/build.py, PixelLab): rest, back rising, MOUTH WIDE (2: the snowflakes), closing, settling; alt (70x66) = the paw swipe: lifted, raised, SWIPED (2: the ice lumps), down; 260 ms a pose on its own clock (Sermilik::anim_frame)
    { "assets/enemies/21_asp.png",                    {}, 5, false, nullptr, nullptr, nullptr, 1, 1, nullptr, 0, nullptr, "assets/enemies/21_asp_heads.png" },   // medium (frame 48x49), 4 views (D the still, R side, U back, L = R mirrored; art/enemies/anim/21_asp/build.py, PixelLab + hand fixes): coiled serpent; 5 x 260 ms (cut from 10 drawn: 0 2 4 7 8) -- 0 rest, 1 tail rising, 2 tail tip pressed to its ear, 3 mouth opening, 4 tongue fully out (the hiss)
    { "assets/enemies/22_cactus_cat.png",             {}, 8, false, "assets/enemies/22_cactus_cat_slash.png" },  // 58x54, front only in all 8 dirs, PixelLab + hand (art/enemies/anim/22_cactus_cat/build.py), 260 ms: idle = phase 1, the DRUNK sway (eyes shut, grin), 8 frames, its branched cactus tail swinging the other way (tail out right f2, far left f6); flap = phase 2, the SLASH (4 frames): 0 wind-up (blades drawn in), 1 BLADES OUT (fire; held while dashing), 2 flung flat, 3 straightening -> the idle
    { "assets/enemies/23_olgoi_khorkhoi.png",         {}, 12, true, "assets/enemies/23_olgoi_khorkhoi_spinup.png", "assets/enemies/23_olgoi_khorkhoi_spin.png", nullptr, 1, 1, nullptr, 170 },   // giant (frame 320x124: the whole arena, its ringed body runs off the right edge), one view, one row per direction: the arch heaves and leans, the body slithers, the head dips and the maw's lobes spread, feelers whip; flap = the spin firing up (11 frames, once, as it enrages); alt = the head and blades spinning with the body pumping; 12 frames in a 2.04 s loop
    { "assets/enemies/24_zoureg.png",                 {}, 6, false, "assets/enemies/24_zoureg_dash.png", "assets/enemies/24_zoureg_windup.png", nullptr, 1, 1, nullptr, 0 },  // medium (frame 44x29), 4 dirs (front, side, back; left mirrored): 6-frame idle; flap = the dash, uncoiled and thrown like a knife; alt = drawn back and glowing hotter, shown while it aims
    { "assets/enemies/25_myrmecoleon.png",            {}, 5 },
    { "assets/enemies/redraws/26_akhekh.png",                 {0, 1, 0, 2} },
    { "assets/enemies/27_grootslang.png",             {}, 5, false, nullptr, "assets/enemies/27_grootslang_trunk.png" },  // 67x59, front only (art/enemies/anim/27_grootslang/build.py): its head sinks and rises, ears fan, rattle shakes; alt = the trunk loop on the same clock: 1 coming up, 2-4 CURLED UP, its tip at the player (the diamonds), 0 coming down (Grootslang::alt_pose)
    { "assets/enemies/28_opimachus.png",              {}, 5, false, nullptr, nullptr, nullptr, 1, 1, nullptr, 0 },   // medium (frame 48x54), front only in all 8 dirs, never mirrored (art/enemies/anim/28_opimachus/build.py: the still + PixelLab crest, hand head moves): 5 x 260 ms -- 0 rest, 1 crest lifting, 2 CREST BLOWN OUT (the ear rings; plume tips (-5,-49) (+15,-51) (+35,-31) (+43,-15)), 3 head drawn back, 4 THE PECK (head dips; beak tip (-1,+11), else (-1,+3))
    { "assets/enemies/redraws/29_karnabo.png",                {0, 1, 0, 1} },   // big (frame 98x65), one view in all 8 dirs: stooped green bogey in a huge slate robe, trunk of a nose; idle 0 and 1, pose 2 hands flung out, trunk coiled in a ring, held as a shot leaves it
    { "assets/enemies/30_dajna.png",                  {}, 8, true, "assets/enemies/30_dajna_sit.png", "assets/enemies/30_dajna_sat.png" },   // fills the top of the arena: one row per direction
    { "assets/enemies/redraws/31_man_eating_boulder.png",     {0, 1, 0, 1} },   // big (frame 98x65), one view in all 8 dirs: moss-draped boulder that is mostly mouth; idle 0 jaws open and 1 shut, pose 2 reared, jaws widest, held as rocks leave its gullet
    { "assets/enemies/redraws/32_angont.png",         {}, 5 },          // gold-olive coils, shaded poison skulls; reviewed first pose, breathing
    { "assets/enemies/33_tsenagahi.png",              {0, 1, 0, 2} },  // 46x43, 8 views, rocking forward (1) and back (2): the user's pick, 2026-12-13; on its own clock (TsenaGahi::anim_frame)
    { "assets/enemies/redraws/34_anaye.png",                  {}, 9, true },   // giant (frame 130x118), one view in all 8 dirs: armoured bone-masked titan, feather crest, reality-shard axe; 9 poses 260 ms, picked by Anaye::anim_frame: idle, lift, slam
    { "assets/enemies/redraws/35_lomie.png",                  {0, 1, 0, 2} },
    { "assets/enemies/redraws/36_cu_sith.png",                {0, 1, 0, 2} },
    { "assets/enemies/redraws/37_celestial_stag.png",         {}, 5, false, nullptr, nullptr, nullptr, 1, 1, nullptr, 0 },   // big (frame 98x65), 4 dirs (front, side, back; left mirrored): the spectral stag of the shard caves; 5 frames at the torches' 150 ms, its antlers' rainbow stripes a step along each frame, strobing as the torch flames do
    { "assets/enemies/redraws/38_igtuk.png",                  {0, 1, 0, 2} },
    { "assets/enemies/redraws/39_ajaju.png",          {}, 5, false, nullptr, "assets/enemies/redraws/39_ajaju_lick.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 7 },  // 64x67, front only (art/enemies/anim/39_ajaju/build.py, PixelLab): rest, rising, TONGUES FLUNG (2: the sickles), tail flicking, MOUTH WIDE (4: wa-o); alt = 0-2 the lick, SHOT OUT on 1, 3-6 the stilt walk; 260 ms a pose on its own clock (Ajaju::anim_frame)
    { "assets/enemies/redraws/40_slide_rock_bolter.png",      {}, 3, false, nullptr, nullptr, nullptr, 1, 1, nullptr, 0 },   // big (frame 98x65), side on, right views mirrored: the rock-hided, moss-backed whale, beached and flopping uncomfortably (the user); 3 x 260 ms (cut from 6: 0 2 4)
    { "assets/enemies/redraws/41_sasnalkahi.png",     {}, 5 },
    { "assets/enemies/redraws/42_nykur.png",          {}, 8 },  // 42x69, side on, mirrored for left (art/enemies/anim/42_nykur/build.py, PixelLab): 0-3 the run, MANE TOSSED on 2; 4-7 at the wall, NEIGHING on 5, MANE SWUNG on 7; 260 ms a pose on its own clock (Nykur::anim_frame)
    { "assets/enemies/redraws/43_sazae_oni.png",      {}, 5 },  // 69x69, front only (art/enemies/anim/43_sazae_oni/build.py, PixelLab): rest, SPINES BRISTLED (1), drawing a breath, JAWS WIDE (3), SHRUNK into its shell (4); 260 ms a pose on its own clock (SazaeOni::anim_frame)
    { "assets/enemies/redraws/44_itqiirpak.png",              {0, 1, 0, 1} },   // giant (frame 130x88), 8 dirs (DL mirrored): a huge hand, a palm mouth with a long tongue, a mouth and tongue on each fingertip, a plain thumb; idle 0 1, pose 2 mouths wide, held on each shot
    { "assets/enemies/redraws/45_kusa_kap.png",       {0, 1, 0, 2} },   // big (frame 98x65), 8 dirs (left mirrored): rust sea eagle, a dugong in its talons; wings level, raised, highest
    { "assets/enemies/redraws/46_lusca.png",          {0, 1, 0, 2} },   // big (frame 98x65), 8 dirs (left mirrored): tall shark head on crimson octopus arms; jaws open, half open, nearly shut
    { "assets/enemies/47_moha_moha.png",              {}, 8, true, nullptr, nullptr, nullptr, 1, 1, nullptr, 0 },  // approved side view: 8 frames x 260 ms (cut from 24: every third), always facing right
    { "assets/enemies/48_bjarndyrakongur.png",        {}, 6, true, nullptr, nullptr, nullptr, 1, 1, nullptr, 0 },   // giant (frame 64x142, drawn 57x136), front view only, the user's own drawing: standing polar bear king; breath rising on 1-7, hands swaying a pixel, ear tufts flaring on 3-4 and 8-9, star twinkling, a cold-breath puff from the mouth on old 5-9; 6 frames x 260 ms (cut from 12: the evens); one row per direction
    { "assets/enemies/redraws/49_physeter.png",       {}, 8, true },   // mutant sperm whale first pose, breathing; one row per direction
    { "assets/enemies/redraws/50_teakettler.png",             {}, 5, false, "assets/enemies/redraws/50_teakettler_walk.png", "assets/enemies/redraws/50_teakettler_steam.png" },  // 32x29, four views (art/enemies/anim/50_teakettler/build.py): rest, WHISTLE (frame 1), puff trailing, rest, squash at 260 ms (1.3 s, the old loop); alt = the steam snort, one step a volley; walk = backwards, 4 poses at 260 ms
    { "assets/enemies/redraws/51_aspidochelone.png",   {}, 8, true },  // island turtle first pose, no water beneath; breathing fallback
    { "assets/enemies/redraws/52_sannaja.png", {}, 8, true, "assets/enemies/redraws/52_sannaja_turn.png", "assets/enemies/redraws/52_sannaja_body.png", nullptr, 1, 1, nullptr, 0, "assets/enemies/redraws/52_sannaja_eyes.png" },  // biggest enemy (352x224 frames): legs only (rock pillars bound by flesh); flap: the turn -- it backs right and lowers its head (forward), lifts it (backward); alt: head down, mouthless, void eyes; parts: the glints turned on the player, then each eye's shut lid
    { "assets/enemies/redraws/53_come_at_a_body.png",         {}, 5, false, "assets/enemies/redraws/53_come_at_a_body_dash.png", "assets/enemies/redraws/53_come_at_a_body_spit.png" },  // 42x29, four views (art/enemies/anim/53_come_at_a_body/build.py): rest, stretch, rest, squash, rest at 260 ms (1.3 s, the old loop; it spits as frame 1 comes); alt = the spit, then the spit fading, by idle frame; dash = rush (260 ms a pose) and flight (390 ms)
    { "assets/enemies/54_billdad.png",                {0, 1, 0, 2}, 3, false, "assets/enemies/54_billdad_slap.png", "assets/enemies/54_billdad_jump.png" },  // medium, front only; frame 1: the spring; alt = the leap and the slam it lands on; flap = phase 2, its back to us: in the air, tail raised, tail down, standing, the flick (art/enemies/anim/54_billdad/build.py)
    { "assets/enemies/55_wapaloosie.png",             {}, 5, false, "assets/enemies/55_wapaloosie_flap.png",
      "assets/enemies/55_wapaloosie_up.png", "assets/enemies/55_wapaloosie_log.png", 8, 3 },                         // 26x26, front + side only (art/enemies/anim/55_wapaloosie/build.py): rest, HUMP (frame 1), rest, low, rest at 260 ms (1.3 s, the old loop); alt: reared up, same layout, chest up on 1; flap (Wapaloosie::flap_phase): standing up (hump high, crouched rear) and the spore burst
    { "assets/enemies/56_moskitto.png",               {}, 5, false, "assets/enemies/56_moskitto_grab.png" },  // 31x37, front view only, a flyer (art/enemies/anim/56_moskitto/build.py): wings up (the stings), mid, down, mid, up with the needle thrust (frame 4), 260 ms each; grab = the wingbeat with legs snapping open and shut
    { "assets/enemies/57_dingbat.png",                {}, 5, false, "assets/enemies/57_dingbat_stare.png", "assets/enemies/57_dingbat_catch.png" },  // 48x40, front only (a flyer), PixelLab (art/enemies/anim/57_dingbat/build.py): gliding wingbeat 5 x 260 ms, downstroke on frame 2; alt = perched, catching (cupped wings); flap = 0-1 the stare (cupped, flare), 2 guard in, 3 guard out
    { "assets/enemies/58_agropelter.png",             {}, 5 },   // 60x44, front only (it never moves), PixelLab (art/enemies/anim/58_agropelter/build.py): rest, RIGHT lash (1), arms wide, LEFT lash (3), SCREAM (4) -- 260 ms, the old 1.3 s loop
    { "assets/enemies/redraws/59_tripodero.png",              {}, 5, false, "assets/enemies/redraws/59_tripodero_dance.png" },  // 44x56, four views, PixelLab (art/enemies/anim/59_tripodero/build.py): 5 x 260 ms -- 1 legs tall, the SLUG; 3 the pouch SPIT; flap = the dance, 4 poses at 260 ms
    { "assets/enemies/60_rumptifusel.png",            {}, 5, false, nullptr, nullptr, nullptr, 1, 1, nullptr, 0 },   // 56x44, one 3/4 view facing left in every direction (never mirrored), PixelLab (art/enemies/anim/60_rumptifusel/build.py): flat, rising, REARED belly bared (frame 2, the sheets), still up, coming down -- 5 x 390 ms, its old ~1.94 s loop
    { "assets/enemies/redraws/61_roperite.png",       {}, 9, false, "assets/enemies/redraws/61_roperite_dash.png", nullptr, nullptr, 1, 1, nullptr, 0, nullptr, "assets/enemies/61_roperite_ghosts.png" },  // big (frame 60x62), the user's approved 39x52 front still, one view in every direction (art/enemies/anim/61_roperite/build.py), always walking or dashing (the user): idle 9 x 260 ms -- the walk bound/contact/bound cycles under everything; 0-2 walking, 3-5 the rope GROWING, 6 THE LASSO fully out, 7-8 the rope drawn back; flap = the DASH, 4 x 260 ms (crouch-stride, air, crouch-stride, air); spawner = the ghost herd: 13 square 62x62 cells, 0-8 the idle, 9-12 the dash
    { "assets/enemies/62_hugag.png",                  {}, 5, false, "assets/enemies/62_hugag_stomp.png", "assets/enemies/62_hugag_walk.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 4 },  // big, one view (from the side, after the user's reference): a bush of a body on stilt legs, a bare neck and lumpy head; frame 2 bellow (mouth open); flap = stomping in place, frames 1 and 3 the slams (phase 2); alt = the walk, 4 frames (phase 1, f0 contact)
    { "assets/enemies/redraws/63_hidebehind.png",             {}, 4 },  // big (frame 52x48), front only: faceless shaggy fur cone, a fan of hooked claws raised at each side (the user's 49x46 still); idle (art/enemies/anim/63_hidebehind/build.py, PixelLab) 4 x 260 ms in order: rest, breathing in (risen, claws curling), fists + eyes shut, breathing out; UL L DL mirrored
    { "assets/enemies/redraws/64_dungavenhooter.png", {}, 8, false, nullptr, "assets/enemies/redraws/64_dungavenhooter_walk.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 4 },         // big (frame 98x65), 8 views (UL L DL the mirrors of UR R DR): the old-path model the user picked (assets/enemies/64_dungavenhooter.png), recoloured to the NES style (art/enemies/anim/64_dungavenhooter/oldpath/restyle.py: flat base/shadow, plate seams, shaded spiked steel ball; same pixels, same silhouette); the slap 8 x 260 ms, the club down on f6 (IMPACT); alt = phase 2's walk (p2/build.py), 4 frames: left step jaws open / passing shut, ball at the top / right step jaws open / passing, the club down on f3 (IMPACT); UR U walk with the mouth out of sight
    { "assets/enemies/redraws/65_mice_that_eat_iron.png",     {}, 4, false, nullptr, "assets/enemies/redraws/65_mice_that_eat_iron_walk.png" },   // 28x23, front only: three mice sharing an iron beam (the user), gnawing it out of step -- rest, then each dips in turn, 260 ms (art/enemies/anim/65_mice_that_eat_iron/build.py); alt = the same gnaw with their feet stepping, while it drifts (MiceThatEatIron::alt_pose)
    { "assets/enemies/redraws/66_ayotochtli.png",     {}, 5, false, "assets/enemies/redraws/66_ayotochtli_roll.png" },  // 48x35, four views (art/enemies/anim/66_ayotochtli/build.py): rest, HUNCH (frame 1, the ring), rest, low, rest at 260 ms (1.3 s, the old loop); roll sheet: 0 hunch, 1 ball (guard in/out), 2-5 the roll, a plain spinning ball (the user) -- 65 ms a pose fast, 130 slow (the user asked for it faster, twice)
    { "assets/enemies/redraws/67_lagopus.png",                {0, 1, 0, 2}, 3, false, nullptr, "assets/enemies/redraws/67_lagopus_fly_tucked.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 4 },  // 42x36, front only: breathing idle (art/enemies/anim/67_lagopus/build.py); alt = flying, legs tucked, 56x38, 4 poses (build_fly2.py)
    { "assets/enemies/redraws/68_shuyu.png",                  {}, 5, false, "assets/enemies/redraws/68_shuyu_flap.png" },  // 50x41, four views (art/enemies/anim/68_shuyu/build.py): rest, jab (1), rest, jab (3), rest at 260 ms (1.3 s, the old loop); flap (phase 2) = PixelLab wingbeat up, mid, down, mid -- 260 ms a pose landed, 130 in the air (Shuyu::update)
    { "assets/enemies/69_bes_chem.png",               {}, 5, false, "assets/enemies/69_bes_chem_fly.png", "assets/enemies/69_bes_chem_perch.png" },  // 45x39, front view only (art/enemies/anim/69_bes_chem/build.py, PixelLab): chest mouth shut, WIDE (frame 1, the burst), opening, rest, clenched, wings beating over it (phase 1) -- 260 ms, 1.3 s; alt = the same mouth cycle, wings still (perched, phase 2); flap = flying: wings down, out, up, out, legs tucked
    { "assets/enemies/70_trollgadda.png",             {}, 5, false, "assets/enemies/70_trollgadda_shake.png" },   // big, side view only (mirrored when the player is on its left): green pike, a tree wedged in its jaws; tail flicking, crown swaying; frame 2 jaws strained widest; flap = the shake sheet, always on (Trollgadda::flap_phase): 12 a view, 0-3 swaying, 4-7 shaken hard, 8-11 thrashing
    { "assets/enemies/redraws/71_namungumi.png",              {}, 8, false, "assets/enemies/redraws/71_namungumi_beam.png" },   // 52x40, front view only, PixelLab (art/enemies/anim/71_namungumi/build.py): breath 0-4 (crest highest on 2), steps 5-7, 260 ms; flap = the beam, 8 angles x (charge: the line dashed across its body, fire: solid + recoil)
    { "assets/enemies/72_mahwot.png",                 {}, 4, false, "assets/enemies/72_mahwot_close.png", "assets/enemies/72_mahwot_roar.png", nullptr, 1, 1, nullptr, 0 },  // 60x40, side view only (left mirrored), PixelLab (art/enemies/anim/72_mahwot/build.py): the swim, 4 x 105 ms (its old pace, the user); alt = the roar, one held pose, jaws wide -- the beam leaves its mouth; flap = the mouth CLOSING after the breath, slowly, across its cooldown (Mahwot::flap_phase)
    { "assets/enemies/73_liderc_anim.png",                    {}, 4, false, "assets/enemies/73_liderc_streak.png", nullptr, nullptr, 1, 1, "assets/enemies/73_liderc_prints.png" },  // 48x48, front only (floating phaser): idle 4 x 260 ms flames leaping, frame 2 the flare-up (spit); flap = the streak pose, legs tucked; fades in only as the player nears; prints: human + goose foot
    { "assets/enemies/74_bes_rap.png",                {}, 5, false, "assets/enemies/74_bes_rap_lunge.png" },  // 41x43, front view only, always as drawn, PixelLab (art/enemies/anim/74_bes_rap/build.py): skinny pink pig ghoul squatting; 1 winds up, 2 head turned to us spitting glue, 3 jaw closing, 4 breathes out, 260 ms; flap = the lunge, arms flung ahead, held while it dashes (BesRap::flap_phase)
    { "assets/enemies/redraws/75_makalala.png",               {}, 5, false, "assets/enemies/redraws/75_makalala_fly.png" },  // 45x51, D/R/U with L mirrored. PixelLab first version (art/enemies/anim/75_makalala/build.py): slate ground bird, ivory club on its head; 5 x 260 ms, f2 = wings flung out, beak gaping (the spray); flap = flying, 4 frames per 0.28 s (raised, level, lowered, level), the club pinned at (+24.3, -21.6) from the frame centre (mirrored facing left)
    { "assets/enemies/redraws/76_loch_oich_monster.png", {}, 3, false, nullptr, "assets/enemies/redraws/76_loch_oich_monster_swim.png" },   // 53x54, front only (art/enemies/anim/76_loch_oich_monster/build.py, PixelLab): rest, BARK (frame 1), settle at 260 ms; alt = the same beats swimming, humps rolling (phase 2)
    { "assets/enemies/redraws/77_hoga.png",           {}, 5 },         // 52x40, front only (art/enemies/anim/77_hoga/build.py, PixelLab): rest, opening, BELLOW (frame 2), closing, settling at 260 ms
    { "assets/enemies/78_zankallala.png",             {}, 5, false, "assets/enemies/78_zankallala_run.png", nullptr, nullptr, 1, 1, nullptr, 0 },  // medium (frame 58x53), 4 dirs (front, side, back; left mirrored): hairy trickster in a beehive hat riding a jerboa; 5 frames x 260 ms (cut from 10: 0 2 3 6 8), frame 2 (old 3) the boast, staff raised; flap = the dash, staff levelled ahead
    { "assets/enemies/redraws/79_ugjuknarpak.png",            {}, 5, false, nullptr, "assets/enemies/redraws/79_ugjuknarpak_pounce.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 4 },  // 64x65, front only (art/enemies/anim/79_ugjuknarpak/build.py, PixelLab): rest, left claw up, BITE (frame 2), right claw up, settle at 260 ms; alt = the pounce, 74x75: crouch (leaning left or right by direction), leap, stretch, land
    { "assets/enemies/redraws/80_bes_kotak.png",             {}, 5, false, nullptr, "assets/enemies/redraws/80_bes_kotak_sit.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 4 },  // 56x53, front only (art/enemies/anim/80_bes_kotak/build.py, PixelLab): rest, lid lifting, LID OFF (frame 2), lid shut, MOUTH wide (frame 4) at 260 ms; alt = the sit: arms up, lifted, dropping, landed squashed
    { "assets/enemies/redraws/81_ieltxu.png",         {}, 7 },         // 53x35, front only (art/enemies/anim/81_ieltxu/build.py, PixelLab), always LIT -- in the dark it is unseen: 0-4 the breath (drawing in, chest glowing, BEAK WIDE, held, trailing off), 5-6 the heat (wings down, THROWN OPEN), 260 ms a pose on its own clock (Ieltxu::anim_frame)
    { "assets/enemies/redraws/82_nadubi.png",         {}, 5, false, nullptr, "assets/enemies/redraws/82_nadubi_move.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 8 },  // 61x57, front only (art/enemies/anim/82_nadubi/build.py, PixelLab + its own legs): rest, claw up, RAKE (2), claw back, mouth open; alt (61x74) = 0-3 the skitter, BRACED with its spines flared (3), 4-7 reared up: left claw high, SLASH, right claw high, SLASH; 260 ms a pose on its own clock (Nadubi::anim_frame)
    { "assets/enemies/redraws/83_beast_of_barrisdale.png",    {}, 5, true, "assets/enemies/redraws/83_beast_of_barrisdale_block.png", "assets/enemies/redraws/83_beast_of_barrisdale_fly.png", nullptr, 1, 1, nullptr, 0 },  // 100x65, one left-facing view, Dingbat's choppiness: its 5 poses at 260 ms (cut from 10 cells: 0 2 4 6 8; the alt cut the same); alt = airborne for all phase two; flap = the block, wrapped in its wings for the whole hang (7 frames: closing, A B C B A, opening)
    { "assets/enemies/redraws/84_kigutilik.png",        {}, 5 },  // 31x68, front only (art/enemies/anim/84_kigutilik/build.py, PixelLab): rest, JAWS WIDE head up (1), JAWS WIDE head down (2), JAWS WIDE head up (3), jaws closing; 260 ms a pose on its own clock (Kigutilik::anim_frame)
    { "assets/enemies/redraws/85_nanabolele.png",       {}, 4, false, nullptr, "assets/enemies/redraws/85_nanabolele_blaze.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 2 },  // 65x71, front only (art/enemies/anim/85_nanabolele/build.py, PixelLab): the stomping walk, left up, STOMP, right up, STOMP; alt = the blaze, rearing, JAWS WIDE (1); 260 ms a pose on its own clock (Nanabolele::anim_frame)
    { "assets/enemies/redraws/86_leucrocotta.png",      {}, 4, false, nullptr, "assets/enemies/redraws/86_leucrocotta_gallop.png", nullptr, 1, 1, nullptr, 0, nullptr, nullptr, 4 },  // 53x61, front (art/enemies/anim/86_leucrocotta/build.py, PixelLab): step, step (jaws parting), JAWS GAPING (2, the voice), CLACK (3, the bone bars), 260 ms; alt = the gallop, 82x62, right and left each drawn (the user), 130 ms a pose (Leucrocotta::anim_frame)
    { "assets/enemies/redraws/87_corocotta.png",                     {}, 5 },  // big, 8 dirs: grey hyena-wolf, bristling mane, colour-shifting eyes; frame 2 jaws wide
    { "assets/enemies/redraws/88_amixsak.png",                       {}, 5 },  // big, 8 dirs: risen empty walrus hide, floating; frame 2 flippers flung high to seize
    { "assets/enemies/redraws/89_cuero.png",                  {}, 5, false, nullptr, nullptr, nullptr, 1, 1, nullptr, 0 },   // big (frame 98x65), one view: the living stretched cowhide, clawed rim, rippling and heaving (the user)
    { "assets/enemies/redraws/90_chipekwe.png",              {0, 1, 0, 2} },   // big (frame 98x65), 8 dirs (R, UL, DL mirrored): huge periwinkle beast, one ivory horn, a trunk in the middle of its face; weight shifting, trunk swinging, feet planted
    { "assets/enemies/redraws/91_kurrea.png",                {0, 1, 0, 2} },   // big (frame 98x65), 8 dirs (L, UR, DL mirrored): dark purple serpent of reality shard in one great loop, rainbow crystal plates, one colour each; a slow ripple
    { "assets/enemies/redraws/92_siehnam.png",               {0, 1, 0, 2} },   // big (frame 98x65), 8 dirs (UL, L, DL mirrored): skull-faced night deer, vast bone antlers bloodied at the tips; head and antlers swaying
    { "assets/enemies/redraws/93_chipique.png",              {}, 8, true },   // big (frame 98x65), one view in all 8 rows (no turning, the user): grey and purple serpent arching over the canoe held in its coil, hooded rider paddling; neck, tail and paddle move, blood falls
    { "assets/enemies/redraws/94_trochus.png",               {0, 1, 0, 2} },   // big (frame 98x69), one view in all 8 dirs: the "wheel" of Aelian, a blue spoked wheel with long bone spikes and a taller crest; rocks round its hub
    { "assets/enemies/redraws/95_wendigo.png",               {0, 1, 0, 2} },   // big (frame 102x66), one front view in all 8 dirs: bone demon of the winter, skull face, crimson eyes, huge spiked arms, ice horns, icicles; arms rise and spread
    { "assets/enemies/redraws/96_bregdi.png",                {0, 1, 0, 2} },   // big (frame 98x72), one view in all 8 dirs, no water: tall gray sea beast of Shetland, gaping jaws, ivory teeth, long fins that sweep up over its head
    { "assets/enemies/redraws/97_ro.png",             {}, 8, true },   // the only black enemy: charcoal hide, black outline, red accents; reviewed first pose, breathing
    { "assets/enemies/98_boiuna.png",                        {}, 12, true, nullptr, nullptr, nullptr, 1, 1, nullptr, 130 },  // giant (frame 192x176, drawn 163x162), front view only: great green river snake, its winding body laid out behind, its front reared and arched over, head hanging open-mouthed, yellow slit eyes; 12 frames in a 1.56 s loop -- a wave runs back along it to the tail's tip (the back moves more than the front), it breathes, the head lifts a pixel on 4-8; one row per direction
    { "assets/enemies/redraws/99_fad_felen.png", {}, 5, true, nullptr, "assets/enemies/redraws/99_fad_felen_standing.png", nullptr, 1, 1, nullptr, 0 },  // approved crouched idle; alt = standing on hind legs; both 5 frames x 260 ms (cut from 10: the evens)
    { "assets/enemies/100_flesh_planet.png",          {}, 8, true },   // giant: the final boss's ball (final_boss_views, one row a direction, all alike) -- the rest of its fight later
};
static const int ENEMY_SHEET_COUNT = sizeof(ENEMY_SHEETS) / sizeof(ENEMY_SHEETS[0]);

// The idle sheet of an enemy and its layout, for anything that draws one
// outside a fight (the story's boss sites on the map): the path, frames a
// row, and whether it is one row a direction. Null for an enemy not drawn.
const char* enemy_sheet_info(int id, int* frames, bool* rows) {
    if (id < 0 || id >= ENEMY_SHEET_COUNT || !ENEMY_SHEETS[id].path) return nullptr;
    if (frames) *frames = ENEMY_SHEETS[id].frames;
    if (rows)   *rows   = ENEMY_SHEETS[id].rows;
    return ENEMY_SHEETS[id].path;
}

// A log whose sheet has tilt rows rocks by stepping them -- flat, right end
// up, flat, right end down -- ROCK_STEP s each, from its own age; its hitbox
// tilts with the row (LOG_TILT: the drawn rows lean ~10 degrees).
static const float ROCK_STEP = 0.25f;
static const float LOG_TILT  = 0.18f;   // radians
static int log_row(const Bullet& bl, const EnemySheet& es) {
    static const int STEPS[4] = { 0, 1, 0, 2 };
    return es.log_rows > 1 ? STEPS[(int)(bl.age / ROCK_STEP) % 4] : 0;
}
static const Uint32 STEP_MS = 260;
// Three-frame sheets play `loop` in 1.3 s. Every enemy but the bosses steps
// on the one STEP_MS beat (the user, 2026-11-18: the same frame rate for all
// battle sprites): the first pose held two beats, the rest one. The bosses
// keep their old 400/250 swing.
static const Uint32 LOOP_MS[4]      = { 2 * STEP_MS, STEP_MS, STEP_MS, STEP_MS };
static const Uint32 BOSS_LOOP_MS[4] = { 400, 250, 400, 250 };

// The idle frame an enemy sheet shows right now: three frames in `loop`
// order (LOOP_MS), more straight through at STEP_MS. Drawing and the breath
// hook (Enemy::breathe) both read it, so a volley leaves on the frame shown.
static int idle_frame_now(const EnemySheet& es, int id, Uint32 ms) {
    bool looped = es.frames == 3 && (es.loop[1] | es.loop[2] | es.loop[3]);   // a 3-frame sheet with no loop order plays straight through
    if (!looped) return (ms / (es.step_ms ? es.step_ms : STEP_MS)) % es.frames;
    const Uint32* L = enemy_is_boss(id) ? BOSS_LOOP_MS : LOOP_MS;
    Uint32 t = ms % (L[0] + L[1] + L[2] + L[3]);
    int step = 0;
    while (t >= L[step]) t -= L[step++];
    return es.loop[step];
}

// Sheet row for a FACE_* direction.
static int sheet_dir(int facing) {
    switch (facing) {
        case FACE_DOWN:       return 0;
        case FACE_DOWN_RIGHT: return 1;
        case FACE_RIGHT:      return 2;
        case FACE_UP_RIGHT:   return 3;
        case FACE_UP:         return 4;
        case FACE_UP_LEFT:    return 5;
        case FACE_LEFT:       return 6;
        default:              return 7;   // FACE_DOWN_LEFT
    }
}

// ── BattleScene ───────────────────────────────────────────────────────────────

// The fade up from black at the start and down to black at the end, in seconds.
static const float FADE_T  = BATTLE_FADE_T;
// A pack's next fight: the player's glide back and the enemy's drop, in seconds.
static const float CHAIN_T = ACTOR_APPEAR_T;
// A win: VICTORY in colour this long, then the rewards in the speech box.
static const float VICTORY_T = 1.2f;

BattleScene::BattleScene(Player* player, int enemy_id, bool chained, float from_x, float from_y) {
    _chained = chained;
    _from_x  = from_x;
    _from_y  = from_y;
    memset(_player_bullets, 0, sizeof(_player_bullets));
    memset(_enemy_bullets,  0, sizeof(_enemy_bullets));
    memset(_pickups,        0, sizeof(_pickups));

    _phase       = BATTLE_PHASE_INTRO;
    _player_ref  = player;
    _weapon_type = equipped_weapon(player).type;

    _bp = {};
    _bp.x      = ARENA_W * 0.5f;
    _bp.y      = ARENA_H - 80.0f;
    _bp.hp     = (float)player->stats.hp;
    _bp.max_hp = (float)player->stats.max_hp;
    // Any fight in debug (the user): the knife of the enemy's tier, the same
    // ore, oil and level as the F4 difficulty run (playtest_gear), in place of
    // the save's arsenal. Only the weapon: HP and the rest are the save's.
    // Not in a --raft run (the user): that one plays as a real game would, with the weapon as it is.
    if (debug_keys && !real_gear) {
        TrialGear g = playtest_gear(enemy_id);
        _fixed_gear = true;
        _trial_weapon = Weapon{};
        _trial_weapon.type     = WEAPON_KNIFE;
        _trial_weapon.material = g.ore;
        _trial_weapon.oil      = g.oil;
        _trial_level  = g.level;
        _weapon_type  = WEAPON_KNIFE;
    }
    // A shorter clock to try the time-out: BATTLE_TIME_LIMIT=secs.
    if (debug_keys)
        if (const char* tl = getenv("BATTLE_TIME_LIMIT")) { float v = (float)atof(tl); if (v > 0.0f) _time_limit = v; }
    _equip(_weapon_type);
    // Bombs: the save's -- or, in a debug fight, a few of its own, so the
    // bomb can be tried (the save's are left alone).
    _bombs = _fixed_gear ? 3 : item_count(player, ITEM_BOMB);

    seed_enemy_rng((unsigned int)SDL_GetTicks());
    _enemy    = enemy_create(enemy_id);
    _enemy_id = enemy_id;
}

// A difficulty trial: the base player's HP (a new game's 60), whatever the
// save has grown to, so every trial starts the same, and the knife in the
// tier's gear in place of whatever the save holds.
void BattleScene::set_trial(float drain_secs, const TrialGear& gear) {
    _trial      = true;
    _fixed_gear = true;
    _time_limit = 0.0f;   // a trial ends by its own drain
    _trial_secs = drain_secs > 1.0f ? drain_secs : TRIAL_DRAIN_SECS;
    _ts         = TrialStats{};
    _ts.gear    = gear;
    _bp.hp = _bp.max_hp = 60.0f;
    _trial_weapon = Weapon{};
    _trial_weapon.type     = WEAPON_KNIFE;
    _trial_weapon.material = gear.ore;
    _trial_weapon.oil      = gear.oil;
    _trial_level = gear.level;
    _equip(WEAPON_KNIFE);
    _bombs = 3;
}

// The intro's version of a fight (the story session's forced loss, --intro to
// test it): 3 bars of health and no bombs -- so Itqiirpak's grasp, a bar a
// hit, ends it on the third.
void BattleScene::set_intro() {
    _intro = true;
    _time_limit = 0.0f;   // the forced loss has no way out
    _bp.hp = _bp.max_hp = 3.0f * HP_PER_BAR;
    _bombs = 0;
    _silhouette = true;   // the hand out of the sea, black (docs/story.md)
}

// Firing as weapon w: its shape's profile, sped up by its oil, hitting as
// hard as its ore, with a shot a volley more per echo -- and the shot hitbox,
// the opaque bounds of its cell in the shot sheet. At the start of a fight
// and on every swap.
void BattleScene::_equip(WeaponType w) {
    _weapon_type = w;
    _bp.weapon = weapon_profile(_weapon_type);
    // What the weapon is made of and what has been bought for it: ore sets
    // the damage, oil the cooldown, echo the shots a volley.
    const Weapon& held = _fixed_gear ? _trial_weapon : _player_ref->arsenal[w];
    float base_rate = _bp.weapon.fire_rate;
    _bp.weapon.fire_rate  = faster_fire_rate(base_rate, held.oil);
    _bp.weapon.damage     = faster_damage(base_rate, _bp.weapon.damage, held.oil)
                          * material_power(held.material)
                          * level_damage_mult(_fixed_gear ? _trial_level : _player_ref->level);
    _bp.weapon.count     += held.echo;

    // The hitbox is the sprite: the opaque bounds of this weapon's cell, about
    // its centre, at the 2x it is drawn. Every ore row is the same shape.
    float r = _bp.weapon.radius;
    _shot_x0 = _shot_y0 = -r;
    _shot_x1 = _shot_y1 =  r;
    {
        const int CELL = PLAYER_SHOT_CELL;
        SDL_Surface* s = load_rgba(PLAYER_SHOT_SHEET);
        if (s) {
            int cx = (int)_weapon_type * CELL, x0 = CELL, y0 = CELL, x1 = -1, y1 = -1;
            for (int y = 0; y < CELL && y < s->h; y++)
                for (int x = 0; x < CELL && cx + x < s->w; x++)
                    if (((Uint8*)s->pixels)[y * s->pitch + (cx + x) * 4 + 3]) {
                        if (x < x0) x0 = x;
                        if (x > x1) x1 = x;
                        if (y < y0) y0 = y;
                        if (y > y1) y1 = y;
                    }
            if (x1 >= 0) {
                const int c = CELL / 2;
                _shot_x0 = (x0 - c) * 2.0f;  _shot_x1 = (x1 + 1 - c) * 2.0f;
                _shot_y0 = (y0 - c) * 2.0f;  _shot_y1 = (y1 + 1 - c) * 2.0f;
            }
            SDL_FreeSurface(s);
        }
    }
    float ex = fmaxf(-_shot_x0, _shot_x1), ey = fmaxf(-_shot_y0, _shot_y1);
    _shot_reach = sqrtf(ex * ex + ey * ey);
}

// Swap to the next or previous weapon the player owns, in arsenal order,
// wrapping. The choice is the player's equipped weapon from then on, so it
// carries out of the fight. The new weapon's cooldown starts at a quarter
// second at least: a swap is never a free extra volley.
// The TAB menu paused the fight and may have equipped or re-forged a weapon:
// fire as whatever is equipped now, with a swap's cooldown floor.
void BattleScene::sync_weapon() {
    if (_fixed_gear) return;   // a trial (or debug fight) keeps its knife
    _equip(_player_ref->equipped);
    _bp.fire_timer = fmaxf(_bp.fire_timer, 0.25f);
}

void BattleScene::_cycle(int dir) {
    if (_fixed_gear) return;   // a trial (or debug fight) keeps its knife
    WeaponType w = owned_neighbour(_player_ref, dir);
    _swap_t = 0.0f;                                  // the box shows even with only one weapon
    if (w == _player_ref->equipped) return;
    _player_ref->equipped = w;
    _equip(w);
    audio_play(SFX_SWAP);
    _bp.fire_timer = fmaxf(_bp.fire_timer, 0.25f);
    _swap_t = 0.0f;
}

BattleScene::~BattleScene() {
    delete _enemy;
    if (_sheet) SDL_DestroyTexture(_sheet);
    if (_flap)  SDL_DestroyTexture(_flap);
    if (_alt)   SDL_DestroyTexture(_alt);
    if (_log)   SDL_DestroyTexture(_log);
    if (_marks) SDL_DestroyTexture(_marks);
    if (_parts) SDL_DestroyTexture(_parts);
    if (_spawner_tex) SDL_DestroyTexture(_spawner_tex);
    if (_alt_white) SDL_DestroyTexture(_alt_white);
    if (_sheet_white) SDL_DestroyTexture(_sheet_white);
    if (_flap_white)  SDL_DestroyTexture(_flap_white);
    if (_bullets) SDL_DestroyTexture(_bullets);
    if (_item_icons) SDL_DestroyTexture(_item_icons);
    SDL_free(_solid);
    for (Uint8* m : _mask) SDL_free(m);
    for (SDL_Texture* t : _bullets_fade) if (t) SDL_DestroyTexture(t);
}

// ── update ────────────────────────────────────────────────────────────────────

// Eased progress of a chained intro: quick off the mark, soft landing.
float BattleScene::_chain_in() const {
    if (!_chained || _phase != BATTLE_PHASE_INTRO) return 1.0f;
    float k = _t / CHAIN_T;
    if (k >= 1.0f) return 1.0f;
    float u = 1.0f - k;
    return 1.0f - u * u * u;
}

// How dark the screen is, 0..1: up from black in the intro, down to black
// once the end panel is dismissed.
float BattleScene::_darkness() const {
    if (_phase == BATTLE_PHASE_INTRO) return _chained ? 0.0f : 1.0f - _t / FADE_T;
    if (_outro_t > 0.0f)              return _outro_t / FADE_T;
    return 0.0f;
}

// Being hit: the whole fight freezes for HITSTOP, the screen flashes white
// then red, and shakes for SHAKE_T -- a hit costs whole bars now, so it has to
// land like one.
static const float HITSTOP = 0.12f;
static const float SHAKE_T = 0.30f;
static const float FLASH_T = 0.40f;

void hurt_shake_begin(SDL_Renderer* ren, float t, SDL_Rect* saved) {
    SDL_RenderGetViewport(ren, saved);
    if (t < SHAKE_T) {
        int amp = 2 * (int)(3.0f * (1.0f - t / SHAKE_T) + 0.5f);   // 6, 4, 2 px
        SDL_Rect shaken = *saved;
        shaken.x += ((int)(t * 30.0f) % 2) ? amp : -amp;
        SDL_RenderSetViewport(ren, &shaken);
    }
}

void hurt_shake_end(SDL_Renderer* ren, const SDL_Rect* saved) {
    SDL_RenderSetViewport(ren, saved);
}

// White over the first HITSTOP, then red fading out in hard steps, NES
// palette-flash style.
void hurt_flash(SDL_Renderer* ren, float t, int w, int h) {
    if (t >= FLASH_T) return;
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
    SDL_Rect all = { 0, 0, w, h };
    if (t < HITSTOP) fc_draw_color(ren, 252, 252, 252, 150);
    else {
        float k = 1.0f - (t - HITSTOP) / (FLASH_T - HITSTOP);
        fc_draw_color(ren, 183, 0, 0, (Uint8)(110 * ((int)(k * 3.0f + 0.999f) / 3.0f)));
    }
    SDL_RenderFillRect(ren, &all);
    SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
}

void BattleScene::update(const Input* in, float dt) {
    if (_hit_t < HITSTOP) { _hit_t += dt; return; }
    _hit_t += dt;
    _t += dt;
    bool confirm = input_pressed(in, SDL_SCANCODE_RETURN) || input_pressed(in, SDL_SCANCODE_Z);

    switch (_phase) {
        case BATTLE_PHASE_INTRO:
            if (_t >= (_chained ? CHAIN_T : FADE_T)) {
                _phase = BATTLE_PHASE_FIGHTING;
                _t = 0.0f;
                // A beat to move before the first volley: control returns
                // before danger does.
                _enemy->fire_timer = 0.5f;
                _fire_iv = _enemy->fire_interval();
            }
            return;
        case BATTLE_PHASE_VICTORY:
            _update_pickups(dt);
            // More of the pack after this one: a beat for its drops to come
            // in, then straight on (the last fight shows the rewards).
            if (_more_after) { if (_t > VICTORY_T) _done = true; return; }
            // VICTORY, then the rewards in the speech box: Z shows a part
            // whole, goes on at a stop, and at the end closes it.
            if (_t > VICTORY_T && !_confirmed) {
                _dlg_t += dt;
                if (confirm) {
                    if (_dlg_state == SPEECH_TYPING)    _dlg_t = 1e9f;
                    else if (_dlg_state == SPEECH_WAIT) { _dlg_part++; _dlg_t = 0.0f; _dlg_state = SPEECH_TYPING; }
                    else                                _confirmed = true;
                }
            }
            if (_confirmed && (_more_after || (_outro_t += dt) >= FADE_T)) _done = true;
            return;
        case BATTLE_PHASE_TRIAL_END:
            // The card: 1-5 how hard it felt, Enter skips the rating, Esc
            // ends the run after this one. A beat first so a held key can't
            // rate it by accident.
            if (!_confirmed && _t > 0.5f) {
                for (int k = 0; k < 5; k++)
                    if (input_pressed(in, (SDL_Scancode)(SDL_SCANCODE_1 + k)) ||
                        input_pressed(in, (SDL_Scancode)(SDL_SCANCODE_KP_1 + k))) { _ts.rating = k + 1; _confirmed = true; }
                if (confirm) _confirmed = true;
                if (input_pressed(in, SDL_SCANCODE_ESCAPE)) { _ts.quit = true; _confirmed = true; }
            }
            if (_confirmed && (_outro_t += dt) >= FADE_T) _done = true;
            return;
        case BATTLE_PHASE_ESCAPED:
            // GOT AWAY over the arena, then the line in the speech box
            // (what it cost); Z closes it and the fight fades out.
            if (_t > VICTORY_T && !_confirmed) {
                _dlg_t += dt;
                if (confirm) {
                    if (_dlg_state == SPEECH_TYPING)    _dlg_t = 1e9f;
                    else if (_dlg_state == SPEECH_WAIT) { _dlg_part++; _dlg_t = 0.0f; _dlg_state = SPEECH_TYPING; }
                    else                                _confirmed = true;
                }
            }
            if (_confirmed && (_outro_t += dt) >= FADE_T) _done = true;
            return;
        case BATTLE_PHASE_DEFEAT:
            if (confirm && _t > 0.6f) _confirmed = true;
            if (_confirmed && (_outro_t += dt) >= FADE_T) _done = true;
            return;
        default:
            break;
    }

    // Poison follows the same status/timer as exploration -- set by a poison
    // shot (BulletSpawn::poison), kept after the fight. Not in a trial: that
    // HP is the trial's own, not the save's, so a trial's poison drains it
    // alike, 1 HP a second, down to its last bar (a trial can't be lost).
    if (!_trial) {
        _player_ref->stats.hp = (int)_bp.hp;
        player_poison_tick(_player_ref, dt);
        _bp.hp = (float)_player_ref->stats.hp;
    } else if (_trial_poisoned && (_trial_poison_t += dt) >= 1.0f) {
        float ticks = floorf(_trial_poison_t);
        _trial_poison_t -= ticks;
        _bp.hp = fmaxf(_bp.hp - ticks, fminf(_bp.hp, (float)HP_PER_BAR));
    }

    // The intro: 3 bars, locked -- nothing raises them (no heal, no bigger
    // save) and the box stays 3 bars wide; only its hits take them.
    if (_intro) {
        _bp.max_hp = 3.0f * HP_PER_BAR;
        _bp.hp = fminf(_bp.hp, _bp.max_hp);
    }

    // A trial: under the knife the enemy's HP also runs down evenly, so the
    // fight lasts _trial_secs at most, its phase line always reached.
    if (_trial) {
        _ts.secs += dt;
        _enemy->take_damage(_enemy->max_hp / _trial_secs * dt);
        if (_ts.p2_at < 0.0f && _enemy->hp < _enemy->max_hp * _enemy->phase2_at()) _ts.p2_at = _ts.secs;
    }

    // The clock: run out, and the enemy gets away (a Touhou time-out).
    if (_time_limit > 0.0f && _fight_t >= _time_limit) { _escape(true); return; }

    // Swap weapons on the fly: Q back, E on.
    if (input_pressed(in, SDL_SCANCODE_Q)) _cycle(-1);
    if (input_pressed(in, SDL_SCANCODE_E)) _cycle(1);
    _swap_t += dt;

    // X: a bomb, Touhou-style (the user) -- a ring of hitbox marks grows from
    // where it went off until it covers the whole screen (BOMB_T s), erasing
    // every enemy shot inside it as it goes (new ones too); the player can't
    // be hit while it grows, and it takes BOMB_DMG of the enemy's max HP
    // when it reaches it (times armor(): nothing off an enemy that can't be
    // hurt). One ITEM_BOMB from the save (a debug or trial fight spends its
    // own); with none, X does nothing but a refusal.
    _bomb_t += dt; _no_bomb_t += dt;
    if (input_pressed(in, SDL_SCANCODE_X)) {
        if (_bombs > 0) {
            _bombs--;
            if (!_fixed_gear) { int& c = item_slot(_player_ref, ITEM_BOMB); if (c > 0) c--; }
            _enemy->on_bomb();
            _bomb_t = 0.0f; _bomb_x = _bp.x; _bomb_y = _bp.y;
            float fx = fmaxf(_bomb_x, ARENA_W - _bomb_x), fy = fmaxf(_bomb_y - ARENA_TOP, ARENA_H - _bomb_y);
            _bomb_reach = hypotf(fx, fy) + 8.0f;
            _bomb_hit = false;
            _bp.iframes = fmaxf(_bp.iframes, BOMB_T);
            audio_play(SFX_BOMB);
        } else {
            _no_bomb_t = 0.0f;
            audio_play(SFX_DENY);
        }
    }
    if (_bomb_t < BOMB_T) {                                      // the ring growing
        float r = _bomb_r();
        for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
            Bullet& bl = _enemy_bullets[i];
            if (bl.active && hypotf(bl.x - _bomb_x, bl.y - _bomb_y) <= r) bl.active = false;
        }
        if (!_bomb_hit && hypotf(_enemy->x - _bomb_x, _enemy->y - _bomb_y) <= r) {
            _bomb_hit = true;
            if (_enemy->is_alive() && !_enemy_hidden() && _enemy->armor() > 0.0f) {
                _enemy->take_damage(_enemy->max_hp * BOMB_DMG * _enemy->armor());
                _enemy_flash = ENEMY_FLASH_T; _flash_gap = ENEMY_FLASH_GAP;
                audio_play(SFX_ENEMY_HIT);
            }
        }
    }

    // Debug: drop the enemy to its next stage -- just under its next phase
    // line (Enemy::phase_lines, which differ per enemy); past the last, to 1 HP.
    if (debug_keys && input_pressed(in, SDL_SCANCODE_R)) {
        float lines[8];
        int nl = _enemy->phase_lines(lines, 8);
        float to = 1.0f;
        for (int i = 0; i < nl; i++) {
            float line = _enemy->max_hp * lines[i] - 1.0f;
            if (_enemy->hp > line) { to = line; break; }
        }
        _enemy->hp = to;
    }

    // Debug: instantly win the current battle.
    if (debug_keys && input_pressed(in, SDL_SCANCODE_T))
        _enemy->take_damage(_enemy->hp);

    _fight_t += dt;
    _update_movement(in, dt);
    _update_player_fire(in, dt);
    _update_enemy(dt);
    _move_bullets(dt);
    _check_collisions();

    // The phase line crossed: heard once, as the pattern turns.
    if (!_enraged_seen && _enemy->is_alive() && _enemy->hp < _enemy->max_hp * _enemy->phase2_at()) {
        _enraged_seen = true;
        audio_play(SFX_ENRAGE);
    }

    if (_bp.iframes > 0.0f) _bp.iframes -= dt;
    if (_glue_t > 0.0f) _glue_t -= dt;
    if (_enemy_flash > 0.0f) _enemy_flash -= dt;
    if (_flash_gap   > 0.0f) _flash_gap   -= dt;
    if (_pierce_wait > 0.0f) _pierce_wait -= dt;

    if (_trial && !_enemy->is_alive()) {
        // Time: the shots go, nothing is paid, the card asks how it felt.
        for (Bullet& bl : _enemy_bullets) bl.active = false;
        _ts.grazes = _grazes;
        _phase = BATTLE_PHASE_TRIAL_END;
        _t = 0.0f;
    } else if (!_enemy->is_alive()) {
        _win();
    } else if (_bp.hp <= 0.0f) {
        _player_ref->stats.hp = 0;
        _phase = BATTLE_PHASE_DEFEAT;
        _t = 0.0f;
        if (audio_music() == 0) audio_play(SFX_DEFEAT);
    }
}

// Cancelled projectiles are cosmetic apart from a capped Wood/Stone bonus.
// Special rewards are computed once in loot.cpp.
static const Item COMMON_DROPS[] = { ITEM_WOOD, ITEM_STONE };

// Anything not from the common pool is rare: the part an enemy is hunted for.
static bool is_common_drop(int it) {
    for (Item c : COMMON_DROPS) if (c == it) return true;
    return false;
}

void BattleScene::_win() {
    if (_phase == BATTLE_PHASE_VICTORY) return;
    _player_ref->stats.hp = (int)_bp.hp;
    _phase = BATTLE_PHASE_VICTORY;
    _t = 0.0f;
    for (int& n : _won) n = 0;
    // The pack's last: the victory theme (victory_music, main.cpp). Its short
    // jingle instead when the music is turned off.
    if (!_more_after && audio_music() == 0) audio_play(SFX_VICTORY);

    // Cancellation is visual. A separate ledger limits actual materials.
    unsigned rng = SDL_GetTicks() * 2654435761u + (unsigned)_enemy_id;
    auto random = [&]() { rng = rng * 1664525u + 1013904223u; return rng; };
    LootRolls rolls = {};
    for (int m = 0; m < MAT_COUNT; m++) rolls.ore[m] = (int)((random() >> 8) % 10000);
    rolls.common_start = (int)(random() & 1);
    int n = 0, cancelled = 0;
    // Reserve room for all actual rewards, including an entire ore bundle.
    auto sparkle = [&](float x, float y, float vx, float vy) {
        cancelled++;
        if (n < MAX_ENEMY_BULLETS - 16) _pickups[n++] = {x,y,vx,vy,true,-1};
    };
    for (Bullet& bl : _enemy_bullets) {
        if (!bl.active) continue;
        bl.active = false;
        sparkle(bl.x, bl.y, -bl.vx * 0.4f, -bl.vy * 0.4f);
    }
    Enemy::TeleLine lines[64];
    int nt = _enemy->telegraphs(lines, 64);
    for (int k = 0; k < nt; k++) {
        const Enemy::TeleLine& L = lines[k];
        if (L.stage == 3 || L.orb > 0.0f) continue;
        float dx = L.x1 - L.x0, dy = L.y1 - L.y0, len = sqrtf(dx*dx + dy*dy);
        if (len < 1.0f) continue;
        float ux = dx/len, uy = dy/len;
        for (float d = 12.0f; d < len; d += 24.0f) {
            float x = L.x0 + ux*d, y = L.y0 + uy*d;
            if (x < 0 || x > ARENA_W || y < ARENA_TOP || y > ARENA_H) continue;
            sparkle(x,y,-uy*40.0f,ux*40.0f);
        }
    }
    int rolled[ITEM_COUNT];
    battle_loot(_enemy_id, cancelled, rolls, rolled);
    credit_loot(_player_ref, rolled, _won, _won_new);
    for (int it = 0; it < ITEM_COUNT; it++)
        for (int j = 0; j < _won[it] && n < MAX_ENEMY_BULLETS; j++)
            _pickups[n++] = { _enemy->x, _enemy->y, (float)((j%3)-1)*60.0f, -120.0f, true, it };
    // The score: hits + grazes + the defeat bonus (enemy_defeat_exp: a
    // common's grows with its rank, a boss pays far more). A level-up heals:
    // the battle's own HP follows.
    _exp_gain = _hits + _grazes + enemy_defeat_exp(_enemy_id);
    _levels   = player_gain_exp(_player_ref, _exp_gain);
    if (_levels > 0) {
        _bp.max_hp = (float)_player_ref->stats.max_hp;
        _bp.hp     = (float)_player_ref->stats.hp;
    }
    // Onto the pack's spoils; the last fight of the queue shows them all.
    _spoils.exp    += _exp_gain;
    _spoils.levels += _levels;
    for (int it = 0; it < ITEM_COUNT; it++) _spoils.won[it] += _won[it];
    if (_more_after) return;
    if (_spoils.levels > 0) audio_play_after(SFX_LEVEL_UP, VICTORY_T + 0.2f, 1.0f, 1.26f);   // up from C to E, the victory theme's key

    // What the speech box will say: the EXP, then everything it paid -- the
    // rare things first, then the common stuff -- each its own line with its
    // icon, then a level-up.
    SDL_snprintf(_reward_text, sizeof(_reward_text), "Got %d exp.", _spoils.exp);
    _reward_n = 0;
    for (int pass = 0; pass < 2; pass++)
        for (int it = 0; it < ITEM_COUNT; it++) {
            if (!_spoils.won[it] || is_common_drop(it) != (pass == 1)) continue;
            char ln[48];
            SDL_snprintf(ln, sizeof(ln), "\n%s x%d", item_name((Item)it), _spoils.won[it]);
            SDL_strlcat(_reward_text, ln, sizeof(_reward_text));
            _reward_icons[_reward_n++] = it;
        }
    if (_spoils.levels > 0) {
        char ln[32];
        SDL_snprintf(ln, sizeof(ln), "\nLevel up! LV %d", _player_ref->level);
        SDL_strlcat(_reward_text, ln, sizeof(_reward_text));
    }
    _dlg_part = 0;
    _dlg_t    = 0.0f;
    _dlg_state = SPEECH_TYPING;
}

// No winner: the charm used, or the clock out. Its shots go, nothing is
// won, a share of the gold is dropped, and the speech box says so. The
// enemy stays in the world at full health (main re-activates it).
void BattleScene::_escape(bool timed_out) {
    if (_phase != BATTLE_PHASE_FIGHTING) return;
    for (Bullet& bl : _enemy_bullets) bl.active = false;
    _player_ref->stats.hp = (int)_bp.hp;
    _timed_out = timed_out;
    int& gold = item_slot(_player_ref, ITEM_GOLD);
    int dropped = gold / ESCAPE_GOLD_DIV;
    gold -= dropped;
    if (timed_out) SDL_snprintf(_reward_text, sizeof(_reward_text), "%s got away.", _intro ? "It" : _enemy->name());
    else           SDL_snprintf(_reward_text, sizeof(_reward_text), "You got away.");
    if (dropped > 0) {
        char ln[48];
        SDL_snprintf(ln, sizeof(ln), "\nDropped %d gold.", dropped);
        SDL_strlcat(_reward_text, ln, sizeof(_reward_text));
    }
    _reward_n  = 0;
    _dlg_part  = 0;
    _dlg_t     = 0.0f;
    _dlg_state = SPEECH_TYPING;
    _confirmed = false;
    _phase = BATTLE_PHASE_ESCAPED;
    _t = 0.0f;
}

bool BattleScene::request_escape() {
    if (!can_escape()) return false;
    _escape(false);
    return true;
}

void BattleScene::_update_pickups(float dt) {
    const float PULL = 2200.0f, DRAG = 4.0f;
    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        Pickup& p = _pickups[i];
        if (!p.active) continue;
        float dx = _bp.x - p.x, dy = _bp.y - p.y;
        float d = sqrtf(dx*dx + dy*dy);
        if (d < 10.0f) {   // gathered: each one a step higher than the last
            p.active = false;
            audio_play(SFX_PICKUP, 1.0f, 1.0f + 0.03f * (float)(_picked++ % 20));
            continue;
        }
        // Drag bleeds off the pop and any sideways drift, so nothing orbits.
        float keep = 1.0f - DRAG * dt;
        if (keep < 0.0f) keep = 0.0f;
        p.vx = p.vx * keep + dx / d * PULL * dt;
        p.vy = p.vy * keep + dy / d * PULL * dt;
        p.x += p.vx * dt;
        p.y += p.vy * dt;
    }
}

void BattleScene::_update_movement(const Input* in, float dt) {
    // The map's keys: crouch (ctrl) is focus -- slow and precise -- and
    // shift sprints.
    bool focus  = _bp.focus = player_crouching(in);
    bool sprint = player_sprinting(in);
    // Focus dims the sprite a tier at a time (lit, dark 1, dark 2) and brightens
    // it back the same way on release: one tier per DIM_STEP seconds.
    const float DIM_STEP = 0.08f;
    _bp.dim = fminf(fmaxf(_bp.dim + (focus ? dt : -dt) / DIM_STEP, 0.0f), 2.0f);
    // Glued (a glue shot, BulletSpawn::glue): a crawl at GLUE_SLOW, no sprint.
    const float GLUE_SLOW  = 0.15f;
    if (_glue_t > 0.0f) sprint = false;
    const float PSPEED     = (focus ? 70.0f : sprint ? 250.0f : 160.0f) * (_glue_t > 0.0f ? GLUE_SLOW : 1.0f);
    const float ANIM_SPEED = focus ? 0.30f : sprint ? 0.10f : 0.20f;

    float mx, my;
    player_read_input(_player_ref, in, &mx, &my);
    if (_gust_t >= 0.0f) {
        // Blown (Enemy::take_gust): no say in it, driven straight on until
        // the wall (or anything solid) stops them -- or GUST_MAX s, a backstop.
        const float GUST_SPEED = 560.0f, GUST_MAX = 2.0f;
        _gust_t += dt;
        float wx = _bp.x + _gust_dx * GUST_SPEED * dt, wy = _bp.y + _gust_dy * GUST_SPEED * dt;
        float bx = _bp.x, by = _bp.y;
        _walk(wx, wy);
        bool stopped = fabsf(_bp.x - wx) > 0.01f || fabsf(_bp.y - wy) > 0.01f || (_bp.x == bx && _bp.y == by);
        if (stopped || _gust_t >= GUST_MAX) _gust_t = -1.0f;
        player_animate(_player_ref, dt, ANIM_SPEED);
        return;
    }
    _walk(_bp.x + mx * PSPEED * dt, _bp.y + my * PSPEED * dt);

    player_animate(_player_ref, dt, ANIM_SPEED);
}

bool BattleScene::_enemy_hidden() const {
    return _enemy->opacity(_bp.x, _bp.y) < 0.25f
        || _enemy->x < 0.0f || _enemy->x > ARENA_W || _enemy->y < ARENA_TOP || _enemy->y > ARENA_H;
}

// The movement rule. Shots aim at where the enemy is and fly at BULLET_SPEED,
// so what makes them miss is the enemy moving *across* the player's line
// while they fly. Standing where its travel runs toward or away from you,
// you hit; broadside, you hit less, and less the further off you stand.
// The rule keeps that but takes the edge off a long sweep: the shown enemy
// follows where its own code puts it, the part along the player-to-enemy
// line free, the part across it paid from a budget -- burst px, refilled at
// lat_cap px/s. A dash or hop (up to burst) goes at full speed and then it
// stands still to be shot; a sweep that keeps going is held to lat_cap.
// Optionally (window_len > 0), every window_every s it all slows to
// window_scale for window_len s: a beat to line up in.
// Only position: its fire timing is its own. A mover that steps from its own
// x, y simply moves slower; one placed from a phase (x = cx + cos t * r) lags
// its target and catches up, never jumping. Jumps (teleports), a hidden
// enemy and free_movement() pass straight through.
MoveRule g_move_rule;

void BattleScene::_apply_move_rule(float dt) {
    const MoveRule& R = g_move_rule;
    float ix = _enemy->x, iy = _enemy->y;   // where its own code put it
    float step = hypotf(ix - _mv_ix, iy - _mv_iy);
    bool jump = !_mv_init || step > R.teleport;
    if (!_mv_init) _mv_budget = R.burst;
    _mv_ix = ix; _mv_iy = iy;
    _mv_init = true;
    if (!R.on || _enemy->free_movement() || jump || _enemy_hidden() || dt <= 0.0f) {
        _mv_x = ix; _mv_y = iy;
        return;
    }
    _mv_t += dt;
    float scale = R.window_len > 0.0f && fmodf(_mv_t, R.window_every) > R.window_every - R.window_len
                ? R.window_scale : 1.0f;
    _mv_budget = fminf(R.burst, _mv_budget + R.lat_cap * dt);
    // What it wants to cover (this frame's step plus any lag), split along
    // and across the line from the player.
    float dx = ix - _mv_x, dy = iy - _mv_y;
    float rx = _mv_x - _bp.x, ry = _mv_y - _bp.y, r = hypotf(rx, ry);
    float ux = r > 1.0f ? rx / r : 0.0f, uy = r > 1.0f ? ry / r : 1.0f;
    float along  = dx * ux + dy * uy;
    float across = -dx * uy + dy * ux;
    // Never faster than its own pace (or the cap, to close a lag once it stops).
    float own = fmaxf(step / dt, R.lat_cap) * scale * dt;
    float lat = fminf(own, fmaxf(_mv_budget, R.lat_cap * scale * dt));
    // One scale for the whole step, so it still heads straight for where its
    // own code put it -- just slower. (Capping the two parts apart bent the
    // step away from the player and carried an enemy past its own bounds:
    // Qiqirn off its border, under the HUD.)
    float k = 1.0f;
    if (fabsf(along)  > own) k = fminf(k, own / fabsf(along));
    if (fabsf(across) > lat) k = fminf(k, lat / fabsf(across));
    along *= k; across *= k;
    _mv_budget = fmaxf(0.0f, _mv_budget - fabsf(across));
    _mv_x += along * ux - across * uy;
    _mv_y += along * uy + across * ux;
    _enemy->x = _mv_x; _enemy->y = _mv_y;
}

void BattleScene::_update_player_fire(const Input* in, float dt) {
    _bp.fire_timer -= dt;
    // An enemy that can't be seen doesn't hold the player's facing: let it
    // follow their movement at once (a facing locked toward where it was
    // last seen sent blind shots the wrong way -- the tester).
    // It can't be seen -- a ghost drawn at zero opacity (the same quarter
    // steps the draw uses), or gone off the arena (the user) -- so nothing
    // tracks it.
    bool hidden = _enemy_hidden();
    if (hidden) _player_ref->facing_locked = 0;
    bool pressed = input_down(in, SDL_SCANCODE_SPACE) ||
                   input_down(in, SDL_SCANCODE_Z);
    if (!_fixed_gear && !_player_ref->owned[_player_ref->equipped]) pressed = false;   // no weapon made yet

    if (pressed && _bp.fire_timer <= 0.0f) {
        // Shots aim themselves at the enemy -- unless it can't be seen:
        // then they go the way the player is facing (the user).
        float base;
        if (hidden) base = facing_angle(_player_ref->facing);   // movement steers it (unlocked below)
        else {
            _player_ref->facing = facing_toward(_enemy->x - _bp.x, _enemy->y - _bp.y);
            _player_ref->facing_locked = 1;
            base = atan2f(_enemy->y - _bp.y, _enemy->x - _bp.x);
        }

        const ProjectileProfile& wp = _bp.weapon;
        float step  = (wp.count > 1) ? (wp.spread * PI / 180.0f) / (wp.count - 1) : 0.0f;
        float start = base - step * (wp.count - 1) * 0.5f;
        for (int i = 0; i < wp.count; i++)
            _spawn_player_bullet(start + i * step);
        _bp.fire_timer = 1.0f / wp.fire_rate;
        audio_play(SFX_SHOT);
    }
}

// Is (x, y), or a point r round it, on an opaque pixel of the enemy's frame as
// last drawn (its idle, flap or alt sheet, mirrored or not)? The sprite-shaped
// hitbox of Enemy::sprite_hitbox.
bool BattleScene::_on_sprite(float x, float y, float r) const {
    int k = _drawn_sheet;
    if (k < 0 || _drawn_dst.w <= 0 || _drawn_dst.h <= 0) return false;
    if (!_mask_tried[k]) {
        _mask_tried[k] = true;
        const EnemySheet& es = ENEMY_SHEETS[_enemy_id];
        const char* path = k == 1 ? es.flap : k == 2 ? es.alt : es.path;
        if (SDL_Surface* s = path ? load_rgba(path) : nullptr) {
            _mask_w[k] = s->w; _mask_h[k] = s->h;
            _mask[k] = (Uint8*)SDL_malloc((size_t)s->w * s->h);
            for (int yy = 0; yy < s->h; yy++)
                for (int xx = 0; xx < s->w; xx++)
                    _mask[k][yy * s->w + xx] = ((Uint8*)s->pixels)[yy * s->pitch + xx * 4 + 3] != 0;
            SDL_FreeSurface(s);
        }
    }
    if (!_mask[k]) return false;
    static const float OX[5] = { 0, -1, 1, 0, 0 }, OY[5] = { 0, 0, 0, -1, 1 };
    const SDL_Rect& d = _drawn_dst;
    const SDL_Rect& sr = _drawn_src;
    for (int i = 0; i < 5; i++) {
        int lx = (int)floorf((x + OX[i] * r - d.x) * sr.w / d.w), ly = (int)floorf((y + OY[i] * r - d.y) * sr.h / d.h);
        if (lx < 0 || lx >= sr.w || ly < 0 || ly >= sr.h) continue;
        if (_drawn_mirror) lx = sr.w - 1 - lx;
        int mx = sr.x + lx, my = sr.y + ly;
        if (mx < _mask_w[k] && my < _mask_h[k] && _mask[k][my * _mask_w[k] + mx]) return true;
    }
    return false;
}

// Would the player, standing at (px, py), be on a solid enemy? Its idle
// sheet's outline as drawn (first frame, the way it faces), and its parts at
// rest. Tested at the hitbox and a little round it.
bool BattleScene::_blocked(float px, float py) const {
    if (!_enemy->solid() || _enemy_id < 0 || _enemy_id >= ENEMY_SHEET_COUNT) return false;
    const EnemySheet& es = ENEMY_SHEETS[_enemy_id];
    if (!_solid_tried) {
        _solid_tried = true;
        if (SDL_Surface* s = es.path ? load_rgba(es.path) : nullptr) {
            _solid_w = s->w; _solid_h = s->h;
            _solid = (Uint8*)SDL_malloc((size_t)s->w * s->h);
            for (int y = 0; y < s->h; y++)
                for (int x = 0; x < s->w; x++)
                    _solid[y * s->w + x] = ((Uint8*)s->pixels)[y * s->pitch + x * 4 + 3] != 0;
            SDL_FreeSurface(s);
        }
    }
    const float R = 6.0f;
    static const float OX[5] = { 0, -R, R, 0, 0 }, OY[5] = { 0, 0, 0, -R, R };
    if (_solid) {
        int fw = es.rows ? _solid_w / es.frames : _solid_w / (8 * es.frames), fh = es.rows ? _solid_h / 8 : _solid_h;
        int mf = _enemy->move_facing();
        int dir = sheet_dir(mf >= 0 ? mf : (_enemy->four_views() ? facing_toward4 : facing_toward)(px - _enemy->x, py - _enemy->y));
        int fx0 = es.rows ? 0 : dir * es.frames * fw, fy0 = es.rows ? dir * fh : 0;   // that view's first frame
        for (int i = 0; i < 5; i++) {
            // Screen -> the frame's art px: it is drawn 2x, centred on the enemy.
            int lx = (int)floorf((px + OX[i] - (_enemy->x - fw)) * 0.5f), ly = (int)floorf((py + OY[i] - (_enemy->y - fh)) * 0.5f);
            if (lx >= 0 && lx < fw && ly >= 0 && ly < fh && _solid[(fy0 + ly) * _solid_w + fx0 + lx]) return true;
        }
    }
    Enemy::Part pt[32];
    int np = _enemy->parts(pt, 32);
    for (int k = 0; k < np; k++) {
        const Enemy::Part& p = pt[k];
        if (p.hurt_r > 0.0f || p.len > 0.0f || p.scale != 1.0f) continue;   // a part at rest (not a neck, not mid-attack): about its cell's oval
        float dx = (px - p.x) / (p.w * 0.8f), dy = (py - p.y) / (p.h * 0.8f);
        if (dx * dx + dy * dy < 1.0f) return true;
    }
    return false;
}

// Move the player to (nx, ny): kept in the arena, and off a solid enemy --
// sliding along it where one way is open. (Already on it -- it moved onto
// them -- they may walk out.)
void BattleScene::_walk(float nx, float ny) {
    const float MARGIN = 16.0f;
    nx = fminf(fmaxf(nx, MARGIN), ARENA_W - MARGIN);
    ny = fminf(fmaxf(ny, ARENA_TOP + MARGIN), ARENA_H - MARGIN);
    if (_blocked(nx, ny) && !_blocked(_bp.x, _bp.y)) {
        if      (!_blocked(nx, _bp.y)) ny = _bp.y;
        else if (!_blocked(_bp.x, ny)) nx = _bp.x;
        else return;
    }
    _bp.x = nx; _bp.y = ny;
}

void BattleScene::_update_enemy(float dt) {
    if (_player_ref) _enemy->see_facing(_player_ref->facing);   // where they look (a gaze not to be met)
    {   // where its bars are in flight (not fading), for whatever it does with them
        Enemy::Seen seen[32];
        int ns = 0;
        for (const Bullet& bl : _enemy_bullets)
            if (bl.active && bl.half_len > 0.0f && bullet_fading(bl) <= 0.0f && ns < 32) seen[ns++] = { bl.x, bl.y };
        _enemy->see_bars(seen, ns);
    }
    _enemy->update(dt, _bp.x, _bp.y);
    _apply_move_rule(dt);
    {   // A gust blowing: the player driven off along it (_update_movement)
        float gx, gy;
        if (_enemy->take_gust(&gx, &gy)) {
            float gl = hypotf(gx, gy);
            if (gl > 0.0f) { _gust_dx = gx / gl; _gust_dy = gy / gl; _gust_t = 0.0f; }
        }
    }
    // A pull: the player drawn toward it (they walk against it), kept in the arena.
    if (float pull = _enemy->pull()) {
        float dx = _enemy->x - _bp.x, dy = _enemy->y - _bp.y, d = sqrtf(dx * dx + dy * dy);
        if (d > 1.0f) {
            float st = fminf(pull * dt, d);
            _bp.x = fminf(fmaxf(_bp.x + dx / d * st, 16.0f), ARENA_W - 16.0f);
            _bp.y = fminf(fmaxf(_bp.y + dy / d * st, ARENA_TOP + 16.0f), ARENA_H - 16.0f);
        }
    }
    // A shove: the player thrown that way, kept in the arena.
    float svx, svy;
    _enemy->shove(&svx, &svy);
    if (svx != 0.0f || svy != 0.0f) {
        _bp.x = fminf(fmaxf(_bp.x + svx * dt, 16.0f), ARENA_W - 16.0f);
        _bp.y = fminf(fmaxf(_bp.y + svy * dt, ARENA_TOP + 16.0f), ARENA_H - 16.0f);
    }
    _anim_ms += dt * 1000.0f * _enemy->anim_speed();
    BulletSpawn spawns[256];   // the most one volley may fire (Dingbat's ring wall is 160)
    // When its rate speeds up mid-fight -- a phase change, say -- the wait shrinks to
    // the new rate at once instead of running out the old, slower one. Only
    // on a speed-up, so the opening grace stays whole.
    float iv = _enemy->fire_interval();
    if (iv < _fire_iv) _enemy->fire_timer = fminf(_enemy->fire_timer, iv);
    _fire_iv = iv;
    _enemy->fire_timer -= dt;
    if (_enemy->fire_timer <= 0.0f) {
        int count = _enemy->fire(_bp.x, _bp.y, spawns, 256);
        for (int i = 0; i < count; i++)
            _spawn_enemy_bullet(spawns[i]);
        _enemy->fire_timer = _enemy->fire_interval();
    }
    // The breath frame: the moment the idle animation turns to it.
    if (_enemy_id >= 0 && _enemy_id < ENEMY_SHEET_COUNT) {
        int f = idle_frame_now(ENEMY_SHEETS[_enemy_id], _enemy_id, (Uint32)_anim_ms), bf = _enemy->breath_frame();
        if (f == bf && _idle_frame != bf) {
            int count = _enemy->breathe(_bp.x, _bp.y, spawns, 256);
            for (int i = 0; i < count; i++)
                _spawn_enemy_bullet(spawns[i]);
        }
        if (f != _idle_frame) {
            int count = _enemy->on_idle_frame(f, _bp.x, _bp.y, spawns, 256);
            for (int i = 0; i < count; i++)
                _spawn_enemy_bullet(spawns[i]);
        }
        _idle_frame = f;
    }
}

void BattleScene::_move_bullets(float dt) {
    for (int i = 0; i < MAX_PLAYER_BULLETS; i++) {
        Bullet& bl = _player_bullets[i];
        if (!bl.active) continue;
        bl.age += dt;
        bl.x += bl.vx * dt;
        bl.y += bl.vy * dt;
        // Gone when its centre reaches the edge: by then it has dithered
        // away (see _shot_edge_gap), so nothing is cut off.
        if (_shot_edge_gap(bl) <= 0.0f) bl.active = false;
    }

    // Collect orb spawn positions so we don't modify the array while iterating.
    struct OrbSpawn { float x, y; };
    OrbSpawn orb_pending[32];
    int n_orb = 0;
    struct Shed { float x, y, heading, spread, speed, damage; int n; float spin; bool poison; int color; };
    Shed shed_pending[32];
    int n_shed = 0;

    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        Bullet& bl = _enemy_bullets[i];
        if (!bl.active) continue;
        bl.age += dt;   // from its spawn, waiting or not
        if (bl.life > 0.0f && bl.age >= bl.life) { bl.active = false; continue; }

        // A boomerang slows along its heading, stops, and flies back; once
        // it is returning and reaches the enemy, the enemy swallows it.
        if (bl.accel != 0.0f && bl.min_speed > 0.0f && bl.ow != 0.0f) {
            bl.ovr = fmaxf(bl.ovr + bl.accel * dt, bl.min_speed);   // orbiting: it's the speed outward that eases
        } else if (bl.accel != 0.0f && bl.min_speed > 0.0f) {
            // Easing off: slows along the way it is going now (a ricochet
            // turns it), never below min_speed.
            float cur = sqrtf(bl.vx * bl.vx + bl.vy * bl.vy);
            float sp  = fmaxf(cur + bl.accel * dt, bl.min_speed);
            if (cur > 0.0f) { bl.vx = bl.vx / cur * sp; bl.vy = bl.vy / cur * sp; }
        } else if (bl.accel != 0.0f) {
            bl.vx += bl.ux * bl.accel * dt;
            bl.vy += bl.uy * bl.accel * dt;
            if (bl.max_speed > 0.0f) {                  // coming back no faster than this
                float sp = sqrtf(bl.vx * bl.vx + bl.vy * bl.vy);
                if (sp > bl.max_speed) { bl.vx *= bl.max_speed / sp; bl.vy *= bl.max_speed / sp; }
            }
            float ddx = bl.x - _enemy->x, ddy = bl.y - _enemy->y;
            if (bl.vx * bl.ux + bl.vy * bl.uy < 0.0f && ddx * ddx + ddy * ddy < 24.0f * 24.0f) {
                bl.active = false;
                continue;
            }
        }

        // A puppet: where the enemy puts it, this frame -- or gone.
        if (bl.puppet >= 0) {
            float nx, ny;
            if (!_enemy->puppet_at(bl.puppet, &nx, &ny)) { bl.active = false; continue; }
            if (dt > 0.0f) { bl.vx = (nx - bl.x) / dt; bl.vy = (ny - bl.y) / dt; }
            bl.x = nx; bl.y = ny;
            continue;
        }

        // A mine waits where it was dropped, then launches at the player --
        // an orbiting one keeps orbiting (a ring forming round the enemy)
        // until it launches, then flies straight.
        if (bl.delay > 0.0f) {
            bl.delay -= dt;
            if (bl.delay > 0.0f) { if (bl.ow == 0.0f) continue; }
            else {
                float la = atan2f(_bp.y - bl.y, _bp.x - bl.x) + bl.launch_off;
                bl.vx = cosf(la) * bl.launch_speed;
                bl.vy = sinf(la) * bl.launch_speed;
                bl.ow = 0.0f;
                bl.accel = 0.0f; bl.min_speed = 0.0f;   // its orbit's easing is done: left set it braked the launch to a dead stop
            }
        }

        if (bl.homing && bl.homing_timer > 0.0f) {
            bl.homing_timer -= dt;
            if (bl.homing_timer <= 0.0f) bl.homing = false;
        }

        if (bl.homing && bl.ow != 0.0f) {
            // A formation homing: its drifting centre turns toward the player
            // (every shot of it alike, so the shape holds).
            const float TURN = 2.2f;
            float dx = _bp.x - bl.ocx, dy = _bp.y - bl.ocy, dist = sqrtf(dx * dx + dy * dy);
            float spd = sqrtf(bl.ocvx * bl.ocvx + bl.ocvy * bl.ocvy);
            if (dist < 70.0f) bl.homing = false;           // this close it commits and flies on past: a sidestep beats it (the tester)
            else if (spd > 0.0f) {
                float nx = bl.ocvx / spd + dx / dist * TURN * dt, ny = bl.ocvy / spd + dy / dist * TURN * dt;
                float len = sqrtf(nx * nx + ny * ny);
                bl.ocvx = nx / len * spd; bl.ocvy = ny / len * spd;
            }
        } else if (bl.homing) {
            // Turn rate: fast for bullets, slow for orbs so the ring still matters
            const float TURN = bl.spawner ? 0.9f : 2.2f;
            float dx = _bp.x - bl.x, dy = _bp.y - bl.y;
            float dist = sqrtf(dx*dx + dy*dy);
            if (dist > 1.0f) {
                float spd = sqrtf(bl.vx*bl.vx + bl.vy*bl.vy);
                if (spd > 0.0f) {
                    float nx = bl.vx/spd + dx/dist * TURN * dt;
                    float ny = bl.vy/spd + dy/dist * TURN * dt;
                    float len = sqrtf(nx*nx + ny*ny);
                    bl.vx = nx/len * spd;
                    bl.vy = ny/len * spd;
                }
            }
        }

        if (bl.ow != 0.0f) {
            // Orbiting: straight out from its centre while turning round it.
            bl.orad += bl.ovr * dt;
            bl.oang += bl.ow * dt;
            if (bl.pa > 0.0f) {
                // The centre on its path: an ellipse, tilted, about (pcx, pcy).
                // Its heading, the way it's going.
                auto at = [&](float phi, float* px, float* py) {
                    float ex = bl.pa * cosf(phi), ey = bl.pb * sinf(phi), ct = cosf(bl.ptilt), st = sinf(bl.ptilt);
                    *px = bl.pcx + ex * ct - ey * st; *py = bl.pcy + ex * st + ey * ct;
                };
                float x0, y0, x1, y1;
                at(bl.pphi, &x0, &y0);
                if (bl.peven) {                            // px/s along it: step the angle by how far it reaches
                    at(bl.pphi + 0.01f, &x1, &y1);
                    float ds = hypotf(x1 - x0, y1 - y0) / 0.01f;
                    bl.pphi += ds > 0.0f ? bl.pw * dt / ds : 0.0f;
                } else bl.pphi += bl.pw * dt;
                at(bl.pphi, &x1, &y1);
                if (bl.pfor > 0.0f && (bl.pfor -= dt) <= 0.0f) {
                    // Its orbit done: on straight the way it was going.
                    if (dt > 0.0f) { bl.ocvx = (x1 - x0) / dt; bl.ocvy = (y1 - y0) / dt; }
                    if (bl.paim) {                         // ...or turned for the player, at the same pace
                        float tx = _bp.x, ty = _bp.y;
                        if (bl.paim_slot >= 0) _enemy->aim_slot(bl.paim_slot, _bp.x, _bp.y, &tx, &ty);
                        float sp = hypotf(bl.ocvx, bl.ocvy), dx = tx - x1, dy = ty - y1, d = hypotf(dx, dy);
                        if (d > 0.0f) { bl.ocvx = dx / d * sp; bl.ocvy = dy / d * sp; }
                    }
                    if (bl.pface && (bl.ocvx != 0.0f || bl.ocvy != 0.0f)) bl.oang = bl.obase + atan2f(bl.ocvy, bl.ocvx);   // still facing its way
                    bl.pa = 0.0f;
                } else {
                    bl.ocx = x1; bl.ocy = y1;
                    if (bl.pface && (x1 != x0 || y1 != y0))      // turned along the way it's going
                        bl.oang = bl.obase + atan2f(y1 - y0, x1 - x0);   // (in place of the turn above)
                }
            }
            bl.ocx += bl.ocvx * dt; bl.ocy += bl.ocvy * dt;
            float nx = bl.ocx + cosf(bl.oang) * bl.orad, ny = bl.ocy + sinf(bl.oang) * bl.orad * (bl.osq > 0.0f ? bl.osq : 1.0f);
            if (dt > 0.0f) { bl.vx = (nx - bl.x) / dt; bl.vy = (ny - bl.y) / dt; }
            bl.x = nx; bl.y = ny;
        } else {
            if (bl.zig_every > 0.0f && (bl.zig_t -= dt) <= 0.0f) {
                // Swing across its course to the other side.
                bl.zig_t += bl.zig_every;
                float r = -2.0f * bl.zig * bl.zig_s, c = cosf(r), sn = sinf(r), vx = bl.vx, vy = bl.vy;
                bl.vx = vx * c - vy * sn; bl.vy = vx * sn + vy * c;
                bl.zig_s = -bl.zig_s;
            }
            if (bl.wave != 0.0f) {
                // Roll on along its wave: turn by how far the swing moved.
                float r = bl.wave * (sinf(bl.wave_w * (bl.wave_t + dt)) - sinf(bl.wave_w * bl.wave_t)), c = cosf(r), sn = sinf(r), vx = bl.vx, vy = bl.vy;
                bl.vx = vx * c - vy * sn; bl.vy = vx * sn + vy * c;
                bl.wave_t += dt;
            }
            bl.x += bl.vx * dt;
            bl.y += bl.vy * dt;
        }
        if (bl.shed_every > 0.0f && bl.shed_left != 0 && (bl.shed_t -= dt) <= 0.0f) {
            bl.shed_t += bl.shed_every;
            if (bl.shed_left > 0) bl.shed_left--;
            bool still = bl.vx == 0.0f && bl.vy == 0.0f;     // a sitting egg sheds from its middle
            if (n_shed < 32)
                shed_pending[n_shed++] = { bl.x, still ? bl.y : bl.y + bl.radius, atan2f(bl.vy, bl.vx),
                                           bl.shed_spread, bl.shed_speed, bl.damage, bl.shed_n, bl.shed_spin, bl.poison, bl.color };
            if (bl.shed_left == 0 && bl.shed_dies) { bl.active = false; continue; }
        }
        bl.ang += bl.spin * dt;   // a log turns -- or rocks, turning back at its tilt
        if (bl.half_len > 0.0f && _enemy_id >= 0 && _enemy_id < ENEMY_SHEET_COUNT
            && ENEMY_SHEETS[_enemy_id].log_rows > 1) {
            int row = log_row(bl, ENEMY_SHEETS[_enemy_id]);   // the hitbox leans with the drawn row
            bl.ang = row == 1 ? -LOG_TILT : row == 2 ? LOG_TILT : 0.0f;
        }
        if (bl.max_tilt > 0.0f && fabsf(bl.ang) > bl.max_tilt) {
            bl.ang  = copysignf(bl.max_tilt, bl.ang);
            bl.spin = -bl.spin;
        }

        if (bl.spawner) {
            bl.spawn_timer -= dt;
            if (bl.spawn_timer <= 0.0f && n_orb < 32) {
                orb_pending[n_orb++] = { bl.x, bl.y };
                bl.spawn_timer = bl.spawn_interval;
            }
            if (bl.x < -20 || bl.x > ARENA_W + 20 ||
                bl.y < ARENA_TOP - 20 || bl.y > ARENA_H + 20)
                bl.active = false;
        } else if (bl.bouncing) {
            float r = bl.radius;
            if (bl.x - r < 0)       { bl.x = r;           bl.vx =  fabsf(bl.vx); bl.bounces++; }
            if (bl.x + r > ARENA_W) { bl.x = ARENA_W - r; bl.vx = -fabsf(bl.vx); bl.bounces++; }
            if (bl.y - r < ARENA_TOP) { bl.y = ARENA_TOP + r; bl.vy = fabsf(bl.vy); bl.bounces++; }
            if (bl.y + r > ARENA_H) { bl.y = ARENA_H - r; bl.vy = -fabsf(bl.vy); bl.bounces++; }
            if (bl.bounces >= bl.max_bounces) bl.active = false;
        } else {
            // Gone once its centre leaves the arena -- for a log, once all of
            // it has (m: its reach), so one can enter from out of sight
            // above (spawned up to m over the top) and leave the same way.
            // Outside and heading further out, it's gone. A shot coming IN
            // from outside -- a line sliding in from beyond the wall -- is
            // left to arrive.
            float m = bl.half_len > 0.0f ? bl.half_len + bl.radius : 0.0f;
            // A shot PARKED on an orbit -- circling a fixed centre at a fixed
            // radius (a hurricane's band, a shield) -- goes off screen and comes
            // back round: kept.
            bool parked = (bl.ow != 0.0f && bl.ovr < 1.0f && bl.ocvx == 0.0f && bl.ocvy == 0.0f)
                       || bl.pa > 0.0f;                    // ...or riding a path, which comes back round
            if (!parked && ((bl.x < -m && bl.vx <= 0.0f) || (bl.x > ARENA_W + m && bl.vx >= 0.0f) ||
                (bl.y < ARENA_TOP - 2.0f * m && bl.vy <= 0.0f) || (bl.y > ARENA_H + m && bl.vy >= 0.0f)))
                bl.active = false;
        }
    }

    // Emit 8-way ring from each orb that ticked.
    // Minimum distance: at d < 50px the ring gaps (39px) are too small for the
    // player circle (r=12) to fit through, making the hit unavoidable.
    for (int p = 0; p < n_shed; p++) {
        const Shed& s = shed_pending[p];
        float dx = s.x - _bp.x, dy = s.y - _bp.y;
        if (dx*dx + dy*dy < 40.0f*40.0f) continue;   // never point-blank
        for (int k = 0; k < s.n; k++) {
            float a = s.heading + (s.n > 1 ? (k / (float)(s.n - 1) - 0.5f) * s.spread : 0.0f);
            BulletSpawn chip = { cosf(a) * s.speed, sinf(a) * s.speed, 2.5f, s.damage };
            chip.orbit_w = s.spin;
            chip.poison = s.poison;               // a poison shot's chips poison too
            chip.color  = s.color;                // ...and are its colour
            _spawn_bullet_at(s.x, s.y, chip);
        }
    }
    for (int p = 0; p < n_orb; p++) {
        float dx = orb_pending[p].x - _bp.x;
        float dy = orb_pending[p].y - _bp.y;
        if (dx*dx + dy*dy < 50.0f*50.0f) continue;
        for (int i = 0; i < 8; i++) {
            float a = i * (TAU / 8.0f);
            BulletSpawn sub;
            sub.vx = cosf(a) * 130.0f;
            sub.vy = sinf(a) * 130.0f;
            sub.radius = 3.5f;
            sub.damage = 1.0f;
            _spawn_bullet_at(orb_pending[p].x, orb_pending[p].y, sub);
        }
    }
}

// The axe and club tumble; everything else points the way it flies.
double BattleScene::_shot_angle(const Bullet& bl) const {
    if (bl.weapon == WEAPON_AXE || bl.weapon == WEAPON_CLUB)
        return world_ms() * 1.03;   // ~1000 deg/sec, as the overworld throw
    return atan2f(bl.vy, bl.vx) * (180.0 / PI);
}

// How far the shot's centre is from the edge it is flying toward -- the
// nearer of the two it heads for -- so a shot leaving past the HUD fades out
// below it, where it can be seen, and a shot just fired near the bottom edge
// it is flying away from does not fade at all.
float BattleScene::_shot_edge_gap(const Bullet& bl) const {
    float gx = bl.vx > 0.0f ? ARENA_W - bl.x : bl.vx < 0.0f ? bl.x : 1e9f;
    float gy = bl.vy > 0.0f ? ARENA_H - bl.y : bl.vy < 0.0f ? bl.y - ARENA_TOP : 1e9f;
    return fminf(gx, gy);
}

// The scythe's slash leaves at the katana's size -- half its own -- and opens
// to full width over BULLET_TRAVEL_T -- at the enemy, from the opening gap. Everything else is drawn
// at the sprite's size throughout.
float BattleScene::_shot_scale(const Bullet& bl) const {
    if (bl.weapon != WEAPON_SCYTHE) return 1.0f;
    float k = bl.age / BULLET_TRAVEL_T;
    return 0.5f + 0.5f * (k < 1.0f ? k : 1.0f);
}

void BattleScene::_check_collisions() {
    for (int i = 0; i < MAX_PLAYER_BULLETS; i++) {
        Bullet& bl = _player_bullets[i];
        if (!bl.active) continue;
        // A piercing shot inside the enemy strikes again only every
        // PIERCE_REHIT_T, however long it takes to pass through.
        if (bl.pierces && _pierce_wait > 0.0f) continue;
        if (float cr = _enemy->catch_radius()) {      // caught out of the air: no hit
            float cdx = bl.x - _enemy->x, cdy = bl.y - _enemy->y;
            if (cdx * cdx + cdy * cdy < cr * cr) { bl.active = false; _enemy->catch_shot(bl.x, bl.y); continue; }
        }
        // The enemy's centre in the shot's own frame, then its distance to
        // the nearest point of the shot's box -- grown with it -- against the
        // enemy's radius.
        // ponytail: one box for all shots, the weapon in hand's -- a shot
        // still in flight from before a swap borrows the new one's until it
        // leaves; per-shot boxes if that is ever noticed.
        float a = (float)(_shot_angle(bl) * (PI / 180.0));
        float k = _shot_scale(bl);
        float dx = _enemy->x - bl.x, dy = _enemy->y - bl.y;
        float lx =  dx * cosf(a) + dy * sinf(a);
        float ly = -dx * sinf(a) + dy * cosf(a);
        float x0 = _shot_x0 * k, x1 = _shot_x1 * k, y0 = _shot_y0 * k, y1 = _shot_y1 * k;
        float qx = lx < x0 ? x0 : lx > x1 ? x1 : lx;
        float qy = ly < y0 ? y0 : ly > y1 ? y1 : ly;
        bool hit = _enemy->sprite_hitbox() ? _on_sprite(bl.x, bl.y, bl.radius * k)   // anywhere on the drawn sprite
                                           : (lx - qx) * (lx - qx) + (ly - qy) * (ly - qy) < _hit_r * _hit_r;
        if (hit) {
            _enemy->take_damage(bl.damage * _enemy->damage_mult((WeaponType)bl.weapon) * _enemy->armor());
            _hits++;
            _ts.shots_hit++;
            _pierce_wait = PIERCE_REHIT_T;
            if (_flash_gap <= 0.0f) { _enemy_flash = ENEMY_FLASH_T; _flash_gap = ENEMY_FLASH_GAP; audio_play(SFX_ENEMY_HIT); }
            if (!bl.pierces) bl.active = false;
        }
    }
    float px = _bp.x, py = _bp.y;
    // Graze: an enemy shot passing within GRAZE_MARGIN of the hitbox without
    // touching it -- the reward for dodging close. Once per bullet, so a
    // slow one sitting beside the player can't be farmed.
    const float GRAZE_MARGIN = 10.0f;
    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        Bullet& bl = _enemy_bullets[i];
        if (!bl.active || bl.grazed || bullet_fading(bl) > 0.0f) continue;
        if (bullet_touches(bl, px, py, PLAYER_R + GRAZE_MARGIN) &&
            !bullet_touches(bl, px, py, PLAYER_R)) {
            bl.grazed = true;
            _grazes++;
            audio_play(SFX_GRAZE);
        }
    }
    if (_bp.iframes > 0.0f) return;
    // Whole bars, at least one: every hit is a visible chunk. ONE hit a
    // frame: however many shots land together, only the first counts (its
    // bars), and the blink after it covers the rest -- two shots arriving
    // at once used to take a bar each (44's grasp shutting, the user).
    // A trial can't be lost (the last bar stays) and logs every hit.
    bool trial_hit = false;
    auto hurt = [&](float damage, char src) {
        _hit_bars = (int)ceilf(damage / HP_PER_BAR);
        _hit_t    = 0.0f;
        _bp.hp -= _hit_bars * HP_PER_BAR;
        if (_bp.hp < 0.0f) _bp.hp = 0.0f;
        _bp.iframes = 1.5f;
        audio_play(SFX_HURT);
        if (_trial) {
            if (_bp.hp < HP_PER_BAR) _bp.hp = HP_PER_BAR;
            _ts.bars += _hit_bars;
            if (trial_hit) return;
            trial_hit = true;
            bool enraged = _enemy->hp < _enemy->max_hp * _enemy->phase2_at();
            _ts.hits++;
            (enraged ? _ts.hits_p2 : _ts.hits_p1)++;
            _ts.by_src[src == 'b' ? 0 : src == 'l' ? 1 : src == 'p' ? 2 : 3]++;
            if (_ts.n_log < TRIAL_MAX_HITS) _ts.log[_ts.n_log++] = { _ts.secs, px, py, src, enraged };
        }
    };
    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        if (_bp.iframes > 0.0f) break;              // hit already this frame: one hit, not one a shot
        Bullet& bl = _enemy_bullets[i];
        if (!bl.active || bullet_fading(bl) > 0.0f) continue;
        if (bl.puppet >= 0 && !_enemy->puppet_hurts()) continue;   // its shape, harmless just now
        if (bullet_touches(bl, px, py, PLAYER_R)) {
            hurt(bl.damage, 'b');
            if (bl.poison) {                       // ...and it poisons
                if (_trial) _trial_poisoned = true;
                else        _player_ref->poisoned = 1;
            }
            if (bl.glue) _glue_t = 1.5f;           // ...and it sticks: a crawl for 1.5 s, restarted by each hit
            if (bl.puppet < 0) bl.active = false;     // a puppet stays: its shape keeps whole
        }
    }
    // Its lasers: a beam that hurts (hurt_w > 0) costs a bar to touch -- the
    // player's hitbox within hurt_w of the beam's line.
    if (_bp.iframes <= 0.0f) {
        Enemy::TeleLine tl[64];
        int nt = _enemy->telegraphs(tl, 64);
        for (int k = 0; k < nt; k++) {
            const Enemy::TeleLine& L = tl[k];
            if (L.hurt_w <= 0.0f) continue;
            float dx = L.x1 - L.x0, dy = L.y1 - L.y0, l2 = dx * dx + dy * dy;
            float t = l2 > 0.0f ? fminf(fmaxf(((px - L.x0) * dx + (py - L.y0) * dy) / l2, 0.0f), 1.0f) : 0.0f;
            if (circles_overlap(L.x0 + dx * t, L.y0 + dy * t, L.hurt_w, px, py, PLAYER_R)) { hurt(HP_PER_BAR, 'l'); break; }
        }
    }
    // Its pieces: one that hurts (hurt_r > 0) costs a bar to touch.
    if (_bp.iframes <= 0.0f) {
        Enemy::Part pt[32];
        int np = _enemy->parts(pt, 32);
        for (int k = 0; k < np; k++)
            if (pt[k].hurt_r > 0.0f && circles_overlap(pt[k].x, pt[k].y, pt[k].hurt_r, px, py, PLAYER_R)) { hurt(HP_PER_BAR, 'p'); break; }
    }
    // Its spawners: touching one (within hurt_r) costs a bar. Shots never
    // test them -- they can't be targeted.
    if (_bp.iframes <= 0.0f && _enemy->is_alive()) {
        Enemy::Spawner sp[16];
        int ns = _enemy->spawners(sp, 16);
        for (int k = 0; k < ns; k++)
            if (sp[k].hurt_r > 0.0f && circles_overlap(sp[k].x, sp[k].y, sp[k].hurt_r, px, py, PLAYER_R)) { hurt(HP_PER_BAR, 'p'); break; }
    }
    // Its body: every enemy's hurts to touch (the user: "make sure this is
    // the case for ALL"). The test is the sprite as drawn -- the frame on
    // screen, from whichever sheet (idle, flap, alt), in whichever view and
    // mirrored or not: _on_sprite reads exactly what the draw drew -- or,
    // before its sheet has been drawn, the circle shots hit. Not in the
    // fight's first CONTACT_GRACE s (the player may start right by it), nor
    // while it can't be seen (a ghost faded out, gone off the arena). A
    // solid enemy stops the player 6 px off its outline (_blocked), so it
    // is touched SOLID_TOUCH px out:
    // pressing against it is touching it.
    const float CONTACT_GRACE = 1.0f, SOLID_TOUCH = 7.0f;
    float touch = _enemy->contact_damage();
    if (touch > 0.0f && _bp.iframes <= 0.0f && _fight_t >= CONTACT_GRACE && !_enemy_hidden()) {
        bool on = _drawn_sheet >= 0 ? _on_sprite(px, py, _enemy->solid() ? SOLID_TOUCH : PLAYER_R)
                                    : circles_overlap(_enemy->x, _enemy->y, _hit_r, px, py, PLAYER_R);
        if (on) hurt(touch, 'c');
    }
}

void BattleScene::_spawn_player_bullet(float angle) {
    const ProjectileProfile& wp = _bp.weapon;
    for (int i = 0; i < MAX_PLAYER_BULLETS; i++) {
        Bullet& bl = _player_bullets[i];
        if (bl.active) continue;
        bl.x = _bp.x; bl.y = _bp.y;
        bl.vx = cosf(angle) * BULLET_SPEED;
        bl.vy = sinf(angle) * BULLET_SPEED;
        bl.radius = wp.radius;
        bl.damage = wp.damage;
        bl.age = 0.0f;
        bl.weapon   = (int)_weapon_type;
        bl.material = (int)(_fixed_gear ? _trial_weapon.material : _player_ref->arsenal[_weapon_type].material);
        bl.pierces  = wp.pierces;
        bl.active = true;
        _ts.shots++;
        return;
    }
}

void BattleScene::_spawn_bullet_at(float ox, float oy, const BulletSpawn& bs) {
    // A mine placed outside the arena is left out: it would launch inward
    // from out of sight (they used to be culled before launching).
    if (bs.delay > 0.0f && (ox < 0.0f || ox > ARENA_W || oy < ARENA_TOP || oy > ARENA_H)) return;
    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        Bullet& bl = _enemy_bullets[i];
        if (bl.active) continue;
        bl.x = ox; bl.y = oy;
        bl.vx = bs.vx; bl.vy = bs.vy;
        bl.radius = bs.radius;
        bl.damage = bs.damage;
        bl.bouncing       = bs.bouncing;
        bl.bounces        = 0;
        bl.max_bounces    = bs.max_bounces;
        bl.spawner        = bs.spawner;
        bl.spawn_interval = bs.spawn_interval;
        bl.spawn_timer    = bs.spawn_interval;
        bl.homing         = bs.homing;
        bl.homing_timer   = bs.homing_timer;
        bl.delay          = bs.delay;
        bl.launch_speed   = bs.launch_speed;
        bl.launch_off     = bs.launch_off;
        bl.accel          = bs.accel;
        bl.min_speed      = bs.min_speed;
        bl.max_speed      = bs.max_speed;
        bl.age            = 0.0f;
        bl.half_len       = bs.half_len;
        bl.ang            = bs.ang;
        bl.spin           = bs.spin;
        bl.max_tilt       = bs.max_tilt;
        bl.shed_every     = bs.shed_every;
        bl.shed_t         = bs.shed_first;
        bl.shed_n         = bs.shed_n;
        bl.shed_spread    = bs.shed_spread;
        bl.shed_speed     = bs.shed_speed;
        bl.shed_left      = bs.shed_times > 0 ? bs.shed_times : -1;
        bl.shed_dies      = bs.shed_dies;
        bl.shed_spin      = bs.shed_spin;
        bl.ow             = bs.orbit_w;
        bl.zig = bs.zig; bl.zig_every = bs.zig_every; bl.zig_t = bs.zig_every * 0.5f; bl.zig_s = 1;
        bl.wave = bs.wave; bl.wave_w = bs.wave_w; bl.wave_t = 0.0f;
        bl.life = bs.life;
        if (bs.zig != 0.0f) {                         // it starts on one side of its course
            float c = cosf(bs.zig), sn = sinf(bs.zig), vx = bl.vx, vy = bl.vy;
            bl.vx = vx * c - vy * sn; bl.vy = vx * sn + vy * c;
        }
        bl.ocx = ox; bl.ocy = oy; bl.orad = 0.0f;
        bl.ocvx = bs.orbit_vx; bl.ocvy = bs.orbit_vy;
        bl.pa = bs.path_a; bl.pb = bs.path_b; bl.ptilt = bs.path_tilt; bl.pw = bs.path_w; bl.pphi = bs.path_phase;
        bl.pcx = bs.path_cx; bl.pcy = bs.path_cy;
        bl.pface = bs.path_face; bl.pfor = bs.path_for; bl.peven = bs.path_even; bl.paim = bs.path_aim; bl.paim_slot = bs.path_aim_slot;
        bl.osq  = bs.orbit_squash;
        bl.oang = atan2f(bs.vy, bs.vx);
        bl.ovr  = sqrtf(bs.vx * bs.vx + bs.vy * bs.vy);
        bl.obase = bl.oang;
        if (bs.orbit_about) {                         // turning round a given middle from where it's put
            float dx = ox - bs.orbit_cx, dy = oy - bs.orbit_cy;
            bl.ocx = bs.orbit_cx; bl.ocy = bs.orbit_cy;
            bl.orad = hypotf(dx, dy); bl.oang = atan2f(dy, dx); bl.ovr = 0.0f;
        }
        bl.flash_in       = bs.flash_in;
        bl.fade_out       = bs.fade_out;
        bl.behind         = bs.behind;
        bl.poison         = bs.poison;
        bl.glue           = bs.glue;
        bl.color          = bs.color;
        bl.puppet         = bs.puppet;
        bl.grazed         = false;
        {
            float sp = sqrtf(bs.vx * bs.vx + bs.vy * bs.vy);
            bl.ux = sp > 0.0f ? bs.vx / sp : 0.0f;
            bl.uy = sp > 0.0f ? bs.vy / sp : 0.0f;
        }
        if (bs.delay > 0.0f) bl.vx = bl.vy = 0.0f;   // a mine sits until it launches
        bl.active         = true;
        return;
    }
}

// No enemy shot is ever made on top of the player: one whose start is within
// SAFE_SPAWN (plus its own size) of the hitbox is left out. One rule for every
// enemy -- hugging a body, standing under a rain, a muzzle off to one side --
// instead of a guard in each pattern (the pattern tester's finding).
static const float SAFE_SPAWN = 24.0f;

void BattleScene::_spawn_enemy_bullet(const BulletSpawn& bs) {
    float ox = bs.from ? bs.ox : _enemy->x, oy = bs.from ? bs.oy : _enemy->y;
    float reach = SAFE_SPAWN + bs.radius + bs.half_len;
    float dx = ox - _bp.x, dy = oy - _bp.y;
    if (dx * dx + dy * dy < reach * reach) return;
    _spawn_bullet_at(ox, oy, bs);
}

// ── Drawing helpers ───────────────────────────────────────────────────────────

void BattleScene::_fill_rect(SDL_Renderer* ren, int x, int y, int w, int h,
                               Uint8 r, Uint8 g, Uint8 b, Uint8 a) {
    fc_draw_color(ren, r, g, b, a);
    SDL_Rect rect = {x, y, w, h};
    SDL_RenderFillRect(ren, &rect);
}

void BattleScene::_draw_rect_outline(SDL_Renderer* ren, int x, int y, int w, int h,
                                      Uint8 r, Uint8 g, Uint8 b) {
    fc_draw_color(ren, r, g, b, 255);
    SDL_Rect rect = {x, y, w, h};
    SDL_RenderDrawRect(ren, &rect);
}

float BattleScene::hud_stamina() const {
    float max_cd = 1.0f / _bp.weapon.fire_rate;
    return 1.0f - (_bp.fire_timer > 0.0f ? _bp.fire_timer / max_cd : 0.0f);
}

// ── draw ──────────────────────────────────────────────────────────────────────

// The enemy faces the player and plays its idle loop, drawn at the player's 2x
// and centred on its hitbox; enemies without a sheet yet draw as a box. On a
// win it blinks out.
void BattleScene::_draw_enemy(SDL_Renderer* ren) const {
    if (_gone() && (_t > 0.4f || (int)(_t * 20.0f) % 2)) return;
    // Untouchable (catching shots, or armor 0 -- no damage at all), it flickers
    // like the player's i-frames, at exactly their rate: shown on even tenths of
    // a second, hidden on odd (the user). Only part-armoured (66's roll, half
    // damage) it doesn't: the flicker means nothing gets through.
    if (_phase == BATTLE_PHASE_FIGHTING && (_enemy->catch_radius() > 0.0f || _enemy->armor() <= 0.0f) && (int)(_t * 10.0f) % 2) return;
    float k = _chain_in();
    int ex = (int)_enemy->x;
    if (_phase == BATTLE_PHASE_FIGHTING && _enemy->winding_up())   // about to come at the player: it shakes
        ex += (int)(_fight_t * 40.0f) % 2 ? 2 : -2;
    int ey = (int)(-60.0f + (_enemy->y + 60.0f) * k);
    if (!_sheet_tried) {
        _sheet_tried = true;
        if (_enemy_id >= 0 && _enemy_id < ENEMY_SHEET_COUNT && ENEMY_SHEETS[_enemy_id].path) {
            _sheet = load_with_white(ren, ENEMY_SHEETS[_enemy_id].path, &_sheet_white);
            if (!_sheet) SDL_Log("enemy sheet %s: %s", ENEMY_SHEETS[_enemy_id].path, IMG_GetError());
            if (const char* fp = ENEMY_SHEETS[_enemy_id].flap) {
                _flap = load_with_white(ren, fp, &_flap_white);
                if (!_flap) SDL_Log("enemy flap sheet %s: %s", fp, IMG_GetError());
            }
            if (const char* ap = ENEMY_SHEETS[_enemy_id].alt) {
                _alt = load_with_white(ren, ap, &_alt_white);
                if (!_alt) SDL_Log("enemy alt sheet %s: %s", ap, IMG_GetError());
            }
            if (const char* lp = ENEMY_SHEETS[_enemy_id].log) {
                _log = IMG_LoadTexture(ren, lp);
                if (!_log) SDL_Log("enemy log sprite %s: %s", lp, IMG_GetError());
            }
            if (const char* mp = ENEMY_SHEETS[_enemy_id].marks) {
                _marks = IMG_LoadTexture(ren, mp);   // missing (not drawn yet): no marks drawn
                if (_marks) SDL_SetTextureBlendMode(_marks, SDL_BLENDMODE_BLEND);
            }
            if (const char* pp = ENEMY_SHEETS[_enemy_id].parts) {
                _parts = IMG_LoadTexture(ren, pp);
                if (!_parts) SDL_Log("enemy parts sheet %s: %s", pp, IMG_GetError());
            }
            if (const char* sp = ENEMY_SHEETS[_enemy_id].spawner) {
                _spawner_tex = IMG_LoadTexture(ren, sp);   // missing (not drawn yet): a plain disc stands in
                if (!_spawner_tex) SDL_Log("enemy spawner sheet %s: %s", sp, IMG_GetError());
            }
        }
        if (_sheet) {
            // Hitbox scales with the creature: 40% of the drawn frame's
            // smaller side, so a hare is a small target and a boar a big one.
            int sw, sh;
            SDL_QueryTexture(_sheet, NULL, NULL, &sw, &sh);
            const EnemySheet& es = ENEMY_SHEETS[_enemy_id];
            int fw = es.rows ? sw / es.frames : sw / (8 * es.frames), fh = es.rows ? sh / 8 : sh;
            _hit_r = 0.4f * 2.0f * (fw < fh ? fw : fh);
        }
    }

    if (_sheet) {
        int sw, sh;
        SDL_QueryTexture(_sheet, NULL, NULL, &sw, &sh);
        const EnemySheet& es = ENEMY_SHEETS[_enemy_id];
        int fw = es.rows ? sw / es.frames : sw / (8 * es.frames), fh = es.rows ? sh / 8 : sh;
        int frame = _enemy->anim_frame() >= 0 ? _enemy->anim_frame() : idle_frame_now(es, _enemy_id, (Uint32)_anim_ms);
        int mf  = _enemy->move_facing();   // running somewhere: face that way, not the player
        int dir = sheet_dir(mf >= 0 ? mf : (_enemy->four_views() ? facing_toward4 : facing_toward)(_bp.x - _enemy->x, _bp.y - _enemy->y));
        SDL_Rect src = es.rows ? SDL_Rect{ frame * fw, dir * fh, fw, fh }
                               : SDL_Rect{ (dir * es.frames + frame) * fw, 0, fw, fh };
        // Moving, the flap sheet: a wingbeat across a flight, a slither wave.
        SDL_Texture* tex = _sheet;
        float flap = _enemy->flap_phase();
        if (flap >= 0.0f && _flap) {
            int flw, flh;                                   // its frame count from its width: FLAP_FRAMES, or a longer one (a turn)
            SDL_QueryTexture(_flap, NULL, NULL, &flw, &flh);
            int nf = es.rows ? flw / fw : flw / (8 * fw);
            if (nf < 1) nf = FLAP_FRAMES;
            int f = (int)(flap * nf) % nf;
            src = es.rows ? SDL_Rect{ f * fw, dir * fh, fw, fh } : SDL_Rect{ (dir * nf + f) * fw, 0, fw, fh };
            tex = _flap;
        }
        int foot = ey + fh;   // the frame's bottom row: an alt of another size stands on the same ground
        if (!(flap >= 0.0f && _flap) && _alt && _enemy->alt_pose()) {
            // The other pose, same frame -- its own frame size, which may be
            // bigger than the idle's: centred, feet down.
            int aw, ah;
            SDL_QueryTexture(_alt, NULL, NULL, &aw, &ah);
            int an = es.alt_frames ? es.alt_frames : es.frames;
            fw = es.rows ? aw / an : aw / (8 * an); fh = es.rows ? ah / 8 : ah;
            src = es.rows ? SDL_Rect{ frame % an * fw, dir * fh, fw, fh } : SDL_Rect{ (dir * an + frame % an) * fw, 0, fw, fh };
            tex = _alt;
        }
        _drawn_sheet = tex == _flap ? 1 : tex == _alt ? 2 : 0;   // for a sprite-shaped hitbox (_on_sprite)
        _drawn_src = src;
        // Hit: the frame in solid white for a few frames.
        if (_enemy_flash > 0.0f) {
            SDL_Texture* w = tex == _flap ? _flap_white : tex == _alt ? _alt_white : _sheet_white;
            if (w) tex = w;
        }
        // Its marks on the ground (footprints), under it: seen however far,
        // fading in hard quarter steps as they age, turned in 90-degree steps.
        if (_marks) {
            Enemy::Mark mk_[48];
            int nm = _enemy->marks(mk_, 48);
            int mw, mh;
            SDL_QueryTexture(_marks, NULL, NULL, &mw, &mh);
            const int frames = 2;                    // a row of two: human foot, goose foot
            int cw = mw / frames;
            for (int i = 0; i < nm; i++) {
                const Enemy::Mark& m = mk_[i];
                // never brighter than 3/4, so a fresh print can't be read as a shot
                Uint8 a = (Uint8)(255 * (float)(int)((1.0f - fminf(fmaxf(m.age, 0.0f), 1.0f)) * 3.0f + 0.999f) / 4.0f);
                if (!a) continue;
                SDL_SetTextureAlphaMod(_marks, a);
                SDL_Rect msrc = { (m.kind % frames) * cw, 0, cw, mh };
                SDL_Rect mdst = { ((int)m.x & ~1) - cw, ((int)m.y & ~1) - mh, cw * 2, mh * 2 };
                SDL_RenderCopyEx(ren, _marks, &msrc, &mdst, (m.dir & 3) * 90.0, NULL, SDL_FLIP_NONE);
            }
            SDL_SetTextureAlphaMod(_marks, 255);
        }
        SDL_Rect dst = { ex - fw, foot - fh * 2, fw * 2, fh * 2 };
        // A ghost's opacity, by the player's distance, in hard quarter steps.
        float op = _enemy->opacity(_bp.x, _bp.y);
        Uint8 alpha = (Uint8)(255 * (float)(int)(fminf(fmaxf(op, 0.0f), 1.0f) * 4.0f + 0.001f) / 4.0f);
        if (_enemy_flash > 0.0f) alpha = 255;   // a hit always flashes it, white and whole, however unseen (the user)
        SDL_SetTextureAlphaMod(tex, alpha);
        if (_silhouette) SDL_SetTextureColorMod(tex, 8, 6, 12);
        const bool mirror = _enemy->mirror_sprite();
        _drawn_dst = dst; _drawn_mirror = mirror;
        const SDL_RendererFlip sprite_flip = mirror ? SDL_FLIP_HORIZONTAL : SDL_FLIP_NONE;
        const SDL_Point sprite_center = { dst.w / 2, dst.h / 2 };
        if (k >= 1.0f) {
            SDL_RenderCopyEx(ren, tex, &src, &dst, 0.0, &sprite_center, sprite_flip);
            SDL_SetTextureAlphaMod(tex, 255);
        } else {
            // Phasing in, the map's stripe wipe in reverse: bands two art
            // pixels tall fill in from alternate sides, in hard eighths.
            draw_actor_appearance(ren, tex, src, dst, _t / CHAIN_T, mirror);
            SDL_SetTextureAlphaMod(tex, 255);
        }
        // Its own pieces, over it: each cell at its place and size.
        if (_parts) {
            Enemy::Part pt[32];
            int np = _enemy->parts(pt, 32);
            for (int i = 0; i < np; i++) {
                const Enemy::Part& p = pt[i];
                SDL_Rect psrc = { p.sx, p.sy, p.w, p.h };
                float pw = p.len > 0.0f ? p.len : p.w * 2 * p.scale, ph = p.h * 2 * p.scale;
                SDL_Rect pdst = { (int)(p.x - pw * 0.5f), (int)(p.y - ph * 0.5f), (int)pw, (int)ph };
                SDL_RenderCopyEx(ren, _parts, &psrc, &pdst, p.angle, NULL, p.flip ? SDL_FLIP_VERTICAL : SDL_FLIP_NONE);
            }
        }
    } else {
        int hw = ENEMY_R + 4;
        Uint8 pulse = (_phase == BATTLE_PHASE_FIGHTING) ? 200 : 80;
        _fill_rect(ren, ex - hw, ey - hw, hw*2, hw*2, 40, pulse, 40, 255);
        _draw_rect_outline(ren, ex - hw, ey - hw, hw*2, hw*2, 80, 255, 80);
    }
}

// Its spawners (Enemy::spawners): each its frame of the spawner sheet --
// square cells, the sheet's height wide -- drawn 2x about its spot; a plain
// disc of its hurt radius while the sheet isn't there. None once it's dead.
void BattleScene::_draw_spawners(SDL_Renderer* ren) const {
    if (!_enemy->is_alive()) return;
    Enemy::Spawner sp[16];
    int ns = _enemy->spawners(sp, 16);
    if (ns <= 0) return;
    int tw = 0, th = 0;
    if (_spawner_tex) SDL_QueryTexture(_spawner_tex, NULL, NULL, &tw, &th);
    for (int i = 0; i < ns; i++) {
        const Enemy::Spawner& s = sp[i];
        if (_spawner_tex && th > 0) {
            int cells = tw / th, f = s.frame < 0 ? 0 : s.frame >= cells ? cells - 1 : s.frame;
            SDL_Rect src = { f * th, 0, th, th };
            int w = (int)lroundf(th * s.scale);
            SDL_Rect dst = { (int)lroundf(s.x) - w / 2, (int)lroundf(s.y) - w / 2, w, w };
            SDL_RenderCopy(ren, _spawner_tex, &src, &dst);
        } else {
            int r = (int)fmaxf(s.hurt_r, 6.0f);
            _fill_rect(ren, (int)s.x - r, (int)s.y - r, r * 2, r * 2, 220, 220, 230, 255);
        }
    }
}

// The enemy's shots -- those drawn behind it (weather at its back), or the
// rest, over it.
void BattleScene::_draw_shots(SDL_Renderer* ren, bool behind) const {
    SDL_Color c = enemy_bullet_color(_enemy_id);
    bool flash = (world_ms() / 100) % 2 == 0;
    // A log without a sprite, on the 2px grid: in the enemy's bullet colour
    // like any of its shots, with the white core along its middle.
    // A capsule is convex, so each 2px row is one run.
    // A shot's own colour (BulletSpawn::color), or the enemy's.
    auto shot_rgb = [&](const Bullet& bl) -> SDL_Color {
        if (bl.color < 0) return bl.glue ? SDL_Color{ 200, 224, 112, 255 } : c;   // glue: the gel colour
        return { (Uint8)((bl.color >> 16) & 255), (Uint8)((bl.color >> 8) & 255), (Uint8)(bl.color & 255), 255 };
    };
    auto capsule = [&](const Bullet& bl) {
        float reach = bl.half_len + bl.radius + 2.0f;
        int y0 = ((int)(bl.y - reach)) & ~1, y1 = (int)(bl.y + reach);
        int x0 = ((int)(bl.x - reach)) & ~1, x1 = (int)(bl.x + reach);
        for (int yy = y0; yy <= y1; yy += 2) {
            for (int pass = 0; pass < 2; pass++) {
                float lim = pass ? 1.5f : bl.radius + 1.0f;   // body, then core
                int xa = x1 + 2, xb = x0 - 2;
                for (int xx = x0; xx <= x1; xx += 2) {
                    float nx, ny;
                    bullet_nearest(bl, xx + 1.0f, yy + 1.0f, &nx, &ny);
                    float dx = xx + 1.0f - nx, dy = yy + 1.0f - ny;
                    if (dx * dx + dy * dy <= lim * lim) { if (xx < xa) xa = xx; xb = xx; }
                }
                if (xa > xb) continue;
                if (pass) _fill_rect(ren, xa, yy, xb - xa + 2, 2, 252, 252, 252, 255);
                else      _fill_rect(ren, xa, yy, xb - xa + 2, 2, shot_rgb(bl).r, shot_rgb(bl).g, shot_rgb(bl).b, 255);
            }
        }
    };
    // Bars still forming on the enemy (Enemy::held): drawn the same, over it.
    if (!behind && !_gone()) {
        Enemy::Held hd[8];
        int nh = _enemy->held(hd, 8);
        for (int i = 0; i < nh; i++) {
            Bullet bl = {};
            bl.x = hd[i].x; bl.y = hd[i].y; bl.ang = hd[i].ang;
            bl.half_len = hd[i].half_len; bl.radius = hd[i].radius;
            bl.color = -1;                                  // the enemy's colour
            capsule(bl);
        }
    }
    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        const Bullet& bl = _enemy_bullets[i];
        if (!bl.active || bl.behind != behind) continue;
        if (bl.half_len > 0.0f && _log) {
            // A log: the enemy's log sprite at 2x, centred, turned to lie
            // at its angle, its frames rolling -- each log a few frames out
            // of step with the last, so they don't roll in unison.
            // A sheet with tilt rows rocks by its rows (drawn on the grid,
            // log_row) and is never turned by the engine.
            const Uint32 LOG_MS = 90;
            const EnemySheet& es = ENEMY_SHEETS[_enemy_id];
            int nf = es.log_frames, sw, sh;
            SDL_QueryTexture(_log, NULL, NULL, &sw, &sh);
            // The roll runs off the log's own age, so what it sheds (BulletSpawn
            // shed_*) can leave on a frame of the roll -- the stub at the bottom.
            int lw = sw / nf, lh = sh / es.log_rows, f = (int)(bl.age * 1000.0f / LOG_MS) % nf;
            SDL_Rect src = { f * lw, log_row(bl, es) * lh, lw, lh };
            SDL_Rect dst = { (int)bl.x - lw, (int)bl.y - lh, lw * 2, lh * 2 };
            if (es.log_rows > 1) SDL_RenderCopy(ren, _log, &src, &dst);
            else SDL_RenderCopyEx(ren, _log, &src, &dst, bl.ang * (180.0 / PI), NULL, SDL_FLIP_NONE);
            continue;
        }
        if (bl.half_len > 0.0f) { capsule(bl); continue; }
        int h  = 2 * (int)ceilf((bl.radius + 1.0f) / 2.0f);
        int cx = (int)bl.x & ~1, cy = (int)bl.y & ~1;
        // Homing shots flicker white; a flash_in shot flickers as it appears
        // -- and, if it has a life, again before it goes (FLASH_OUT s).
        const float FLASH_IN = 0.25f, FLASH_OUT = 0.6f;
        bool going = bl.flash_in && bl.life > 0.0f && bl.age > bl.life - FLASH_OUT;
        bool white = (bl.homing && flash) || (bl.flash_in && (bl.age < FLASH_IN || going) && (int)(bl.age * 20.0f) % 2 == 0);
        // Fading out: dimmer a hard step at a time, core and all.
        float fk = 1.0f - 0.25f * (float)((int)(bullet_fading(bl) * 2.999f) + (bullet_fading(bl) > 0.0f ? 1 : 0));
        SDL_Color sc = shot_rgb(bl);
        Uint8 r = (Uint8)((white ? 252 : sc.r) * fk), g = (Uint8)((white ? 252 : sc.g) * fk), b = (Uint8)((white ? 252 : sc.b) * fk);
        Uint8 core = (Uint8)(252 * fk);
        _fill_rect(ren, cx - h + 2, cy - h, 2*h - 4, 2*h, r, g, b, 255);
        _fill_rect(ren, cx - h, cy - h + 2, 2*h, 2*h - 4, r, g, b, 255);
        int k = h >= 6 ? 4 : 2;   // core: two art pixels across on the big ones
        if (bl.bouncing && bl.bounces < bl.max_bounces - 1)
            _fill_rect(ren, cx - h + 2, cy - h + 2, 2*h - 4, 2*h - 4, 0, 0, 0, 255);   // hollow
        else if (bl.spawner)
            _fill_rect(ren, cx - k, cy - k, 2*k, 2*k, 240, 188, 60, 255);
        else if (bl.delay <= 0.0f && bl.poison) {   // poison: a lavender core, the HUD's POISON colour --
            // or, on a shot that is itself that lavender (the core would
            // vanish into it), a dark purple one: still not a white core.
            bool lav = abs(sc.r - 182) + abs(sc.g - 156) + abs(sc.b - 238) < 60;
            Uint8 pr = lav ? 102 : 182, pg = lav ? 75 : 156, pb = lav ? 149 : 238;
            _fill_rect(ren, cx - k/2 - 1, cy - k/2 - 1, k + 2, k + 2, (Uint8)(pr * fk), (Uint8)(pg * fk), (Uint8)(pb * fk), 255);
        }
        else if (bl.delay <= 0.0f && (bl.puppet < 0 || _enemy->puppet_hurts()))   // a waiting mine has no white core: it lights when it launches (a harmless puppet neither)
            _fill_rect(ren, cx - k/2 - 1, cy - k/2 - 1, k + 2, k + 2, core, core, core, 255);
    }
}

float BattleScene::_bomb_r() const {
    return _bomb_reach * fminf(_bomb_t / BOMB_T, 1.0f);
}

// The hitbox marker at (cx, cy): a white plus of 2 px squares, each with a
// black outline round it.
void BattleScene::_draw_hit_mark(SDL_Renderer* ren, int cx, int cy) {
    const int BX[5] = { -3, 1, -1, -1, -1 }, BY[5] = { -1, -1, -3, 1, -1 };
    for (int i = 0; i < 5; i++)
        _fill_rect(ren, cx + BX[i] - 2, cy + BY[i] - 2, 6, 6, 0, 0, 0, 255);
    for (int i = 0; i < 5; i++)
        _fill_rect(ren, cx + BX[i], cy + BY[i], 2, 2, 252, 252, 252, 255);
}

void BattleScene::draw(SDL_Renderer* ren, SDL_Texture* player_sprite) const {
    _fill_rect(ren, 0, 0, ARENA_W, ARENA_H, 0, 0, 0, 255);

    // Hit shake: the arena jumps side to side on the 2px art grid, dying
    // away over SHAKE_T. The HUD, drawn after, stays still.
    SDL_Rect vp;
    hurt_shake_begin(ren, _hit_t, &vp);


    _draw_shots(ren, true);     // weather at its back
    _draw_enemy(ren);
    _draw_spawners(ren);        // its turrets: over it, under the shots

    // Player bullets: the weapon's own shape in its ore's metal -- row is the
    // material, column the weapon, each cell drawn pointing right and turned
    // to the way it flies (the axe and club spin instead). Same 2x art pixels as the
    // enemy, and the hitbox is the same box (see the constructor). Without the
    // sheet, a square in the ore's lit tone with a white core.
    if (!_bullets_tried) {
        _bullets_tried = true;
        _bullets = load_with_fades(ren, PLAYER_SHOT_SHEET, _bullets_fade);
        if (!_bullets) SDL_Log("player bullets: %s", IMG_GetError());
    }
    const int BCELL = PLAYER_SHOT_CELL;
    for (int i = 0; i < MAX_PLAYER_BULLETS; i++) {
        const Bullet& bl = _player_bullets[i];
        if (!bl.active) continue;
        // Each shot in its own weapon and ore: one fired before a swap keeps them.
        SDL_Rect bsrc = { bl.weapon * BCELL, bl.material * BCELL, BCELL, BCELL };
        SDL_Color ore = material_color((Material)bl.material, ORE_LIT);
        if (_bullets) {
            double deg = _shot_angle(bl);
            int half = (int)(BCELL * _shot_scale(bl));
            SDL_Rect dst = { (int)bl.x - half, (int)bl.y - half, half * 2, half * 2 };
            // Leaving: over the last stretch before the edge -- a share of
            // the sprite's reach -- it dithers out in three steps, so it is
            // gone by the time its centre arrives and _move_bullets retires it.
            float m = SHOT_FADE * _shot_reach * _shot_scale(bl);
            float gap = _shot_edge_gap(bl);
            SDL_Texture* tex = _bullets;
            if (gap < m) {
                int step = (int)((1.0f - gap / m) * 3.0f);
                tex = _bullets_fade[step < 2 ? step : 2];
            }
            if (tex) SDL_RenderCopyEx(ren, tex, &bsrc, &dst, deg, NULL, SDL_FLIP_NONE);
            continue;
        }
        int r = (int)bl.radius;
        _fill_rect(ren, (int)bl.x - r, (int)bl.y - r, r*2, r*2, ore.r, ore.g, ore.b, 255);
        _fill_rect(ren, (int)bl.x - 1, (int)bl.y - 1, 2, 2, 252, 252, 252, 255);
    }

    // Player sprite (flickers during iframes). Focused (ctrl) it goes under
    // the enemy's shots -- only the hitbox dot stays over them -- so you see
    // exactly what is about to touch the dot; otherwise over them as before.
    auto draw_player = [&]() {
        bool visible = _bp.iframes <= 0.0f ||
                       ((int)(_bp.iframes * 10.0f) % 2 == 0);
        if (visible) {
            float k = _chain_in();
            float px = _from_x + (_bp.x - _from_x) * k;
            float py = _from_y + (_bp.y - _from_y) * k;
            if (player_sprite) {
                // The map's sheet at the map's 2x. The art is 11x15 at the
                // bottom middle of a 14x20 frame, so the body's centre -- where
                // the hitbox is -- sits 15 across and 25 down the 28x40 frame.
                int frame = player_frame(_player_ref);

                SDL_Rect src = { frame * 14, 0, 14, 20 };
                // 29 down rather than the body's centre at 25: the hitbox sits
                // two art pixels lower on the body, at the chest.
                SDL_Rect dst = { (int)px - 15, (int)py - 29, 28, 40 };
                // Focus (ctrl): see-through and darker so the hitbox dot reads --
                // hard quarter steps (lit, dark 1, dark 2), like the Liderc's (73) fading.
                int tier = (int)_bp.dim;
                if (tier > 0) {
                    Uint8 v = (Uint8)(255 - 64 * tier);
                    SDL_SetTextureAlphaMod(player_sprite, v);
                    SDL_SetTextureColorMod(player_sprite, v, v, v);
                }
                if (_glue_t > 0.0f) {          // glued: tinted the gel's green
                    Uint8 v = tier > 0 ? (Uint8)(255 - 64 * tier) : 255;
                    SDL_SetTextureColorMod(player_sprite, (Uint8)(v * 200 / 255), (Uint8)(v * 236 / 255), (Uint8)(v * 140 / 255));
                }
                SDL_RenderCopy(ren, player_sprite, &src, &dst);
                SDL_SetTextureAlphaMod(player_sprite, 255);
                SDL_SetTextureColorMod(player_sprite, 255, 255, 255);
                if (_gust_t >= 0.0f) {
                    // Blown: gust lines streaming off behind them, 2 px dashes
                    // flickering along the wind.
                    for (int l = -1; l <= 1; l++) {
                        float sx = px - _gust_dx * 10.0f - _gust_dy * l * 7.0f, sy = py - _gust_dy * 10.0f + _gust_dx * l * 7.0f;
                        int shift = ((int)(_t * 30.0f) + l * 2) % 3;
                        for (int k = 0; k < 4; k++) {
                            float d = (float)(k * 5 + shift * 2);
                            _fill_rect(ren, ((int)(sx - _gust_dx * d)) & ~1, ((int)(sy - _gust_dy * d)) & ~1, 2, 2, 220, 220, 228, 255);
                        }
                    }
                }
                if (_glue_t > 0.0f) {
                    // ...and dripping: three gel drops sliding off the body
                    // to the feet, a 2 px step at a time, over and over.
                    for (int d = 0; d < 3; d++) {
                        int dx = -6 + d * 6, fall = ((int)(_t * 16.0f) + d * 5) % 10;
                        _fill_rect(ren, ((int)px + dx) & ~1, (((int)py - 6) & ~1) + fall * 2, 2, 2, 200, 224, 112, 255);
                    }
                }
            } else {
                _fill_rect(ren, (int)px - 6, (int)py - 6, 12, 12, 220, 220, 255, 255);
            }
        }
    };
    if (_bp.focus) draw_player();

    // Enemy bullets, in the colour of the enemy firing them (exact palette
    // colours, bright enough to pop off the black). The kind shows by shape,
    // NES style: plain is solid with a white core, homing flickers white,
    // bouncing is a hollow ring until its last bounce, a spawner orb has a
    // yellow core.
    //
    // Drawn chunkier than they hit, like NES shots: a ball on the 2px art
    // grid, half-size 2*ceil((radius+1)/2) -- a 2.5 bullet draws 8x8, a 4
    // acorn 12x12 -- corners cut so it reads round. The hit stays bl.radius,
    // so the art is a size up and the dodging is unchanged.
    SDL_Color c = enemy_bullet_color(_enemy_id);
    // Warning lasers, drawn in the game's own terms -- palette colours, the
    // 2px grid, hard steps instead of fades: an outer band of the enemy's
    // colour, a lighter band, a white core. Shooting out it has a white
    // flare at its tip and at the muzzle; charged, its band pulses a step
    // wider and back; dissipating, it thins a step at a time and breaks into
    // dashes that open from the enemy outward until it's gone.
    if (!_gone()) {   // won: its lasers have broken up into pickups (_win)
        Enemy::TeleLine tl[64];
        int nt = _enemy->telegraphs(tl, 64);
        Uint32 now = world_ms();
        // bands: a darker shade of the enemy's colour outside (contrast --
        // a pale colour lightened again just snapped back to itself), its
        // own colour inside that, a white core always lit
        Uint8 dr = (Uint8)(c.r * 45 / 100), dg = (Uint8)(c.g * 45 / 100), db = (Uint8)(c.b * 45 / 100);
        Uint8 mr = c.r, mg = c.g, mb = c.b;
        for (int k = 0; k < nt; k++) {
            const Enemy::TeleLine& L = tl[k];
            float dx = L.x1 - L.x0, dy = L.y1 - L.y0, len = sqrtf(dx * dx + dy * dy);
            if (L.orb > 0.0f) {                                             // a ball: the same bands, filled round
                int pulse = (now / 70) % 2 ? 2 : 0;
                float rr[3] = { L.orb + pulse, L.orb - 4.0f, L.orb * 0.5f };
                Uint8 cr[3] = { dr, mr, 252 }, cg[3] = { dg, mg, 252 }, cb[3] = { db, mb, 252 };
                if (L.pale) {                                               // tinted toward white: its colour, halfway, white
                    cr[0] = mr; cg[0] = mg; cb[0] = mb;
                    cr[1] = (Uint8)((mr + 252) / 2); cg[1] = (Uint8)((mg + 252) / 2); cb[1] = (Uint8)((mb + 252) / 2);
                }
                int cx = (int)L.x0 & ~1, cy = (int)L.y0 & ~1;
                for (int pass = 0; pass < 3; pass++) {
                    float r = rr[pass];
                    if (r <= 0.0f) continue;
                    for (int yy = -(int)r & ~1; yy <= (int)r; yy += 2) {
                        int half = ((int)sqrtf(fmaxf(r * r - (float)(yy * yy), 0.0f))) & ~1;
                        if (half > 0) _fill_rect(ren, cx - half, cy + yy, half * 2, 2, cr[pass], cg[pass], cb[pass], 255);
                    }
                }
                continue;
            }
            if (L.stage == 3) {                                             // a mark: thin, its own colour, blinking
                if ((now / 120) % 2) continue;
                for (int s = 0, n = (int)(len / 2.0f); s <= n; s++) {
                    float f = n ? s / (float)n : 0.0f;
                    _fill_rect(ren, ((int)(L.x0 + dx * f) & ~1) - 1, ((int)(L.y0 + dy * f) & ~1) - 1, 2, 2, mr, mg, mb, 255);
                }
                continue;
            }
            // half-widths of the three bands, in 2px steps
            int ho = 4, hm = 2, hc = 1;
            if (L.stage == 1 && (now / 70) % 2) { ho = 5; hm = 3; }          // charged: the pulse
            if (L.stage == 2) {                                             // dissipating: thinning a step at a time
                int st = (int)(L.fade * 3.99f);
                ho = 4 - st; hm = st >= 2 ? 1 : 2; hc = st >= 3 ? 0 : 1;
            }
            int steps = (int)(len / 2.0f) + 1;
            // How much of it is on screen: the dissipation runs along that
            // part, not the whole beam (most of a long one is off screen).
            int vis = 0;
            for (int s = 0; s <= steps; s++) {
                float f = steps ? s / (float)steps : 0.0f;
                float lx = L.x0 + dx * f, ly = L.y0 + dy * f;
                if (lx >= 0.0f && lx <= ARENA_W && ly >= ARENA_TOP && ly <= ARENA_H) vis = s;
            }
            // Three passes -- the dark band all along, then the colour band,
            // then the core -- so no step's outer band covers the last one's core.
            for (int pass = 0; pass < 3; pass++) {
                int hw = pass == 0 ? ho : pass == 1 ? hm : hc;
                if (!hw) continue;
                Uint8 r = pass == 0 ? dr : pass == 1 ? mr : 252, g = pass == 0 ? dg : pass == 1 ? mg : 252, bb = pass == 0 ? db : pass == 1 ? mb : 252;
                for (int s = 0; s <= vis; s++) {
                    if (L.stage == 2) {                                     // breaking up, from the enemy out
                        float f = vis ? s / (float)vis : 0.0f;
                        int gap = (int)(L.fade * 4.0f);
                        if (f < L.fade * 0.8f || (gap && (s / 3) % (gap + 1) != 0)) continue;
                    }
                    float f = steps ? s / (float)steps : 0.0f;
                    int lx = (int)(L.x0 + dx * f) & ~1, ly = (int)(L.y0 + dy * f) & ~1;
                    _fill_rect(ren, lx - hw, ly - hw, hw * 2, hw * 2, r, g, bb, 255);
                }
            }
            if (L.stage == 0) {                                             // the tip flare and the muzzle
                int tx = (int)L.x1 & ~1, ty = (int)L.y1 & ~1, mx = (int)L.x0 & ~1, my = (int)L.y0 & ~1;
                int fl = (now / 50) % 2 ? 10 : 8;                           // a cross flare, flickering a step
                _fill_rect(ren, tx - fl, ty - 2, fl * 2, 4, 252, 252, 252, 255);
                _fill_rect(ren, tx - 2, ty - fl, 4, fl * 2, 252, 252, 252, 255);
                _fill_rect(ren, tx - 4, ty - 4, 8, 8, mr, mg, mb, 255);
                _fill_rect(ren, tx - 2, ty - 2, 4, 4, 252, 252, 252, 255);
                _fill_rect(ren, mx - 6, my - 6, 12, 12, dr, dg, db, 255);    // the muzzle glow
                _fill_rect(ren, mx - 4, my - 4, 8, 8, mr, mg, mb, 255);
                _fill_rect(ren, mx - 2, my - 2, 4, 4, 252, 252, 252, 255);
            }
        }
    }
    _draw_shots(ren, false);

    if (!_bp.focus) draw_player();

    // Cancelled bullets flying in, each as the item it pays -- the menu's own
    // picture of it, at 1x.
    if (!_item_icons_tried) {
        _item_icons_tried = true;
        _item_icons = IMG_LoadTexture(ren, "assets/items.png");
    }
    for (int i = 0; i < MAX_ENEMY_BULLETS; i++) {
        const Pickup& p = _pickups[i];
        if (!p.active) continue;
        if (_item_icons && p.item >= 0) {
            SDL_Rect src = { item_icon((Item)p.item) * 16, 0, 16, 16 }, dst = { (int)p.x - 8, (int)p.y - 8, 16, 16 };
            SDL_RenderCopy(ren, _item_icons, &src, &dst);
        } else {
            _fill_rect(ren, (int)p.x - 2, (int)p.y - 2, 4, 4, 252, 252, 252, 255);
        }
    }

    // Hitbox marker: the hitbox itself, a white dot -- the roundest shape the
    // art grid allows at this size, a 3x3 art-pixel circle -- with a black
    // outline so it stands off the sprite and any bullet. Always shown in a
    // fight, drawn over everything, and blinking for its first second so the
    // player sees that this dot is what gets hit.
    // A bomb: a ring of hitbox marks -- the player's own marker -- grows from
    // where it went off past every corner of the arena, about 14 px apart,
    // turning slowly; hard steps, no fade. It erases the shots it passes (update).
    if (_bomb_t < BOMB_T) {
        float r = _bomb_r();
        int n = (int)(TAU * r / 14.0f);
        n = n < 12 ? 12 : n > 180 ? 180 : n;
        for (int i = 0; i < n; i++) {
            float a = _bomb_t * 2.0f + TAU * i / n;
            int mx = (int)(_bomb_x + cosf(a) * r), my = (int)(_bomb_y + sinf(a) * r);
            if (mx < -4 || mx > ARENA_W + 4 || my < ARENA_TOP - 4 || my > ARENA_H + 4) continue;
            _draw_hit_mark(ren, mx, my);
        }
    }

    bool intro_blink = _t < 1.0f && (int)(_t * 8.0f) % 2;
    if (_phase == BATTLE_PHASE_FIGHTING && !intro_blink) _draw_hit_mark(ren, (int)_bp.x, (int)_bp.y);

    // Victory / defeat overlay
    // A win: VICTORY, each letter stepping through bright colours in a
    // rolling wave; then what it paid, typed in the speech box with each
    // item's icon, like a chest. Both go as the fade out starts.
    if (_phase == BATTLE_PHASE_VICTORY && _more_after) {
        // more of the pack to come: no VICTORY yet
    } else if (_phase == BATTLE_PHASE_VICTORY && !_confirmed && _t < VICTORY_T) {
        static const SDL_Color RAINBOW[7] = {
            { 248,  56,   0 }, { 252, 160,  68 }, { 248, 184,   0 }, {  88, 216,  84 },
            {  60, 188, 252 }, { 104, 136, 252 }, { 248, 120, 248 },
        };
        const char* word = "VICTORY";
        int x = 320 - text_width(word, 3) / 2;
        for (int i = 0; word[i]; i++) {
            char ch[2] = { word[i], 0 };
            const SDL_Color& c = RAINBOW[(i + (int)(_t * 10.0f)) % 7];
            draw_text(ren, ch, x, 200, 3, c.r, c.g, c.b);
            x += text_width(ch, 3);
        }
    } else if (_phase == BATTLE_PHASE_VICTORY && !_confirmed) {
        draw_speech(ren, _reward_text, _dlg_part, _dlg_t, &_dlg_state, false, 0,
                    [&](int line, int x, int y) {
                        if (line < 1 || line > _reward_n) return 0;
                        if (_item_icons) {
                            SDL_Rect src = { item_icon((Item)_reward_icons[line - 1]) * 16, 0, 16, 16 }, dst = { x, y - 4, 24, 24 };
                            SDL_RenderCopy(ren, _item_icons, &src, &dst);
                        }
                        return 32;
                    });
    } else if (_phase == BATTLE_PHASE_TRIAL_END && !_confirmed) {
        // The trial's card: what was measured, then the question.
        draw_nes_panel(ren, 140, 140, 360, 190);
        char ln[96];
        SDL_snprintf(ln, sizeof(ln), "%s", _enemy->name());
        draw_text(ren, ln, 320 - text_width(ln, 2) / 2, 156, 2, 255, 255, 80);
        float mins = _ts.secs / 60.0f;
        SDL_snprintf(ln, sizeof(ln), "KILLED IN %.1fS   ACCURACY %d%%   %s KNIFE, OIL %d, LV %d", _ts.secs,
                     _ts.shots ? _ts.shots_hit * 100 / _ts.shots : 0, material_name(_ts.gear.ore), _ts.gear.oil, _ts.gear.level);
        for (char* c = ln; *c; c++) if (*c >= 'a' && *c <= 'z') *c -= 32;
        draw_text(ren, ln, 160, 172, 1, 160, 200, 252);
        SDL_snprintf(ln, sizeof(ln), "HITS %d   (%.1f A MINUTE)   BARS LOST %d", _ts.hits, mins > 0.0f ? _ts.hits / mins : 0.0f, _ts.bars);
        draw_text(ren, ln, 160, 186, 1, 252, 252, 252);
        SDL_snprintf(ln, sizeof(ln), "BEFORE PHASE 2: %d   AFTER: %d", _ts.hits_p1, _ts.hits_p2);
        draw_text(ren, ln, 160, 204, 1, 200, 200, 200);
        if (_ts.n_log) SDL_snprintf(ln, sizeof(ln), "FIRST HIT: %.1fS   GRAZES: %d", _ts.log[0].t, _ts.grazes);
        else           SDL_snprintf(ln, sizeof(ln), "FIRST HIT: NONE   GRAZES: %d", _ts.grazes);
        draw_text(ren, ln, 160, 222, 1, 200, 200, 200);
        draw_text(ren, "HOW HARD DID THAT FEEL?", 320 - text_width("HOW HARD DID THAT FEEL?", 2) / 2, 252, 2, 255, 255, 255);
        draw_text(ren, "1 EASY  2  3  4  5 BRUTAL", 320 - text_width("1 EASY  2  3  4  5 BRUTAL", 1) / 2, 280, 1, 255, 255, 80);
        draw_text(ren, "ENTER: SKIP RATING   ESC: END RUN", 320 - text_width("ENTER: SKIP RATING   ESC: END RUN", 1) / 2, 304, 1, 150, 150, 150);
    } else if (_phase == BATTLE_PHASE_ESCAPED && !_confirmed && _t < VICTORY_T) {
        const char* word = _timed_out ? "TIME UP" : "ESCAPED";
        draw_text(ren, word, 320 - text_width(word, 3) / 2, 200, 3, 252, 252, 252);
    } else if (_phase == BATTLE_PHASE_ESCAPED && !_confirmed) {
        draw_speech(ren, _reward_text, _dlg_part, _dlg_t, &_dlg_state);
    } else if (_phase == BATTLE_PHASE_DEFEAT && !_confirmed) {
        draw_nes_panel(ren, 160, 180, 320, 70);
        draw_text(ren, "GAME OVER",
                  160 + (320 - text_width("GAME OVER", 2)) / 2, 206, 2, 255, 255, 255);
    }


    // Blinded by a gaze it met: the arena washed almost wholly white, the
    // shots only ghosts through it (the HUD, drawn after, stays).
    if (_phase == BATTLE_PHASE_FIGHTING) {
        float wash = _enemy->blind();
        if (wash > 0.0f) {
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
            SDL_Rect all = { 0, 0, ARENA_W, ARENA_H };
            fc_draw_color(ren, 252, 252, 252, (Uint8)(235.0f * fminf(wash, 1.0f)));
            SDL_RenderFillRect(ren, &all);
            SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
        }
    }

    // Hit flash: white over the freeze, then red fading out in hard steps.
    hurt_flash(ren, _hit_t, ARENA_W, ARENA_H);

    // Fading in or out: black over everything in the NES's four hard steps.
    float dark = _darkness();
    if (dark > 0.0f) {
        dark = dark >= 1.0f ? 1.0f : (float)(int)(dark * 4.0f + 0.999f) / 4.0f;
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_BLEND);
        _fill_rect(ren, 0, 0, ARENA_W, ARENA_H, 0, 0, 0, (Uint8)(255 * dark));
        SDL_SetRenderDrawBlendMode(ren, SDL_BLENDMODE_NONE);
    }

    hurt_shake_end(ren, &vp);
}
