#ifndef BATTLE_H
#define BATTLE_H

#include <SDL2/SDL.h>
#include "input.h"
#include "entity.h"
#include "enemy.h"
#include "core.h"        // SpeechState

// ── Weapon types ──────────────────────────────────────────────────────────────

// No speed: every weapon's shots fly at BULLET_SPEED (src/battle.cpp).
struct ProjectileProfile {
    float damage;
    float fire_rate;
    int   count;
    float spread;
    float radius;
    bool  pierces;   // passes through the enemy instead of stopping, striking it
                     // again each time its hit flash ends while still inside
};

ProjectileProfile weapon_profile(WeaponType type);

// FASTER, the fire-speed upgrade (Weapon::oil, 0 to WEAPON_OIL_MAX). Level 0 is
// the weapon as weapon_profile() has it. Each level multiplies its fire rate
// by the same amount, so every weapon reaches TOUHOU_FIRE_RATE together at the
// top; and its damage a shot moves the other way (or less far) so that its
// damage per second grows by the same FASTER_DPS_AT_MAX for every weapon --
// fast weapons and slow ones keep their places, the scythe first, all the
// way up.
static const float TOUHOU_FIRE_RATE  = 15.0f;   // shots a second at the top: a shot every 4 frames
static const float FASTER_DPS_AT_MAX = 8.0f;    // damage per second at the top, over level 0's
float faster_fire_rate(float base_rate, int level);
float faster_damage(float base_rate, float base_damage, int level);

// The enemy movement rule (BattleScene::_apply_move_rule): its settings, one
// set for every fight. tools/movecensus.cpp turns it off to measure the
// before, and tries other values.
struct MoveRule {
    bool  on           = true;
    float lat_cap      = 60.0f;    // px/s sideways across the player's line, sustained
    float burst        = 0.0f;     // px of sideways travel at full speed before the cap bites (a hop); 0 won the census
    float window_every = 4.0f;     // s between slow beats
    float window_len   = 0.0f;     // s each beat lasts (0: no beats)
    float window_scale = 0.35f;    // speed through a beat
    float teleport     = 40.0f;    // px in one frame: a jump, passed through
};
extern MoveRule g_move_rule;

// Display name, e.g. "KATANA". Shared by the battle HUD and the debug menu so
// there is one list to update when a weapon is added.
const char* weapon_name(WeaponType type);

// ── Arena constants ────────────────────────────────────────────────────────────

static const int ARENA_W  = 640;
static const int ARENA_H  = 480;
// The top HUD bar covers y < ARENA_TOP: the arena, and everything in it, is below.
static const int ARENA_TOP = 28;

// The player's battle shots (art/battle/shots_design.py): one PLAYER_SHOT_CELL
// square per weapon (column) and ore (row), drawn at 2x, each pointing right.
// Flat NES shots in the ore's colours, each the plain silhouette of its weapon;
// the katana and scythe fire crescent slashes, the scythe's the biggest.
static const char* const PLAYER_SHOT_SHEET = "assets/battle/player_shots.png";
static const int         PLAYER_SHOT_CELL  = 16;

// The weapons themselves (art/items/weapons_design.py): the same rows and
// columns, 16px cells, each drawn grip low left and point high right. The
// menu shows them and the map swings them.
static const char* const WEAPON_ICON_SHEET = "assets/weapon_icons.png";
static const int         WEAPON_ICON_CELL  = 16;
// After the seven icons in each ore's row, the same weapons as they are held
// on the map, smaller, in the same 16px cells: seven pointing right, grip at
// the left edge's middle, then seven pointing up and right, grip at the bottom
// left corner (HELD and HELD_DIAG in weapons_design.py). The map's swing turns
// one or the other by quarter turns.
static const int         WEAPON_HELD_X      = 7 * 16;
static const int         WEAPON_HELD_DIAG_X = 14 * 16;
static const int ENEMY_X  = 320;
static const int ENEMY_Y  = 160;
static const int ENEMY_R  = 24;
// The player's hitbox: a small core at the body's centre, Touhou-sized, so a
// pattern's gaps are read against the dot rather than the whole sprite. 3
// reaches the edge of the crouch marker's white dot, so what the player sees
// is exactly what gets hit.
static const float PLAYER_R = 3.0f;

#define MAX_PLAYER_BULLETS 128   // a Touhou-rate stream of three, piercing, stays well under
#define MAX_ENEMY_BULLETS  1024  // Grand'Goule's phase 2 keeps ~270 in the air; Lagopus ~670; Dingbat's ring maze ~650

// ── Bullet ────────────────────────────────────────────────────────────────────

struct Bullet {
    float x, y;
    float vx, vy;
    float radius;
    float damage;
    bool  active;
    bool  bouncing;
    int   bounces;        // wall hits; deleted at max_bounces (BulletSpawn::max_bounces, 3)
    int   max_bounces;
    bool  spawner;        // orange orb — emits sub-bullets while in flight
    float spawn_timer;
    float spawn_interval;
    bool  homing;         // steers toward player each frame
    float homing_timer;   // counts down; when 0 homing turns off
    float age;            // player shots: seconds since fired
    float delay;          // a mine's seconds left sitting before it launches
    float launch_speed;   // its speed then, at the player
    float launch_off;     // radians off the line to the player
    float accel;          // a boomerang's px/s^2 along its first heading
    float ux, uy;         // that heading
    float min_speed;      // slows to this and keeps going, instead of turning back
    float max_speed;      // a boomerang's top speed coming back (0 = none)
    float half_len;       // a log's half length (0 = a round bullet)
    float ang, spin;      // ... the way it lies, and how fast it turns
    float max_tilt;       // ... rocking: the turn reverses past +-this (0 = turns freely)
    float shed_every, shed_t, shed_spread, shed_speed;   // shedding small shots (BulletSpawn)
    int   shed_n;
    int   shed_left;      // sheds still to come (-1 = no limit)
    bool  shed_dies;      // gone after its last shed
    float shed_spin;      // what it sheds orbits, rad/s
    float ocx, ocy, orad, oang, ovr, ow;   // orbiting: centre, radius, angle, speed out, turn rate (ow 0 = straight)
    float ocvx, ocvy;                      // ...and the centre's drift
    float pa, pb, ptilt, pw, pphi, pcx, pcy; // ...or the centre travelling an ellipse (pa > 0)
    bool  pface; float obase;               // ...the shape facing along it (obase: its angle in the shape)
    float pfor;                             // ...for this long, then straight on (<= 0: always)
    bool  peven;                            // ...pw is px/s along it, not rad/s
    bool  paim; int paim_slot;              // ...then straight at the player (or the enemy's aim slot)
    float osq;                             // ...and the circle squashed to this share of its height (0 = round)
    float zig, zig_every, zig_t; int zig_s; // zigzagging: swing, period, timer, which side it's on
    float wave, wave_w, wave_t;             // waving: swing, rate, age
    float life;                             // seconds it lasts (0 = until it leaves)
    bool  flash_in;       // flashes white for its first moment
    bool  fade_out;       // with a life: fades over its last moments, harmless
    bool  behind;         // drawn behind the enemy
    bool  poison;         // a hit poisons the player too (BulletSpawn::poison)
    bool  glue;           // a hit glues the player (BulletSpawn::glue)
    int   color;          // its own colour, 0xRRGGBB, or -1: the enemy's (BulletSpawn::color)
    int   puppet;         // >= 0: placed by the enemy every frame (BulletSpawn::puppet), its slot
    // Player shots: what fired it, so a shot in flight keeps its own weapon's
    // look and strike after the player swaps.
    int   weapon;         // WeaponType
    int   material;       // Material
    bool  pierces;
    bool  grazed;         // enemy shots: already counted as a graze (once each)
};

// A fade_out shot's last FADE_OUT_T seconds: how far through them it is
// (0: not fading yet, or not that kind of shot). Fading, it can't hurt.
static const float FADE_OUT_T = 0.6f;
inline float bullet_fading(const Bullet& bl) {
    if (!bl.fade_out || bl.life <= 0.0f || bl.age <= bl.life - FADE_OUT_T) return 0.0f;
    float k = (bl.age - (bl.life - FADE_OUT_T)) / FADE_OUT_T;
    return k < 1.0f ? k : 1.0f;
}

// ── Phase ─────────────────────────────────────────────────────────────────────

enum BattlePhase {
    BATTLE_PHASE_INTRO,      // fading up from black, everyone already in place
    BATTLE_PHASE_FIGHTING,
    BATTLE_PHASE_VICTORY,
    BATTLE_PHASE_DEFEAT,
    BATTLE_PHASE_TRIAL_END,  // a difficulty trial's time is up: the rating card
    BATTLE_PHASE_ESCAPED,    // no winner: the Escape Charm used, or the clock ran out and it got away
};

// Every fight has a clock, like a Touhou time-out: when it runs out the enemy
// gets away -- nothing is won, it stays where it was, and a share of the gold
// is dropped (ESCAPE_GOLD_DIV). The Escape Charm ends a fight the same way.
// Not the intro's fight, nor a trial. BATTLE_TIME_LIMIT=secs overrides the
// clock in test mode.
static const float BATTLE_TIME_LIMIT = 180.0f;
static const int   ESCAPE_GOLD_DIV   = 4;     // a quarter of the gold, rounded down

// ── Difficulty trial ──────────────────────────────────────────────────────────

// A difficulty trial (F4 in test mode, src/playtest.cpp): a real fight with
// the knife, in the ore, oil and level a player has by the enemy's tier
// (playtest_gear), so a human's hits a minute can be compared across enemies.
// Under the knife the enemy's HP also drains, all of it over TRIAL_DRAIN_SECS,
// so every fight reaches its phase line and ends. The player can't die,
// nothing is paid and nothing touches the save.
static const float TRIAL_DRAIN_SECS = 120.0f;
static const int   TRIAL_MAX_HITS = 256;

struct TrialHit {
    float t, x, y;   // seconds into the fight, where the player was
    char  src;       // 'b' a shot, 'l' a laser, 'p' a part, 'c' its body
    bool  enraged;   // past its phase line (Enemy::phase2_at)
};

// The trial's weapon: the knife in this ore, with this much oil, at this level.
struct TrialGear {
    Material ore;
    int      oil, level;
};

struct TrialStats {
    float    secs   = 0.0f;   // seconds to kill it
    float    p2_at  = -1.0f;  // seconds in when it crossed its phase line (-1: never)
    int      hits   = 0, hits_p1 = 0, hits_p2 = 0;   // frames hurt: shots landing together are one hit
    int      bars   = 0;      // HP bars those hits took (several shots at once take one each)
    int      grazes = 0;
    int      shots  = 0, shots_hit = 0;   // the player's, for accuracy
    TrialGear gear  = {};
    int      by_src[4] = {};  // shot, laser, part, body
    int      rating = 0;      // the player's 1-5, 0 skipped
    bool     quit   = false;  // Esc on the card: end the run after this one
    int      n_log  = 0;
    TrialHit log[TRIAL_MAX_HITS];
};

// ── Player in battle ──────────────────────────────────────────────────────────

struct BattlePlayer {
    float x, y;
    float hp, max_hp;
    float iframes;
    float fire_timer;
    ProjectileProfile weapon;
    bool  focus;   // ctrl held: slow and precise, the sprite drawn see-through
    float dim;     // 0 lit .. 2 darkest: steps down while focused, back up on release
};

// One cancelled bullet flying to the player after the kill, as the item it
// pays (an Item, include/crafting.h).
struct Pickup {
    float x, y, vx, vy;
    bool  active;
    int   item;
};

// ── Battle scene ──────────────────────────────────────────────────────────────

// Being hurt, as a fight shows it: the screen shakes side to side on the 2px
// art grid, dying away, and flashes white then red in hard steps. t is the
// seconds since the hurt. Shared by the fights and the oasis's drowning.
// hurt_shake_begin moves the viewport (keeping the old in *saved) and
// hurt_shake_end puts it back; hurt_flash covers w x h from the top left.
void hurt_shake_begin(SDL_Renderer* ren, float t, SDL_Rect* saved);
void hurt_shake_end(SDL_Renderer* ren, const SDL_Rect* saved);
void hurt_flash(SDL_Renderer* ren, float t, int w, int h);

// A sheet, and in *white the same sheet as a solid white silhouette: what an
// enemy flashes when hit (the fights), and a chaser's mini as its fight starts.
SDL_Texture* load_with_white(SDL_Renderer* ren, const char* path, SDL_Texture** white);

// White encounter flashes, before the battle starts.
constexpr float ACTOR_FLASH_STEP = 0.25f;
constexpr float ACTOR_FLASH_ON = 0.16f;
// The enemy's actual battle-start appearance: alternating horizontal strips.
constexpr float ACTOR_APPEAR_T = 0.6f;
void draw_actor_appearance(SDL_Renderer* ren, SDL_Texture* texture,
                           const SDL_Rect& src, const SDL_Rect& dst,
                           float progress, bool mirror = false);

// The fade up from black and down to black, in seconds. Doors and stairs on
// the map fade by the same clock (main.cpp).
static const float BATTLE_FADE_T = 0.4f;

// What a pack's wins have paid so far: handed from one fight of the queue to
// the next, so the last one shows them all in one speech box.
struct BattleSpoils {
    int exp = 0, levels = 0;
    int won[INVENTORY_ITEM_CAPACITY] = {};
};

class BattleScene {
public:
    // chained: the next fight of a pack. No fade in -- the player glides from
    // (from_x, from_y), where the last fight left them, back to the start,
    // while the new enemy drops in from the top.
    BattleScene(Player* player, int enemy_id,
                bool chained = false, float from_x = 0.0f, float from_y = 0.0f);

    // Make this fight a difficulty trial (before the intro ends): the knife in
    // gear, the enemy also draining over drain_secs.
    void  set_trial(float drain_secs, const TrialGear& gear);
    bool  is_trial() const { return _trial; }
    const TrialStats& trial() const { return _ts; }

    // More of the pack waits after this fight: a win ends without fading out,
    // VICTORY or the rewards -- those wait for the last fight.
    void  set_more_after(bool more) { _more_after = more; }
    // The pack's spoils before this fight (carry_spoils), and with its win (spoils).
    void  carry_spoils(const BattleSpoils& s) { _spoils = s; }
    const BattleSpoils& spoils() const { return _spoils; }
    float player_x() const { return _bp.x; }

    // What the top HUD shows during a fight. hud_enemy is null once it's beaten.
    float hud_hp()      const { return _bp.hp; }
    float hud_max_hp()  const { return _bp.max_hp; }
    float hud_stamina() const;   // 0..1, the weapon's cooldown refilling
    // Poisoned: the save's own status, or (a trial) this fight's.
    bool  hud_poisoned() const { return _trial ? _trial_poisoned : _player_ref->poisoned != 0; }
    // Test mode only: the keys that cheat (R: drop the enemy to its next stage).
    static inline bool debug_keys = false;
    static inline bool real_gear = false;  // --raft: test keys, but fights use the save's arsenal, not the tier knife
    float hud_swap_t()   const { return _swap_t; }    // seconds since the weapon was swapped
    void  sync_weapon();                               // after the TAB menu: fire as the equipped weapon
    // EXP earned this fight so far, not yet paid: the top bar adds it to the
    // player's so the score climbs live. Paid (and any level-up applied) only
    // on the win, so afterwards this is 0.
    int   hud_exp()      const { return _phase == BATTLE_PHASE_VICTORY ? 0 : _hits + _grazes; }
    float hud_hit_t()    const { return _hit_t; }     // seconds since the player was last hit
    // Bombs (X): how many are left this fight, and seconds since X was
    // pressed with none (the count flashes red).
    int   hud_bombs()     const { return _bombs; }
    // The enemy's name over its health bar: in the intro it's not known yet -- "???".
    const char* hud_enemy_name() const { return _intro ? "???" : _enemy->name(); }
    float hud_no_bomb_t() const { return _no_bomb_t; }
    // The intro's version of a fight (--intro): 3 bars of health, no bombs.
    void  set_intro();
    bool  is_intro() const { return _intro; }
    int   hud_hit_bars() const { return _hit_bars; }  // how many bars that hit took
    const Enemy* hud_enemy() const { return _gone() ? nullptr : _enemy; }
    // The Escape Charm, used from the TAB menu mid-fight: the fight ends with
    // no winner. False when it can't (not fighting, the intro, a trial).
    bool  request_escape();
    bool  can_escape() const { return _phase == BATTLE_PHASE_FIGHTING && !_intro && !_trial; }
    // Ended by the charm (not the clock): a dungeon puts the player back
    // inside its entrance.
    // Seconds left on the clock while fighting; -1 with no clock (the intro, a trial).
    float hud_time_left() const { return _time_limit > 0.0f && _phase == BATTLE_PHASE_FIGHTING ? (_fight_t < _time_limit ? _time_limit - _fight_t : 0.0f) : -1.0f; }
    bool  escaped_by_charm() const { return _phase == BATTLE_PHASE_ESCAPED && !_timed_out; }
    float player_y() const { return _bp.y; }
    // A textbox goes near the top, where it covers least of the dodging --
    // unless the player is up there, when it mirrors to the bottom.
    bool  textbox_low() const { return _bp.y < ARENA_H * 0.5f; }
    ~BattleScene();

    void update(const Input* in, float dt);
    void draw(SDL_Renderer* ren, SDL_Texture* player_sprite) const;

    BattlePhase get_phase() const { return _phase; }
    int   enemy_id() const { return _enemy_id; }
    // Won, and the pack's last: the victory theme plays, on through the fade to the map.
    bool  victory_music() const { return _phase == BATTLE_PHASE_VICTORY && !_more_after; }
    // True once the end panel is confirmed and the fade to black has played.
    bool is_done() const { return _done; }

private:
    BattlePhase  _phase;
    // The enemy is out of the fight: beaten, a trial's end, or got away.
    bool         _gone() const { return _phase == BATTLE_PHASE_VICTORY || _phase == BATTLE_PHASE_TRIAL_END || _phase == BATTLE_PHASE_ESCAPED; }
    float        _time_limit = BATTLE_TIME_LIMIT; // 0: no clock (the intro, a trial)
    bool         _timed_out  = false;             // ESCAPED by the clock, not the charm
    void         _escape(bool timed_out);
    BattlePlayer _bp;
    Enemy*       _enemy;
    Player*      _player_ref;
    WeaponType   _weapon_type;
    Bullet       _player_bullets[MAX_PLAYER_BULLETS];
    Bullet       _enemy_bullets[MAX_ENEMY_BULLETS];
    Pickup       _pickups[MAX_ENEMY_BULLETS];
    int          _enemy_id;
    float        _t        = 0.0f;   // seconds into the current phase
    bool         _confirmed = false; // end panel dismissed
    float        _outro_t  = 0.0f;   // seconds into the fade to black
    bool         _chained  = false;
    float        _from_x   = 0.0f, _from_y = 0.0f;
    bool         _more_after = false;
    bool         _done     = false;
    float        _hit_t    = 99.0f;  // seconds since the player was last hit
    float        _swap_t   = 99.0f;  // seconds since the weapon was swapped
    int          _bombs     = 0;      // bombs to hand: the save's ITEM_BOMB, or a debug/trial fight's own
    float        _bomb_t    = 99.0f;  // seconds since a bomb went off (its flash)
    float        _no_bomb_t = 99.0f;  // seconds since X was pressed with none
    float        _bomb_x = 0.0f, _bomb_y = 0.0f;   // where it went off
    float        _bomb_reach = 0.0f;  // the ring's last radius: past the arena's farthest corner
    bool         _bomb_hit = true;    // the ring has reached the enemy (its damage dealt)
    float        _bomb_r() const;     // the ring's radius now
    static void  _draw_hit_mark(SDL_Renderer* ren, int cx, int cy);   // the hitbox marker, the bomb ring's mark too
    float        _anim_ms    = 0.0f;   // the enemy's idle-animation clock, run at Enemy::anim_speed
    int          _idle_frame = -1;   // the enemy's idle frame last update, to catch frame 2 starting
    float        _fire_iv    = 0.0f; // the enemy's fire interval last update, to catch a speed-up
    int          _hit_bars = 0;      // bars that hit took
    float        _glue_t = 0.0f;     // > 0: glued by a glue shot, this many s more (BulletSpawn::glue)
    float        _gust_t = -1.0f;    // >= 0: blown by a gust (Enemy::take_gust) this long; -1 none
    float        _gust_dx = 0.0f, _gust_dy = 0.0f;
    bool         _trial    = false;  // a difficulty trial (set_trial)
    float        _trial_secs = TRIAL_DRAIN_SECS;
    bool         _trial_poisoned = false;   // a trial's poison: its own HP drains, never the save's
    float        _trial_poison_t = 0.0f;
    bool         _intro      = false;  // set_intro: health locked to INTRO_BARS whatever the save holds
    bool         _silhouette = false;  // set_intro: the enemy drawn near-black, the intro's hand
    bool         _fixed_gear = false;  // fights with _trial_weapon, not the arsenal: a trial, or any debug fight (the tier's knife)
    Weapon       _trial_weapon = {};   // the knife a trial fights with, in place of the arsenal's
    int          _trial_level  = 1;
    TrialStats   _ts;
    // What the win paid, by Item, for the victory panel.
    int          _won[INVENTORY_ITEM_CAPACITY]    = {};
    // The score -- EXP is hits + grazes + the defeat bonus, paid on the win.
    int          _hits       = 0;   // the player's shots that landed
    int          _grazes     = 0;   // enemy shots that passed close without hitting
    int          _exp_gain   = 0;   // what the win paid
    int          _levels     = 0;   // levels that gained
    BattleSpoils _spoils;           // the pack's so far, this win's added on it
    bool         _enraged_seen = false;   // the enemy's phase line crossed: SFX_ENRAGE, once
    int          _picked       = 0;       // pickups collected this win: each rings a step higher
    bool         _won_new[INVENTORY_ITEM_CAPACITY] = {};   // which of them the player had never held before
    // The win in the speech box, the chest's way: the EXP, a line per item
    // (its icon in _reward_icons, by line), a level-up. Typed out after VICTORY.
    char         _reward_text[512] = "";   // a whole pack's spoils
    int          _reward_icons[INVENTORY_ITEM_CAPACITY] = {};
    int          _reward_n  = 0;
    int          _dlg_part  = 0;
    float        _dlg_t     = 0.0f;
    mutable SpeechState _dlg_state = SPEECH_TYPING;   // draw_speech sets it as it draws
    // The item icons, for the pickups (assets/items.png); loaded on first draw.
    mutable SDL_Texture* _item_icons       = nullptr;
    mutable bool         _item_icons_tried = false;
    // The enemy's sprite sheet, loaded on the first draw (the scene has no
    // renderer before then); null when the enemy has no sprite yet.
    mutable SDL_Texture* _sheet       = nullptr;
    mutable bool         _sheet_tried = false;
    mutable SDL_Texture* _flap        = nullptr;   // wing-flap sheet, if the enemy has one
    mutable SDL_Texture* _alt         = nullptr;   // alternate idle sheet, if the enemy has one
    mutable SDL_Texture* _log         = nullptr;   // its log bullet sprite, if it throws logs
    mutable SDL_Texture* _parts       = nullptr;   // its own pieces drawn over it (Enemy::parts), if it has any
    mutable SDL_Texture* _spawner_tex = nullptr;   // its spawners' sheet (Enemy::spawners), if it has any
    void _draw_spawners(SDL_Renderer* ren) const;
    mutable SDL_Texture* _marks       = nullptr;   // its ground-mark sprites (footprints), if it leaves any
    // The same sheets as solid white silhouettes, for the hit flash.
    mutable SDL_Texture* _sheet_white = nullptr;
    mutable SDL_Texture* _flap_white  = nullptr;
    mutable SDL_Texture* _alt_white   = nullptr;
    // The player's bullets, one cell per weapon and ore (art/battle/
    // gen_shots.py); loaded on the first draw like the enemy's.
    mutable SDL_Texture* _bullets       = nullptr;
    mutable bool         _bullets_tried = false;
    // The same sheet ordered-dithered to 12/16, 8/16 and 4/16 of its pixels:
    // the steps a shot fades through as it leaves the arena.
    mutable SDL_Texture* _bullets_fade[3] = {};
    // A shot's hitbox: its sprite's opaque bounds, in screen pixels about the
    // bullet's centre, before it is turned to _shot_angle(). Measured from the
    // sheet in the constructor; +-radius when the sheet is missing.
    float        _shot_x0, _shot_y0, _shot_x1, _shot_y1;
    float        _shot_reach;   // furthest the box reaches from the centre, any turn
    // Hitbox radius: ENEMY_R until the sheet loads, then sized to the sprite.
    mutable float        _hit_r       = (float)ENEMY_R;
    // Seconds left of the enemy's white hit flash. Only a look: unlike the
    // player's iframes it never stops the next shot landing.
    float        _enemy_flash = 0.0f;
    float        _flash_gap   = 0.0f;   // seconds until another hit may flash it
    float        _pierce_wait = 0.0f;   // seconds until a piercing shot may strike again

    void _draw_enemy(SDL_Renderer* ren) const;

    void _update_movement(const Input* in, float dt);
    void _update_player_fire(const Input* in, float dt);
    void _update_enemy(float dt);
    void _move_bullets(float dt);
    void _check_collisions();
    void _equip(WeaponType w);   // set up firing for w: profile, upgrades, shot hitbox
    void _cycle(int dir);        // next (+1) or previous (-1) owned weapon
    double _shot_angle(const Bullet& bl) const;   // degrees, as drawn
    void   _draw_shots(SDL_Renderer* ren, bool behind) const;   // the enemy's shots: those behind it, or those over it
    // A solid enemy (Enemy::solid): its idle sheet's opaque pixels, read once,
    // and the walk that keeps the player off them.
    mutable Uint8* _solid = nullptr;                // 1 where the sheet is opaque
    mutable int    _solid_w = 0, _solid_h = 0;
    mutable bool   _solid_tried = false;
    bool   _blocked(float px, float py) const;      // would the player stand on the enemy there?
    void   _walk(float nx, float ny);               // move the player there: kept in the arena, and off a solid enemy
    // A sprite-shaped hitbox (Enemy::sprite_hitbox): the frame last drawn, and
    // each of its sheets' opaque pixels, read once.
    mutable SDL_Rect _drawn_src{}, _drawn_dst{};
    mutable int      _drawn_sheet = -1;             // 0 the idle sheet, 1 flap, 2 alt; -1 not drawn yet
    mutable bool     _drawn_mirror = false;
    mutable Uint8*   _mask[3] = {};
    mutable int      _mask_w[3] = {}, _mask_h[3] = {};
    mutable bool     _mask_tried[3] = {};
    bool   _on_sprite(float x, float y, float r) const;   // is (x, y), or a point r round it, on the drawn sprite?
    // The movement rule: where the enemy is shown (_mv_x, _mv_y) follows
    // where its own code puts it (_mv_ix, _mv_iy), sideways no faster than
    // g_move_rule's budget allows (_mv_budget), slowed through any beats (_mv_t).
    float  _fight_t = 0.0f;   // s of fighting so far: the body doesn't hurt for the first CONTACT_GRACE
    float  _mv_x = 0.0f, _mv_y = 0.0f, _mv_ix = 0.0f, _mv_iy = 0.0f, _mv_t = 0.0f, _mv_budget = 0.0f;
    bool   _mv_init = false;
    void   _apply_move_rule(float dt);
    bool   _enemy_hidden() const;   // a ghost faded out, or off the arena: nothing tracks it
    float  _shot_scale(const Bullet& bl) const;   // size against the sprite, as drawn
    float  _shot_edge_gap(const Bullet& bl) const; // centre to the edge it is heading for
    void _win();
    void _update_pickups(float dt);
    float _darkness() const;  // 1 = black: the fade in and the fade out
    float _chain_in() const;  // 0..1 progress of a chained intro; 1 otherwise
    void _spawn_player_bullet(float angle);
    void _spawn_enemy_bullet(const BulletSpawn& bs);
    void _spawn_bullet_at(float ox, float oy, const BulletSpawn& bs);

    static void _fill_rect(SDL_Renderer* ren, int x, int y, int w, int h,
                            Uint8 r, Uint8 g, Uint8 b, Uint8 a);
    static void _draw_rect_outline(SDL_Renderer* ren, int x, int y, int w, int h,
                                    Uint8 r, Uint8 g, Uint8 b);
};

// An enemy's idle sheet and its layout (src/battle.cpp ENEMY_SHEETS), for the
// story's boss sites drawn on the map. Null for an enemy without one.
const char* enemy_sheet_info(int id, int* frames, bool* rows);

#endif
