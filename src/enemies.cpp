#include "enemy.h"
#include "battle.h"   // ARENA_W/H/TOP: Grand'Goule's breath reaches the edge
#include <math.h>

static const float PI  = 3.14159265f;
static const float TAU = 6.28318530f;

// ── RNG ───────────────────────────────────────────────────────────────────────

static unsigned int s_erng = 0xDEADBEEFu;

void seed_enemy_rng(unsigned int seed) { s_erng ^= seed; }

static float ernd() {
    s_erng = s_erng * 1664525u + 1013904223u;
    return (float)(s_erng >> 16) / 65536.0f;
}

// ── Helpers ───────────────────────────────────────────────────────────────────

static BulletSpawn mk(float angle, float speed, float radius, float damage) {
    return { cosf(angle)*speed, sinf(angle)*speed, radius, damage, false };
}

// A SCRATCH out of (cx, cy) along `a`: four parallel claw streaks 7 px
// apart, three shots long, flying together at `speed`, curving at `curve`
// rad/s (0 = straight). 12 shots.
static int scratch_shots(float cx, float cy, float a, float speed, float curve, BulletSpawn out[]) {
    float ux = cosf(a), uy = sinf(a), vx = -uy, vy = ux;
    int n = 0;
    for (int c = 0; c < 4; c++)
        for (int k = 0; k < 3; k++) {
            float side = (c - 1.5f) * 7.0f, back = k * 7.0f;
            BulletSpawn b = mk(a, speed, 2.5f, 5.0f);
            b.from = true; b.ox = cx + vx * side - ux * back; b.oy = cy + vy * side - uy * back;
            b.orbit_w = curve;
            out[n++] = b;
        }
    return n;
}

// A SHAPE: shots at (sx[i], sy[i]) round its middle, all leaving one point
// (ox, oy) and easing out to their places in form_t s, the whole shape
// turning at `spin` and flying along `a` at `speed`. m shots.
static int shape_shots(float ox, float oy, float a, float speed, float spin, float form_t,
                       const float* sx, const float* sy, int m, BulletSpawn out[]) {
    for (int i = 0; i < m; i++) {
        float r = hypotf(sx[i], sy[i]), v0 = 2.0f * r / form_t;
        BulletSpawn b = mk(atan2f(sy[i], sx[i]) + a, v0, 3.0f, 5.0f);
        b.from = true; b.ox = ox; b.oy = oy;
        b.accel = -v0 / form_t; b.min_speed = 0.5f;
        b.orbit_w = spin; b.orbit_vx = cosf(a) * speed; b.orbit_vy = sinf(a) * speed;
        out[i] = b;
    }
    return m;
}

// A facing as its index in the sheets' order: D DR R UR U UL L DL -- for a
// table of a part's spot in each view.
static int face8(int f) {
    return f == FACE_DOWN ? 0 : f == FACE_DOWN_RIGHT ? 1 : f == FACE_RIGHT ? 2 : f == FACE_UP_RIGHT ? 3
         : f == FACE_UP ? 4 : f == FACE_UP_LEFT ? 5 : f == FACE_LEFT ? 6 : 7;
}

// A part's spot on screen from its table of art px in each view of a BIG
// 98x65 sheet (drawn 2x about its middle), for an enemy at (ex, ey).
static void part_at(float ex, float ey, const float tx[8], const float ty[8], int facing, float* ox, float* oy) {
    int d = face8(facing);
    *ox = ex + (tx[d] - 49.0f) * 2.0f; *oy = ey + (ty[d] - 32.5f) * 2.0f;
}

// The same for a small 20 px wide sheet, fh tall (the starters): the part in
// the view facing the player, and every bullet of a volley leaving from it.
static void small_part_at(float ex, float ey, const float tx[8], const float ty[8], float fh,
                          float px, float py, float* ox, float* oy) {
    int d = face8(facing_toward(px - ex, py - ey));
    *ox = ex + (tx[d] + 0.5f - 10.0f) * 2.0f; *oy = ey + (ty[d] + 0.5f - fh * 0.5f) * 2.0f;
}
static int from_part(BulletSpawn out[], int n, float ox, float oy) {
    for (int i = 0; i < n; i++) { out[i].from = true; out[i].ox = ox; out[i].oy = oy; }
    return n;
}
// Every shot of a volley made POISON (BulletSpawn::poison): a hit poisons.
static int poisoned(BulletSpawn out[], int n) {
    for (int i = 0; i < n; i++) out[i].poison = true;
    return n;
}

// A TRAIL shot: left where its enemy ran, sitting `life` s and fading --
// behind it, harmless once fading (Bes Rap's lunge, the cactus cat's charge).
static BulletSpawn trail_shot(float ox, float oy, float r, float life) {
    BulletSpawn b = mk(0.0f, 0.0f, r, 5.0f);
    b.from = true; b.ox = ox; b.oy = oy;
    b.life = life; b.fade_out = true; b.behind = true;
    return b;
}

// A diamond outline for shape_shots: 16 spots, 4 corners and 3 along each
// side, r tall and 0.7 r wide (the Grootslang's gems, the Nanabolele's scales).
static const int GEM_SPOTS = 16;
static void gem_points(float r, float sx[GEM_SPOTS], float sy[GEM_SPOTS]) {
    const float CX[4] = { 0, r * 0.7f, 0, -r * 0.7f }, CY[4] = { -r, 0, r, 0 };   // taller than wide
    for (int c = 0; c < 4; c++)
        for (int k = 0; k < 4; k++) {
            float f = k / 4.0f;
            sx[c * 4 + k] = CX[c] + (CX[(c + 1) & 3] - CX[c]) * f;
            sy[c * 4 + k] = CY[c] + (CY[(c + 1) & 3] - CY[c]) * f;
        }
}

// Bouncing bullet — blue, reflects off walls, deleted after 3rd bounce.
static BulletSpawn mkb(float angle, float speed, float radius, float damage) {
    return { cosf(angle)*speed, sinf(angle)*speed, radius, damage, true };
}

// Spawner orb — large bright-orange, slow, emits 8-way ring every spawn_interval seconds.
static BulletSpawn mksp(float angle, float speed, float spawn_interval) {
    return { cosf(angle)*speed, sinf(angle)*speed, 9.0f, 2.0f, false, true, spawn_interval };
}

// Homing bullet — white/purple flash, curves toward player, then goes straight.
static BulletSpawn mkh(float angle, float speed, float radius, float damage,
                       float homing_time = 2.0f) {
    BulletSpawn b = mk(angle, speed, radius, damage);
    b.homing       = true;
    b.homing_timer = homing_time;
    return b;
}

// Homing spawner orb — white/orange flash, curves toward player AND emits rings.
static BulletSpawn mkhsp(float angle, float speed, float spawn_interval) {
    BulletSpawn b = mksp(angle, speed, spawn_interval);
    b.homing = true;
    return b;
}

static float aim_at(float ox, float oy, float tx, float ty) {
    return atan2f(ty - oy, tx - ox);
}

// Returns true when the enemy is in its enraged (low-HP) phase.
#define ENRAGED (hp < max_hp * phase2_at())

// ── Grassland enemies (IDs 0–6) ───────────────────────────────────────────────

// Hops across the top of the arena: stands STAND_T, then arcs over HOP_T to a
// new x at least a body-length away, and flags the landing. Shared by the
// hopping hares, whose phase 2s fire off it.
struct Hopper {
    static constexpr float HOME_Y  = 160.0f;
    static constexpr float HOP_T   = 0.5f;   // seconds in the air
    static constexpr float STAND_T = 1.8f;   // seconds between hops
    float hop_t   = -1.0f;   // seconds into a hop; -1 = standing
    float stand_t = 0.0f;
    float x0 = 0.0f, x1 = 0.0f;
    bool  landed  = false;   // touched down; the owner clears it when it fires

    bool airborne() const { return hop_t >= 0.0f; }
    // What a landing throws: a 16-bullet ring, turned at random.
    static int landing_ring(BulletSpawn out[]) {
        float base = ernd() * TAU;
        for (int i = 0; i < 16; i++)
            out[i] = mk(base + i * (TAU / 16.0f), 120.0f, 3.0f, 5.0f);
        return 16;
    }
    void update(float dt, float& x, float& y) {
        if (hop_t >= 0.0f) {
            hop_t += dt;
            float k = hop_t / HOP_T;
            if (k >= 1.0f) { k = 1.0f; hop_t = -1.0f; stand_t = 0.0f; landed = true; }
            x = x0 + (x1 - x0) * k;
            y = HOME_Y - 40.0f * sinf(PI * k);
        } else if ((stand_t += dt) >= STAND_T) {
            hop_t = 0.0f;
            x0 = x;
            do x1 = 140.0f + ernd() * 360.0f; while (fabsf(x1 - x) < 90.0f);
        }
    }
};

// A POUNCE onto the player, then the next one back up top, by turns -- the
// ugjuknarpak's leap, Bes Kotak's sit. One idle loop long (1.3 s): it crouches
// CROUCH_T (shaking, if it's the player it's after), leaps over LEAP_T, and
// stays landed LAND_T. Where it lands follows the player through the crouch
// and is fixed as it leaves the ground. Its owner keeps x, y and decides when
// to start().
struct Pounce {
    enum State { STAND, CROUCH, LEAP, LAND };
    static constexpr float POSE_T = 0.26f;
    static constexpr float CROUCH_T = 2 * POSE_T, LEAP_T = 2 * POSE_T, LAND_T = POSE_T;
    float side, top, bottom;     // where it may land: this far in from the side walls, between these heights
    float reach;                 // the furthest it leaps at the player, px (0 = any distance)
    State state = STAND;
    float t = 0.0f, x0 = 0.0f, y0 = 0.0f, tx = 320.0f, ty = 130.0f;
    bool  at_player = false;
    Pounce(float side_, float top_, float bottom_, float reach_) : side(side_), top(top_), bottom(bottom_), reach(reach_) {}

    bool standing()   const { return state == STAND; }
    bool winding_up() const { return state == CROUCH && at_player; }
    // Its sheet's pose: 0 crouched, 1 off the ground, 2 coming down, 3 landed; -1 standing.
    int  frame()      const { return state == STAND ? -1 : state == CROUCH ? 0 : state == LEAP ? (t < POSE_T ? 1 : 2) : 3; }
    void land_at(float lx, float ly) {
        tx = fminf(fmaxf(lx, side), ARENA_W - side);
        ty = fminf(fmaxf(ly, top), bottom);
    }
    void aim(float px, float py) {
        float dx = px - x0, dy = py - y0, d = hypotf(dx, dy) + 1e-3f, k = reach > 0.0f ? fminf(reach, d) / d : 1.0f;
        land_at(x0 + dx * k, y0 + dy * k);
    }
    void start(float x, float y, float px, float py) {
        state = CROUCH; t = 0.0f; at_player = !at_player;
        x0 = x; y0 = y;
        if (at_player) { aim(px, py); return; }
        float lx = x, ly = y;
        for (int i = 0; i < 12; i++) {                          // back up top, somewhere else
            lx = 90.0f + ernd() * (ARENA_W - 180.0f); ly = ARENA_TOP + 70.0f + ernd() * 50.0f;
            if (hypotf(lx - x, ly - y) > 120.0f && hypotf(lx - px, ly - py) > 160.0f) break;
        }
        land_at(lx, ly);
    }
    // A step. True the moment it lands.
    bool update(float dt, float* x, float* y, float px, float py) {
        t += dt;
        if (state == CROUCH) {
            if (at_player) aim(px, py);
            if (t >= CROUCH_T) { state = LEAP; t = 0.0f; }
        } else if (state == LEAP) {
            float k = fminf(t / LEAP_T, 1.0f), e = k * k * (3.0f - 2.0f * k);
            *x = x0 + (tx - x0) * e; *y = y0 + (ty - y0) * e;
            if (k >= 1.0f) { state = LAND; t = 0.0f; return true; }
        } else if (state == LAND && t >= LAND_T - 0.04f) { state = STAND; t = 0.0f; }   // just before the next loop's frame 0
        return false;
    }
    // What a landing throws: a ring of 32 from (ox, oy) with four gaps of
    // three, turned at random. Nothing with the player within `clear` of it.
    static int landing_ring(float ox, float oy, float px, float py, float clear, float speed, BulletSpawn out[], int max) {
        const int RING = 32, GAPS = 4, GAP_W = 3;
        float a0 = ernd() * TAU;
        if (hypotf(px - ox, py - oy) < clear) return 0;
        int n = 0;
        for (int i = 0; i < RING && n < max; i++) {
            if (i % (RING / GAPS) < GAP_W) continue;
            BulletSpawn b = mk(a0 + i * (TAU / RING), speed, 3.0f, 5.0f);
            b.from = true; b.ox = ox; b.oy = oy;
            out[n++] = b;
        }
        return n;
    }
};

// Winged, antlered hare.
// Phase 1, Antler Fan: 2 or 3 lines of bullets at the player, the count
//   picked at random each volley -- three put one straight at you, two
//   leave the gap there -- so you keep reading it rather than standing still.
// Phase 2 (half HP), Hop & Gust: it hops across the top of the arena; each
//   landing throws a 16-bullet ring, the Wolpertinger's, and while it
//   stands a wing-gust stream sweeps back and forth through the player.
class Skvader : public Enemy {
    Hopper hop;
    float  sweep = 0.0f;
    float  atk_t = -1.0f;    // seconds into the attack pose (one step a fan); -1 = idle
    bool   hopped = false;   // has hopped: its landings get the landing pose
    static constexpr float STEP = 0.26f;   // a pose, STEP_MS

    // 2 or 3 lines at angle a, picked at random: three put one straight at
    // the player, two leave the gap there.
    static int antler_fan(float a, BulletSpawn out[]) {
        int n = ernd() < 0.5f ? 2 : 3;
        for (int i = 0; i < n; i++)
            out[i] = mk(a + (i - (n - 1) * 0.5f) * 0.22f, 170.0f, 2.5f, 5.0f);
        return n;
    }
public:
    Skvader() : Enemy(320, Hopper::HOME_Y, 180, {1.25f,0.75f,1.25f,0.75f,1.0f,1.25f,1.5f}) {}
    bool        free_movement() const override { return ENRAGED; }   // its hops at full speed: held back, it slid on after landing
    const char* name()          const override { return "SKVADER"; }
    float       fire_interval() const override { return ENRAGED ? 0.11f : 0.55f; }
    bool        four_views()    const override { return true; }
    bool        alt_pose()      const override { return atk_t >= 0.0f; }
    // In the air it faces the way it hops; otherwise the player.
    int         move_facing()   const override { return hop.airborne() ? (hop.x1 > hop.x0 ? FACE_RIGHT : FACE_LEFT) : -1; }
    // The hop sheet's four poses: crouch and launch the last two steps
    // before a hop, air through it, land the step after.
    float flap_phase() const override {
        if (!ENRAGED) return -1.0f;
        int p = hop.airborne() ? 2
              : hop.stand_t >= Hopper::STAND_T - STEP ? 1
              : hop.stand_t >= Hopper::STAND_T - 2.0f * STEP ? 0
              : hopped && hop.stand_t < STEP ? 3 : -1;
        return p < 0 ? -1.0f : (p + 0.5f) / 4.0f;
    }
    void update(float dt, float, float) override {
        if (atk_t >= 0.0f && (atk_t += dt) >= STEP) atk_t = -1.0f;
        if (!ENRAGED) return;
        sweep += dt;
        hop.update(dt, x, y);
        if (hop.airborne()) hopped = true;
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        // Its head, where the antlers grow, in each view (D DR R UR U UL L DL)
        // of its 20x21 frame; it shows only D R U L (four_views).
        static const float HX[8] = { 10, 15, 15, 15, 10, 4, 4, 4 };
        static const float HY[8] = {  8,  8,  8,  8,  7, 8, 8, 8 };
        int d = face8(hop.airborne() ? move_facing() : facing_toward4(px - x, py - y));
        float hx = x + (HX[d] + 0.5f - 10.0f) * 2.0f, hy = y + (HY[d] + 0.5f - 10.5f) * 2.0f;
        float a = aim_at(hx,hy,px,py);
        if (!ENRAGED) { atk_t = 0.0f; return from_part(out, antler_fan(a, out), hx, hy); }
        if (hop.airborne()) return 0;   // nothing while airborne
        if (hop.landed) {
            hop.landed = false;
            return from_part(out, Hopper::landing_ring(out), hx, hy);
        }
        out[0] = mk(a + 0.6f * sinf(sweep * 3.0f), 210.0f, 2.5f, 5.0f);
        return from_part(out, 1, hx, hy);
    }
};

// Antlered, winged, fanged hare: the Skvader's harder cousin.
// Phase 1, Antler Fan: a two-speed 5-way fan at the player, nudged half a gap
//   every volley, so standing still is the one thing that doesn't work.
// Phase 2 (half HP), Hop & Gust: it hops across the top of the arena; each
//   landing throws a 16-bullet ring, and while it stands a wing-gust stream
//   sweeps back and forth through the player.
class Wolpertinger : public Enemy {
    Hopper hop;
    float  sweep  = 0.0f;
    int    volley = 0;
    float  atk_t  = -1.0f;   // seconds into the attack pose (one step a volley); -1 = idle
    bool   hopped = false;   // has hopped: its landings get the landing pose
    static constexpr float STEP = 0.26f;   // a pose, STEP_MS
public:
    Wolpertinger() : Enemy(320, Hopper::HOME_Y, 280, {1.25f,0.75f,1.25f,0.75f,1.0f,1.25f,1.5f}) {}
    bool        free_movement() const override { return ENRAGED; }   // its hops at full speed: held back, it slid on after landing
    const char* name()          const override { return "WOLPERTINGER"; }
    float       fire_interval() const override { return ENRAGED ? 0.11f : 0.55f; }
    bool        four_views()    const override { return true; }
    bool        alt_pose()      const override { return atk_t >= 0.0f; }
    // In the air it faces the way it hops; otherwise the player.
    int         move_facing()   const override { return hop.airborne() ? (hop.x1 > hop.x0 ? FACE_RIGHT : FACE_LEFT) : -1; }
    // The hop sheet's four poses: crouch and launch the last two steps
    // before a hop, air through it, land the step after.
    float flap_phase() const override {
        if (!ENRAGED) return -1.0f;
        int p = hop.airborne() ? 2
              : hop.stand_t >= Hopper::STAND_T - STEP ? 1
              : hop.stand_t >= Hopper::STAND_T - 2.0f * STEP ? 0
              : hopped && hop.stand_t < STEP ? 3 : -1;
        return p < 0 ? -1.0f : (p + 0.5f) / 4.0f;
    }
    void update(float dt, float, float) override {
        if (atk_t >= 0.0f && (atk_t += dt) >= STEP) atk_t = -1.0f;
        if (!ENRAGED) return;
        sweep += dt;
        hop.update(dt, x, y);
        if (hop.airborne()) hopped = true;
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        // Its head, under the antlers, in each view (D DR R UR U UL L DL) of
        // its 20x23 frame; it shows only D R U L (four_views).
        static const float HX[8] = { 10, 15, 15, 15, 10, 4, 4, 4 };
        static const float HY[8] = { 10, 11, 11, 11,  9, 11, 11, 11 };
        int d = face8(hop.airborne() ? move_facing() : facing_toward4(px - x, py - y));
        float hx = x + (HX[d] + 0.5f - 10.0f) * 2.0f, hy = y + (HY[d] + 0.5f - 11.5f) * 2.0f;
        float a = aim_at(hx,hy,px,py);
        if (!ENRAGED) {
            atk_t = 0.0f;
            float off = (volley++ & 1) ? 0.11f : 0.0f;
            int n = 0;
            for (int layer = 0; layer < 2; layer++)
                for (int i = -2; i <= 2; i++)
                    out[n++] = mk(a + off + i * 0.22f, layer ? 195.0f : 150.0f, 2.5f, 5.0f);
            return from_part(out, n, hx, hy);
        }
        if (hop.airborne()) return 0;   // nothing while airborne
        if (hop.landed) {
            hop.landed = false;
            return from_part(out, Hopper::landing_ring(out), hx, hy);
        }
        out[0] = mk(a + 0.6f * sinf(sweep * 3.0f), 210.0f, 2.5f, 5.0f);
        return from_part(out, 1, hx, hy);
    }
};

// Lumberjack-lore tree creature, known for its squeak: its attacks are
// sound rings.
// Phase 1, Squeak: an expanding ring with one gap, somewhere within 60
//   degrees of the player -- read the gap, slip through it.
// Phase 2 (half HP), Echo: rings come quicker, each gap 45 degrees on from
//   the last so you weave, and between rings a tight spread of slow acorns
//   punishes waiting in the gap.
class Treesqueak : public Enemy {
    int   volley = 0;
    float atk_t  = -1.0f;  // seconds into the squeak pose; -1 = idle
    float gap    = 0.0f;   // last ring's gap, relative to the aim at the player

    // 24 around, the 4 nearest angle `at` left out.
    static int ring(float at, BulletSpawn out[]) {
        const int N = 24;
        int n = 0;
        for (int i = 0; i < N; i++) {
            float ang = at + (i + 0.5f) * (TAU / N) - PI;   // `at` sits mid-gap at i = N/2
            if (i >= N / 2 - 2 && i < N / 2 + 2) continue;
            out[n++] = mk(ang, 110.0f, 2.5f, 5.0f);
        }
        return n;
    }
public:
    Treesqueak() : Enemy(320, 160, 240, {1.25f,0.75f,1.25f,0.75f,1.0f,1.25f,1.5f}) {}
    const char* name()          const override { return "TREESQUEAK"; }
    float       fire_interval() const override { return ENRAGED ? 0.45f : 1.1f; }
    bool        four_views()    const override { return true; }
    bool        alt_pose()      const override { return atk_t >= 0.0f; }   // the squeak, one step a volley
    void update(float dt, float, float) override {
        if (atk_t >= 0.0f && (atk_t += dt) >= 0.26f) atk_t = -1.0f;
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        // Its mouth, the squeak, in each view (D DR R UR U UL L DL) of its
        // 20x23 frame; from behind, the top of its head. Only D R U L show.
        static const float MX[8] = { 10, 15, 15, 15, 10, 4, 4, 4 };
        static const float MY[8] = {  8,  8,  8,  8,  6, 8, 8, 8 };
        int d = face8(facing_toward4(px - x, py - y));
        float mx = x + (MX[d] + 0.5f - 10.0f) * 2.0f, my = y + (MY[d] + 0.5f - 11.5f) * 2.0f;
        float a = aim_at(mx,my,px,py);
        atk_t = 0.0f;
        if (!ENRAGED) {
            gap = (ernd() * 2.0f - 1.0f) * (PI / 3.0f);
            return from_part(out, ring(a + gap, out), mx, my);
        }
        if (volley++ % 2 == 0) {
            // Next gap 45 degrees on, either way, kept within reach.
            gap += ernd() < 0.5f ? PI / 4.0f : -PI / 4.0f;
            if (gap >  PI / 3.0f) gap -= PI / 2.0f;
            if (gap < -PI / 3.0f) gap += PI / 2.0f;
            return from_part(out, ring(a + gap, out), mx, my);
        }
        for (int i = 0; i < 3; i++)
            out[i] = mk(a + (i - 1) * 0.12f, 140.0f, 4.0f, 5.0f);
        return from_part(out, 3, mx, my);
    }
};

// Crested, rooster-like bird.
// Phase 1, Peck: bursts of 4 quick shots down one line, aimed when the burst
//   starts and then locked -- one step aside clears it, if you take it in time.
// Phase 2 (half HP), Peck & Flap: bursts of 5, then a wing beat throws an arc
//   of feathers out to each side, leaving the middle lane -- where the pecks
//   come -- as the only room to move -- and it takes off on that beat, flying
//   to a new perch across the top before the next burst.
class Qique : public Enemy {
    static constexpr float FLY_T = 0.7f;   // seconds in the air; lands before the next burst
    int   shot  = 0;       // shots fired; a cycle is a burst, plus a flap in phase 2
    float lock  = 0.0f;    // this burst's aim
    float fly_t = -1.0f;   // seconds into a flight; -1 = perched
    float fx0 = 0.0f, fy0 = 0.0f, fx1 = 0.0f, fy1 = 0.0f;
    float land_t = -1.0f;  // seconds since touching down, through the landing pose; -1 = not landing
    float atk_t  = -1.0f;  // seconds since its last peck, through the peck pose; -1 = idle
    static constexpr float STEP = 0.26f;   // a pose, STEP_MS

    int cycle() const { return ENRAGED ? 6 : 4; }   // phase 2: 5 pecks + 1 flap
public:
    Qique() : Enemy(320, 160, 360, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    bool        free_movement() const override { return ENRAGED; }   // its flights at full speed: held back, it slid on after landing
    const char* name()          const override { return "QIQUE"; }
    // Quick within a burst, a breath between bursts.
    float fire_interval() const override {
        return shot % cycle() == 0 ? (ENRAGED ? 0.8f : 0.9f) : 0.08f;
    }
    bool  four_views() const override { return true; }
    bool  alt_pose()   const override { return atk_t >= 0.0f; }
    // The flight sheet's three poses: take-off one step, air to touchdown,
    // the landing one step after.
    float flap_phase() const override {
        int p = fly_t >= 0.0f ? (fly_t < STEP ? 0 : 1) : land_t >= 0.0f ? 2 : -1;
        return p < 0 ? -1.0f : (p + 0.5f) / 3.0f;
    }
    // Flying and landing it faces the way it flies.
    int   move_facing() const override { return fly_t >= 0.0f || land_t >= 0.0f ? (fx1 > fx0 ? FACE_RIGHT : FACE_LEFT) : -1; }
    // A flight eases out and in along a raised arc: a flap's lift, a glide down.
    void update(float dt, float, float) override {
        if (atk_t >= 0.0f && (atk_t += dt) >= STEP) atk_t = -1.0f;
        if (land_t >= 0.0f && (land_t += dt) >= STEP) land_t = -1.0f;
        if (fly_t < 0.0f) return;
        fly_t += dt;
        float k = fly_t / FLY_T;
        if (k >= 1.0f) { k = 1.0f; fly_t = -1.0f; land_t = 0.0f; }
        float e = k * k * (3.0f - 2.0f * k);
        x = fx0 + (fx1 - fx0) * e;
        y = fy0 + (fy1 - fy0) * e - 30.0f * sinf(PI * k);
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        int k = shot++ % cycle();
        if (k == 0) lock = a;
        if (ENRAGED && k == 5) {
            // Take off: a short hop to a new perch, 50-180 to either side
            // (turning back at the arena's edges) and up to 40 up or down.
            fly_t = 0.0f;
            fx0 = x; fy0 = y;
            float dx = (50.0f + ernd() * 130.0f) * (ernd() < 0.5f ? -1.0f : 1.0f);
            if (x + dx < 140.0f || x + dx > 500.0f) dx = -dx;
            fx1 = x + dx;
            fy1 = y + (ernd() * 2.0f - 1.0f) * 40.0f;
            if (fy1 < 120.0f) fy1 = 120.0f;
            if (fy1 > 200.0f) fy1 = 200.0f;
            // Flap: 7 feathers each side, centred 1 radian off the aim, so
            // the lane within about 0.6 of it stays open.
            int n = 0;
            for (int side = -1; side <= 1; side += 2)
                for (int i = -3; i <= 3; i++)
                    out[n++] = mk(a + side * 1.0f + i * 0.12f, 150.0f, 2.5f, 5.0f);
            return n;
        }
        atk_t = 0.0f;
        out[0] = mk(lock, 230.0f, 2.5f, 5.0f);
        return 1;
    }
};

// Round, pink, many-legged scuttler. Everything it fires is aimed at the
// player; what changes is where from.
// Phase 1, Scuttle: it scuttles side to side across the top, firing a
//   3-bullet fan at the player every half second, so the angle keeps shifting.
// Phase 2 (half HP), Pinch: it scuttles up and down instead, and every few
//   volleys it stops to pinch: pairs of bullets either side of the player
//   that close in, shot by shot, like a pair of claws -- get out before
//   they meet.
class Lili : public Enemy {
    int   dir   = 1;       // scuttling right/down (1) or left/up (-1)
    int   shot  = 0;       // rain volleys so far
    int   pinch = -1;      // pair of the pinch being fired; -1 = scuttling
    float lock  = 0.0f;    // the pinch's aim, set when it starts
    float run   = 0.0f;    // scuttle clock, for the legs
public:
    Lili() : Enemy(320, 160, 400, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "LILI"; }
    float fire_interval() const override {
        if (pinch >= 0) return 0.1f;
        return ENRAGED ? 0.4f : 0.5f;
    }
    // It only ever faces the way it scuttles: the sheet is drawn down, right, up, left.
    int move_facing() const override { return !ENRAGED ? (dir > 0 ? FACE_RIGHT : FACE_LEFT) : (dir > 0 ? FACE_DOWN : FACE_UP); }
    // The scuttle (legs one way, under it, the other way, under it), a pose a
    // 260 ms step in both phases (their speeds are near alike); braced with its
    // ears in (frame 3) while it pinches.
    int anim_frame() const override { static const int STEP[4] = {0, 1, 2, 1}; return pinch >= 0 ? 3 : STEP[(int)(run / 0.26f) % 4]; }
    void update(float dt, float, float) override {
        if (pinch >= 0) return;   // still while pinching
        run += dt;
        if (!ENRAGED) {           // side to side across the top
            x += dir * 100.0f * dt;
            if (x < 140.0f) { x = 140.0f; dir =  1; }
            if (x > 500.0f) { x = 500.0f; dir = -1; }
        } else {                  // up and down, wherever phase 1 left it
            y += dir * 110.0f * dt;
            if (y <  90.0f) { y =  90.0f; dir =  1; }
            if (y > 250.0f) { y = 250.0f; dir = -1; }
        }
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (pinch < 0 && ENRAGED && ++shot % 6 == 0) { pinch = 0; lock = a; }
        if (pinch >= 0) {
            // 8 pairs, from 0.75 either side of the aim down to 0.05.
            float off = 0.05f + 0.70f * (1.0f - pinch / 7.0f);
            out[0] = mk(lock - off, 200.0f, 2.5f, 5.0f);
            out[1] = mk(lock + off, 200.0f, 2.5f, 5.0f);
            if (++pinch == 8) pinch = -1;
            return 2;
        }
        for (int i = -1; i <= 1; i++)
            out[i + 1] = mk(a + i * 0.25f, 150.0f, 2.5f, 5.0f);
        return 3;
    }
};

// Coiled, crested snake that crows. Venom sprays, its crow is a sound ring.
// Phase 1, Spray & Crow: coiled where it is, it sprays venom at the player
//   -- 5 drops scattered round the aim at mixed speeds, so no two volleys
//   look alike -- and every fourth volley it crows: two rings at once, the
//   outer fast, the inner slow and half a step round, so the gaps of one are
//   covered by the other until they part.
// Phase 2 (half HP), Slither: it uncoils and hunts the player across the
//   arena, turning after them like a snake rather than on the spot; its body
//   hurts to touch (contact_damage), so the player has to keep running, and
//   it still spits a short spray as it comes.
class CrowingCrestedCobra : public Enemy {
    static constexpr float SLITHER_SPEED = 120.0f;   // under the player's walk (160): it can be outrun
    static constexpr float TURN          = 2.2f;     // radians a second it can turn
    float heading = PI / 2.0f;   // the way it slithers
    float t       = 0.0f;        // phase-2 clock: the uncoiling, then the slither's wave
    int   shot    = 0;
    float atk_t   = -1.0f;       // seconds into the hiss pose (one step a volley); -1 = idle
    static constexpr float STEP   = 0.26f;          // a pose, STEP_MS
    static constexpr float UNCOIL = 2.0f * STEP;    // phase 2 opens with it uncoiling, still: a hiss, then its first slither pose

    static int spray(float a, int n, float spread, float lo, float hi, BulletSpawn out[]) {
        for (int i = 0; i < n; i++)
            out[i] = mk(a + (ernd() - 0.5f) * spread, lo + ernd() * (hi - lo), 2.5f, 5.0f);
        return n;
    }
    static int crow_rings(BulletSpawn out[]) {
        float base = ernd() * TAU;
        for (int i = 0; i < 16; i++) out[i]      = mk(base + i * (TAU / 16.0f), 130.0f, 2.5f, 5.0f);
        for (int i = 0; i < 16; i++) out[16 + i] = mk(base + (i + 0.5f) * (TAU / 16.0f), 85.0f, 2.5f, 5.0f);
        return 32;
    }
public:
    CrowingCrestedCobra() : Enemy(320, 150, 440, {1.0f,0.75f,1.0f,1.25f,1.25f,1.5f,1.25f}) {}
    const char* name()           const override { return "CROWING CRESTED COBRA"; }
    float       fire_interval()  const override { return ENRAGED ? 0.9f : 0.6f; }
    bool  four_views() const override { return true; }
    bool  alt_pose()   const override { return atk_t >= 0.0f; }
    // Slithering it faces the way it heads.
    int   move_facing() const override { return ENRAGED && t >= UNCOIL ? facing_toward4(cosf(heading), sinf(heading)) : -1; }
    // The slither sheet (EnemySheet::flap): frame 0 the uncoiling hiss, then
    // the wave's 4 poses, a 260 ms step each.
    float flap_phase() const override {
        if (!ENRAGED) return -1.0f;
        int f = t < STEP ? 0 : t < UNCOIL ? 1 : 1 + (int)((t - UNCOIL) / STEP) % 4;
        return (f + 0.5f) / 5.0f;
    }
    void update(float dt, float px, float py) override {
        if (atk_t >= 0.0f && (atk_t += dt) >= STEP) atk_t = -1.0f;
        if (!ENRAGED) return;     // phase 1: coiled, still
        t += dt;
        if (t < UNCOIL) return;   // uncoiling: still
        // Turn toward the player, no faster than TURN.
        float want = aim_at(x, y, px, py);
        float d = fmodf(want - heading + 3.0f * PI, TAU) - PI;
        float step = TURN * dt;
        heading += d > step ? step : d < -step ? -step : d;
        x += cosf(heading) * SLITHER_SPEED * dt;
        y += sinf(heading) * SLITHER_SPEED * dt;
        // Inside the arena (640x480, the HUD above y 28).
        if (x <  30.0f) x =  30.0f;
        if (x > 610.0f) x = 610.0f;
        if (y <  60.0f) y =  60.0f;
        if (y > 450.0f) y = 450.0f;
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) return spray(a, 3, 0.5f, 150.0f, 210.0f, out);
        atk_t = 0.0f;
        if (++shot % 4 == 0) return crow_rings(out);
        return spray(a, 5, 0.7f, 120.0f, 200.0f, out);
    }
};

// Wakmangganchi Aragondi of the Garo Hills (A Book of Creatures): a boar the
// size of a mountain, with seven heads, each with one eye that shone like
// the full moon and tusks like scimitars; bamboo, grass and a stream grew on
// its back, and it laid the fields waste until the hero Goera killed it.
// BOSS (tier 1, the first the player meets), 1200 HP, moon-gold bullets.
// GIANT sheet (302x166, drawn 2x, one view, eight frames: seven heads
// roaring, their jaws snapping shut in turn -- two on frame 4, three on
// frame 5, two on frame 6 -- drool, rivers running, bamboo swaying). It
// stands a little right and high of the arena's middle (the user: more room
// below it), never moving. Every shot leaves from the part of it that makes
// it (the user): its seven mouths, its seven eyes, the streams on its back.
// Every shot at one pace, SPEED. Three stages, by its HP:
// Stage 1 -- SEVEN MOUTHS (to 66%):
//   Snap  -- each time a head's jaws snap shut (its frame) it spits a fan at
//            the player from that mouth: the bite rolls across the heads,
//            left pair, middle three, right pair, every turn of its cycle.
//   Drool -- its mouths drool all the while: a drip falling straight from
//            each in turn -- seven fixed lanes to learn.
//   Tusks -- every TUSK_EVERY s a low head slashes its scimitar tusks: a
//            curved blade of shots bowed at the player, turning as it flies
//            -- step out past its tip, across the drool lanes.
// Stage 2 -- SEVEN MOONS (66% to 33%): its eyes shine.
//   Crescents -- every MOON_EVERY s the next eye along throws a CRESCENT
//            moon -- an arc of shots, spinning -- at the player.
//   Full moons -- and when the turn has gone round all seven, every eye at
//            once swells a ring: seven full moons spreading into each other,
//            each spinning against its neighbours, half a gap round from
//            them -- a woven flower, passed where the gaps meet.
//   The snapping goes on (thinner fans) and the drool.
// Stage 3 -- THE STREAMS BURST (33% on): the streams on its back flood down
//   both flanks -- from each a fan of streams, in dashes, rolling like water,
//   swinging across the floor; its heads snap faster (the whole beast
//   quickens), the crescents come quicker, the full moons still rise; the
//   drool stops. And the fields are laid waste: each stream in turn flings
//   seeds out over the field that settle, wait, and spring at the player
//   one by one, under the flood.
// All fight long -- THE BITE (the user, 2026-10-10): its two lowest heads
//   guard its sides, and they only jut out at a player PAST THE POINT OF NO
//   RETURN (the user): at the arena's far side on that head's side (within
//   SIDE_W of the wall), level with that head or higher. Go there and that
//   head rears back (WIND_T -- no warning line: the rear is all the notice
//   there is), juts out at you on one stretched length of neck, growing
//   half as big again, and snaps. There is no getting out of it: from the
//   rear to the snap it follows you yourself, wherever you run, as far as
//   its neck will go (REACH). The bite costs a bar and throws you into the
//   bottom corner on that side. Once it has snapped it follows no further:
//   it pulls back to where it sits. It moves FRAME BY FRAME, not smoothly
//   (the user: retro): the rear, the lunge and the pull back are each a few
//   held poses (STEPS to a lunge), on the 2 px art grid, the head's growth
//   stepping with them. Anywhere else in the arena the heads stay put, and
//   the beast itself is SOLID (the user): the player can't walk onto it.
//   Those two
//   heads are not on its sheet: they are its parts
//   (06_wakmangganchi_aragondi_bite.png, cut by
//   art/enemies/06_wakmangganchi_aragondi_follow.py, whose printed homes and
//   cell size are the constants below), drawn at home on the idle's own
//   frame when at rest, so left alone it looks as it always did.
// Made harder after the user's F4 run of 2026-10-31 (3.9 hits/min, below
// SEVERE): every shot quicker (105), drool and tusks more often, longer
// blades, thicker snaps after stage 1.
class WakmangganchiAragondi : public Enemy {
    static constexpr float SPEED = 105.0f, DROOL_EVERY = 0.13f, MOON_EVERY = 0.9f, MOON_EVERY3 = 0.8f, MOON_R = 16.0f, FLOOD_EVERY = 0.09f, CLEAR = 60.0f;
    static constexpr int   HEADS = 7, CRESCENT_N = 9, FULL_N = 10;
    // The scimitar: a curved blade of TUSK_N shots, TUSK_R round, slashed at
    // the player from a low head's tusks and turning as it flies.
    static constexpr float TUSK_EVERY = 1.2f, TUSK_R = 60.0f, TUSK_ARC = 0.7f, TUSK_SPIN = 1.5f;
    static constexpr int   TUSK_N = 11;
    static constexpr float MOON_SPIN = 0.35f;                   // the full moons turn, each against its neighbours
    // The fields laid waste: seeds thrown off the streams settle in the
    // field, wait, and spring at the player one by one.
    static constexpr float SEED_EVERY = 1.5f, SEED_T = 0.7f, SEED_WAIT = 1.2f, SEED_STAGGER = 0.2f, SEED_FAN = 0.9f;
    static constexpr int   SEED_N = 4;
    // Art px of each head's mouth, in the order their jaws snap: the left
    // pair (frame 4), the middle three (frame 5), the right pair (frame 6).
    // Each eye is 21 art px above its mouth.
    static constexpr float MX[HEADS] = {  90.0f,  94.0f, 150.0f, 210.0f, 230.0f,  56.0f, 206.0f };
    static constexpr float MY[HEADS] = {  54.0f, 105.0f, 101.0f,  54.0f,  90.0f,  89.0f, 116.0f };
    float t = 0.0f, drool_t = 0.0f, moon_t = 0.0f, flood_t = 0.0f, tusk_t = 0.0f, seed_t = 0.0f;
    int   drools = 0, moons = 0, flood_k = 0, tusks = 0, seeds = 0;
    // The bite.
    static constexpr int   NECK_W[2] = { 82, 88 };              // each neck's drawing, art px long: its length at full reach, level (art/enemies/06_bite_pose.py)
    static constexpr int   CW = 42, CH = 53;                    // a bite cell; columns 0-7 the idle, 8 mouth wide, 9 shut, 10 a length of neck
    static constexpr float WIND_T = 0.4f, LUNGE_T = 0.15f, BITE_T = 0.1f, BACK_T = 0.35f, REST_T = 0.3f, SHOVE_T = 0.5f, SHOVE_V = 1100.0f;   // SHOVE_T: long enough to cross to the corner from anywhere it can bite
    static constexpr int   STEPS = 3;                           // held poses to a lunge, and to the pull back
    enum { REST, WIND, LUNGE, BITE, BACK };
    static constexpr float SIDE_W = 160.0f, REACH = 340.0f;      // the far sides: this much of the arena at each wall; and how far a neck will go
    struct Biter { int st = REST; float t = 0.0f, cool = 0.0f, tx = 0.0f, ty = 0.0f; };
    Biter bit[2];                                               // the lower-left head, the lower-right
    float shove_t = 0.0f;
    int   shove_side = -1;                                      // which head bit: -1 the left, 1 the right
    float lx = 0.0f, ly = 0.0f;                                 // where the player is (for the throw)
    int   idle_f = 0;                                           // the idle frame showing, for the two heads at rest

    // Art px (302x166, drawn 2x about its middle) -> screen.
    void at(float fx, float fy, float* ox, float* oy) const { *ox = x + (fx - 151.0f) * 2.0f; *oy = y + (fy - 83.0f) * 2.0f; }
    int  stage() const { float f = (float)hp / max_hp; return f > 0.66f ? 1 : f > 0.33f ? 2 : 3; }
    int  phase_lines(float out[], int) const override { out[0] = 0.66f; out[1] = 0.33f; return 2; }
    // A biting head's home: the middle of its cell.
    void home(int h, float* hx, float* hy) const {
        static const float AX[2] = { 76.0f, 182.0f }, AY[2] = { 73.0f, 84.0f };
        at(AX[h] + CW * 0.5f, AY[h] + CH * 0.5f, hx, hy);
    }
    // Where biting head h is now, and how far out (0 at home .. 1 at its target).
    void head_at(int h, float* ox, float* oy, float* out) const {
        const Biter& b = bit[h];
        float hx, hy; home(h, &hx, &hy);
        // Frame by frame: the lunge in STEPS held poses out (1/3, 2/3, all the
        // way), the pull back the same in reverse; the rear in two.
        float k = b.st == LUNGE ? ceilf(fminf(b.t / LUNGE_T, 1.0f) * STEPS) / STEPS
                : b.st == BITE  ? 1.0f
                : b.st == BACK  ? floorf(fmaxf(1.0f - b.t / BACK_T, 0.0f) * STEPS) / STEPS : 0.0f;
        float dx = b.tx - hx, dy = b.ty - hy, d = sqrtf(dx * dx + dy * dy);
        if (b.st == WIND && d > 1.0f) { float back = b.t < 0.1f ? 2.0f : 6.0f; hx -= dx / d * back; hy -= dy / d * back; }   // rearing back
        *ox = floorf((hx + dx * k) * 0.5f) * 2.0f; *oy = floorf((hy + dy * k) * 0.5f) * 2.0f; *out = k;   // on the art grid
    }
    bool biting(int h) const { return (bit[h].st == LUNGE && bit[h].t > LUNGE_T * 0.66f) || bit[h].st == BITE; }
    // The point of no return: the far side of the arena on head h's side,
    // level with that head or higher.
    bool far_corner(int h, float px, float py) const {
        float hx, hy; home(h, &hx, &hy);
        return (h == 0 ? px < SIDE_W : px > ARENA_W - SIDE_W) && py <= hy + CH;   // (its cell is CH art px = 2 CH on screen: hy + CH is its chin)
    }
public:
    WakmangganchiAragondi() : Enemy(356, 159, 1200, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "WAKMANGGANCHI ARAGONDI"; }
    float       fire_interval() const override { return 0.02f; }   // the drool, moons and flood on their own clocks
    float       phase2_at()     const override { return 0.66f; }
    float       anim_speed()    const override { return stage() >= 3 ? 1.35f : 1.0f; }   // quickening: the jaws snap faster
    // One way round always: its sheet's left-facing rows are the mirror image,
    // and the art sits left of the frame's middle, so turning to a player on
    // its left would jump the whole beast ~100 px across and leave every
    // mouth and eye below on the wrong side.
    int         move_facing()   const override { return FACE_DOWN; }
    bool        solid()         const override { return true; }   // the user: between its far corners it is simply in the way
    // Bitten, the player is thrown into the bottom corner on that head's
    // side (the user): the left head's to the far left, the right's to the far right.
    void shove(float* vx, float* vy) const override {
        *vx = *vy = 0.0f;
        if (shove_t <= 0.0f) return;
        float dx = (shove_side < 0 ? 16.0f : ARENA_W - 16.0f) - lx, dy = ARENA_H - 16.0f - ly, d = hypotf(dx, dy);
        if (d > 12.0f) { *vx = dx / d * SHOVE_V; *vy = dy / d * SHOVE_V; }
    }
    void update(float dt, float px, float py) override {
        t += dt; drool_t += dt;
        if (stage() == 1) tusk_t += dt;
        if (stage() >= 2) moon_t += dt;
        if (stage() >= 3) { flood_t += dt; seed_t += dt; }
        if (shove_t > 0.0f) shove_t -= dt;
        lx = px; ly = py;
        for (int h = 0; h < 2; h++) {                           // the two guards
            Biter& b = bit[h];
            b.t += dt;
            if (b.st == REST) {
                b.cool -= dt;
                if (b.cool <= 0.0f && far_corner(h, px, py)) { b.st = WIND; b.t = 0.0f; }   // past the point of no return
            }
            if (b.st == WIND || b.st == LUNGE) {                // on the player themselves, right up to the snap; no further
                float hx, hy; home(h, &hx, &hy);
                float dx = px - hx, dy = py - hy, d = sqrtf(dx * dx + dy * dy), r = d > REACH ? REACH / d : 1.0f;
                b.tx = hx + dx * r; b.ty = hy + dy * r;
            }
            switch (b.st) {
            case REST:  break;
            case WIND:  if (b.t >= WIND_T)  { b.st = LUNGE; b.t = 0.0f; } break;
            case LUNGE: if (b.t >= LUNGE_T) { b.st = BITE;  b.t = 0.0f; } break;
            case BITE:  if (b.t >= BITE_T)  { b.st = BACK;  b.t = 0.0f; } break;
            case BACK:  if (b.t >= BACK_T)  { b.st = REST;  b.t = 0.0f; b.cool = REST_T; } break;
            }
            if (biting(h)) {                                    // it has them: thrown back down the arena
                float ox, oy, k; head_at(h, &ox, &oy, &k);
                if ((px - ox) * (px - ox) + (py - oy) * (py - oy) < 22.0f * 22.0f) { shove_t = SHOVE_T; shove_side = h == 0 ? -1 : 1; }
            }
        }
    }
    int parts(Part out[], int max) const override {
        int n = 0;
        for (int h = 0; h < 2 && n < max; h++) {
            const Biter& b = bit[h];
            float hx, hy, ox, oy, k; head_at(h, &ox, &oy, &k);
            // Its neck grows out of the body: from the flank the head sits on
            // (the right head hangs clear of it, so its root is not its home).
            static const float RX[2] = { 104.0f, 172.0f }, RY[2] = { 98.0f, 104.0f };   // well inside it: the thick end is lost in the body
            at(RX[h], RY[h], &hx, &hy);
            float dx = ox - hx, dy = oy - hy, d = sqrtf(dx * dx + dy * dy);
            if (b.st != REST && d > 8.0f && n < max - 1)        // one length of fur stretched from there out to the head
                out[n++] = { (hx + ox) * 0.5f, (hy + oy) * 0.5f, 0, (2 + h) * CH, NECK_W[h], CH, 1.0f, 0.0f,
                             atan2f(dy, dx) * 180.0f / PI, d, dx < 0.0f };   // its own drawing (under the cells), body end first; flipped going left, so it reads as drawn
            int col = b.st == REST ? idle_f : b.st == BITE || b.st == BACK ? 9 : 8;
            out[n++] = { ox, oy, col * CW, h * CH, CW, CH, 1.0f + 0.5f * k, biting(h) ? 16.0f : 0.0f };
        }
        return n;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0, st = stage();
        if (st < 3 && drool_t >= DROOL_EVERY && n < max) {
            // The drool: a drip straight down from the next mouth along.
            drool_t = 0.0f;
            int h = drools++ % HEADS;
            float mx, my;
            at(MX[h], MY[h] + 4.0f, &mx, &my);
            if (hypotf(mx - px, my - py) >= CLEAR) {
                BulletSpawn b = mk(PI / 2, SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = mx; b.oy = my;
                out[n++] = b;
            }
        }
        if (st >= 2 && moon_t >= (st >= 3 ? MOON_EVERY3 : MOON_EVERY)) {
            moon_t = 0.0f;
            int h = moons++ % HEADS;
            float ex, ey;
            at(MX[h], MY[h] - 21.0f, &ex, &ey);
            if (hypotf(ex - px, ey - py) >= CLEAR && n + CRESCENT_N <= max) {
                // A crescent moon out of that eye: an arc, spinning, at the player.
                static float sx[CRESCENT_N], sy[CRESCENT_N];
                static bool built = false;
                if (!built) {
                    built = true;
                    for (int k = 0; k < CRESCENT_N; k++) { float a = -1.2f + k * 0.3f; sx[k] = cosf(a) * MOON_R; sy[k] = sinf(a) * MOON_R; }
                }
                n += shape_shots(ex, ey, aim_at(ex, ey, px, py), SPEED, (h & 1) ? -3.0f : 3.0f, 0.3f, sx, sy, CRESCENT_N, out + n);
            }
            if (h == HEADS - 1 && n + HEADS * FULL_N <= max) {
                // The turn gone round: seven full moons, a ring from every eye.
                for (int e = 0; e < HEADS; e++) {
                    at(MX[e], MY[e] - 21.0f, &ex, &ey);
                    if (hypotf(ex - px, ey - py) < CLEAR) continue;
                    for (int k = 0; k < FULL_N; k++) {
                        // Each moon spinning against its neighbours, half a gap
                        // round from them: a woven flower, pass where the gaps meet.
                        float a = (k + (e & 1) * 0.5f) * (TAU / FULL_N);
                        BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f);
                        b.orbit_w = (e & 1) ? -MOON_SPIN : MOON_SPIN;
                        b.from = true; b.ox = ex; b.oy = ey;
                        out[n++] = b;
                    }
                }
            }
        }
        if (st == 1 && tusk_t >= TUSK_EVERY && n + TUSK_N <= max) {
            // A scimitar slash from the tusks of one of the low heads in turn:
            // a curved blade, bowed toward the player, turning as it comes --
            // step out past its tip.
            static const int LOW[4] = { 1, 2, 6, 4 };
            tusk_t = 0.0f;
            int h = LOW[tusks++ % 4];
            float mx, my;
            at(MX[h], MY[h] + 6.0f, &mx, &my);
            if (hypotf(mx - px, my - py) >= CLEAR) {
                static float sx[TUSK_N], sy[TUSK_N];
                static bool built = false;
                if (!built) {
                    built = true;
                    for (int k = 0; k < TUSK_N; k++) {
                        float a = -TUSK_ARC + k * (2.0f * TUSK_ARC / (TUSK_N - 1));
                        sx[k] = cosf(a) * TUSK_R - TUSK_R; sy[k] = sinf(a) * TUSK_R;
                    }
                }
                float spin = (tusks & 1) ? TUSK_SPIN : -TUSK_SPIN;
                n += shape_shots(mx, my, aim_at(mx, my, px, py), SPEED, spin, 0.3f, sx, sy, TUSK_N, out + n);
            }
        }
        if (st >= 3 && seed_t >= SEED_EVERY && n + SEED_N <= max) {
            // The fields laid waste: a stream flings seeds out over the field,
            // where they settle, wait, and spring at the player one by one.
            seed_t = 0.0f;
            int side = (seeds++ & 1) ? 1 : -1;
            float rx, ry;
            at(side < 0 ? 84.0f : 201.0f, side < 0 ? 75.0f : 80.0f, &rx, &ry);
            for (int k = 0; k < SEED_N; k++) {
                float a = PI / 2 - side * (0.2f + SEED_FAN * (k + ernd()) / SEED_N);
                float reach = 120.0f + 50.0f * k, v0 = 2.0f * reach / SEED_T;
                BulletSpawn b = mk(a, v0, 3.0f, 5.0f);
                b.orbit_w = 0.0001f;                            // on an orbit, so it travels while it waits
                b.accel = -v0 / SEED_T; b.min_speed = 0.5f;
                b.delay = SEED_T + SEED_WAIT + k * SEED_STAGGER;
                b.launch_speed = SPEED;
                b.from = true; b.ox = rx; b.oy = ry;
                out[n++] = b;
            }
        }
        while (st >= 3 && flood_t >= FLOOD_EVERY && n + 6 <= max) {
            // The streams burst: a fan of three off each flank, in dashes,
            // rolling like water, swinging across the floor.
            flood_t -= FLOOD_EVERY;
            if (flood_k++ % 8 >= 3) continue;
            float swing = 0.3f + 0.45f * sinf((t - flood_t) * 0.9f);
            for (int side = -1; side <= 1; side += 2) {
                float rx, ry;
                at(side < 0 ? 84.0f : 201.0f, side < 0 ? 75.0f : 80.0f, &rx, &ry);   // where each stream runs off its back
                for (int k = -1; k <= 1; k++) {
                    BulletSpawn b = mk(PI / 2 - side * swing + k * 0.34f, SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = rx; b.oy = ry;
                    b.wave = side * 0.3f; b.wave_w = 3.0f;
                    out[n++] = b;
                }
            }
        }
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int max) override {
        // The snap: the heads whose jaws shut on this frame each spit a fan
        // at the player.
        static const int FIRST[3] = { 0, 2, 5 }, COUNT[3] = { 2, 3, 2 };   // frames 4, 5, 6
        idle_f = frame;
        if (frame < 4 || frame > 6) return 0;
        int n = 0, fan = stage() == 1 ? 5 : 4;
        for (int h = FIRST[frame - 4]; h < FIRST[frame - 4] + COUNT[frame - 4]; h++) {
            float mx, my;
            at(MX[h], MY[h], &mx, &my);
            if (hypotf(mx - px, my - py) < CLEAR) continue;
            float a = aim_at(mx, my, px, py);
            for (int k = 0; k < fan && n < max; k++) {
                BulletSpawn b = mk(a + (k - (fan - 1) * 0.5f) * 0.22f, SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = mx; b.oy = my;
                out[n++] = b;
            }
        }
        return n;
    }
};

// ── Forest enemies (IDs 7–13) ─────────────────────────────────────────────────

// Great flying dragon "glowing like an electric fire" (the user).
// Pattern A -- crossing flame sweeps: one stream slows into lingering lanes;
//              sparse sparks in the faster stream ricochet back off the walls.
// Pattern B -- fresh fans of electric sparks home briefly, then commit:
//              change direction late while threading A. Both run in phase 1.
// Phase 2 (half HP, next cycle) adds shedding embers at each breath's end,
// and every other breath chains into LIGHTNING: a mouth-fired beam with two
// wall reflections. All three segments are marked before any hurts. It hovers
// facing the locked path while charging/firing, wings still beating; the next
// breath's A+B overlap the lightning and delayed ember rings (the user:
// harder, using the bullet types). Wider glide, shorter rests, faster sweeps.
class Alber : public Enemy {
    static constexpr float BREATH = 1.6f, REST1 = 0.8f, REST2 = 0.5f;
    static constexpr float CADENCE1 = 0.10f, CADENCE2 = 0.08f, FAN_EVERY = 0.4f;
    static constexpr float GLIDE1 = 120.0f, GLIDE2 = 170.0f, GLIDE_RATE = 0.55f;
    static constexpr float SWEEP = 0.8f, CROSS_GAP = 0.12f, FAN_GAP = 0.38f;
    static constexpr float SLOW = 190.0f, FAST = 240.0f, FAN_SPEED = 185.0f;
    static constexpr float RADIUS = 3.0f, DAMAGE = 5.0f;
    static constexpr float EMBER_SPEED = 120.0f, SHED_EVERY = 0.8f, SHED_SPEED = 100.0f;
    static constexpr int SHED_N = 8, SHED_TIMES = 2, RICOCHET_EVERY = 3;
    static constexpr float FLAME_DECEL = -100.0f, FLAME_FLOOR = 85.0f;
    static constexpr float HOME_T = 1.2f, SPARK_LIFE = 6.0f, CLEAR = 64.0f;
    static constexpr float BEAM_MARK = 0.35f, BEAM_WARN = 0.95f, BEAM_HOT = 0.55f, BEAM_FADE = 0.2f;
    static constexpr float BEAM_WIDTH = 3.5f, EPS = 0.001f;
    static constexpr int BEAM_SEGMENTS = 3, BEAM_EVERY = 2;
    TeleLine beam[BEAM_SEGMENTS] = {};
    float beam_t = -1.0f;
    int beam_face = FACE_DOWN, breaths2 = 0, sparks = 0;
    bool breathing = true, started = false, cycle2 = false, ember_due = false;
    float state_t = 0.0f, glide_t = 0.0f, sweep_t = 0.0f, fan_t = 0.0f;
    float lock = 0.0f, glide_width = GLIDE1;
    int dir = 1, idle_f = 0;

    void at(float fx, float fy, float* ox, float* oy) const {   // art px (72x64, drawn 2x about its middle) -> screen
        *ox = x + (fx - 36.0f) * 2.0f; *oy = y + (fy - 32.0f) * 2.0f;
    }
    // Its mouth as drawn, facing `f` (from behind: the top of its head, the
    // mouth is past it), riding the wingbeat: the body sits RISE rows lower
    // on each frame of it.
    void mouth(int f, float* ox, float* oy) const {
        static const float MX[8] = { 36, 36, 63, 63, 36, 9, 9, 36 },
                           MY[8] = { 20.5f, 20.5f, 18.5f, 18.5f, 8, 18.5f, 18.5f, 20.5f };
        static const float RISE[3] = { 3, 1, 1 };   // the 3-frame wingbeat (old frames 0 2 4)
        int d = face8(f);
        at(MX[d], MY[d] + RISE[idle_f % 3], ox, oy);
    }
    void begin_breath(float px, float py) {
        cycle2 = ENRAGED;
        float mx, my;
        mouth(beam_active() ? beam_face : facing_toward(px - x, py - y), &mx, &my);
        lock = aim_at(mx, my, px, py);
        dir = -dir;
        sweep_t = fan_t = 0.0f;
        started = true;
    }
    bool beam_active() const { return beam_t >= 0.0f; }
    void lightning(float px, float py) {
        float bx, by;
        beam_face = facing_toward(px - x, py - y);
        mouth(beam_face, &bx, &by);
        if (hypotf(px - bx, py - by) < CLEAR) return;
        float a = aim_at(bx, by, px, py), ux = cosf(a), uy = sinf(a);
        // Trace the full path once. Every reflected segment shares its warning
        // and activation time; it never retargets after showing the marks.
        for (int k = 0; k < BEAM_SEGMENTS; ++k) {
            float dx = fabsf(ux) < EPS ? 1.0f / EPS / EPS
                : ((ux > 0.0f ? ARENA_W : 0.0f) - bx) / ux;
            float dy = fabsf(uy) < EPS ? 1.0f / EPS / EPS
                : ((uy > 0.0f ? ARENA_H : 0.0f) - by) / uy;
            float d = fminf(dx, dy);
            float nx = fminf(fmaxf(bx + ux * d, 0.0f), ARENA_W);
            float ny = fminf(fmaxf(by + uy * d, 0.0f), ARENA_H);
            beam[k] = { bx, by, nx, ny };
            if (dx <= dy + EPS) ux = -ux;
            if (dy <= dx + EPS) uy = -uy;
            bx = nx; by = ny;
        }
        beam_t = 0.0f;
    }

public:
    Alber() : Enemy(320, 140, 780, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name() const override { return "ALBER"; }
    float fire_interval() const override { return 1.0f / 60.0f; }
    int move_facing() const override { return beam_active() ? beam_face : -1; }
    int telegraphs(TeleLine out[], int max) const override {
        if (!beam_active()) return 0;
        bool warn = beam_t < BEAM_WARN, hot = !warn && beam_t < BEAM_WARN + BEAM_HOT;
        int n = 0;
        for (; n < BEAM_SEGMENTS && n < max; ++n) {
            out[n] = beam[n];
            out[n].stage = warn ? (beam_t < BEAM_MARK ? 3 : 0) : hot ? 1 : 2;
            out[n].hurt_w = hot ? BEAM_WIDTH : 0.0f;
            out[n].fade = warn || hot ? 0.0f : (beam_t - BEAM_WARN - BEAM_HOT) / BEAM_FADE;
        }
        return n;
    }
    int on_idle_frame(int frame, float, float, BulletSpawn[], int) override { idle_f = frame; return 0; }
    void update(float dt, float px, float py) override {
        if (!started) begin_breath(px, py);
        if (beam_active()) {
            beam_t += dt;
            if (beam_t >= BEAM_WARN + BEAM_HOT + BEAM_FADE) beam_t = -1.0f;
        } else {
            glide_t += dt;
            // Pause the glide while the mouth holds the warned beam's root.
            glide_width = fminf(cycle2 ? GLIDE2 : GLIDE1, glide_width + (GLIDE2 - GLIDE1) * dt);
            x = 320.0f + glide_width * sinf(glide_t * GLIDE_RATE);
        }
        state_t += dt;
        if (breathing) {
            sweep_t -= dt; fan_t -= dt;
            if (state_t >= BREATH) {
                state_t -= BREATH;
                breathing = false;
                ember_due = cycle2;
                if (cycle2 && ++breaths2 % BEAM_EVERY == 0) lightning(px, py);
            }
        } else if (state_t >= (cycle2 ? REST2 : REST1)) {
            state_t -= cycle2 ? REST2 : REST1;
            breathing = true;
            begin_breath(px, py);
        }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        float mx, my;
        mouth(beam_active() ? beam_face : facing_toward(px - x, py - y), &mx, &my);
        float a = aim_at(mx, my, px, py);
        int n = 0;
        auto emit = [&](BulletSpawn b) {
            if (n >= max || hypotf(px - mx, py - my) < CLEAR) return;
            b.from = true; b.ox = mx; b.oy = my;
            out[n++] = b;
        };
        if (ember_due) {
            BulletSpawn b = mk(a, EMBER_SPEED, RADIUS, DAMAGE);
            b.shed_first = b.shed_every = SHED_EVERY;
            b.shed_times = SHED_TIMES; b.shed_n = SHED_N;
            b.shed_spread = TAU * (SHED_N - 1.0f) / SHED_N;
            b.shed_speed = SHED_SPEED;
            emit(b);
            ember_due = false;
        }
        if (!breathing) return n;
        if (sweep_t <= 0.0f) {
            sweep_t += cycle2 ? CADENCE2 : CADENCE1;
            float offset = dir * SWEEP * (2.0f * state_t / BREATH - 1.0f);
            BulletSpawn flame = mk(lock + offset, SLOW, RADIUS, DAMAGE);
            flame.accel = FLAME_DECEL; flame.min_speed = FLAME_FLOOR;
            emit(flame);
            if (fabsf(2.0f * offset) >= CROSS_GAP) {
                BulletSpawn spark = mk(lock - offset, FAST, RADIUS, DAMAGE);
                spark.bouncing = ++sparks % RICOCHET_EVERY == 0;
                spark.life = SPARK_LIFE; spark.fade_out = true;
                emit(spark);
            }
        }
        if (fan_t <= 0.0f) {
            fan_t += FAN_EVERY;
            for (int i = -1; i <= 1; ++i) {
                BulletSpawn spark = mk(a + i * FAN_GAP, FAN_SPEED, RADIUS, DAMAGE);
                spark.homing = true; spark.homing_timer = HOME_T;
                emit(spark);
            }
        }
        return n;
    }
};

// White deer with flowering boughs on its antlers. MEDIUM tier, 520 HP.
// Redone (the user, 2026-11-06): "first phase gallops across screen either
// moving fast or slow, second phase volleys out massive shots before going
// to next position and doing it again". Four views; it faces the way it runs
// and, standing, the player.
// Phase 1, the Gallop: it runs from one side of the arena to the other at a
//   new height each time, every run at random FAST or SLOW, with a short
//   stand between, where it turns to the player and throws an aimed fan of 5.
//   Fast run -- a TRAIL of petals behind it: each sits PETAL_WAIT s, then
//               flies at the player, so a barrage comes off the whole track
//               in the order it was laid.
//   Slow run -- its antlers' BLOSSOM SHOWER: petals shed upward that arc
//               over and home down onto the player. The easy run to hit it.
// Phase 2 (two-thirds HP), the Volley: it stands, rears (the alt pose: the
//   warning step) and throws its old BLOOM (the user: "the previously
//   existing flower patterns") -- whole blossoms of bullets, a five-petal
//   rose outline round a ring of a centre, opening as they drift at the
//   player, each turned a new way, two a throw either side of the player --
//   one throw a volley; it stands still a good while either side of it
//   (STAND2_T before, HOLD2_T after -- the user wanted it longer); then
//   gallops -- always FAST in this phase (the user:
//   no slow runs here) and quiet -- to a new spot, and does it again. Pick a
//   gap between petals and thread it.
// The battle's movement rule leaves it alone: its slow runs and its stands
// are the openings.
class Snawfus : public Enemy {
    enum State { STAND, RUN, VOLLEY };
    static constexpr float FAST = 300.0f, SLOW = 110.0f, STAND_T = 0.6f;
    static constexpr float STAND2_T = 0.6f, HOLD2_T = 1.0f;   // phase 2: s still before rearing, and after the throw (the user: longer)
    static constexpr float PETAL_EVERY = 0.12f, PETAL_WAIT = 0.7f, PETAL_LAUNCH = 150.0f;
    static constexpr float SHOWER_EVERY = 0.9f;
    static constexpr float STEP = 0.26f;
    State state = STAND;
    float t = 0.0f, run_t = 0.0f, drop_t = 0.0f, shower_t = 0.0f;
    float vx = 0.0f, vy = 0.0f, tx = 320.0f, ty = 160.0f;
    bool  fast = true;
    bool  fan_due = false, petal_due = false, shower_due = false;
    bool  bloom_due = false;                 // a throw of the volley is due
    bool  volleyed  = false;                 // standing after a volley (phase 2), before it runs on
    int   thrown = 0;

    float phase2_at() const override { return 0.66f; }
    bool  volleying() const { return hp < max_hp * phase2_at(); }

    // A blossom (the old attack, kept as it was): every bullet leaves at once
    // with a speed set by a five-lobed rose, r = |sin(2.5 t)|, so together
    // they hold a flower's shape and it grows as it flies; all share a drift
    // toward the player, so the whole flower travels at them while it opens.
    static int bloom(float aim, BulletSpawn out[]) {
        const int   OUTLINE = 40, CENTRE = 8;
        const float DRIFT   = 85.0f;
        float turn = ernd() * TAU;
        float dx = cosf(aim) * DRIFT, dy = sinf(aim) * DRIFT;
        int n = 0;
        for (int i = 0; i < OUTLINE; i++) {
            float t = i * (TAU / OUTLINE);
            float spd = 25.0f + 75.0f * fabsf(sinf(2.5f * t));
            BulletSpawn b = mk(t + turn, spd, 2.5f, 5.0f);
            b.vx += dx; b.vy += dy;
            out[n++] = b;
        }
        for (int i = 0; i < CENTRE; i++) {
            BulletSpawn b = mk(turn + i * (TAU / CENTRE), 14.0f, 2.5f, 5.0f);
            b.vx += dx; b.vy += dy;
            out[n++] = b;
        }
        return n;
    }

    void run_to(float x1, float y1, bool quick) {
        tx = x1; ty = y1; fast = quick;
        float d = hypotf(tx - x, ty - y), sp = fast ? FAST : SLOW;
        vx = d > 1.0f ? (tx - x) / d * sp : 0.0f; vy = d > 1.0f ? (ty - y) / d * sp : 0.0f;
        state = RUN; run_t = 0.0f; drop_t = 0.0f; shower_t = SHOWER_EVERY * 0.5f;
    }
    void next_run() {
        if (volleying()) {                   // a new spot 150-300 px off, up in the arena
            float bx = x, by = y, best = -1.0f;
            for (int k = 0; k < 6; k++) {
                float a = ernd() * TAU, d = 150.0f + ernd() * 150.0f;
                float cx = fminf(fmaxf(x + cosf(a) * d, 80.0f), ARENA_W - 80.0f);
                float cy = fminf(fmaxf(y + sinf(a) * d, 100.0f), 260.0f);
                float got = hypotf(cx - x, cy - y);
                if (got > best) { best = got; bx = cx; by = cy; }
                if (got >= 140.0f) break;
            }
            run_to(bx, by, true);            // phase 2: every run fast (the user)
            return;
        }
        float side = x < ARENA_W * 0.5f ? 1.0f : -1.0f;   // across, to the far side, at a new height
        run_to(side > 0.0f ? ARENA_W - 70.0f : 70.0f, 100.0f + ernd() * 160.0f, ernd() < 0.5f);
    }
public:
    Snawfus() : Enemy(320, 160, 520, {1.0f,1.0f,1.0f,1.25f,1.25f,1.25f,1.25f}) {}
    const char* name()          const override { return "SNAWFUS"; }
    bool  four_views()    const override { return true; }
    int   move_facing()   const override { return state == RUN ? facing_toward4(vx, vy) : -1; }   // running: its way; standing: the player
    float flap_phase()    const override { return state == RUN ? fmodf(run_t / 1.04f, 1.0f) : -1.0f; }   // the gallop, 260 ms a pose (every battle sprite, the user 2026-11-18)
    bool  alt_pose()      const override { return state == VOLLEY; }   // reared, throwing: four steps, held through the volley
    bool  free_movement() const override { return true; }
    float fire_interval() const override { return 0.05f; }   // all of it on its own clocks, below
    void update(float dt, float, float) override {
        t += dt;
        switch (state) {
        case STAND:
            if (volleyed) {                          // phase 2: still a while after the throw, then off
                if (t >= HOLD2_T) { t = 0.0f; volleyed = false; next_run(); }
                break;
            }
            if (t >= (volleying() ? STAND2_T : STAND_T)) {
                t = 0.0f;
                if (volleying()) { state = VOLLEY; thrown = 0; }   // rear up: the warning step
                else next_run();
            }
            break;
        case RUN: {
            run_t += dt;
            if (volleying() && !fast) run_to(tx, ty, true);   // phase 2 began mid-run: no slow gallops there
            float d = hypotf(tx - x, ty - y), st = (fast ? FAST : SLOW) * dt;
            if (d <= st) {
                x = tx; y = ty; state = STAND; t = 0.0f;
                if (!volleying()) fan_due = true;    // turns to the player: the fan
                break;
            }
            x += vx * dt; y += vy * dt;
            if (volleying()) break;                  // phase 2's runs are quiet
            if (fast) { if ((drop_t += dt) >= PETAL_EVERY) { drop_t = 0.0f; petal_due = true; } }
            else if ((shower_t += dt) >= SHOWER_EVERY) { shower_t = 0.0f; shower_due = true; }
            break;
        }
        case VOLLEY: {
            int k = (int)(t / STEP);                 // step 0 the rear; the throw on step 1, the pose held to the end
            if (k == 1 && thrown < k) { thrown = k; bloom_due = true; }
            if (t >= 4.0f * STEP) { t = 0.0f; state = STAND; volleyed = true; }   // down again, and it holds
            break;
        }
        }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        float a = aim_at(x, y, px, py);
        if (fan_due && n + 5 <= max) {               // the stand: an aimed fan
            fan_due = false;
            for (int i = -2; i <= 2; i++) out[n++] = mk(a + i * 0.2f, 170.0f, 2.5f, 5.0f);
        }
        if (petal_due && n + 1 <= max) {             // the trail: a petal that waits, then flies at them
            petal_due = false;
            BulletSpawn b = mk(0.0f, 0.0f, 2.5f, 5.0f);
            b.delay = PETAL_WAIT; b.launch_speed = PETAL_LAUNCH;
            b.launch_off = (ernd() * 2.0f - 1.0f) * 0.12f;
            out[n++] = b;
        }
        if (shower_due && n + 6 <= max) {            // the antlers shed upward, homing down
            shower_due = false;
            for (int i = 0; i < 6; i++)
                out[n++] = mkh(-PI / 2.0f + (i - 2.5f) * 0.3f, 115.0f, 2.5f, 5.0f, 1.4f);
        }
        if (bloom_due && n + 96 <= max) {            // two blossoms, either side of the player: between them is the way
            bloom_due = false;
            n += bloom(a - 0.3f, out + n);
            n += bloom(a + 0.3f, out + n);
        }
        return n;
    }
};

// Snake's head, leopard's body, hart's legs: the beast hunted forever and
// never caught.
// Phases swapped (the user, 2026-11-06: "switch phase 1 and 2, during phase 2
// when it walks slow it shoots phase 1 volleys instead of trail"):
// Phase 1, Leopard Coat: it stands in the middle and throws its own spots --
//   clumps of bullets, solid spots and hollow rosettes like the ones on its
//   coat, scattered across a wide arc and each holding its shape as it
//   flies, so the screen fills with a leopard print to pick a way through.
// Phase 2 (half HP), The Chase: it runs all over the arena, leg after straight
//   leg (the whole screen, not just the top), each leg at random a GALLOP or
//   a slow WALK.
//   Its only bullet, both phases, is the coat's CLUSTER (the user): 5
//   bullets, a solid spot or a hollow rosette, holding its shape.
//   Dash   -- at the player, on all fours (the user), past them to one
//             side, leaving a LINE of clusters on its track; each waits a
//             second, then launches -- at the player or curving in from
//             either side -- and HOMES on them for a while (the user: like
//             Snawfus's petals), then flies straight on.
//   Walk   -- no trail: the clusters SPRAY out from it on the move, a ring
//             of them all round it (the user: the full 360, not just at
//             the player).
//   And every time a run ends or its pace changes -- each leg's end, and
//   the start of the phase -- that 360 ring bursts out as well (the user).
//   Before each dash it stops WIND_T s, facing the player and shaking (the
//   user, 2026-12-12: the tell every charge shares), and aims as that ends.
// Made harder after the user's F4 run of 2026-10-31 (never hit, feel 1): hoofprints
// more often and faster; eleven spots a throw, thrown quicker.
// Again on 2026-11-01 (still never hit, rated 1, the player on the floor): every third
// hoofprint flies at the player, the others a step either side of them --
// a sidestep no longer clears the barrage; the spots fly faster.
class QuestingBeast : public Enemy {
    static constexpr float HOME_X = 320.0f, HOME_Y = 140.0f;
    // Phase 2 (the user: "the galloping be the whole screen not just the top
    // area"; then "when dashing it should go towards player"): leg after leg,
    // a short shaking stop before each DASH (gallop): it aims at where the
    // player stands as it sets off and charges past them, DASH_SIDE to one
    // side, on DASH_OVER beyond
    // -- it never touches (no contact damage). A WALK goes anywhere in the
    // arena, at least LEG_MIN, on a line kept CLEAR of the player. No print
    // is dropped within PRINT_CLEAR of them, so the barrage can't start
    // point-blank.
    static constexpr float GALLOP = 220.0f, LEG_MIN = 220.0f, CLEAR = 110.0f, PRINT_CLEAR = 90.0f;
    static constexpr float DASH_SIDE = 70.0f, DASH_OVER = 140.0f;   // a dash passes this far beside the player, and runs on this far past
    float vx = GALLOP, vy = 0.0f;   // phase 2: its run, for the facing
    float tx = 520.0f, ty = HOME_Y; // phase 2: the end of this leg
    float px_ = 320.0f, py_ = 400.0f;
    static constexpr float WIND_T = 0.35f;
    float wind = 0.0f;              // phase 2: s left of the shaking stop before a dash
    // Phase 2's legs: each a gallop (the trail) or a walk (the volleys).
    static constexpr float WALK = 80.0f, SPOT_CLEAR = 120.0f;
    static constexpr float SPOT_EVERY = 1.3f;                            // walking: a volley this often
    static constexpr float PRINT_EVERY = 0.2f, CLUSTER_WAIT = 1.0f, CLUSTER_LAUNCH = 130.0f;   // dashing: a cluster every PRINT_EVERY s (~44 px apart)
    static constexpr float CLUSTER_HOME = 1.2f;   // s a dash cluster homes after it launches, then flies straight (the user: like Snawfus)
    bool  running = false, walking = false;
    bool  print_due = false, spots_due = false;
    bool  burst_due = false;   // phase 2: the 360 burst, at every run's end / change of pace
    float print_t = 0.0f, spot_t = 0.0f;
    int   clusters = 0;   // dash clusters laid, rosette and solid in turn
    int   prints = 0;    // phase 2: hoofprints left, for which way each flies
    float run = 0.0f;    // phase 2: the run clock, for the gallop and walk poses
    float atk_t = -1.0f; // phase 1: seconds into the spot-throw pose; -1 = idle

    // How near the leg from here to (ex, ey) passes the player.
    float pass_gap(float ex, float ey) const {
        float dx = ex - x, dy = ey - y, l2 = dx * dx + dy * dy;
        float k = l2 > 0.0f ? fminf(fmaxf(((px_ - x) * dx + (py_ - y) * dy) / l2, 0.0f), 1.0f) : 0.0f;
        return hypotf(x + dx * k - px_, y + dy * k - py_);
    }
    // At the player (the user): past them, a step to one side.
    void aim_dash() {
        float dx = px_ - x, dy = py_ - y, d = hypotf(dx, dy);
        float ux = d > 1.0f ? dx / d : 0.0f, uy = d > 1.0f ? dy / d : 1.0f;
        float side = ernd() < 0.5f ? -DASH_SIDE : DASH_SIDE;
        tx = fminf(fmaxf(px_ + ux * DASH_OVER - uy * side, 60.0f), ARENA_W - 60.0f);
        ty = fminf(fmaxf(py_ + uy * DASH_OVER + ux * side, ARENA_TOP + 50.0f), ARENA_H - 50.0f);
    }
    void next_leg() {
        walking = ernd() < 0.5f;                       // at random, a slow walk
        spot_t = SPOT_EVERY - 0.5f; print_t = 0.0f;   // a walk's first volley half a second in
        if (!walking) { wind = WIND_T; return; }       // a DASH: the stop first, aimed as it ends (aim_dash)
        float best = -1.0f, bx = HOME_X, by = HOME_Y;
        for (int k = 0; k < 16; k++) {                 // anywhere in the arena, far enough, clear of the player
            float cx = 90.0f + ernd() * (ARENA_W - 180.0f);
            float cy = ARENA_TOP + 70.0f + ernd() * (ARENA_H - ARENA_TOP - 140.0f);
            if (hypotf(cx - x, cy - y) < LEG_MIN) continue;
            float g = pass_gap(cx, cy);
            if (g > best) { best = g; bx = cx; by = cy; }
            if (g >= CLEAR) break;
        }
        if (best < 0.0f) { bx = ARENA_W - x; by = y; }   // (nowhere far enough: across)
        tx = bx; ty = by;
    }

    static BulletSpawn hoofprint(float wait, float speed, float off) {
        BulletSpawn b = mk(0.0f, 0.0f, 2.5f, 5.0f);
        b.delay = wait; b.launch_speed = speed; b.launch_off = off;
        return b;
    }

    // One spot: 5 bullets sharing a velocity, each nudged a little off it, so
    // the clump flies together and opens slowly. A rosette is a ring of 5
    // round an empty middle; a solid spot is a centre and 4 round it.
    // The coat's volley: 11 spots across +-1.3 of the aim, each a little off
    // its slot and at its own speed, every other one a rosette.
    int volley(float px, float py, BulletSpawn out[]) const {
        float a = aim_at(x, y, px, py);
        int n = 0;
        for (int i = 0; i < 11; i++) {
            float ang = a + (i - 5) * 0.26f + (ernd() - 0.5f) * 0.16f;
            n += spot(ang, 110.0f + ernd() * 60.0f, i % 2 == 0, out + n);
        }
        return n;
    }
    // Walking (phase 2), the spray goes out all round it (the user): RING
    // clusters evenly round 360, each a little off its slot and at its own
    // speed, the ring turned anew each throw, every other one a rosette.
    int ring_volley(BulletSpawn out[]) const {
        const int RING = 12;
        float turn = ernd() * TAU;
        int n = 0;
        for (int i = 0; i < RING; i++) {
            float ang = turn + i * (TAU / RING) + (ernd() - 0.5f) * 0.16f;
            n += spot(ang, 110.0f + ernd() * 60.0f, i % 2 == 0, out + n);
        }
        return n;
    }
    static int spot(float ang, float speed, bool rosette, BulletSpawn out[]) {
        const float SPREAD = 9.0f;   // px/s each bullet drifts from the clump's centre
        float vx = cosf(ang) * speed, vy = sinf(ang) * speed, turn = ernd() * TAU;
        for (int i = 0; i < 5; i++) {
            BulletSpawn b = mk(0.0f, 0.0f, 2.5f, 5.0f);
            float r = (rosette || i > 0) ? SPREAD : 0.0f;
            float k = turn + i * (TAU / (rosette ? 5 : 4));
            b.vx = vx + cosf(k) * r;
            b.vy = vy + sinf(k) * r;
            out[i] = b;
        }
        return 5;
    }
public:
    QuestingBeast() : Enemy(HOME_X, HOME_Y, 560, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "QUESTING BEAST"; }
    bool        free_movement() const override { return ENRAGED; }   // its dashes at full speed
    bool        winding_up()    const override { return ENRAGED && wind > 0.0f; }
    // Phase 1 throws on the interval; phase 2 runs its own clocks (below).
    float       fire_interval() const override { return ENRAGED ? 0.05f : 1.05f; }
    // The flap sheet holds 8 poses a view: 0-3 the gallop (130 ms a pose),
    // 4-7 the walk (260 ms a pose). Standing (phase 1): its idle, the braced
    // shake (alt) a step each throw; walking it keeps the walk.
    bool  four_views()  const override { return true; }
    float flap_phase()  const override {
        if (!ENRAGED) return -1.0f;
        int f = walking ? 4 + (int)(run / 0.26f) % 4 : (int)(run / 0.26f) % 4;   // 260 ms a pose, dash or walk
        return (f + 0.5f) / 8.0f;
    }
    int   move_facing() const override { return ENRAGED ? facing_toward4(vx, vy) : -1; }   // its way, moving (dash or walk: the same walk, 130 / 260 ms); the player, standing
    bool  alt_pose()    const override { return !ENRAGED && atk_t >= 0.0f; }
    void update(float dt, float px, float py) override {
        px_ = px; py_ = py;
        if (atk_t >= 0.0f && (atk_t += dt) >= 0.26f) atk_t = -1.0f;
        if (!ENRAGED) return;                            // phase 1: it stands in the middle
        if (!running) { running = true; next_leg(); burst_due = true; }   // phase 2 begins: off it goes, with a burst
        if (wind > 0.0f) {                               // stopped before a dash, shaking, facing them
            vx = px - x; vy = py - y;
            if ((wind -= dt) <= 0.0f) aim_dash();
            return;
        }
        run += dt;
        float speed = walking ? WALK : GALLOP;
        float dx = tx - x, dy = ty - y, d = hypotf(dx, dy), st = speed * dt;
        if (d <= st) { x = tx; y = ty; next_leg(); burst_due = true; return; }   // a run ends, a new pace: the burst (the user)
        vx = dx / d * speed; vy = dy / d * speed;        // steered at the leg's end each step
        x += dx / d * st; y += dy / d * st;
        if (walking) { if ((spot_t += dt) >= SPOT_EVERY) { spot_t = 0.0f; spots_due = true; } }
        else if ((print_t += dt) >= PRINT_EVERY) { print_t = 0.0f; print_due = true; }
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        if (ENRAGED) {
            if (burst_due && hypotf(x - px, y - py) >= PRINT_CLEAR) { burst_due = false; return ring_volley(out); }   // every stop or change of pace: the ring (held while right by them)
            if (print_due) {                             // dashing: a cluster on its track -- at the player, then a step either side
                print_due = false;
                if (hypotf(x - px, y - py) < PRINT_CLEAR) return 0;   // not right by them
                static const float OFF[3] = { 0.0f, -0.6f, 0.6f };   // at them, then curving in from either side
                return cluster_print(clusters++ % 2 == 0, OFF[prints++ % 3], out);
            }
            if (!spots_due) return 0;                    // walking: the coat's volley sprays out
            if (hypotf(x - px, y - py) < SPOT_CLEAR) return 0;   // (held while it is near them)
            spots_due = false;
            return ring_volley(out);                     // out all round it, not just at the player (the user)
        }
        atk_t = 0.0f;                                    // standing: the braced shake as it throws
        return volley(px, py, out);
    }
    // Its only bullet is the coat's cluster (the user). Dashing, the line it
    // leaves on its track is made of them: a spot's 5 bullets laid in its
    // shape -- a rosette, then a solid spot -- that wait like a hoofprint,
    // then launch (off the line to the player by `off`) and home together,
    // the clump closing up a little as each of its shots turns in.
    int cluster_print(bool rosette, float off, BulletSpawn out[]) const {
        const float R = 7.0f;                            // px from the clump's middle
        float turn = ernd() * TAU;
        for (int i = 0; i < 5; i++) {
            float r = (rosette || i > 0) ? R : 0.0f, k = turn + i * (TAU / (rosette ? 5 : 4));
            BulletSpawn b = hoofprint(CLUSTER_WAIT, CLUSTER_LAUNCH, off);
            b.homing = true; b.homing_timer = CLUSTER_HOME;     // homing once it launches, like Snawfus's petals
            b.from = true; b.ox = x + cosf(k) * r; b.oy = y + sinf(k) * r;
            out[i] = b;
        }
        return 5;
    }

};

// The dragon of Poitiers -- its name is "the great gullet". It breathes
// fire out and gulps it back.
// Phase 1, Gulp: on the frame its idle shows the breath (Enemy::breathe), a
//   ring of fireballs bursts from its mouth, each slowing to a stop just
//   short of the screen's edge along its own line (or halfway, for every
//   other one) and sucked back into the gullet -- dodge it going out, and
//   again coming home. Between breaths it spits fire at the player, a shot
//   every quarter second, each easing off as it comes (spit()).
// Phase 2 (two-thirds HP), Gluttony: the breath never stops. Two arms of
//   fire wheel round from its mouth without pause, every fireball out to the
//   screen's edge and back -- about 164 in the air at once -- while it sprays
//   a stream of fire straight at the player; and every ~2.4 s it gulps: a
//   ring of 24 out to every edge, the floor too, and back (every ~1.6 s).
// Made harder after the user's F4 run of 2026-10-31 (0 hits, feel 1, an
// ELITE): phase 1's ring is 32; phase 2's gulp reaches the bottom strip,
// which its wheel leaves alone. Again on 2026-11-01 (1.8 hits/min): phase 1
// spits threes, every spit eases only to 120, and the gulp -- 24 now --
// comes every ~1.6 s.
class GrandGoule : public Enemy {
    float wheel = 0.0f;   // phase 2: the breath's turning angle
    int   tick  = 0;      // phase 2: volleys, to spray every other one
    int   gulps = 0;      // phase 2: volleys, to gulp a ring every GULP_EVERY
    static constexpr int GULP_EVERY = 36;
    int   pose  = 0;      // the idle frame showing, for where its shots leave

    // Where shots leave, its beak tip or gullet in each idle pose: sheet pixels on its 98x65
    // frame, drawn 2x about the frame's middle. The ring and phase 2's breath come from the
    // gullet of pose 2, the beak gaping.
    void mouth(int p, float* ox, float* oy) const {
        static const float MX[3] = { 41.0f, 31.0f, 38.0f }, MY[3] = { 38.0f, 25.0f, 31.0f };
        *ox = x + (MX[p] - 49.0f) * 2.0f;
        *oy = y + (MY[p] - 32.5f) * 2.0f;
    }

    // Its gluttony starts early: phase 2 from two-thirds health, not half.
    float phase2_at() const override { return 0.66f; }
    bool gluttony() const { return hp < max_hp * phase2_at(); }

    // A shot at the player that leaves fast and eases off as it comes, so it
    // arrives slower: 260 down to 120.
    static BulletSpawn spit(float ang) {
        BulletSpawn b = mk(ang, 260.0f, 3.0f, 5.0f);
        b.accel = -220.0f; b.min_speed = 120.0f;
        return b;
    }

    // One boomerang fireball at `ang`: leaves at a speed set by `share`, and
    // slows to a stop that share of the way to the arena's edge along its
    // line -- no lower than `floor` (default the arena's bottom edge) --
    // then comes back to be swallowed.
    BulletSpawn fireball(float ang, float share, float floor = ARENA_H - 14.0f) const {
        const float MARGIN = 14.0f;
        float mx, my;
        mouth(2, &mx, &my);      // the gaping gullet
        float cx = cosf(ang), cy = sinf(ang), reach = 1e9f;
        if (cx > 0.0f) reach = fminf(reach, (ARENA_W - MARGIN - mx) / cx);
        if (cx < 0.0f) reach = fminf(reach, (MARGIN - mx) / cx);
        if (cy > 0.0f) reach = fminf(reach, (floor - my) / cy);
        if (cy < 0.0f) reach = fminf(reach, (ARENA_TOP + MARGIN - my) / cy);
        reach *= share;
        float speed = 140.0f + 160.0f * share;   // the far ones leave fastest
        BulletSpawn b = mk(ang, speed, 3.0f, 5.0f);
        b.accel = -speed * speed / (2.0f * fmaxf(reach, 20.0f));   // stops after `reach`
        b.from = true; b.ox = mx; b.oy = my;
        return b;
    }
    // A spit from wherever its mouth is on the pose showing.
    BulletSpawn spit_now(float ang) const {
        BulletSpawn b = spit(ang);
        b.from = true;
        mouth(gluttony() ? 2 : pose, &b.ox, &b.oy);
        return b;
    }
public:
    GrandGoule() : Enemy(320, 160, 820, {1.0f,0.75f,1.0f,1.25f,1.25f,1.5f,1.25f}) {}
    const char* name()          const override { return "GRAND'GOULE"; }
    // Phase 2 holds the gape: its breath never stops, so its beak never shuts.
    int anim_frame() const override { return gluttony() ? 2 : -1; }
    int on_idle_frame(int frame, float, float, BulletSpawn[], int) override { pose = frame; return 0; }
    // Phase 2 fires without pause; phase 1 spits a shot at the player every
    // quarter second, its rings coming through breathe().
    float       fire_interval() const override { return gluttony() ? 0.044f : 0.25f; }
    // Phase 1's ring: 24 round, turned at random, the even ones to the edge
    // and the odd halfway.
    int breathe(float, float, BulletSpawn out[], int) override {
        if (gluttony()) return 0;   // phase 2's breath is the constant wheel
        float turn = ernd() * TAU;
        for (int i = 0; i < 32; i++)
            out[i] = fireball(turn + i * (TAU / 32), i % 2 == 0 ? 1.0f : 0.5f);
        return 32;
    }
    // Phase 2: every 0.044 s two fireballs from opposite arms of the wheel,
    // out to the edge -- 3.6 s there and back on average, so about 164 in
    // the air -- and
    // every other volley a spray shot at the player, scattered a little and
    // at mixed speeds, so it reads as a hose of fire.
    int fire(float px, float py, BulletSpawn out[], int) override {
        if (!gluttony()) {   // phase 1: a spit of three at the player, scattered a little
            float a = aim_at(x,y,px,py) + (ernd() - 0.5f) * 0.2f;
            for (int i = 0; i < 3; i++) out[i] = spit_now(a + (i - 1) * 0.16f);
            return 3;
        }
        wheel += 0.18f;   // a full turn every 1.5 s
        // Fair play: the wheel's fireballs stop and turn back above y 330,
        // not in the bottom strip where the player moves -- there they would
        // all pause and reverse on top of the player, under the spray
        // (feedback_bullet_fairness). Below it, only the spray reaches.
        const float WHEEL_FLOOR = 330.0f;
        int n = 0;
        out[n++] = fireball(wheel, 1.0f, WHEEL_FLOOR);
        out[n++] = fireball(wheel + PI, 1.0f, WHEEL_FLOOR);
        // Every GULP_EVERY volleys (~2.4 s) the gullet heaves a whole ring
        // out to the edges, the floor too, and swallows it back: the one thing
        // that reaches the bottom strip besides the spray. Alternate shots stop
        // halfway, so it comes as two rings to pass, out and home.
        if (++gulps % GULP_EVERY == 0) {
            float turn = ernd() * TAU;
            for (int i = 0; i < 24; i++) out[n++] = fireball(turn + i * (TAU / 24), i % 2 == 0 ? 1.0f : 0.55f);
        }
        if (tick++ % 2 == 0)
            out[n++] = spit_now(aim_at(x,y,px,py) + (ernd() - 0.5f) * 0.4f);
        return n;
    }
};

// Goat-bodied man-eater with a human face, eyes under its arms, and a cry
// like a baby's -- its idle opens its mouth wide on frame 2, and that is
// when it wails (Enemy::breathe).
// Phase 1, Evil Eye: every cry throws an eye made of bullets -- an almond of
//   lids round an iris ring and a pupil -- that grows out from the flank
//   eye where it stands, opening wider until it passes the walls. Slip in
//   where the lids part and out past the iris.
//   Between cries the eye under its arm watches: every 0.9 s a shot at the
//   player.
// Phase 2 (half HP), Eyes Abroad (the user: "no dashing during 2nd phase,
//   have two eye balls come from the body and to the left and right of the
//   monster ... spawners ... the player cant target them"): its eyes leave
//   it -- the body stands, eyes shut (the alt sheet), still shooting from
//   the eye's spot -- and two EYEBALLS squeeze
//   out of the flank eye and settle to its left and right, bobbing, for the
//   rest of the fight. Shmup turrets (Enemy::spawners): shots pass through
//   them, touching one costs a bar. Each eyeball takes a turn at each role,
//   swapping every ROLE_T s:
//     Spinner -- a ring of 6 every 0.52 s, each turned a step on: rings
//                that wind into a slow spiral. Turn with the gaps.
//     Gazer   -- a tight stream of 3 at the player every 1.04 s. Sidestep.
//   And the cry's eye of bullets no longer comes from the body: on each cry
//   BOTH eyeballs throw it, each grown out from its own middle (the user).
class Paoxiao : public Enemy {
    static constexpr float HOME_X = 320.0f, HOME_Y = 150.0f;
    static constexpr float EYE_BURST = 2.5f;   // the eye opens this many times its base pace (the user: a big jump)
    // The flank eye's opening on screen -- its middle, measured per view and
    // per frame on the installed sheets (playtest/briefs/_eye_table_11.txt:
    // the eye moves between frames; the left view is measured, not the
    // right's mirrored), the 56x52 frame drawn 2x about its middle. The cry
    // is always idle frame 2 (the eye-shut alt sheet keeps the layout).
    // Views: down, right, left, up (its back: no eye drawn).
    // The flank eye is one drawn eye stamped at one spot a view (the user: the
    // same shape, size and look in all four; art/enemies/anim/11_paoxiao/build.py
    // EYE_AT), so every idle frame of a view has it in the same place.
    static constexpr float EYE_IDLE[4][5][2] = {
        { {33.0f,26.5f}, {33.0f,26.5f}, {33.0f,26.5f}, {33.0f,26.5f}, {33.0f,26.5f} },   // down (moved forward, the user)
        { {27.5f,27.0f}, {27.5f,27.0f}, {27.5f,27.0f}, {27.5f,27.0f}, {27.5f,27.0f} },   // right
        { {27.5f,27.0f}, {27.5f,27.0f}, {27.5f,27.0f}, {27.5f,27.0f}, {27.5f,27.0f} },   // left (the right mirrored)
        { {27.5f,27.0f}, {27.5f,27.0f}, {27.5f,27.0f}, {27.5f,27.0f}, {27.5f,27.0f} },   // up (on its back)
    };
    int   idle_f = 0;                      // the idle frame on screen (on_idle_frame)
    float px_ = 320.0f, py_ = 400.0f;      // the player, for the view

    // Phase 2's eyeballs (spawners).
    static constexpr float SHOT_EVERY = 0.9f;                       // the body's eye shot
    static constexpr float EMERGE_T = 0.8f, HOVER_X = 82.0f, HOVER_DY = 6.0f, BOB = 6.0f;   // out to its sides; bobbing
    static constexpr float FIRE_FROM = 1.0f, ROLE_T = 5.2f, SPIN_EVERY = 0.52f, GAZE_EVERY = 1.04f;
    static constexpr float EYEBALL_R = 12.0f, CLEAR = 60.0f;        // touch radius (its squinting ~36x20 px eyeball, drawn 2x); no volley with the player this near
    struct Eyeball { float x = 0, y = 0, x0 = 0, y0 = 0, age = 0, flash = -1.0f, next = 0, turn = 0; };
    Eyeball balls[2];
    bool  out_ = false;                    // phase 2: the eyeballs are out
    float t2 = 0.0f, shot_t = 0.0f;        // s into phase 2; to the body's next eye shot
    bool  shot_due = false;

    void eye(float px, float py, int frame, float* ex, float* ey) const {
        int f = facing_toward4(px - x, py - y);
        int v = f == FACE_DOWN ? 0 : f == FACE_RIGHT ? 1 : f == FACE_LEFT ? 2 : 3;
        const float* e = EYE_IDLE[v][frame >= 0 && frame < 5 ? frame : 0];
        *ex = x + (e[0] + 0.5f - 28.0f) * 2.0f;
        *ey = y + (e[1] + 0.5f - 26.0f) * 2.0f;
    }
    // An eyeball's frame: 0-1 squeezing out (a step each), 2-5 the hover
    // loop, 6 the flash a step each volley.
    static int ball_frame(const Eyeball& b) {
        if (b.age < 0.26f) return 0;
        if (b.age < 0.52f) return 1;
        if (b.flash >= 0.0f) return 6;
        return 2 + (int)((b.age - 0.52f) / 0.26f) % 4;
    }
    int role(int i) const { return ((int)(t2 / ROLE_T) + i) % 2; }   // 0 spinner, 1 gazer
public:
    Paoxiao() : Enemy(HOME_X, HOME_Y, 640, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "PAOXIAO"; }
    // Phase 1: the eye shot on the interval. Phase 2: its own clocks (the
    // body's shot and the eyeballs' volleys).
    float       fire_interval() const override { return ENRAGED ? 0.05f : SHOT_EVERY; }
    bool  four_views()  const override { return true; }
    int   move_facing() const override { return ENRAGED ? FACE_DOWN : -1; }   // phase 2 always faces forward (the user)
    bool  alt_pose()    const override { return ENRAGED; }      // phase 2: its eyes have left it
    float flap_phase()  const override { return -1.0f; }        // no sprint, no warning any more
    int   spawners(Spawner out_s[], int max) const override {
        if (!out_ || !is_alive()) return 0;
        int n = 0;
        for (int i = 0; i < 2 && n < max; i++)
            out_s[n++] = { balls[i].x, balls[i].y, ball_frame(balls[i]), EYEBALL_R };
        return n;
    }
    void update(float dt, float px, float py) override {
        px_ = px; py_ = py;
        if (!ENRAGED) return;
        if (!out_) {                                  // phase 2 begins: out of the flank eye they come
            out_ = true;
            float ex, ey;
            eye(px, py, idle_f, &ex, &ey);
            for (int i = 0; i < 2; i++) {
                balls[i] = Eyeball();
                balls[i].x = balls[i].x0 = ex; balls[i].y = balls[i].y0 = ey;
                balls[i].next = FIRE_FROM + i * 0.26f;
                balls[i].turn = ernd() * TAU;
            }
        }
        t2 += dt;
        if ((shot_t += dt) >= SHOT_EVERY) { shot_t = 0.0f; shot_due = true; }
        for (int i = 0; i < 2; i++) {
            Eyeball& b = balls[i];
            b.age += dt;
            if (b.flash >= 0.0f && (b.flash += dt) >= 0.26f) b.flash = -1.0f;
            float side = i == 0 ? -1.0f : 1.0f;
            float hx = x + side * HOVER_X, hy = y + HOVER_DY + BOB * sinf(b.age * 2.2f + side);
            float k = fminf(b.age / EMERGE_T, 1.0f), e = k * k * (3.0f - 2.0f * k);   // out and settled
            b.x = b.x0 + (hx - b.x0) * e; b.y = b.y0 + (hy - b.y0) * e;
        }
    }
    // The cry: an eye of bullets. Every bullet leaves at once with a velocity
    // that is the eye's shape -- upper and lower lids as parabolas meeting at
    // the corners, a ring of an iris, a small pupil -- so the eye holds its
    // shape and grows (90 px/s wide, 45 tall per lid, times EYE_BURST: it
    // bursts open fast, the user). It grows out from where it is thrown and
    // stays centred there: no drift at the player (the user) -- the whole
    // eye just expands from that point.
    // Phase 1: from the flank eye. Phase 2: not from the body at all -- each
    // eyeball throws it, grown out from its own middle (the user).
    int breathe(float px, float py, BulletSpawn out[], int max) override {
        if (!ENRAGED) {
            float ex, ey;
            eye(px, py, 2, &ex, &ey);                 // the cry is idle frame 2
            return eye_shots(ex, ey, px, py, out);
        }
        int n = 0;
        for (int i = 0; i < 2 && out_; i++) {
            Eyeball& b = balls[i];
            if (b.age < EMERGE_T || n + EYE_SHOTS > max) continue;   // not till it is out and settled
            int k = eye_shots(b.x, b.y, px, py, out + n);
            if (k) b.flash = 0.0f;                    // it swells as it cries
            n += k;
        }
        return n;
    }
    // One eye of bullets grown from (ex, ey): EYE_SHOTS shots, or none with
    // the player within 60 px of it -- an eye grown from right by them would
    // open round them with no time to read it.
    static constexpr int EYE_SHOTS = 36;
    static int eye_shots(float ex, float ey, float px, float py, BulletSpawn out[]) {
        if (hypotf(px - ex, py - ey) < 60.0f) return 0;
        int n = 0;
        auto put = [&](float vx, float vy) {
            BulletSpawn b = mk(0.0f, 0.0f, 2.5f, 5.0f);
            b.vx = vx * EYE_BURST; b.vy = vy * EYE_BURST;   // the whole shape, much faster (the user)
            b.from = true; b.ox = ex; b.oy = ey;
            out[n++] = b;
        };
        for (int i = 0; i < 12; i++) {                 // lids: 12 along the top,
            float t = -1.0f + 2.0f * i / 11.0f;        // the bottom's 10 between the corners
            float lid = (1.0f - t * t) * 45.0f;
            put(t * 90.0f, -lid);
            if (i > 0 && i < 11) put(t * 90.0f, lid);
        }
        // The iris and pupil are slow, with no drift to carry them off: they
        // keep their places in the eye as it opens, then speed up outward and
        // leave, instead of piling up round it. No fading in this fight (the
        // user): every shot stays solid until it is gone.
        auto speed_up = [&](float accel) { out[n - 1].accel = accel; out[n - 1].max_speed = 230.0f; };
        for (int i = 0; i < 10; i++) {                 // iris
            put(cosf(i * TAU / 10) * 26.0f, sinf(i * TAU / 10) * 26.0f);
            speed_up(45.0f);
        }
        for (int i = 0; i < 4; i++) {                  // pupil
            put(cosf(i * TAU / 4) * 6.0f, sinf(i * TAU / 4) * 6.0f);
            speed_up(70.0f);
        }
        return n;                                      // 22 lids + 10 iris + 4 pupil = EYE_SHOTS
    }
    int on_idle_frame(int frame, float, float, BulletSpawn[], int) override { idle_f = frame; return 0; }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (!ENRAGED || shot_due) {                   // the eye's shot, from the eye's spot
            shot_due = false;
            float ex, ey;
            eye(px, py, idle_f, &ex, &ey);
            out[n] = mk(aim_at(ex, ey, px, py), 200.0f, 2.5f, 5.0f);
            out[n].from = true; out[n].ox = ex; out[n].oy = ey;
            n++;
        }
        if (!ENRAGED) return n;
        for (int i = 0; i < 2; i++) {                 // the eyeballs' volleys
            Eyeball& b = balls[i];
            if (b.age < b.next) continue;
            bool spin = role(i) == 0;
            b.next = b.age + (spin ? SPIN_EVERY : GAZE_EVERY);
            if (hypotf(px - b.x, py - b.y) < CLEAR) continue;   // (none with the player right by it)
            if (n + 6 > max) break;
            b.flash = 0.0f;
            if (spin) {                               // a ring of 6, a step further round each time
                b.turn += 0.35f;
                for (int k = 0; k < 6; k++) {
                    BulletSpawn s6 = mk(b.turn + k * (TAU / 6), 130.0f, 3.0f, 5.0f);
                    s6.from = true; s6.ox = b.x; s6.oy = b.y;
                    out[n++] = s6;
                }
            } else {                                  // a tight stream of 3 at the player
                float a = aim_at(b.x, b.y, px, py);
                for (int k = 0; k < 3; k++) {
                    BulletSpawn s3 = mk(a, 200.0f + k * 25.0f, 2.5f, 5.0f);
                    s3.from = true; s3.ox = b.x; s3.oy = b.y;
                    out[n++] = s3;
                }
            }
        }
        return n;
    }
};

// A PENTAGRAM (Ebigane's; Nadubi's too): every bullet leaves its middle at
// once with a velocity that is the shape -- the star's five lines (each
// point to the one two on), 9 along each, inside a ring of 30 -- so the star
// holds its shape and grows outward from the enemy (or from (ox, oy)), a point 120 px/s out, until it is
// bigger than the arena. Turned at random. `slowing`: every bullet eases
// off by the same share of its own speed -- to a quarter of it over 3.4 s,
// when the ring is some 255 px out, near the arena's edges -- so the star
// keeps its shape while it slows into a huge, slow star round them.
static int pentagram_shots(BulletSpawn out[], bool slowing, bool from = false, float ox = 0.0f, float oy = 0.0f) {
    const float R = 120.0f;
    float turn = ernd() * TAU;
    int n = 0;
    auto put = [&](float vx, float vy) {
        BulletSpawn b = mk(0.0f, 0.0f, 2.5f, 5.0f);
        b.vx = vx; b.vy = vy;
        b.from = from; b.ox = ox; b.oy = oy;   // from (ox, oy), or the enemy's middle
        if (slowing) {
            float sp = sqrtf(vx * vx + vy * vy);
            b.accel = -0.22f * sp; b.min_speed = 0.25f * sp;
        }
        out[n++] = b;
    };
    for (int k = 0; k < 5; k++) {
        float a0 = turn + k * (TAU / 5), a1 = turn + (k + 2) * (TAU / 5);
        for (int i = 0; i < 9; i++) {   // each line from one point toward the next but one
            float u = i / 9.0f;
            put(R * (cosf(a0) + (cosf(a1) - cosf(a0)) * u), R * (sinf(a0) + (sinf(a1) - sinf(a0)) * u));
        }
    }
    for (int i = 0; i < 30; i++)        // the ring through the points
        put(R * cosf(turn + i * (TAU / 30)), R * sinf(turn + i * (TAU / 30)));
    return n;
}

// Tusked, boar-bodied beast on red bat wings. Its screech is a bat's: it
// echoes off the walls. It screeches on the frame its idle opens its mouth
// (Enemy::breathe).
// Phase 1, Echo & Pentagram: every screech, a fan of big bouncing shots
//   round the player that ricochet off the walls -- hollow until their last
//   bounce (the battle's bouncing kind), so read where each will come back
//   from. Between screeches it casts massive pentagrams of bullets -- a
//   five-point star in its ring -- that open out from its middle until they
//   fill the arena: slip through a gap in the ring, then between the
//   star's points, as it sweeps past.
// Phase 2 (half HP), Night Flight: it takes wing -- legs drawn up, wings
//   beating (the fly sheet) -- and flies figure-eights through the upper
//   arena. Each time it crosses the middle of the loop it casts a pentagram
//   -- one that slows as it spreads, settling into a huge, slow star round
//   the arena's edges -- and its screech, a wider fan of ricochets, keeps
//   going between. Nothing aimed: only ricochets and stars.
class Ebigane : public Enemy {
    static constexpr float LOOP_W = 1.05f;   // rad/s: a figure-eight every 6 s, the middle every 3
    float t        = 0.0f;   // phase 2: flight clock
    bool  crossed  = false;  // just crossed the middle: a pentagram owed
    float cast     = 0.0f;   // phase 1: seconds left holding its fins up, the pentagram opening

    // Its mouth when it screeches: the jaws of idle pose 2, or the fly sheet's. Sheet pixels on
    // its 104x68 frame (left view; the right-hand rows are it mirrored), drawn 2x about the middle.
    void mouth(float px, float py, float* ox, float* oy) const {
        int mf = move_facing();
        int f  = mf >= 0 ? mf : facing_toward(px - x, py - y);
        bool right = f == FACE_RIGHT || f == FACE_DOWN_RIGHT || f == FACE_UP_RIGHT;
        float mx = ENRAGED ? 14.0f : 21.0f, my = ENRAGED ? 55.0f : 43.0f;
        *ox = x + ((right ? 103.0f - mx : mx) - 52.0f) * 2.0f;
        *oy = y + (my - 34.0f) * 2.0f;
    }
public:
    Ebigane() : Enemy(320, 140, 860, {0.75f,1.5f,0.75f,1.5f,1.25f,1.0f,1.0f}) {}
    const char* name()          const override { return "EBIGANE"; }
    // Phase 2 checks often, so the crossing's volley leaves on the crossing.
    float       fire_interval() const override { return ENRAGED ? 0.05f : 2.2f; }
    // Flying: the fly sheet, a wingbeat every 0.6 s.
    float flap_phase() const override { return ENRAGED ? fmodf(t / 0.6f, 1.0f) : -1.0f; }
    // In flight it faces the way it goes along the figure-eight.
    int   move_facing() const override { return ENRAGED ? (cosf(t * LOOP_W) >= 0.0f ? FACE_RIGHT : FACE_LEFT) : -1; }
    // Its fins stand up as a pentagram opens from its middle.
    int   anim_frame() const override { return !ENRAGED && cast > 0.0f ? 1 : -1; }
    void update(float dt, float, float) override {
        if (cast > 0.0f) cast -= dt;
        if (!ENRAGED) return;
        float before = sinf(t * LOOP_W);
        t += dt;
        float now = sinf(t * LOOP_W);
        // A figure-eight: across the arena and back, two loops up and down.
        x = 320.0f + 200.0f * now;
        y = 170.0f +  70.0f * sinf(2.0f * t * LOOP_W);
        if ((before < 0.0f) != (now < 0.0f)) crossed = true;   // through the middle
    }
    // The screech: big bouncing shots fanned round the aim -- 7, or 9 in flight.
    int breathe(float px, float py, BulletSpawn out[], int) override {
        float mx, my;
        mouth(px, py, &mx, &my);
        float a = aim_at(mx, my, px, py);
        int n = ENRAGED ? 9 : 7;
        for (int i = 0; i < n; i++) {
            out[i] = mkb(a + (i - (n - 1) * 0.5f) * 0.32f, 170.0f, 5.0f, 5.0f);
            out[i].from = true; out[i].ox = mx; out[i].oy = my;
        }
        return n;
    }
    // Phase 1: a pentagram. Phase 2: a slowing pentagram at the middle of
    // the loop.
    int fire(float, float, BulletSpawn out[], int) override {
        if (!ENRAGED) { cast = 0.3f; return pentagram_shots(out, false); }
        if (crossed) { crossed = false; return pentagram_shots(out, true); }
        return 0;
    }
};

class BeastOfTheCharredForests : public Enemy {
    float gape = 0.0f;   // seconds left holding its jaws wide, a shot leaving
public:
    BeastOfTheCharredForests() : Enemy(320, 160, 100, {0.75f,1.5f,0.75f,1.5f,1.25f,1.0f,1.0f}) {}
    const char* name()          const override { return "BEAST OF THE CHARRED FORESTS"; }
    float       fire_interval() const override { return ENRAGED ? 1.3f : 2.0f; }
    // Reared, ember ring lit, jaws wide as it fires; its idle otherwise.
    int anim_frame() const override { return gape > 0.0f ? 2 : -1; }
    void update(float dt, float, float) override { if (gape > 0.0f) gape -= dt; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        gape = 0.25f;
        // Its gullet in pose 2: sheet pixel (48, 43) on its 98x68 frame, drawn 2x about the middle.
        const float mx = x + (48.0f - 49.0f) * 2.0f, my = y + (43.0f - 34.0f) * 2.0f;
        int n = shots(aim_at(mx, my, px, py), out);
        for (int i = 0; i < n; i++) { out[i].from = true; out[i].ox = mx; out[i].oy = my; }
        return n;
    }
private:
    int shots(float a, BulletSpawn out[]) const {
        if (ENRAGED) {
            out[0] = mk(a,         145.0f, 6.5f, 3.2f);
            out[1] = mk(a + 0.45f, 120.0f, 5.5f, 2.3f);
            out[2] = mk(a - 0.45f, 120.0f, 5.5f, 2.3f);
            for (int i = 0; i < 6; i++)
                out[i+3] = mk(i * TAU/6.0f, 70.0f, 4.5f, 1.4f);
            return 9;
        }
        out[0] = mk(a,         130.0f, 6.0f, 2.8f);
        out[1] = mk(a + 0.45f, 110.0f, 5.0f, 2.0f);
        out[2] = mk(a - 0.45f, 110.0f, 5.0f, 2.0f);
        return 3;
    }
};

// ── Snow enemies (IDs 14–20) ──────────────────────────────────────────────────

// The lodsilungur, Iceland's "shaggy trout" (A Book of Creatures): a trout
// "covered with fine, downy, cottony-white hair" that "resembles mold", with
// a reddish beard, pitch-black teeth and small deep-set eyes; to eat one is
// death -- a whole household at Kaldrani died of a single meal. MEDIUM tier,
// 500 HP, mold-white bullets.
// Phase 1 -- swimming a slow S across the top of the arena, facing its way:
//   Mold  -- on its inhale frame (idle frame 1) it breathes out a spray of
//            mold spores at the player; they slow to a drift and each FRUITS
//            -- bursts into three -- a moment later, then drifts on out.
//   Beard -- every 1.5 s a flick of the beard: a fan of 5 at the player.
//   Roe   -- every 2.5 s it drops an egg where it is (the user's design);
//            the egg sits a moment, then hatches into a ring of 10.
// Everything it fires turns clockwise round where it left at one shared rate
//   (SWIRL; the user's call), so its whole pattern is one slow swirl.
// Phase 2 (half HP, the user's design) -- it swims VERY FAST in straight
//   dashes, slams into a wall, and every wall it hits bursts out a big ring
//   of 22 (plus an egg); a breath against the wall, shaking, then it dashes off the wall at a new angle
//   across the arena. Its spores fruit twice.
// Eased after the user's F4 run of 2026-10-31 (11.5 hits/min): the beard
// flicks every 1.5 s, slower; thinner wall bursts.
class Lodsilungur : public Enemy {
    // Its dash sheet's sideways frames reach 60 px from its middle (drawn 2x):
    // the walls it slams are this far in, so its whole body stays on screen.
    // (Up and down its art reaches 36 px: 40 is enough there.)
    static constexpr float SIDE = 64.0f;
    static constexpr float DASH_SPEED = 380.0f;   // phase 2: very fast
    static constexpr float STUN_T     = 0.35f;    // ... a breath against the wall before the next dash
    // Every shot it makes turns clockwise round where it left at this one
    // rate (the user: all of it spinning the same way, the same speed), so
    // the whole fight reads as one slow swirl.
    static constexpr float SWIRL = 0.6f;
    static BulletSpawn swirl(BulletSpawn b) { b.orbit_w = SWIRL; return b; }
    float swim = 0.0f;                       // phase 1: time along its S
    float vx = 0.0f, vy = 0.0f;              // phase 2: the dash (0 = against a wall, getting its breath)
    float stun = 0.0f;
    bool  slammed = false;                   // hit a wall: the burst is due
    float last_x = 320.0f, last_y = 160.0f;  // for which way it swims
    float egg_t = 0.0f;                      // phase 1: time to the next egg
    bool  lay = false;
    float anim_t = 0.0f;                     // the dash sheet's clock
    float flick_t = -1.0f;                   // phase 1: seconds into the beard-flick pose; -1 = swimming

    // An egg: sits where it's laid, hatches after HATCH_T into a ring that
    // turns clockwise as it spreads, and is gone.
    static BulletSpawn egg() {
        BulletSpawn b = mk(0.0f, 0.0f, 5.0f, 5.0f);
        b.shed_first = 1.4f; b.shed_every = 1.0f; b.shed_times = 1; b.shed_dies = true;
        b.shed_n = 10; b.shed_spread = TAU * 9.0f / 10.0f; b.shed_speed = 85.0f;
        b.shed_spin = SWIRL;                                 // clockwise, with the rest
        b.flash_in = true;
        return b;
    }

    static BulletSpawn spore(float a) {
        BulletSpawn b = mk(a, 120.0f + ernd() * 50.0f, 3.5f, 5.0f);
        // Slows to a drift, but keeps going -- off the screen in ~8 s, so old
        // spores don't pile up (the tester measured 90 at 14 px/s).
        b.accel = -140.0f; b.min_speed = 38.0f;
        b.shed_first = 1.1f + ernd() * 0.3f;                 // then fruits
        b.shed_every = 0.9f; b.shed_times = 1;
        b.shed_n = 3; b.shed_spread = TAU * 2.0f / 3.0f; b.shed_speed = 110.0f;
        b.shed_spin = SWIRL;
        return swirl(b);
    }
public:
    Lodsilungur() : Enemy(320, 140, 500, {1.25f,0.75f,1.25f,0.75f,1.0f,1.25f,1.5f}) {}
    const char* name()          const override { return "LODSILUNGUR"; }
    bool        free_movement() const override { return ENRAGED; }   // its dashes at full speed
    bool        winding_up()    const override { return ENRAGED && !dashing(); }   // against the wall, the next dash coming
    int         breath_frame()  const override { return 1; }       // the inhale
    float       fire_interval() const override { return 0.05f; }   // eggs, flicks and splashes on their own clocks
    bool dashing() const { return vx != 0.0f || vy != 0.0f; }
    bool four_views() const override { return true; }
    int move_facing() const override {                             // swimming its way
        if (!ENRAGED) return facing_toward4(x - last_x, y - last_y);
        return dashing() ? facing_toward4(vx, vy) : -1;
    }
    bool  alt_pose()   const override { return flick_t >= 0.0f; }  // the beard flick, a step
    // The dash sheet: 0-3 the dash, 130 ms a pose; 4 the slam squash, held
    // against the wall while it gets its breath.
    float flap_phase() const override {
        if (!ENRAGED) return -1.0f;
        int f = dashing() ? (int)(anim_t / 0.26f) % 4 : 4;   // 260 ms a pose
        return (f + 0.5f) / 5.0f;
    }
    void update(float dt, float px, float py) override {
        anim_t += dt;
        if (flick_t >= 0.0f && (flick_t += dt) >= 0.26f) flick_t = -1.0f;
        last_x = x; last_y = y;
        if (!ENRAGED) {
            if ((egg_t += dt) >= 2.5f) { egg_t = 0.0f; lay = true; }
            swim += dt;
            x = 320.0f + 200.0f * sinf(swim * 0.45f);
            y = 140.0f + 40.0f * sinf(swim * 0.9f);
            return;
        }
        if ((egg_t += dt) >= 2.5f) { egg_t = 0.0f; lay = true; }
        if (!dashing()) {
            if ((stun += dt) < STUN_T) return;
            // Off the wall, out across the arena: roughly through the
            // player's side of it, so the dashes keep crossing the room --
            // but never at a wall spot near the player: its burst there
            // would leave them no room (the tester's finding). A dash whose
            // wall hit lands within SLAM_CLEAR of them is picked again.
            stun = 0.0f;
            const float L = SIDE, R = ARENA_W - SIDE, T = ARENA_TOP + 40.0f, B = ARENA_H - 40.0f;
            const float SLAM_CLEAR = 110.0f;
            float a = 0.0f;
            for (int tries = 0; tries < 24; tries++) {
                a = aim_at(x, y, px, py) + (ernd() * 2.0f - 1.0f) * (tries < 12 ? 0.7f : PI);
                float c = cosf(a), sn = sinf(a), t = 1e9f;   // where along it the wall is hit
                if (c >  0.001f) t = fminf(t, (R - x) / c);
                if (c < -0.001f) t = fminf(t, (L - x) / c);
                if (sn >  0.001f) t = fminf(t, (B - y) / sn);
                if (sn < -0.001f) t = fminf(t, (T - y) / sn);
                if (t < 60.0f) continue;                     // straight back into the wall it's on
                if (hypotf(x + c * t - px, y + sn * t - py) >= SLAM_CLEAR) break;
            }
            vx = cosf(a) * DASH_SPEED; vy = sinf(a) * DASH_SPEED;
            return;
        }
        x += vx * dt; y += vy * dt;
        const float L = SIDE, R = ARENA_W - SIDE, T = ARENA_TOP + 40.0f, B = ARENA_H - 40.0f;
        if (x < L || x > R || y < T || y > B) {                       // slam
            x = fminf(fmaxf(x, L), R); y = fminf(fmaxf(y, T), B);
            vx = vy = 0.0f;
            slammed = true;
        }
    }
    float fire_due = 0.0f;                                          // phase 1: the beard flick's own clock
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        int n = 0;
        if (lay) { lay = false; out[n++] = egg(); }
        if (!ENRAGED) {                                             // the beard flick, every 1.1 s
            if ((fire_due += 0.05f) < 1.5f) return n;
            fire_due = 0.0f;
            // Led against the swirl: it turns SWIRL rad/s on the way, so it
            // leaves that much anticlockwise of the player and curves in
            // onto them, arriving from their right.
            float lead = SWIRL * hypotf(px - x, py - y) / 175.0f;
            flick_t = 0.0f;
            for (int i = 0; i < 5; i++) out[n++] = swirl(mk(a - lead + (i - 2) * 0.2f, 175.0f, 2.5f, 5.0f));
            return n;
        }
        if (!slammed) return n;
        slammed = false;                                            // the wall burst: 30 round, and an egg
        float turn = ernd() * TAU;
        for (int i = 0; i < 22; i++) out[n++] = swirl(mk(turn + i * (TAU / 22), 120.0f, 3.0f, 5.0f));
        out[n++] = egg();
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        if (ENRAGED && dashing()) return 0;                         // not mid-dash
        float a = aim_at(x,y,px,py);
        int n = 6;
        for (int i = 0; i < n; i++) {
            BulletSpawn b = spore(a + (ernd() * 2.0f - 1.0f) * 0.55f);
            if (ENRAGED) b.shed_times = 2;                          // phase 2: fruits twice
            out[i] = b;
        }
        return n;
    }
};

// The ofuguggi, Iceland's "reverse-fin trout" (A Book of Creatures): jet-
// black, its red flesh fed on the drowned, it "swims backwards with its tail
// first and the head following"; its poison makes a victim "swell up until
// their stomach bursts, producing a cross-shaped wound". MEDIUM tier, 520 HP,
// red-flesh bullets.
// It swims TAIL FIRST, its head trailing (its sheet is drawn tail-forward),
// wandering unpredictably -- random spots, curving, changing pace.
// Phase 1:
//   Reverse fins -- on its breath frame (idle frame 1) two fans thrown the
//                   WRONG way, away from the player -- 9, and 8 slower in their
//                   gaps; they slow, stop and come back (no faster than 220)
//                   -- by then it has swum on, so they fly past where it was
//                   and on at the player.
//   Swell        -- every 2.2 s a slow fat orb at the player that, after a
//                   moment, BURSTS into a double cross: eight out, + and x.
// Phase 2 (half HP): it swims faster, the fans are 13 and 12, and two swells
//   come at a time, each double cross bursting three times -- streams.
class Ofuguggi : public Enemy {
    // Swimming: it heads for a random spot anywhere in the top two thirds,
    // steering round to it (so it curves, never a straight line), at a speed
    // it keeps changing, and picks a new spot before it gets there -- no
    // loop to learn (the user wanted it unpredictable and not stuck at one
    // height).
    float vx = 60.0f, vy = 0.0f, tx = 320.0f, ty = 160.0f, retarget = 0.0f, pace = 90.0f;
    float last_x = 320.0f, last_y = 130.0f;
    float swell_t = 0.0f;

    static BulletSpawn swell(float a, int bursts) {
        BulletSpawn b = mk(a, 75.0f, 6.0f, 5.0f);
        b.shed_first = 1.3f; b.shed_every = 0.12f; b.shed_times = bursts; b.shed_dies = true;
        b.shed_n = 8; b.shed_spread = TAU * 7.0f / 8.0f; b.shed_speed = 150.0f;   // a double cross, + and x
        return b;
    }
public:
    Ofuguggi() : Enemy(320, 130, 520, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "OFUGUGGI"; }
    int         breath_frame()  const override { return 1; }
    float       fire_interval() const override { return 0.05f; }   // swells on their own clock
    // Tail first. Its sheet is drawn reversed -- each direction's column faces
    // AWAY from that direction (art/enemies/anim/15_ofuguggi/build.py) -- so
    // facing the way it moves puts its head behind.
    bool four_views() const override { return true; }
    int move_facing() const override { return facing_toward4(x - last_x, y - last_y); }
    // Always swimming (15_ofuguggi_swim): 0-3 the swim, a pose per 260 ms
    // (160 in phase 2: it swims 1.6x faster); 4 its fins flared as the fans
    // leave, 5 its belly swollen as a swell leaves -- a step each.
    float swim_t = 0.0f, flare_t = -1.0f, bloat_t = -1.0f;
    float flap_phase() const override {
        int f = flare_t >= 0.0f ? 4 : bloat_t >= 0.0f ? 5 : (int)(swim_t / 0.26f) % 4;   // 260 ms a pose, both phases
        return (f + 0.5f) / 6.0f;
    }
    void update(float dt, float, float) override {
        last_x = x; last_y = y;
        swell_t += dt; swim_t += dt;
        if (flare_t >= 0.0f && (flare_t += dt) >= 0.26f) flare_t = -1.0f;
        if (bloat_t >= 0.0f && (bloat_t += dt) >= 0.26f) bloat_t = -1.0f;
        if ((retarget -= dt) <= 0.0f || hypotf(tx - x, ty - y) < 40.0f) {
            tx = 70.0f + ernd() * (ARENA_W - 140.0f);
            ty = ARENA_TOP + 50.0f + ernd() * 240.0f;
            retarget = 0.8f + ernd() * 1.6f;
            pace = 60.0f + ernd() * 80.0f;
        }
        float speed = pace * (ENRAGED ? 1.6f : 1.0f);
        float want = atan2f(ty - y, tx - x), have = atan2f(vy, vx);
        float turn = remainderf(want - have, TAU);
        float max_turn = 2.4f * dt;                          // it curves round, it doesn't snap
        have += fminf(fmaxf(turn, -max_turn), max_turn);
        vx = cosf(have) * speed; vy = sinf(have) * speed;
        x = fminf(fmaxf(x + vx * dt, 50.0f), ARENA_W - 50.0f);
        y = fminf(fmaxf(y + vy * dt, ARENA_TOP + 40.0f), ARENA_TOP + 320.0f);
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        if (swell_t < 2.2f) return 0;
        swell_t = 0.0f; bloat_t = 0.0f;
        float a = aim_at(x,y,px,py);
        if (!ENRAGED) { out[0] = swell(a, 1); return 1; }
        out[0] = swell(a - 0.4f, 3);
        out[1] = swell(a + 0.4f, 3);
        return 2;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        float away = aim_at(px, py, x, y);                       // the wrong way
        flare_t = 0.0f;
        int f = ENRAGED ? 13 : 9, n = 0;
        for (int layer = 0; layer < 2; layer++) {                // a fan, and a slower one in its gaps
            int m = f - layer;
            for (int i = 0; i < m; i++) {
                BulletSpawn b = mk(away + (i - (m - 1) * 0.5f) * 0.16f, layer ? 120.0f : 150.0f, 3.0f, 5.0f);
                b.accel = -190.0f;                               // slows, stops, comes back the way it went
                b.max_speed = 220.0f;                            // ... but no faster than this
                out[n++] = b;
            }
        }
        return n;
    }
};

// The kamaitachi of Japan (A Book of Creatures,
// abookofcreatures.com/2016/04/25/kamaitachi), which "travels in
// whirlwinds" -- the user's own version of it: a white KAWAII CAT in a
// spinning WATER TORNADO, plain cat paws, no claws or sickles (the user,
// 2026-12-13). HARD tier, 720 HP, wind-white bullets. Front only, but for the
// dash and the spin (the user). Every shot leaves from the part of it that
// makes it (the user): its paws, its tornado. Every shot at about one pace,
// SPEED.
// Its patterns are TORNADOES (the user): funnels drawn in shots.
// IN SYNC (the user, 2026-12-12): one clock, POSE_T a pose, turns its poses
// and lets its shots go.
// Phase 1, over and over (5.46 s): attack, dart, attack, rush, dart.
//   Attack -- one loop (5 poses, 1.3 s):
//     Splash  -- paws up (pose 2) it flings three SPLASHES: crescents of shots
//                spinning fast as they fly, one straight at the player and one
//                off each paw, either side. Slip between them.
//     Twister -- as its paws pat the water (pose 4) it casts off a TORNADO: a
//                funnel of shots -- stacked rings, narrow at the foot, wide at
//                the top -- every ring SPINNING so the whole funnel spins, and
//                it FOLLOWS the player a couple of seconds, then goes straight.
//                Lead it off, then sidestep.
//   Dart   -- 3 poses: off on the wind to another spot up top, never past the
//             player. No shots.
//   Rush   -- 5 poses (the user, 2026-12-13): crouched and SHAKING for two
//             (winding_up), then straight through where the player stood as the
//             shake ended, in two, and one to brake. No shots. Step off the line.
// Phase 2 (half HP) -- the HURRICANE (the user, from a reference): it rides
//   to the middle of the screen and SPINS there (4 poses, 1.04 s a turn), and
//   out of the eye -- a clear gap round it, EYE_R wide -- pour four thick
//   BANDS of shots, SPRAYS volleys a pose, the whole spray turning SPRAY_TURN
//   every one: the shots fly straight out, so the turning curls them into a
//   hurricane over the whole screen (denser, the user, 2026-12-13: "supposed
//   to look like a hurricane"; was six loose arms, 92 shots a second, now
//   246). And it DRAWS THE PLAYER IN: hold against the gentle pull (the user)
//   and slip between the shots of each band as it goes by.
class Kamaitachi : public Enemy {
    static constexpr float SPEED = 110.0f, DART = 240.0f, RUSH = 620.0f, RIDE = 120.0f;   // RIDE: to the middle, slow enough to walk clear of
    static constexpr float POSE_T = 0.26f, MOVE_T = 2.0f * POSE_T;      // a dart's, a rush's travel: two poses
    static constexpr float PAST = 80.0f, SIDE = 60.0f;                  // a rush runs this far past the player; it keeps this far inside the arena
    static constexpr float TWISTER_FORM = 0.6f, TWISTER_SPIN = 2.5f, TWISTER_HOME = 2.0f;
    static constexpr float HURRICANE_PULL = 55.0f, EYE_R = 50.0f;   // PULL: felt, but focus (70) still walks out of it
    static constexpr int   SPRAYS = 4;                              // volleys a pose of the spin
    static constexpr int   ARMS = 20, BAND = 5;                     // every BAND-th arm left out: four thick bands, lanes between
    static constexpr float SPRAY_TURN = 0.122f;                     // 7 deg a volley: how tightly the bands curl
    static constexpr float CLEAR = 70.0f, NEAR = 45.0f;             // nothing leaves within CLEAR of the player; no spray within NEAR
    static constexpr float MID_X = 320.0f, MID_Y = (ARENA_TOP + ARENA_H) * 0.5f;
    static constexpr int   FUNNEL_N = 66, SPLASH = 2, CAST = 4;     // the attack's poses: splashes, then the tornado
    enum Act { ATTACK, DARTS, RUSHES };
    enum { P_CROUCH = 0, P_DASH = 2, P_SPIN = 5 };                  // the move sheet's poses
    int   step = 0, pose = 0;
    float pose_t = 0.0f, x0 = 320.0f, y0 = 140.0f, tx = 320.0f, ty = 140.0f;
    bool  fresh = false, riding = false, eye = false;
    float spin_t = 0.0f, spray_a = 0.0f;                            // the hurricane's one clock: its poses and its sprays
    int   sprayed = 0;

    Act act() const { static const Act ORDER[5] = { ATTACK, DARTS, ATTACK, RUSHES, DARTS }; return ORDER[step]; }
    int poses() const { return act() == DARTS ? 3 : 5; }
    void at(float fx, float fy, float* ox, float* oy) const {   // its drawing's canvas px (build.py, drawn 2x) -> screen
        *ox = x + (fx - 39.5f) * 2.0f; *oy = y + (fy - 44.5f) * 2.0f;
    }
    void head_for(float gx, float gy, float v) {                // no further than v gets it in MOVE_T
        x0 = x; y0 = y;
        float dx = gx - x, dy = gy - y, d = hypotf(dx, dy), k = d > v * MOVE_T ? v * MOVE_T / d : 1.0f;
        tx = x + dx * k; ty = y + dy * k;
    }
    void dart(float px, float py) {                             // the spot up top whose way there keeps widest of the player
        bool  back = y > ARENA_TOP + 210.0f;                    // down from a rush: back up at the rush's speed
        float best = -1.0f, bx = x, by = y;
        for (int k = 0; k < 14; k++) {
            float gx = 80.0f + ernd() * (ARENA_W - 160.0f), gy = ARENA_TOP + 70.0f + ernd() * 120.0f;
            float dx = gx - x, dy = gy - y, d2 = dx * dx + dy * dy;
            if (d2 < 90.0f * 90.0f) continue;
            float u = fminf(fmaxf(((px - x) * dx + (py - y) * dy) / d2, 0.0f), 1.0f);
            float c = fminf(hypotf(px - x - dx * u, py - y - dy * u), 200.0f);
            if (c > best) { best = c; bx = gx; by = gy; }
        }
        head_for(bx, by, back ? RUSH : DART);
    }
    void rush(float px, float py) {                             // through where the player stands now, and on
        float dx = px - x, dy = py - y, d = fmaxf(hypotf(dx, dy), 1.0f), k = (d + PAST) / d;
        head_for(fminf(fmaxf(x + dx * k, SIDE), ARENA_W - SIDE), fminf(fmaxf(y + dy * k, ARENA_TOP + SIDE), ARENA_H - SIDE), RUSH);
    }
    // A twister: six rings stacked foot to top, each a ring of shots turning
    // on its own squashed circle round a centre on the funnel's axis -- every
    // ring spinning, so the whole tornado spins -- opening out from its axis
    // in TWISTER_FORM s, drifting along `a` and HOMING on the player a couple
    // of seconds (the user).
    int twister(float ox, float oy, float a, float spin, BulletSpawn out[], int max) const {
        int n = 0;
        for (int k = 0; k < 6; k++) {
            float half = 5.0f + k * 6.0f, cy = 32.0f - k * 12.8f;   // a tall funnel: 64 px foot to top
            int pts = 6 + 2 * k;
            for (int q = 0; q < pts && n < max; q++) {
                float v0 = 2.0f * half / TWISTER_FORM;
                BulletSpawn b = mk(q * (TAU / pts) + k * 0.3f, v0, 3.0f, 5.0f);
                b.from = true; b.ox = ox; b.oy = oy + cy;          // each ring round its own point on the axis
                b.accel = -v0 / TWISTER_FORM; b.min_speed = 0.01f;
                b.orbit_w = spin; b.orbit_squash = 0.28f;
                b.orbit_vx = cosf(a) * SPEED * 0.8f; b.orbit_vy = sinf(a) * SPEED * 0.8f;
                b.homing = true; b.homing_timer = TWISTER_HOME;
                out[n++] = b;
            }
        }
        return n;
    }
    int splashes(float px, float py, BulletSpawn out[]) const {
        // Crescents of nine, spinning fast: one off its chest at the player, one off each paw to either side.
        static float sx[9], sy[9];
        for (int k = 0; k < 9; k++) { float a = -1.2f + k * 0.3f; sx[k] = cosf(a) * 14.0f; sy[k] = sinf(a) * 14.0f; }
        float a = aim_at(x, y, px, py);
        int n = 0;
        for (int k = -1; k <= 1; k++) {
            float ox, oy;
            at(39.5f - k * 11.0f, k ? 28.0f : 40.0f, &ox, &oy);
            if (hypotf(px - ox, py - oy) < CLEAR) continue;
            n += shape_shots(ox, oy, a + k * 0.3f, SPEED * 1.2f, k ? 4.0f : -4.0f, 0.3f, sx, sy, 9, out + n);
        }
        return n;
    }
public:
    Kamaitachi() : Enemy(320, 140, 720, {1.25f,0.75f,1.25f,0.75f,1.0f,1.5f,1.5f}) {}
    const char* name()          const override { return "KAMAITACHI"; }
    float       fire_interval() const override { return 0.0f; }    // every shot waits on a pose
    bool        free_movement() const override { return true; }    // the darts and the rush at full speed (the user)
    bool        winding_up()    const override { return !ENRAGED && act() == RUSHES && pose < 2; }
    float       pull()          const override { return eye ? HURRICANE_PULL : 0.0f; }
    int move_facing() const override {                             // its dash leans the way it goes; all else is drawn from the front
        return tx < x0 ? FACE_LEFT : FACE_RIGHT;
    }
    void update(float dt, float px, float py) override {
        if (ENRAGED) {                                           // to the middle, and stay
            if (eye) { spin_t += dt; return; }
            if (!riding) { riding = true; x0 = x; tx = MID_X; pose_t = 0.0f; }
            pose_t += dt;
            float dx = MID_X - x, dy = MID_Y - y, d = hypotf(dx, dy), st = RIDE * dt;
            if (d > st) { x += dx / d * st; y += dy / d * st; }
            else { x = MID_X; y = MID_Y; eye = true; }           // there it SPINS (the user)
            return;
        }
        if ((pose_t += dt) >= POSE_T) {
            pose_t -= POSE_T;
            fresh = true;
            if (++pose >= poses()) {
                pose = 0;
                step = (step + 1) % 5;
                if (act() == DARTS) dart(px, py);
                if (act() == RUSHES) { x0 = x; tx = px; }        // facing them as it crouches
            }
            else if (act() == RUSHES && pose == 2) rush(px, py);  // the shake ends: off it goes
        }
        int from = act() == DARTS ? 0 : 2;
        if (act() != ATTACK && pose >= from) {
            float u = fminf(((pose - from) * POSE_T + pose_t) / MOVE_T, 1.0f);
            x = x0 + (tx - x0) * u; y = y0 + (ty - y0) * u;
        }
    }
    bool alt_pose()   const override { return ENRAGED || act() != ATTACK; }
    int  anim_frame() const override {
        if (eye) return P_SPIN + (int)(spin_t / POSE_T) % 4;
        if (ENRAGED) return P_DASH + (int)(pose_t / POSE_T) % 2;
        return act() == ATTACK ? pose : act() == DARTS ? P_DASH + pose : P_CROUCH + pose;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        if (ENRAGED) {
            // The spray: four bands of four arms out of the eye's rim, turning a
            // step a volley -- straight-flying shots that curl into the hurricane.
            int n = 0;
            while (eye && sprayed < (int)(spin_t * SPRAYS / POSE_T) && n + ARMS <= max) {
                sprayed++;
                spray_a += SPRAY_TURN;
                for (int k = 0; k < ARMS; k++) {
                    if (k % BAND == BAND - 1) continue;          // a lane
                    float a = spray_a + k * (TAU / ARMS);
                    BulletSpawn b = mk(a, SPEED, 3.0f, 5.0f);
                    b.from = true; b.ox = x + cosf(a) * EYE_R; b.oy = y + sinf(a) * EYE_R;
                    if (hypotf(px - b.ox, py - b.oy) < NEAR) { b.ox = x; b.oy = y; }   // the rim's on the player: from its middle
                    if (hypotf(px - b.ox, py - b.oy) >= NEAR) out[n++] = b;
                }
            }
            return n;
        }
        if (!fresh) return 0;
        fresh = false;
        if (act() != ATTACK) return 0;
        if (pose == SPLASH) return splashes(px, py, out);
        if (pose != CAST || max < FUNNEL_N) return 0;
        float wx, wy;
        at(39.5f, 62.0f, &wx, &wy);                              // its whirlwind's foot
        if (hypotf(px - wx, py - wy) < CLEAR + 30.0f) return 0;
        return twister(wx, wy, aim_at(wx, wy, px, py), TWISTER_SPIN, out, max);
    }
};

// The qiqirn, "a huge dog of Inuit folklore", "hairless except for its
// mouth, feet, and ear and tail tips" (A Book of Creatures): its presence
// throws men and dogs into "fits" that "end only when the qiqirn leaves" --
// yet it is "extremely scared of humans, and will run away if an angakoq sees
// it". MEDIUM tier, 540 HP, pale-skin bullets.
// Fear (the user's design): it keeps to the EDGE of the screen, always on
//   the side opposite the player -- straight through the middle from them --
//   running round the border to get there (17_qiqirn_run, its frightened
//   gallop), so to close on it you have to cross the arena through its fire.
// Fits (the user's design: the whole arena shaking with them, threaded
//   precisely -- crouch-dodging): it keeps up a stream of SHAKING bullets at
//   the player -- tight zigzag fans, twitching side to side down their
//   course, gaps just wide enough to slip through slowly -- and on its breath
//   frame (idle frame 1) a zigzag RING of 32 from its edge, sweeping the
//   whole arena.
// Phase 2 (half HP): the stream comes quicker, and each breath is two rings,
//   the second slower and turned half a step.
// Made harder after the user's F4 run of 2026-10-31 (never hit, feel 1): the
// stream is a fan of 11, quicker and faster; the ring is 32. (13 and 36 at
// first: 10 hits/min on 2026-11-01, too far.)
class Qiqirn : public Enemy {
    static constexpr float RUN = 220.0f;    // round the border (the user put it back from 500)
    static constexpr float STRIDE_T = 1.04f; // a gallop: the run sheet's 4 poses, 260 ms each
    float shot_t = 0.0f;
    float vx = 0.0f, vy = 0.0f;
    float u = -1.0f, ut = 0.0f;             // place along the border (-1 = not on it yet), and where it's headed

    // The border it runs round: a rectangle inset from the walls, measured
    // as distance u from its top-left corner, clockwise.
    // Inset by its drawn sprite: every frame and view reaches 42 px from its
    // middle (21 art px, drawn 2x), so 46 keeps the whole body on screen.
    static constexpr float L = 46.0f, R = ARENA_W - 46.0f, T = ARENA_TOP + 46.0f, B = ARENA_H - 46.0f;
    static float perim() { return 2.0f * ((R - L) + (B - T)); }
    static void at(float u, float& px, float& py) {
        float w = R - L, h = B - T;
        if (u < w)             { px = L + u;               py = T; }
        else if (u < w + h)    { px = R;                   py = T + (u - w); }
        else if (u < 2*w + h)  { px = R - (u - w - h);     py = B; }
        else                   { px = L;                   py = B - (u - 2*w - h); }
    }
    static float place(float px, float py) {   // the border spot nearest (px, py), as u
        float w = R - L, h = B - T;
        px = fminf(fmaxf(px, L), R); py = fminf(fmaxf(py, T), B);
        float dT = py - T, dB = B - py, dL = px - L, dR = R - px;
        float m = fminf(fminf(dT, dB), fminf(dL, dR));
        if (m == dT) return px - L;
        if (m == dR) return w + (py - T);
        if (m == dB) return w + h + (R - px);
        return 2*w + h + (B - py);
    }

    static BulletSpawn fit(float a, float speed) {
        BulletSpawn b = mk(a, speed, 3.0f, 5.0f);
        b.zig = 0.45f; b.zig_every = 0.18f;                  // a twitch every 0.18 s
        b.accel = -45.0f; b.min_speed = 70.0f;               // slowing as it nears the player (the user's call)
        return b;
    }
public:
    Qiqirn() : Enemy(320, 130, 540, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "QIQIRN"; }
    int         breath_frame()  const override { return 1; }
    float       fire_interval() const override { return 0.05f; }   // the stream on its own clock
    bool running() const { return vx * vx + vy * vy > 30.0f * 30.0f; }
    bool four_views() const override { return true; }
    int move_facing() const override { return running() ? facing_toward4(vx, vy) : -1; }
    float run_t = 0.0f;
    float flap_phase() const override { return running() ? fmodf(run_t / STRIDE_T, 1.0f) : -1.0f; }
    void update(float dt, float px, float py) override {
        shot_t += dt;
        if (u < 0.0f) {
            // Onto the border first -- running there at its normal pace,
            // not snapping to it.
            float bx, by;
            at(place(x, y), bx, by);
            float dx = bx - x, dy = by - y, d = hypotf(dx, dy), st = RUN * dt;
            if (d <= st) { x = bx; y = by; u = place(x, y); }
            else {
                x += dx / d * st; y += dy / d * st;
                if (dt > 0.0f) { vx = dx / d * RUN; vy = dy / d * RUN; }
                run_t += dt;
                return;
            }
        }
        // Where it wants to be: on the border, straight through the middle
        // of the arena from the player (with the player dead centre, it
        // stays where it's headed).
        float cx = (L + R) * 0.5f, cy = (T + B) * 0.5f, dx = cx - px, dy = cy - py;
        if (dx * dx + dy * dy > 1.0f) {
            float t = 1e9f;
            if (dx >  0.001f) t = fminf(t, (R - cx) / dx);
            if (dx < -0.001f) t = fminf(t, (L - cx) / dx);
            if (dy >  0.001f) t = fminf(t, (B - cy) / dy);
            if (dy < -0.001f) t = fminf(t, (T - cy) / dy);
            ut = place(cx + dx * t, cy + dy * t);
        }
        // Round the border the short way.
        float P = perim(), d = remainderf(ut - u, P);
        float st = fminf(RUN * (ENRAGED ? 1.2f : 1.0f) * dt, fabsf(d));
        run_t += dt;
        float ox = x, oy = y;
        u = fmodf(u + (d > 0.0f ? st : -st) + P, P);
        at(u, x, y);
        if (dt > 0.0f) { vx = (x - ox) / dt; vy = (y - oy) / dt; }
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float every = ENRAGED ? 0.2f : 0.26f;
        if (shot_t < every) return 0;
        shot_t = 0.0f;
        // The stream: a tight zigzag fan of 9 at the player, 0.09 apart --
        // ~27 px between shots where the player is (~300 px off), a precise
        // crouch-walk through -- or, with them right on top of it (within
        // 60 px, the gaps would close), a single shot.
        float a = aim_at(x,y,px,py);
        if (hypotf(px - x, py - y) < 60.0f) { out[0] = fit(a, 150.0f); return 1; }
        // The middle one comes STRAIGHT at the player, no twitch: the
        // zigzags wobble ~6 px off their line and could slide past someone
        // standing still (the user: staying put shouldn't be safe).
        for (int i = 0; i < 11; i++) {
            out[i] = fit(a + (i - 5) * 0.09f, 155.0f);
            if (i == 5) { out[i].zig = 0.0f; out[i].zig_every = 0.0f; }
        }
        return 11;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        // A twitching ring from its edge across the whole arena (the half
        // aimed at the wall behind it is gone at once); phase 2 a second,
        // slower and half a step round. Not with the player on top of it
        // (within 60 px its gaps would close -- the stream's guard too).
        if (hypotf(px - x, py - y) < 60.0f) return 0;
        const int N = 32;
        float turn = ernd() * TAU;
        int n = 0;
        for (int r = 0; r < (ENRAGED ? 2 : 1); r++)
            for (int i = 0; i < N; i++) out[n++] = fit(turn + (i + r * 0.5f) * (TAU / N), r ? 95.0f : 125.0f);
        return n;
    }
};

// The vatnaormur, Iceland's lake serpent (A Book of Creatures,
// abookofcreatures.com/2020/12/21/vatnaormur): a girl's little snake grew
// along with the gold ring it was kept with, until she threw both into the
// lake, where it grew "humps or spikes on its back". When it "arches its back
// over the water" it is "an ill omen", and it "would also spew venom onto the
// land". HARD tier, 740 HP, lake-blue bullets. 66x52 drawn 2x, always facing
// front (the user): a sleepy slug-faced serpent on two eye stalks, spiky dark
// body spread either side. It never leaves its place. Every shot leaves from
// the part of it that makes it (the user): its mouth, its body. Every shot at
// one pace, SPEED.
// IN SYNC (the user, 2026-12-12): one clock, POSE_T a pose, turns its poses
// and lets its shots go. A loop is 4 poses, 1.04 s.
// Phase 1 -- the same loop over and over:
//   Ripples -- its body heaving up (pose 1): a ring spreads from each side of
//              it, the two crossing into a moire. Find the gaps where they cross.
//   Ring    -- mouth agape (pose 3), it spits the GOLD RING it grew with: a ring
//              of shots opening out of its mouth, spinning, HOMING on the
//              player for RING_HOME s. Lead it off, then sidestep.
// Phase 2 (half HP) -- bound head and tail, it thrashes; no more gold rings
//   (the user). THRASHES loops of ripples from three places (the third between
//   its sides, not the tail's, the user), the rings curling as they spread; then
//   Spew    -- a loop with its mouth agape, its head swinging right across the
//              player (the user, 2026-12-13: added): a fan a pose, each turned on
//              from the last, the other way round every time. Slip through a
//              fan, then back behind the sweep. Plain shots, no poison (the user).
class Vatnaormur : public Enemy {
    static constexpr float SPEED = 85.0f, RING_R = 34.0f,   // SPEED: the user, a little slower (was 100)
                           RING_HOME = 1.5f;   // the user: shorter (was 2.5)
    static constexpr float POSE_T = 0.26f;
    static constexpr int   RIPPLE_N = 36, RING_N = 16;      // RIPPLE_N: 36 at 1.04 s (was 32 at 0.9 s, off its poses)
    static constexpr int   HEAVE = 1, AGAPE = 3, THRASHES = 2;
    static constexpr int   SPEW_N = 9;
    static constexpr float SPEW_GAP = 0.075f, SPEW_STEP = 0.6f, CLEAR = 60.0f;   // between a fan's shots; from fan to fan
    float pose_t = 0.0f, spew_a = 0.0f;
    int   pose = 0, loops = 0, ripples = 0, side = 1;       // side: 1 = the spew swings left to right on the screen
    bool  fresh = false, spewing = false, second = false;

    void at(float fx, float fy, float* ox, float* oy) const {   // its sheet's art px (66x52, drawn 2x about its middle) -> screen
        *ox = x + (fx - 33.0f) * 2.0f; *oy = y + (fy - 26.0f) * 2.0f;
    }
    int swing() const { return side > 0 ? pose : 3 - pose; }    // where its head is: 0 left ... 3 right
    int ring_out(float px, float py, BulletSpawn out[]) const {
        // The gold ring: opening out of its mouth, spinning, homing for RING_HOME s.
        static float sx[RING_N], sy[RING_N];
        for (int k = 0; k < RING_N; k++) { sx[k] = cosf(k * (TAU / RING_N)) * RING_R; sy[k] = sinf(k * (TAU / RING_N)) * RING_R; }
        float mx, my;
        at(33.0f, 22.0f, &mx, &my);
        if (hypotf(px - mx, py - my) < CLEAR) return 0;
        int n = shape_shots(mx, my, aim_at(mx, my, px, py), SPEED, 1.5f, 0.5f, sx, sy, RING_N, out);
        for (int k = 0; k < n; k++) { out[k].homing = true; out[k].homing_timer = RING_HOME; }
        return n;
    }
    int ripple(BulletSpawn out[]) {
        // A ring from each part of its body, every other volley half a step
        // round so the gaps don't line up twice.
        static const float HX[3] = { 14.0f, 52.0f, 33.0f }, HY[3] = { 42.0f, 42.0f, 47.0f };   // its two sides, then the middle
        int   humps = ENRAGED ? 3 : 2, n = 0;
        float off = (ripples++ & 1) * 0.5f;
        for (int h = 0; h < humps; h++) {
            float hx, hy;
            at(HX[h], HY[h], &hx, &hy);
            for (int k = 0; k < RIPPLE_N; k++) {
                BulletSpawn b = mk((k + off) * (TAU / RIPPLE_N), SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = hx; b.oy = hy;
                if (ENRAGED) b.orbit_w = (h & 1) ? 0.25f : -0.25f;   // thrashing: the rings curl, the two ways
                out[n++] = b;
            }
        }
        return n;
    }
    int spew(float px, float py, BulletSpawn out[]) {
        // A fan from its mouth as its head swings, the four of them turning
        // right across where the player stood as the swing began.
        static const float MX[4] = { 20.5f, 28.5f, 37.0f, 45.0f };
        float mx, my;
        if (pose == 0) spew_a = aim_at(x, y, px, py);
        at(MX[swing()], 22.0f, &mx, &my);
        if (hypotf(px - mx, py - my) < CLEAR) return 0;
        float a = spew_a - (swing() - 1.5f) * SPEW_STEP;         // head to the left, spewing left: down the screen, that's a wider angle
        for (int k = 0; k < SPEW_N; k++) {
            out[k] = mk(a + (k - (SPEW_N - 1) * 0.5f) * SPEW_GAP, SPEED, 3.5f, 6.0f);
            out[k].from = true; out[k].ox = mx; out[k].oy = my;
        }
        return SPEW_N;
    }
public:
    Vatnaormur() : Enemy(320, 140, 740, {1.0f,0.75f,1.0f,1.25f,1.25f,1.5f,1.25f}) {}
    const char* name()          const override { return "VATNAORMUR"; }
    int         move_facing()   const override { return FACE_DOWN; }
    float       fire_interval() const override { return 0.0f; }    // every shot waits on a pose
    // The sheet: 0-3 rest, heaved, head drawn down, agape; 4-7 the spew, its head left to right.
    // Phase 2 has no ring: it thrashes with its mouth shut.
    int anim_frame() const override {
        static const int THRASH[4] = { 0, 1, 0, 2 };
        return spewing ? 4 + swing() : second ? THRASH[pose] : pose;
    }
    void update(float dt, float, float) override {
        if ((pose_t += dt) < POSE_T) return;
        pose_t -= POSE_T;
        fresh = true;
        if (++pose < 4) return;
        pose = 0;
        if (!second) { second = ENRAGED; loops = 0; return; }      // the change waits for the loop's end
        if (spewing) { spewing = false; side = -side; loops = 0; }
        else if (++loops >= THRASHES) spewing = true;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        if (!fresh || max < 3 * RIPPLE_N) return 0;
        fresh = false;
        if (spewing) return spew(px, py, out);
        if (pose == HEAVE) return ripple(out);
        return pose == AGAPE && !second && !ENRAGED ? ring_out(px, py, out) : 0;
    }
};

// The skeljaskrimsli, Iceland's shell monster (A Book of Creatures,
// abookofcreatures.com/2019/04/12/skeljaskrimsli): "bulky and powerfully
// built", "a phosphorescent glow coming from the mouth", and a "thick
// reflective coat of shells" that "rattle and scrape against each other". HARD tier, 760 HP, shell-pearl
// bullets. 67x61 drawn 2x, always facing front (the user): a hulk under grey
// stone plates, its head all green-lit mouth -- just a SPIKY MONSTER, no tail
// (the user, 2026-12-13). It stands its ground. Every shot leaves from the part
// of it that makes it (the user): its shells, its mouth. Every shot at one
// pace, SPEED.
// IN SYNC (the user, 2026-12-12): one clock, POSE_T a pose, turns its poses
// and lets its shots go.
// Phase 1 (to 66% HP, the user) -- a BUILDUP to phase 2:
//   Shells -- off its hump all the while, two spirals of shells turning
//             opposite ways -- mirror images, as a shell is -- weaving a
//             lattice over the arena: two volleys a pose, three from a quarter
//             of the way, a second arm each from halfway.
//   Glow   -- as its mouth gapes alight (pose 3 of the 5, every 1.3 s), two rows
//             of light fanned at the player, widening as it is hurt.
// Phase 2 (66% HP) -- the spirals at full pace, the glow, and
//   Rattle -- as its plates bristle (pose 1, every 1.3 s), its whole coat shakes
//             loose a ring of shells, half of them curling each way. Through
//             its gaps before the glow comes. Kept open (the user: less clustered).
// Shots start ON THE DRAWING (the user, 2026-12-13), the pattern unchanged: a
//   shell keeps to the path it would have had from the middle of the hump, but
//   is let go only as that path reaches the edge of its plates (coat) or comes
//   out from under its jaw (shows), held back in wait[] till then; the glow's second row leaves the mouth ROW_T after the first
//   instead of starting behind it.
class Skeljaskrimsli : public Enemy {
    static constexpr float SPEED = 90.0f, SHELL_TURN = 0.17f, POSE_T = 0.26f;
    static constexpr int   RATTLE_N = 20, BRISTLE = 1, GAPE = 3;
    static constexpr float CLEAR = 60.0f, NEAR = 45.0f;        // no glow leaves within CLEAR of the player, no shell within NEAR
    float pose_t = 0.0f, shell_a = 0.0f;
    int   pose = 0, shells = 0;                                // shells: volleys gone this pose
    bool  fresh = false;
    static constexpr float ROW_T = 14.0f / SPEED;              // the glow's rows 14 px apart
    static constexpr int   WAIT_N = 96;
    struct Shell { float a, t; } wait[WAIT_N];                 // shells on their way out to its plates: heading, s still to go
    int   waiting = 0, row2 = 0;                               // row2: shots in the glow's second row to come, 0 = none
    float row2_t = 0.0f, row2_a = 0.0f;

    void at(float fx, float fy, float* ox, float* oy) const {   // its drawing's canvas px (build.py, drawn 2x) -> screen
        *ox = x + (fx - 47.5f) * 2.0f; *oy = y + (fy - 61.5f) * 2.0f;
    }
    // How far phase 1 has built toward phase 2: 0 at full HP, 1 at 66%.
    float build() const { return fminf((1.0f - (float)hp / max_hp) / (1.0f - phase2_at()), 1.0f); }
    // How far from the hump's middle its plates end along heading `a`, px: out
    // wide to either side, its back above; below, the big head plate's lip on our
    // left, its shoulder plates on our right.
    static float coat(float a) {
        float c = cosf(a), s = sinf(a), rx = 54.0f, ry = s < 0.0f ? 24.0f : 6.0f + 9.0f * (1.0f + c);
        return 1.0f / sqrtf(c * c / (rx * rx) + s * s / (ry * ry));
    }
    // ...and how far till a shell shows: a path that crosses its face goes
    // behind its head, and out from under the jaw.
    static float shows(float a) {
        const float HX = -22.0f, HY = 28.0f, RX = 24.0f, RY = 30.0f;   // its head about the mouth, from the hump's middle
        float ux = cosf(a) / RX, uy = sinf(a) / RY, ex = HX / RX, ey = HY / RY;
        float A = ux * ux + uy * uy, B = ux * ex + uy * ey, D = B * B - A * (ex * ex + ey * ey - 1.0f);
        return D > 0.0f && B > 0.0f ? fmaxf((B + sqrtf(D)) / A, coat(a)) : coat(a);
    }
    int glow_row(int shots, float a, BulletSpawn out[]) const {
        float mx, my;
        at(36.0f, 66.0f, &mx, &my);
        for (int k = 0; k < shots; k++) {
            out[k] = mk(a + (k - (shots - 1) * 0.5f) * 0.14f, SPEED, 2.5f, 5.0f);
            out[k].from = true; out[k].ox = mx; out[k].oy = my;
        }
        return shots;
    }
    int glow(float px, float py, BulletSpawn out[]) {
        // Two rows of light from its mouth, fanned at the player, the second
        // row in the first's gaps.
        float mx, my;
        at(36.0f, 66.0f, &mx, &my);
        if (hypotf(px - mx, py - my) < CLEAR) return 0;
        float a = aim_at(mx, my, px, py);
        int fan = 7 + (int)(4.0f * build() + 0.5f);          // 7, widening to 11
        row2 = fan - 1; row2_t = ROW_T; row2_a = a;
        return glow_row(fan, a, out);
    }
    int rattle(float px, float py, BulletSpawn out[]) const {
        // A ring of shells off its whole coat, half curling each way.
        float hx, hy, turn = ernd() * TAU;
        at(47.0f, 52.0f, &hx, &hy);
        int n = 0;
        for (int k = 0; k < RATTLE_N; k++) {
            float a = turn + k * (TAU / RATTLE_N);
            BulletSpawn b = mk(a, SPEED * 0.85f, 2.5f, 5.0f);
            b.from = true; b.ox = hx + cosf(a) * coat(a); b.oy = hy + sinf(a) * coat(a);
            b.orbit_w = (k & 1) ? 0.35f : -0.35f;
            if (hypotf(px - b.ox, py - b.oy) >= NEAR) out[n++] = b;
        }
        return n;
    }
public:
    Skeljaskrimsli() : Enemy(320, 150, 760, {0.4f,1.75f,0.4f,1.5f,1.25f,0.6f,0.6f}) {}
    const char* name()          const override { return "SKELJASKRIMSLI"; }
    float       phase2_at()     const override { return 0.66f; }
    int         move_facing()   const override { return FACE_DOWN; }
    float       fire_interval() const override { return 0.0f; }    // every shot waits on the pose clock
    int         anim_frame()    const override { return pose; }
    void update(float dt, float, float) override {
        for (int k = 0; k < waiting; k++) wait[k].t -= dt;
        row2_t -= dt;
        if ((pose_t += dt) < POSE_T) return;
        pose_t -= POSE_T;
        fresh = true; shells = 0;
        pose = (pose + 1) % 5;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0, arms = build() >= 0.5f ? 2 : 1, volleys = build() >= 0.25f ? 3 : 2;
        float hx, hy;
        at(47.0f, 52.0f, &hx, &hy);                              // its hump
        if (max < 192) return 0;
        while (shells < volleys && pose_t >= shells * POSE_T / volleys) {
            // The shells: two spirals off the hump, mirror images.
            shells++;
            shell_a += SHELL_TURN;
            for (int k = 0; k < arms; k++)
                for (int m = 0; m < 2; m++) {
                    float a = shell_a + k * (TAU / arms) + PI / 2;
                    float h = m ? PI - a : a;                // the mirror image about straight down
                    if (waiting < WAIT_N) wait[waiting++] = { h, shows(h) / SPEED };
                }
        }
        for (int k = 0; k < waiting; ) {                         // out at the edge of its plates: let go
            if (wait[k].t > 0.0f) { k++; continue; }
            float h = wait[k].a, d = shows(h) - wait[k].t * SPEED;
            BulletSpawn b = mk(h, SPEED, 2.5f, 5.0f);
            b.from = true; b.ox = hx + cosf(h) * d; b.oy = hy + sinf(h) * d;
            if (hypotf(px - b.ox, py - b.oy) >= NEAR) out[n++] = b;
            wait[k] = wait[--waiting];
        }
        if (row2 && row2_t <= 0.0f) { n += glow_row(row2, row2_a, out + n); row2 = 0; }
        if (!fresh) return n;
        fresh = false;
        if (pose == GAPE) n += glow(px, py, out + n);
        if (pose == BRISTLE && ENRAGED) n += rattle(px, py, out + n);
        return n;
    }
};

// The sermilik ("ice-clad") of Aasiaat, Greenland (A Book of Creatures): an
// enormous and highly dangerous polar bear whose very long fur is completely
// covered with ice; "Four lumps of ice at the surface are in fact the four
// paws of a sermilik lying in wait". HARD tier, 780 HP, ice-blue bullets. It
// stands its ground, always facing front (the user). Every shot leaves from
// the part of it that makes it (the user), all but the snow on one clock of
// POSE_T a pose (2026-12-13): two breath loops (poses 0-4 twice, MOUTH WIDE
// on 2), then a paw swipe (10-13, SWIPED across on 12), 3.64 s in all. Every
// shot at one pace, SPEED, but the lumps as they slide.
// Phase 1:
//   Icicles -- its frozen fur sheds all the while: from each flank of the
//              hem a fan of three streams of icicles (dashes of three shots,
//              gaps between to slip through) swinging slowly side to side, the
//              two flanks mirror images, sweeping the arena like sprinklers.
//              One dash every second pose.
//   Breath  -- as its mouth opens wide, once a loop, SNOWFLAKES: six-armed
//              flakes of shots opening out of its mouth, spinning, drifting
//              out every way round (the user), one at the player.
//   Drifts  -- snow in the top corners (the user: they were too easy), blown
//              out sideways along the top -- left on the left, right on the
//              right -- and off the walls before it reaches the rest.
//   Lumps   -- the swipe slides FOUR LUMPS OF ICE, its four paws, to a stop in
//              a square about the player; LUMP_WAIT s on each bursts into six
//              icicles: get out from between them.
// Phase 2 (66% HP, the user) -- the BLIZZARD, so nowhere in the arena is
//   safe (the user): the icicles stop, and snow drives in over the whole
//   arena from the sky -- rows of flakes across its full width every
//   BLIZ_EVERY s, each row shifted along, on a wind that swings slowly from
//   one side to the other -- a moving lattice to weave through; ten flakes
//   on each breath; the lumps still come, so the lattice must be crossed in a
//   hurry. (The one pattern not from its body: a storm.)
class Sermilik : public Enemy {
    static constexpr float SPEED = 90.0f, POSE_T = 0.26f, ICE_EVERY = 0.09f, FLAKE_R = 16.0f;
    static constexpr float DRIFT_EVERY = 0.3f, DRIFT_W = 280.0f, DRIFT_SLANT = 0.75f;   // SLANT: the user, lower (was 0.6)   // DRIFT_W: how far in from each wall it snows
    static constexpr float BLIZ_EVERY = 0.35f, BLIZ_STEP = 44.0f, WIND_SWING = 0.55f, WIND_PACE = 0.35f;
    static constexpr int   FLAKE_N = 13;                       // six arms of two, and the heart
    static constexpr int   POSES = 14, PAW = 10, GAPE = 2, SWIPE = 12;
    static constexpr float LUMP_SIDE = 64.0f, LUMP_SLIDE = 1.3f, LUMP_WAIT = 1.0f, LUMP_R = 8.0f;   // half the square's side; s sliding, s lying
    static constexpr float CLEAR = 60.0f, NEAR = 45.0f;        // no flakes or lumps leave within CLEAR of the player, no lump slides within NEAR
    float t = 0.0f, pose_t = 0.0f, bliz_t = 0.0f, drift_t = 0.0f;
    int   pose = 0, ice_k = 0, bliz_k = 0, drift_k = 0;        // ice_k: icicles gone this pose
    bool  fresh = false;

    // A row of snow along the top of the arena from x0 to x1, BLIZ_STEP apart,
    // shifted a golden step along from the last row, flying at `wind`.
    static int snow_row(float x0, float x1, float wind, int& k, BulletSpawn out[], int max) {
        int n = 0;
        float off = fmodf(k++ * BLIZ_STEP * 0.382f, BLIZ_STEP);  // no column repeats soon
        for (float sx = x0 + off; sx < x1 && n < max; sx += BLIZ_STEP) {
            BulletSpawn b = mk(wind, SPEED, 2.5f, 5.0f);
            b.from = true; b.ox = sx; b.oy = ARENA_TOP - 6.0f;
            out[n++] = b;
        }
        return n;
    }
    void at(float fx, float fy, float* ox, float* oy) const {   // its drawing's canvas px (build.py, drawn 2x) -> screen
        *ox = x + (fx - 48.0f) * 2.0f; *oy = y + (fy - 54.5f) * 2.0f;
    }
    int lumps(float px, float py, BulletSpawn out[]) const {
        // The square is turned to its paw, so the far two slide by on either
        // side of the player, never over them.
        float lx, ly;
        at(37.0f, 70.0f, &lx, &ly);
        if (hypotf(px - lx, py - ly) < CLEAR) return 0;
        float a = aim_at(lx, ly, px, py), c = cosf(a), s = sinf(a);
        int n = 0;
        for (int k = 0; k < 4; k++) {
            float u = (k & 1) ? LUMP_SIDE : -LUMP_SIDE, v = (k & 2) ? LUMP_SIDE : -LUMP_SIDE;
            float ex = fminf(fmaxf(px + u * c - v * s, 16.0f), ARENA_W - 16.0f) - lx;
            float ey = fminf(fmaxf(py + u * s + v * c, ARENA_TOP + 16.0f), ARENA_H - 16.0f) - ly;
            float d = hypotf(ex, ey), along = fminf(fmaxf(((px - lx) * ex + (py - ly) * ey) / (d * d), 0.0f), 1.0f);
            if (hypotf(px - lx - ex * along, py - ly - ey * along) < NEAR) continue;   // a wall has pushed it onto them
            float v0 = 2.0f * d / LUMP_SLIDE;
            BulletSpawn b = mk(atan2f(ey, ex), v0, LUMP_R, 5.0f);
            b.from = true; b.ox = lx; b.oy = ly;
            b.accel = -v0 / LUMP_SLIDE; b.min_speed = 0.5f;      // to a stop there
            b.shed_first = LUMP_SLIDE + LUMP_WAIT; b.shed_every = 1.0f; b.shed_times = 1; b.shed_dies = true;
            b.shed_n = 6; b.shed_spread = TAU * 5.0f / 6.0f; b.shed_speed = SPEED;
            out[n++] = b;
        }
        return n;
    }
    int flakes(float px, float py, BulletSpawn out[], int max) const {
        // The breath: snowflakes opening out of its mouth, spinning, drifting
        // out every way (the user), one at the player.
        static float sx[FLAKE_N], sy[FLAKE_N];
        static bool built = false;
        if (!built) {
            built = true;
            sx[0] = sy[0] = 0.0f;
            for (int k = 0; k < 6; k++)
                for (int r = 0; r < 2; r++) {
                    float a = k * (TAU / 6);
                    sx[1 + k * 2 + r] = cosf(a) * FLAKE_R * (r + 1) * 0.5f;
                    sy[1 + k * 2 + r] = sinf(a) * FLAKE_R * (r + 1) * 0.5f;
                }
        }
        float mx, my;
        at(41.5f, 50.0f, &mx, &my);                              // its open mouth
        if (hypotf(px - mx, py - my) < CLEAR) return 0;
        float a = aim_at(mx, my, px, py);
        int m = ENRAGED ? 10 : 7, n = 0;
        for (int k = 0; k < m && n + FLAKE_N <= max; k++)                 // every way round, one at the player
            n += shape_shots(mx, my, a + k * (TAU / m), SPEED, (k & 1) ? -2.0f : 2.0f, 0.4f, sx, sy, FLAKE_N, out + n);
        return n;
    }
public:
    Sermilik() : Enemy(320, 130, 780, {0.75f,1.5f,0.75f,1.5f,1.25f,1.0f,1.0f}) {}
    const char* name()          const override { return "SERMILIK"; }
    int         move_facing()   const override { return FACE_DOWN; }
    float       phase2_at()     const override { return 0.66f; }
    float       fire_interval() const override { return 0.0f; }    // the snow on its own timers, the rest on the pose clock
    int         anim_frame()    const override { return pose >= PAW ? pose - PAW : pose % 5; }
    bool        alt_pose()      const override { return pose >= PAW; }
    void update(float dt, float, float) override {
        t += dt; drift_t += dt;
        if (ENRAGED) bliz_t += dt;
        if ((pose_t += dt) < POSE_T) return;
        pose_t -= POSE_T;
        fresh = true; ice_k = 0;
        pose = (pose + 1) % POSES;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (max < 256) return 0;
        if (fresh) {
            fresh = false;
            if (pose < PAW && pose % 5 == GAPE) n += flakes(px, py, out, max);
            if (pose == SWIPE) n += lumps(px, py, out + n);
        }
        if (ENRAGED) {
            // The blizzard: a row of snow across the whole sky (wide enough
            // that the slant still covers the arena), shifted along each row,
            // driven on the swinging wind.
            float wind = PI / 2 + WIND_SWING * sinf(t * WIND_PACE), reach = (ARENA_H - ARENA_TOP) * fabsf(cosf(wind) / sinf(wind));
            while (bliz_t >= BLIZ_EVERY && n + 48 <= max) {
                bliz_t -= BLIZ_EVERY;
                n += snow_row(-reach - BLIZ_STEP, ARENA_W + reach + BLIZ_STEP, wind, bliz_k, out + n, max - n);
            }
            return n;
        }
        while (drift_t >= DRIFT_EVERY && n + 16 <= max) {
            // The drifts: snow along the top by each wall, blown out off it.
            drift_t -= DRIFT_EVERY;
            int r = snow_row(ARENA_W - DRIFT_W, (float)ARENA_W, DRIFT_SLANT, drift_k, out + n, max - n);
            for (int q = 0; q < r && n + r + q < max; q++) {        // the left: the right's exact mirror image
                BulletSpawn b = out[n + q];
                b.ox = ARENA_W - b.ox; b.vx = -b.vx;
                out[n + r + q] = b;
            }
            n += 2 * r;
        }
        float swing = 0.6f, pace = 0.9f;
        while (pose % 2 == 0 && ice_k < 3 && pose_t >= ice_k * ICE_EVERY && n + 6 <= max) {
            // The icicles: a fan of three off each flank, swinging, mirrored,
            // in dashes of three: a stream's gaps to slip through.
            ice_k++;
            float w = swing * sinf(t * pace);
            for (int side = 0; side < 2; side++) {
                float hx, hy;
                at(side ? 76.0f : 20.0f, 68.0f, &hx, &hy);       // the hem of its icy fur
                float mid = PI / 2 + (side ? -0.45f - w : 0.45f + w);   // each fan leans out its own side
                for (int k = -1; k <= 1; k++) {
                    BulletSpawn b = mk(mid + k * 0.35f, SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = hx; b.oy = hy;
                    out[n++] = b;
                }
            }
        }
        return n;
    }
};

// ── Desert enemies (IDs 21–27) ────────────────────────────────────────────────

// The asp of the medieval bestiaries (A Book of Creatures): a cobra-like
// serpent, the most venomous of all -- its bite a painless death or an
// endless SLEEP (the hypnalis); the spitting asp sprays its venom; half
// blind, it stops one ear with its tail and presses the other to the ground
// against the charmer; and it was the first serpent born of MEDUSA'S BLOOD.
// UPPER tier (the first), 600 HP, venom-green POISON bullets (the user,
// 2026-11-18: "use poisonous bullets"; BulletSpawn::poison, 1 HP/s until an
// Antidote). 48x49 sheet (art/enemies/anim/21_asp), four views (front,
// side, back; left mirrored), 5 frames x 260 ms: 0 rest, 1 the tail rising,
// 2 its tail stopping its ear, 3 the mouth opening, 4 the tongue out.
// Coiled in place, it never moves.
// Bullet redo (the user, 2026-11-18): every move on the frame that shows it.
// Phase 1:
//   Ear to the ground (f2, the tail in its ear) -- it hears through the
//          ground: a ring of RING_PAIRS fang pairs from its coils at RING_V,
//          turned a little each loop. Plain shots.
//   Spit (f3 aims, f4 spits) -- the mouth opens on where the player is (half
//          blind: it aims there, not on the spit), and the tongue sprays a
//          fan of SPIT_N venom globs from its tip, SPIT_GAP rad apart, at
//          mixed speeds -- POISON. It holds the view it aimed from till f0.
// Phase 2 (half HP) -- the ring is RING_PAIRS2 pairs, and:
//   Hypnalis -- the spit is SPIT_N2 globs; its middle SLEEP_N are the
//          sleeping venom: pale, not poison, but a hit GLUES (a drowsy crawl
//          1.5 s, BulletSpawn::glue).
//   Medusa's heads (the user, 2026-11-18: "satellite medusa heads come out
//          of the snake that spin around shooting bullets") -- as phase 2
//          begins HEADS_N heads come out of its body (over HEAD_OUT s) to
//          HEAD_R px and ORBIT it at HEAD_W rad/s, each face turned outward
//          (Enemy::spawners, the 21_asp_heads sheet: a frame per way it
//          faces). In turn, one every HEAD_EVERY / HEADS_N s, a head spits a
//          SPOKE from its mouth at the player: HEAD_SPOKE shots in a line, HEAD_V up. Not
//          a head within HEAD_SAFE px of the player. Touching one costs a bar.
// Fairness: the spit's globs 0.15 rad apart (3 px): 12 px clear at 120 px;
// the ring's pairs ~0.42 rad apart; a spoke is one line -- one sidestep;
// the heads keep a steady circle round its body (the tell), never past it
// by more than HEAD_R.
class Asp : public Enemy {
    static constexpr int   RING_PAIRS = 12, RING_PAIRS2 = 18, SPIT_N = 7, SPIT_N2 = 11, SLEEP_N = 3;   // phase 2: 18 / 11 (was 14 / 9 at a 1.25x loop)
    static constexpr float RING_V = 100.0f, RING_V2 = 110.0f, SPIT_GAP = 0.15f;
    static constexpr int   F_EAR = 2, F_AIM = 3, F_SPIT = 4;   // the 5-frame sheet: tail on its ear, mouth opening, tongue out
    static constexpr int   HEADS_N = 3, HEAD_SPOKE = 3;
    static constexpr float HEAD_R = 72.0f, HEAD_W = 1.1f, HEAD_OUT = 0.8f, HEAD_EVERY = 1.2f;
    static constexpr float HEAD_V = 120.0f, HEAD_DV = 22.0f, HEAD_SAFE = 90.0f, HEAD_HURT = 11.0f;
    static constexpr int   VENOM = 0x58d854, SLEEP = 0xa4e4fc;
    float ring_turn = 0.0f, aim_x = 0.0f, aim_y = 0.0f;
    int   face = -1;                         // the view it spits from, held f7-f9
    float heads_t = -1.0f;                   // since the heads came out; < 0 not yet
    float orbit = 0.0f, spoke_t = 0.0f;
    int   next_head = 0;
    // Head k's place: out of its body to HEAD_R over HEAD_OUT s, round it.
    float head_a(int k) const { return orbit + k * (TAU / HEADS_N); }
    void  head_at(int k, float* hx, float* hy) const {
        float r = HEAD_R * fminf(heads_t / HEAD_OUT, 1.0f);
        *hx = x + cosf(head_a(k)) * r; *hy = y + sinf(head_a(k)) * r;
    }
    // The way head k faces -- outward -- as its sheet frame (D DR R UR U UL L DL).
    int head_dir(int k) const { return ((int)lroundf((PI / 2 - head_a(k)) / (PI / 4)) % 8 + 8) % 8; }
    // Its mouth, screen px from the frame's middle, by that frame (sprites,
    // 2026-11-18); facing away (UR U UL) none shows: the middle.
    void head_mouth(int k, float* hx, float* hy) const {
        static const float MX[8] = { 0.0f, 0.5f, 7.9f, 0.0f, 0.0f, 0.0f, -7.9f, -0.5f },
                           MY[8] = { 6.5f, 6.5f, 5.3f, 0.0f, 0.0f, 0.0f,  5.3f,  6.5f };
        head_at(k, hx, hy);
        int d = head_dir(k);
        *hx += MX[d]; *hy += MY[d];
    }
    // Its tongue's tip on f8 by the view drawn (screen px from the frame's
    // middle): D, R, U, L = R mirrored.
    void tongue(float* ox, float* oy) const {
        float tx = face == FACE_RIGHT ? 37.0f : face == FACE_LEFT ? -37.0f : face == FACE_UP ? 37.0f : -9.0f;
        float ty = face == FACE_UP ? -20.0f : face == FACE_DOWN ? -18.0f : -12.0f;
        *ox = x + tx; *oy = y + ty;
    }
public:
    Asp() : Enemy(320, 140, 600, {1.0f,0.75f,1.0f,1.25f,1.25f,1.5f,1.25f}) {}
    const char* name()          const override { return "ASP"; }
    int         breath_frame()  const override { return F_SPIT; }  // the tongue out: the spit
    bool        four_views()    const override { return true; }
    int         move_facing()   const override { return face; }    // held through the spit, else toward the player
    float       fire_interval() const override { return 0.05f; }   // the body on its frames, the heads on their clock
    // The heads: drawn from 21_asp_heads, the frame the way each faces --
    // outward -- in D DR R UR U UL L DL order.
    int spawners(Spawner out_s[], int max) const override {
        if (heads_t < 0.0f) return 0;
        int n = 0;
        for (int k = 0; k < HEADS_N && n < max; k++) {
            float hx, hy;
            head_at(k, &hx, &hy);
            out_s[n++] = { hx, hy, head_dir(k), HEAD_HURT };
        }
        return n;
    }
    void update(float dt, float, float) override {
        if (!ENRAGED) return;
        if (heads_t < 0.0f) heads_t = 0.0f;                      // phase 2 begins: out they come
        heads_t += dt;
        orbit = fmodf(orbit + HEAD_W * dt, TAU);
        if (heads_t >= HEAD_OUT) spoke_t += dt;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        while (spoke_t >= HEAD_EVERY / HEADS_N && n + HEAD_SPOKE <= max) {   // a head's turn: a spoke at the player
            spoke_t -= HEAD_EVERY / HEADS_N;
            float hx, hy;
            head_mouth(next_head, &hx, &hy);                     // from its mouth
            next_head = (next_head + 1) % HEADS_N;
            if (hypotf(px - hx, py - hy) < HEAD_SAFE) continue;  // never point-blank
            float a = aim_at(hx, hy, px, py);
            for (int i = 0; i < HEAD_SPOKE; i++) {
                BulletSpawn b = mk(a, HEAD_V + i * HEAD_DV, 3.0f, 5.0f);
                b.from = true; b.ox = hx; b.oy = hy;
                out[n++] = b;
            }
        }
        return n;
    }
    int on_idle_frame(int f, float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (f == F_AIM) {                                        // the mouth opens: it turns to them and aims
            face = facing_toward4(px - x, py - y);
            aim_x = px; aim_y = py;
        } else if (f == 0) {
            face = -1;
        } else if (f == F_EAR) {                                 // its ear to the ground: a ring from its coils
            int pairs = ENRAGED ? RING_PAIRS2 : RING_PAIRS;
            ring_turn += 0.17f;
            for (int i = 0; i < pairs; i++)
                for (int side = -1; side <= 1 && n < max; side += 2) {
                    BulletSpawn b = mk(ring_turn + i * (TAU / pairs) + side * 0.05f, ENRAGED ? RING_V2 : RING_V, 3.0f, 5.0f);
                    b.from = true; b.ox = x + 1.0f; b.oy = y + 28.0f;
                    out[n++] = b;
                }
        }
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int max) override {
        // The spit: a fan of venom from its tongue's tip, at where it aimed on f7.
        if (face < 0) { face = facing_toward4(px - x, py - y); aim_x = px; aim_y = py; }   // f7 not seen (the fight's first loop)
        float ox, oy;
        tongue(&ox, &oy);
        float a = aim_at(ox, oy, aim_x, aim_y);
        int m = ENRAGED ? SPIT_N2 : SPIT_N, n = 0;
        for (int i = 0; i < m && n < max; i++) {
            float off = (i - (m - 1) * 0.5f);
            bool sleep = ENRAGED && fabsf(off) <= (SLEEP_N - 1) * 0.5f;
            BulletSpawn b = mk(a + off * SPIT_GAP, 150.0f + 40.0f * ernd(), 3.0f, 5.0f);
            b.from = true; b.ox = ox; b.oy = oy;
            if (sleep) { b.glue = true; b.color = SLEEP; }       // the hypnalis: a drowsy crawl
            else       { b.poison = true; b.color = VENOM; }
            out[n++] = b;
        }
        return n;
    }
};

// The cactus cat of the American Southwest (A Book of Creatures, Fearsome
// Creatures): bobcat-like, all thorny hair, long stiff spines on its ears, a
// BRANCHED cactus tail and bony BLADES on its forearms; it slashes gashes in
// the cacti, comes back to drink the fermented sap and staggers about DRUNK.
// UPPER tier, 620 HP, thorn-pale bullets. Front only (all eight directions
// the same frames), 58x54 drawn 2x.
// Phase 1 -- DRUNK, swaying IN PLACE (the idle, 8 x 260 ms: f2 leaning left,
//   f6 leaning right), with its old pattern (the user, 2026-11-18: "the
//   diamond shaped ones"), from a Touhou reference:
//   Rosette -- it gathers RINGS of PRICKLY-PEAR PADS round itself -- one
//          ring after another sweeping out of it to its place, each pad (six
//          thorns, a diamond) lying along its ring, the rings turning, every
//          other one the other way -- holds them a beat, then FIRES THEM ALL
//          at the player at once. A rosette every CYCLE s, begun on a sway
//          (f2 or f6, a beat every 1.04 s).
//   Spines -- all the while SPINES fly from its coat in a symmetrical
//          lattice: two four-armed spirals turning opposite ways, every
//          spine HOMING for a moment as it leaves (the user).
// Phase 2 (half HP) -- THE CHARGE (the user, 2026-11-18: "the cat charges at
//   the player. no line signalling. similar to other chasers it shakes
//   before sprinting"), as Makalala's dive and Moskitto's grab:
//   Shake  -- shaking in place for SHAKE_T s (winding_up), drawn back (slash f0): the tell.
//   Charge -- blades out (slash f1), a DASH IN A STRAIGHT LINE (the user,
//             2026-11-18: "dash in a straight line and much faster"): its
//             heading locked on the player as the shake ends, CHARGE_V, until
//             a wall or CHARGE_D px. Far quicker than a sprint: it's
//             sidestepped, the shake the tell. Its TRAIL (the user, as Bes
//             Rap's lunge): a spine left at its feet every TRAIL_EVERY s,
//             sitting on its track TRAIL_LIFE s and fading -- only ever on the
//             line it ran, never beside it or ahead.
//   Slash  -- it pulls up, the slash plays out (f2, f3).
//   Planted -- REST s drunk where it stopped, and the phase-1 pattern
//             lighter (the user: way less dense, then "needs more bullets"):
//             a rosette of TWO rings (P2_PADS at P2_R), and one pair of
//             spine arms every P2_SPINE_EVERY s. Not if it stopped within
//             P2_CLEAR px of the player: no point-blank volley.
class CactusCat : public Enemy {
    // Phase 1: the rosette and spines, as they were (HEAD, 2026-11-18).
    static constexpr int   RINGS = 3;
    static constexpr int   RING_PADS[3] = { 6, 9, 12 };   // much easier (the user): fewer pads
    static constexpr float RING_R[3] = { 55.0f, 90.0f, 125.0f };
    static constexpr float RING_GAP = 0.3f, FORM_T = 0.5f, HOLD = 0.8f, SPEED = 110.0f, RING_SPIN = 0.6f;
    static constexpr float CYCLE = 4.16f - 0.1f;   // a rosette on the first sway beat after this: every 4.16 s (4 beats)
    static constexpr float SPINE_EVERY = 0.18f, SPINE_TURN = 0.2f, SPINE_SPEED = 88.0f, SPINE_HOME_T = 0.4f;   // much easier: sparse, slow, a brief bend
    static constexpr int   SPINE_ARMS = 4;
    static constexpr float LAUNCH_AT = (RINGS - 1) * RING_GAP + FORM_T + HOLD;   // every pad leaves together
    float rt = 99.0f, spine_t = 0.0f, spine_a = 0.0f;   // rt: into the rosette (99: waiting for the first sway)
    int   next_ring = RINGS;
    // Phase 2: the charge, then planted.
    static constexpr float SHAKE_T = 0.6f, CHARGE_V = 450.0f, CHARGE_D = 380.0f, STEP = 0.26f, REST = 1.6f;
    static constexpr float TRAIL_EVERY = 0.05f, TRAIL_LIFE = 1.4f;   // Bes Rap's: ~22 px apart at CHARGE_V
    static constexpr int   P2_RINGS = 2, P2_PADS[P2_RINGS] = { 6, 8 };
    static constexpr float P2_R[P2_RINGS] = { 60.0f, 95.0f }, P2_HOLD = 0.5f, P2_SPINE_EVERY = 0.2f, P2_CLEAR = 110.0f;
    static constexpr float P2_LAUNCH = (P2_RINGS - 1) * RING_GAP + FORM_T + P2_HOLD;   // both rings leave together
    enum { C_SHAKE, C_CHARGE, C_SLASH, C_REST };
    int   cs = -1;
    float ct = 0.0f, cdx = 0.0f, cdy = 1.0f, cgone = 0.0f;   // the charge's locked heading, px run
    float trail_t = 0.0f;
    int   p2_next = P2_RINGS;                // phase 2's next ring to form (P2_RINGS: none)

    // Its body (58x54 drawn 2x) kept whole on screen.
    void keep() { x = fminf(fmaxf(x, 58.0f), ARENA_W - 58.0f); y = fminf(fmaxf(y, ARENA_TOP + 54.0f), ARENA_H - 54.0f); }
    // One ring of pads, r px out, forming from its middle; every thorn dashes
    // at the player `at` s after the ring leaves.
    int pad_ring(int pads, float rad, float turn, float spin, float at, BulletSpawn out[], int max) const {
        int n = 0;
        for (int k = 0; k < pads && n + 6 <= max; k++) {
            float a = turn + k * (TAU / pads), ux = cosf(a), uy = sinf(a), vx = -uy, vy = ux;
            for (int q = 0; q < 6; q++) {                        // a pad: six thorns, an oval lying along the ring
                float c = q * (TAU / 6), along = cosf(c) * 10.0f, out_ = sinf(c) * 5.0f;
                float sx = ux * (rad + out_) + vx * along, sy = uy * (rad + out_) + vy * along;
                float rr = hypotf(sx, sy), v0 = 2.0f * rr / FORM_T;
                BulletSpawn b = mk(atan2f(sy, sx), v0, 2.5f, 5.0f);
                b.from = true; b.ox = x; b.oy = y;
                b.accel = -v0 / FORM_T; b.min_speed = 0.01f;
                b.orbit_w = spin;
                b.delay = at; b.launch_speed = SPEED; b.launch_off = 0.0f;
                out[n++] = b;
            }
        }
        return n;
    }
    // Spine arms: `arms` each way, turning opposite ways, every spine homing a moment.
    int spines(int arms, BulletSpawn out[], int max, int n) {
        if (n + 2 * arms > max) return n;
        spine_a += SPINE_TURN;
        for (int k = 0; k < arms; k++) {
            out[n++] = mk( spine_a + k * (TAU / arms), SPINE_SPEED, 2.5f, 5.0f);
            out[n++] = mk(-spine_a + k * (TAU / arms) + PI / arms, SPINE_SPEED, 2.5f, 5.0f);
        }
        for (int q = n - 2 * arms; q < n; q++) { out[q].homing = true; out[q].homing_timer = SPINE_HOME_T; }   // every spine homes (the user), a moment
        return n;
    }
    float slash_frame() const {                                 // the slash sheet's frame now, -1 drunk
        if (cs == C_SHAKE)  return 0.0f;                         // the wind-up
        if (cs == C_CHARGE) return 1.0f;                         // blades out, held
        if (cs == C_SLASH)  return fminf(2.0f + (int)(ct / STEP), 3.0f);
        return -1.0f;
    }
public:
    CactusCat() : Enemy(320, 140, 620, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "CACTUS CAT"; }
    bool        free_movement() const override { return ENRAGED; }   // phase 2's charge at full speed
    bool        winding_up()    const override { return ENRAGED && cs == C_SHAKE; }
    float       fire_interval() const override { return 0.02f; }
    float       flap_phase()    const override { float f = slash_frame(); return f < 0.0f ? -1.0f : (f + 0.5f) / 4.0f; }
    void update(float dt, float px, float py) override {
        if (!ENRAGED) { rt += dt; spine_t += dt; return; }     // drunk, swaying where it stands
        if (cs < 0) { cs = C_SHAKE; ct = 0.0f; }                 // phase 2 begins
        ct += dt;
        if (cs == C_SHAKE) {                                     // the tell
            if (ct >= SHAKE_T) {                                 // off: the heading locked on them now
                cs = C_CHARGE; ct = 0.0f; cgone = 0.0f;
                float gx = px - x, gy = py - y, gd = hypotf(gx, gy);
                if (gd > 1.0f) { cdx = gx / gd; cdy = gy / gd; }
            }
        } else if (cs == C_CHARGE) {                             // straight on, no steering
            float st = fminf(CHARGE_V * dt, CHARGE_D - cgone), wx = x + cdx * st, wy = y + cdy * st;
            x = wx; y = wy;
            keep();
            cgone += st;
            bool wall = fabsf(x - wx) > 0.01f || fabsf(y - wy) > 0.01f;
            trail_t += dt;
            if (wall || cgone >= CHARGE_D) { cs = C_SLASH; ct = 0.0f; }
        } else if (cs == C_SLASH) {
            if (ct >= 2 * STEP) {                                // planted: the volley, if not on top of them
                cs = C_REST; ct = 0.0f; spine_t = 0.0f;
                p2_next = hypotf(px - x, py - y) >= P2_CLEAR ? 0 : P2_RINGS;
            }
        } else {
            if (hypotf(px - x, py - y) >= P2_CLEAR) spine_t += dt;   // the spines hold while they're right by it
            if (ct >= REST) { cs = C_SHAKE; ct = 0.0f; }
        }
    }
    int on_idle_frame(int f, float, float, BulletSpawn[], int) override {
        if (!ENRAGED && (f == 2 || f == 6) && rt >= CYCLE) { rt = 0.0f; next_ring = 0; }   // swayed to the full: a rosette begins
        return 0;
    }
    int fire(float, float, BulletSpawn out[], int max) override {
        int n = 0;
        if (!ENRAGED) {
            while (next_ring < RINGS && rt >= next_ring * RING_GAP) {   // the next ring of the rosette sweeps out
                int r = next_ring++;
                n += pad_ring(RING_PADS[r], RING_R[r], r * 0.35f, (r & 1) ? -RING_SPIN : RING_SPIN, LAUNCH_AT - rt, out + n, max - n);
            }
            while (spine_t >= SPINE_EVERY && n + 2 * SPINE_ARMS <= max) { spine_t -= SPINE_EVERY; n = spines(SPINE_ARMS, out, max, n); }
            return n;
        }
        while (trail_t >= TRAIL_EVERY && n < max) {              // the trail: a spine left at its feet, sitting, then fading (as Bes Rap's)
            trail_t -= TRAIL_EVERY;
            out[n++] = trail_shot(x, y + 36.0f, 3.0f, TRAIL_LIFE);
        }
        while (cs == C_REST && p2_next < P2_RINGS && ct >= p2_next * RING_GAP) {   // planted: two rings, formed, held, then at them
            int r = p2_next++;
            n += pad_ring(P2_PADS[r], P2_R[r], r * 0.35f, (r & 1) ? -RING_SPIN : RING_SPIN, P2_LAUNCH - ct, out + n, max - n);
        }
        while (cs == C_REST && spine_t >= P2_SPINE_EVERY && n + 2 <= max) { spine_t -= P2_SPINE_EVERY; n = spines(1, out, max, n); }
        return n;
    }
};

// Olgoi-Khorkhoi: the user's four-lobed maw and two barbed side blades on a
// ringed body that arches up and runs off the screen's right edge; all of it
// is the target, and touching it hurts. Three phases (the user), with shots
// from their parts.
// Pattern A -- mouth-fired venom fans: waving drops slow into lanes; step
//              aside from fresh aim while reading the lingering poison.
// Pattern B -- short pink bars launch laid on the white blades (the user),
//              on the displayed frame, following their bob and spin. Each
//              forms first, held on its blade and blinking for HOLD s (harmless),
//              then fires; they slow, turn before the wall and return through
//              the previous dodge.
// Phase 1 (to 66% HP): a venom breath of fives while the bars form, then the
// returning blades, and now and then an acid globule.
// Made harder after the user's F4 run of 2026-10-31 (4.8 hits/min, none in
// phase 1): a longer, wider breath and the acid rings from the start.
// Phase 2 (66% to 33%): the head spins up (a sheet of its own, from the idle's
// first frame, the turn speeding up to the spin's) and then spins (the user's
// sheet), joined where the spin-up leaves off; A runs continuously
// and B overlaps it. The centre venom drop homes briefly before committing;
// acid globules now shed rings among the returning blades.
// Phase 3 (last 33%): all of that continues while the mouth charges a fork
// of electric death. The fork is marked, then glows harmlessly, already
// turning so its sweep can be read. Walk a gap while the blades return and
// acid spreads; it always sweeps toward the far side, away from a near wall.
// The beast's charge (the user) runs through its parts too:
// - charged blades: while a pair of bars forms, an arc is marked between the
//   blade tips, then goes live, a laser right across the head turning with the
//   spin -- keep out of the blades' reach until the bars fly.
// - the fork jumps: as it is marked, thin arcs show it reaching to each bar in
//   flight; while it burns, every one of them sparks, a ball that hurts.
class OlgoiKhorkhoi : public Enemy {
    static constexpr float PHASE2 = 0.66f, PHASE3 = 0.33f;
    static constexpr float TICK = 1.0f / 60.0f, CYCLE = 3.2f, BREATH = 1.8f;
    static constexpr float VENOM_EVERY = 0.20f, VENOM_SPEED = 190.0f, VENOM_GAP = 0.26f;
    static constexpr float VENOM_DECEL = -55.0f, VENOM_FLOOR = 100.0f;
    static constexpr float WAVE = 0.12f, WAVE_W = 4.0f;
    static constexpr float RADIUS = 3.0f, DAMAGE = 5.0f, CLEAR = 70.0f;
    static constexpr float BLADE_EVERY = 1.8f, BLADE_SPEED = 260.0f, BLADE_HALF = 12.0f;
    static constexpr float BLADE_SPIN = 2.0f, BLADE_EXTRA = 50.0f, EDGE = 16.0f;
    static constexpr float BLADE_CLEAR = 100.0f;
    static constexpr float BLADE_LIFE = 7.0f;
    static constexpr float HOLD = 2.0f, BLINK = 0.1f, BLINK_FAST = 0.05f, FAST_AT = 1.4f;
    static constexpr float SEG = 15.0f;                       // native length of a blade's outer white segment
    static constexpr float SPIN_RATE = 6.28318530f / (12 * 0.170f);   // the spin sheet's clockwise turn, 30 degrees a frame
    // The spin-up sheet (the flap sheet): UP_FRAMES frames, starting on the
    // idle's first frame and ending where the spin sheet's frame UP_TO goes on.
    static constexpr int UP_FRAMES = 11, UP_TO = 6;
    // Native white tip pixels, measured on the 152x124 sheets: each frame's
    // head lean/heave and the spinning sheet's raster rounding. The sheets are
    // 320 wide now (the body runs off the screen), the drawing moved 84 px in
    // so the head is where it was: these, about the old middle 76, still hold.
    static constexpr int IDLE_TIPS[2][12][2] = {
        {{15,55},{15,55},{16,54},{16,55},{15,56},{15,56},{15,56},{15,55},{14,55},{14,55},{15,55},{15,55}},
        {{121,54},{121,54},{122,53},{122,54},{121,55},{121,55},{121,55},{121,54},{120,54},{120,54},{121,54},{121,54}}
    };
    static constexpr int SPIN_TIPS[2][12][2] = {
        {{4,54},{16,25},{40,5},{70,3},{98,16},{117,39},{120,68},{108,97},{84,117},{54,119},{26,106},{7,83}},
        {{120,51},{118,80},{101,105},{73,119},{43,118},{17,100},{4,71},{6,42},{23,17},{51,3},{81,4},{107,22}}
    };
    static constexpr float RING_EVERY = 2.8f, GLOB_SPEED = 100.0f;
    static constexpr float SHED_T = 1.4f, RING_SPEED = 140.0f;
    static constexpr int RING_N = 18;
    static constexpr float BOLT_EVERY = 3.6f, BOLT_MARK = 0.3f, BOLT_WARN = 0.9f;
    static constexpr float BOLT_HOT = 1.1f, BOLT_FADE = 0.25f, BOLT_GAP = 0.32f;
    static constexpr float BOLT_TURN = 0.13f, HOME_T = 0.8f;
    static constexpr float BOLT_WIDTH = 3.0f, BOLT_REACH = 900.0f, EPS = 0.001f;
    static constexpr int BOLTS = 3;
    static constexpr float ARC_MARK = 0.5f, ARC_HOT = 1.0f, ARC_FADE = 0.25f, ARC_WIDTH = 4.0f;
    static constexpr float SPARK_R = 18.0f;
    static constexpr int MAX_SEEN = 32;
    float cycle_t = 0.0f, venom_t = 0.0f, blade_t = 0.0f, ring_t = 0.0f;
    float bolt_wait = 0.0f, bolt_t = -1.0f, bolt_aim = 0.0f, bx = 0.0f, by = 0.0f;
    float hold_t = -1.0f;   // the bars forming on the blades: s so far (< 0: none)
    float arc_fade = -1.0f; // the blade arc breaking up after its bars fly: s so far (< 0: none)
    Seen seen[MAX_SEEN];    // its bars in flight (see_bars)
    int n_seen = 0;
    int idle_f = 0, last_stage = 1, bolt_dir = 1;
    int up_n = -1;          // idle frames shown since the spin-up began (< 0: not begun)
    bool blade_due = false;

    bool winding() const { return up_n >= 0 && up_n < UP_FRAMES; }   // the spin-up playing
    bool spinning() const { return up_n >= UP_FRAMES; }               // the spin sheet showing
    int stage() const { return hp >= max_hp * PHASE2 ? 1 : hp >= max_hp * PHASE3 ? 2 : 3; }
    int phase_lines(float out[], int) const override { out[0] = PHASE2; out[1] = PHASE3; return 2; }
    void mouth(float* ox, float* oy) const {
        // Drawn 2x. The idle mouth dips two rows on frames 4-5; the spinning
        // sheets hold its centre at (62,62) of the old 152-wide frame.
        *ox = x - 28.0f;
        *oy = y + (up_n < 0 && (idle_f == 4 || idle_f == 5) ? 4.0f : 0.0f);
    }
    void blade(int side, float* ox, float* oy, float* ang) const {
        // The middle of the blade's outer white segment and its angle, so the
        // bar is laid on it. Spinning, each blade is a line through the pivot
        // (62,62); idle, the segment runs a fixed step in from the tip.
        const int* tip = spinning() ? SPIN_TIPS[side < 0 ? 0 : 1][idle_f % 12]
                                    : IDLE_TIPS[side < 0 ? 0 : 1][idle_f % 12];
        float ix, iy;
        if (spinning()) {
            float dx = 62.0f - tip[0], dy = 62.0f - tip[1], d = hypotf(dx, dy);
            ix = tip[0] + dx / d * SEG; iy = tip[1] + dy / d * SEG;
        } else {
            ix = tip[0] + (side < 0 ? 12.0f : -15.0f); iy = tip[1] + 3.0f;
        }
        *ox = x + ((tip[0] + ix) * 0.5f - 76.0f) * 2.0f;
        *oy = y + ((tip[1] + iy) * 0.5f - 62.0f) * 2.0f;
        *ang = atan2f(tip[1] - iy, tip[0] - ix);
    }
    void tip(int side, float* ox, float* oy) const {   // a spinning blade's white tip
        const int* t = SPIN_TIPS[side < 0 ? 0 : 1][idle_f % 12];
        *ox = x + (t[0] - 76.0f) * 2.0f;
        *oy = y + (t[1] - 62.0f) * 2.0f;
    }
    static float edge_distance(float ox, float oy, float ux, float uy) {
        // Stop the returning blade inside the arena, even from a blade tip
        // pointing down near the floor. No culling before its return journey.
        float reach = BOLT_REACH;
        if (ux > EPS) reach = fminf(reach, (ARENA_W - EDGE - ox) / ux);
        if (ux < -EPS) reach = fminf(reach, (EDGE - ox) / ux);
        if (uy > EPS) reach = fminf(reach, (ARENA_H - EDGE - oy) / uy);
        if (uy < -EPS) reach = fminf(reach, (ARENA_TOP + EDGE - oy) / uy);
        return reach;
    }
    int blade_bars(float px, float py, BulletSpawn out[], int max) const {
        int n = 0;
        for (int side = -1; side <= 1; side += 2) {
            float ox, oy, ba; blade(side, &ox, &oy, &ba);
            float d = hypotf(px - ox, py - oy), a = aim_at(ox, oy, px, py);
            if (d < BLADE_CLEAR) continue;   // focus speed can clear the full rotating bar
            float reach = fminf(d + BLADE_EXTRA, edge_distance(ox, oy, cosf(a), sinf(a)));
            if (reach < CLEAR) continue;
            BulletSpawn b = mk(a, BLADE_SPEED, RADIUS, DAMAGE);
            b.accel = -BLADE_SPEED * BLADE_SPEED / (2.0f * reach);
            b.max_speed = BLADE_SPEED;
            b.half_len = BLADE_HALF; b.ang = ba;   // on the white blade, as drawn
            b.spin = spinning() ? SPIN_RATE : side * BLADE_SPIN;   // spinning, it keeps the blade's turn
            b.life = BLADE_LIFE; b.fade_out = true;
            if (n < max) { b.from = true; b.ox = ox; b.oy = oy; out[n++] = b; }
        }
        return n;
    }

public:
    OlgoiKhorkhoi() : Enemy(320, 160, 1200, {0.4f,1.0f,0.4f,0.75f,1.0f,1.0f,1.5f}) {}
    const char* name() const override { return "OLGOI-KHORKHOI"; }
    float fire_interval() const override { return TICK; }
    float phase2_at() const override { return PHASE2; }
    int move_facing() const override { return FACE_DOWN; }
    bool alt_pose() const override { return spinning(); }
    // The spin-up: the flap sheet, once, frame by idle frame.
    float flap_phase() const override { return winding() ? (up_n + 0.5f) / UP_FRAMES : -1.0f; }
    // Then the spin loop, from the frame the spin-up leads into.
    int anim_frame() const override { return spinning() ? (UP_TO + up_n - UP_FRAMES) % 12 : -1; }
    float contact_damage() const override { return DAMAGE; }
    bool sprite_hitbox() const override { return true; }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int max) override {
        // Enraged, the spin-up waits for the idle's first frame (it starts on
        // it); the frames are counted here, so the sheets change on the beat.
        if (up_n >= 0) up_n = spinning() ? UP_FRAMES + (up_n + 1 - UP_FRAMES) % 12 : up_n + 1;
        else if (ENRAGED && frame == 0) { up_n = 0; hold_t = -1.0f; blade_due = false; }   // bars forming on the still blades: dropped
        idle_f = spinning() ? anim_frame() : frame;
        if (winding() || !blade_due) return 0;   // none fly while it spins up
        // fire() precedes the frame callback: release here so a frame change
        // cannot leave a bar at the previous frame's blade position.
        blade_due = false;   // the next pair starts forming as this one flies (fire)
        if (stage() == 3) arc_fade = 0.0f;
        return blade_bars(px, py, out, max);
    }
    void update(float dt, float px, float py) override {
        int st = stage();
        float before = cycle_t;
        cycle_t += dt;
        if (cycle_t >= CYCLE) cycle_t -= CYCLE;
        venom_t -= dt;
        if (st == 1 && cycle_t < before && hold_t < 0.0f) hold_t = 0.0f;   // they form with the breath
        if (hold_t >= 0.0f && (hold_t += dt) >= HOLD) { hold_t = -1.0f; blade_due = true; }
        if (arc_fade >= 0.0f && (arc_fade += dt) >= ARC_FADE) arc_fade = -1.0f;
        ring_t -= dt;
        if (st >= 2) {
            blade_t -= dt;
            if (last_stage == 1) { blade_t = 0.0f; ring_t = RING_EVERY * 0.5f; }
        }
        if (st == 3) {
            bolt_wait -= dt;
            if (last_stage < 3) bolt_wait = 0.0f;
            if (bolt_t >= 0.0f) {
                bolt_t += dt;
                if (bolt_t >= BOLT_WARN + BOLT_HOT + BOLT_FADE) bolt_t = -1.0f;
            }
            if (bolt_wait <= 0.0f && bolt_t < 0.0f) {
                mouth(&bx, &by);
                bolt_wait = BOLT_EVERY;
                if (hypotf(px - bx, py - by) >= CLEAR) {
                    bolt_t = 0.0f;
                    bolt_aim = aim_at(bx, by, px, py);
                    bolt_dir = (px < ARENA_W * 0.5f ? -1 : 1) * (py >= by ? 1 : -1);
                }
            }
        }
        last_stage = st;
    }
    int held(Held out[], int max) const override {
        // Blinking on the blades as they form, quicker just before they fly.
        // Held solid in the moment between that and the frame it leaves on.
        if (hold_t < 0.0f && !blade_due) return 0;
        float step = hold_t < FAST_AT ? BLINK : BLINK_FAST;
        if (!blade_due && (int)(hold_t / step) % 2) return 0;
        int n = 0;
        for (int side = -1; side <= 1 && n < max; side += 2) {
            float ox, oy, ba; blade(side, &ox, &oy, &ba);
            out[n++] = { ox, oy, ba, BLADE_HALF, RADIUS };
        }
        return n;
    }
    void see_bars(const Seen* bars, int n) override {
        n_seen = n < MAX_SEEN ? n : MAX_SEEN;
        for (int i = 0; i < n_seen; i++) seen[i] = bars[i];
    }
    int telegraphs(TeleLine out[], int max) const override {
        int n = 0;
        // The charged blades: tip to tip across the head, marked, then live
        // until the bars fly, then breaking up.
        if (stage() == 3 && n < max) {
            float x0, y0, x1, y1;
            tip(-1, &x0, &y0); tip(1, &x1, &y1);
            float ht = blade_due ? HOLD : hold_t;
            if (ht >= ARC_MARK || arc_fade >= 0.0f) {
                TeleLine& L = out[n++];
                L = { x0, y0, x1, y1 };
                if (arc_fade >= 0.0f && ht < ARC_MARK) { L.stage = 2; L.fade = arc_fade / ARC_FADE; }
                else if (ht < ARC_HOT) L.stage = 3;
                else { L.stage = 1; L.hurt_w = ARC_WIDTH; }
            }
        }
        if (bolt_t < 0.0f) return n;
        bool warn = bolt_t < BOLT_WARN, hot = !warn && bolt_t < BOLT_WARN + BOLT_HOT;
        // The fork jumps to its bars in flight: thin arcs to each as it is
        // marked, then each one sparks while the fork burns.
        if (bolt_t >= BOLT_MARK && (warn || hot)) {
            for (int i = 0; i < n_seen && n < max; i++) {
                TeleLine& L = out[n++];
                if (warn) { L = { bx, by, seen[i].x, seen[i].y }; L.stage = 3; }
                else { L = { seen[i].x, seen[i].y, seen[i].x, seen[i].y }; L.stage = 1; L.orb = SPARK_R; L.hurt_w = SPARK_R - 4.0f; }
            }
        }
        for (int k = 0; k < BOLTS && n < max; ++k, ++n) {
            float turn = bolt_dir * BOLT_TURN * fmaxf(0.0f, fminf(bolt_t, BOLT_WARN + BOLT_HOT) - BOLT_MARK);
            float a = bolt_aim + turn + (k - BOLTS / 2) * BOLT_GAP;
            out[n] = { bx, by, bx + cosf(a) * BOLT_REACH, by + sinf(a) * BOLT_REACH };
            out[n].stage = warn ? (bolt_t < BOLT_MARK ? 3 : 0) : hot ? 1 : 2;
            out[n].hurt_w = hot ? BOLT_WIDTH : 0.0f;
            out[n].fade = warn || hot ? 0.0f : (bolt_t - BOLT_WARN - BOLT_HOT) / BOLT_FADE;
        }
        return n;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0, st = stage();
        float mx, my; mouth(&mx, &my);
        auto emit = [&](BulletSpawn b, float ox, float oy) {
            if (n >= max || hypotf(px - ox, py - oy) < CLEAR) return;
            b.from = true; b.ox = ox; b.oy = oy;
            out[n++] = b;
        };
        if (venom_t <= 0.0f) {
            venom_t = VENOM_EVERY;
            if (st >= 2 || cycle_t < BREATH) {
                float a = aim_at(mx, my, px, py);
                int w = st == 1 ? 2 : 1;                       // phase 1: a fan of five
                for (int k = -w; k <= w; ++k) {
                    BulletSpawn b = mk(a + k * VENOM_GAP, VENOM_SPEED, RADIUS, DAMAGE);
                    b.accel = VENOM_DECEL; b.min_speed = VENOM_FLOOR;
                    b.wave = k == 0 ? WAVE : -k * WAVE; b.wave_w = WAVE_W;
                    if (st >= 2 && k == 0) {
                        b.wave = 0.0f; b.homing = true; b.homing_timer = HOME_T;
                    }
                    emit(b, mx, my);
                }
            }
        }
        if (st >= 2 && spinning() && blade_t <= 0.0f && hold_t < 0.0f && !blade_due) { hold_t = 0.0f; blade_t = BLADE_EVERY; }
        if (ring_t <= 0.0f) {
            ring_t = st == 1 ? RING_EVERY * 1.4f : RING_EVERY;   // phase 1: rarer
            BulletSpawn b = mk(aim_at(mx, my, px, py), GLOB_SPEED, RADIUS, DAMAGE);
            b.shed_first = b.shed_every = SHED_T; b.shed_times = 1;
            b.shed_n = RING_N; b.shed_spread = TAU * (RING_N - 1.0f) / RING_N;
            b.shed_speed = RING_SPEED;
            emit(b, mx, my);
        }
        return n;
    }
};

// The zoureg (A Book of Creatures, from de Plancy): a snake a foot long of
// the Arabian desert that goes straight THROUGH rocks, trees, walls and
// bodies "like a hot knife through butter" -- whoever it passes through
// dies -- and can only be killed by cutting off its head while it SLEEPS.
// UPPER tier, 640 HP, molten-orange bullets. 44x29 sheets drawn 2x, four
// views (D, R, U; L = R mirrored), 260 ms a frame: the idle (6, coiled, its
// knife-blade head up) resting and asleep; its `alt` (24_zoureg_windup, 6:
// drawn back, white-hot) while it aims. (Its `flap`, 24_zoureg_dash, stays
// installed but unused: it dashes as a laser.)
// Bullet redo (the user, 2026-11-18), the same both phases:
//   Aim    -- it draws back white-hot (the alt) AIM_T s, facing straight
//             along its ROW or COLUMN (by turns), the way it will go: the
//             tell (no line: its sprite shows it). It fixes on where the
//             player stands along that line.
//   Dash   -- THROUGH the wall, AS A LASER (the user, 2026-11-18: "it moving
//             should basically be the laser"): the snake gone (opacity 0),
//             a laser's head -- its body, hurting as its body did -- streaks
//             off the long way, AWAY from the player, out through the arena's
//             edge and back in from the opposite one -- the same row or
//             column -- on round to where the player stood (a lap at least
//             DASH_MIN long), the lit beam behind it (hurts). Never stand in
//             its row or column. There it coils again, and the beam
//             DISSIPATES, oldest part first, spitting EMBERS out to both
//             sides a step apart all along it.
//   Chains -- below CHAIN2_AT of its HP it dashes in PAIRS, and in phase 2
//             in THREES: row, column, row, each dash's aim straight after the
//             last (still AIM_T, the tell), so both the player's lines get cut.
//   Rest   -- REST s coiled where it stopped -- a fan of SPIT_N molten spit
//             from its head at the player (not within SPIT_CLEAR px).
//   Sleep  -- after every DOZE_EVERY dashes it DOZES DOZE_T s, coiled and
//             still: its weakness (the lore) -- it takes DOZE_HURT times the
//             damage. No new pose: the idle.
// Phase 2 (half HP): it rests less, the embers come a step closer, and it
// sleeps less often.
// Fairness: the dash runs on its own row or column only, its facing shows
// which, and it reaches the player at the earliest AIM_T + DASH_MIN/DASH_V s
// after it starts drawing back; embers 20 px apart (16 in phase 2: 11 px
// clear), none within 60 px of the player; spit 0.18 rad apart.
class Zoureg : public Enemy {
    enum State { REST, AIM, DASH, DOZE };
    // Made harder after the user's play-test of 2026-11-18 ("too easy"):
    // a two-beat tell, chains of dashes, denser and faster embers, a wider
    // spit, fewer and shorter naps.
    static constexpr float AIM_T = 0.65f, DASH_V = 900.0f, DASH_MIN = 160.0f, FADE_T = 0.35f;   // the tell: 0.65 s (the user)
    static constexpr float REST1 = 0.52f, REST2 = 0.26f, STEP1 = 20.0f, STEP2 = 16.0f, EMBER_SPEED = 90.0f;
    static constexpr int   DOZE_EVERY1 = 6, DOZE_EVERY2 = 8, SPIT_N = 7;
    static constexpr float DOZE_T = 1.56f, DOZE_HURT = 1.5f, SPIT_GAP = 0.18f, SPIT_V = 120.0f, SPIT_CLEAR = 110.0f;
    static constexpr float CHAIN2_AT = 0.75f;                // below this share of its HP, phase 1 dashes in pairs
    static constexpr float MX = 44.0f, MY = 29.0f;           // half its frame drawn 2x: wholly off screen past this
    static constexpr float BELLY = (17.0f - 14.5f) * 2.0f;   // its underside as it dashes along a row: the cut runs under it
    static constexpr float TIP_R = 10.0f;                    // the laser's head while it dashes: its body
    State state = REST;
    float t = 0.0f;
    bool  horiz = false;                     // this dash along its row (else its column); they take turns
    float dir = 1.0f, togo = 0.0f;           // +1 right / down; px of the lap still to run
    int   dashes = 0, chain_left = 0;          // dashes since its last nap; dashes still to come in this chain
    bool  spit_due = false, embers = false;
    // The cut: up to four straight pieces (a lap wraps through the walls).
    struct Seg { float x0, y0, x1, y1; };
    Seg   seg[4];
    int   nseg = 0;
    float cut = -1.0f;                       // s the cut has been cooling (-1: none / still forming)

    float lo() const { return horiz ? -MX : ARENA_TOP - MY; }
    float hi() const { return horiz ? ARENA_W + MX : ARENA_H + MY; }
    float& u() { return horiz ? x : y; }
    float  line_off() const { return horiz ? BELLY : 0.0f; }
    void open_seg() {
        if (nseg < 4) { seg[nseg] = { x, y + line_off(), x, y + line_off() }; nseg++; }
    }
    int chain_len() const { return ENRAGED ? 3 : hp < max_hp * CHAIN2_AT ? 2 : 1; }
    void aim(float px, float py) {
        state = AIM; t = 0.0f;
        horiz = !horiz;
        float cur = horiz ? x : y;
        float tgt = horiz ? fminf(fmaxf(px, MX), ARENA_W - MX) : fminf(fmaxf(py, ARENA_TOP + MY), ARENA_H - MY);
        dir = tgt > cur ? -1.0f : 1.0f;                      // the long way: away from them, through the wall
        float P = hi() - lo();
        togo = dir < 0.0f ? cur - tgt : tgt - cur;
        togo = fmodf(togo + 2.0f * P, P);
        if (togo < DASH_MIN) togo += P;                      // already level with them: a whole lap
    }
public:
    Zoureg() : Enemy(320, 140, 640, {1.0f,0.75f,1.0f,1.25f,1.25f,1.5f,1.25f}) {}
    const char* name()          const override { return "ZOUREG"; }
    float       fire_interval() const override { return 0.02f; }
    bool        free_movement() const override { return true; }   // its dashes at full speed, through the walls
    float       armor()         const override { return state == DOZE ? DOZE_HURT : 1.0f; }   // asleep: its weakness
    bool  alt_pose()    const override { return state == AIM; }      // drawn back, white-hot: the warning
    float opacity(float, float) const override { return state == DASH ? 0.0f : 1.0f; }   // dashing it IS the laser (the user): unseen as a snake
    int   move_facing() const override {
        if (state != AIM && state != DASH) return -1;            // coiled: toward the player
        return horiz ? (dir > 0.0f ? FACE_RIGHT : FACE_LEFT) : (dir > 0.0f ? FACE_DOWN : FACE_UP);
    }
    int telegraphs(TeleLine out[], int max) const override {
        int n = 0;
        if (state != DASH && cut < 0.0f) return 0;
        for (int k = 0; k < nseg && n < max; k++) {
            TeleLine L{ seg[k].x0, seg[k].y0, seg[k].x1, seg[k].y1 };
            if (state == DASH) { L.stage = 1; L.hurt_w = 5.0f; }   // the laser it streaks along as: lit
            else { L.stage = 2; L.fade = fminf(cut / FADE_T, 1.0f); L.hurt_w = L.fade < 0.33f ? 5.0f : 0.0f; }   // dissipating, oldest first
            out[n++] = L;
        }
        if (state == DASH && n < max) {                          // its tip: the zoureg itself, hurting as its body did
            TeleLine T{ x, y + line_off(), x, y + line_off() };
            T.stage = 1; T.orb = TIP_R; T.hurt_w = TIP_R;
            out[n++] = T;
        }
        return n;
    }
    void update(float dt, float px, float py) override {
        t += dt;
        if (cut >= 0.0f && (cut += dt) >= FADE_T) { cut = -1.0f; nseg = 0; }
        switch (state) {
        case REST:
            if (t >= (ENRAGED ? REST2 : REST1)) { chain_left = chain_len() - 1; aim(px, py); }
            break;
        case DOZE:
            if (t >= DOZE_T) { chain_left = chain_len() - 1; aim(px, py); }
            break;
        case AIM:
            if (t >= AIM_T) { state = DASH; t = 0.0f; cut = -1.0f; nseg = 0; open_seg(); }
            break;
        case DASH: {
            float st = fminf(DASH_V * dt, togo);
            togo -= st;
            u() += dir * st;
            if (u() < lo() || u() >= hi()) {                     // out through the wall, in through the far one
                Seg& g = seg[nseg - 1];
                (horiz ? g.x1 : g.y1) = dir > 0.0f ? hi() : lo();
                u() += dir > 0.0f ? lo() - hi() : hi() - lo();
                open_seg();
                (horiz ? seg[nseg - 1].x0 : seg[nseg - 1].y0) = dir > 0.0f ? lo() : hi();
            }
            Seg& g = seg[nseg - 1];
            g.x1 = x; g.y1 = y + line_off();
            if (togo <= 0.0f) {                                  // there: the cut cools, spitting embers
                cut = 0.0f; embers = true;
                ++dashes;
                if (chain_left-- > 0) { aim(px, py); break; }    // a chain: straight into the next aim, across the last line
                if (dashes >= (ENRAGED ? DOZE_EVERY2 : DOZE_EVERY1)) { state = DOZE; dashes = 0; }   // asleep at once
                else { state = REST; spit_due = true; }
                t = 0.0f;
            }
            break;
        }
        }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (embers) {                                            // embers off the cooling cut: a pair every step, out to both sides
            embers = false;
            float step = ENRAGED ? STEP2 : STEP1;
            for (int k = 0; k < nseg; k++) {
                float dx = seg[k].x1 - seg[k].x0, dy = seg[k].y1 - seg[k].y0, len = hypotf(dx, dy);
                if (len < 1.0f) continue;
                float ux = dx / len, uy = dy / len, a = atan2f(uy, ux);
                for (float d = step * 0.5f; d < len && n + 2 <= max; d += step) {
                    float ox = seg[k].x0 + ux * d, oy = seg[k].y0 + uy * d;
                    if (ox < 0.0f || ox > ARENA_W || oy < ARENA_TOP || oy > ARENA_H) continue;   // off screen
                    if (hypotf(px - ox, py - oy) < 60.0f) continue;   // none beside a player who only just stepped clear
                    for (int side = -1; side <= 1; side += 2) {
                        BulletSpawn b = mk(a + side * PI / 2, EMBER_SPEED, 2.5f, 5.0f);
                        b.from = true; b.ox = ox; b.oy = oy; b.flash_in = true;
                        out[n++] = b;
                    }
                }
            }
        }
        if (spit_due) {                                          // coiled again: molten spit from its head
            spit_due = false;
            float hx = x, hy = y - 22.0f;
            if (hypotf(px - hx, py - hy) >= SPIT_CLEAR) {
                float a = aim_at(hx, hy, px, py);
                for (int k = 0; k < SPIT_N && n < max; k++) {
                    BulletSpawn b = mk(a + (k - (SPIT_N - 1) * 0.5f) * SPIT_GAP, SPIT_V, 2.5f, 5.0f);
                    b.from = true; b.ox = hx; b.oy = hy;
                    out[n++] = b;
                }
            }
        }
        return n;
    }
};

// A reflected beam: segs segments from (bx, by) along a, each reflected
// where the last meets the arena's edge -- traced once and never retargeted,
// so every mark shows the beam's whole path (Alber's lightning, the
// Myrmecoleon's pit walls, the Angont's tongue).
static void reflect_beam(float bx, float by, float a, int segs, Enemy::TeleLine* seg) {
    const float EPS = 0.001f;
    float ux = cosf(a), uy = sinf(a);
    for (int k = 0; k < segs; ++k) {
        float dx = fabsf(ux) < EPS ? 1.0f / EPS / EPS : ((ux > 0.0f ? ARENA_W : 0.0f) - bx) / ux;
        float dy = fabsf(uy) < EPS ? 1.0f / EPS / EPS : ((uy > 0.0f ? ARENA_H : (float)ARENA_TOP) - by) / uy;
        float d = fminf(dx, dy);
        float nx = fminf(fmaxf(bx + ux * d, 0.0f), (float)ARENA_W);
        float ny = fminf(fmaxf(by + uy * d, (float)ARENA_TOP), (float)ARENA_H);
        seg[k] = { bx, by, nx, ny };
        if (dx <= dy + EPS) ux = -ux;
        if (dy <= dx + EPS) uy = -uy;
        bx = nx; by = ny;
    }
}

// The ant-lion of the bestiaries, from straight in front (the user): a lion
// for a father and an ant for a mother, so it can eat neither meat nor grain,
// and starves. The real ant-lion waits at the bottom of a sand funnel and
// snaps at whatever slides in. SEVERE tier, 680 HP, sand-gold bullets. BIG
// sheet (98x79, one view, 5 frames): the ant abdomen wagging behind the mane,
// the mouth shutting and opening, a drop of drool falling on frame 3. It
// never moves -- it is the bottom of its pit.
// Pattern A -- SAND FUNNEL: two families of grains spiral off the abdomen,
//              one turning each way: interlocking spiral arms, a lattice of
//              diamond cells to weave through. The turn sways, so no lane
//              stays open.
// Pattern B -- LEG SNARE: the four knees whip beaded, curling streams down
//              and in, left and right mirrored, scissoring across the floor:
//              slip between the beads as they pass. Hollow ricochets off the
//              outer knees fold the side walls back in.
// Pattern C -- DROOL: during the funnel every other drop that falls lands as
//              three mines on an arc under the jaw, launching one by one at
//              the player: sidesteps while weaving.
// Phase 2 (half HP) -- STARVING: funnel and snare run at once (fewer arms,
// the outer knees alone, a faster turn). Every third cycle is the PIT: the
// jaws hold open for mirrored pairs of beams that reflect twice off the walls
// (marked, then hot), the funnel still turning, the safe wedge between them
// moving from pair to pair. Its drool rings the pit with six mines.
// Eased after the user's first F4 run (20.6 hits/min, above every BOSS1):
// slower grains and whips, wider bead gaps, sparser ricochets and mines --
// the same shapes (the user: "i love the style tho"). Eased again after the
// 2026-10-31 run (18.3, 28 in phase 2): phase 2 turns slower, rests longer
// between cycles and rings the pit with fewer mines.
class Myrmecoleon : public Enemy {
    static constexpr float CX = 49.0f, CY = 39.5f;                 // the frame's middle, art px
    static constexpr float BALL_X = 48.0f, BALL_Y = 10.0f;         // the abdomen
    static constexpr float MOUTH_X = 49.0f, MOUTH_Y = 52.0f;
    static constexpr float DROOL_X = 52.0f, DROOL_Y = 58.0f;       // frame 3's fallen drop
    static constexpr float HALF_PI = 1.5707963f;
    static constexpr float FUNNEL_T = 4.0f, SNARE_T = 3.0f, REST1 = 0.6f;
    static constexpr float CYCLE2 = 4.0f, REST2 = 0.9f, BEAM2_AT = 2.0f;
    static constexpr int   ARMS1 = 3, ARMS2 = 2, PIT_EVERY = 3;
    static constexpr float GRAIN_EVERY = 0.09f, GRAIN_SPEED = 95.0f;
    static constexpr float SPIN1 = 1.5f, SPIN2 = 1.6f, SWAY = 0.5f, SWAY_W = 0.9f;
    static constexpr float BEAD_EVERY = 0.08f, WHIP_SPEED = 115.0f, WHIP_CURL = 0.45f;
    static constexpr int   BEAD_ON = 4, BEAD_LEN = 9;               // beads on, of each run: the rest is the gap
    static constexpr float WHIP_FROM = 2.67f, WHIP_TO = 1.73f;      // the left knees' heading over a cycle (down-left to down)
    static constexpr float INNER_TILT = 0.3f;                       // the inner knees aim that much nearer straight down
    static constexpr float RICO_EVERY = 0.7f, RICO_SPEED = 150.0f, RICO_AIM = 2.5f, RICO_GAP = 0.18f;
    static constexpr int   DROOL_N1 = 3, DROOL_N2 = 6, RING_EVERY = 3, DROP_EVERY = 2;
    static constexpr float DROOL_R1 = 60.0f, DROOL_ARC = 0.6f, DROOL_R2 = 110.0f, RING_DROP = 20.0f;
    static constexpr float MINE_WAIT = 1.1f, MINE_STAGGER = 0.25f, RING_STAGGER = 0.12f, MINE_SPEED = 170.0f;
    static constexpr float BEAM_MARK = 0.35f, BEAM_WARN = 0.95f, BEAM_HOT = 0.55f, BEAM_FADE = 0.2f;
    static constexpr float BEAM_WIDTH = 3.5f, SPLAY0 = 0.45f, SPLAY_STEP = 0.3f;
    static constexpr int   BEAM_SEGMENTS = 3, SPLAYS = 3;
    static constexpr float RADIUS = 3.0f, MINE_R = 4.0f, DAMAGE = 5.0f, CLEAR = 64.0f;
    enum Mode { FUNNEL, SNARE, STARVE, PIT, REST };
    TeleLine beam[2 * BEAM_SEGMENTS] = {};
    Mode mode = FUNNEL, last = FUNNEL;
    int cycles2 = 0, drops = 0, idle_f = 0, beads = 0, splay_k = 0, beams_fired = 0;
    float step_t = 0.0f, clock = 0.0f, spin = 0.0f, grain_t = 0.0f, bead_t = 0.0f, rico_t = 0.0f, beam_t = -1.0f;
    bool drop_due = false;

    bool beam_active() const { return beam_t >= 0.0f; }
    bool funnel_on() const { return mode == FUNNEL || mode == STARVE || mode == PIT; }
    bool snare_on() const { return mode == SNARE || mode == STARVE; }
    float length(Mode m) const {
        return m == FUNNEL ? FUNNEL_T : m == SNARE ? SNARE_T : m == REST ? (ENRAGED ? REST2 : REST1) : CYCLE2;
    }
    // Art px (drawn 2x about its middle) -> screen, riding its breath: the
    // whole of it sinks on its planted feet (25_myrmecoleon_design.py).
    void at(float ax, float ay, float* ox, float* oy) const {
        static const float SINK[5] = { 0, 1, 2, 1, 0 };
        float s = beam_active() ? 0.0f : SINK[idle_f % 5];
        *ox = x + (ax - CX) * 2.0f; *oy = y + (ay + s - CY) * 2.0f;
    }
    void knee(int k, float* ox, float* oy) const {   // outer left, inner left, outer right, inner right
        static const float KX[4] = { 10, 14, 87, 83 }, KY[4] = { 18, 38, 18, 38 };
        at(KX[k], KY[k], ox, oy);
    }
    // The pit walls: a mirrored pair out of the open jaws, splayed wider each
    // pair, so the wedge left between them moves.
    void pit_beams(float px, float py) {
        ++beams_fired;
        float mx, my;
        at(MOUTH_X, MOUTH_Y, &mx, &my);
        if (hypotf(px - mx, py - my) < CLEAR) return;
        float splay = SPLAY0 + SPLAY_STEP * (splay_k++ % SPLAYS);
        reflect_beam(mx, my, HALF_PI - splay, BEAM_SEGMENTS, beam);
        reflect_beam(mx, my, HALF_PI + splay, BEAM_SEGMENTS, beam + BEAM_SEGMENTS);
        beam_t = 0.0f;
    }
    void advance(float px, float py) {
        if (mode != REST) { last = mode; mode = REST; }
        else if (ENRAGED) mode = ++cycles2 % PIT_EVERY == 0 ? PIT : STARVE;
        else mode = last == FUNNEL ? SNARE : FUNNEL;
        step_t = 0.0f;
        beams_fired = 0;
        if (mode == PIT) pit_beams(px, py);
    }

public:
    Myrmecoleon() : Enemy(320, 160, 680, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "MYRMECOLEON"; }
    int         move_facing()   const override { return FACE_DOWN; }   // one drawn view
    float       fire_interval() const override { return 1.0f / 60.0f; }
    int         anim_frame()    const override { return beam_active() ? 0 : -1; }   // the jaws held open
    int telegraphs(TeleLine out[], int max) const override {
        if (!beam_active()) return 0;
        bool warn = beam_t < BEAM_WARN, hot = !warn && beam_t < BEAM_WARN + BEAM_HOT;
        int n = 0;
        for (; n < 2 * BEAM_SEGMENTS && n < max; ++n) {
            out[n] = beam[n];
            out[n].stage = warn ? (beam_t < BEAM_MARK ? 3 : 0) : hot ? 1 : 2;
            out[n].hurt_w = hot ? BEAM_WIDTH : 0.0f;
            out[n].fade = warn || hot ? 0.0f : (beam_t - BEAM_WARN - BEAM_HOT) / BEAM_FADE;
        }
        return n;
    }
    int on_idle_frame(int frame, float, float, BulletSpawn[], int) override {
        idle_f = frame;
        if (frame == 3) drop_due = ENRAGED ? ++drops % RING_EVERY == 0 : mode == FUNNEL && ++drops % DROP_EVERY == 0;
        return 0;
    }
    void update(float dt, float px, float py) override {
        clock += dt; step_t += dt;
        spin += dt * ((ENRAGED ? SPIN2 : SPIN1) + SWAY * sinf(clock * SWAY_W));
        grain_t -= dt; bead_t -= dt; rico_t -= dt;
        if (!funnel_on()) grain_t = 0.0f;
        if (!snare_on()) { bead_t = rico_t = 0.0f; beads = 0; }
        if (beam_active() && (beam_t += dt) >= BEAM_WARN + BEAM_HOT + BEAM_FADE) beam_t = -1.0f;
        if (mode == PIT && beams_fired < 2 && step_t >= BEAM2_AT) pit_beams(px, py);
        if (step_t >= length(mode)) advance(px, py);
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        auto emit = [&](BulletSpawn b, float ox, float oy) {
            if (n >= max || hypotf(px - ox, py - oy) < CLEAR) return;
            b.from = true; b.ox = ox; b.oy = oy;
            out[n++] = b;
        };
        if (funnel_on() && grain_t <= 0.0f) {
            grain_t += GRAIN_EVERY;
            int arms = ENRAGED ? ARMS2 : ARMS1;
            float bx, by;
            at(BALL_X, BALL_Y, &bx, &by);
            for (int i = 0; i < arms; ++i)
                for (int turn = -1; turn <= 1; turn += 2) {
                    float a = turn * spin + i * TAU / arms + (turn > 0 ? 0.0f : PI / arms);
                    emit(mk(a, GRAIN_SPEED, RADIUS, DAMAGE), bx, by);
                }
        }
        if (snare_on() && bead_t <= 0.0f) {
            bead_t += BEAD_EVERY;
            if (beads++ % BEAD_LEN < BEAD_ON) {
                float f = fminf(step_t / length(mode), 1.0f);
                float left = WHIP_FROM + (WHIP_TO - WHIP_FROM) * f;
                for (int k = 0; k < 4; k += mode == STARVE ? 2 : 1) {   // starving, the outer knees alone
                    bool right = k >= 2, inner = k & 1;
                    float a = left - (inner ? INNER_TILT : 0.0f);
                    BulletSpawn w = mk(right ? PI - a : a, WHIP_SPEED, RADIUS, DAMAGE);
                    w.orbit_w = right ? WHIP_CURL : -WHIP_CURL;   // both curl in toward the floor's middle
                    float kx, ky;
                    knee(k, &kx, &ky);
                    emit(w, kx, ky);
                }
            }
        }
        if (snare_on() && rico_t <= 0.0f) {
            rico_t += RICO_EVERY;
            for (int k = 0; k <= 2; k += 2) {
                float kx, ky;
                knee(k, &kx, &ky);
                for (int i = -1; i <= 1; ++i) {
                    float a = RICO_AIM + i * RICO_GAP;
                    emit(mkb(k ? PI - a : a, RICO_SPEED, RADIUS, DAMAGE), kx, ky);
                }
            }
        }
        if (drop_due) {
            drop_due = false;
            float dx, dy;
            at(DROOL_X, DROOL_Y, &dx, &dy);
            int m = ENRAGED ? DROOL_N2 : DROOL_N1;
            for (int i = 0; i < m; ++i) {
                float a = ENRAGED ? spin + i * TAU / m : HALF_PI + (i - 1) * DROOL_ARC;
                float r = ENRAGED ? DROOL_R2 : DROOL_R1;
                float cx = ENRAGED ? x : dx, cy = ENRAGED ? y + RING_DROP : dy;
                BulletSpawn mine = mk(a, 0.0f, MINE_R, DAMAGE);
                mine.delay = MINE_WAIT + i * (ENRAGED ? RING_STAGGER : MINE_STAGGER);
                mine.launch_speed = MINE_SPEED;
                emit(mine, cx + cosf(a) * r, cy + sinf(a) * r);
            }
        }
        return n;
    }
};

// The akhekh of Egyptian art (A Book of Creatures): an antelope with bird's
// wings and a falcon's head crowned with three uraei -- the royal cobras,
// each with its sun disc -- and sometimes a serpent's tail; a creature of the
// desert's edge, an ally of Set. UPPER tier, 650 HP, sun-gold bullets. MEDIUM
// sheet, 8 views, {0, 1, 0, 2} at 260 ms -- a wingbeat every 1.04 s: frame 1
// the wings raised, frame 2 the downstroke. Every shot at one pace, SPEED.
// It FLIES (the user, 2026-11-18: "flying around a bit more"): a slow figure
// of eight across the upper arena (FLY_RX x FLY_RY about FLY_X, FLY_Y, a
// lap every FLY_T s), holding back while the player is within FLY_NEAR px.
// Its own shots are LOCKED to it (the user: "the bullets should lock with the
// position of the enemy"): the shield and the uraei's rays are puppets
// (BulletSpawn::puppet) placed round where it is every frame; the feathers
// and the chaos water leave from where it is and fly free.
// Round it always turns a SHIELD (the user): a ring of SHIELD_N shots
// spinning at SHIELD_R, and every pattern flies out of that ring --
// Phase 1:
//   Uraei -- THE THREE URAEI, its crown's royal cobras: three arms of cobra
//            venom (venom green, URAEUS_RGB), one off each WING TIP and the TAIL TIP (the
//            user, 2026-11-18; as drawn on the frame shown), wheeling round,
//            turning with the shield -- a sun's rays; a shot down each
//            every ARM_EVERY s.
//   Wings -- every downstroke (idle frame 2) a fan of feathers out of its body,
//            one each side of the player, curling in toward each other as they fly, mirror
//            images: a pair of wings drawn in shots.
// Phase 2 (half HP) -- Set's CHAOS WATER (the lore: Set's ally, of darkness
//   and the waters of chaos): as many arms again wheeling the other way (the
//   rays cross), wider wing fans, and a ring of dark water (CHAOS_RGB)
//   spiralling out
//   of it as its wings rise (frame 1), every other wingbeat.
// Every shot starts at its body and moves out from there -- nothing pops in
// away from it (the user). Eased (the user, 2026-11-18: "both phases need
// to be easier"): ARMS rays a set, an 18-shot shield, fans of FAN1 / FAN2,
// the chaos water every other beat -- ~30% fewer shots a second.
class Akhekh : public Enemy {
    static constexpr float SPEED = 100.0f, ARM_EVERY = 0.125f;  // a shot down each arm every 0.125 s (the user: "less dense", then "slightly more dense")
    static constexpr float FLY_X = 320.0f, FLY_Y = 130.0f, FLY_RX = 140.0f, FLY_RY = 35.0f, FLY_T = 12.48f, FLY_NEAR = 150.0f;   // a lap of 12 wingbeats; at most ~70 px/s
    static constexpr int   URAEUS_RGB = 0x58d854, CHAOS_RGB = 0x1848b8;   // cobra venom; Set's dark water (white cores, as every shot)
    static constexpr int   ARM_SLOT0 = 64;                   // puppet slots: 0..SHIELD_N-1 the shield, then the rays' shots
    static constexpr float SHIELD_R = 60.0f, SHIELD_W = 0.92f, SHIELD_FORM = 0.8f;   // the arms leave from it, so they wheel at its pace
    static constexpr int   SHIELD_N = 18;            // 18 (was 24): easier (the user, 2026-11-18)
    static constexpr int   ARMS = 3, FAN1 = 8, FAN2 = 11;   // an arm off each tip; feathers a fan (were 9 / 13, then 7 / 10)
    // The arms' three tips -- LEFT WING, RIGHT WING, TAIL (the user: "from the
    // tail wings end points") -- screen px from the frame's middle, by the
    // view drawn (D DR R UR U UL L DL) and the idle frame (0 1 2).
    // Measured by sprites (2026-11-18). From the side (R, L) one wing patch
    // covers both: its one tip stands for both wings.
    static constexpr float TIP[8][3][3][2] = {
        { { { -43, -20 }, { 43, -20 }, { 29, 32 } }, { { -37, -20 }, { 35, -20 }, { 29, 32 } }, { { -45, 8 }, { 45, 8 }, { 25, 42 } } },   // D
        { { { -33, -14 }, { 25, -24 }, { 21, 30 } }, { { -33, -2 }, { 27, -18 }, { 25, 28 } }, { { -31, 8 }, { 25, 2 }, { 23, 30 } } },   // DR
        { { { -13, -14 }, { -13, -14 }, { 3, 32 } }, { { -17, -8 }, { -17, -8 }, { -25, 32 } }, { { -19, 16 }, { -19, 16 }, { -23, 28 } } },   // R
        { { { -33, -20 }, { 33, -12 }, { -29, 36 } }, { { -35, -16 }, { 37, 2 }, { -29, 34 } }, { { -39, -4 }, { 35, 20 }, { -29, 32 } } },   // UR
        { { { -43, -18 }, { 43, -18 }, { -33, 30 } }, { { -33, -14 }, { 33, -14 }, { -33, 36 } }, { { -21, 12 }, { 21, 12 }, { -33, 38 } } },   // U
        { { { -33, -12 }, { 33, -20 }, { 29, 36 } }, { { -37, 2 }, { 35, -16 }, { 29, 34 } }, { { -35, 20 }, { 39, -4 }, { 29, 32 } } },   // UL
        { { { 13, -14 }, { 13, -14 }, { -3, 32 } }, { { 17, -8 }, { 17, -8 }, { 25, 32 } }, { { 19, 16 }, { 19, 16 }, { 9, 24 } } },   // L
        { { { -25, -24 }, { 33, -14 }, { -21, 30 } }, { { -27, -18 }, { 33, -2 }, { -25, 28 } }, { { -25, 2 }, { 31, 8 }, { -23, 30 } } },   // DL
    };
    static constexpr int   RAY_LOG = 128;            // the tips each stream shot left from, kept this many shots back (~19 s)
    float ray_tip[RAY_LOG][ARMS][2] = {};
    float ray_born[RAY_LOG] = {};            // when each stream shot left (its clock t) -- not when it was due: the
                                             // fight holds its fire a moment at the start (the opening grace), and
                                             // shots placed from when they were due popped in already out (the user)
    float shield_t0 = 0.0f;                  // when the shield began to open (likewise)
    float arm_t = 0.0f, t = 0.0f, fly = 0.0f, px_ = 320.0f, py_ = 400.0f;
    int   arm_i = 0, beats = 0, idle_f = 0;        // the rays' shots so far; wingbeats so far; the idle frame shown
    bool  shield_out = false, chaos_due = false;

    float spin() const { return t * SHIELD_W; }              // the shield's turn now
    void  on_ring(float a, float* ox, float* oy, float r = SHIELD_R) const { *ox = x + cosf(a) * r; *oy = y + sinf(a) * r; }
    // A ray's shot, from its puppet slot: shot i of the stream (one every
    // ARM_EVERY s), arm k (its tip), the counter-turning set (phase 2) or
    // not. Where it is now: out along its heading from the tip it left (as
    // drawn when it left), carried with where the akhekh is NOW.
    void ray_at(int slot, float* ox, float* oy) const {
        int q = slot - ARM_SLOT0, i = q / 6, k = (q % 6) / 2;
        bool counter = q & 1;
        float born = ray_born[i % RAY_LOG], a = (counter ? -born * SHIELD_W + PI / ARMS : born * SHIELD_W) + k * (TAU / ARMS);
        float r = SPEED * (t - born);
        const float* tip = ray_tip[i % RAY_LOG][k];
        *ox = x + tip[0] + cosf(a) * r; *oy = y + tip[1] + sinf(a) * r;
    }
public:
    Akhekh() : Enemy(320, 130, 650, {0.5f,0.5f,0.75f,0.5f,1.5f,1.0f,1.5f}) {}
    const char* name()          const override { return "AKHEKH"; }
    int         breath_frame()  const override { return 2; }       // the downstroke
    float       fire_interval() const override { return 0.02f; }   // the shield, arms and chaos water on their own clocks
    // Where its puppets are this frame: the shield round it, the rays out of it.
    bool puppet_at(int slot, float* ox, float* oy) const override {
        if (slot < SHIELD_N) {
            float u = fminf((t - shield_t0) / SHIELD_FORM, 1.0f), r = SHIELD_R * (1.0f - (1.0f - u) * (1.0f - u));   // opening out, easing
            on_ring(spin() + slot * (TAU / SHIELD_N), ox, oy, r);
            return true;
        }
        ray_at(slot, ox, oy);
        return *ox > -20.0f && *ox < ARENA_W + 20.0f && *oy > ARENA_TOP - 20.0f && *oy < ARENA_H + 20.0f;   // gone once off the arena
    }
    void update(float dt, float px, float py) override {
        t += dt; arm_t += dt; px_ = px; py_ = py;
        // The figure of eight, held back while the player is near its body.
        float d = hypotf(px - x, py - y);
        fly += dt * fminf(fmaxf((d - FLY_NEAR) / 60.0f, 0.0f), 1.0f);
        float w = TAU / FLY_T;
        x = FLY_X + FLY_RX * sinf(w * fly);
        y = FLY_Y + FLY_RY * sinf(2.0f * w * fly);
    }
    int on_idle_frame(int f, float, float, BulletSpawn[], int) override {
        idle_f = f;
        if (f == 1 && ENRAGED && beats++ % 2 == 0) chaos_due = true;   // its wings rise: the chaos water, every other beat (easier, the user)
        return 0;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (!shield_out && max >= SHIELD_N) {
            // The shield: a ring opening out of it to SHIELD_R and spinning
            // there for the whole fight.
            shield_out = true;
            shield_t0 = t;                                       // it opens from its body NOW
            arm_t = fminf(arm_t, ARM_EVERY);                     // and the rays start now too, no backlog
            for (int k = 0; k < SHIELD_N; k++) {                 // puppets: held round it wherever it flies
                BulletSpawn b = mk(0.0f, 0.0f, 3.0f, 5.0f);
                b.from = true; puppet_at(k, &b.ox, &b.oy);
                b.puppet = k;
                out[n++] = b;
            }
        }
        while (arm_t >= ARM_EVERY && n + 6 <= max) {
            // The three uraei: an arm of venom off each tip, wheeling with the shield (in
            // phase 2 three more the other way) -- each shot starting at its
            // tip as drawn now.
            arm_t -= ARM_EVERY;
            int i = arm_i++, v = face8(facing_toward(px_ - x, py_ - y));
            ray_born[i % RAY_LOG] = t;                           // it leaves its tip now
            for (int k = 0; k < ARMS; k++) {
                ray_tip[i % RAY_LOG][k][0] = TIP[v][idle_f % 3][k][0];
                ray_tip[i % RAY_LOG][k][1] = TIP[v][idle_f % 3][k][1];
            }
            for (int k = 0; k < ARMS; k++)
                for (int c = 0; c <= (ENRAGED ? 1 : 0); c++) {   // puppets: the rays carried with it as it flies
                    BulletSpawn b = mk(0.0f, 0.0f, 2.5f, 5.0f);
                    b.puppet = ARM_SLOT0 + i * 6 + k * 2 + c;
                    b.color = URAEUS_RGB;
                    b.from = true; ray_at(b.puppet, &b.ox, &b.oy);
                    out[n++] = b;
                }
        }
        if (chaos_due && n + SHIELD_N <= max) {
            // Set's chaos water: a ring out of its body, spiralling out.
            chaos_due = false;
            for (int k = 0; k < SHIELD_N; k++) {
                float a = spin() + k * (TAU / SHIELD_N);
                BulletSpawn b = mk(a, SPEED * 0.8f, 2.5f, 5.0f);
                b.from = true; b.ox = x; b.oy = y;                // out of its body, through the shield (no pop-in)
                b.orbit_w = 0.7f;
                b.color = CHAOS_RGB;                              // colour only: a wave would not ride on its spiral (orbiting shots don't wave)
                out[n++] = b;
            }
        }
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int max) override {
        // The downstroke: a fan of feathers off each side of the shield,
        // curling in toward each other -- mirror images.
        int fan = ENRAGED ? FAN2 : FAN1, n = 0;
        float down = aim_at(x, y, px, py), lx = x, ly = y, rx = x, ry = y;   // out of its body (no pop-in, the user)
        for (int k = 0; k < fan && n + 2 <= max; k++) {
            float off = (k - (fan - 1) * 0.5f) * 0.12f;
            BulletSpawn l = mk(down + 0.25f + off, SPEED * 1.1f, 2.5f, 5.0f);  // the left wing's fan, leaning just left of the player
            l.from = true; l.ox = lx; l.oy = ly; l.orbit_w = 0.45f;           // ...curling in (clockwise: back toward the middle)
            BulletSpawn r = mk(down - 0.25f - off, SPEED * 1.1f, 2.5f, 5.0f);
            r.from = true; r.ox = rx; r.oy = ry; r.orbit_w = -0.45f;
            out[n++] = l; out[n++] = r;
        }
        return n;
    }
};

// The grootslang ("great snake") of South Africa (A Book of Creatures): an
// enormous serpent with an elephant's head, made in the first days when the
// gods were still learning; it lurks in a bottomless cave said to be full of
// diamonds, and lures elephants -- and people -- to their deaths. HARD tier,
// 800 HP, diamond-white bullets. 67x59 sheets, five poses of 260 ms: a rest
// loop, and a trunk loop shown only while it shoots diamonds. Coiled in its mound, always facing
// front. Every shot leaves from the part of it that makes it (the user): its
// tusks, its trunk, its rattle. Every shot at one pace, SPEED.
// Phase 1:
//   Tusks    -- off each tusk tip all the while, a stream sweeping slowly to
//               and fro, curling in toward the middle as it flies -- the two
//               mirror images, tusk-curved arcs crossing; in dashes of three.
//   Diamonds -- every other swing of the trunk (idle frame 2) it shoots a
//               burst of DIAMONDS from its cave out of the trunk's tip (the
//               user): diamond outlines of shots, one after another, each
//               thrown wide of the player
//               -- to one side, then the other -- and ARCHING round toward
//               where the player is now (bending for GEM_BEND s, then
//               straight on; committing close in, so a sidestep beats it),
//               turning slowly as it flies.
// Phase 2 (half HP) -- the rattle: its rattlesnake tail buzzes a three-armed
//   spiral off its tip all the while, and the trunk shoots more diamonds.
class Grootslang : public Enemy {
    static constexpr float SPEED = 95.0f, TUSK_EVERY = 0.08f, SWEEP = 0.6f, SWEEP_PACE = 1.1f, CURL = 0.5f;
    static constexpr float RATTLE_EVERY = 0.07f, RATTLE_TURN = 0.29f, GEM_R = 18.0f, GEM_EVERY = 0.2f, GEM_WIDE = 0.95f, GEM_BEND = 1.1f;   // GEM_WIDE: how far off the player each is thrown (rad), before it arches in
    static constexpr int   GEM_N = 16;                         // a diamond: 4 corners, 3 shots along each side
    float t = 0.0f, tusk_t = 0.0f, rattle_t = 0.0f, rattle_a = 0.0f;
    int   tusk_k = 0, gem_left = 0, swings = 0;
    // How far its drawn tips move on each idle frame (art/enemies/anim/27_grootslang/build.py): its head sinks as it
    // breathes -- TSINK in the trunk loop -- and the rattle shakes. Art px.
    static constexpr float SINK[5] = { 0, 1, 2, 1, 0 }, TSINK[5] = { 0, 0, 1, 0, 1 }, SHAKE[5] = { 0, 1, -1, 1, -1 };
    int   cur = 0;                                             // the idle frame showing
    float gem_t = 0.0f;

    void at(float fx, float fy, float* ox, float* oy) const {   // art px (67x59, drawn 2x about its middle) -> screen
        *ox = x + (fx - 33.5f) * 2.0f; *oy = y + (fy - 29.5f) * 2.0f;
    }
public:
    Grootslang() : Enemy(320, 150, 800, {0.75f,1.5f,0.75f,1.5f,1.25f,1.0f,1.0f}) {}
    const char* name()          const override { return "GROOTSLANG"; }
    int         move_facing()   const override { return FACE_DOWN; }
    float       fire_interval() const override { return 0.02f; }   // the tusks and the rattle on their own clocks
    int on_idle_frame(int frame, float, float, BulletSpawn[], int) override { cur = frame; return 0; }
    // The trunk loop: up on the frame before a burst (breathe, frame 2), down on the frame 0 after it.
    bool alt_pose() const override { return cur == 1 ? !(swings & 1) : (swings & 1); }
    void update(float dt, float, float) override { t += dt; tusk_t += dt; gem_t += dt; if (ENRAGED) rattle_t += dt; }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        while (tusk_t >= TUSK_EVERY && n + 2 <= max) {
            // The tusks: a sweeping stream off each tip, curling in, mirrored.
            tusk_t -= TUSK_EVERY;
            if (tusk_k++ % 6 >= 3) continue;                       // in dashes of three: gaps to slip through
            float w = SWEEP * sinf((t - tusk_t) * SWEEP_PACE);
            for (int side = 0; side < 2; side++) {
                float tx, ty;
                at(side ? 35.5f : 22.5f, 31.5f + (alt_pose() ? TSINK : SINK)[cur], &tx, &ty);   // the middle of each tusk's tip pixel
                float a = PI / 2 + (side ? -0.6f - w : 0.6f + w);  // leaning out its own side...
                BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = tx; b.oy = ty;
                b.orbit_w = side ? CURL : -CURL;                   // ...curling back in, like a tusk
                out[n++] = b;
            }
        }
        if (gem_left > 0 && gem_t >= GEM_EVERY && n + GEM_N <= max) {
            // The diamonds: one more out of the trunk's tip, thrown wide of
            // the player -- one side, then the other -- and arching in on
            // where they are now.
            static float sx[GEM_N], sy[GEM_N];
            static bool built = false;
            if (!built) { built = true; gem_points(GEM_R, sx, sy); }
            gem_t = 0.0f;
            int side = (gem_left-- & 1) ? -1 : 1;
            float mx, my;
            if (cur) at(28.5f, 32.5f, &mx, &my);                   // the trunk's tip, curled up
            else     at(33.5f, 47.5f, &mx, &my);                   // ...and coming down (the burst's last)
            int m = shape_shots(mx, my, aim_at(mx, my, px, py) + side * GEM_WIDE, SPEED, side * 1.0f, 0.45f, sx, sy, GEM_N, out + n);
            for (int q = n; q < n + m; q++) { out[q].homing = true; out[q].homing_timer = GEM_BEND; }   // the whole diamond bends toward them (a formation homing)
            n += m;
        }
        if (ENRAGED) {
            float rx, ry;
            at(58.5f + SHAKE[cur], 0.5f, &rx, &ry);   // the rattle's tip
            while (rattle_t >= RATTLE_EVERY && n + 3 <= max) {
                // The rattle: a three-armed spiral buzzing off its tail.
                rattle_t -= RATTLE_EVERY;
                rattle_a += RATTLE_TURN;
                for (int k = 0; k < 3; k++) {
                    BulletSpawn b = mk(rattle_a + k * (TAU / 3), SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = rx; b.oy = ry;
                    out[n++] = b;
                }
            }
        }
        return n;
    }
    int breathe(float, float, BulletSpawn[], int) override {
        // The trunk swings: every other swing it shoots a burst of diamonds
        // (fire() throws them) -- a burst, then a swing's rest: an unbroken
        // stream of them following the player ran the bot into a corner.
        if (swings++ & 1) return 0;
        gem_left = ENRAGED ? 6 : 5;
        gem_t = GEM_EVERY;
        return 0;
    }
};

// ── Wasteland enemies (IDs 28–34) ─────────────────────────────────────────────

// The opimachus, "ophiomachus", the SNAKE-FIGHTER (A Book of Creatures):
// Leviticus's chargol, a locust or cricket said to fight and kill snakes --
// it latches on just below a snake's head, can't be pulled off, and kills
// it; later drawn as a small griffin-fowl with a long pointed beak, big
// rabbit's ears and long hind legs. UPPER tier, 640 HP, gold bullets. 48x54
// sheet drawn 2x, one view, 5 frames x 260 ms (1.3 s): 0 rest, 1 crest
// lifting, 2 CREST BLOWN OUT, 3 head drawn back, 4 THE PECK. It stands its
// ground. Every shot starts at the part of it that makes it.
// Bullet redo (the user, 2026-11-18):
// Phase 1:
//   Crest   -- blown out (f2): a ring of CREST1 off the top of each outer
//              plume, half a step apart, at CREST_V.
//   Serpents -- the peck (f4): its beak darts and SERPENTS pour from its tip
//              at the player -- SERP_FAN apart, each a chain of SERP_N shots
//              slithering (a wave) along one path, a shot every SERP_EVERY s.
// Phase 2 (half HP) -- THE SNAKE FIGHT: as its crest lifts (f1) a SNAKE slithers
//   in from a side wall toward it -- SNAKE_SEGS shots, a living chain (puppets:
//   it places them) -- and holds, latched, SNAKE_HOLD px off it. On the peck
//   (f4) it kills every snake within PECK_REACH: each bursts, a shot off
//   each side of every segment flying out square to its body. A snake a
//   beat, two every other beat (from both walls), up to six out. Crest rings of CREST2; the
//   serpents still pour.
// Fairness: a serpent or a snake is a line to go round, not through (its
//   shots 12-17 px apart); serpents 0.3 rad apart (45 px at 150, ~38 px
//   clear as they sway together); a burst's two walls 11 px clear; crest
//   rings 0.52 / 0.39 rad round; nothing spawns within 90 px of the player.
class Opimachus : public Enemy {
    static constexpr int   CREST_FRAME = 2, PECK_FRAME = 4, SNAKE_FRAME = 1;
    // Much denser (the user, 2026-11-18): crest 12 / 16 (was 8 / 12), five
    // serpents of 8 (was three of 7), six snakes, bursts both sides.
    static constexpr int   CREST1 = 12, CREST2 = 16;
    static constexpr float CREST_V = 85.0f;
    static constexpr int   SERP_N = 8, SERPS = 5;
    static constexpr float SERP_EVERY = 0.1f, SERP_V = 120.0f, SERP_FAN = 0.3f, SERP_WAVE = 0.35f, SERP_WAVE_W = 6.0f;
    static constexpr int   SNAKES = 6, SNAKE_SEGS = 9, SNAKE_SLOT0 = 2000;
    static constexpr float SNAKE_V = 90.0f, SEG_GAP = 17.0f, SNAKE_A = 18.0f, SNAKE_K = 0.05f, SNAKE_HOLD = 70.0f;
    static constexpr float PECK_REACH = 240.0f, BURST_V = 80.0f, CLEAR = 90.0f;
    // Screen px from the frame's middle (48x54 drawn 2x; sprites, measured):
    // the two outer plume tips blown out (f2) -- the far-right one streaming
    // -- and the beak's tip darted forward (f4; the serpents' one path).
    static constexpr float PLUME[2][2] = { { -5.0f, -49.0f }, { 43.0f, -15.0f } };
    static constexpr float BEAK[2] = { -1.0f, 11.0f };
    float t = 0.0f;
    // The serpents pouring from its beak: shots still to come, their aims.
    int   serp_left = 0;
    float serp_t = 0.0f, serp_a[SERPS] = {};
    // Phase 2's snakes: each slithers from (sx, sy) toward where it was aimed,
    // its head s px along a wave, held at its hold distance; dead once pecked.
    struct Snake { bool on = false; float t0 = 0.0f, sx = 0.0f, sy = 0.0f, ux = 1.0f, uy = 0.0f, hold = 0.0f; };
    Snake snakes[SNAKES];
    int   next_snake = 0, lifts = 0;
    float burst_at[SNAKES][SNAKE_SEGS][2] = {}, burst_n[SNAKES][SNAKE_SEGS][2] = {};
    bool  burst_due[SNAKES] = {};

    float head_s(const Snake& k) const { return fminf(SNAKE_V * (t - k.t0), k.hold); }
    // Segment j of a snake: s px along its path (its tail still at the wall
    // till it's out), the wave across it.
    void seg_at(const Snake& k, int j, float* ox, float* oy, float* nx = nullptr, float* ny = nullptr) const {
        float sj = fmaxf(head_s(k) - j * SEG_GAP, 0.0f), w = SNAKE_A * sinf(sj * SNAKE_K);
        *ox = k.sx + k.ux * sj - k.uy * w; *oy = k.sy + k.uy * sj + k.ux * w;
        if (nx) { *nx = -k.uy; *ny = k.ux; }
    }
public:
    Opimachus() : Enemy(320, 140, 640, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "OPIMACHUS"; }
    float       fire_interval() const override { return 0.02f; }   // the serpents and bursts on their own clock
    bool puppet_at(int slot, float* ox, float* oy) const override {
        int q = slot - SNAKE_SLOT0, i = q / 16, j = q % 16;
        if (q < 0 || i >= SNAKES || j >= SNAKE_SEGS || !snakes[i].on) return false;   // pecked: gone
        seg_at(snakes[i], j, ox, oy);
        return true;
    }
    void update(float dt, float, float) override { t += dt; serp_t += dt; }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        while (serp_left > 0 && serp_t >= SERP_EVERY && n + SERPS <= max) {   // the serpents: a shot down each path
            serp_t -= SERP_EVERY; serp_left--;
            for (int k = 0; k < SERPS; k++) {
                BulletSpawn b = mk(serp_a[k], SERP_V, 3.0f, 5.0f);
                b.from = true; b.ox = x + BEAK[0]; b.oy = y + BEAK[1];
                b.wave = SERP_WAVE; b.wave_w = SERP_WAVE_W;   // every shot on the same wave: one slithering chain
                out[n++] = b;
            }
        }
        for (int i = 0; i < SNAKES; i++) {                       // a pecked snake bursts: a shot off every segment
            if (!burst_due[i]) continue;
            burst_due[i] = false;
            for (int j = 0; j < SNAKE_SEGS && n + 2 <= max; j++) {
                float bx = burst_at[i][j][0], by = burst_at[i][j][1];
                if (hypotf(px - bx, py - by) < CLEAR) continue;
                for (int sd = -1; sd <= 1; sd += 2) {              // both sides of its body: two walls moving apart, 11 px clear
                    BulletSpawn b = mk(atan2f(burst_n[i][j][1] * sd, burst_n[i][j][0] * sd), BURST_V, 3.0f, 5.0f);
                    b.from = true; b.ox = bx; b.oy = by;
                    out[n++] = b;
                }
            }
        }
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (frame == PECK_FRAME) {
            // The peck: serpents pour from its beak at the player...
            float bx = x + BEAK[0], by = y + BEAK[1];
            if (hypotf(px - bx, py - by) >= CLEAR) {
                float a = aim_at(bx, by, px, py);
                for (int k = 0; k < SERPS; k++) serp_a[k] = a + (k - (SERPS - 1) * 0.5f) * SERP_FAN;
                serp_left = SERP_N; serp_t = SERP_EVERY;
            }
            // ...and every snake in reach is killed: it bursts.
            for (int i = 0; i < SNAKES; i++) {
                Snake& k = snakes[i];
                if (!k.on) continue;
                float hx, hy;
                seg_at(k, 0, &hx, &hy);
                if (hypotf(hx - x, hy - y) > PECK_REACH) continue;
                for (int j = 0; j < SNAKE_SEGS; j++) seg_at(k, j, &burst_at[i][j][0], &burst_at[i][j][1], &burst_n[i][j][0], &burst_n[i][j][1]);
                k.on = false; burst_due[i] = true;
            }
        } else if (frame == SNAKE_FRAME && ENRAGED) {
          // A snake slithers in from a side wall, toward it -- and every other
          // beat a second from the other wall.
          float side = ernd() < 0.5f ? 4.0f : ARENA_W - 4.0f;
          for (int c = 0; c < (lifts++ % 2 ? 2 : 1); c++, side = ARENA_W - side) {
            int i = next_snake;
            next_snake = (next_snake + 1) % SNAKES;
            if (snakes[i].on) continue;                          // all six still out: none this beat
            Snake& k = snakes[i];
            k.on = true; k.t0 = t;
            k.sx = side;
            k.sy = ARENA_TOP + 60.0f + ernd() * (ARENA_H - ARENA_TOP - 120.0f);
            float dx = x - k.sx, dy = y - k.sy, d = hypotf(dx, dy);
            k.ux = dx / d; k.uy = dy / d; k.hold = fmaxf(d - SNAKE_HOLD, 0.0f);
            for (int j = 0; j < SNAKE_SEGS && n < max; j++) {    // its body: puppets, out of the wall one by one
                BulletSpawn b = mk(0.0f, 0.0f, 3.0f, 5.0f);
                b.puppet = SNAKE_SLOT0 + i * 16 + j;
                b.from = true; seg_at(k, j, &b.ox, &b.oy);
                out[n++] = b;
            }
          }
        } else if (frame == CREST_FRAME) {
            // The crest blown out: a ring off the top of each outer plume, half a
            // step apart (phase 1 a lighter ring).
            float turn = ernd() * TAU;
            for (int e = 0; e < 2; e++)
                for (int k = 0, m = ENRAGED ? CREST2 : CREST1; k < m && n < max; k++) {
                    BulletSpawn b = mk(turn + (k + e * 0.5f) * (TAU / m), CREST_V, 2.5f, 5.0f);
                    b.from = true; b.ox = x + PLUME[e][0]; b.oy = y + PLUME[e][1];
                    out[n++] = b;
                }
        }
        return n;
    }
};

class Karnabo : public Enemy {
    int   phase   = 0;
    float whistle = 0.0f;   // seconds left in pose 2, a shot leaving
public:
    Karnabo() : Enemy(320, 160, 225, {1.25f,1.5f,2.0f,0.75f,0.75f,1.5f,1.0f}) {}
    const char* name()          const override { return "KARNABO"; }
    float       fire_interval() const override { return ENRAGED ? 1.0f : 1.5f; }
    // Hands out, trunk coiled in a ring aimed at you, as a shot leaves; its idle otherwise.
    int anim_frame() const override { return whistle > 0.0f ? 2 : -1; }
    void update(float dt, float, float) override { if (whistle > 0.0f) whistle -= dt; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        whistle = 0.25f;
        // The trunk's ring in pose 2: sheet pixel (51, 24) on its 98x65 frame, drawn 2x about the middle.
        const float mx = x + (51.0f - 49.0f) * 2.0f, my = y + (24.0f - 32.5f) * 2.0f;
        int n = shots(aim_at(mx, my, px, py), out);
        for (int i = 0; i < n; i++) { out[i].from = true; out[i].ox = mx; out[i].oy = my; }
        return n;
    }
private:
    int shots(float a, BulletSpawn out[]) {
        if (ENRAGED) {
            // curse ring + bouncing aimed bolts simultaneously
            for (int i = 0; i < 12; i++)
                out[i] = mk(i * TAU/12.0f, 110.0f, 3.5f, 1.0f);
            for (int i = 0; i < 3; i++)
                out[i+12] = mkb(a + (i-1)*0.25f, 200.0f, 3.5f, 1.5f);
            return 15;
        }
        if (phase % 2 == 0) {
            for (int i = 0; i < 12; i++)
                out[i] = mk(i * TAU/12.0f, 100.0f, 3.5f, 0.9f);
            phase++; return 12;
        } else {
            // bouncing curse bolts
            for (int i = 0; i < 3; i++)
                out[i] = mkb(a + (i-1)*0.25f, 190.0f, 3.5f, 1.3f);
            phase++; return 3;
        }
    }
};

// The Dajna of Maltese lore (A Book of Creatures): a titanic primordial
// "thunder camel", ten times the size of an elephant, that could not fit into
// Noah's Ark and survives in the netherworld. In the game the player finds
// what looks like a pyramid; at a touch it rises out of the sand -- the
// pyramid is its hump. BOSS (tier 1), 2000 HP (the user: a marathon), sand-gold bullets. GIANT
// sheet (302x166, drawn 2x: it fills the top of the arena; one row a
// direction, eight frames, breathing), standing 3/4 right, never moving.
// Every shot leaves from the part of it that makes it (the user): its
// muzzle, its pyramid, the tomb's doorway. Every shot at one pace,
// SPEED. Over the top half of the arena, where it stands, a SANDSTORM
// rages the whole fight (the user: no wall, no line -- just not worth going
// up there): rows of sand driving down from the sky across the full width,
// packed close, each grain fading out past mid-screen (harmless as it
// fades), the whole storm drawn behind it. (Like the Sermilik's
// blizzard, a storm: the one pattern not from its body.) A desert in three
// stages, by its HP:
// Stage 1 -- SANDSTORM (to 66%):
//   Sand    -- sand pours off the pyramid's two corners all the while: from
//              each a fan of three streams, in dashes, each grain weaving
//              like blown sand, the fans swinging out and back.
//   Spit    -- every SPIT_EVERY s the camel spits at the player: a tight gob
//              of seven, and a spray fanned either side of it.
//   Scarabs -- every SCARAB_EVERY s a swarm of scarabs boils out of the
//              tomb's doorway, fanning wide and then homing on the player
//              for SCARAB_HOME s.
// Stage 2 -- THUNDER (66% to 33%): the thunder camel SITS DOWN, and stays
//   seated to the end (the user). Every BOLT_EVERY s LIGHTNING forks down
//   from the pyramid's tip: BOLTS beams fanned across the arena, growing
//   harmless for BOLT_WARN s (the warning), then striking for BOLT_HOT s.
//   Strikes alternate: one fork ON where the player stood, the next with
//   them BETWEEN two forks -- step aside, then stand. The sand (thinner) and
//   the spit go on; the scarabs come less often.
// Stage 3 -- THE STORM BREAKS (33% on; the user: even more bullets, and the
//   lasers spin): the forks now TURN -- already turning as they grow, so the
//   way they go shows, then hot for SPIN_HOT s as the whole fan swings
//   SPIN_ARC across (less than one gap: walk with your gap), always
//   sweeping the player toward the far side wall, never into the near one. And more of everything: the sand back at full, the spit
//   quicker, the scarabs back in bigger swarms, and every TOMB_EVERY s a
//   ring of sand out of the tomb's doorway, turned a golden step each time.
// Made harder after the user's F4 run of 2026-10-31 (no hits in stage 1):
// every shot quicker (108), the spit and scarabs more often, the sand
// dashes four on.
class Dajna : public Enemy {
    static constexpr float SPEED = 108.0f, SAND_EVERY = 0.09f, SPIT_EVERY = 1.1f, SCARAB_EVERY = 2.6f, SCARAB_HOME = 1.4f;
    static constexpr float BOLT_EVERY = 2.6f, BOLT_EVERY3 = 3.6f, BOLT_WARN = 0.8f, BOLT_HOT = 0.25f, BOLT_FADE = 0.25f, BOLT_GAP = 0.36f;
    static constexpr float SPIN_HOT = 1.5f, SPIN_ARC = 0.3f, TOMB_EVERY = 1.3f, SPIT_EVERY3 = 1.0f;   // SPIN_ARC: how far the fan swings while it's hot (under BOLT_GAP)   // GAP: ~150 px between forks at the floor (narrower, the sand boxed the bot in one)
    static constexpr float CLEAR = 60.0f;
    static constexpr float STORM_EVERY = 0.17f, STORM_STEP = 20.0f, STORM_FLOOR = 295.0f;   // rows this often, grains this far apart, gone by this y (fading, harmless, from ~57 px above it)
    static constexpr int   BOLTS = 7, SCARABS = 8, SCARABS3 = 10, TOMB_N = 24;
    float t = 0.0f, sand_t = 0.0f, spit_t = 0.0f, scarab_t = 0.0f, bolt_t = 0.0f, tomb_t = 0.0f, bolt_aim = PI / 2;
    float bolt_hot = BOLT_HOT, bolt_spin = 0.0f;                // this strike: how long it's hot, and how fast it turns (rad/s, signed)
    int   sand_k = 0, bolts = 0, tombs = 0, storms = 0;
    float storm_t = 0.0f;
    bool  bolt_live = false;                                    // a strike under way (warning, hot or fading)

    // From stage 2 it sits, and stays seated (the user): SIT_T s going down
    // on its sit sheet (flap), then its seated idle (alt). Measured off the
    // seated sheet (30_dajna_sat): the pyramid and its doorway come down
    // HUMP_DROP art px, the head and muzzle HEAD_DROP.
    static constexpr float SIT_T = 0.9f, HUMP_DROP = 32.0f, HEAD_DROP = 22.0f;
    static constexpr float TIP_X = 137.5f, TIP_Y = 0.0f, BALL = 9.0f;   // the pyramid's tip (standing), and the lightning's ball there
    float sit = 0.0f;                                           // 0 standing .. 1 seated
    // Art px (302x166, drawn 2x about its middle) of its STANDING sheet ->
    // screen, come down `drop` art px by as far as it has sat.
    void at(float fx, float fy, float drop, float* ox, float* oy) const {
        *ox = x + (fx - 151.0f) * 2.0f; *oy = y + (fy + drop * sit - 83.0f) * 2.0f;
    }
    int  stage() const { float f = (float)hp / max_hp; return f > 0.66f ? 1 : f > 0.33f ? 2 : 3; }
    int  phase_lines(float out[], int) const override { out[0] = 0.66f; out[1] = 0.33f; return 2; }
    float bolt_every() const { return stage() >= 3 ? BOLT_EVERY3 : BOLT_EVERY; }
public:
    Dajna() : Enemy(320, 171, 2000, {1.25f,1.5f,2.0f,0.75f,0.75f,1.5f,1.0f}) {}
    const char* name()          const override { return "DAJNA"; }
    float       fire_interval() const override { return 0.02f; }   // everything on its own clock
    float       phase2_at()     const override { return 0.66f; }
    float       flap_phase()    const override { return sit > 0.0f && sit < 1.0f ? fminf(sit, 0.999f) : -1.0f; }   // going down
    bool        alt_pose()      const override { return sit >= 1.0f; }                                           // seated
    void update(float dt, float px, float py) override {
        t += dt; sand_t += dt; spit_t += dt; scarab_t += dt; storm_t += dt;
        if (stage() >= 2) sit = fminf(sit + dt / SIT_T, 1.0f);
        if (stage() >= 3) tomb_t += dt;
        if (stage() >= 2 || bolt_live) {
            bolt_t += dt;
            if (!bolt_live && bolt_t >= bolt_every()) {
                // A strike begins: the fork set on where the player is, or
                // (every other strike) half a fork round, the player between.
                float ax, ay;
                at(TIP_X, TIP_Y, HUMP_DROP, &ax, &ay);
                bolt_t = 0.0f; bolt_live = true;
                bool spin = stage() >= 3;                           // stage 3: the fan turns -- always sweeping the player
                bolt_hot = spin ? SPIN_HOT : BOLT_HOT;              // toward the far side wall, never into the near one
                bolt_spin = spin ? (px < ARENA_W * 0.5f ? -1.0f : 1.0f) * SPIN_ARC / SPIN_HOT : 0.0f;   // (a fork swings right across the floor as its angle falls)
                bolt_aim = aim_at(ax, ay, px, py) + ((bolts++ & 1) || spin ? BOLT_GAP * 0.5f : 0.0f);   // (turning, it starts with them between)
            }
            if (bolt_live && bolt_t >= BOLT_WARN + bolt_hot + BOLT_FADE) { bolt_live = false; bolt_t = BOLT_WARN + bolt_hot + BOLT_FADE; }
        }
    }
    int telegraphs(TeleLine out[], int max) const override {
        if (!bolt_live || max < BOLTS + 1) return 0;
        // The lightning: forks from the pyramid's very tip, growing
        // harmless, then hot, then fading -- and a ball of it on the tip
        // where they meet, so they join without a seam (the user).
        float ax, ay;
        at(TIP_X, TIP_Y, HUMP_DROP, &ax, &ay);
        float k = fminf(bolt_t / BOLT_WARN, 1.0f);
        k = 1.0f - (1.0f - k) * (1.0f - k);
        bool hot = bolt_t >= BOLT_WARN && bolt_t < BOLT_WARN + bolt_hot, fading = bolt_t >= BOLT_WARN + bolt_hot;
        float fade = fading ? fminf((bolt_t - BOLT_WARN - bolt_hot) / BOLT_FADE, 1.0f) : 0.0f;
        float turned = bolt_spin * fminf(bolt_t, BOLT_WARN + bolt_hot);   // turning from the first, so the warning shows which way
        for (int b = 0; b < BOLTS; b++) {
            float a = bolt_aim + turned + (b - (BOLTS - 1) * 0.5f) * BOLT_GAP;
            TeleLine L{ ax, ay, ax + cosf(a) * 760.0f * k, ay + sinf(a) * 760.0f * k };
            L.stage = fading ? 2 : hot ? 1 : 0;
            L.fade = fade;
            L.hurt_w = hot ? 5.0f : 0.0f;
            out[b] = L;
        }
        TeleLine ball{ ax, ay, ax, ay };                          // drawn over the forks' roots (harmless)
        ball.stage = 1; ball.orb = BALL * k * (1.0f - fade);
        out[BOLTS] = ball;
        return BOLTS + 1;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0, st = stage();
        while (storm_t >= STORM_EVERY && n + 34 <= max) {
            // The storm over the top half: a row of sand from the sky, every
            // other row half a step along, each grain weaving, and spent a
            // little above or below STORM_FLOOR (a ragged hem, not a line).
            storm_t -= STORM_EVERY;
            float off = (storms++ & 1) ? STORM_STEP * 0.5f : 0.0f;
            int col = 0;
            for (float sx = off + 4.0f; sx < ARENA_W; sx += STORM_STEP, col++) {
                BulletSpawn b = mk(PI / 2, SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = sx; b.oy = ARENA_TOP - 6.0f;
                b.wave = (col & 1) ? 0.2f : -0.2f; b.wave_w = 3.0f;
                b.life = (STORM_FLOOR - ARENA_TOP + ((col * 7 + storms * 3) % 5 - 2) * 9.0f) / SPEED;
                b.fade_out = true; b.behind = true;              // fading away (the user), and behind it
                out[n++] = b;
            }
        }
        while (sand_t >= SAND_EVERY && n + 6 <= max) {
            // The sand: a fan of three off each corner of the pyramid, in
            // dashes, weaving, the fans swinging out and back.
            sand_t -= SAND_EVERY;
            if (sand_k++ % (st == 2 ? 9 : 7) >= (st == 2 ? 2 : 4)) continue;      // dashes of three, four off (thinner in stage 2, under the first lightning; back at full in stage 3)
            float swing = 0.35f + 0.5f * sinf((t - sand_t) * 0.8f);
            for (int side = -1; side <= 1; side += 2) {
                float cx, cy;
                at(side < 0 ? 83.0f : 198.0f, 80.0f, HUMP_DROP, &cx, &cy);
                for (int k = -1; k <= 1; k++) {
                    BulletSpawn b = mk(PI / 2 - side * swing + k * 0.32f, SPEED, 2.5f, 5.0f);   // (screen left is +angle from straight down)
                    b.from = true; b.ox = cx; b.oy = cy;
                    b.wave = side * 0.25f; b.wave_w = 3.0f;
                    out[n++] = b;
                }
            }
        }
        if (spit_t >= (st >= 3 ? SPIT_EVERY3 : SPIT_EVERY) && n + 13 <= max) {
            // The spit: a tight gob of seven at the player, and a spray
            // fanned either side of it.
            spit_t = 0.0f;
            float mx, my;
            at(254.0f, 74.0f, HEAD_DROP, &mx, &my);
            if (hypotf(mx - px, my - py) >= CLEAR) {
                float a = aim_at(mx, my, px, py);
                for (int k = 0; k < 7; k++) {                    // the gob: one, and six round it, flying as one
                    float ga = k * (TAU / 6), r = k == 6 ? 0.0f : 7.0f;
                    BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = mx + cosf(ga) * r; b.oy = my + sinf(ga) * r;
                    out[n++] = b;
                }
                for (int k = 0; k < 6; k++) {                    // the spray
                    BulletSpawn b = mk(a + (k < 3 ? -1.0f : 1.0f) * (0.22f + (k % 3) * 0.2f), SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = mx; b.oy = my;
                    out[n++] = b;
                }
            }
        }
        int swarm = st >= 3 ? SCARABS3 : SCARABS;
        if (scarab_t >= (st == 2 ? SCARAB_EVERY * 1.6f : SCARAB_EVERY) && n + swarm <= max) {
            // The scarabs: a swarm out of the tomb's doorway, fanning wide,
            // then homing.
            scarab_t = 0.0f;
            float dx, dy;
            at(124.0f, 74.0f, HUMP_DROP, &dx, &dy);
            if (hypotf(dx - px, dy - py) >= CLEAR * 2.0f)
                for (int k = 0; k < swarm; k++) {
                    BulletSpawn b = mk(PI / 2 + (k - (swarm - 1) * 0.5f) * 0.5f, SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = dx; b.oy = dy;
                    b.homing = true; b.homing_timer = SCARAB_HOME;
                    out[n++] = b;
                }
        }
        if (st >= 3 && tomb_t >= TOMB_EVERY && n + TOMB_N <= max) {
            // The tomb: a ring of sand out of its doorway, turned a golden
            // step on from the last.
            tomb_t = 0.0f;
            float dx, dy;
            at(124.0f, 74.0f, HUMP_DROP, &dx, &dy);
            if (hypotf(dx - px, dy - py) >= CLEAR * 2.0f) {
                float turn = tombs++ * 2.39996f;
                for (int k = 0; k < TOMB_N; k++) {
                    BulletSpawn b = mk(turn + k * (TAU / TOMB_N), SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = dx; b.oy = dy;
                    out[n++] = b;
                }
            }
        }
        return n;
    }
};

class ManEatingBoulder : public Enemy {
    float gape = 0.0f;   // seconds left holding its jaws wide, rocks leaving
public:
    ManEatingBoulder() : Enemy(320, 160, 258, {0.4f,1.75f,0.4f,1.5f,1.25f,0.6f,0.6f}) {}
    const char* name()          const override { return "MAN-EATING BOULDER"; }
    float       fire_interval() const override { return ENRAGED ? 1.6f : 2.5f; }
    // Reared, jaws as wide as they go, as its rocks leave; its idle otherwise.
    int anim_frame() const override { return gape > 0.0f ? 2 : -1; }
    void update(float dt, float, float) override { if (gape > 0.0f) gape -= dt; }
    int fire(float, float, BulletSpawn out[], int) override {
        gape = 0.25f;
        // Its gullet in pose 2: sheet pixel (36, 42) on its 98x65 frame, drawn 2x about the middle.
        const float mx = x + (36.0f - 49.0f) * 2.0f, my = y + (42.0f - 32.5f) * 2.0f;
        int n = shots(out);
        for (int i = 0; i < n; i++) { out[i].from = true; out[i].ox = mx; out[i].oy = my; }
        return n;
    }
private:
    int shots(BulletSpawn out[]) const {
        if (ENRAGED) {
            // rock fragments — inner ring bounces
            for (int i = 0; i < 8; i++)
                out[i]   = mk(i * TAU/8.0f,            80.0f, 7.0f, 2.5f);
            for (int i = 0; i < 8; i++)
                out[i+8] = mkb(PI/8.0f + i * TAU/8.0f, 70.0f, 5.0f, 1.8f);
            return 16;
        }
        for (int i = 0; i < 4; i++)
            out[i]   = mk(i * PI/2.0f,            70.0f, 7.0f, 2.2f);
        for (int i = 0; i < 4; i++)
            out[i+4] = mkb(PI/4.0f + i * PI/2.0f, 60.0f, 5.0f, 1.6f);
        return 8;
    }
};

// The Angont of Huron lore: a monstrous venomous serpent of damp places --
// lakes, swamps, dark woods -- whose poison brought sickness and death.
// ELITE tier, 780 HP, pale poison-green bullets. BIG sheet (98x65, one view,
// 5 frames): coiled in a mound of three coils, the head rearing out of the
// top, three poison skulls drifting up off its skin. It never moves.
// The first enemy with POISON shots (BulletSpawn::poison, lavender cores; the
// user): the few to dodge first -- a hit costs its bar and poisons, and the
// poison outlasts the fight. Only the skulls and the venom carry it.
// Pattern A -- COIL RINGS (plain): the coils breathe out flattened rings in
//              turn, top, middle, bottom, each turning against the last:
//              woven bands rolling down -- pass where the gaps line up.
// Pattern B -- POISON RINGS: the skulls on its skin take turns loosing a
//              spinning ring of poison shots (the user: round, not a skull)
//              that forms, drifts at the player and steers (giving up
//              close), two doors in it coming round, one shot on its rim
//              spitting spores like a sprinkler -- sidestep the slow ring,
//              or step in through a door and let it pass over you.
// Pattern C -- VENOM (poison): the fangs drip: drops spray out, slow to a
//              stop in a scattered swamp, then launch at the player one by
//              one -- keep moving.
// Phase 2 (half HP) -- SICKNESS (the user: it was easier than phase 1): the
// bands come faster and fuller; a ring still spits spores AND BURSTS into
// them when its drift is done; the fangs drip at every gape. No lasers (the
// user: its forked-tongue beams are gone).
class Angont : public Enemy {
    static constexpr float CX = 49.0f, CY = 32.5f;                  // the frame's middle, art px
    static constexpr float FANG_Y = 23.0f;
    static constexpr float HALF_PI = 1.5707963f;
    static constexpr float CYCLE = 5.0f, SKULL_AT2 = 2.5f;          // a skull at each cycle's start and halfway
    static constexpr int   COILS = 3, SKULLS = 3;
    static constexpr float RING_EVERY1 = 0.9f, RING_EVERY2 = 0.7f, RING_SPEED = 85.0f;
    static constexpr float RING_TURN = 0.25f, RING_SQUASH = 0.45f, RING_LIFE = 5.0f;   // a ring turns whole: slow, or its edge whips
    static constexpr int   RING_N1 = 20, RING_N2 = 22;
    static constexpr int   PRING_SLOTS = 12, PRING_SHOTS = 10, PRING_SPITTER = 0;   // two opposite slots left open: the doors
    static constexpr float PRING_R = 40.0f, PRING_SPIN = 1.2f;      // its rim ~48 px/s: a door comes round slow enough to step through
    static constexpr float SKULL_FORM = 0.6f, SKULL_DRIFT = 55.0f, SKULL_HOME = 3.0f;
    static constexpr float SPORE_EVERY = 0.8f, SPORE_SPREAD = 1.2f, SPORE_SPEED = 80.0f;
    static constexpr float BURST_T = 3.2f, BURST_SPREAD = 3.14159265f; // two spores off each shot, either side
    static constexpr int   SPORE_N = 3, BURST_N = 2;
    static constexpr int   VENOM_FRAME = 2, VENOM_EVERY = 2, VENOM_EVERY2 = 1, DROPS = 3;   // phase 2 drips at every gape
    static constexpr float DROP_FAN = 0.45f, DROP_REACH0 = 70.0f, DROP_REACH_STEP = 50.0f, DROP_T = 0.8f, DROP_JITTER = 0.2f;
    static constexpr float DROP_TURN = 0.0001f;                     // on an orbit, so it travels while it waits
    static constexpr float VENOM_WAIT = 1.4f, VENOM_STAGGER = 0.25f, VENOM_SPEED = 150.0f;
    static constexpr float RADIUS = 3.0f, POISON_R = 4.0f, DAMAGE = 5.0f, CLEAR = 64.0f;
    int coil = 0, skull = 0, drips = 0;
    float cycle_t = 0.0f, ring_t = 0.0f, ring_rot = 0.0f;
    bool half_done = false, skull_due = false, venom_due = false;

    void at(float ax, float ay, float* ox, float* oy) const {       // art px (drawn 2x about its middle) -> screen
        *ox = x + (ax - CX) * 2.0f; *oy = y + (ay - CY) * 2.0f;
    }
    void skull_at(int k, float* ox, float* oy) const {
        static const float SX[SKULLS] = { 29, 72, 14 }, SY[SKULLS] = { 20, 17, 48 };
        at(SX[k], SY[k], ox, oy);
    }
    // A ring for shape_shots, radius r: PRING_SLOTS spots round it, two
    // opposite ones left out (the doors). PRING_SHOTS spots.
    static void ring_points(float r, float sx[PRING_SHOTS], float sy[PRING_SHOTS]) {
        int n = 0;
        for (int i = 0; i < PRING_SLOTS; ++i) {
            if (i % (PRING_SLOTS / 2) == PRING_SLOTS / 4) continue;
            float a = i * TAU / PRING_SLOTS;
            sx[n] = r * cosf(a); sy[n] = r * sinf(a); ++n;
        }
    }

public:
    Angont() : Enemy(320, 160, 780, {1.0f,0.75f,1.0f,1.25f,1.25f,1.5f,1.25f}) {}
    const char* name()          const override { return "ANGONT"; }
    int         move_facing()   const override { return FACE_DOWN; }   // one drawn view
    float       fire_interval() const override { return 1.0f / 60.0f; }
    int on_idle_frame(int frame, float, float, BulletSpawn[], int) override {
        if (frame == VENOM_FRAME && ++drips % (ENRAGED ? VENOM_EVERY2 : VENOM_EVERY) == 0) venom_due = true;   // the jaws gape, the venom drips
        return 0;
    }
    void update(float dt, float, float) override {
        ring_t -= dt;
        if ((cycle_t += dt) >= CYCLE) {
            cycle_t -= CYCLE;
            half_done = false;
            skull_due = true;
        } else if (!half_done && cycle_t >= SKULL_AT2) {
            half_done = true;
            skull_due = true;
        }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        auto clear = [&](float ox, float oy) { return hypotf(px - ox, py - oy) >= CLEAR; };
        if (ring_t <= 0.0f) {
            ring_t += ENRAGED ? RING_EVERY2 : RING_EVERY1;
            static const float ROW[COILS] = { 37, 46, 55 };          // top, middle, bottom coil
            int m = ENRAGED ? RING_N2 : RING_N1;
            float ox, oy;
            at(CX, ROW[coil], &ox, &oy);
            float turn = coil % 2 ? -RING_TURN : RING_TURN;
            coil = (coil + 1) % COILS;
            ring_rot += PI / m;                                       // each ring's gaps half a gap round
            if (clear(ox, oy) && n + m <= max)
                for (int i = 0; i < m; ++i) {
                    BulletSpawn b = mk(ring_rot + i * TAU / m, RING_SPEED, RADIUS, DAMAGE);
                    b.orbit_w = turn; b.orbit_squash = RING_SQUASH;
                    b.life = RING_LIFE; b.fade_out = true;
                    b.from = true; b.ox = ox; b.oy = oy;
                    out[n++] = b;
                }
        }
        if (skull_due) {
            skull_due = false;
            float ox, oy, sx[PRING_SHOTS], sy[PRING_SHOTS];
            skull_at(skull, &ox, &oy);
            skull = (skull + 1) % SKULLS;
            if (clear(ox, oy) && n + PRING_SHOTS <= max) {
                ring_points(PRING_R, sx, sy);
                BulletSpawn* s = out + n;
                n += poisoned(s, shape_shots(ox, oy, aim_at(ox, oy, px, py), SKULL_DRIFT, PRING_SPIN,
                                             SKULL_FORM, sx, sy, PRING_SHOTS, s));
                for (int i = 0; i < PRING_SHOTS; ++i) {
                    s[i].radius = POISON_R;
                    s[i].homing = true; s[i].homing_timer = SKULL_HOME;
                    if (ENRAGED && i != PRING_SPITTER) {              // the rest of the ring bursts at the end of its drift
                        s[i].shed_first = s[i].shed_every = BURST_T;
                        s[i].shed_times = 1; s[i].shed_dies = true;
                        s[i].shed_n = BURST_N; s[i].shed_spread = BURST_SPREAD; s[i].shed_speed = SPORE_SPEED;
                    }
                }
                BulletSpawn& j = s[PRING_SPITTER];                    // one rim shot spits spores as it comes round, both phases
                j.shed_first = j.shed_every = SPORE_EVERY;
                j.shed_n = SPORE_N; j.shed_spread = SPORE_SPREAD; j.shed_speed = SPORE_SPEED;
            }
        }
        if (venom_due) {
            venom_due = false;
            static const float FANG_X[2] = { 42, 56 };
            for (int f = 0; f < 2; ++f) {
                float ox, oy;
                at(FANG_X[f], FANG_Y, &ox, &oy);
                if (!clear(ox, oy)) continue;
                for (int i = 0; i < DROPS && n < max; ++i) {
                    // Sprayed out and down, the far ones further out to the fang's side.
                    float a = HALF_PI + (f ? -1.0f : 1.0f) * DROP_FAN * (i + 0.5f) + (ernd() - 0.5f) * DROP_JITTER;
                    float reach = DROP_REACH0 + DROP_REACH_STEP * i, v0 = 2.0f * reach / DROP_T;
                    BulletSpawn d = mk(a, v0, POISON_R, DAMAGE);
                    d.orbit_w = DROP_TURN; d.accel = -v0 / DROP_T; d.min_speed = 0.5f;
                    d.delay = DROP_T + VENOM_WAIT + (f * DROPS + i) * VENOM_STAGGER;
                    d.launch_speed = VENOM_SPEED;
                    d.poison = true;
                    d.from = true; d.ox = ox; d.oy = oy;
                    out[n++] = d;
                }
            }
        }
        return n;
    }
};

// The Tse'nagahi ("Traveling Rock") of Navajo lore (A Book of Creatures):
// one of the monsters the Hero Twins slew -- a rock that overtook travelers
// "only to turn around and roll over them", and that the hero chased,
// knocking pieces off it. HARD tier, 800 HP, sandstone bullets. 46x43 sheet,
// 8 views, rocking forward and back (the user's pick), a faceted mass of banded red sandstone
// carved with petroglyphs -- spiral eyes, a zigzag mouth, a sun on its back.
// No legs: it ROLLS. Every shot leaves from the part of it that makes it
// (the user), on one clock of POSE_T a pose (2026-12-13), at one pace, SPEED.
// Nothing is thrown within CLEAR of the player.
// Phase 1 -- it sits still where it is (the user: no shaking), spewing
//   everywhere, as it rocks: 8 poses, two rocks to and fro (2.08 s):
//   Grit    -- a five-armed spiral of grit off its edge all the while, in
//              dashes, turning: GRIT_N beats a pose.
//   Glyphs  -- rocked FORWARD (pose 1), its eyes fling their petroglyphs: SPIRALS of
//              shots opening out of them every way round (one at the
//              player), spinning as they fly.
//   Chips   -- rocked forward again (pose 5): a ring of chips off its base.
// Phase 2 (half HP) -- it breaks loose and ROLLS after you (kept gentle, the
//   user). It shakes (winding_up), runs
//   THROUGH where you stood and on past, sits TURN poses, then turns round
//   and rolls back over where you are now; then it rests REST poses.
//   Grit    -- pairs off both flanks as it grinds along.
//   Pieces  -- every second pose of a run one breaks off a side and lies in
//              its trail (8 at most); as it lands they all fly at you.
//   Landing -- pitched forward: chips off its base, a spiral from each eye at
//              you, and a ring of the sun's rays.
class TsenaGahi : public Enemy {
    static constexpr float SPEED = 90.0f, ROLL = 190.0f, POSE_T = 0.26f,   // phase 2 eased (the user: too hard; ROLL was 240)
                           CLEAR = 60.0f, GLYPH_CLEAR = 150.0f, OVERSHOOT = 160.0f;
    static constexpr float SPIN_TURN = 0.21f;
    static constexpr int   GLYPH_N = 20, SUN_N = 16, CHIP_N = 22, LAND_CHIP_N = 16;
    static constexpr int   SIT = 8, GLYPHS = 1, CHIPS = 5, TURN = 3, REST = 5, SHAKE = 2;   // SHAKE: poses shaking before a run from rest (1 before the run back)
    static constexpr int   GRIT_N = 4, RUT_N = 5, PIECES = 8;  // beats of grit a pose sitting; pairs per two poses rolling
    enum State { SITTING, STOPPED, ROLLING };
    State state = SITTING;
    float pose_t = 0.0f, tx = 320.0f, ty = 160.0f, rx = 0.0f, ry = 1.0f, spin_a = 0.0f, run_t = 0.0f, run_for = 0.0f;
    int   pose = 0, beats = 0, spin_k = 0, stop_n = REST, ruts = 0, pieces = 0, view = FACE_DOWN;
    bool  fresh = false, landed = false, back = false;         // back: the next run is the one back

    void at(float fx, float fy, float* ox, float* oy) const {   // its drawing's px (46x43, drawn 2x) -> screen
        *ox = x + (fx - 23.0f) * 2.0f; *oy = y + (fy - 21.5f) * 2.0f;
    }
    // Its eyes as it pitches forward (frame 1), in the view it shows: the two,
    // the one seen from a side, or from behind the sun carved there.
    void eye(int e, float* ox, float* oy) const {
        static const float EX[8][2] = { {16.5f,29.5f}, {23.5f,32.5f}, {35,35}, {16.5f,16.5f}, {23,23}, {29.5f,29.5f}, {11,11}, {13.5f,22.5f} };
        static const float EY[8][2] = { {18.5f,18.5f}, {16.5f,18.5f}, {20.5f,20.5f}, {18.5f,18.5f}, {19.5f,19.5f}, {18.5f,18.5f}, {20.5f,20.5f}, {18.5f,16.5f} };
        int d = face8(view), k = e > 0;
        at(EX[d][k], EY[d][k], ox, oy);
    }

    // A petroglyph spiral opening out of (ox, oy) along a, spinning `spin`.
    static int glyph(float ox, float oy, float a, float spin, BulletSpawn out[]) {
        static float sx[GLYPH_N], sy[GLYPH_N];
        static bool built = false;
        if (!built) {
            built = true;
            for (int k = 0; k < GLYPH_N; k++) {
                float f = k / (float)(GLYPH_N - 1), g = f * 3.5f * PI, r = 4.0f + 32.0f * f;
                sx[k] = cosf(g) * r; sy[k] = sinf(g) * r;
            }
        }
        return shape_shots(ox, oy, a, SPEED, spin, 0.5f, sx, sy, GLYPH_N, out);
    }
    // A ring of m shots off an ellipse (rw x rh) about (cx, cy).
    static int ring(float cx, float cy, float rw, float rh, int m, BulletSpawn out[]) {
        float turn = ernd() * TAU;
        for (int k = 0; k < m; k++) {
            float r = turn + k * (TAU / m);
            BulletSpawn b = mk(r, SPEED, 2.5f, 5.0f);
            b.from = true; b.ox = cx + cosf(r) * rw; b.oy = cy + sinf(r) * rh;
            out[k] = b;
        }
        return m;
    }
    void set_off(float px, float py) {
        // Through where the player stands and on past.
        state = ROLLING; pose = 0; pose_t = 0.0f; run_t = 0.0f; ruts = pieces = 0;
        float d = hypotf(px - x, py - y);
        if (d < 1.0f) { rx = 0.0f; ry = 1.0f; } else { rx = (px - x) / d; ry = (py - y) / d; }
        tx = fminf(fmaxf(px + rx * OVERSHOOT, 60.0f), ARENA_W - 60.0f);       // inside the walls
        ty = fminf(fmaxf(py + ry * OVERSHOOT, ARENA_TOP + 60.0f), ARENA_H - 60.0f);
        float e = hypotf(tx - x, ty - y);
        if (e > 1.0f) { rx = (tx - x) / e; ry = (ty - y) / e; }
        run_for = e / ROLL;
        view = facing_toward(rx, ry);
        back = !back;
    }
public:
    TsenaGahi() : Enemy(320, 160, 800, {0.4f,1.75f,0.4f,1.5f,1.25f,0.6f,0.6f}) {}
    const char* name()           const override { return "TSE'NAGAHI"; }
    float       fire_interval()  const override { return 0.0f; }    // everything on the pose clock
    int         move_facing()    const override { return view; }
    int         anim_frame()     const override {
        static const int ROCK[4] = { 0, 1, 0, 2 };
        return ROCK[(state == STOPPED ? pose + 1 : pose) % 4];            // it lands pitched forward
    }
    bool        winding_up()     const override { return state == STOPPED && pose >= stop_n - (back ? 1 : SHAKE); }
    bool        free_movement()  const override { return ENRAGED; }   // its rolls at their own pace: held back, it slid instead of rolling
    void update(float dt, float px, float py) override {
        if (state == ROLLING) {
            run_t += dt;
            float d = hypotf(tx - x, ty - y), st = ROLL * dt;
            if (d <= st) {
                x = tx; y = ty;
                state = STOPPED; stop_n = back ? TURN : REST;
                pose = 0; pose_t = 0.0f; landed = true;
                view = facing_toward(px - x, py - y);
                return;
            }
            x += rx * st; y += ry * st;
        }
        if ((pose_t += dt) < POSE_T) return;
        pose_t -= POSE_T;
        pose++; fresh = true; beats = 0;
        if (state == SITTING) {
            if (ENRAGED) { state = STOPPED; stop_n = REST; pose = 1; }   // it breaks loose
            else pose %= SIT;
        } else if (state == STOPPED) {
            if (pose >= stop_n) set_off(px, py);
            else view = facing_toward(px - x, py - y);
        }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (max < 160) return 0;
        bool near = hypotf(x - px, y - py) < GLYPH_CLEAR, now = fresh;
        fresh = false;
        if (state == SITTING) {
            while (beats < GRIT_N && pose_t >= beats * POSE_T / GRIT_N) {
                // The grit: a five-armed spiral off its edge, in dashes.
                beats++;
                spin_a += SPIN_TURN;
                if (spin_k++ % 5 >= 3) continue;
                for (int k = 0; k < 5; k++) {
                    float a = spin_a + k * (TAU / 5);
                    BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = x + cosf(a) * 34.0f; b.oy = y + sinf(a) * 30.0f;
                    out[n++] = b;
                }
            }
            if (now && pose == CHIPS) n += ring(x, y + 29.0f, 24.0f, 6.0f, CHIP_N, out + n);
            if (now && pose == GLYPHS && !near) {
                // The glyphs: spirals out of its eyes every way round, one at the player.
                float a = aim_at(x, y, px, py);
                for (int k = 0; k < 5; k++) {
                    float ex, ey;
                    eye((k & 1) ? -1 : 1, &ex, &ey);
                    n += glyph(ex, ey, a + k * (TAU / 5), (k & 1) ? -1.6f : 1.6f, out + n);
                }
            }
            return n;
        }
        while (state == ROLLING && run_t >= ruts * 2.0f * POSE_T / RUT_N) {
            // The rubble: a pair of grit off both flanks, square to its run.
            ruts++;
            for (int side = -1; side <= 1; side += 2) {
                float a = atan2f(ry, rx) + side * (PI / 2 + 0.35f);  // a little back: ruts trailing behind
                float ox = x + cosf(a) * 34.0f, oy = y + sinf(a) * 30.0f;   // off its flank
                if (hypotf(ox - px, oy - py) < CLEAR) continue;       // never point-blank
                for (int k = -1; k <= 1; k += 2) {
                    BulletSpawn b = mk(a + k * 0.18f, SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = ox; b.oy = oy;
                    out[n++] = b;
                }
            }
        }
        if (state == ROLLING && now && pose % 2 == 1 && pieces < PIECES && run_for - run_t > POSE_T) {
            // A piece: off one side, then the other; it lies there till the rock lands.
            float a = atan2f(ry, rx) + ((pieces & 1) ? 1.0f : -1.0f) * (PI / 2 + 0.35f);
            float ox = x + cosf(a) * 34.0f, oy = y + sinf(a) * 30.0f;
            pieces++;
            if (hypotf(ox - px, oy - py) >= CLEAR) {
                BulletSpawn b = mk(a, 0.0f, 5.0f, 5.0f);
                b.from = true; b.ox = ox; b.oy = oy;
                b.delay = run_for - run_t; b.launch_speed = SPEED;
                out[n++] = b;
            }
        }
        if (landed) {
            landed = false;
            if (hypotf(x - px, y - py) < CLEAR + 40.0f) return n;  // landed by the player (a wall stopped it short): it holds
            n += ring(x, y + 29.0f, 26.0f, 6.0f, LAND_CHIP_N, out + n);   // the crash: chips off its base
            if (near) return n;                                   // too near: the spirals would open on top of them
            for (int e = -1; e <= 1; e += 2) {
                float ex, ey;
                eye(e, &ex, &ey);
                n += glyph(ex, ey, aim_at(ex, ey, px, py) + e * 0.35f, e * 1.6f, out + n);
            }
            n += face8(view) == 4 ? ring(x, y - 4.0f, 9.0f, 9.0f, SUN_N, out + n)    // the sun on its back: rays
                                  : ring(x, y + 5.0f, 34.0f, 26.0f, SUN_N, out + n);  // ...from behind it
        }
        return n;
    }
};

class Anaye : public Enemy {
    static constexpr float STEP = 0.26f;   // the cast's 260 ms a pose
    float clock = 0.0f;                    // for its idle's breath
    float land  = 0.0f;                    // seconds left with the blade in the ground, after a shot
public:
    Anaye() : Enemy(320, 160, 300, {0.75f,1.5f,0.75f,1.5f,1.25f,1.0f,1.0f}) {}
    const char* name()          const override { return "ANAYE"; }
    float       fire_interval() const override { return ENRAGED ? 2.0f : 3.0f; }
    // The sheet, against the next shot: idle 0 1; the lift 1 2 3 4, the axe rising overhead; the slam 5 6 7 8, up
    // and over and into the ground, landing on the shot. Phase 2 fires too often for the whole lift: it starts at 2.
    int anim_frame() const override {
        if (land > 0.0f) return 8;
        const float until = fire_timer;
        if (until < STEP)        return 7;   // the slash
        if (until < STEP * 2.0f) return 6;   // up and over
        if (until < STEP * 3.0f) return 5;   // raising slightly
        if (until < STEP * 4.0f) return 4;   // overhead, screaming
        if (until < STEP * 5.0f) return 3;
        if (until < STEP * 6.0f) return 2;
        if (!ENRAGED && until < STEP * 7.0f) return 1;
        return (int)(clock / STEP) % 2;
    }
    void update(float dt, float, float) override {
        clock += dt;
        if (land > 0.0f) land -= dt;
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        land = STEP;
        // Sheet pixels on its 130x118 frame, drawn 2x about the middle: the ring leaves where the blade lands,
        // the rest its mask.
        const float bx = x + (19.0f - 65.0f) * 2.0f, by = y + (105.0f - 59.0f) * 2.0f;
        const float mx = x + (61.0f - 65.0f) * 2.0f, my = y + (64.0f - 59.0f) * 2.0f;
        int n = shots(aim_at(mx, my, px, py), out);
        const int ring = ENRAGED ? 12 : 8;
        for (int i = 0; i < n; i++) {
            out[i].from = true;
            out[i].ox = i < ring ? bx : mx;
            out[i].oy = i < ring ? by : my;
        }
        return n;
    }
private:
    int shots(float a, BulletSpawn out[]) const {
        if (ENRAGED) {
            for (int i = 0; i < 12; i++)
                out[i] = mk(i * TAU/12.0f, 95.0f, 6.0f, 2.0f);
            out[12] = mk(a,         165.0f, 7.5f, 3.5f);
            out[13] = mk(a + 0.35f, 135.0f, 6.0f, 2.5f);
            out[14] = mk(a - 0.35f, 135.0f, 6.0f, 2.5f);
            out[15] = mk(a + 0.7f,  110.0f, 5.0f, 2.0f);
            out[16] = mk(a - 0.7f,  110.0f, 5.0f, 2.0f);
            return 17;
        }
        for (int i = 0; i < 8; i++)
            out[i] = mk(i * TAU/8.0f, 85.0f, 6.0f, 1.8f);
        out[8]  = mk(a,         150.0f, 7.0f, 3.0f);
        out[9]  = mk(a + 0.4f,  120.0f, 5.0f, 2.2f);
        out[10] = mk(a - 0.4f,  120.0f, 5.0f, 2.2f);
        out[11] = mksp(a + PI/4.0f, 45.0f, 0.5f);
        out[12] = mksp(a - PI/4.0f, 45.0f, 0.5f);
        return 13;
    }
};

// ── Mountains enemies (IDs 35–41) ─────────────────────────────────────────────

// The Lomie (the "Lossie" of the forests of Bohemia, after Heylyn and
// Topsell): a moose with a bladder hanging under its neck. Hunted, it fills
// the bladder at water, heats it to boiling as it runs, and vomits the
// scalding, poisonous water over the hunters and their dogs. SEVERE tier,
// bullets the scalding tan of its bladder (the user: colours from the sprite).
// MEDIUM sheet (62x67), looping 0 1 0 2 (400 250 400 250 ms): frame 0 at
// rest, the bladder heaving; frame 1 the bladder hanging full; frame 2 the
// head dropped low -- the spew. Every pattern keeps to that loop and the
// lore, in dense Touhou-like shapes of small shots (the user):
// Shots leave its mouth and its bladder as drawn in the view facing you.
// Pattern C -- STEAM: while frame 0 shows (twice a loop) the heaving
//   bladder vents a six-armed spiral of small steam puffs, rolling like
//   vapour, its turn carried on from hold to hold; quiet on frames 1 and 2,
//   so the steam pulses with the head's bob.
// Pattern B -- BOIL: on frame 1 bubbles leave the bladder, drift out, stop
//   in an even ring and, a breath later, burst into flowers of
//   droplets. Each boil fills the bladder one step. Placed threats: read
//   where the bubbles hang and stay out of their flowers.
// Pattern A -- SPEW: on frame 2, once the bladder is FULL1 boils full, it
//   vomits a curtain -- three staggered rows of small scalding globs from
//   its mouth, loosely at you, slamming out and slowing hard to a hanging
//   curtain that eases on: thread its gaps. Two big globs in it are poison
//   (the poisonous water), and the bladder empties.
// Phase 2 -- HUNTED (half HP): it runs, so it boils harder -- more bubbles
//   rise, and it is full in FULL2 boils.
//   The steam turns into a lattice, two families of arms turning against
//   each other. The spew now SWEEPS, two globs a beat across the arena, and
//   the water chains into the boil: every other glob that comes to rest
//   bursts into a flower like a bubble, so the curtain breaks up as new bubbles hang.
class Lomie : public Enemy {
    static constexpr float CX = 31.0f, CY = 33.5f;                 // the frame's middle, art px
    // The muzzle and the bladder in each view, art px (D DR R UR U UL L DL;
    // from behind, the head and the body hiding the bladder).
    static constexpr float MOUTH_X[8] = { 29, 50, 51, 47, 31, 12, 11, 15 };
    static constexpr float MOUTH_Y[8] = { 37, 33, 28, 27, 25, 27, 28, 33 };
    static constexpr float SAC_X[8]   = { 29.0f, 43.0f, 46.5f, 44.5f, 31.0f, 16.5f, 14.5f, 18.0f };
    static constexpr float SAC_Y[8]   = { 45.5f, 43.0f, 41.5f, 40.5f, 42.0f, 40.5f, 41.5f, 43.0f };
    static constexpr int   FULL1 = 3, FULL2 = 2;                   // boils to fill the bladder
    static constexpr float TICK = 0.02f, DAMAGE = 5.0f, SHOT_R = 2.5f;
    // C: the steam
    static constexpr float PUFF_EVERY = 0.1f, PUFF_SPEED = 85.0f, PUFF_SPIN = 0.9f, PUFF_SPIN2 = 0.7f;
    static constexpr float PUFF_WAVE = 0.2f, PUFF_WAVE_W = 4.0f;
    static constexpr int   ARMS1 = 6, ARMS2 = 4;                   // phase 2: ARMS2 each way
    // B: the boil
    static constexpr int   BUBBLES1 = 4, BUBBLES2 = 6;   // phase 2: 6 (was 5 at a 1.3x loop; one frame rate now, the user 2026-11-18)
    static constexpr float BUBBLE_R = 5.0f, BUBBLE_NEAR = 80.0f, BUBBLE_FAR = 200.0f;
    static constexpr float BUBBLE_T = 1.2f, BUBBLE_WAIT = 0.6f, BUBBLE_STAGGER = 0.15f;
    static constexpr int   FLOWER_N = 12;
    static constexpr float FLOWER_SPEED = 75.0f;
    // A: the spew
    static constexpr int   ROWS = 3, ROW_N[ROWS] = { 15, 14, 15 };
    static constexpr float ROW_SPEED[ROWS] = { 280.0f, 235.0f, 190.0f };
    static constexpr float SPEW_ARC = 1.6f, SPEW_JITTER = 0.25f, GLOB_FLOOR = 40.0f, GLOB_SLOW = 0.6f;
    static constexpr float GLOB_R = 3.0f, BIG_R = 6.5f;
    static constexpr int   POISON_A = 4, POISON_B = 10;            // the big globs, in the front row
    static constexpr int   SWEEP_BEATS = 15, SWEEP_POISON_A = 3, SWEEP_POISON_B = 10;   // 15 (was 12 at the 1.3x loop)
    static constexpr float SWEEP_EVERY = 0.07f, SWEEP_ARC = 2.2f, SWEEP_SPEED1 = 255.0f, SWEEP_SPEED2 = 195.0f;
    static constexpr float GLOB_BURST = 0.9f, GLOB_STAGGER = 0.05f;
    static constexpr int   GLOB_FLOWER_N = 5;
    static constexpr float GLOB_FLOWER_SPEED = 70.0f;
    int boil = 0, sweep_left = 0, idle_f = 0;
    float sweep_a = 0.0f, sweep_dir = 1.0f, spin = 0.0f, puff_t = 0.0f, sweep_t = 0.0f;

    float px_ = 320.0f, py_ = 400.0f;   // the player, last seen: its view turns to them
    // A part's spot on screen, from its table of art px in each view (drawn
    // 2x about its middle), in the view facing the player.
    void at(const float tx[8], const float ty[8], float* ox, float* oy) const {
        int d = face8(facing_toward(px_ - x, py_ - y));
        *ox = x + (tx[d] - CX) * 2.0f; *oy = y + (ty[d] - CY) * 2.0f;
    }
    // A burst on its own, once, a while after it leaves: n droplets all
    // round at `speed` (BulletSpawn::shed_*), then it is gone.
    static void burst(BulletSpawn& b, float after, int n, float speed) {
        b.shed_first = after; b.shed_every = 1.0f; b.shed_times = 1; b.shed_dies = true;
        b.shed_n = n; b.shed_spread = TAU * (n - 1) / n; b.shed_speed = speed;
    }
    // A glob of scalding water: slams out at v0 and slows hard to GLOB_FLOOR,
    // hanging in a curtain; in phase 2 it bursts into a flower a while after.
    BulletSpawn glob(float a, float v0, bool big, int k) const {
        BulletSpawn b = mk(a, v0, big ? BIG_R : GLOB_R, DAMAGE);
        b.accel = -(v0 - GLOB_FLOOR) / GLOB_SLOW; b.min_speed = GLOB_FLOOR;
        b.poison = big;
        if (ENRAGED && !big && (k & 1))   // every other glob; the poison ones only hang, their flowers would be a screen of poison
            burst(b, GLOB_SLOW + GLOB_BURST + k * GLOB_STAGGER, GLOB_FLOWER_N, GLOB_FLOWER_SPEED);
        return b;
    }
public:
    Lomie() : Enemy(320, 160, 600, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "LOMIE"; }
    // fire() ticks fast: the steam (C) and the sweep's globs keep their own beats.
    float       fire_interval() const override { return TICK; }
    void update(float dt, float px, float py) override {
        px_ = px; py_ = py;
        if (idle_f == 0) { puff_t += dt; spin += dt; }   // the steam's turn runs only while it vents
        if (sweep_left > 0) sweep_t += dt;
    }
    int fire(float, float, BulletSpawn out[], int) override {
        int n = 0;
        if (sweep_left > 0 && sweep_t >= SWEEP_EVERY) {   // Pattern A's sweep, two globs a beat
            sweep_t -= SWEEP_EVERY;
            int k = SWEEP_BEATS - sweep_left--;
            float a = sweep_a + sweep_dir * (k / (float)(SWEEP_BEATS - 1) - 0.5f) * SWEEP_ARC;
            bool big = k == SWEEP_POISON_A || k == SWEEP_POISON_B;
            float mx, my;
            at(MOUTH_X, MOUTH_Y, &mx, &my);
            out[n]     = glob(a, SWEEP_SPEED1, big, 2 * k);
            out[n + 1] = glob(a, SWEEP_SPEED2, false, 2 * k + 1);
            n += from_part(out + n, 2, mx, my);
        }
        if (idle_f == 0 && puff_t >= PUFF_EVERY) {         // Pattern C: the steam, while it heaves
            puff_t -= PUFF_EVERY;
            float sx, sy;
            at(SAC_X, SAC_Y, &sx, &sy);
            int m = 0;
            if (ENRAGED) {
                for (int i = 0; i < ARMS2; i++) {
                    out[n + m++] = mk( spin * PUFF_SPIN2 + i * TAU / ARMS2, PUFF_SPEED, SHOT_R, DAMAGE);
                    out[n + m++] = mk(-spin * PUFF_SPIN2 + (i + 0.5f) * TAU / ARMS2, PUFF_SPEED, SHOT_R, DAMAGE);
                }
            } else {
                for (int i = 0; i < ARMS1; i++)
                    out[n + m++] = mk(spin * PUFF_SPIN + i * TAU / ARMS1, PUFF_SPEED, SHOT_R, DAMAGE);
            }
            for (int i = 0; i < m; i++) { out[n + i].wave = (i & 1) ? PUFF_WAVE : -PUFF_WAVE; out[n + i].wave_w = PUFF_WAVE_W; }
            n += from_part(out + n, m, sx, sy);
        }
        return n;
    }
    // Pattern B: the bladder boils.
    int on_idle_frame(int frame, float, float, BulletSpawn out[], int) override {
        idle_f = frame;
        if (frame != 1) return 0;
        boil++;
        float sx, sy;
        at(SAC_X, SAC_Y, &sx, &sy);
        int n = ENRAGED ? BUBBLES2 : BUBBLES1;
        // An even ring of bubbles, all coming to rest at one reach: a ring of flowers.
        float a0 = ernd() * TAU, d = BUBBLE_NEAR + ernd() * (BUBBLE_FAR - BUBBLE_NEAR), v0 = 2.0f * d / BUBBLE_T;
        for (int i = 0; i < n; i++) {
            float a = a0 + i * TAU / n;
            BulletSpawn b = mk(a, v0, BUBBLE_R, DAMAGE);
            b.accel = -v0 / BUBBLE_T; b.min_speed = 0.01f;
            burst(b, BUBBLE_T + BUBBLE_WAIT + i * BUBBLE_STAGGER, FLOWER_N, FLOWER_SPEED);
            out[i] = b;
        }
        return from_part(out, n, sx, sy);
    }
    // Pattern A: the head drops and, the bladder full, it vomits.
    int breathe(float px, float py, BulletSpawn out[], int) override {
        if (boil < (ENRAGED ? FULL2 : FULL1)) return 0;
        boil = 0;
        float mx, my;
        at(MOUTH_X, MOUTH_Y, &mx, &my);
        float a = aim_at(mx, my, px, py) + (ernd() - 0.5f) * SPEW_JITTER;
        if (ENRAGED) {   // the sweep runs on fire(), two globs a beat
            sweep_a = a; sweep_dir = sweep_dir > 0.0f ? -1.0f : 1.0f; sweep_left = SWEEP_BEATS; sweep_t = SWEEP_EVERY;
            return 0;
        }
        int n = 0;
        float step = SPEW_ARC / (ROW_N[0] - 1);
        for (int r = 0; r < ROWS; r++)
            for (int i = 0; i < ROW_N[r]; i++) {
                float off = ROW_N[r] == ROW_N[0] ? i * step : (i + 0.5f) * step;   // the middle row in the others' gaps
                bool big = r == 0 && (i == POISON_A || i == POISON_B);
                out[n] = glob(a - SPEW_ARC * 0.5f + off, ROW_SPEED[r], big, n);
                n++;
            }
        return from_part(out, n, mx, my);
    }
};

class CuSith : public Enemy {
public:
    CuSith() : Enemy(320, 160, 310, {1.0f,1.0f,1.0f,1.25f,1.0f,1.5f,1.25f}) {}
    const char* name()          const override { return "CU SITH"; }
    float       fire_interval() const override { return ENRAGED ? 0.65f : 1.0f; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) {
            for (int i = 0; i < 6; i++)
                out[i] = mk(a + (i-2.5f)*0.28f, 215.0f, 4.0f, 1.8f);
            return 6;
        }
        for (int i = 0; i < 4; i++)
            out[i] = mk(a + (i-1.5f)*0.25f, 190.0f, 4.0f, 1.5f);
        return 4;
    }
};

class CelestialStag : public Enemy {
public:
    CelestialStag() : Enemy(320, 160, 325, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "CELESTIAL STAG"; }
    float       fire_interval() const override { return ENRAGED ? 0.8f : 1.2f; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) {
            for (int i = 0; i < 4; i++)
                out[i] = mk(a + (i-1.5f)*0.3f, 205.0f, 4.0f, 1.7f);
            out[4] = mk(a + PI/2.0f, 160.0f, 3.5f, 1.2f);
            out[5] = mk(a - PI/2.0f, 160.0f, 3.5f, 1.2f);
            for (int i = 0; i < 6; i++)
                out[i+6] = mk(i * TAU/6.0f, 80.0f, 4.0f, 1.2f);
            return 12;
        }
        for (int i = 0; i < 4; i++)
            out[i] = mk(a + (i-1.5f)*0.3f, 185.0f, 4.0f, 1.5f);
        out[4] = mk(a + PI/2.0f, 140.0f, 3.5f, 1.0f);
        out[5] = mk(a - PI/2.0f, 140.0f, 3.5f, 1.0f);
        return 6;
    }
};

class Igtuk : public Enemy {
    int phase = 0;
public:
    Igtuk() : Enemy(320, 160, 340, {0.5f,0.5f,0.5f,0.5f,0.75f,1.0f,0.75f}) {}
    const char* name()          const override { return "IGTUK"; }
    float       fire_interval() const override { return ENRAGED ? 0.65f : 1.0f; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        if (ENRAGED) {
            // phase shot + bouncing ghost projectiles simultaneously
            out[0] = mk(aim_at(x,y,px,py), 220.0f, 4.5f, 2.0f);
            for (int i = 0; i < 6; i++)
                out[i+1] = mkb(ernd() * TAU, 140.0f, 3.5f, 1.1f);
            return 7;
        }
        if (phase % 2 == 0) {
            out[0] = mk(aim_at(x,y,px,py), 200.0f, 4.0f, 1.6f);
            phase++; return 1;
        } else {
            // ghost shots bounce around the arena
            for (int i = 0; i < 6; i++)
                out[i] = mkb(ernd() * TAU, 120.0f, 3.5f, 0.9f);
            phase++; return 6;
        }
    }
};

// The ajaju, terror of the Garo Hills (A Book of Creatures): like a
// chameleon on long kneeless legs "like bamboo stalks without nodes", with
// twelve long, sharp, forked, sickle-like tongues that lick its prey's flesh
// away; it lures people with a shrill "wa-o, wa-o". HARD tier, 820 HP,
// tongue-red bullets. 64x67 sheets, front only (art/enemies/anim/39_ajaju),
// on one clock of POSE_T a pose (2026-12-13): two idle loops (5 poses: the
// tongues FLUNG on 2, the mouth WIDE on 4), then a lick (3 poses, SHOT OUT on
// the second), 3.38 s in all, both phases. Every shot leaves from its mouth
// (the user). Every shot at one pace, SPEED, but the lick.
// Phase 1 -- high on its stilts at the top, staying put:
//   Tongues -- as they are flung (pose 2), TWELVE forked SICKLES of shots
//              lash out of its mouth every way round (one at the player),
//              each curved and forked at the tip, writhing (turning) as they
//              fly, every other one the other way.
//   Wa-o    -- its mouth wide (pose 4), two shrill rings out of its mouth,
//              "wa" and then "o", half a step apart, quavering as they spread.
//   Lick    -- LICKS long tongues, forked at the tip, shoot out at the player
//              and past, and snap back into its mouth (boomerangs): step
//              aside, and stay there till they are in.
// Phase 2 (half HP) -- it stalks, stiff on its stilts, to the middle of the arena and its tongues
//   become LASERS (the user): six beams out of its mouth, forming harmless
//   with the player in a gap, then hot, SWEEPING round together -- one way,
//   slowing, and back -- to be walked through, staying in a gap; the beams
//   go in three pairs that scissor open and shut, so every other gap GROWS
//   AND SHRINKS (the user); their middle is one glowing ball, seamless (the
//   user); it keeps calling its rings, and licks ONE tongue down the
//   player's own gap.
// Made harder after the user's F4 run of 2026-10-31 (rated 1, HARD): every
// shot at 105, calls of 36.
class Ajaju : public Enemy {
    static constexpr float SPEED = 105.0f, WRITHE = 0.7f;
    static constexpr float MID_X = 320.0f, MID_Y = (ARENA_TOP + ARENA_H) * 0.5f, STALK = 100.0f;   // STALK: four poses of its walk
    static constexpr float FORM = 1.2f, SWING = 1.8f, SWING_PACE = 0.22f;   // the beams sweep SWING rad either way of where they formed
    static constexpr float SCISSOR = 0.28f, SCISSOR_PACE = 0.5f, BALL = 14.0f;   // at 0.33 / 0.9 a closing gap outran the bot   // each pair opens and shuts SCISSOR rad either way
    static constexpr int   TONGUES = 12, TONGUE_N = 8, CALL_N = 36, BEAMS = 6;
    static constexpr float POSE_T = 0.26f, LICK_T = 1.04f, LICK_PAST = 70.0f, LICK_MIN = 200.0f, LICK_MAX = 430.0f, LICK_FAN = 0.5f, CLEAR = 60.0f;   // LICK_T: s out, and s back
    static constexpr int   CYCLE = 13, LICK = 10, FLUNG = 2, CALL = 4, OUT = 11, LICK_N = 11, WALK = 3;   // WALK: its walk's first pose in the lick sheet
    float pose_t = 0.0f;
    int   pose = 0;
    bool  fresh = false;
    int   call_k = 0;
    bool  centred = false;
    float beam_t = 0.0f, beam_a0 = 0.0f;

    void mouth(float* ox, float* oy) const {                   // its drawing's px (64x67, drawn 2x) -> screen: one spot in every pose, so the beams' root keeps still
        *ox = x + (28.5f - 32.0f) * 2.0f; *oy = y + (22.0f - 33.5f) * 2.0f;
    }
    // A tongue: LICK_N shots in a line and a fork, each let go to reach its
    // own place along it, so it shoots out whole and is reeled in whole.
    static int tongue(float mx, float my, float a, float reach, BulletSpawn out[]) {
        for (int k = 0; k < LICK_N + 2; k++) {
            float d = k < LICK_N ? reach * (k + 1) / LICK_N : reach * 1.06f;
            float off = k < LICK_N ? 0.0f : (k == LICK_N ? -10.0f : 10.0f) / reach;
            BulletSpawn b = mk(a + off, 2.0f * d / LICK_T, 2.5f, 5.0f);
            b.from = true; b.ox = mx; b.oy = my;
            b.accel = -2.0f * d / (LICK_T * LICK_T); b.life = 2.0f * LICK_T;
            out[k] = b;
        }
        return LICK_N + 2;
    }
    float beam_a(int k) const {
        float t = fmaxf(beam_t - FORM, 0.0f), open = SCISSOR * sinf(t * SCISSOR_PACE);   // the pairs scissoring
        return beam_a0 + SWING * sinf(t * SWING_PACE) + k * (TAU / BEAMS) + ((k & 1) ? open : -open);
    }
public:
    Ajaju() : Enemy(320, 145, 820, {1.0f,0.75f,1.0f,1.25f,1.25f,1.5f,1.25f}) {}
    const char* name()          const override { return "AJAJU"; }
    int         move_facing()   const override { return FACE_DOWN; }
    float       fire_interval() const override { return 0.0f; }    // all on the pose clock
    bool        stalking()      const { return ENRAGED && !centred; }
    bool        alt_pose()      const override { return stalking() || pose >= LICK; }
    int         anim_frame()    const override { return stalking() ? WALK + pose % 4 : pose >= LICK ? pose - LICK : pose % 5; }
    void update(float dt, float px, float py) override {
        if ((pose_t += dt) >= POSE_T) { pose_t -= POSE_T; pose = (pose + 1) % CYCLE; fresh = true; }
        if (!ENRAGED) return;
        if (!centred) {
            // Stalking to the middle.
            float dx = MID_X - x, dy = MID_Y - y, d = hypotf(dx, dy), st = STALK * dt;
            if (d > st) { x += dx / d * st; y += dy / d * st; return; }
            x = MID_X; y = MID_Y; centred = true; beam_t = 0.0f; pose = 0; pose_t = 0.0f; fresh = false;
            float mx, my;
            mouth(&mx, &my);
            beam_a0 = aim_at(mx, my, px, py) + PI / BEAMS;        // the player in the middle of a gap
            return;
        }
        beam_t += dt;
    }
    int telegraphs(TeleLine out[], int max) const override {
        if (!centred || max < BEAMS + 1) return 0;
        // The tongue lasers: growing out harmless, then hot and sweeping.
        float mx, my;
        mouth(&mx, &my);
        float k = fminf(beam_t / FORM, 1.0f);
        k = 1.0f - (1.0f - k) * (1.0f - k);
        for (int b = 0; b < BEAMS; b++) {
            float a = beam_a(b);
            TeleLine L{ mx, my, mx + cosf(a) * 900.0f * k, my + sinf(a) * 900.0f * k };
            L.stage = beam_t < FORM ? 0 : 1;
            L.hurt_w = L.stage == 1 ? 5.0f : 0.0f;
            out[b] = L;
        }
        TeleLine ball{ mx, my, mx, my };                          // their middle: one ball, drawn over the roots (harmless)
        ball.stage = 1; ball.orb = BALL * k;
        out[BEAMS] = ball;
        return BEAMS + 1;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        if (!fresh || max < 160) return 0;
        fresh = false;
        if (stalking()) return 0;                                 // on the move
        int n = 0;
        float mx, my;
        mouth(&mx, &my);
        if (pose == OUT) {
            // The lick: out past where the player stands, and back in.
            float d = hypotf(px - mx, py - my), a = aim_at(mx, my, px, py), reach = fminf(fmaxf(d + LICK_PAST, LICK_MIN), LICK_MAX);
            if (d < CLEAR) return 0;
            int m = ENRAGED ? 1 : 3;
            for (int k = 0; k < m; k++) n += tongue(mx, my, a + (k - (m - 1) * 0.5f) * LICK_FAN, reach, out + n);
        } else if (pose < LICK && pose % 5 == FLUNG && !ENRAGED) {
            // The tongues: twelve forked sickles -- a curved run of six, then
            // the fork's two prongs -- lashing out every way, writhing.
            static float sx[TONGUE_N], sy[TONGUE_N];
            static bool built = false;
            if (!built) {
                built = true;
                for (int k = 0; k < 6; k++) {                    // the blade: along x, bending up as it goes
                    float f = k / 5.0f;
                    sx[k] = 8.0f + 30.0f * f; sy[k] = -10.0f * f * f;
                }
                sx[6] = 44.0f; sy[6] = -16.0f;                    // the fork
                sx[7] = 44.0f; sy[7] = -6.0f;
            }
            float a = aim_at(mx, my, px, py);
            for (int k = 0; k < TONGUES && n + TONGUE_N <= max; k++)
                n += shape_shots(mx, my, a + k * (TAU / TONGUES), SPEED, (k & 1) ? -WRITHE : WRITHE, 0.4f, sx, sy, TONGUE_N, out + n);
        } else if (pose < LICK && pose % 5 == CALL && hypotf(px - mx, py - my) >= CLEAR) {   // never on top of them
            // Wa-o: two quavering rings, half a step apart (among the
            // lasers, one).
            int rings = ENRAGED ? 1 : 2;
            float turn = (call_k++ & 1) * 0.5f;
            for (int r = 0; r < rings; r++)
                for (int k = 0; k < CALL_N && n < max; k++) {
                    BulletSpawn b = mk((k + turn + r * 0.5f) * (TAU / CALL_N), SPEED * (r ? 0.8f : 1.0f), 2.5f, 5.0f);
                    b.from = true; b.ox = mx; b.oy = my;
                    b.zig = 0.3f; b.zig_every = 0.18f;
                    out[n++] = b;
                }
        }
        return n;
    }
};

class SlideRockBolter : public Enemy {
public:
    SlideRockBolter() : Enemy(320, 160, 380, {0.75f,1.5f,0.75f,1.5f,1.25f,1.0f,1.0f}) {}
    const char* name()          const override { return "SLIDE-ROCK BOLTER"; }
    float       fire_interval() const override { return ENRAGED ? 1.3f : 2.0f; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) {
            for (int i = 0; i < 5; i++)
                out[i] = mk(a + (i-2)*0.35f, 165.0f, 6.5f, 3.0f);
            out[5] = mk(a + PI/2.0f, 130.0f, 5.0f, 2.0f);
            out[6] = mk(a - PI/2.0f, 130.0f, 5.0f, 2.0f);
            return 7;
        }
        for (int i = 0; i < 5; i++)
            out[i] = mk(a + (i-2)*0.35f, 140.0f, 6.0f, 2.5f);
        return 5;
    }
};

class Sasnalkahi : public Enemy {
public:
    Sasnalkahi() : Enemy(320, 160, 400, {0.75f,1.5f,0.75f,1.5f,1.25f,1.0f,1.0f}) {}
    const char* name()          const override { return "SASNALKAHI"; }
    float       fire_interval() const override { return ENRAGED ? 1.1f : 1.8f; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) {
            for (int i = 0; i < 7; i++)
                out[i] = mk(a + (i-3)*0.28f, 200.0f, 5.5f, 2.6f);
            out[7] = mksp(a, 60.0f, 0.4f);
            return 8;
        }
        for (int i = 0; i < 5; i++)
            out[i] = mk(a + (i-2)*0.3f, 175.0f, 5.5f, 2.2f);
        out[5] = mksp(a, 55.0f, 0.5f);
        return 6;
    }
};

// ── Ocean enemies (IDs 42–49) ─────────────────────────────────────────────────

// The nykur of Iceland (A Book of Creatures): the water horse, a fine
// dapple-grey horse waiting by lakes and the sea, tempting people to ride it,
// held to its back "as if held fast by glue", then galloping into the water
// and drowning them; it gives itself away by its hooves, which face backwards. HARD tier, 840 HP, lake-grey bullets.
// Side on (art/enemies/anim/42_nykur), on one clock of POSE_T a pose
// (2026-12-14): the run 4 poses a stride, the wall 4 poses. Every shot leaves from the part of
// it that makes it (the user): its backward hooves, its mane, its muzzle.
// Every shot at one pace, SPEED, and every one rolls along in WAVES like
// water (the user): its heading swinging WAVE either side, smoothly.
// Phase 1 -- it GALLOPS from wall to wall across the top, a beat at each end:
//   Hooves  -- its backward hooves kick water out behind it as it runs: a
//              pair back and down off each hoof -- sheets of spray
//              trailing across the arena: KICKS a pose.
//   Mane    -- as it tosses its head (pose 3 of a stride, and the last at
//              the wall) its wet mane flings a fan of drops at the player.
//   Beckon  -- only when it stands at a wall (the user): as it neighs
//              (pose 2 there), a ripple out of its muzzle -- a ring.
// Phase 2 (half HP) -- the drowning: it DRAGS you toward it (a pull, the
//   rider it carries off) and gallops faster, three off each hoof, and each
//   beckon is two rings, half a step apart. At the
//   wall its mane flings GLUE instead of drops: caught, you crawl while it
//   drags you. One short burst a stop, and
//   never within GLUE_GAP s of the last, so that has always worn off. (Kept gentle: the user.)
static int glue_spit(float mx, float my, float px, float py, int m, BulletSpawn out[], int max);   // below, Bes Rap's
class Nykur : public Enemy {
    static constexpr float SPEED = 85.0f, RUN = 200.0f, RUN2 = 250.0f, RUN_Y = 140.0f, POSE_T = 0.26f, DRAG = 28.0f;   // eased (the user)
    static constexpr float WAVE = 0.45f, WAVE_W = 3.0f;
    static BulletSpawn water(float a) { BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f); b.wave = WAVE; b.wave_w = WAVE_W; return b; }
    static constexpr int   RIPPLE_N = 20, KICKS = 2, TOSS = 2, NEIGH = 1, SWING = 3, GLUE_N = 9;   // TOSS: the run's pose; NEIGH, SWING: the wall's
    static constexpr float GLUE_LIFE = 2.6f, GLUE_GAP = 4.2f, CLEAR = 70.0f, NEAR = 45.0f;   // no drops, ring or glue within CLEAR of the player, no spray within NEAR
    int   dir = 1, beckons = 0;
    float pose_t = 0.0f;
    int   pose = 0, kicks = 0;
    float glue_wait = 0.0f;                                    // s until it may fling glue again
    bool  walled = false, fresh = false;                       // walled: stopped at a wall

    // Its drawing's canvas px (build.py, drawn 2x), facing right -> screen,
    // mirrored when it runs left.
    void at(float fx, float fy, float* ox, float* oy) const {
        *ox = x + (fx - 40.0f) * 2.0f * dir; *oy = y + (fy - 40.5f) * 2.0f;
    }
    int drops(float mx, float my, float px, float py, BulletSpawn out[]) const {
        float a = aim_at(mx, my, px, py);
        for (int k = 0; k < 9; k++) {
            out[k] = water(a + (k - 4) * 0.16f);
            out[k].from = true; out[k].ox = mx; out[k].oy = my;
        }
        return 9;
    }
public:
    Nykur() : Enemy(90, RUN_Y, 840, {1.0f,1.0f,1.0f,1.25f,1.0f,1.25f,1.25f}) {}
    const char* name()          const override { return "NYKUR"; }
    float       fire_interval() const override { return 0.0f; }    // all on the pose clock
    int         anim_frame()    const override { return walled ? 4 + pose : pose; }
    float       pull()          const override { return ENRAGED ? DRAG : 0.0f; }
    int         move_facing()   const override { return dir > 0 ? FACE_RIGHT : FACE_LEFT; }   // side on, running
    void update(float dt, float, float) override {
        if (glue_wait > 0.0f) glue_wait -= dt;
        if ((pose_t += dt) >= POSE_T) {
            pose_t -= POSE_T;
            pose++; fresh = true; kicks = 0;
            if (pose == 4) { pose = 0; if (walled) { walled = false; return; } }   // off again
        }
        if (walled) return;                                      // a beat at the wall
        float edge = dir > 0 ? ARENA_W - 90.0f : 90.0f, st = (ENRAGED ? RUN2 : RUN) * dt;
        if (fabsf(edge - x) <= st) { x = edge; dir = -dir; walled = true; pose = 0; pose_t = 0.0f; fresh = false; return; }   // turned back to the arena
        x += dir * st;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (max < 64) return 0;
        bool now = fresh;
        fresh = false;
        float mx, my;
        if (!walled) {
            int fan = ENRAGED ? 3 : 2;
            while (kicks < KICKS && pose_t >= kicks * POSE_T / KICKS) {
                // The hooves: a fan kicked back and down off each.
                kicks++;
                static const float HX[4][2] = { {37, 50}, {35, 46}, {32, 42}, {31, 54} }, HY[4][2] = { {66, 67}, {72, 72}, {72, 68}, {68, 72} };   // as drawn, per pose
                for (int h = 0; h < 2; h++) {
                    float hx, hy;
                    at(HX[pose][h], HY[pose][h], &hx, &hy);
                    if (hypotf(px - hx, py - hy) < NEAR) continue;
                    for (int k = 0; k < fan; k++) {
                        float down = 0.35f + k * (0.8f / (fan - 1));  // from nearly flat behind to steeply down
                        float a = dir > 0 ? PI - down : down;           // behind it: the way it came
                        BulletSpawn b = water(a);
                        b.from = true; b.ox = hx; b.oy = hy;
                        out[n++] = b;
                    }
                }
            }
            at(31.0f, 23.0f, &mx, &my);                              // its mane, streaming
            if (now && pose == TOSS && hypotf(px - mx, py - my) >= CLEAR) n += drops(mx, my, px, py, out + n);
            return n;
        }
        if (now && pose == NEIGH) {
            // The beckon: a ripple out of its muzzle (phase 2, two).
            at(50.0f, 15.0f, &mx, &my);
            if (hypotf(px - mx, py - my) < CLEAR) return n;
            float turn = (beckons++ & 1) * 0.5f;
            for (int r = 0; r < (ENRAGED ? 2 : 1); r++)
                for (int k = 0; k < RIPPLE_N; k++) {
                    BulletSpawn b = water((k + turn + r * 0.5f) * (TAU / RIPPLE_N));
                    if (r) { b.vx *= 0.8f; b.vy *= 0.8f; b.wave = -WAVE; }   // the second ring slower, rolling the other way
                    b.from = true; b.ox = mx; b.oy = my;
                    out[n++] = b;
                }
        }
        if (now && pose == SWING) {
            // The mane swung at the wall: drops, or the glue.
            at(31.0f, 25.0f, &mx, &my);
            if (hypotf(px - mx, py - my) < CLEAR) return n;
            if (!ENRAGED || glue_wait > 0.0f) return n + drops(mx, my, px, py, out + n);
            glue_wait = GLUE_GAP;
            int g = glue_spit(mx, my, px, py, GLUE_N, out + n, GLUE_N);
            for (int k = n; k < n + g; k++) { out[k].life = GLUE_LIFE; out[k].fade_out = true; }   // worn off within GLUE_GAP: its life and the 1.5 s it sticks
            n += g;
        }
        return n;
    }
};

// The sazae-oni of Japan (A Book of Creatures): Toriyama Sekien's
// "Horned Turban Shell Demon", a creature "emerging from a large horned
// turban shell"; the page gives it no attacks, so these are the game's own.
// HARD tier, 860 HP, mother-of-pearl bullets. Front only
// (art/enemies/anim/43_sazae_oni), one loop of 5 poses on a clock of POSE_T
// (2026-12-14): rest, SPINES BRISTLED, drawing a breath, JAWS WIDE, SHRUNK
// into its shell; each attack once a loop, 1.3 s, on its own pose.
// Sitting in its shell, always facing front. Every shot leaves from the part
// of it that makes it (the user): its shell's spines, its fanged mouth. Every
// shot at one pace, SPEED.
// Phase 1:
//   Spines -- as they bristle (pose 1) the spines round its whorls fire:
//             sixteen SPIKES, dashes of three, the shell turned a step each
//             time -- a turning star of spikes.
//   Bite   -- its jaws wide (pose 3): JAWS -- two arcs of
//             shots out of its mouth, above and below the player's line,
//             curling in to close on it like teeth.
//   Shell  -- as it shrinks back (pose 4), a ring off its shell.
// Phase 2 (half HP) -- the GREAT SHELL (the user): its whorls are drawn in
//   shots over the whole arena, a massive spiral silhouette round it that
//   SPINS, the arms sliding slowly outward as it turns -- keep between them.
//   It GROWS from the middle out, the whorl laid down along itself at
//   WHORL_RATE shots a second, so its edge comes on slowly enough to see and
//   step clear of (the user: time to react); none is put down within
//   SHELL_HOLE of the player; it stays to the end. And it SUCKS the player
//   in (the user) while the first phase's patterns go on, lighter: half
//   the spikes, a thinner ring.
class SazaeOni : public Enemy {
    static constexpr float SPEED = 90.0f, POSE_T = 0.26f, NEAR = 45.0f, SPINE_STEP = 0.2f, JAW_CURL = 0.25f;   // NEAR: no shot starts within this of the player   // the jaws meet ~160-270 px out
    static constexpr int   SHELL_N = 22, SPIKES = 24, BRISTLE = 1, JAWS = 3, SHRINK = 4;
    // The great shell: an Archimedean spiral r = WHORL_R0 + WHORL_C * th out
    // to WHORL_MAX (the arena's far corners), a shot every WHORL_STEP px
    // along it, turning WHORL_W rad/s (its arms slide out WHORL_C*WHORL_W px/s).
    static constexpr float WHORL_R0 = 34.0f, WHORL_C = 15.0f, WHORL_MAX = 480.0f, WHORL_STEP = 15.0f, WHORL_W = 0.3f;
    static constexpr float SHELL_HOLE = 50.0f, WHORL_RATE = 40.0f, SUCK = 30.0f;
    static constexpr int   WHORL_CAP = 640;
    float pose_t = 0.0f, spine_a = 0.0f;
    int   pose = 0;
    bool  fresh = false;
    float wx[WHORL_CAP], wy[WHORL_CAP];                         // the great shell's spots, relative to its middle
    int   whorl_n = -1, whorl_done = 0;                          // -1: not built
    float whorl_t = 0.0f;                                        // since it began to be laid down

    void at(float fx, float fy, float* ox, float* oy) const {   // its drawing's canvas px (build.py, drawn 2x) -> screen
        *ox = x + (fx - 39.5f) * 2.0f; *oy = y + (fy - 39.5f) * 2.0f;
    }
public:
    SazaeOni() : Enemy(320, 138, 860, {0.4f,1.75f,0.4f,1.5f,1.25f,0.6f,0.6f}) {}
    const char* name()          const override { return "SAZAE-ONI"; }
    int         move_facing()   const override { return FACE_DOWN; }
    float       fire_interval() const override { return 0.0f; }    // all on the pose clock
    int         anim_frame()    const override { return pose; }
    float       pull()          const override { return whorl_n >= 0 ? SUCK : 0.0f; }
    void update(float dt, float, float) override {
        if ((pose_t += dt) >= POSE_T) { pose_t -= POSE_T; pose = (pose + 1) % 5; fresh = true; }
        if (whorl_n >= 0) whorl_t += dt;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (ENRAGED) {
            float cx, cy;
            at(39.5f, 51.0f, &cx, &cy);                          // the shell's middle
            if (whorl_n < 0) {
                // Build the spiral: step along it WHORL_STEP px at a time.
                whorl_n = 0;
                for (float th = 0.0f; whorl_n < WHORL_CAP; ) {
                    float r = WHORL_R0 + WHORL_C * th;
                    if (r > WHORL_MAX) break;
                    wx[whorl_n] = cosf(th) * r; wy[whorl_n] = sinf(th) * r; whorl_n++;
                    th += WHORL_STEP / hypotf(r, WHORL_C);              // ds = sqrt(r^2 + c^2) dth
                }
            }
            // Grow the shell along itself, the spots turned on by as far as
            // it has spun, so it's one shape.
            float turn = WHORL_W * whorl_t, ct = cosf(turn), st = sinf(turn);
            int end = (int)(whorl_t * WHORL_RATE) + 1;
            if (end > whorl_n) end = whorl_n;
            for (; whorl_done < end && n < max; whorl_done++) {
                float sx = cx + wx[whorl_done] * ct - wy[whorl_done] * st, sy = cy + wx[whorl_done] * st + wy[whorl_done] * ct;
                if (hypotf(sx - px, sy - py) < SHELL_HOLE) continue;   // never on the player
                BulletSpawn b = mk(0.0f, 0.0f, 2.5f, 5.0f);
                b.from = true; b.ox = sx; b.oy = sy;
                b.orbit_about = true; b.orbit_cx = cx; b.orbit_cy = cy; b.orbit_w = WHORL_W;
                out[n++] = b;
            }
        }
        if (!fresh || n + 3 * SPIKES > max) return n;
        fresh = false;
        float cx, cy;
        at(39.5f, 51.0f, &cx, &cy);
        if (pose == BRISTLE) {
            // The spines: spikes -- dashes of three -- off the shell's edge,
            // a step round each time.
            int m = ENRAGED ? SPIKES / 2 : SPIKES;                  // lighter among the whorls
            spine_a += SPINE_STEP;
            for (int k = 0; k < m; k++) {
                float a = spine_a + k * (TAU / m);
                if (hypotf(cx + cosf(a) * 58.0f - px, cy + sinf(a) * 50.0f - py) < NEAR) continue;
                for (int d = 0; d < 3; d++) {
                    BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = cx + cosf(a) * (58.0f - d * 7.0f); b.oy = cy + sinf(a) * (50.0f - d * 7.0f);
                    out[n++] = b;
                }
            }
        } else if (pose == JAWS) {
            // The bite: jaws -- two arcs from its mouth, above and below the
            // player's line, curling in to close on it.
            float mx, my;
            at(39.5f, 59.0f, &mx, &my);
            if (hypotf(px - mx, py - my) < NEAR) return n;
            float a = aim_at(mx, my, px, py);
            for (int jaw = -1; jaw <= 1; jaw += 2)
                for (int k = 0; k < 7; k++) {
                    BulletSpawn b = mk(a + jaw * (0.45f + k * 0.05f), SPEED, 2.5f, 5.0f);   // the jaw's teeth, a row
                    b.from = true; b.ox = mx; b.oy = my;
                    b.orbit_w = -jaw * JAW_CURL;                    // curling in toward the line
                    out[n++] = b;
                }
        } else if (pose == SHRINK) {
            // Shrinking back: a ring off its shell's edge.
            float turn = ernd() * TAU;
            int ring = ENRAGED ? SHELL_N / 2 : SHELL_N;
            for (int k = 0; k < ring; k++) {
                float a = turn + k * (TAU / ring);
                BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = cx + cosf(a) * 48.0f; b.oy = cy + sinf(a) * 46.0f;
                if (hypotf(b.ox - px, b.oy - py) < NEAR) continue;
                out[n++] = b;
            }
        }
        return n;
    }
};

// Its hand's outline: the front view's (frame 0 of 44_itqiirpak.png), 103
// points evened out round it by arc length, in screen px at 2.5 an art px
// about the palm's mouth (art 66, 60). Traced by the pattern session's
// hand_outline.py (cv2 contour of the alpha). Upright, fingers up, thumb out
// to the left.
static const float ITQ_HAND[103][2] = {
    {10,-118},{4,-112},{-0,-105},{-2,-97},{-3,-88},{-5,-80},{-3,-72},{-4,-64},{-5,-55},{-9,-50},
    {-10,-58},{-13,-66},{-15,-74},{-16,-82},{-20,-90},{-22,-98},{-25,-106},{-32,-110},{-41,-110},{-48,-106},
    {-52,-98},{-54,-90},{-55,-82},{-52,-74},{-49,-66},{-42,-63},{-35,-59},{-35,-50},{-35,-41},{-35,-32},
    {-37,-24},{-40,-16},{-43,-9},{-49,-3},{-57,-0},{-64,-5},{-69,-10},{-76,-15},{-85,-14},{-91,-8},
    {-95,-1},{-94,7},{-88,13},{-81,17},{-73,20},{-68,26},{-60,30},{-53,33},{-46,38},{-39,44},
    {-32,47},{-24,50},{-17,54},{-11,60},{-7,67},{0,70},{9,70},{18,70},{27,70},{34,67},
    {40,61},{45,54},{45,45},{49,38},{52,31},{55,23},{55,14},{55,5},{55,-4},{55,-13},
    {58,-21},{62,-28},{69,-30},{76,-26},{83,-23},{87,-30},{90,-38},{92,-46},{88,-53},{82,-59},
    {74,-60},{66,-58},{69,-66},{70,-74},{68,-83},{64,-90},{56,-92},{48,-91},{42,-85},{37,-79},
    {32,-72},{29,-64},{26,-56},{22,-49},{20,-55},{20,-64},{22,-72},{24,-81},{25,-89},{27,-97},
    {29,-105},{26,-112},{19,-118},
};

// The Itqiirpak, the hand with mouths. It OPENS with its GRASP (the story
// session's briefs, 2026-11-07/08: the intro's forced loss, and the bomb that
// tells that fight from the real one) -- the outline of its own hand in
// shots, which can't be dodged:
//   Born   -- the outline grows out of the middle of the hand, from a
//             point, to its full size: the hand itself as drawn (260x176),
//             laid over it. Only then does it chase (the user: "starts right
//             in the middle then once it fully grows then it chases").
//   Follow -- it comes for the player, slowly, faster and faster (past a
//             sprint), till he's in the middle of it, its palm's mouth on
//             him. A closed outline, its shots overlapping: its edge can't
//             pass him by -- he's hit on the way in.
//   Grab   -- round him it grows out (harmless, unlit), holds a beat, and slowly shrinks down
//             onto him, following him: a hit. Again and again -- the third
//             hit of the intro's 3 bars kills.
// A bar a hit. A bomb (X) clears it at any point, and its fight proper begins.
// The user: "the bullets that form the outline start at the enemy's actual
// position, shrink and then grow to the outline, then slowly follow the
// player, increasing speed ... the outline shrinks its outline down to the
// player 2 more times, killing it".
class Itqiirpak : public Enemy {
    static constexpr int   GRASP_N = 103;
    static constexpr float SIZE    = 0.8f;        // the table's 2.5 an art px to the sprite's 2
    static constexpr float WAIT_T  = 0.8f;        // the fight's start to its birth
    static constexpr float BORN_T  = 1.0f;        // growing from the hand's middle to the whole hand
    static constexpr float FOLLOW_V0 = 40.0f, FOLLOW_A = 110.0f, FOLLOW_MAX = 380.0f;   // px/s, px/s^2: past the 250 sprint
    static constexpr float GROW_T  = 0.7f, HOLD_T = 0.5f, SHRINK_T = 2.2f;              // a grab
    static constexpr float WIDE    = 1.3f;        // how far round him it grows
    enum GraspStage { G_WAIT, G_BORN, G_FOLLOW, G_GROW, G_HOLD, G_SHRINK };
    bool  opening = true;                         // grasping, until a bomb
    GraspStage gs = G_WAIT;
    float gt = 0.0f;                              // seconds into the stage
    float gcx = 0.0f, gcy = 0.0f;                 // the outline's palm mouth, on screen
    float gscale = 1.0f, gfrom = 1.0f, gspeed = 0.0f;
    bool  spawned = false;
    int   phase = 0;
    float gape  = 0.0f;   // seconds left with its mouths wide, a shot leaving
    int   tip   = 0;      // the fingertip the next aimed shot leaves
    // Where its mouths are in pose 2 of each view, sheet pixels on its 130x88 frame, drawn 2x about the middle.
    // In order D DR R UR U UL L DL. From behind, the rings come through the back of the hand.
    static int view(int facing) {
        switch (facing) {
            case FACE_DOWN:       return 0;
            case FACE_DOWN_RIGHT: return 1;
            case FACE_RIGHT:      return 2;
            case FACE_UP_RIGHT:   return 3;
            case FACE_UP:         return 4;
            case FACE_UP_LEFT:    return 5;
            case FACE_LEFT:       return 6;
            default:              return 7;
        }
    }
    void palm(int v, float* ox, float* oy) const {
        static const float P[8][2] = {{67,62},{68,57},{60,52},{65,50},{65,50},{61,50},{55,55},{61,57}};
        *ox = x + (P[v][0] - 65.0f) * 2.0f;
        *oy = y + (P[v][1] - 44.0f) * 2.0f;
    }
    void fingertip(int v, int t, float* ox, float* oy) const {
        static const float T[8][4][2] = {
            {{50,27},{71,20},{88,30},{98,45}}, {{59,23},{73,19},{88,25},{93,40}}, {{60,37},{73,25},{61,30},{62,45}},
            {{42,25},{42,30},{36,38},{56,15}}, {{29,42},{43,22},{59,16},{87,22}}, {{61,25},{61,17},{59,32},{63,37}},
            {{57,22},{70,29},{78,34},{68,35}}, {{70,23},{56,19},{41,25},{36,40}},
        };
        *ox = x + (T[v][t][0] - 65.0f) * 2.0f;
        *oy = y + (T[v][t][1] - 44.0f) * 2.0f;
    }
    void stage(GraspStage g) { gs = g; gt = 0.0f; gfrom = gscale; }
public:
    Itqiirpak() : Enemy(320, 160, 445, {1.25f,1.5f,2.0f,0.75f,0.75f,1.5f,1.0f}) {}
    const char* name()          const override { return "ITQIIRPAK"; }
    float       fire_interval() const override { return opening ? 0.05f : ENRAGED ? 1.0f : 1.5f; }
    // Its mouths wide, tongues out, as a shot leaves; its idle otherwise.
    int anim_frame() const override { return gape > 0.0f ? 2 : -1; }
    void update(float dt, float px, float py) override {
        if (gape > 0.0f) gape -= dt;
        if (!opening) return;
        gt += dt;
        switch (gs) {
        case G_WAIT:
            if (gt >= WAIT_T) {
                stage(G_BORN);
                gape = BORN_T;
                gcx = x; gcy = y; gscale = 0.0f;      // a point, the hand's middle
            }
            break;
        case G_BORN: {
            // Grown, its palm's mouth is on the sprite's (art 66, 60 on the
            // 130x88 frame, drawn 2x about its middle): the outline lies
            // exactly over the hand as drawn.
            gscale = fminf(gt / BORN_T, 1.0f);
            gcx = x + (66.0f - 65.0f) * 2.0f * gscale; gcy = y + (60.0f - 44.0f) * 2.0f * gscale;
            if (gt >= BORN_T) { gscale = 1.0f; stage(G_FOLLOW); gspeed = FOLLOW_V0; }
            break;
        }
        case G_FOLLOW: {
            gspeed = fminf(gspeed + FOLLOW_A * dt, FOLLOW_MAX);
            float dx = px - gcx, dy = py - gcy, d = hypotf(dx, dy), step = gspeed * dt;
            if (d <= step || d < 4.0f) { gcx = px; gcy = py; stage(G_GROW); }
            else { gcx += dx / d * step; gcy += dy / d * step; }
            break;
        }
        default: {
            // A grab: round him, moving exactly as he does -- he is always
            // in its middle, however he runs (the user).
            gcx = px; gcy = py;
            if (gs == G_GROW) {
                gscale = gfrom + (WIDE - gfrom) * fminf(gt / GROW_T, 1.0f);
                if (gt >= GROW_T) stage(G_HOLD);
            } else if (gs == G_HOLD) {
                if (gt >= HOLD_T) stage(G_SHRINK);
            } else {
                gscale = WIDE * fmaxf(1.0f - gt / SHRINK_T, 0.0f);
                if (gt >= SHRINK_T) stage(G_GROW);       // shut on him: out again, and again
            }
        }
        }
    }
    // Harmless while it grows back out round him (its edge sweeping off him,
    // not onto him): only its coming for him and its shrinking hit.
    bool puppet_hurts() const override { return gs != G_GROW; }
    // Its body doesn't hurt while it grasps (the user): only the outline
    // does. Once it's bombed, touching it hurts as any enemy's does.
    float contact_damage() const override { return opening ? 0.0f : Enemy::contact_damage(); }
    bool puppet_at(int slot, float* ox, float* oy) const override {
        if (!opening || gs == G_WAIT || slot < 0 || slot >= GRASP_N) return false;
        *ox = gcx + ITQ_HAND[slot][0] * SIZE * gscale;
        *oy = gcy + ITQ_HAND[slot][1] * SIZE * gscale;
        return true;
    }
    // A bomb breaks its grasp for good: the fight proper, its first volley a
    // moment after.
    void on_bomb() override {
        if (!opening) return;
        opening = false;
        fire_timer = 1.2f;
    }
    // Rings from the palm; the aimed shots each from a fingertip in turn.
    int fire(float px, float py, BulletSpawn out[], int max) override {
        if (opening) {                                  // the grasp's outline, once, at its birth
            if (gs == G_WAIT || spawned || max < GRASP_N) return 0;
            spawned = true;
            for (int i = 0; i < GRASP_N; i++) {
                BulletSpawn b = mk(0.0f, 0.0f, 4.0f, (float)HP_PER_BAR);   // a bar a hit, exactly
                b.from = true; puppet_at(i, &b.ox, &b.oy);
                b.puppet = i;
                out[i] = b;
            }
            return GRASP_N;
        }
        gape = 0.25f;
        const int v = view(facing_toward(px - x, py - y));
        const int rings = ENRAGED ? 10 : (phase % 2 == 0 ? 10 : 0);
        int n = shots(px, py, out);
        float ox, oy;
        for (int i = 0; i < n; i++) {
            if (i < rings) palm(v, &ox, &oy);
            else { fingertip(v, tip, &ox, &oy); tip = (tip + 1) % 4; }
            out[i].from = true; out[i].ox = ox; out[i].oy = oy;
        }
        return n;
    }
private:
    int shots(float px, float py, BulletSpawn out[]) {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) {
            for (int i = 0; i < 10; i++)
                out[i] = mk(i * TAU/10.0f, 120.0f, 4.0f, 1.5f);
            for (int i = 0; i < 5; i++)
                out[i+10] = mk(a + (i-2)*0.22f, 240.0f, 4.5f, 2.3f);
            return 15;
        }
        if (phase % 2 == 0) {
            for (int i = 0; i < 10; i++)
                out[i] = mk(i * TAU/10.0f, 110.0f, 4.0f, 1.3f);
            phase++; return 10;
        } else {
            for (int i = 0; i < 4; i++)
                out[i] = mk(a + (i-1.5f)*0.22f, 220.0f, 4.5f, 2.0f);
            phase++; return 4;
        }
    }
};

class KusaKap : public Enemy {
public:
    KusaKap() : Enemy(320, 160, 475, {0.75f,0.75f,1.0f,1.0f,1.5f,1.25f,1.25f}) {}
    const char* name()          const override { return "KUSA KAP"; }
    float       fire_interval() const override { return ENRAGED ? 1.0f : 1.5f; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) {
            for (int i = 0; i < 8; i++)
                out[i] = mk(a + (i-3.5f)*0.3f, 190.0f, 4.5f, 2.2f);
            for (int i = 0; i < 8; i++)
                out[i+8] = mk(i * TAU/8.0f, 85.0f, 4.0f, 1.4f);
            return 16;
        }
        for (int i = 0; i < 8; i++)
            out[i] = mk(a + (i-3.5f)*0.3f, 165.0f, 4.5f, 1.9f);
        return 8;
    }
};

class Lusca : public Enemy {
    float tentrot = 0.0f;
public:
    Lusca() : Enemy(320, 160, 515, {0.75f,0.75f,1.0f,1.0f,1.5f,1.25f,1.25f}) {}
    const char* name()          const override { return "LUSCA"; }
    float       fire_interval() const override { return ENRAGED ? 1.0f : 1.5f; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) {
            out[0] = mk(a,         235.0f, 5.5f, 2.8f);
            out[1] = mk(a + 0.3f,  205.0f, 5.0f, 2.3f);
            out[2] = mk(a - 0.3f,  205.0f, 5.0f, 2.3f);
            out[3] = mk(a + 0.6f,  175.0f, 4.5f, 1.9f);
            out[4] = mk(a - 0.6f,  175.0f, 4.5f, 1.9f);
            for (int i = 0; i < 8; i++)
                out[i+5] = mk(tentrot + i * TAU/8.0f, 105.0f, 4.0f, 1.4f);
            tentrot += PI / 8.0f;
            return 13;
        }
        out[0] = mk(a,         210.0f, 5.0f, 2.2f);
        out[1] = mk(a + 0.35f, 180.0f, 4.5f, 1.8f);
        out[2] = mk(a - 0.35f, 180.0f, 4.5f, 1.8f);
        for (int i = 0; i < 5; i++)
            out[i+3] = mk(tentrot + i * TAU/5.0f, 90.0f, 4.0f, 1.2f);
        tentrot += PI / 5.0f;
        return 8;
    }
};

class MohaMoha : public Enemy {
public:
    MohaMoha() : Enemy(320, 160, 555, {0.5f,1.5f,0.5f,1.5f,1.5f,0.75f,1.0f}) {}
    const char* name()          const override { return "MOHA-MOHA"; }
    float       fire_interval() const override { return ENRAGED ? 2.0f : 3.0f; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) {
            for (int i = 0; i < 8; i++)
                out[i] = mk(i * TAU/8.0f, 90.0f, 7.5f, 2.8f);
            out[8]  = mk(a,         180.0f, 7.0f, 4.0f);
            out[9]  = mk(a + 0.4f,  150.0f, 6.0f, 3.2f);
            out[10] = mk(a - 0.4f,  150.0f, 6.0f, 3.2f);
            out[11] = mk(a + 0.8f,  120.0f, 5.0f, 2.5f);
            out[12] = mk(a - 0.8f,  120.0f, 5.0f, 2.5f);
            return 13;
        }
        for (int i = 0; i < 6; i++)
            out[i] = mk(i * TAU/6.0f, 80.0f, 7.5f, 2.5f);
        out[6] = mk(a,         160.0f, 6.5f, 3.5f);
        out[7] = mk(a + 0.5f,  130.0f, 5.5f, 2.8f);
        out[8] = mk(a - 0.5f,  130.0f, 5.5f, 2.8f);
        return 9;
    }
};

class Bjarndyrakongur : public Enemy {
public:
    Bjarndyrakongur() : Enemy(320, 160, 595, {0.75f,1.5f,0.75f,1.5f,1.25f,1.0f,1.0f}) {}
    const char* name()          const override { return "BJARNDYRAKONGUR"; }
    int         move_facing()   const override { return FACE_DOWN; }   // its sprite is the front only
    float       fire_interval() const override { return ENRAGED ? 2.0f : 3.0f; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) {
            for (int i = 0; i < 8; i++) {
                float ang = i * TAU/8.0f;
                out[i]   = mk(ang,             110.0f, 5.5f, 2.3f);
                out[i+8] = mk(ang + PI/8.0f,    75.0f, 6.5f, 2.8f);
            }
            out[16] = mk(a,         200.0f, 7.5f, 4.5f);
            out[17] = mk(a + 0.25f, 170.0f, 6.5f, 3.5f);
            out[18] = mk(a - 0.25f, 170.0f, 6.5f, 3.5f);
            out[19] = mksp(a, 50.0f, 0.4f);
            return 20;
        }
        for (int i = 0; i < 8; i++) {
            float ang = i * TAU/8.0f;
            out[i]   = mk(ang,           95.0f, 5.5f, 2.0f);
            out[i+8] = mk(ang + PI/8.0f, 60.0f, 6.5f, 2.5f);
        }
        out[16] = mk(a, 180.0f, 7.0f, 4.0f);
        out[17] = mksp(a, 45.0f, 0.5f);
        return 18;
    }
};

class Physeter : public Enemy {
public:
    // TESTING: a million HP, a punching bag for weapon tests. Was 650.
    Physeter() : Enemy(320, 171, 1000000, {0.75f,0.75f,1.0f,1.0f,1.5f,1.25f,1.25f}) {}
    const char* name()          const override { return "PHYSETER"; }
    float       fire_interval() const override { return ENRAGED ? 1.7f : 2.5f; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        if (ENRAGED) {
            for (int i = 0; i < 16; i++)
                out[i] = mk(i * TAU/16.0f, 120.0f, 5.5f, 2.5f);
            for (int i = 0; i < 7; i++)
                out[i+16] = mk(a + (i-3)*0.28f, 220.0f, 5.0f, 3.0f);
            out[23] = mksp(a,           40.0f, 0.35f);
            out[24] = mksp(a + PI/2.0f, 35.0f, 0.4f);
            out[25] = mksp(a - PI/2.0f, 35.0f, 0.4f);
            return 26;
        }
        for (int i = 0; i < 16; i++)
            out[i] = mk(i * TAU/16.0f, 105.0f, 5.0f, 2.0f);
        for (int i = 0; i < 5; i++)
            out[i+16] = mk(a + (i-2)*0.3f, 200.0f, 5.0f, 2.5f);
        out[21] = mksp(a, 40.0f, 0.4f);
        return 22;
    }
};

// ── Later cryptids (ids 50 on; region in enemy_region) ──────────────────────

// ponytail: placeholders until each one's pattern round -- tier-sized HP and a
// plain shot, so they can be fought (F3) and spawned before their art exists.

// Small Northwoods fearsome critter (A Book of Creatures): it whistles like a
// boiling teakettle, clouds of steam come out of its nostrils, and it walks
// backwards by choice. LOW tier, 300 HP, steam-white bullets.
// Whistle -- on its sprite's whistle frame (idle frame 1, head up, mouth
//   open): lines of pellets aimed at the player, each line rising in speed
//   from back to front like a whistle rising in pitch -- 3 lines (0.30 apart),
//   5 in phase 2 (0.22 apart).
// Steam: every 2.4 s a puff of 4 big bubbles from its nose, blown at the
//   player, easing off to a steady 80 and RICOCHETING off the walls (3
//   bounces, the user's call), so steam keeps crossing the room. Every 1.6 s
//   in phase 2.
// Phase 2 (half HP): it walks backwards -- always away from the player,
//   still facing them -- around the top of the arena, playing its backwards
//   walk (50_teakettler_walk, a trot with the legs stepping toward its tail).
class Teakettler : public Enemy {
    static constexpr float BACK_SPEED = 45.0f;
    static constexpr float STEP_T     = 1.04f;   // seconds per trot cycle: the walk sheet's 4 poses, 260 ms each
    float walk_t = -1.0f;                        // seconds walked; -1 = standing
    float atk_t  = -1.0f;                        // seconds into the steam snort (one step a puff); -1 = idle
    // A whistle line: pellets one behind another along `a`, slow at the back,
    // fast at the front, so the line stretches as it flies.
    static int whistle_line(float a, BulletSpawn out[]) {
        for (int i = 0; i < 4; i++) out[i] = mk(a, 120.0f + i * 30.0f, 2.5f, 5.0f);
        return 4;
    }
public:
    Teakettler() : Enemy(320, 160, 300, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "TEAKETTLER"; }
    int         breath_frame()  const override { return 1; }   // its whistle frame
    float       flap_phase()    const override { return walk_t < 0.0f ? -1.0f : fmodf(walk_t / STEP_T, 1.0f); }
    float       fire_interval() const override { return ENRAGED ? 1.6f : 2.4f; }
    bool        four_views()    const override { return true; }
    bool        alt_pose()      const override { return atk_t >= 0.0f && walk_t < 0.0f; }   // walking, the trot goes on
    void update(float dt, float px, float py) override {
        if (atk_t >= 0.0f && (atk_t += dt) >= 0.26f) atk_t = -1.0f;
        if (!ENRAGED) return;
        float dx = x - px, dy = y - py, d = sqrtf(dx * dx + dy * dy);
        if (d < 1.0f) return;
        x += dx / d * BACK_SPEED * dt;
        y += dy / d * BACK_SPEED * dt;
        // Backing into a wall, it slides along it instead.
        float ox = x - dx / d * BACK_SPEED * dt, oy = y - dy / d * BACK_SPEED * dt;
        x = fminf(fmaxf(x, 90.0f), ARENA_W - 90.0f);
        y = fminf(fmaxf(y, ARENA_TOP + 50.0f), 230.0f);
        // It trots while it's getting anywhere; wedged in a corner, it stands.
        bool moved = fabsf(x - ox) + fabsf(y - oy) > BACK_SPEED * dt * 0.2f;
        walk_t = moved ? (walk_t < 0.0f ? 0.0f : walk_t + dt) : -1.0f;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py);
        int lines = ENRAGED ? 5 : 3, n = 0;
        float step = ENRAGED ? 0.22f : 0.30f;
        for (int i = 0; i < lines; i++) n += whistle_line(a + (i - (lines - 1) * 0.5f) * step, out + n);
        return n;
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float a = aim_at(x,y,px,py) + (ernd() * 2.0f - 1.0f) * 0.5f;
        atk_t = 0.0f;
        for (int i = 0; i < 4; i++) {
            BulletSpawn b = mkb(a + (ernd() * 2.0f - 1.0f) * 0.35f, 120.0f + ernd() * 30.0f, 5.0f, 5.0f);
            b.accel = -60.0f; b.min_speed = 80.0f;   // eases off, then ricochets on at 80
            out[i] = b;
        }
        return 4;
    }
};

// Island-sized turtle: sailors land on its back, light a fire, and it dives
// and drowns them. ELITE, giant, ocean.
class Aspidochelone : public Enemy {
public:
    Aspidochelone() : Enemy(320, 150, 900, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "ASPIDOCHELONE"; }
    float       fire_interval() const override { return 1.4f; }
    int fire(float, float, BulletSpawn out[], int) override {
        float turn = ernd() * TAU;
        for (int i = 0; i < 20; i++) out[i] = mk(turn + i * (TAU / 20), 120.0f, 3.0f, 5.0f);
        return 20;
    }
};

// Vast creature of Tibet whose gaze kills whatever it sees -- unless that
// sees it first. BOSS tier 2, mountains. A living mountain: rock pillars
// bound by flesh. The fight turns on a clock (the user):
//   LEGS -- all you see of it is its legs; it can be fought.
//   DOWN -- it walks backwards to the right, legs stepping in diagonal pairs,
//           then lowers its head into view from above (the turn sheet, 18
//           frames, played forward).
//   SHUT -- the head hangs, eyes shut: the warning to look away.
//   GAZE -- the eyes open (empty voids; their glints, the parts sheet, turned
//           on the player). Face any of the three ways up -- and firing faces
//           you at it -- and the arena washes white for BLIND_T s, the shots
//           only ghosts; look again and it starts over.
//   UP   -- it lifts its head and steps back over you (the turn sheet,
//           played backward), and the legs come round again.
class Sannaja : public Enemy {
    enum Stage { LEGS, DOWN, SHUT, GAZE, UP };
    static constexpr float STAGE1_T = 12.0f, TRANS_T = 2.4f, SHUT_T = 1.0f, GAZE_T = 6.4f, BLIND_T = 5.0f;
    static constexpr int   EYES = 2;
    static constexpr float EX[EYES] = { 133.0f, 107.5f }, EY[EYES] = { 145.5f, 157.0f };   // eye middles, art px (354x225, drawn 2x about its middle)
    static constexpr float LOOK[EYES] = { 3.5f, 3.0f };                                   // how far a glint moves off its middle, art px
    static constexpr int   GLINT_W = 7, LID_X = 7, LID_W = 24;                            // parts sheet: the glint, then each eye's shut lid
    static constexpr float LX[EYES] = { 133.0f, 107.0f }, LY[EYES] = { 145.0f, 157.0f };   // each lid cell's middle, art px
    Stage stage = LEGS;
    float st = 0.0f, white_t = 0.0f;
    float lx = 0.0f, ly = 0.0f;                                                            // where the player is
public:
    Sannaja() : Enemy(320, 150, 1800, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "SANNAJA"; }
    float flap_phase() const override {
        if (stage == DOWN) return fminf(st / TRANS_T, 0.999f);
        if (stage == UP)   return fminf(1.0f - st / TRANS_T, 0.999f);
        return -1.0f;
    }
    bool  alt_pose() const override { return stage == SHUT || stage == GAZE; }   // the head is down
    float blind()    const override { return white_t > 0.0f ? 1.0f : 0.0f; }
    void see_facing(int f) override {
        if (stage == GAZE && (f == FACE_UP || f == FACE_UP_LEFT || f == FACE_UP_RIGHT)) white_t = BLIND_T;
    }
    void update(float dt, float px, float py) override {
        lx = px; ly = py;
        white_t = fmaxf(white_t - dt, 0.0f);
        st += dt;
        static const float LONG[5] = { STAGE1_T, TRANS_T, SHUT_T, GAZE_T, TRANS_T };
        if (st >= LONG[stage]) { st -= LONG[stage]; stage = (Stage)((stage + 1) % 5); }
    }
    int parts(Part out[], int max) const override {
        if ((stage != SHUT && stage != GAZE) || max < EYES) return 0;
        for (int i = 0; i < EYES; i++) {
            float ex = x + (EX[i] - 177.0f) * 2.0f, ey = y + (EY[i] - 112.5f) * 2.0f;
            if (stage == SHUT) { out[i] = { x + (LX[i] - 177.0f) * 2.0f, y + (LY[i] - 112.5f) * 2.0f, LID_X + i * LID_W, 0, LID_W, LID_W }; continue; }
            float dx = lx - ex, dy = ly - ey, d = sqrtf(dx * dx + dy * dy);
            float k = d > 1e-3f ? LOOK[i] * 2.0f / d : 0.0f;
            out[i] = { ex + dx * k, ey + dy * k, 0, 0, GLINT_W, GLINT_W };
        }
        return EYES;
    }
    float       fire_interval() const override { return 1.2f; }
    int fire(float, float, BulletSpawn out[], int) override {
        float turn = ernd() * TAU;
        for (int i = 0; i < 24; i++) out[i] = mk(turn + i * (TAU / 24), 130.0f, 3.0f, 5.0f);
        return 24;
    }
};

// The Beast of Barrisdale (A Book of Creatures): a roaring, flying beast of the
// Knoydart hills on three legs, two in front and one behind, with great wings.
// HARD tier, 880 HP, ember-orange bullets (its small attacks). BIG sheet (100x65,
// redrawn 2026-11-02: a gaunt charcoal beast on salmon bat wings, at Dingbat's
// choppiness: five poses, each held two 130 ms cells); alt = the flight sheet
// for all of phase two; flap = the block, wrapped in its wings for the hang.
// Every shot leaves from the part of it that makes it (the user): its wings, its
// roaring mouth, its feet. Every shot at one pace, SPEED.
// Phase 1 -- three planted feet at the top; the edited view always faces left:
//   Wingbeats -- each downstroke (poses 0 and 3, wings coming down) a gust
//                off each wingtip: a
//                fan leaning out and down, curling back in -- mirrored.
//   Stomp     -- as it settles its weight (idle frames 0 and 8) a small ring
//                off each of its three feet.
//   Roar      -- idle frame 4, from its open mouth: three rings close behind
//                one another, lined up -- thick spokes, lanes between.
// Phase 2 (half HP) -- a harder Dingbat (the user): it takes to the air and
//   goes by turns --
//   Flying  -- FLY_T s along a great figure of eight, OPEN to the player's
//              shots: its legs trail talon-drops (a three-pronged fan
//              straight down, two a pose of its wing stroke, 2026-12-14) and it roars its spokes on taking off.
//   Hanging -- HANG_T s still in the air, wrapped shut in its wings (the block
//              sheet, closing first: the tell), BLOCKING: after CATCH_DELAY any shot within CATCH is
//              caught and flung straight back at the player as two, and it
//              keeps its wingbeats and roar.
//   Nothing thrown within CLEAR of the player.
class BeastOfBarrisdale : public Enemy {
    static constexpr float SPEED = 90.0f, CLEAR = 60.0f, ROAR_CLEAR = 120.0f, TALON_EVERY = 0.13f;   // TALON_EVERY: half a 260 ms pose
    static constexpr float LOOP_W = 0.55f, LOOP_X = 230.0f, LOOP_Y = 80.0f, HOME_Y = 150.0f, FLY_Y = 200.0f;
    static constexpr float FLY_T = 2.4f, HANG_T = 2.0f, CATCH = 76.0f, CATCH_DELAY = 0.35f, RISE = 140.0f;
    static constexpr int   ROAR_N = 24, STOMP_N = 8;
    struct PartFrame { float mouth[2]; float wings[2][2]; float feet[3][2]; };
    // Exact pixel positions in the padded 100x65 cells, matching the shown frame.
    static constexpr PartFrame ART[2][5] = {
        { // grounded: five poses (the 5-frame sheet)
            {{27.0f,51.0f}, {{28.0f,19.0f}, {85.0f,28.0f}}, {{29.0f,61.0f}, {44.0f,61.0f}, {62.0f,61.0f}}},
            {{29.0f,54.0f}, {{32.0f,9.0f}, {70.0f,6.0f}}, {{29.0f,61.0f}, {44.0f,61.0f}, {62.0f,61.0f}}},
            {{28.0f,52.0f}, {{33.0f,18.0f}, {84.0f,19.0f}}, {{29.0f,61.0f}, {44.0f,61.0f}, {62.0f,61.0f}}},
            {{27.0f,51.0f}, {{28.0f,19.0f}, {85.0f,28.0f}}, {{29.0f,61.0f}, {44.0f,61.0f}, {62.0f,61.0f}}},
            {{29.0f,54.0f}, {{32.0f,9.0f}, {70.0f,6.0f}}, {{29.0f,61.0f}, {44.0f,61.0f}, {62.0f,61.0f}}},
        },
        { // airborne: the same
            {{30.0f,51.0f}, {{26.0f,5.0f}, {80.0f,5.0f}}, {{44.0f,52.0f}, {65.0f,55.0f}, {73.0f,54.0f}}},
            {{28.0f,51.0f}, {{20.0f,9.0f}, {87.0f,11.0f}}, {{47.0f,57.0f}, {60.0f,58.0f}, {71.0f,52.0f}}},
            {{26.0f,50.0f}, {{49.0f,31.0f}, {86.0f,48.0f}}, {{46.0f,50.0f}, {56.0f,52.0f}, {66.0f,52.0f}}},
            {{25.0f,51.0f}, {{17.0f,30.0f}, {74.0f,56.0f}}, {{45.0f,47.0f}, {57.0f,49.0f}, {62.0f,50.0f}}},
            {{28.0f,49.0f}, {{18.0f,15.0f}, {87.0f,25.0f}}, {{45.0f,50.0f}, {54.0f,46.0f}, {61.0f,53.0f}}},
        },
    };
    // Its block (the flap sheet, wrapped shut): the roar leaves from the wings' seam, the gusts from its wrists, up top.
    static constexpr int BLOCK_FRAMES = 7;
    static constexpr PartFrame BLOCK[BLOCK_FRAMES] = {
        {{47.0f,54.0f}, {{38.0f,8.0f}, {62.0f,8.0f}}, {{40.0f,55.0f}, {50.0f,57.0f}, {58.0f,55.0f}}},
        {{50.0f,31.0f}, {{37.0f,2.0f}, {65.0f,3.0f}}, {{44.0f,55.0f}, {50.0f,55.0f}, {60.0f,55.0f}}},
        {{50.0f,31.0f}, {{37.0f,3.0f}, {65.0f,4.0f}}, {{44.0f,55.0f}, {50.0f,55.0f}, {60.0f,55.0f}}},
        {{50.0f,31.0f}, {{37.0f,4.0f}, {65.0f,5.0f}}, {{44.0f,55.0f}, {50.0f,55.0f}, {60.0f,55.0f}}},
        {{50.0f,31.0f}, {{37.0f,3.0f}, {65.0f,4.0f}}, {{44.0f,55.0f}, {50.0f,55.0f}, {60.0f,55.0f}}},
        {{50.0f,31.0f}, {{37.0f,2.0f}, {65.0f,3.0f}}, {{44.0f,55.0f}, {50.0f,55.0f}, {60.0f,55.0f}}},
        {{47.0f,54.0f}, {{38.0f,8.0f}, {62.0f,8.0f}}, {{40.0f,55.0f}, {50.0f,57.0f}, {58.0f,55.0f}}},
    };
    int draw_frame = 0;
    float player_x = 320.0f;
    const PartFrame& art() const {
        if (hanging()) return BLOCK[(int)fminf(state_t / 0.26f, BLOCK_FRAMES - 1.0f)];   // a pose a beat, as drawn (flap_phase)
        return ART[ENRAGED ? 1 : 0][draw_frame];
    }
    float loop_t = 0.0f, talon_t = 0.0f, state_t = 0.0f;
    int   talons = 0;                                          // drops still to come this pose
    bool  aloft = false, flying = false, take_off = false;      // aloft: phase 2 started (risen to the loop)
    struct Back { float x, y; } back[32];
    int   nback = 0;

    void at(float fx, float fy, float* ox, float* oy) const {   // art px (100x65, drawn 2x about its middle) -> screen
        *ox = x + (fx - 50.0f) * (mirror_sprite() ? -2.0f : 2.0f);
        *oy = y + (fy - 32.5f) * 2.0f;
    }
    // The roar: three rings close behind one another, lined up -- spokes.
    int roar(float mx, float my, BulletSpawn out[], int max) const {
        int n = 0;
        float turn = ernd() * TAU;
        for (int r = 0; r < 3; r++)
            for (int k = 0; k < ROAR_N && n < max; k++) {
                float a = turn + k * (TAU / ROAR_N);
                BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = mx + cosf(a) * (14.0f + r * 11.0f); b.oy = my + sinf(a) * (14.0f + r * 11.0f);
                out[n++] = b;
            }
        return n;
    }
    bool hanging() const { return aloft && !flying; }
public:
    BeastOfBarrisdale() : Enemy(320, HOME_Y, 880, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "BEAST OF BARRISDALE"; }
    float       fire_interval() const override { return 0.02f; }   // the flight's drops and the catches as they come
    bool        alt_pose()      const override { return ENRAGED; }   // the flight sheet during ascent and flight
    float       flap_phase()    const override { return hanging() ? (fminf(state_t / 0.26f, 6.0f) + 0.5f) / 7.0f : -1.0f; }   // wrapped in its wings for the whole hang (flap goes over alt)
    float       catch_radius()  const override { return hanging() && state_t >= CATCH_DELAY ? CATCH : 0.0f; }
    void        catch_shot(float bx, float by) override { if (nback < 32) back[nback++] = { bx, by }; }
    int         move_facing()   const override { return FACE_DOWN; }   // the one authored view already faces left
    bool        mirror_sprite() const override { return ENRAGED && player_x > x; }
    void update(float dt, float px, float) override {
        player_x = px;
        if (!ENRAGED) return;
        state_t += dt;
        if (!aloft) {
            // Taking off: to where the figure of eight starts.
            float dy = FLY_Y - y, st = RISE * dt;
            if (fabsf(dy) > st) { y += dy > 0.0f ? st : -st; return; }
            aloft = flying = take_off = true; state_t = 0.0f;
            return;
        }
        if (flying) {
            loop_t += dt; talon_t += dt;
            x = 320.0f + LOOP_X * sinf(loop_t * LOOP_W);
            y = FLY_Y + LOOP_Y * sinf(loop_t * 2.0f * LOOP_W);
            if (state_t >= FLY_T) { flying = false; state_t = 0.0f; }
        } else if (state_t >= HANG_T) {
            flying = take_off = true; state_t = 0.0f; talon_t = 0.0f; nback = 0;
        }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        // Its catches flung straight back at the player, two a little apart.
        for (int i = 0; i < nback && n + 2 <= max; i++) {
            if (hypotf(back[i].x - px, back[i].y - py) < CLEAR) continue;   // caught at point-blank: just eaten
            float a = aim_at(back[i].x, back[i].y, px, py);
            for (int k = -1; k <= 1; k += 2) {
                BulletSpawn b = mk(a + k * 0.12f, SPEED * 1.6f, 2.5f, 5.0f);
                b.from = true; b.ox = back[i].x; b.oy = back[i].y;
                b.flash_in = true;
                out[n++] = b;
            }
        }
        nback = 0;
        if (!aloft || !flying) return n;
        if (take_off) {
            take_off = false;
            float mx, my;
            at(art().mouth[0], art().mouth[1], &mx, &my);
            if (hypotf(mx - px, my - py) >= ROAR_CLEAR) n += roar(mx, my, out + n, max - n);
        }
        while (talons > 0 && talon_t >= TALON_EVERY && n + 3 <= max) {
            // The talons: a three-pronged fan straight down off its legs.
            talon_t -= TALON_EVERY; talons--;
            for (int k = -1; k <= 1; k++) {
                float lx, ly;
                at(art().feet[k + 1][0], art().feet[k + 1][1], &lx, &ly);
                if (hypotf(lx - px, ly - py) < CLEAR) continue;
                BulletSpawn b = mk(PI / 2 + (mirror_sprite() ? -k : k) * 0.4f, SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = lx; b.oy = ly;
                out[n++] = b;
            }
        }
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int max) override {
        draw_frame = frame;   // both sheets use the same clock as these attacks
        if (ENRAGED && !hanging()) { talons = 2; talon_t = TALON_EVERY; return 0; }   // flying: fire() drops its talons, two this pose
        int n = 0;
        if (frame == 0 || frame == 3) {                          // the downstrokes
            // The wingbeat: a gust off each wingtip, leaning out and down,
            // curling back in.
            for (int side = -1; side <= 1; side += 2) {
                float wx, wyy;
                const float* tip = art().wings[side < 0 ? 0 : 1];
                at(tip[0], tip[1], &wx, &wyy);
                if (hypotf(wx - px, wyy - py) < CLEAR) continue;      // hanging low over the player: not point-blank
                for (int k = 0; k < 7 && n < max; k++) {
                    int shown_side = mirror_sprite() ? -side : side;
                    float a = PI / 2 - shown_side * (0.5f + k * 0.12f);  // out its own side, and down
                    BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = wx; b.oy = wyy;
                    b.orbit_w = shown_side * 0.3f;                          // curling back in
                    out[n++] = b;
                }
            }
        }
        if ((frame == 0 || frame == 4) && !ENRAGED) {                // with the downstroke on 0
            // The stomp: a small ring off each of its three feet (on the ground).
            float turn = ernd() * TAU;
            for (int f = 0; f < 3; f++) {
                float fx, fy;
                at(art().feet[f][0], art().feet[f][1], &fx, &fy);
                for (int k = 0; k < STOMP_N && n < max; k++) {
                    BulletSpawn b = mk(turn + (k + f / 3.0f) * (TAU / STOMP_N), SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = fx; b.oy = fy;
                    out[n++] = b;
                }
            }
        } else if (frame == 2 && hypotf(x - px, y - py) >= ROAR_CLEAR) {
            float mx, my;
            at(art().mouth[0], art().mouth[1], &mx, &my);        // the edited mouth, on the frame shown
            n += roar(mx, my, out, max);
        }
        return n;
    }
};

// The kigutilik of the central Arctic's Inuit (A Book of Creatures): "the
// spirit with the giant's teeth", "as big as a bear, but taller, standing on
// long legs", with "massive teeth like the tusks of a walrus" and "two
// tails"; it rose from a hole in the ice and "roared - ah - ah - ah!". Here,
// from the user's drawing, a cup-shaped bowl on a stalk on its head pours a
// fountain. HARD tier, 900 HP, ice-violet bullets. Front only
// (art/enemies/anim/84_kigutilik), one loop of 5 poses on a clock of POSE_T
// (2026-12-14): rest, JAWS WIDE head up, JAWS WIDE head down, JAWS WIDE head
// up, jaws closing. Every shot leaves from the part of it that makes it (the
// user): its bowl, its tusks, its jaws, its tail. Every shot at one pace,
// SPEED.
// Phase 1:
//   Fountain -- its bowl brims over all the while: two streams each way
//               arcing up and out and curling over and down in great wide
//               arches across the arena (the user), a high pair and a low
//               pair, the spout swaying -- a gout of three a pose, a gap
//               after.
//   Tusks    -- off each tusk tip a stream stabbing down, swinging to and
//               fro across the middle below (the user: it was bare), the two
//               crossing: two dashes a pose.
//   Roar     -- "ah - ah": jaws wide on poses 1 and 3, a wide fan at the
//               player each time.
// Phase 2 (66% HP, the user) -- "ah - ah - ah": three roars, poses 1 2 3,
//   swept across the player -- one to a side, one on them, one to the
//   other side, the sweep turning back each loop -- while the fountain
//   overflows into a third pair and its tails lash (both from the one drawn
//   tail, the user 2026-12-14): wavering streams, a lash every other pose.
class Kigutilik : public Enemy {
    static constexpr float SPEED = 90.0f, SPOUT_SWAY = 0.45f, CURL = 0.45f,   // CURL: wide arches over the arena (was 1.0, tight curls)
                           TUSK_SWING = 0.4f, POSE_T = 0.26f, CLEAR = 60.0f, FAN_GAP = 0.15f, SWEEP = 0.55f;
    static constexpr int   TICKS = 4, ROAR_N = 13;              // TICKS: a pose cut in quarters for the streams
    float t = 0.0f, pose_t = 0.0f;
    int   pose = 0, tick = 0, loops = 0;
    bool  fresh = false;

    void at(float fx, float fy, float* ox, float* oy) const {   // its drawing's canvas px (build.py, 31x68 drawn 2x) -> screen
        *ox = x + (fx - 39.5f) * 2.0f; *oy = y + (fy - 40.0f) * 2.0f;
    }
    // Where its parts are drawn, pose by pose (canvas px).
    static constexpr float BOWL_Y[5] = { 13, 7, 8, 7, 10 }, TUSK[5][2][2] = {
        {{34, 54}, {44, 54}}, {{31, 50}, {47, 50}}, {{32, 51}, {46, 51}}, {{31, 50}, {47, 50}}, {{33, 53}, {45, 53}} };
public:
    Kigutilik() : Enemy(320, 140, 900, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "KIGUTILIK"; }
    int         move_facing()   const override { return FACE_DOWN; }
    float       phase2_at()     const override { return 0.66f; }   // the user
    float       fire_interval() const override { return 0.0f; }    // all on the pose clock
    int         anim_frame()    const override { return pose; }
    void update(float dt, float, float) override {
        t += dt;
        if ((pose_t += dt) >= POSE_T) { pose_t -= POSE_T; tick = 0; fresh = true; if (++pose == 5) { pose = 0; loops++; } }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (max < 64) return 0;
        while (tick < TICKS && pose_t >= tick * (POSE_T / TICKS)) {
            float tt = t - (pose_t - tick * (POSE_T / TICKS));     // when this quarter fell
            if (tick < 2) {
                // The tusks: a stream stabbing down off each, swinging
                // across the middle below, crossing -- in dashes.
                float w = TUSK_SWING * sinf(tt * 1.4f);
                for (int k = 0; k < 2; k++) {
                    float tx, ty;
                    at(TUSK[pose][k][0], TUSK[pose][k][1], &tx, &ty);
                    BulletSpawn b = mk(PI / 2 + (k ? w : -w), SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = tx; b.oy = ty;
                    out[n++] = b;
                }
            }
            if (tick < 3) {
                // The fountain: up and out each way, curling over and down.
                float cx, cy;
                at(39.5f, BOWL_Y[pose], &cx, &cy);
                float sway = SPOUT_SWAY * sinf(tt * 2.0f);
                for (int p = 0; p < (ENRAGED ? 3 : 2); p++) {
                    static const float LEAN[3] = { 0.45f, 1.05f, 0.75f };  // off straight up: high, low, then (phase 2) between
                    float lean = LEAN[p] + (p == 1 ? -sway : sway);     // the low pair sways against the high
                    for (int side = -1; side <= 1; side += 2) {
                        BulletSpawn b = mk(-PI / 2 + side * lean, SPEED, 2.5f, 5.0f);
                        b.from = true; b.ox = cx; b.oy = cy;
                        b.orbit_w = side * CURL;                          // over and down, its own side
                        out[n++] = b;
                    }
                }
            }
            if (ENRAGED && pose % 2 == 0 && tick < 3) {
                // The tails: lashing out of its one drawn tail, two wavering streams.
                float tx, ty;
                at(52.0f, 58.0f, &tx, &ty);
                for (int k = 0; k < 2; k++) {
                    BulletSpawn b = mk(PI * (k ? 0.25f : 0.6f) + 0.4f * sinf(tt * 1.3f + k * PI), SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = tx; b.oy = ty;
                    b.wave = 0.4f; b.wave_w = 4.0f;
                    out[n++] = b;
                }
            }
            tick++;
        }
        if (!fresh) return n;
        fresh = false;
        bool roar = ENRAGED ? (pose >= 1 && pose <= 3) : (pose == 1 || pose == 3);
        float mx, my;
        at(39.5f, pose == 2 ? 41.0f : 42.0f, &mx, &my);           // between its tusks, jaws wide
        if (!roar || hypotf(px - mx, py - my) < CLEAR) return n;
        // Ah! A wide fan from its jaws: at the player, or (phase 2) swept
        // across them, the sweep turning back each loop.
        float a = aim_at(mx, my, px, py);
        if (ENRAGED) a += (pose - 2) * SWEEP * (loops % 2 ? -1.0f : 1.0f);
        for (int k = 0; k < ROAR_N; k++) {
            BulletSpawn b = mk(a + (k - ROAR_N / 2) * FAN_GAP, SPEED, 2.5f, 5.0f);
            b.from = true; b.ox = mx; b.oy = my;
            out[n++] = b;
        }
        return n;
    }
};

// The nanabolele of the Sotho (A Book of Creatures,
// https://abookofcreatures.com/2021/04/16/nanabolele/): "horrid, reptilian
// creatures" from a village under the river that "glow in the darkness,
// giving off light like the moon and stars do"; "deadly predators". HARD
// tier, 920 HP, glow-green bullets: its scales. Front only
// (art/enemies/anim/85_nanabolele), on one clock of POSE_T a pose: two strides
// of its stomping walk (8 poses: left foot up, STOMP, right foot up, STOMP,
// twice), then it stops to BLAZE (the alt sheet: REARING, JAWS WIDE with its
// arms flung out) -- 10 poses, 2.6 s. The patterns and movement after Cirno,
// Touhou 6 stage 2, in its own green scales (the user, 2026-12-15). Every
// volley fires on the pose that shows it, from the part that makes it (the
// user, 2026-12-15: "have its spawning bullets match its animations"): the
// stomps shake scales off, rearing lifts its crown, jaws wide breathes.
// Phase 1 -- it walks after the player along the top:
//   Scalefall (Icicle Fall) -- each STOMP: the spike on that foot's flank
//            throws a spray of scales out sideways (left stomp, left spike);
//            they brake and HANG, then fall in at the player, a little to one
//            side, left and right sprays crossing in V's (hanging, then
//            launching: the orbiting mines). The side swaps each volley.
//   Shockwave (both phases) -- each STOMP: a fan of shots along the ground
//            and down from the foot that lands.
//   Crown ring (both phases) -- REARING: a ring of scales off its crown
//            (phase 2, a thinner one).
//   Jaw volley -- JAWS WIDE: five columns of shots from its jaws at the
//            player.
// Phase 2 (66% HP, the user) -- it walks to a new spot on the top each cycle:
//   Shed scales (Diamond Blizzard) -- each STOMP shakes a scale off its hide
//            at a random spot: it bursts into a small slow ring.
//   Bristle (Perfect Freeze) -- its forehead lights through the last stride
//            and the rearing (the tell, the user's glow); JAWS WIDE, arms
//            flung, every spike bursts scales every way at random paces and a
//            fan from its jaws comes at the player; the scales brake and HANG
//            round it, and its first STOMP shakes them loose -- each sets off
//            slowly its own random way.
// (Retired 2026-12-15 by the user's redo: ricochet glints, spike rings,
// moonbeams, the drag, the diamond orbits and their chase; tried and undone
// the same day: every scale a six-shot kite.)
class Nanabolele : public Enemy {
    static constexpr float SPEED = 90.0f, POSE_T = 0.26f, PROWL = 60.0f, CLEAR = 60.0f, KEEP_OFF = 90.0f, GLOW_R = 9.0f;
    static constexpr float FALL_V0 = 110.0f, FALL_V1 = 240.0f, FALL_BRAKE = -220.0f, FALL_HANG = 0.95f, FALL_V = 165.0f, FALL_OFF = 0.12f;   // Scalefall: thrown out, braked, hung, falling
    static constexpr float BRISTLE_V0 = 140.0f, BRISTLE_V1 = 280.0f, BRISTLE_BRAKE = -560.0f, BRISTLE_V = 100.0f, SHED_V = 70.0f, RING_V = 95.0f, WAVE_V = 105.0f;   // BRISTLE_BRAKE: stopped within 0.5 s, before the first stomp
    static constexpr int   LIGHTS = 6, WALK = 8, CYCLE = 10, REAR = 8, BLAZE = 9, GLOW_FROM = 6;
    static constexpr int   FALL_N = 13, COLS = 5, COL_N = 6, RING_N = 36, SHED_N = 12, BRISTLE_N = 14, FAN_N = 13, WAVE_N = 13, RING2_N = 24;
    static constexpr float LX[LIGHTS] = { 22, 28, 35, 45, 52, 58 }, LY[LIGHTS] = { 28, 30, 25, 25, 30, 28 }, BLAZE_DY = -5.0f;   // its glowing spikes, canvas px; rearing, its head 5 px higher
    static constexpr float FOOT_LX = 26.0f, FOOT_RX = 54.0f, FOOT_Y = 74.0f;   // where each foot lands (walk sheet, canvas px)
    static constexpr float JAW_X = 40.5f, JAW_Y = 36.0f, CROWN_X = 40.0f, CROWN_Y = 17.0f;   // jaws wide, and its crown rearing (blaze sheet, canvas px)
    float pose_t = 0.0f, tx = 320.0f;                            // tx: phase 2, this cycle's spot on the top
    int   pose = 0, volley = 0;
    bool  fresh = false;

    // Its drawing's canvas px (build.py, 65x71 drawn 2x) -> screen.
    void at(float fx, float fy, float* ox, float* oy) const {
        *ox = x + (fx - 40.5f) * 2.0f; *oy = y + (fy - 40.5f) * 2.0f;
    }
    // A scale that flies out at v along a, brakes to a stop and hangs, then
    // launches at the player (off by off) at lv, `hang` s from now.
    static BulletSpawn hung(float ox, float oy, float a, float v, float brake, float hang, float lv, float off) {
        BulletSpawn b = mk(a, v, 2.5f, 5.0f);
        b.from = true; b.ox = ox; b.oy = oy;
        b.orbit_w = 1e-4f; b.accel = brake; b.min_speed = 0.5f;   // out from where it starts, easing to a stop
        b.delay = hang; b.launch_speed = lv; b.launch_off = off;
        return b;
    }
    static void put(BulletSpawn& b, float ox, float oy) { b.from = true; b.ox = ox; b.oy = oy; }
    bool stomp() const { return pose < WALK && (pose & 1); }      // poses 1, 3, 5, 7: a foot comes down
    bool left_foot() const { return (pose & 3) == 1; }           // 1, 5: the left foot (pose 0 lifts it)
    // Shockwave: a fan along the ground and down from the foot that landed.
    int wave(float px, float py, BulletSpawn out[]) const {
        float fx, fy;
        at(left_foot() ? FOOT_LX : FOOT_RX, FOOT_Y, &fx, &fy);
        if (hypotf(px - fx, py - fy) < CLEAR) return 0;
        float turn = (ernd() - 0.5f) * 0.12f;
        for (int k = 0; k < WAVE_N; k++) {
            BulletSpawn b = mk(turn + k * (PI / (WAVE_N - 1)), WAVE_V, 2.5f, 5.0f);   // 0 (right, along the ground) round to pi (left)
            put(b, fx, fy); out[k] = b;
        }
        return WAVE_N;
    }
    // Crown ring: off its crown as it rears.
    int crown(int m, float px, float py, BulletSpawn out[]) const {
        float cx, cy, turn = ernd() * TAU;
        at(CROWN_X, CROWN_Y, &cx, &cy);
        if (hypotf(px - cx, py - cy) < CLEAR) return 0;
        for (int k = 0; k < m; k++) { BulletSpawn b = mk(turn + k * (TAU / m), RING_V, 2.5f, 5.0f); put(b, cx, cy); out[k] = b; }
        return m;
    }
public:
    Nanabolele() : Enemy(320, 130, 920, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "NANABOLELE"; }
    float       fire_interval() const override { return 0.0f; }    // all on the pose clock
    bool        alt_pose()      const override { return pose >= WALK; }
    int         anim_frame()    const override { return pose >= WALK ? pose - WALK : pose % 4; }
    float       phase2_at()     const override { return 0.66f; }   // the user
    int         move_facing()   const override { return FACE_DOWN; }
    void update(float dt, float px, float py) override {
        if ((pose_t += dt) >= POSE_T) {
            pose_t -= POSE_T; fresh = true;
            if (++pose == CYCLE) {
                pose = 0;
                if (ENRAGED) {                                   // a new spot on the top, well away from this one
                    float nx = 140.0f + ernd() * 360.0f;
                    if (fabsf(nx - x) < 120.0f) nx = x < 320.0f ? nx + 180.0f : nx - 180.0f;
                    tx = fminf(fmaxf(nx, 140.0f), 500.0f);
                }
            }
        }
        if (pose >= WALK) return;                                // stopped to blaze
        float goal = ENRAGED ? tx : fminf(fmaxf(px, 110.0f), 530.0f), dx = goal - x, st = PROWL * dt;
        if (fabsf(dx) > 6.0f && !(fabsf(px - x) < KEEP_OFF && fabsf(py - y) < KEEP_OFF)) x += dx > 0.0f ? fminf(st, dx) : fmaxf(-st, dx);   // never onto the player
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        if (!fresh || max < 200) return 0;
        fresh = false;
        int n = 0;
        float jx, jy;
        at(JAW_X, JAW_Y, &jx, &jy);
        bool jaws_clear = hypotf(px - jx, py - jy) >= CLEAR;
        if (!ENRAGED) {
            if (stomp()) {
                // Scalefall: the stomping side's flank spike throws its spray.
                n += wave(px, py, out);
                bool left = left_foot();
                float lx, ly, out_a = left ? PI : 0.0f, sd = left ? -1.0f : 1.0f;
                at(LX[left ? 0 : 5], LY[left ? 0 : 5], &lx, &ly);
                if (hypotf(px - lx, py - ly) < CLEAR) return n;
                float off = ((volley++ >> 1) & 1 ? 1.0f : -1.0f) * FALL_OFF;   // a left-right pair falls to one side, the next pair the other
                for (int k = 0; k < FALL_N; k++) {
                    float f = k / (float)(FALL_N - 1), a = out_a + sd * (-0.35f + 0.9f * f);   // up a little to well down, fanned
                    out[n++] = hung(lx, ly, a, FALL_V0 + (FALL_V1 - FALL_V0) * f, FALL_BRAKE, FALL_HANG + 0.04f * k, FALL_V, off);
                }
            } else if (pose == REAR) n += crown(RING_N, px, py, out); else if (pose == BLAZE && jaws_clear) {
                // Jaw volley: three columns at the player.
                float a = aim_at(jx, jy, px, py);
                for (int c = 0; c < COLS; c++)
                    for (int k = 0; k < COL_N; k++) { BulletSpawn b = mk(a + (c - COLS / 2) * 0.22f, SPEED + 22.0f * k, 2.5f, 5.0f); put(b, jx, jy); out[n++] = b; }
            }
            return n;
        }
        if (stomp()) {
            n += wave(px, py, out);
            // Shed scales: the stomp shakes one off its hide -- a small slow ring.
            float gx, gy, turn = ernd() * TAU;
            at(24.0f + ernd() * 33.0f, 30.0f + ernd() * 30.0f, &gx, &gy);
            if (hypotf(px - gx, py - gy) >= CLEAR)
                for (int k = 0; k < SHED_N; k++) { BulletSpawn b = mk(turn + k * (TAU / SHED_N), SHED_V, 2.5f, 5.0f); put(b, gx, gy); out[n++] = b; }
            return n;
        }
        if (pose == REAR) return crown(RING2_N, px, py, out);
        if (pose != BLAZE) return 0;
        // Bristle: every spike bursts scales every way; they brake and hang
        // till its first stomp (two poses on) shakes them loose.
        for (int s = 0; s < LIGHTS; s++) {
            float lx, ly;
            at(LX[s], LY[s] + BLAZE_DY, &lx, &ly);
            if (hypotf(px - lx, py - ly) < CLEAR) continue;
            for (int k = 0; k < BRISTLE_N; k++) {
                float a = ernd() * TAU, v = BRISTLE_V0 + ernd() * (BRISTLE_V1 - BRISTLE_V0);
                out[n++] = hung(lx, ly, a, v, BRISTLE_BRAKE, 2.0f * POSE_T, BRISTLE_V, (ernd() * 2.0f - 1.0f) * PI);
            }
        }
        // ...and a fan from its jaws at the player.
        if (jaws_clear) {
            float a = aim_at(jx, jy, px, py);
            for (int k = 0; k < FAN_N; k++) { BulletSpawn b = mk(a + (k - FAN_N / 2) * 0.13f, SPEED + 20.0f, 2.5f, 5.0f); put(b, jx, jy); out[n++] = b; }
        }
        return n;
    }
    int telegraphs(TeleLine out[], int max) const override {
        if (!ENRAGED || pose < GLOW_FROM || pose == BLAZE || max < 1) return 0;
        // The tell: a light swelling on its forehead, in its own glow green.
        float cx, cy;
        at(40.0f, pose >= WALK ? 25.0f + BLAZE_DY : 25.0f, &cx, &cy);
        float k = fminf(((pose - GLOW_FROM) * POSE_T + pose_t) / (3.0f * POSE_T), 1.0f);
        TeleLine glow{ cx, cy, cx, cy };
        glow.stage = 1; glow.orb = GLOW_R * k;
        out[0] = glow;
        return 1;
    }
};

// The leucrocotta of Pliny (A Book of Creatures,
// https://abookofcreatures.com/2021/02/26/leucrocotta/): "the cloven-hooved
// legs of stag, which enable it to run swiftly", "the neck, tail, and breast
// of a lion", "the head of a badger with a mouth slit all the way to the
// ears", "a single block of bone for teeth" -- "kept sharp by constantly
// rubbing against each other"; "it imitates the human voice"; "the swiftest
// of all beasts". HARD tier, 940 HP, bone-white bullets. Front sheet and a
// side gallop (the alt sheet, right and left each drawn). Every shot leaves from the part of it that makes it
// (the user): its mouth, its hooves. One clock, POSE_T a pose.
// Phase 1 -- the voice: one call a loop, as before (4 poses, 1.04 s: a step,
//   a step with its jaws parting, JAWS GAPING, jaws CLACK shut); on the two
//   steps it PACES along the top after the player (the user, 2026-12-17:
//   pacing, on top of the fight as it was; no pull, no ricochets, kept):
//   Voice -- jaws gaping: a SOUND WAVE out of its mouth, two rings braided
//            together, quavering opposite ways, each call turned a fixed step
//            on from the last (one way, then back).
//   Bone bars -- jaws clack shut: two spinning bars of bone at the player,
//            one either side (the user, 2026-12-17).
// Phase 2 (half HP) -- swift (the user): it GALLOPS across the arena, in
//   sight, at the height it stood, and off the far side (the user,
//   2026-12-17); every stride a HOOFPRINT -- a pair of mines, one per toe of
//   the cloven hoof -- that waits, then launches at the player (the user,
//   2026-12-17). Gone, a spray of its calls pours in from the wall it will
//   come back from -- the tell -- then it bursts back in from that side
//   (printing as it comes) and stands for a call and a half: voice, bars,
//   (two poses), voice, bars -- and is off again.
class Leucrocotta : public Enemy {
    static constexpr float SPEED = 90.0f, POSE_T = 0.26f, CALL_STEP = 0.13f, PACE = 60.0f, KEEP_OFF = 90.0f;
    static constexpr float DASH = 620.0f, GALLOP = 280.0f, GONE_T = 1.8f, SPRAY_EVERY = 0.14f, CLEAR = 110.0f, STRIDE_T = 0.52f, GALLOP_POSE_T = 0.13f;   // the gallop: 4 poses at 130 ms, a hoofprint a stride
    static constexpr float BAR_V = 125.0f, BAR_HALF = 13.0f, BAR_R = 3.0f, BAR_SPIN = 7.0f, BAR_SPREAD = 0.32f;
    static constexpr float PRINT_WAIT = 1.0f, PRINT_V = 120.0f, PRINT_TOE = 5.0f, MOUTH_Y = 15.0f, HOOF_DY = 57.0f;   // HOOF_DY: its hooves below its middle (the gallop's feet on the front's ground), screen px
    static constexpr int   CALL_N = 27, POSES = 4, GAPE = 2, CLACK = 3, STAND_POSES = 6;   // the loop: step, step (jaws parting), GAPE, CLACK
    enum State { STANDING, LEAVING, GONE, ENTERING };
    State state = STANDING;
    float pose_t = 0.0f, call_a = 0.0f, state_t = 0.0f, tx = 0.0f, ty = 0.0f, spray_t = 0.0f, stride_t = 0.0f;
    int   pose = 0, calls = 0, side = 1, stood = 0;              // side: the wall it comes back from (-1 left, 1 right); stood: poses standing, phase 2
    bool  fresh = false, struck = false;
    float back_y = 200.0f;                                       // the height it comes back at

    // Its mouth, gaping (front sheet, 53x61 drawn 2x about its middle).
    void mouth(float* ox, float* oy) const { *ox = x + 1.0f; *oy = y + (MOUTH_Y - 30.5f) * 2.0f; }
    bool run_to(float dt, float speed) {                         // running for (tx, ty); true on arrival
        float dx = tx - x, dy = ty - y, d = hypotf(dx, dy), st = speed * dt;
        if (d <= st) { x = tx; y = ty; return true; }
        x += dx / d * st; y += dy / d * st;
        return false;
    }
    bool galloping() const { return state == LEAVING || state == ENTERING; }
public:
    Leucrocotta() : Enemy(320, 140, 940, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "LEUCROCOTTA"; }
    float       fire_interval() const override { return 0.0f; }    // the pose clock and the spray's own
    bool        free_movement() const override { return galloping(); }   // its gallop goes at full pace (the user, 2026-12-17: across the arena)
    int         move_facing()   const override {
        if (galloping()) return facing_toward(tx - x, ty - y);
        return -1;
    }
    bool  alt_pose()   const override { return galloping(); }   // the gallop sheet
    int   anim_frame() const override { return galloping() ? (int)(state_t / GALLOP_POSE_T) % 4 : pose; }   // step, step, GAPE (2), CLACK (3); galloping, its 4 poses
    void update(float dt, float px, float py) override {
        state_t += dt;
        if (state == GONE) spray_t += dt;
        if (galloping() && (stride_t += dt) >= STRIDE_T) { stride_t -= STRIDE_T; struck = true; }   // a hoof comes down
        if ((pose_t += dt) >= POSE_T) {
            pose_t -= POSE_T; fresh = true;
            if (++pose == POSES) pose = 0;
            if (ENRAGED && state == STANDING) stood++;
        }
        if (!ENRAGED) {
            if (pose < GAPE) {                                   // pacing after the player along the top
                float dx = fminf(fmaxf(px, 110.0f), 530.0f) - x, st = PACE * dt;
                if (fabsf(dx) > 6.0f && !(fabsf(px - x) < KEEP_OFF && fabsf(py - y) < KEEP_OFF)) x +=   // never onto the player
                    dx > 0.0f ? fminf(st, dx) : fmaxf(-st, dx);
            }
            return;
        }
        if (state == STANDING && stood >= STAND_POSES) {
            // Off: across the arena and out the far wall, in sight.
            state = LEAVING; state_t = 0.0f; stride_t = 0.0f;
            bool go_right = fabsf(x - 320.0f) < 20.0f ? px < x : x < 320.0f;
            tx = go_right ? ARENA_W + 120.0f : -120.0f; ty = y;
        }
        if (state == LEAVING && run_to(dt, GALLOP)) {
            // Gone; it picks the side and height it comes back at.
            state = GONE; state_t = 0.0f; spray_t = 0.0f;
            side = ernd() < 0.5f ? -1 : 1;
            back_y = ARENA_TOP + 80.0f + ernd() * 240.0f;
            if (fabsf(back_y - py) < 90.0f) back_y = back_y < py ? fmaxf(ARENA_TOP + 60.0f, py - 120.0f) : fminf(ARENA_H - 80.0f, py + 120.0f);
            x = side < 0 ? -120.0f : ARENA_W + 120.0f; y = back_y;
        }
        if (state == GONE && state_t >= GONE_T) {
            state = ENTERING; state_t = 0.0f; stride_t = STRIDE_T * 0.5f;
            tx = side < 0 ? 130.0f : ARENA_W - 130.0f; ty = back_y;
        }
        if (state == ENTERING && run_to(dt, DASH)) {
            state = STANDING; state_t = 0.0f; stood = 0;
            pose = GAPE; pose_t = 0.0f; fresh = true;            // in, jaws already gaping: a call at once
        }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (max < 2 * CALL_N + 8) return 0;
        if (state == GONE) {
            // The tell: its calls pouring in from the wall it will come back
            // from -- a fan sweeping to and fro at its height.
            while (spray_t >= SPRAY_EVERY && n + 5 <= max) {
                spray_t -= SPRAY_EVERY;
                float wx = side < 0 ? 4.0f : ARENA_W - 4.0f, in = side < 0 ? 0.0f : PI;
                float sweep = 0.5f * sinf(state_t * 3.0f);
                if (hypotf(wx - px, back_y - py) < CLEAR) continue;
                for (int k = -2; k <= 2; k++) {
                    BulletSpawn b = mk(in + sweep + k * 0.18f, SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = wx; b.oy = back_y;
                    out[n++] = b;
                }
            }
            return n;
        }
        if (galloping()) {
            // A hoofprint: a pair of mines, one per toe, where the hoof came down.
            if (!struck) return 0;
            struck = false;
            float hx = x, hy = y + HOOF_DY;
            if (hx < 8.0f || hx > ARENA_W - 8.0f || hypotf(hx - px, hy - py) < CLEAR) return 0;
            for (int t = -1; t <= 1; t += 2) {
                BulletSpawn b = mk(0.0f, 0.0f, 2.5f, 5.0f);
                b.from = true; b.ox = hx + t * PRINT_TOE; b.oy = hy;
                b.delay = PRINT_WAIT; b.launch_speed = PRINT_V; b.launch_off = t * 0.05f;
                out[n++] = b;
            }
            return n;
        }
        if (state != STANDING || !fresh) return 0;
        fresh = false;
        float mx, my;
        mouth(&mx, &my);
        if (hypotf(mx - px, my - py) < CLEAR) return 0;           // the player right by it: it holds
        if (pose == GAPE) {
            // A call: two rings of sound out of its mouth, braided -- quavering
            // opposite ways -- turned a fixed step on from the last.
            call_a += ((calls++ / 4) & 1) ? -CALL_STEP : CALL_STEP;
            for (int r = 0; r < 2; r++)
                for (int k = 0; k < CALL_N; k++) {
                    BulletSpawn b = mk(call_a + (k + r * 0.5f) * (TAU / CALL_N), SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = mx; b.oy = my;
                    b.wave = r ? -0.35f : 0.35f; b.wave_w = 4.0f;
                    out[n++] = b;
                }
        } else if (pose == CLACK) {
            // Bone bars: its jaws clack shut and two bars of bone spin out at
            // the player, one either side.
            float a = aim_at(mx, my, px, py);
            for (int t = -1; t <= 1; t += 2) {
                float b_a = a + t * BAR_SPREAD;
                BulletSpawn b = mk(b_a, BAR_V, BAR_R, 5.0f);
                b.half_len = BAR_HALF; b.ang = b_a; b.spin = t * BAR_SPIN;
                b.from = true; b.ox = mx; b.oy = my;
                out[n++] = b;
            }
        }
        return n;
    }
};

// The corocotta of Pliny (A Book of Creatures): a cross of hyena and wolf
// out of Ethiopia that mimics human speech to call men out at night, with a
// single unbroken tooth in each jaw that never wears, and eyes that change
// colour. HARD tier, 960 HP, grey-steel bullets. BIG sheet (98x65, five idle
// frames, the mane bristling; frame 2 the jaws thrown wide on its two great
// teeth). It stands still the whole fight (the user). Every shot leaves from the
// part of it that makes it (the user): its mouth, its two teeth. Every shot
// at one pace, SPEED.
// Phase 1:
//   Speech -- every WORD_EVERY s it speaks a WORD: syllables, quick rings out
//             of its mouth one after another, each half a step round from the
//             last -- braided.
//   Chomp  -- jaws wide (idle frame 2): a pair of JAWS of shots (the user):
//             two rows of teeth -- zigzags, the points facing each other --
//             flying at the player either side of its line and closing as
//             they come, CHOMPING shut, the teeth meshing, just where the
//             player stood; then on past, parting.
// Phase 2 (half HP) -- all teeth, MIRRORED (the user: saws and streams in a
//   symmetrical pattern, every shot moving alike): everything flies straight
//   out of its mouth at SPEED, in pairs mirrored about straight down --
//   Saws    -- every SAW_EVERY s a pair of SAWS, wheels of SAW_TEETH teeth,
//              spinning as mirror images, the pair's spread swinging slowly
//              out and in.
//   Streams -- four pairs of streams of shots, in dashes, fanned STREAM_GAP
//              apart (the last pair up past its shoulders), swinging against the saws -- a lattice of lines that
//              opens and shuts.
//   Rings   -- and every RING_EVERY s a full ring of shots, turned a golden
//              step on each time, so no spot anywhere stays safe for long
//              (the user: standing still was safe in places).
//   No chomps, no words: the teeth say it. It draws BREATH s of breath first
//   (phase 1's shots clear: the two phases' loads met at the bullet cap).
// Made harder after the user's F4 run of 2026-10-31 (never hit, feel 2): every
// shot quicker (105), words more often, syllables of 18.
class Corocotta : public Enemy {
    static constexpr float SPEED = 105.0f, WORD_EVERY = 1.2f, SYLLABLE = 0.16f;
    static constexpr float SAW_EVERY = 1.0f, SAW_R = 26.0f, SAW_W = 2.0f, SAW_TOOTH = 16.0f;
    static constexpr float SWING_W = 0.9f, STREAM_EVERY = 0.07f, STREAM_GAP = 0.6f, BREATH = 1.2f, RING_EVERY = 0.8f;   // SWING_W: the pairs swing out and in at this, rad/s
    static constexpr int   SAW_TEETH = 8, SAW_N = SAW_TEETH * 4, RING_N = 44;
    static constexpr float JAW_LEN = 100.0f, JAW_OPEN = 70.0f, TOOTH = 14.0f;   // a row of teeth; the jaws start this far either side of the line; a tooth this long
    static constexpr int   SYLLABLE_N = 18, TEETH = 5, JAW_N = 11 + 3 * TEETH;   // a row: its gum line, and each tooth's tip and its two sides
    float t = 0.0f, word_t = 0.0f, syl_t = 0.0f, saw_t = 0.0f, stream_t = 0.0f, ring_t = 0.0f;
    int   syllables = 0, words = 0, stream_k = 0, rings = 0;
    bool  breathed = false;                                      // phase 2 begun (after its breath)

    void mouth(int f, float* ox, float* oy) const {
        static const float MX[8] = { 59.8f, 65.8f, 75.5f, 67.5f, 50.0f, 29.5f, 21.5f, 31.2f },
                           MY[8] = { 28.0f, 27.2f, 26.6f, 26.5f, 9.0f, 26.5f, 26.6f, 27.2f };
        part_at(x, y, MX, MY, f, ox, oy);
    }
public:
    Corocotta() : Enemy(320, 140, 960, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "COROCOTTA"; }
    float       fire_interval() const override { return 0.02f; }   // the words on their own clock
    void update(float dt, float, float) override {
        t += dt; word_t += dt; saw_t += dt; stream_t += dt; ring_t += dt;
        if (syllables > 0) syl_t += dt;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (ENRAGED) {
            // Everything in mirrored pairs about straight down from its mouth,
            // the pairs' spread swinging: the saws out as the streams come in.
            if (!breathed) { breathed = true; saw_t = SAW_EVERY - BREATH; stream_t = -BREATH; ring_t = RING_EVERY - BREATH; }
            float mx, my;
            mouth(facing_toward(px - x, py - y), &mx, &my);
            float swing = 0.5f + 0.5f * sinf(t * SWING_W);
            if (saw_t >= SAW_EVERY && n + 2 * SAW_N <= max) {
                // A pair of saws: wheels of teeth, spinning as mirror images.
                saw_t = 0.0f;
                static float sx[SAW_N], sy[SAW_N];
                static bool built = false;
                if (!built) {
                    built = true;
                    int m = 0;
                    float tooth = TAU / SAW_TEETH;
                    for (int k = 0; k < SAW_TEETH; k++) {
                        float a = k * tooth;
                        sx[m] = cosf(a) * (SAW_R + SAW_TOOTH); sy[m++] = sinf(a) * (SAW_R + SAW_TOOTH);   // the point
                        for (int e = -1; e <= 1; e += 2) { sx[m] = cosf(a + e * 0.17f) * SAW_R; sy[m++] = sinf(a + e * 0.17f) * SAW_R; }   // its base
                        sx[m] = cosf(a + tooth * 0.5f) * SAW_R; sy[m++] = sinf(a + tooth * 0.5f) * SAW_R;   // the gum between
                    }
                }
                float off = 0.2f + 1.0f * swing;
                for (int side = -1; side <= 1; side += 2)
                    n += shape_shots(mx, my, PI / 2 + side * off, SPEED, side * SAW_W, 0.35f, sx, sy, SAW_N, out + n);
            }
            while (stream_t >= STREAM_EVERY && n + 8 <= max) {
                // The streams: four mirrored pairs (the last reaching up past
                // its shoulders: no empty top corners), in dashes, swinging in
                // as the saws swing out.
                stream_t -= STREAM_EVERY;
                if (stream_k++ % 8 >= 3) continue;
                float off = 0.6f * (1.0f - swing);                // down to straight below: no lane there
                for (int k = 0; k < 4; k++)
                    for (int side = -1; side <= 1; side += 2) {
                        BulletSpawn b = mk(PI / 2 + side * (off + k * STREAM_GAP), SPEED, 2.5f, 5.0f);
                        b.from = true; b.ox = mx; b.oy = my;
                        out[n++] = b;
                    }
            }
            if (ring_t >= RING_EVERY && n + RING_N <= max) {
                // A ring, turned a golden step on from the last.
                ring_t = 0.0f;
                float turn = rings++ * 2.39996f;
                for (int k = 0; k < RING_N; k++) {
                    BulletSpawn b = mk(turn + k * (TAU / RING_N), SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = mx; b.oy = my;
                    out[n++] = b;
                }
            }
            return n;
        }
        if (word_t >= WORD_EVERY && syllables == 0) { word_t = 0.0f; syllables = 3; syl_t = SYLLABLE; words++; }
        if (syllables > 0 && syl_t >= SYLLABLE && n + SYLLABLE_N <= max) {
            // A syllable: a quick ring out of its mouth, half a step round
            // from the last.
            syl_t = 0.0f;
            int k = 3 - syllables--;
            float mx, my;
            mouth(facing_toward(px - x, py - y), &mx, &my);
            float turn = words * 0.37f + k * (PI / SYLLABLE_N);
            for (int i = 0; i < SYLLABLE_N; i++) {
                BulletSpawn b = mk(turn + i * (TAU / SYLLABLE_N), SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = mx; b.oy = my;
                out[n++] = b;
            }
        }
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int max) override {
        if (frame != 2 || ENRAGED) return 0;
        // The chomp: two rows of teeth, the points facing each other, flying
        // at the player either side of its line and closing to mesh just
        // where the player stood.
        float mx, my;
        mouth(facing_toward(px - x, py - y), &mx, &my);
        float a = aim_at(mx, my, px, py), d = fmaxf(hypotf(px - mx, py - my), 120.0f);
        int jaws = 1, n = 0;
        for (int j = 0; j < jaws; j++) {
            float aj = a + (j - (jaws - 1) * 0.5f) * 0.7f;
            for (int side = -1; side <= 1 && n + JAW_N <= max; side += 2) {
                // One jaw, in its flight's frame (x along it, y across): the
                // gum line at side * JAW_OPEN, teeth pointing in; the other
                // jaw's teeth half a tooth along, so they mesh.
                float rx[JAW_N], ry[JAW_N];
                int m = 0;
                float gum = side * JAW_OPEN, in = -side * TOOTH, step = JAW_LEN / (TEETH * 2), shift = side > 0 ? step : 0.0f;
                for (int k = 0; k <= 10; k++) { rx[m] = -JAW_LEN * 0.5f + k * (JAW_LEN / 10); ry[m++] = gum; }
                for (int t = 0; t < TEETH; t++) {
                    float cx = -JAW_LEN * 0.5f + step * (2 * t + 1) + shift - step * 0.5f;
                    rx[m] = cx;               ry[m++] = gum + in;           // the point
                    rx[m] = cx - step * 0.5f; ry[m++] = gum + in * 0.5f;    // its sides
                    rx[m] = cx + step * 0.5f; ry[m++] = gum + in * 0.5f;
                }
                // Flying in, closing: aimed in so the gum line crosses the
                // player's line where the player is, less a tooth -- shut.
                float close = atan2f(side * (JAW_OPEN - TOOTH * 0.5f), d);
                float fly = aj - close;
                for (int k = 0; k < m; k++) {                    // turn the jaw with its flight so it stays along the line
                    float r = close, qx = rx[k] * cosf(r) - ry[k] * sinf(r), qy = rx[k] * sinf(r) + ry[k] * cosf(r);
                    rx[k] = qx; ry[k] = qy;
                }
                n += shape_shots(mx, my, fly, SPEED, 1e-4f, 0.35f, rx, ry, m, out + n);
            }
        }
        return n;
    }

};

// GOING UNDER and coming up somewhere else -- the amixsak's dive, the
// hidebehind's stalk: it fades out over sink_t, glides UNSEEN at glide px/s to
// where it is heading (a harmless trail of orbs gives it away), a harmless
// swelling (heave_r over heave_t) marks where it will come up, and it fades
// back in over rise_t. Its owner keeps x, y and decides when to dive().
struct Lurk {
    enum State { UP, SINKING, UNDER, HEAVING, RISING };
    static constexpr int TRAIL = 12;
    float sink_t, glide, heave_t, heave_r, rise_t;
    bool  pale = false;                                          // trail and swelling tinted toward white (TeleLine::pale)
    State state = UP;
    float state_t = 0.0f, trail_t = 0.0f;
    float tx[TRAIL], ty[TRAIL];                                  // the trail: where it has been, unseen
    int   nt = 0, head = 0;
    Lurk(float sink, float gl, float heave, float hr, float rise) : sink_t(sink), glide(gl), heave_t(heave), heave_r(hr), rise_t(rise) {}
    void  dive() { state = SINKING; state_t = 0.0f; }
    bool  hidden() const { return state == UNDER || state == HEAVING; }
    float opacity() const {
        return state == UP ? 1.0f : state == SINKING ? 1.0f - state_t / sink_t : state == RISING ? state_t / rise_t : 0.0f;
    }
    // A step: gliding toward (gx, gy) while under (t: its owner's clock, for
    // the trail's wobble). True the moment it is fully up again.
    bool update(float dt, float t, float* x, float* y, float gx, float gy) {
        state_t += dt;
        switch (state) {
        case UP: break;
        case SINKING:
            if (state_t >= sink_t) { state = UNDER; state_t = 0.0f; nt = 0; trail_t = 0.0f; }
            break;
        case UNDER: {
            float dx = gx - *x, dy = gy - *y, d = hypotf(dx, dy), st = glide * dt;
            if (d > st) { *x += dx / d * st; *y += dy / d * st; } else { *x = gx; *y = gy; }
            if ((trail_t += dt) >= 0.12f) { trail_t = 0.0f; tx[head] = *x + 10.0f * sinf(t * 7.0f); ty[head] = *y; head = (head + 1) % TRAIL; if (nt < TRAIL) nt++; }
            if (d <= st) { state = HEAVING; state_t = 0.0f; }
            break;
        }
        case HEAVING:
            if (state_t >= heave_t) { state = RISING; state_t = 0.0f; }
            break;
        case RISING:
            if (state_t >= rise_t) { state = UP; state_t = 0.0f; return true; }
            break;
        }
        return false;
    }
    // The trail, the newest biggest; the swelling where it will come up.
    int telegraphs(float x, float y, Enemy::TeleLine out[], int max) const {
        int n = 0;
        if (hidden())
            for (int k = 0; k < nt && n < max; k++) {
                int i = (head - 1 - k + TRAIL) % TRAIL;
                Enemy::TeleLine b{ tx[i], ty[i], tx[i], ty[i] };
                b.stage = 0; b.orb = 5.0f - 3.0f * k / (float)TRAIL; b.pale = pale;
                out[n++] = b;
            }
        if (state == HEAVING && n < max) {
            Enemy::TeleLine h{ x, y, x, y };
            h.stage = 0; h.orb = heave_r * fminf(state_t / heave_t, 1.0f); h.pale = pale;
            out[n++] = h;
        }
        return n;
    }
};

// The amixsak of the Yupik of the Bering Sea (A Book of Creatures): a walrus
// skin left behind on the ice sinks and becomes a vengeful monster that rises
// under a skin boat, reaches its flippers over the gunwales and pulls it
// down. HARD tier, 980 HP, seawater-green bullets. BIG sheet (98x65, five
// idle frames, bobbing, the flippers groping; frame 2 both flippers flung
// high to seize, the empty mouth gaping). Every shot leaves from the part of
// it that makes it (the user): its flippers, its rising bulk. Every shot at
// one pace, SPEED.
// Phase 1 -- risen, floating at the top, facing the player: a CLUSTER of
//   SEIZES (the user), nothing else -- every SEIZE_EVERY s a new seize
//   begins while the last are still sweeping (up to ARMS at once):
//   Seize -- two ARMS of shots sweep out of the flipper tips, each three
//            streams side by side whose aim swings from flung HIGH (up and
//            out: the top of the arena is swept too, the user) down and
//            across -- the arms closing over the gunwales -- crossing below
//            it; in dashes. Several at once, staggered: a fan of arms
//            closing one after another.
// Phase 2 (half HP) -- it goes UNDER: it sinks out of sight, glides unseen
//   beneath the arena to where the player is (a trail of bubbles -- harmless
//   -- gives it away), the water HEAVES there for HEAVE_T s (a swelling,
//   harmless), and it RISES under them -- crushing on touch,
//   and once it's up an EXPLOSION of bubbles (the user): rings close behind
//   one another bursting out all round it -- and PULLING the player in --
//   then stays risen RISEN_T s and (ARM_DELAY s on, the player having had
//   time to get clear) makes one seize -- the only time it can be hurt -- and
//   sinks again. It never comes up in a corner (the player boxed in there
//   with it had nowhere to go). The dive is Lurk's.
class Amixsak : public Enemy {
    static constexpr float SPEED = 90.0f, ARM_T = 3.4f, ARM_EVERY = 0.06f, SEIZE_EVERY = 1.0f, CLEAR = 50.0f;   // ARM_T: 2.5 rad at ~0.7 rad/s, slow enough to walk ahead of; CLEAR: nothing put down this near the player
    static constexpr int   ARM_W = 3, ARMS = 4;                  // streams to an arm; seizes sweeping at once
    static constexpr float SINK_T = 0.6f, GLIDE = 220.0f, HEAVE_T = 0.8f, HEAVE_R = 48.0f, RISE_T = 0.4f, RISEN_T = 3.0f, DRAG = 45.0f, DRAG_T = 0.8f, ARM_DELAY = 0.9f;
    static constexpr int   BURST_N = 30, BURST_RINGS = 3;   // the burst: rings close behind one another, each half a step round
    Lurk  lurk{ SINK_T, GLIDE, HEAVE_T, HEAVE_R, RISE_T };      // its dive (phase 2)
    float t = 0.0f, seize_t = 0.0f, bob0 = 140.0f;
    float arm_t[ARMS] = { -1.0f, -1.0f, -1.0f, -1.0f };          // each seize's clock (-1: free)
    int   arm_k[ARMS] = { 0, 0, 0, 0 };
    bool  burst_due = false, seize_due = false;

    // Art px (98x65, drawn 2x about its middle) -> screen.
    void at(float fx, float fy, float* ox, float* oy) const { *ox = x + (fx - 49.0f) * 2.0f; *oy = y + (fy - 32.5f) * 2.0f; }
    // Its flipper tips, flung high, by facing.
    void flipper(int side, int f, float* ox, float* oy) const {
        static const float LX[8] = { 37, 39, 58, 40, 37, 24, 30, 22 }, LY[8] = { 17, 22, 15, 20, 15, 18, 15, 15 };
        static const float RX[8] = { 72, 73, 66, 62, 72, 58, 40, 58 }, RY[8] = { 16, 15, 20, 18, 18, 22, 22, 22 };
        part_at(x, y, side < 0 ? LX : RX, side < 0 ? LY : RY, f, ox, oy);
    }
    void  seize() { for (int i = 0; i < ARMS; i++) if (arm_t[i] < 0.0f) { arm_t[i] = 0.0f; arm_k[i] = 0; return; } }
    void  drop_arms() { for (int i = 0; i < ARMS; i++) arm_t[i] = -1.0f; }
public:
    Amixsak() : Enemy(320, 140, 980, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()           const override { return "AMIXSAK"; }
    float       fire_interval()  const override { return 0.02f; }   // the arms on their own clocks
    float       opacity(float, float) const override { return lurk.opacity(); }
    float       armor()          const override { return lurk.state == Lurk::UP ? 1.0f : 0.0f; }   // only hurt risen
    float       contact_damage() const override { return lurk.hidden() ? 0.0f : 5.0f; }  // sunk out of sight there is nothing to touch
    float       pull()           const override { return lurk.state == Lurk::RISING || (lurk.state == Lurk::UP && ENRAGED && lurk.state_t < DRAG_T) ? DRAG : 0.0f; }
    int telegraphs(TeleLine out[], int max) const override { return lurk.telegraphs(x, y, out, max); }   // the bubble trail; the water heaving where it will rise
    void update(float dt, float px, float py) override {
        t += dt;
        if (lurk.state == Lurk::UP && !ENRAGED) seize_t += dt;
        for (int i = 0; i < ARMS; i++) if (arm_t[i] >= 0.0f) arm_t[i] += dt;
        if (lurk.state == Lurk::SINKING) y += 25.0f * dt;        // going down
        // Gliding beneath the water to the player -- or as near as its bulk
        // can get to one against a wall (it heaves there: a player hugging a
        // wall used to leave it circling under for ever). Never in a corner.
        float gx = fminf(fmaxf(px, 130.0f), ARENA_W - 130.0f), gy = fminf(fmaxf(py, ARENA_TOP + 80.0f), ARENA_H - 110.0f);
        if (lurk.update(dt, t, &x, &y, gx, gy)) { bob0 = y; seize_due = burst_due = true; return; }   // risen under them
        if (lurk.state != Lurk::UP) return;
        if (ENRAGED && lurk.state_t >= RISEN_T) { lurk.dive(); drop_arms(); return; }   // (an arm half swept is dropped, not banked)
        y = bob0 + 4.0f * sinf(t * 1.6f);                        // bobbing on the water
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (burst_due && n + BURST_N * BURST_RINGS <= max) {
            // Risen: a ring of bubbles bursting out round it (from 30 px out,
            // so one standing right on it isn't shot point-blank: the hide
            // itself is what hits them there).
            burst_due = false;
            float turn = ernd() * TAU;
            for (int r = 0; r < BURST_RINGS; r++)
                for (int k = 0; k < BURST_N; k++) {
                    float a = turn + (k + r * 0.5f) * (TAU / BURST_N), rad = 30.0f + r * 16.0f;
                    float ox = x + cosf(a) * rad, oy = y + sinf(a) * rad;
                    if (hypotf(ox - px, oy - py) < CLEAR) continue;
                    BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f);
                    b.from = true; b.ox = ox; b.oy = oy;
                    out[n++] = b;
                }
        }
        if (lurk.state != Lurk::UP) return n;
        if (seize_due && lurk.state_t >= ARM_DELAY) { seize_due = false; seize(); }   // phase 2, risen a moment: one seize
        while (!ENRAGED && seize_t >= SEIZE_EVERY) { seize_t -= SEIZE_EVERY; seize(); }   // phase 1: seize on seize
        int f = facing_toward(px - x, py - y);
        for (int i = 0; i < ARMS; i++) {
            if (arm_t[i] < 0.0f) continue;
            // An arm pair: from each flipper tip three streams side by side
            // whose aim swings from straight out to down and across --
            // closing -- in dashes.
            while (arm_t[i] >= ARM_EVERY && n + 2 * ARM_W <= max) {
                arm_t[i] -= ARM_EVERY; arm_k[i]++;
                if (arm_k[i] % 8 >= 3) continue;                  // dashes 3 on, 5 off: ~32 px holes through the arm
                float k = fminf((float)arm_k[i] * ARM_EVERY / ARM_T, 1.0f);
                for (int side = -1; side <= 1; side += 2) {
                    float fx, fy;
                    flipper(side, f, &fx, &fy);
                    float a = PI / 2 + side * (2.2f - 2.5f * k), ux = -sinf(a), uy = cosf(a);   // from flung high, down and across; (ux, uy): across the stream
                    for (int w = 0; w < ARM_W; w++) {
                        float off = (w - (ARM_W - 1) * 0.5f) * 9.0f, ox = fx + ux * off, oy = fy + uy * off;
                        if (hypotf(ox - px, oy - py) < CLEAR) continue;
                        BulletSpawn b = mk(a, SPEED, 2.5f, 5.0f);
                        b.from = true; b.ox = ox; b.oy = oy;
                        out[n++] = b;
                    }
                }
            }
            if ((float)arm_k[i] * ARM_EVERY >= ARM_T) arm_t[i] = -1.0f;
        }
        return n;
    }
};

// El Cuero of the Chilean and Argentine lakes (A Book of Creatures, the user's
// star-shaped design): a living outstretched cowhide, its rim set with claws,
// that wraps its prey and drags it under. HARD tier, 780 HP, hide-cream
// bullets. BIG sheet (98x65, one view, five 250 ms frames: frame 2 the heave,
// the face rearing up). It creeps along the top of the arena as a flat hide
// must, reaching on frames 1-2 and gathering on the rest. Every shot leaves a
// claw or its mouth, from the frame on screen.
// Pattern A -- Fringe, all fight: from each of the 8 rim claws a dashed stream
//              rolling like water, neighbours mirrored so they braid, the whole
//              rosette swaying so the lanes between them move.
// Pattern B -- Cast Hide, on the heave: a hollow 8-point star out of its mouth,
//              opening, turning and flying at the player. Slip through its
//              outline, or through one of its two doorways, ride inside, get out.
//              Crowding it stops the cast: every heave then SNAPS, a fan out of
//              its mouth at the player, so right under the hide is no refuge.
// Phase 2 (50% HP) -- every claw braids with itself (chain links), and the
// heaves chain three set pieces in turn:
//   B again, turning the other way each time;
//   Pattern C -- Clasp: two rings thrown to stop round where the player stood,
//              then shutting: the first in a swirl with an eye in the middle,
//              the second straight in, the moment after. It drags at the player
//              while the rings are coming.
//   Pattern D -- Sinews: the hide pegged out to dry, two beams off its lower
//              claws mirrored in a V, bouncing twice off the walls; every
//              segment marked before it hurts.
class Cuero : public Enemy {
    static constexpr float SPEED = 90.0f, CX = 49.0f, CY = 32.5f, CLEAR = 50.0f;
    static constexpr int   CLAWS = 8, FRAMES = 5;
    // Fringe.
    static constexpr float FRINGE_EVERY = 0.085f, WAVE = 0.4f, WAVE_W = 2.6f, SWAY = 0.22f, SWAY_W = 0.7f, STEP_T = 0.25f;
    static constexpr int   DASH = 10, DASH_ON1 = 6, DASH_ON2 = 4;
    // Cast Hide: a star of 8 tips; one edge and its opposite left out, the doorways.
    static constexpr float STAR_OUT = 135.0f, STAR_IN = 55.0f, CAST_FORM = 0.8f, CAST_SPEED = 65.0f, CAST_SPIN = 0.45f, CAST_CLEAR = 170.0f;
    static constexpr int   EDGE_N = 4, CAST_EVERY = 2, STEP_EVERY = 2;
    // The snap, at one too close to cast at.
    static constexpr float SNAP_SPEED = 115.0f, SNAP_STEP = 0.2f;
    static constexpr int   SNAP_N = 7;
    // Clasp.
    static constexpr float CLASP_FORM = 1.6f, CLASP_T = 2.0f, CLASP_GAP = 0.45f, CLASP_SPIN = 0.5f, CLASP_R1 = 120.0f, CLASP_R2 = 85.0f;
    static constexpr float CLASP_V1 = 110.0f, CLASP_V2 = 95.0f, CLASP_OFF = 0.28f, CLASP_PULL = 30.0f, CLASP_CLEAR = 170.0f, CLASP_EDGE = 70.0f, CLASP_FLY = 105.0f;   // CLASP_FLY: its pace at most, so it can be read as it passes over
    static constexpr int   CLASP_N1 = 32, CLASP_N2 = 22;
    // Sinews.
    static constexpr int   BEAM_SEGMENTS = 3, SPLAYS = 3;
    static constexpr float BEAM_MARK = 0.9f, BEAM_WARN = 1.2f, BEAM_HOT = 1.0f, BEAM_FADE = 0.3f, BEAM_WIDTH = 4.0f, SPLAY0 = 0.45f, SPLAY_STEP = 0.4f;   // none of them runs into a corner and back along itself
    // Creeping.
    static constexpr float CREEP = 40.0f, CREEP_MIN = 230.0f, CREEP_MAX = 410.0f;

    // Rim claw tips by frame, art px, clockwise from upper right.
    static constexpr float CLAW[FRAMES][CLAWS][2] = {
        {{77,23},{87,42},{80,55},{56,63},{35,63},{18,57},{ 9,43},{13,29}},
        {{79,26},{87,41},{80,54},{57,63},{34,62},{17,56},{10,44},{ 9,34}},
        {{81,32},{84,45},{77,55},{57,63},{35,62},{18,55},{11,48},{ 9,39}},
        {{80,38},{83,50},{76,56},{57,63},{35,63},{18,56},{13,52},{12,42}},
        {{79,27},{87,42},{81,52},{57,63},{34,63},{16,56},{10,44},{ 9,34}},
    };
    static constexpr float MOUTH[FRAMES][2] = { {50,43}, {50,41}, {50,37}, {50,33}, {50,32} };
    // Each claw's stream, heading out of the rim (radians, y down).
    static constexpr float HEAD[CLAWS] = { -0.44f, 0.26f, 0.70f, 1.31f, 1.83f, 2.44f, 2.88f, 3.58f };

    TeleLine beam[2 * BEAM_SEGMENTS] = {};
    float clock = 0.0f, fringe_t = 0.0f, beam_t = -1.0f, clasp_left = 0.0f, frame_t = 0.0f;
    int   idle_f = 0, heaves = 0, steps = 0, dash_k = 0, splay_k = 0, cast_sign = 1;
    bool  cast_due = false, clasp_due = false;

    bool beam_active() const { return beam_t >= 0.0f; }
    int  shown() const { return beam_active() ? 2 : idle_f; }
    void at(float ax, float ay, float* ox, float* oy) const { *ox = x + (ax - CX) * 2.0f; *oy = y + (ay - CY) * 2.0f; }
    // A claw's tip, gliding from this frame's to the next's so its stream runs clean.
    void claw(int k, float* ox, float* oy) const {
        int f = shown(), g = beam_active() ? f : (f + 1) % FRAMES;
        float u = beam_active() ? 0.0f : fminf(frame_t / STEP_T, 1.0f);
        at(CLAW[f][k][0] + (CLAW[g][k][0] - CLAW[f][k][0]) * u, CLAW[f][k][1] + (CLAW[g][k][1] - CLAW[f][k][1]) * u, ox, oy);
    }
    void mouth(float* ox, float* oy) const { at(MOUTH[shown()][0], MOUTH[shown()][1], ox, oy); }

    int cast(float px, float py, BulletSpawn out[]) {
        static const int SPOTS = 2 * 8 * EDGE_N;
        float sx[SPOTS], sy[SPOTS];
        int m = 0, door = (int)(ernd() * 8.0f);
        for (int e = 0; e < 2 * 8; e++) {
            if (e % 8 == door) continue;                         // the doorways: one edge left out, and its opposite
            float a0 = e * (PI / 8.0f), r0 = e % 2 ? STAR_IN : STAR_OUT;
            float a1 = (e + 1) * (PI / 8.0f), r1 = e % 2 ? STAR_OUT : STAR_IN;
            for (int k = 0; k < EDGE_N; k++) {
                float f = (float)k / EDGE_N;
                sx[m] = cosf(a0) * r0 * (1.0f - f) + cosf(a1) * r1 * f;
                sy[m] = sinf(a0) * r0 * (1.0f - f) + sinf(a1) * r1 * f;
                m++;
            }
        }
        float mx, my;
        mouth(&mx, &my);
        float a = aim_at(mx, my, px, py);
        return shape_shots(mx, my, a, CAST_SPEED, cast_sign * CAST_SPIN, CAST_FORM, sx, sy, m, out);
    }
    int clasp(float px, float py, BulletSpawn out[]) {
        float mx, my;
        mouth(&mx, &my);
        float tx = fminf(fmaxf(px, CLASP_EDGE), ARENA_W - CLASP_EDGE), ty = fminf(fmaxf(py, ARENA_TOP + CLASP_EDGE), ARENA_H - CLASP_EDGE);
        float fly = fmaxf(CLASP_T, hypotf(tx - mx, ty - my) / CLASP_FLY);
        int n = 0;
        for (int ring = 0; ring < 2; ring++) {
            int   count = ring ? CLASP_N2 : CLASP_N1;
            float rad = ring ? CLASP_R2 : CLASP_R1, wait = fly + ring * CLASP_GAP, v0 = 2.0f * rad / CLASP_FORM;
            for (int k = 0; k < count; k++) {
                BulletSpawn b = mk(k * (TAU / count), v0, 2.5f, 5.0f);
                b.from = true; b.ox = mx; b.oy = my;
                b.accel = -v0 / CLASP_FORM; b.min_speed = 0.5f;
                b.orbit_w = ring ? -CLASP_SPIN : CLASP_SPIN;
                b.orbit_vx = (tx - mx) / wait; b.orbit_vy = (ty - my) / wait;   // arrives as it shuts
                b.delay = wait;
                b.launch_speed = ring ? CLASP_V2 : CLASP_V1;
                b.launch_off = ring ? 0.0f : CLASP_OFF;
                out[n++] = b;
            }
        }
        clasp_left = fly;
        return n;
    }
    void sinews() {
        float lx, ly, rx, ry;
        beam_t = 0.0f;                                           // holds the heave: shown() is frame 2 from here
        claw(2, &rx, &ry); claw(5, &lx, &ly);
        float splay = SPLAY0 + SPLAY_STEP * (splay_k++ % SPLAYS);
        reflect_beam(rx, ry, PI / 2 - splay, BEAM_SEGMENTS, beam);
        reflect_beam(lx, ly, PI / 2 + splay, BEAM_SEGMENTS, beam + BEAM_SEGMENTS);
    }
public:
    Cuero() : Enemy(320, 140, 780, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "CUERO"; }
    int         move_facing()   const override { return FACE_DOWN; }   // one drawn view
    float       fire_interval() const override { return 1.0f / 60.0f; }
    int         anim_frame()    const override { return beam_active() ? 2 : -1; }
    float       pull()          const override { return clasp_left > 0.0f ? CLASP_PULL : 0.0f; }
    int telegraphs(TeleLine out[], int max) const override {
        if (!beam_active()) return 0;
        bool warn = beam_t < BEAM_WARN, hot = !warn && beam_t < BEAM_WARN + BEAM_HOT;
        int n = 0;
        for (; n < 2 * BEAM_SEGMENTS && n < max; ++n) {
            out[n] = beam[n];
            out[n].stage = warn ? (beam_t < BEAM_MARK ? 3 : 0) : hot ? 1 : 2;
            out[n].hurt_w = hot ? BEAM_WIDTH : 0.0f;
            out[n].fade = warn || hot ? 0.0f : (beam_t - BEAM_WARN - BEAM_HOT) / BEAM_FADE;
        }
        return n;
    }
    void update(float dt, float px, float) override {
        clock += dt; fringe_t += dt; frame_t += dt;
        if (clasp_left > 0.0f) clasp_left -= dt;
        if (beam_active() && (beam_t += dt) >= BEAM_WARN + BEAM_HOT + BEAM_FADE) beam_t = -1.0f;
        if (!beam_active() && (idle_f == 1 || idle_f == 2)) {    // reaching: creeps toward the player's side
            float tx = fminf(fmaxf(px, CREEP_MIN), CREEP_MAX), st = CREEP * dt;
            x = fabsf(tx - x) <= st ? tx : x + (tx > x ? st : -st);
        }
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int max) override {
        idle_f = frame; frame_t = 0.0f;
        if (frame != 2) return 0;
        heaves++;
        if (!ENRAGED) { if (heaves % CAST_EVERY == 0) cast_due = true; }
        else if (heaves % STEP_EVERY == 0) {
            switch (steps++ % 3) {
                case 0:  cast_due = true; cast_sign = -cast_sign; break;
                case 1:  clasp_due = true; break;
                default: sinews(); break;
            }
        }
        float mx, my;
        mouth(&mx, &my);
        float d = hypotf(mx - px, my - py);
        if (d >= CAST_CLEAR || d < CLEAR) return 0;
        int n = 0;
        float a = aim_at(mx, my, px, py);
        for (int k = 0; k < SNAP_N && n < max; k++) {
            BulletSpawn b = mk(a + (k - (SNAP_N - 1) * 0.5f) * SNAP_STEP, SNAP_SPEED, 2.5f, 5.0f);
            b.from = true; b.ox = mx; b.oy = my;
            out[n++] = b;
        }
        return n;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        float mx, my;
        mouth(&mx, &my);
        bool far = hypotf(mx - px, my - py) >= CAST_CLEAR;
        if (cast_due && n + 2 * 8 * EDGE_N <= max) { cast_due = false; if (far) n += cast(px, py, out + n); }
        if (clasp_due && n + CLASP_N1 + CLASP_N2 <= max) { clasp_due = false; if (hypotf(mx - px, my - py) >= CLASP_CLEAR) n += clasp(px, py, out + n); }
        float sway = SWAY * sinf(clock * SWAY_W);
        while (fringe_t >= FRINGE_EVERY && n + 2 * CLAWS <= max) {
            fringe_t -= FRINGE_EVERY;
            bool on = dash_k++ % DASH < (ENRAGED ? DASH_ON2 : DASH_ON1);
            if (!on) continue;
            for (int c = 0; c < CLAWS; c++) {
                float ox, oy;
                claw(c, &ox, &oy);
                if (hypotf(ox - px, oy - py) < CLEAR) continue;
                for (int sign = -1; sign <= 1; sign += 2) {
                    if (!ENRAGED && sign != (c % 2 ? 1 : -1)) continue;   // phase 1: one stream, mirrored to its neighbours
                    BulletSpawn b = mk(HEAD[c] + (c < CLAWS / 2 ? sway : -sway), SPEED, 2.5f, 5.0f);   // mirrored: the rosette opens and shuts
                    b.from = true; b.ox = ox; b.oy = oy;
                    b.wave = sign * WAVE; b.wave_w = WAVE_W;
                    out[n++] = b;
                }
            }
        }
        return n;
    }
};

// A cryptid on the roster before its pattern round: its name, tier-sized HP,
// and a plain aimed volley that widens with the tier (LOW 2, MEDIUM 3, UPPER
// 5 shots), so it can be fought and spawned now. Each gets its own class --
// its real patterns -- in its round.
class Unfinished : public Enemy {
    const char* nm;
    int         shots;
public:
    Unfinished(const char* name, float hp, EnemyTier tier)
        : Enemy(320, 160, hp, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}), nm(name),
          shots(tier == T_LOW ? 2 : tier == T_MEDIUM ? 3 : 5) {}
    const char* name()          const override { return nm; }
    float       fire_interval() const override { return 0.9f; }
    // Where its shots leave: its middle, until its sprite gives it a mouth.
    virtual void muzzle(float* ox, float* oy) const { *ox = x; *oy = y; }
    int fire(float px, float py, BulletSpawn out[], int) override {
        float mx, my;
        muzzle(&mx, &my);
        float a = aim_at(mx,my,px,py);
        for (int i = 0; i < shots; i++) {
            out[i] = mk(a + (i - (shots - 1) * 0.5f) * 0.25f, 150.0f, 2.5f, 5.0f);
            if (mx != x || my != y) { out[i].from = true; out[i].ox = mx; out[i].oy = my; }
        }
        return shots;
    }
};

// The mice that eat iron (A Book of Creatures): three mice sharing an iron
// beam, gnawing it out of step (the user's sheet: rest, then the left, middle
// and right mouse each dip in to bite, 260 ms a step). LOW tier, 300 HP,
// steel-grey bullets -- filings of the beam.
// Every bite spits a FAST steel shot from that mouse's mouth at the player
// (the user), so the shots come in threes from three mouths a step apart.
// Phase 1 -- two dodges:
//   Bites -- two cycles of plain aimed shots: a quick stream to keep moving
//            across.
//   Banks -- every third cycle the bites are RICOCHETS, each banked off a
//            wall to come back at the player: the left mouse off the left
//            wall, the middle off the top, the right off the right wall --
//            three shots arriving from three sides instead of from the beam.
// Phase 2 (half HP): plain and banked bites alternate bite by bite, so the
//   two dodges mix on screen, and every FRENZY_EVERY s comes the FRENZY (the
//   user): it stops dead for FRENZY_T, chews really fast (the gnaw at double
//   speed, 130 ms a pose -- the user's one exception to the 260 ms rule) and
//   every bite sprays 3 shots off the beam in a loose cone down at the
//   player; then it drifts on.
// Movement (the user: "moves very slowly left or right while chewing, not in
// a straight line"; then "the same speed for this entire fight ... never
// slows down"): the beam crawls at ONE pace, DRIFT px/s along its path, the
// whole fight in both phases. Its heading wanders up and down on two slow
// waves (pulled back toward HOME_Y), and it turns back off the side walls and
// now and then at random -- so the path meanders but the speed never changes.
// The only stop is the phase-2 frenzy. The gnaw keeps playing, front view
// only, its feet walking whenever it moves (the walk sheet, alt_pose).
class MiceThatEatIron : public Unfinished {
    static constexpr float BITE_SPEED = 240.0f, BANK_SPEED = 215.0f;
    static constexpr float FRENZY_EVERY = 5.0f, FRENZY_T = 1.0f, SPRAY_CONE = 1.2f;   // s, s, rad wide
    static constexpr float MOUTH[3][2] = { { 5, 14 }, { 14, 12 }, { 22, 13 } };   // left, middle, right: frame px of the 28x23 sheet
    static constexpr float HOME_Y = 160.0f, EDGE = 110.0f, DRIFT = 25.0f;   // DRIFT: px/s, always
    float frenzy = -1.0f, frenzy_wait = FRENZY_EVERY;   // s into the frenzy (-1: none); s to the next
    int   cycle = 0, bites = 0;
    float clock = 0.0f, dir = 1.0f, turn_t = 4.0f;   // the drift: which way along x, s to the next random turn back

    void mouth(int m, float* mx, float* my) const {
        *mx = x + (MOUTH[m][0] + 0.5f - 14.0f) * 2.0f;
        *my = y + (MOUTH[m][1] + 0.5f - 11.5f) * 2.0f;
    }
    static BulletSpawn from(BulletSpawn b, float mx, float my) { b.from = true; b.ox = mx; b.oy = my; return b; }
    // A ricochet aimed at the player's mirror image in that mouse's wall: one
    // bounce and it comes back at them.
    BulletSpawn bank(int m, float mx, float my, float px, float py) const {
        const float R = 2.5f;
        float tx = px, ty = py;
        if (m == 0) tx = 2.0f * R - px;                         // the left wall
        else if (m == 1) ty = 2.0f * (ARENA_TOP + R) - py;      // the top
        else tx = 2.0f * (ARENA_W - R) - px;                    // the right wall
        return from(mkb(aim_at(mx, my, tx, ty), BANK_SPEED, R, 5.0f), mx, my);
    }
public:
    MiceThatEatIron() : Unfinished("MICE THAT EAT IRON", 300, T_LOW) {}
    int   move_facing()   const override { return FACE_DOWN; }   // front only (the user's design)
    // Its walk sheet (the same gnaw, the feet stepping) while it drifts --
    // always, but for the frenzy, when it stands on the plain sheet.
    bool  alt_pose()      const override { return frenzy < 0.0f; }
    float fire_interval() const override { return 99.0f; }      // everything leaves on its bites
    int   fire(float, float, BulletSpawn[], int) override { return 0; }
    void  update(float dt, float, float) override {
        clock += dt;
        if (frenzy >= 0.0f) {                                   // stopped dead, chewing fast
            if ((frenzy += dt) >= FRENZY_T) { frenzy = -1.0f; frenzy_wait = FRENZY_EVERY; }
            return;
        }
        if (ENRAGED && (frenzy_wait -= dt) <= 0.0f) { frenzy = 0.0f; return; }
        if ((turn_t -= dt) <= 0.0f) { turn_t = 3.0f + ernd() * 3.0f; dir = -dir; }   // now and then, back the other way
        if (x < EDGE) dir = 1.0f;                               // and off the walls
        if (x > ARENA_W - EDGE) dir = -1.0f;
        // Up and down off the line it walks, never off its pace: a heading
        // that wanders, pulled home so it stays at its height.
        float w = 0.5f * sinf(clock * 0.9f) + 0.2f * sinf(clock * 2.3f + 1.0f) - 0.02f * (y - HOME_Y);
        w = fminf(fmaxf(w, -0.7f), 0.7f);
        x += dir * cosf(w) * DRIFT * dt;
        y += sinf(w) * DRIFT * dt;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int max) override {
        if (frame == 0) {                                       // all at rest: a cycle done
            cycle++;
            return 0;
        }
        if (frame < 1 || frame > 3 || max < 3) return 0;
        int m = frame - 1;                                      // frame 1 left, 2 middle, 3 right bites
        float mx, my; mouth(m, &mx, &my);
        if (frenzy >= 0.0f) {                                   // the frenzy: a spray of filings off the beam
            float a = aim_at(mx, my, px, py);
            int m = max < 6 ? max : 6;                          // 6 a bite (was 3 at a 2x chew; one frame rate, the user 2026-11-18)
            for (int i = 0; i < m; i++)
                out[i] = from(mk(a + (ernd() - 0.5f) * SPRAY_CONE, 150.0f + ernd() * 60.0f, 2.5f, 5.0f), mx, my);
            return m;
        }
        bool banked = ENRAGED ? (bites++ % 2 == 1) : (cycle % 3 == 2);
        out[0] = banked ? bank(m, mx, my, px, py)
                        : from(mk(aim_at(mx, my, px, py), BITE_SPEED, 2.5f, 5.0f), mx, my);
        return 1;
    }
};

// Boiuna keeps the roster placeholder attack until its pattern round. One
// front view (frame 192x176, drawn 2x about its middle): its winding body laid
// out behind, its front reared. It stands lower than the other placeholders so
// the top of its arch clears the HUD bar, and its shots leave its open mouth.
class Boiuna : public Unfinished {
public:
    Boiuna() : Unfinished("BOIUNA", 980, T_BOSS2) { y = 190.0f; }
    int  move_facing() const override { return FACE_DOWN; }
    void muzzle(float* ox, float* oy) const override { *ox = x + (121.5f - 96.0f) * 2.0f; *oy = y + (81.0f - 88.0f) * 2.0f; }
};

// Fad Felen keeps the roster placeholder attacks until its pattern round.
// Both approved sheets use one right-facing reference view. The standing
// sheet has one transparent bottom row so its planted feet share the idle's baseline.
class FadFelen : public Unfinished {
public:
    FadFelen() : Unfinished("FAD FELEN", 1000, T_ELITE) {}
    int move_facing() const override { return FACE_DOWN; }
    bool alt_pose() const override { return ENRAGED; }
};

// Small woodchuck-like fearsome critter of the White Mountains with velvety
// kitten fur (A Book of Creatures): it "runs directly at unsuspecting
// passers-by from out of the brush and comes to a sudden halt a few inches
// away", then "spits like a cat, emits a mink-like stench, and runs away
// again". LOW tier, 320 HP, musky pale-yellow bullets.
// The cycle, over and over:
//   Lurk  -- waits in the brush along the top of the arena.
//   Rush  -- runs straight at the player, fast, and stops short -- HALT px
//            from them (the book's "few inches", kept fair: never point-blank).
//   Spit  -- stands, and on its sprite's spit frame (idle frame 1: fur up,
//            fangs bared, spit flying) spits a fan of flecks at the player
//            and leaves a ring of stench that spreads slowly and lingers.
//   Flee  -- runs back up to a new spot in the brush.
//   Rushing and fleeing it plays its dash (53_come_at_a_body_dash, a low
//   flat-out gallop), facing the way it runs.
// Phase 2 (half HP): no lurking between rushes -- it rushes twice in a row,
//   from the halt straight into a second rush from a new angle -- a wider
//   spit, a thicker ring.
class ComeAtABody : public Enemy {
    enum State { LURK, RUSH, STAND, FLEE };
    static constexpr float HALT       = 120.0f;  // px short of the player it stops
    static constexpr float RUSH_SPEED = 330.0f;  // faster than a sprint (250): you dodge the spit, not the rush
    static constexpr float FLEE_SPEED = 220.0f;
    static constexpr float MIN_STAND  = 0.3f;    // it stands this long before it can spit: time to see it stop
    static constexpr float RUSH_STRIDE = 1.04f;  // seconds per gallop cycle rushing: the dash sheet's 4 poses, 260 ms each
    static constexpr float FLEE_STRIDE = 1.04f;  // fleeing: 260 ms a pose too
    State state   = LURK;
    float spit_t  = -1.0f;                       // seconds since it spat, through the spit poses; -1 = not spitting
    float t       = 0.0f;                        // seconds in this state
    float tx = 0, ty = 0;                        // where it's running to
    int   rushes  = 0;                           // rushes in this run of them
    bool  spat    = false;

    bool run_to(float dt, float speed) {         // true on arrival
        float dx = tx - x, dy = ty - y, d = sqrtf(dx * dx + dy * dy);
        float st = speed * dt;
        if (d <= st) { x = tx; y = ty; return true; }
        x += dx / d * st; y += dy / d * st;
        return false;
    }
    // Run at the player and stop HALT short -- on the line from here, or
    // swung `swing` radians around them (a second rush, from a new angle).
    void start_rush(float px, float py, float swing = 0.0f) {
        float a = aim_at(px, py, x, y) + swing;            // from the player, out to where it stops
        tx = fminf(fmaxf(px + cosf(a) * HALT, 40.0f), ARENA_W - 40.0f);
        ty = fminf(fmaxf(py + sinf(a) * HALT, ARENA_TOP + 40.0f), ARENA_H - 40.0f);
        state = RUSH; t = 0.0f;
    }
public:
    ComeAtABody() : Enemy(320, 110, 320, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "COME-AT-A-BODY"; }
    bool        free_movement() const override { return true; }   // outside the battle movement rule (the user)
    int         breath_frame()  const override { return 1; }    // its spit frame
    float       fire_interval() const override { return 99.0f; } // everything leaves on the spit
    int fire(float, float, BulletSpawn[], int) override { return 0; }
    bool running() const { return state == RUSH || state == FLEE; }
    bool four_views() const override { return true; }
    bool alt_pose()   const override { return spit_t >= 0.0f; }   // the spit, then the spit fading (by idle frame)
    int move_facing() const override {                           // running, it faces the way it runs
        return running() ? facing_toward4(tx - x, ty - y) : -1;
    }
    float flap_phase() const override { return running() ? fmodf(t / (state == RUSH ? RUSH_STRIDE : FLEE_STRIDE), 1.0f) : -1.0f; }
    void update(float dt, float px, float py) override {
        t += dt;
        if (spit_t >= 0.0f && (spit_t += dt) >= 0.52f) spit_t = -1.0f;
        switch (state) {
        case LURK:
            if (t >= (ENRAGED ? 0.6f : 1.4f)) { rushes = 0; start_rush(px, py); }
            break;
        case RUSH:
            if (run_to(dt, RUSH_SPEED)) { state = STAND; t = 0.0f; spat = false; }
            break;
        case STAND:
            if (spat && t >= 0.25f) {
                if (ENRAGED && ++rushes < 2) {
                    // Straight into a second rush, swinging round to a new side.
                    start_rush(px, py, (ernd() < 0.5f ? -1.2f : 1.2f));
                } else {
                    tx = 120.0f + ernd() * (ARENA_W - 240.0f);
                    ty = 80.0f + ernd() * 50.0f;
                    state = FLEE; t = 0.0f;
                }
            }
            break;
        case FLEE:
            if (run_to(dt, FLEE_SPEED)) { state = LURK; t = 0.0f; }
            break;
        }
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        if (state != STAND || spat || t < MIN_STAND) return 0;
        spat = true; t = 0.0f; spit_t = 0.0f;
        float a = aim_at(x,y,px,py);
        int flecks = ENRAGED ? 7 : 5, n = 0;
        for (int i = 0; i < flecks; i++)                      // the spit: a fan, 0.2 apart
            out[n++] = mk(a + (i - (flecks - 1) * 0.5f) * 0.2f, 180.0f, 2.5f, 5.0f);
        int puffs = ENRAGED ? 10 : 8;
        float turn = ernd() * TAU;
        for (int i = 0; i < puffs; i++) {                     // the stench: a ring that spreads, slows, lingers
            BulletSpawn b = mk(turn + i * (TAU / puffs), 70.0f, 4.0f, 5.0f);
            b.accel = -50.0f; b.min_speed = 28.0f;
            out[n++] = b;
        }
        return n;
    }
};

// Beaver-sized fearsome critter of Boundary Pond, Maine (A Book of
// Creatures): long kangaroo hind legs, webbed feet, a strong hawk-like bill
// and a flat beaver tail. It hunts by "jumping above a surfacing fish and
// smacking it hard with its flat tail", and a grown one clears "over sixty
// yards in a single leap"; it's "usually heard and not seen". LOW tier,
// 340 HP, pond-water blue bullets.
// Phase 1 -- the leaps:
//   Stand -- on its spring frame (idle frame 1: legs straight, tail flung up)
//            the tail flicks a fan of 4 droplets at the player. Front view only.
//   Leap  -- a long, high bound to above where the player was when it
//            jumped (LAND_ABOVE px over them -- the fish under it -- never on
//            them), landing with a splash: two rings of 14, the second slower
//            and turned half a step.
// Phase 2 (half HP) -- the tail (the user's design): it leaps clean off the
//   top of the screen ("heard and not seen"), is gone a moment, and drops in
//   above where the player is NOW; its back to us all phase, looking behind
//   it, it hammers its tail down (54_billdad_slap, this phase's sheet), and on the impact frame a
//   MASSIVE SHOCKWAVE bursts out -- four staggered rings, 108 bullets (1.5x
//   the first cut, the user's call), that slow right down, leaving a field of
//   crawling bullets to thread. Flicks 5 between.
class Billdad : public Enemy {
    enum State { STAND, LEAP, GONE, DROP, SLAP };
    static constexpr float LAND_ABOVE = 100.0f;  // px above the player it lands
    static constexpr float LEAP_T  = 0.7f;       // seconds in a bound
    static constexpr float DROP_T  = 0.35f;      // phase 2: seconds falling back in
    static constexpr float GONE_T  = 0.6f;       // phase 2: seconds off screen
    static constexpr float SLAP_T  = 0.6f;       // seconds of the tail slap (the slap sheet's 4 frames)
    State state = STAND;
    float t = 0.0f;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;        // this bound's start and landing
    enum Pending { NONE, SPLASH, SHOCKWAVE } pending = NONE;
    bool landed = false;                         // this stand follows a leap: it opens on the tail slam
    float flick_t = -1.0f;                       // phase 2: seconds into the flick pose (one step a flick); -1 = not flicking
    // Where its tail is, from the middle of the 28x27 frame (drawn 2x): flung up
    // beside it (the front's spring frame), hanging behind it (the back view),
    // and flat on the ground after a slam (either view).
    static constexpr float FLICK_X = 15.0f, FLICK_Y = -11.0f, BACK_Y = 15.0f, SLAM_Y = 17.0f;
    static constexpr float LIFT_TAIL = 8.0f;     // the phase-2 flick pose lifts the tail 4 art px (8 on screen)
    BulletSpawn from_tail(BulletSpawn b, float dx, float dy) const { b.from = true; b.ox = x + dx; b.oy = y + dy; return b; }

    void land_above(float px, float py) {
        x1 = fminf(fmaxf(px, 70.0f), ARENA_W - 70.0f);
        y1 = fminf(fmaxf(py - LAND_ABOVE, ARENA_TOP + 45.0f), 280.0f);
    }
public:
    Billdad() : Enemy(320, 140, 340, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "BILLDAD"; }
    bool        free_movement() const override { return true; }   // outside the battle movement rule (the user)
    int         breath_frame()  const override { return 1; }     // its spring frame
    float       fire_interval() const override { return 0.05f; } // only sends a splash or shockwave when one's due
    int   move_facing() const override { return FACE_DOWN; }      // one drawn view a phase
    // Phase 1, the front: 54_billdad_jump (alt) while it is in the air and for the
    // slam it lands on -- in the air / tail raised over its head / tail down.
    bool  alt_pose() const override { return !ENRAGED && (state == LEAP || (state == STAND && landed && t < 0.25f)); }
    int   anim_frame() const override { return !alt_pose() ? -1 : state == STAND ? 2 : t < LEAP_T * 0.75f ? 0 : 1; }
    // Phase 2, its back, all phase: 54_billdad_slap (flap) -- 0 in the air, 1 tail
    // raised, 2 tail down (from the shockwave's moment), 3 standing, 4 the flick
    // (tail half up, one step as its droplets leave).
    float flap_phase() const override {
        if (!ENRAGED) return -1.0f;
        int f = state == STAND ? (flick_t >= 0.0f ? 4 : 3) : state != SLAP ? 0 : 1 + (int)fminf(t / 0.26f, 2.0f);   // 260 ms a pose
        return (f + 0.5f) / 5.0f;
    }
    void update(float dt, float px, float py) override {
        float prev = t;
        t += dt;
        if (flick_t >= 0.0f && (flick_t += dt) >= 0.26f) flick_t = -1.0f;
        switch (state) {
        case STAND:
            if (t >= (ENRAGED ? 1.1f : 1.2f)) {
                x0 = x; y0 = y; t = 0.0f; state = LEAP; landed = false;
                if (ENRAGED) { x1 = x; y1 = ARENA_TOP - 60.0f; }              // off the top
                else         land_above(px, py);
            }
            break;
        case LEAP: {
            float k = fminf(t / LEAP_T, 1.0f), e = k * k * (3.0f - 2.0f * k);
            x = x0 + (x1 - x0) * e;
            y = y0 + (y1 - y0) * e - 70.0f * sinf(PI * k);                    // a long, high bound
            if (k >= 1.0f) {
                t = 0.0f;
                if (y1 < ARENA_TOP) state = GONE;
                else { state = STAND; pending = SPLASH; landed = true; }
            }
            break;
        }
        case GONE:
            if (t >= GONE_T) { land_above(px, py); x = x1; y = y0 = ARENA_TOP - 60.0f; t = 0.0f; state = DROP; }
            break;
        case DROP: {
            float k = fminf(t / DROP_T, 1.0f);
            y = y0 + (y1 - y0) * k * k;                                       // falling: speeds up
            if (k >= 1.0f) { t = 0.0f; state = SLAP; }
            break;
        }
        case SLAP:
            // The impact: the slap sheet's frame 2 begins halfway through.
            if (prev < SLAP_T * 0.5f && t >= SLAP_T * 0.5f) pending = SHOCKWAVE;
            if (t >= SLAP_T) { t = 0.0f; state = STAND; }
            break;
        }
    }
    int fire(float, float, BulletSpawn out[], int) override {
        Pending p = pending;
        pending = NONE;
        if (p == SPLASH) {                                   // phase 1 landing: a double splash
            float turn = ernd() * TAU;
            int n = 0;
            for (int r = 0; r < 2; r++)
                for (int i = 0; i < 14; i++) out[n++] = from_tail(mk(turn + (i + r * 0.5f) * (TAU / 14), 125.0f - r * 35.0f, 3.0f, 5.0f), 0.0f, SLAM_Y);
            return n;
        }
        if (p != SHOCKWAVE) return 0;
        // The shockwave: four rings of 27, each turned a different share of a
        // step (0, 1/2, 1/4, 3/4), fast to slow, all braking hard to a crawl --
        // a spreading field of slow bullets, staggered so there's always a way
        // through (gaps ~23 px at the player's 100 px, 14 clear).
        const int N = 27;
        static const float STAGGER[4] = { 0.0f, 0.5f, 0.25f, 0.75f };
        float turn = ernd() * TAU;
        int n = 0;
        for (int r = 0; r < 4; r++)
            for (int i = 0; i < N; i++) {
                BulletSpawn b = mk(turn + (i + STAGGER[r]) * (TAU / N), 210.0f - r * 38.0f, 3.0f, 5.0f);
                b.accel = -220.0f; b.min_speed = 28.0f + r * 4.0f;
                out[n++] = from_tail(b, 0.0f, SLAM_Y);
            }
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        if (state != STAND) return 0;
        if (ENRAGED) flick_t = 0.0f;
        float dx = ENRAGED ? 0.0f : FLICK_X, dy = ENRAGED ? BACK_Y - LIFT_TAIL : FLICK_Y;   // off the tail, wherever it is
        float a = aim_at(x + dx, y + dy, px, py);
        int n = ENRAGED ? 5 : 4;                                              // the tail's flick of droplets
        for (int i = 0; i < n; i++) out[i] = from_tail(mk(a + (i - (n - 1) * 0.5f) * 0.22f, 170.0f, 2.5f, 5.0f), dx, dy);
        return n;
    }
};

// Dachshund-sized fearsome critter of the Pacific Coast forests (A Book of
// Creatures): velvety fur, woodpecker feet and a spike-tipped tail; it humps
// like an inchworm "effortlessly up the tallest of trees" to feed on bracket
// fungus, and mittens made of its fur kept climbing -- "last seen clambering
// over lumber slash". LOW tier, 360 HP, velvet violet bullets.
// Phase 1 (the first third of its HP, the user's design) -- on all fours in
//   the middle of the arena:
//   Hump   -- on its inchworm-hump frame (idle frame 1: arched, tail cocked)
//             the spiked tail throws a double fan of spikes at the player: 7
//             fast, and 6 slower ones in their gaps.
//   Spores -- every 2 s a ring of 20 bracket-fungus spores drifts out slowly.
// Phase 2 (from 66% HP, the user's design): it humps off to the left or
//   right side -- same height -- and STAYS there reared up on its back legs
//   (55_wapaloosie_up, the alt idle), and lumber slash comes RAINING DOWN:
//   big logs (55_wapaloosie_log, outlined in its bullet violet) falling
//   straight down from out of sight above the top, rolling (the sheet's
//   frames) and rocking by its sheet's hand-tilted rows. No engine rotation:
//   turned pixels broke the game's 2px grid. Each roll, as the log's branch
//   stub comes round underneath (roll frames 4-5), bark flies off it: two
//   chips sprayed down either side of its fall, so every log trails a fan
//   you dodge along with it. On the reared-up breath frame (chest up) it
//   sends a spore ring.
class Wapaloosie : public Enemy {
    static constexpr float HOME_Y   = 150.0f;
    static constexpr float SIDE_X   = 120.0f;   // px in from the wall it settles at, phase 2
    static constexpr float HUMP_SPD = 110.0f;   // px/s getting there
    static constexpr float SPORE_EVERY = 2.0f, LOG_EVERY = 0.85f;
    float tx      = -1.0f;                      // phase 2: the side it goes to (-1 = not chosen)
    float spore_t = 0.0f, log_t = 0.0f;
    bool  spores  = false;
    float look    = 0.0f;                       // how far to its side the player is (or, humping over, its side is)
    float settle_t = -1.0f;                     // phase 2: seconds since it reached its side (standing up the first two steps); -1 = not there
    float burst_t  = -1.0f;                     // phase 1: seconds into the spore-burst pose; -1 = not bursting

    float phase2_at() const override { return 0.66f; }   // its own phase line: a third down
    bool reared() const { return hp < max_hp * phase2_at(); }
    static int spore_ring(BulletSpawn out[]) {
        const int N = 20;
        float turn = ernd() * TAU;
        for (int i = 0; i < N; i++) {
            BulletSpawn b = mk(turn + i * (TAU / N), 95.0f, 3.5f, 5.0f);
            b.accel = -60.0f; b.min_speed = 35.0f;
            out[i] = b;
        }
        return N;
    }
public:
    Wapaloosie() : Enemy(320, HOME_Y, 360, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "WAPALOOSIE"; }
    bool        free_movement() const override { return true; }   // outside the battle movement rule (the user)
    int         breath_frame()  const override { return 1; }       // the hump / chest up
    bool        alt_pose()      const override { return reared() && tx >= 0.0f && fabsf(tx - x) <= 1.0f; }   // up once it's there
    float       fire_interval() const override { return 0.05f; }   // sends spores / logs when due
    // Drawn from the front and 3/4 front only: straight on when the player is
    // about under it, else turned their way (or the way it is humping off to).
    int move_facing() const override { return fabsf(look) < 50.0f ? FACE_DOWN : look > 0.0f ? FACE_DOWN_RIGHT : FACE_DOWN_LEFT; }
    // The flap sheet: 0 hump high and 1 crouched rear, a step each as it
    // stands up at its side; 2 the spore burst, a step as phase 1's ring leaves.
    float flap_phase() const override {
        int f = settle_t >= 0.0f && settle_t < 0.52f ? (settle_t < 0.26f ? 0 : 1) : burst_t >= 0.0f ? 2 : -1;
        return f < 0 ? -1.0f : (f + 0.5f) / 3.0f;
    }
    void update(float dt, float px, float) override {
        look = px - x;
        if (burst_t >= 0.0f && (burst_t += dt) >= 0.26f) burst_t = -1.0f;
        if (alt_pose()) settle_t = settle_t < 0.0f ? 0.0f : settle_t + dt;
        if (!reared()) {
            if ((spore_t += dt) >= SPORE_EVERY) { spore_t = 0.0f; spores = true; }
            return;
        }
        if (tx < 0.0f) tx = ernd() < 0.5f ? SIDE_X : ARENA_W - SIDE_X;
        float d = tx - x;
        if (fabsf(d) > 1.0f) { x += (d > 0 ? 1.0f : -1.0f) * fminf(HUMP_SPD * dt, fabsf(d)); look = d > 0 ? 100.0f : -100.0f; }
        log_t += dt;
    }
    int fire(float, float, BulletSpawn out[], int) override {
        if (spores) { spores = false; burst_t = 0.0f; return spore_ring(out); }
        if (!reared() || log_t < LOG_EVERY) return 0;
        log_t = 0.0f;
        // A big log falling straight down at a random spot, from just out of
        // sight above the top, rolling as it falls; one at a time, 0.85 s
        // apart -- ~150 px of fall between them. Its capsule matches the
        // sprite's body: 82 x 16 on screen (its branch stub doesn't count).
        BulletSpawn b = mk(PI / 2, 140.0f + ernd() * 50.0f, 8.0f, 5.0f);
        b.half_len = 33.0f;
        // Bark off the stub: the sheet rolls 8 frames x 90 ms, the stub is
        // underneath on frames 4-5, so mid-way through them -- 0.45 s in --
        // and every full roll (0.72 s) after.
        b.shed_first = 0.45f; b.shed_every = 0.72f;
        b.shed_n = 2; b.shed_spread = 1.1f; b.shed_speed = 210.0f;
        b.from = true;
        b.ox = 50.0f + ernd() * (ARENA_W - 100.0f);
        b.oy = ARENA_TOP - (b.half_len + b.radius);                          // just out of sight
        out[0] = b;
        return 1;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        if (alt_pose()) return spore_ring(out);                 // reared up: the tail lies behind; spores
        if (reared()) return 0;                                 // humping over to its side
        const float TOP = -6.0f;                                // off the top of its hump, where the fungus stands (26x26 frame, drawn 2x)
        float a = aim_at(x, y + TOP, px, py);
        int n = 0;
        for (int i = 0; i < 7; i++) out[n++] = mk(a + (i - 3) * 0.2f, 190.0f, 2.5f, 5.0f);          // fast fan
        for (int i = 0; i < 6; i++) out[n++] = mk(a + (i - 2.5f) * 0.2f, 135.0f, 2.5f, 5.0f);       // slower, in its gaps
        for (int i = 0; i < n; i++) { out[i].from = true; out[i].ox = x; out[i].oy = y + TOP; }
        return n;
    }
};

// Paul Bunyan's moskitto (A Book of Creatures): the Chippewa River
// mosquitos, "large enough to straddle a stream, pick lumberjacks off logs as
// they floated by, and drain them dry", crossed with the "deadly fighting
// bumblebees from Texas" Bunyan brought in to fight them -- the young had
// "stingers at both ends". LOW tier (the top of it), 380 HP, bee-yellow
// bullets. BIG sprite, always in the air (the user: it never lands).
// Phase 1 -- hovering back and forth across the top:
//   Needle  -- each time the proboscis reaches furthest forward (its sheet's
//              frame 4) it stabs a quick line of 4 needles at the player.
//   Wings   -- each time its wingbeat cycle completes (the sheet wraps to
//              frame 0, the user's timing) it flings 3 stings out of its
//              wings, AWAY from the player; they ricochet off the walls and
//              come back.
// Phase 2 (half HP) -- "pick lumberjacks off logs" (the user's design):
//   every 4 s it stops and shakes in place (the warning, 0.6 s), swoops in
//   fast to GRAB_NEAR px off the player, then CHASES them, flying straight at
//   them for GRAB_T s at GRAB_SPEED -- faster than walking (160) or crouching
//   (70), slower than a sprint (250): only sprinting gets away. Touching it
//   costs a bar. Then it gives up and climbs back to its beat. Needles 6,
//   stings 5.
class Moskitto : public Enemy {
    enum State { HOVER, WIND, SWOOP, CHASE, RISE };
    static constexpr float WIND_T = 0.6f, RISE_T = 0.8f, DIVE_EVERY = 4.0f;
    static constexpr float SWOOP_SPEED = 300.0f;  // closing in (the user: slower; was 380)
    static constexpr float GRAB_NEAR   = 120.0f;  // px off the player the chase starts
    static constexpr float GRAB_SPEED  = 185.0f;  // the chase: still a little faster than walking (160), sprinting clears it (the user: slower; was 230)
    static constexpr float GRAB_T      = 2.0f;
    State state = HOVER;
    float t = 0.0f, beat = 0.0f, since_dive = 0.0f;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;

    void hover_point(float& hx, float& hy) const {
        hx = 320.0f + 190.0f * sinf(beat * 0.5f);
        hy = 125.0f + 18.0f * sinf(beat * 1.1f);
    }
public:
    Moskitto() : Enemy(320, 125, 380, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()           const override { return "MOSKITTO"; }
    bool        free_movement()  const override { return grabbing(); }   // the chase runs at its own pace (the user)
    bool        winding_up()     const override { return state == WIND; }
    float       fire_interval()  const override { return 99.0f; }   // everything leaves on its frames
    bool        grabbing()       const { return state == SWOOP || state == CHASE; }
    // Lunging, its grab sheet (56_moskitto_grab): the wingbeat with legs snapping
    // open and shut, 4 poses -- 260 ms each swooping in, 420 ms in the slower chase.
    float flap_phase() const override { return grabbing() ? fmodf(t / 1.04f, 1.0f) : -1.0f; }   // 260 ms a pose
    int move_facing() const override { return FACE_DOWN; }      // a flyer: always faces down (one drawn view)
    void update(float dt, float px, float py) override {
        t += dt;
        switch (state) {
        case HOVER:
            beat += dt;
            hover_point(x, y);
            if (ENRAGED && (since_dive += dt) >= DIVE_EVERY) {
                since_dive = 0.0f; state = WIND; t = 0.0f;
            }
            break;
        case WIND:                                               // stopped, shaking (winding_up)
            if (t >= WIND_T) { t = 0.0f; state = SWOOP; }
            break;
        case SWOOP:                                              // in fast, to just off the player
        case CHASE: {                                            // then straight at them
            x1 = px; y1 = py;
            float dx = px - x, dy = py - y, d = sqrtf(dx * dx + dy * dy);
            if (state == SWOOP && d <= GRAB_NEAR) { state = CHASE; t = 0.0f; }
            float st = (state == SWOOP ? SWOOP_SPEED : GRAB_SPEED) * dt;
            if (d > 1.0f) { x += dx / d * fminf(st, d); y += dy / d * fminf(st, d); }
            if (state == CHASE && t >= GRAB_T) { t = 0.0f; state = RISE; x0 = x; y0 = y; }
            break;
        }
        case RISE: {
            float hx, hy; hover_point(hx, hy);
            float k = fminf(t / RISE_T, 1.0f), e = k * k * (3.0f - 2.0f * k);
            x = x0 + (hx - x0) * e; y = y0 + (hy - y0) * e;
            if (k >= 1.0f) state = HOVER;
            break;
        }
        }
    }
    int fire(float, float, BulletSpawn[], int) override { return 0; }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int) override {
        if (state != HOVER) return 0;
        if (frame == 0) {                                       // the wingbeat cycle done: stings off the wings
            float away = aim_at(px, py, x, y);                  // from the player, out past it
            int n = ENRAGED ? 5 : 3;
            for (int i = 0; i < n; i++)
                out[i] = mkb(away + (i - (n - 1) * 0.5f) * 0.45f, 200.0f, 3.0f, 5.0f);
            return n;
        }
        if (frame == 4) {                                       // proboscis at full reach: the needle
            float a = aim_at(x,y,px,py);
            int n = ENRAGED ? 6 : 4;                            // one line, fast at the front
            for (int i = 0; i < n; i++) out[i] = mk(a, 170.0f + i * 25.0f, 2.5f, 5.0f);
            return n;
        }
        return 0;
    }
};

// The Aztec "tortoise-rabbit", the armadillo (A Book of Creatures, from
// Topsell): "no bigger than a cat", with a "segmented, lobster-like shell
// resembling the trappings of a horse", and it "protects itself with that
// shell such that neither its head nor neck are clearly visible, with only
// the ears sticking out". LOW tier, 320 HP, shell-tan bullets.
// It only ever moves curled in its ball (66_ayotochtli_roll, the user's
// design: "in its ball and just rolling around fast"):
//   Stand -- uncurled; on its hunch frame (idle frame 1: bands bunched, head
//            drawn in) it sheds a ring of shell plates.
//   Roll  -- curls up, shaking (its guard-in, 0.52 s), and rolls off fast
//            toward the player, glancing off the walls like a ball, leaving a STRAIGHT LINE of plates along its
//            path that then breaks up -- each plate sits a moment, then
//            drifts off in a random direction, so the line dissolves behind
//            it into scatter (the user's design). Rolling into the player
//            costs a bar.
//            Shots do full damage rolling or standing (the user).
//            Each roll is, at random, that fast one or a SLOW one (the
//            user): a lazy roll at about a third of the pace that leaves no
//            plates and bursts nothing -- easy to hit, full damage,
//            still costs a bar to touch.
// Phase 2 (half HP): it stands less and rolls longer and faster, and every
//   wall it glances off bursts a ring of plates.
class Ayotochtli : public Enemy {
    static constexpr float STEP = 0.26f;          // a pose, STEP_MS
    bool  rolling = false;
    bool  rolled  = false;                         // has rolled: a stand opens by uncurling
    float t = 0.0f, wake_t = 0.0f;
    float vx = 0.0f, vy = 0.0f;
    int   bursts = 0;                              // wall bounces waiting to burst (phase 2)
    bool  wake   = false;
    bool  slow   = false;                          // this roll is a slow, quiet one

    float roll_speed() const { return slow ? (ENRAGED ? 130.0f : 110.0f) : (ENRAGED ? 360.0f : 300.0f); }
    static int plate_ring(int n, float speed, BulletSpawn out[]) {
        float turn = ernd() * TAU;
        for (int i = 0; i < n; i++) out[i] = mk(turn + i * (TAU / n), speed, 3.0f, 5.0f);
        return n;
    }
public:
    Ayotochtli() : Enemy(320, 140, 320, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()           const override { return "AYOTOCHTLI"; }
    bool        free_movement()  const override { return true; }   // its own slow rolls are the openings
    bool        winding_up()     const override { return !rolling && t >= stand_t() - 2.0f * STEP; }   // guard in
    int         breath_frame()   const override { return 1; }      // hunched into its shell
    float       fire_interval()  const override { return 0.05f; }  // the wake and the bursts
    bool        four_views()     const override { return true; }
    float stand_t() const { return ENRAGED ? 0.8f : 1.5f; }
    // The roll sheet: 0 hunch, 1 ball, 2-5 the roll. Guard in -- hunch, ball --
    // the last two steps before a roll; guard out -- ball, hunch -- the first
    // two after; rolling, a pose every quarter step (half a step on a slow roll).
    float flap_phase() const override {
        int f = -1;
        if (rolling) f = 2 + (int)(t / STEP) % 4;   // 260 ms a pose (one frame rate, the user 2026-11-18)
        else {
            if (t >= stand_t() - STEP) f = 1;
            else if (t >= stand_t() - 2.0f * STEP) f = 0;
            if (rolled && t < STEP) f = 1;
            else if (rolled && t < 2.0f * STEP && f < 0) f = 0;
        }
        return f < 0 ? -1.0f : (f + 0.5f) / 6.0f;
    }
    int         move_facing()    const override { return rolling ? facing_toward4(vx, vy) : -1; }
    void update(float dt, float px, float py) override {
        t += dt;
        if (!rolling) {
            if (t >= stand_t()) {
                // Off toward the player, a little to one side.
                float a = aim_at(x, y, px, py) + (ernd() * 2.0f - 1.0f) * 0.4f;
                slow = ernd() < 0.5f;
                vx = cosf(a) * roll_speed(); vy = sinf(a) * roll_speed();
                rolling = true; t = 0.0f; wake_t = 0.0f;
            }
            return;
        }
        x += vx * dt; y += vy * dt;
        const float L = 40.0f, R = ARENA_W - 40.0f, T = ARENA_TOP + 40.0f, B = ARENA_H - 40.0f;
        if (x < L) { x = L; vx =  fabsf(vx); bursts++; }
        if (x > R) { x = R; vx = -fabsf(vx); bursts++; }
        if (y < T) { y = T; vy =  fabsf(vy); bursts++; }
        if (y > B) { y = B; vy = -fabsf(vy); bursts++; }
        if ((wake_t += dt) >= 0.06f) { wake_t = 0.0f; wake = true; }   // a plate every ~18 px of path
        if (t >= (ENRAGED ? 3.2f : 2.4f)) { rolling = false; rolled = true; t = 0.0f; bursts = 0; }
    }
    int fire(float, float, BulletSpawn out[], int) override {
        if (!rolling) return 0;
        if (slow) { bursts = 0; wake = false; return 0; }   // a slow roll throws nothing
        int n = 0;
        if (bursts && ENRAGED) { bursts = 0; n += plate_ring(10, 110.0f, out); }   // the wall it hit
        bursts = 0;
        if (wake) {
            // A plate left where it rolled: it sits (the line), then after
            // its own moment drifts off any which way (the line dissolving).
            wake = false;
            BulletSpawn b = mk(0.0f, 0.0f, 3.0f, 5.0f);
            b.delay        = 0.8f + ernd() * 0.4f;
            b.launch_speed = 55.0f + ernd() * 45.0f;
            b.launch_off   = (ernd() * 2.0f - 1.0f) * PI;          // any direction at all
            out[n++] = b;
        }
        return n;
    }
    int breathe(float, float, BulletSpawn out[], int) override {
        if (rolling) return 0;
        return plate_ring(ENRAGED ? 16 : 12, 120.0f, out);
    }
};

// Pliny's lagopus, the "hare-foot" -- the ptarmigan (A Book of Creatures,
// 2020): "the size of a pigeon", "white all over", its feet "covered with
// hair like a hare's foot"; Albertus Magnus reckons it "cannot fly well";
// Thomas de Cantimpre has it carry its food into a cave to eat it; and it
// "cannot be tamed or kept outside of its native land". The page has no
// attacks: the kick, feathers, seeds and thump are the designer's ideas. UPPER
// tier, 340 HP, snow-white-blue bullets. 42x36 drawn 2x, front only (breathing
// idle, art/enemies/anim/67_lagopus). Every shot leaves the part that makes it
// (beak, wingtips, hare feet -- art px) and eases out of it.
// It FLIES between perches, legs tucked (the user: "it shouldnt hop it should
// fly legs tucked"), badly -- it wobbles -- never ending within KEEP_R of the
// player; both phases. Each flight is FLY_T (one wingbeat of 4 x 260 ms).
// Phase 1 -- PERCH TO PERCH:
//   Gust    -- the downstroke of each flight beats GUST feathers off each wingtip.
//   Kick    -- every landing: two fans of KICK from its feet, fast and slow.
//   Flutter -- every landing: a half ring out of each wingtip, tilted in by
//              TILT so the two cross below it. A perch lasts PERCH1.
// Phase 2 (half HP) -- FORAGE: it holds near its cave mouth at the top and
//   perches PERCH2, long enough to forage on its idle ({0,1,0,2}, 1.3 s):
//   Forage -- idle f1: a ring of SEEDS out of its beak flies out, stops and is
//             carried BACK (boomerangs); every other one to the bottom of the
//             arena. One seed of each is on the player's line.
//   Thump  -- idle f2: a fan of THUMP from its feet at the player.
//   The gust, kick and flutter go on, so the lanes cross.
// Harder (the user, 2026-12-03: "too easy").
class Lagopus : public Enemy {
    static constexpr float FLY_T = 1.04f, PERCH1 = 0.52f, PERCH2 = 2.6f;    // s: a flight, a perch (2.6 = two idle loops)
    static constexpr float FLY_D = 170.0f, FLY_D2 = 120.0f, LIFT = 18.0f, WOBBLE = 16.0f;
    static constexpr float KEEP_R = 170.0f, CLEAR = 60.0f;
    static constexpr float BOX_X0 = 90.0f, BOX_X1 = ARENA_W - 90.0f, BOX_Y0 = ARENA_TOP + 60.0f, BOX_Y1 = 220.0f;
    static constexpr float HOME_X = ARENA_W * 0.5f, HOME_Y = ARENA_TOP + 90.0f, HOME_R = 150.0f;   // phase 2 keeps its perches this near home, side to side
    static constexpr int   KICK = 9, FLUTTER = 12, SEEDS = 28, THUMP = 9, GUST = 3;   // GUST a wing
    static constexpr float TILT = 0.9f;                          // rad each wing's half ring leans in past straight down
    static constexpr float SEED_ACC = 110.0f, SEED_NEAR = 200.0f, SEED_FAR = 310.0f;   // v^2 / 220: out ~180 px, ~437 px
    // Its parts, art px on the 42x36 frame: the beak (f1, raised), the
    // wingtips, the hare feet (the middle of the pair).
    static constexpr float BEAK[2] = { 21.0f, 8.5f }, WING_L[2] = { 2.0f, 15.0f }, WING_R[2] = { 39.0f, 15.0f },
                           FEET[2] = { 20.5f, 32.5f };
    // The wings-down pose's wingtips, from the 56x38 fly frame put on the idle
    // frame's grid (centred, same bottom row).
    static constexpr float DOWN_L[2] = { 3.5f, 29.5f }, DOWN_R[2] = { 37.5f, 29.5f };
    float t = 0.0f, x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
    bool  flying = false, landed = false, gust = false, gusted = false;
    int   rings = 0;

    void at(const float p[2], float* ox, float* oy) const {     // art px (42x36, drawn 2x about its middle) -> screen
        *ox = x + (p[0] - 21.0f) * 2.0f; *oy = y + (p[1] - 18.0f) * 2.0f;
    }
    // A shot out of (ox, oy) along a, easing up from slow to `top` -- no pop-in.
    static BulletSpawn out_of(float ox, float oy, float a, float top, float r) {
        BulletSpawn b = mk(a, 50.0f, r, 5.0f);
        b.accel = 320.0f; b.max_speed = top;
        b.from = true; b.ox = ox; b.oy = oy;
        return b;
    }
    // A fan of m from part p at the player, `spread` rad between shots.
    int fan(const float p[2], int m, float spread, float top, float px, float py, BulletSpawn out[]) const {
        float ox, oy;
        at(p, &ox, &oy);
        if (hypotf(px - ox, py - oy) < CLEAR) return 0;          // never point-blank
        float a = aim_at(ox, oy, px, py);
        int n = 0;
        for (int i = 0; i < m; i++) out[n++] = out_of(ox, oy, a + (i - (m - 1) * 0.5f) * spread, top, 3.0f);
        return n;
    }
    // Where to fly: a spot in the box, clear of the player -- phase 2 near the cave mouth.
    void take_off(float px, float py) {
        x0 = x; y0 = y; flying = true; t = 0.0f; gusted = false;
        float d = ENRAGED ? FLY_D2 : FLY_D;
        for (int k = 0; k < 24; k++) {
            float a = ernd() * TAU, qx = x + cosf(a) * d, qy = y + sinf(a) * d * 0.6f;
            if (ENRAGED && fabsf(qx - HOME_X) > HOME_R) continue;
            if (ENRAGED) qy = HOME_Y + (ernd() * 2.0f - 1.0f) * 30.0f;
            if (qx >= BOX_X0 && qx <= BOX_X1 && qy >= BOX_Y0 && qy <= BOX_Y1 && hypotf(px - qx, py - qy) >= KEEP_R) {
                x1 = qx; y1 = qy; return;
            }
        }
        x1 = x; y1 = y;                                          // nowhere good: a beat on the spot
    }
public:
    Lagopus() : Enemy(320, 150, 340, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "LAGOPUS"; }
    float       fire_interval() const override { return 0.0f; }   // every tick: shots on the landing / beat
    bool        free_movement() const override { return true; }   // its flights are the motion
    bool        alt_pose()      const override { return flying; }   // the fly sheet: up, mid, down, mid
    int         anim_frame()    const override { return flying ? (int)(fminf(t / FLY_T, 0.999f) * 4.0f) : -1; }
    void update(float dt, float px, float py) override {
        t += dt;
        if (!flying) {
            if (t >= (ENRAGED ? PERCH2 : PERCH1)) take_off(px, py);
            return;
        }
        float k = fminf(t / FLY_T, 1.0f), e = k * k * (3.0f - 2.0f * k);
        float dx = x1 - x0, dy = y1 - y0, len = hypotf(dx, dy) + 0.001f;
        float wob = WOBBLE * sinf(k * PI * 4.0f) * sinf(PI * k);   // clumsy: side to side across its line
        x = x0 + dx * e - dy / len * wob;
        y = y0 + dy * e + dx / len * wob - LIFT * sinf(PI * k);
        if (!gusted && k >= 0.5f) { gusted = true; gust = true; }  // pose 2 of 4: the downstroke
        if (k >= 1.0f) { x = x1; y = y1; flying = false; t = 0.0f; landed = true; }
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        int n = 0;
        if (gust) {                                              // the downstroke: feathers off both wingtips, at the player
            gust = false;
            const float* tips[2] = { DOWN_L, DOWN_R };
            for (int s = 0; s < 2; s++) n += fan(tips[s], GUST, 0.22f, 190.0f, px, py, out + n);
        }
        if (landed) {                                            // a landing: hare feet kick up snow, feathers shake loose
            landed = false;
            n += fan(FEET, KICK, 0.15f, 175.0f, px, py, out + n);
            n += fan(FEET, KICK - 1, 0.15f, 130.0f, px, py, out + n);
            const float* tips[2] = { WING_L, WING_R };
            for (int s = 0; s < 2; s++) {
                float ox, oy;
                at(tips[s], &ox, &oy);
                if (hypotf(px - ox, py - oy) < CLEAR) continue;
                float a0 = s == 0 ? PI * 0.5f - TILT : -PI * 0.5f + TILT;   // the outer half, leaned in: the two cross below
                for (int i = 0; i < FLUTTER; i++)
                    out[n++] = out_of(ox, oy, a0 + (i + 0.5f) * (PI / FLUTTER), 125.0f, 2.5f);
            }
        }
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int) override {
        if (!ENRAGED || flying) return 0;
        if (frame == 1) {                                        // the breath, beak up: forage -- seeds out, carried back in
            float ox, oy;
            at(BEAK, &ox, &oy);
            if (hypotf(px - ox, py - oy) < CLEAR) return 0;
            int   ring = rings++, n = 0;
            float v = ring & 1 ? SEED_FAR : SEED_NEAR;           // every other goes further
            float a0 = aim_at(ox, oy, px, py);                   // one seed on the player's line
            for (int i = 0; i < SEEDS; i++) {
                BulletSpawn b = mk(a0 + i * (TAU / SEEDS), v, 3.0f, 5.0f);
                b.accel = -SEED_ACC; b.max_speed = v;             // stops, and comes back no faster than it went
                b.from = true; b.ox = ox; b.oy = oy;
                out[n++] = b;
            }
            return n;
        }
        if (frame == 2) return fan(FEET, THUMP, 0.16f, 180.0f, px, py, out);   // wings down: the thump
        return 0;
    }
};

// The shuyu of the Peng River (A Book of Creatures, from the Shanhaijing):
// a chicken with "red feathers", "four heads (or four eyes), six feet, and
// three tails"; it "caws like a magpie". LOW tier, 360 HP, red-feather
// bullets.
// Phase 1 -- its heads pluck at the air two at a time (the user's idle), and
//   every jab throws:
//   Idle frame 1 -- the front-left head jabs forward: a fan of 3 pecks from
//                   that head at the player; the back-right head jabs up: 2
//                   shots up and right that ricochet off the top wall and
//                   come down.
//   Idle frame 2 -- the same from the other pair: front-right pecks, back-left
//                   up and left.
// Phase 2 (half HP, the user's design: "it flaps its wings") -- heads up and
//   still, wings beating (68_shuyu_flap): every downstroke beats a fan of 5
//   feathers at the player, and every fourth beat it CAWS -- a ring of 20
//   with four gaps, one for each head.
//   It doesn't stay put (the user): after LAND_T on the ground it jumps up
//   and flies a little way to a new spot, then lands. Each flight is, at
//   random, a fast one or a slow, easy-to-hit one. It only throws while
//   landed: in the air it is quiet.
class Shuyu : public Enemy {
    static constexpr float BEAT_T = 1.04f;   // a wingbeat: the flap sheet's 4 poses (up, mid, down, mid) at 260 ms; twice as fast in the air
    static constexpr float LAND_T = 1.2f;    // s on the ground between flights
    static constexpr float FLY_FAST = 280.0f, FLY_SLOW = 90.0f, LIFT = 15.0f;   // px/s; px it rises mid-flight
    float t = 0.0f;
    int   beats = 0;
    bool  down = false;
    bool  flying = false;
    float ground_t = 0.0f, fly_k = 0.0f, fly_dur = 1.0f;
    bool  fly_slow = false;
    float fx0 = 0.0f, fy0 = 0.0f, fx1 = 0.0f, fy1 = 0.0f;

    void take_off() {
        float best = -1.0f;
        for (int tries = 0; tries < 6; tries++) {           // a spot 100-200 px off, inside its patch
            float a = ernd() * TAU, d = 100.0f + ernd() * 100.0f;
            float tx = fminf(fmaxf(x + cosf(a) * d, 80.0f), 560.0f);
            float ty = fminf(fmaxf(y + sinf(a) * d, 90.0f), 300.0f);
            float got = hypotf(tx - x, ty - y);
            if (got > best) { best = got; fx1 = tx; fy1 = ty; }
            if (got >= 90.0f) break;
        }
        fx0 = x; fy0 = y;
        fly_slow = ernd() < 0.5f;
        fly_dur = fmaxf(best, 1.0f) / (fly_slow ? FLY_SLOW : FLY_FAST);
        fly_k = 0.0f; flying = true;
    }

    // A head's mouth: off the body toward the player, `side` -1 left / +1
    // right of the line to them; `up` for the back pair, raised.
    void head(float px, float py, int side, bool up, float& hx, float& hy) const {
        float a = aim_at(x, y, px, py);
        float fx = cosf(a), fy = sinf(a);
        hx = x + fx * (up ? 2.0f : 10.0f) - fy * side * 10.0f;
        hy = y + fy * (up ? 2.0f : 10.0f) + fx * side * 10.0f - (up ? 12.0f : 0.0f);
    }
    int jab(float px, float py, int side, BulletSpawn out[]) const {
        int n = 0;
        float hx, hy;
        head(px, py, side, false, hx, hy);                  // front head: pecks at the player
        float a = aim_at(hx, hy, px, py);
        for (int i = 0; i < 3; i++) {
            BulletSpawn b = mk(a + (i - 1) * 0.2f, 175.0f, 2.5f, 5.0f);
            b.from = true; b.ox = hx; b.oy = hy;
            out[n++] = b;
        }
        head(px, py, -side, true, hx, hy);                  // back head, the other side: up, to ricochet
        for (int i = 0; i < 2; i++) {
            BulletSpawn b = mkb(-PI / 2 - side * (0.3f + i * 0.25f), 170.0f, 3.0f, 5.0f);
            b.from = true; b.ox = hx; b.oy = hy;
            out[n++] = b;
        }
        return n;
    }
public:
    Shuyu() : Enemy(320, 150, 360, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "SHUYU"; }
    bool        free_movement() const override { return true; }   // its own slow flights are the openings
    float       fire_interval() const override { return 0.05f; }   // the downstrokes, when due
    float       flap_phase()    const override { return ENRAGED ? fmodf(t / BEAT_T, 1.0f) : -1.0f; }
    bool        four_views()    const override { return true; }
    int         move_facing()   const override { return flying ? FACE_DOWN : -1; }   // in the air, a flyer: faces down
    void update(float dt, float, float) override {
        if (!ENRAGED) return;
        float prev = fmodf(t / BEAT_T, 1.0f);
        t += dt * (flying ? 2.0f : 1.0f);                          // the user: wings beat faster only in the air
        float now = fmodf(t / BEAT_T, 1.0f);
        // A fan on the downstroke (pose 2) and on the upstroke (pose 0, the
        // beat wrapping) -- landed only -- so the fans keep their old ~0.5 s
        // rhythm on the slower 4-pose beat.
        if (!flying && ((prev < 0.5f && now >= 0.5f) || now < prev)) { down = true; beats++; }
        if (!flying) {
            if ((ground_t += dt) >= LAND_T) { ground_t = 0.0f; take_off(); }
            return;
        }
        fly_k = fminf(fly_k + dt / fly_dur, 1.0f);                  // straight there at one pace, up and down again
        x = fx0 + (fx1 - fx0) * fly_k;
        y = fy0 + (fy1 - fy0) * fly_k - sinf(PI * fly_k) * LIFT;
        if (fly_k >= 1.0f) { x = fx1; y = fy1; flying = false; down = false; }
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        if (flying) { down = false; return 0; }                       // quiet in the air
        if (!down) return 0;
        down = false;
        int n = 0;
        float a = aim_at(x,y,px,py);
        for (int i = 0; i < 5; i++) out[n++] = mk(a + (i - 2) * 0.22f, 185.0f, 2.5f, 5.0f);
        if (beats % 4 == 0) {                                // the caw: four gaps, one a head
            float turn = a + PI / 4;
            for (int i = 0; i < 20; i++) {
                if (i % 5 == 0) continue;
                out[n++] = mk(turn + i * (TAU / 20), 120.0f, 3.0f, 5.0f);
            }
        }
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int) override {
        if (ENRAGED) return 0;                               // heads up and still while it flaps
        if (frame == 1) return jab(px, py, -1, out);         // front-left pecks, back-right up
        if (frame == 3) return jab(px, py, +1, out);         // front-right pecks, back-left up (sheet frame 3)
        return 0;
    }
};

// Bes Chem, the Malaysian bird spirit (A Book of Creatures, from Werner): in
// the jungle it sits in the great branches calling "e... e... e...", and
// when someone passes underneath it "scatters tiny, poisonous feathers onto
// the interloper" -- they "cause anyone they touch to become thin forever";
// another comes to the village at night calling "pok... pok...". LOW tier,
// 380 HP, glowing eye-yellow bullets.
// Front view only (45x39 frame, art/enemies/anim/69_bes_chem/build.py): a
// great round fanged mouth in its chest. Redone (the user, 2026-11-06).
// The burst -- e... e... e... -- on its open-mouth frame (idle frame 1, the
//   fanged mouth gaping) three rings, one inside the next, each turned a
//   third of a step: three calls. Each ring leaves FROM THE MOUTH, IN ITS
//   SHAPE (the user): the shots start on its rounded-square rim and spread
//   keeping that outline.
// Phase 1 -- perched up high in the middle, bursting and flapping (the
//   user): the burst every cycle, and on the rest frame (idle frame 3) its
//   beating wings throw a GUST -- a short aimed fan off each wingtip -- a
//   quick sidestep between the rings' weave.
// Phase 2 (half HP) -- the old first phase, on the move (the user): the
//   burst, and the tiny poison FEATHERS drifting down from the canopy (the
//   top of the arena) above the player, thick right under it -- but after
//   EACH burst it flies off to a new spot (the fly sheet), lands (the perch
//   sheet, wings still: no gusts) and bursts again. Quiet in the air. The
//   pok... pok... orbs are gone (the user).
class BesChem : public Enemy {
    static constexpr float MOUTH = 12.0f;                     // its rim's half-width on screen
    static constexpr float GRACE = 3.0f;                      // no thick feathers for the first s: the player starts under it
    static constexpr float FLY_SPEED = 170.0f, FLY_LIFT = 18.0f, TAKEOFF_WAIT = 0.26f;   // px/s; px it rises mid-flight; s after the burst
    float feather_t = 0.0f, t = 0.0f;
    float px_ = 320.0f, py_ = 400.0f;                         // where the player is, for the canopy
    bool  flying = false;
    float fly_t = 0.0f, fly_dur = 1.0f, takeoff = -1.0f;      // s into the flight; its length; s to take-off (-1: none due)
    float fx0 = 0, fy0 = 0, fx1 = 0, fy1 = 0;

    bool under() const { return t >= GRACE && fabsf(px_ - x) < 60.0f && py_ > y; }
    void take_off() {
        float best = -1.0f;
        for (int k = 0; k < 6; k++) {                         // a new perch 120-240 px off, up high
            float a = ernd() * TAU, d = 120.0f + ernd() * 120.0f;
            float tx = fminf(fmaxf(x + cosf(a) * d, 80.0f), ARENA_W - 80.0f);
            float ty = fminf(fmaxf(y + sinf(a) * d, 95.0f), 230.0f);
            float got = hypotf(tx - x, ty - y);
            if (got > best) { best = got; fx1 = tx; fy1 = ty; }
            if (got >= 110.0f) break;
        }
        fx0 = x; fy0 = y;
        fly_dur = fmaxf(best / FLY_SPEED, 0.5f);
        fly_t = 0.0f; flying = true;                          // the clock at 0: it leaves on wings down
    }
public:
    BesChem() : Enemy(320, 120, 380, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "BES CHEM"; }
    int         breath_frame()  const override { return 1; }       // the chest mouth gaping
    int         move_facing()   const override { return FACE_DOWN; } // one view: straight on
    float       fire_interval() const override { return 0.05f; }   // the feathers, when due
    bool        alt_pose()      const override { return ENRAGED && !flying; }   // perched in phase 2: wings still
    float       flap_phase()    const override { return flying ? fmodf(fly_t / 1.04f, 1.0f) : -1.0f; }   // 4 poses, 260 ms each
    bool        free_movement() const override { return flying; }  // a quiet flight between perches, at its own pace
    void update(float dt, float px, float py) override {
        px_ = px; py_ = py;
        t += dt; feather_t += dt;
        if (flying) {
            fly_t += dt;
            float k = fminf(fly_t / fly_dur, 1.0f), e = k * k * (3.0f - 2.0f * k);   // off and in gently
            x = fx0 + (fx1 - fx0) * e;
            y = fy0 + (fy1 - fy0) * e - sinf(PI * k) * FLY_LIFT;
            if (k >= 1.0f) { x = fx1; y = fy1; flying = false; }
            return;
        }
        if (takeoff >= 0.0f && (takeoff -= dt) <= 0.0f) { takeoff = -1.0f; take_off(); }
    }
    int fire(float px, float, BulletSpawn out[], int) override {
        if (!ENRAGED || flying) return 0;                     // the canopy sheds in phase 2, while it perches
        float every = under() ? 0.08f : 0.25f;
        if (feather_t < every) return 0;
        // A tiny feather from the canopy, somewhere above the player,
        // drifting down a little aslant.
        feather_t = 0.0f;
        BulletSpawn b = mk(PI / 2 + (ernd() * 2.0f - 1.0f) * 0.25f, 75.0f + ernd() * 35.0f, 2.0f, 5.0f);
        b.from = true;
        b.ox = fminf(fmaxf(px + (ernd() * 2.0f - 1.0f) * 110.0f, 10.0f), ARENA_W - 10.0f);
        b.oy = ARENA_TOP + 2.0f;
        out[0] = b;
        return 1;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int max) override {
        if (ENRAGED || flying || frame != 3 || max < 8) return 0;   // phase 1: the beating wings' gust
        int n = 0;
        for (int side = -1; side <= 1; side += 2) {
            float wx = x + side * 36.0f, wy = y - 6.0f;            // off a wingtip
            float a = aim_at(wx, wy, px, py);
            for (int i = 0; i < 4; i++) {
                BulletSpawn b = mk(a + (i - 1.5f) * 0.12f, 190.0f, 2.0f, 5.0f);
                b.from = true; b.ox = wx; b.oy = wy;
                out[n++] = b;
            }
        }
        return n;
    }
    int breathe(float, float, BulletSpawn out[], int) override {
        if (flying) return 0;                                 // only from a perch
        // e... e... e...: a ring per call, each slower and turned a share
        // of a step, so they leave as rings one inside the next -- each
        // from the mouth's rim, a rounded square, spreading in that shape.
        float mx = x, my = y;   // the chest mouth sits at the middle of its 45x39 front-view frame
        const int calls = 3, N = 14;
        int n = 0;
        float turn = ernd() * TAU;
        for (int c = 0; c < calls; c++)
            for (int i = 0; i < N; i++) {
                float a = turn + (i + c / (float)calls) * (TAU / N), ca = cosf(a), sa = sinf(a);
                float k = 1.0f / sqrtf(sqrtf(ca * ca * ca * ca + sa * sa * sa * sa));     // a squircle's reach that way: 1 .. 1.19
                BulletSpawn b = mk(a, (150.0f - c * 25.0f) * k, 3.0f, 5.0f);
                b.from = true; b.ox = mx + ca * MOUTH * k; b.oy = my + sa * MOUTH * k;
                out[n++] = b;
            }
        if (ENRAGED) takeoff = TAKEOFF_WAIT;                  // phase 2: off to a new spot once it has left the mouth
        return n;
    }
};

// The dingbat of Rice Lake, Wisconsin (A Book of Creatures): "a terrifying
// hybrid of bird and mammal", "a short, feathered body, short antlers, and
// large wings", that specializes "in tormenting hunters" -- catching bullets
// in mid-air among its pranks; "any seemingly sure-fire shot that misses its
// mark is the work of a dingbat". MEDIUM tier, 420 HP (only hurt half the time), owl-buff bullets.
// BIG sheet, always in the air.
// The user's design: it can only be hurt WHILE IT MOVES.
//   Glide -- it moves slowly from perch to perch across the top, open to
//            the player's shots, dropping a 3-fan at the player as it goes.
//   Perch -- hanging still, it CATCHES: any shot that comes within CATCH px
//            (its catching pose, 57_dingbat_catch) is snatched out of the air and
//            REFLECTED straight back at the player from where it was caught.
//            Each downstroke of its long wings (idle frame 2) throws a fan
//            of 9 at the player.
//   Stare -- the user asked for a slow, intricate pattern that matches the
//            owl: perched, every STARE_EVERY s, it beats its cupped wings and
//            its eyes flare (57_dingbat_stare, played once) -- and on the
//            flare, from its two great round eyes, two
//            rings spread slowly -- the left one turning clockwise, the right
//            one anticlockwise -- each with three gaps, so as they cross the
//            openings slide past each other and safe spots open and close.
//            Each fades after STARE_LIFE s.
//   Feathers -- each downstroke of its long wings (idle frame 2), perched,
//            sheds 7 feathers at the player that drift and sway as they slow,
//            curving left and right in turn.
// Every shot it fires -- stare, feathers, glide fans, reflections -- slows to
//   the same FLOW speed by SETTLE px out, each with the deceleration that gets
//   it there, so past that line everything moves together and flows evenly
//   (the user's call).
// Phase 2 (half HP): every shot it catches also sets off a RING of 14 from it
//   (no more than one every RING_CD s, so a hail of shots is a hail of rings,
//   not a wall) -- shooting into its block is punished hard; each caught shot
//   comes back as two, the glides are
//   quicker, the perches shorter, and it stares more often.
class Dingbat : public Enemy {
    static constexpr float CATCH = 72.0f;    // past its body circle (~52): no shot reaches it while it perches
    bool  gliding = false;
    float t = 0.0f, drop_t = 0.0f, stare_t = 1.0f;
    static constexpr float STARE_ANIM = 0.52f;   // the stare: 2 poses, 260 ms each (cupped, then the flare)
    float stare_anim = -1.0f;                    // seconds into the stare's wingbeat (-1 = not staring)
    bool  stare_due = false;                     // the flare frame reached: the rings go
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    float px_ = 320.0f, py_ = 400.0f;
    struct Back { float x, y; } back[32];
    int   nback = 0;
    static constexpr float RING_CD = 0.2f;
    int   rings_due = 0;                    // phase 2: catches waiting to set off a ring
    float ring_cd = 0.0f;

    // FLOW px/s by SETTLE px out, whatever it started at: a = (v0^2 - FLOW^2) / 2*SETTLE.
    static constexpr float FLOW = 55.0f, SETTLE = 110.0f;
    static BulletSpawn settle(BulletSpawn b) {
        float v0 = sqrtf(b.vx * b.vx + b.vy * b.vy);
        b.min_speed = FLOW;
        b.accel = v0 > FLOW ? -(v0 * v0 - FLOW * FLOW) / (2.0f * SETTLE) : 0.0f;
        return b;
    }
    float glide_t() const { return ENRAGED ? 1.3f : 1.7f; }
    float perch_t() const { return ENRAGED ? 1.1f : 1.6f; }
public:
    Dingbat() : Enemy(320, 120, 420, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    bool        free_movement() const override { return true; }   // its glides at full speed: held back, it slid on through its perch
    const char* name()          const override { return "DINGBAT"; }
    float       fire_interval() const override { return 0.05f; }   // reflections and glide drops, as they come
    // The pose shows the moment it perches (the tell); the catch opens
    // CATCH_DELAY later, so a player can stop firing in time and shots
    // already in flight still land (the tester found they were caught,
    // making holding fire cost most of the damage).
    static constexpr float CATCH_DELAY = 0.35f;
    float       catch_radius()  const override { return (gliding || t < CATCH_DELAY) ? 0.0f : CATCH; }
    bool        alt_pose()      const override { return !gliding; }   // perched: its catching pose (the alt sheet)
    // The stare sheet: 0 cupped, 1 the flare (the stare, a step each); 2 guard
    // in (a step as it perches: the tell before the catch opens), 3 guard out
    // (a step as it takes off).
    float       flap_phase()    const override {
        int f = stare_anim >= 0.0f ? (stare_anim < 0.26f ? 0 : 1) : !gliding && t < 0.26f ? 2 : gliding && t < 0.26f ? 3 : -1;
        return f < 0 ? -1.0f : (f + 0.5f) / 4.0f;
    }
    void catch_shot(float bx, float by) override {
        if (nback < 32) back[nback++] = { bx, by };
        if (ENRAGED) rings_due++;
    }
    int move_facing() const override { return FACE_DOWN; }      // a flyer: always faces down (one drawn view)
    void update(float dt, float px, float py) override {
        px_ = px; py_ = py;
        t += dt; stare_t += dt;
        if (ring_cd > 0.0f) ring_cd -= dt;
        // The stare: perched only, its wingbeat played once; the rings
        // leave on its flare frame (frame 1, a quarter of the way in).
        if (!gliding && stare_anim < 0.0f && stare_t >= (ENRAGED ? 1.5f : 2.0f)) { stare_anim = 0.0f; stare_t = 0.0f; }
        if (stare_anim >= 0.0f) {
            float prev = stare_anim;
            stare_anim += dt;
            if (prev < STARE_ANIM * 0.5f && stare_anim >= STARE_ANIM * 0.5f) stare_due = true;   // on the flare
            if (stare_anim >= STARE_ANIM) stare_anim = -1.0f;
        }
        if (!gliding) {
            if (t >= perch_t() && stare_anim < 0.0f) {            // it finishes a stare before it glides
                x0 = x; y0 = y;
                do { x1 = 90.0f + ernd() * (ARENA_W - 180.0f); } while (fabsf(x1 - x) < 140.0f);
                y1 = 90.0f + ernd() * 90.0f;
                gliding = true; t = 0.0f; drop_t = 0.0f;
            }
            return;
        }
        drop_t += dt;
        float k = fminf(t / glide_t(), 1.0f), e = k * k * (3.0f - 2.0f * k);
        x = x0 + (x1 - x0) * e; y = y0 + (y1 - y0) * e;
        if (k >= 1.0f) { gliding = false; t = 0.0f; }
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        int n = 0;
        // Reflections: each caught shot sent straight back at the player
        // from where it was caught (two, a little apart, in phase 2).
        for (int i = 0; i < nback && n < 80; i++) {
            float a = aim_at(back[i].x, back[i].y, px, py);
            for (int k = 0; k < (ENRAGED ? 2 : 1); k++) {
                BulletSpawn b = settle(mk(a + (ENRAGED ? (k ? 0.12f : -0.12f) : 0.0f), 210.0f, 2.5f, 5.0f));
                b.from = true; b.ox = back[i].x; b.oy = back[i].y;
                b.flash_in = true;
                out[n++] = b;
            }
        }
        nback = 0;
        if (rings_due > 0 && ring_cd <= 0.0f) {                  // phase 2: a ring for a shot it caught
            rings_due--; ring_cd = RING_CD;
            if (rings_due > 5) rings_due = 5;                    // a burst of catches doesn't bank forever
            float turn = ernd() * TAU;
            for (int i = 0; i < 14; i++) out[n++] = settle(mk(turn + i * (TAU / 14), 140.0f, 3.0f, 5.0f));
        }
        if (stare_due) {
            // The stare: a ring from each eye, 30 round with three gaps of
            // two, spreading slowly (75 easing to 30) while it turns -- the
            // left eye's clockwise, the right eye's anticlockwise -- so where
            // they overlap, gaps drift past each other. Gone after STARE_LIFE.
            const int   N = 30;
            const float STARE_LIFE = 10.0f;
            stare_due = false;
            for (int eye = -1; eye <= 1; eye += 2) {
                float turn = ernd() * TAU;
                for (int i = 0; i < N; i++) {
                    if (i % 10 >= 8) continue;                   // three gaps, two shots wide
                    BulletSpawn b = settle(mk(turn + i * (TAU / N), 75.0f, 3.0f, 5.0f));
                    b.orbit_w = eye < 0 ? 0.35f : -0.35f;
                    b.life = STARE_LIFE;
                    b.from = true; b.ox = x + eye * 12.0f; b.oy = y - 8.0f;
                    out[n++] = b;
                }
            }
        }
        if (gliding && drop_t >= 0.35f) {                        // a 3-fan as it glides
            drop_t = 0.0f;
            float a = aim_at(x,y,px,py);
            for (int i = 0; i < 3; i++) out[n++] = settle(mk(a + (i - 1) * 0.22f, 165.0f, 2.5f, 5.0f));
        }
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int) override {
        if (frame != 2 || gliding) return 0;                     // a downstroke, perched
        // Feathers: 7 at the player, slowing from 160 to a 55 drift, each
        // curving -- left, right, left -- as it falls.
        float a = aim_at(x,y,px,py);
        for (int i = 0; i < 7; i++) {
            BulletSpawn b = settle(mk(a + (i - 3) * 0.2f, 160.0f, 2.5f, 5.0f));
            b.orbit_w = (i % 2 ? 0.25f : -0.25f);
            out[i] = b;
        }
        return 7;
    }
};

// The agropelter, the lumberjack's "widow-maker" (A Book of Creatures): "the
// villainous face of an ape on a sinewy little body, with incredibly
// powerful arms like organic whips"; it breaks off branches and flings them
// with "pinpoint accuracy", smashing or impaling -- Big Ole Kittleson lived
// only because the branch that hit him was rotten and crumbled. MEDIUM tier,
// 520 HP, bark bullets. BIG sheet. It never moves (the user's design).
// Whips (the user: whip-like patterns covering the screen, Touhou style):
//   each time an arm reaches furthest out (idle frames 1 and 3 of its 5,
//   0.52 s apart) it LASHES -- a long line of shots let out of that hand one after another while
//   the arm sweeps across the arena, each a little faster toward the tip and
//   curling as it flies, so the whole line cracks out as a curving whip arm
//   over the screen. Close to it the line is solid; out where the player is
//   its shots are ~25 px apart, to slip between.
// Branches: every BRANCH_EVERY s one flung end over end straight at the
//   player (pinpoint: aimed true, fast). Every third is ROTTEN and crumbles
//   in mid-air into a burst of splinters.
// Phase 2 (half HP): longer, wider lashes; its scream (idle frame 4, mouth
//   widest) sends a ring of 24; branches come two at a time.
// Eased after the user's F4 run of 2026-10-31 (21.4 hits/min, the most of
// any enemy): slower sticks, sparser lashes and scream. That made it worse
// (28.4 on 2026-11-01): every lash curls into a line of beads across the
// floor that has to be crossed, twice a loop. Now each lash has a gap where
// it crosses the player's spot, and its old speed back.
class Agropelter : public Enemy {
    static constexpr float LASH_T = 0.5f;
    static constexpr float AIM_K = 0.6f;     // how far along its sweep a lash crosses the player
    static constexpr float GAP_BEADS = 3.0f; // beads left out there: a lash is a line to cross, so it has a way through    // seconds to let a lash out -- inside the 0.52 s from frame 1 to frame 3, so one lash finishes before the next
    // Where each hand is on each idle frame, from the middle of the 60x44 frame
    // (drawn 2x): [frame][0 = its right hand, screen right; 1 = left][x, y].
    // Measured by art/enemies/anim/58_agropelter/build.py (it prints this table); re-measure when the sprite changes.
    static constexpr float HAND[5][2][2] = {
        {{33, -1}, {-35, 3}}, {{37, 9}, {-25, 3}}, {{33, 7}, {-37, 5}}, {{23, 11}, {-37, -3}}, {{29, 7}, {-37, 3}} };
    static constexpr float MOUTH_Y = -8.7f;  // its mouth, the same way (the scream frame)
    int   cur = 0;                           // the idle frame showing
    BulletSpawn from_hand(BulletSpawn b, int hand) const { b.from = true; b.ox = x + HAND[cur][hand][0]; b.oy = y + HAND[cur][hand][1]; return b; }
    float throw_t = 0.0f;
    int   thrown = 0;
    // The lash being let out: which arm, how far along, and its sweep.
    int   lash_side = 0;                     // -1 left, +1 right, 0 none
    float lash_t = 0.0f, lash_a0 = 0.0f, lash_due = 0.0f;
    int   lash_n = 0, lash_done = 0;

    static BulletSpawn branch(float a, bool rotten) {
        BulletSpawn b = mk(a, rotten ? 150.0f : 200.0f, 3.0f, 5.0f);
        b.half_len = 14.0f;                                  // a stick, spinning end over end
        b.ang = ernd() * PI; b.spin = 7.0f;
        if (rotten) {
            b.shed_first = 0.75f; b.shed_times = 1; b.shed_dies = true;
            b.shed_n = 8; b.shed_spread = TAU * 7.0f / 8.0f; b.shed_speed = 120.0f;
        }
        return b;
    }
    float sweep() const { return ENRAGED ? 2.8f : 2.4f; }
public:
    Agropelter() : Enemy(320, 120, 520, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "AGROPELTER"; }
    int         move_facing()   const override { return FACE_DOWN; }   // one drawn view
    float       fire_interval() const override { return 0.016f; }  // the lash, shot by shot
    void update(float dt, float, float) override {
        throw_t += dt;
        if (lash_side) lash_t += dt;
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        int n = 0;
        if (lash_side) {
            // Let out the shots the lash owes by now: shot i leaves at
            // i/lash_n through LASH_T, aimed along the sweep, faster toward
            // the tip, curling the way the arm swings.
            int owed = (int)(fminf(lash_t / LASH_T, 1.0f) * lash_n);
            for (; lash_done < owed && n < 60; lash_done++) {
                float k = lash_done / (float)(lash_n - 1);
                // The gap: GAP_BEADS left out where the lash crosses where the
                // player stood as it began (k = AIM_K) -- the way through.
                if (fabsf(k - AIM_K) * (lash_n - 1) < GAP_BEADS * 0.5f) continue;
                float ang = lash_a0 + lash_side * k * sweep();
                BulletSpawn b = mk(ang, 140.0f + 100.0f * k, 3.0f, 5.0f);
                b.orbit_w = lash_side * 0.3f;
                out[n++] = from_hand(b, lash_side > 0 ? 0 : 1);   // off the lashing hand, wherever the wave has it
            }
            if (lash_done >= lash_n) lash_side = 0;
        }
        if (throw_t >= 2.3f) {
            throw_t = 0.0f;
            int hand = px >= x ? 0 : 1;                          // flung by the hand on the player's side
            float a = aim_at(x + HAND[cur][hand][0], y + HAND[cur][hand][1], px, py);
            bool rotten = (++thrown % 3) == 0;
            if (!ENRAGED) out[n++] = from_hand(branch(a, rotten), hand);
            else { out[n++] = from_hand(branch(a - 0.12f, rotten), hand); out[n++] = from_hand(branch(a + 0.12f, false), hand); }
        }
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int) override {
        cur = frame;
        if (frame == 1 || frame == 3) {
            // An arm at full reach (frame 1 its right, 3 its left): start a
            // lash, sweeping from out wide on its side across past the player.
            lash_side = frame == 1 ? 1 : -1;
            int hand = lash_side > 0 ? 0 : 1;
            lash_a0 = aim_at(x + HAND[cur][hand][0], y + HAND[cur][hand][1], px, py) - lash_side * sweep() * AIM_K;
            lash_t = 0.0f; lash_done = 0;
            lash_n = ENRAGED ? 28 : 22;
            return 0;
        }
        if (frame == 4 && ENRAGED) {                             // the scream, out of its mouth
            float turn = ernd() * TAU;
            for (int i = 0; i < 18; i++) { out[i] = mk(turn + i * (TAU / 18), 100.0f, 3.0f, 5.0f); out[i].from = true; out[i].ox = x; out[i].oy = y + MOUTH_Y; }
            return 18;
        }
        return 0;
    }
};

// The tripodero of the California chaparral (A Book of Creatures): a small
// strong body on "two telescopic legs" that "can be collapsed or extended at
// will", a face that is "all nose" and a cheek pouch of clay slugs; from up
// high it "sights down its snout and fires a clay slug" with "perfect aim".
// MEDIUM tier, 540 HP, clay-red bullets.
// Phase 1 -- standing tall, sighting:
//   Slug  -- on its fire frame (idle frame 1: legs at full height, a slug
//            off the snout) a heavy fast slug LED at the player: aimed where
//            they're going, from how they're moving -- keep straight and it
//            meets you; change course and it misses.
//            Three of them: the led one and one either side of it, so the
//            step that dodges it has to be a real one.
//   Pouch -- with each slug, two fans of clay pellets aimed where the player
//            is now -- 7, and 6 slower in their gaps -- so the two together
//            close off staying put and running straight.
//   Spit  -- and between slugs (idle frame 3) a spray of 9 pellets, spread
//            loose, slowing as they come. (Phase 1 made harder by the user.)
// Phase 2 (below 40% HP -- phase 1 holds until then, the user's call) -- it dances round on its legs
//   (59_tripodero_dance, front view: 0 on its right stilt, the left swung
//   out; 1 planted wide; 2 the mirror; 3 planted). Its body moves the way
//   the art does (the user): while a stilt swings it stands on the other --
//   no gliding, no bobbing up -- and when the foot PLANTS the body shifts a
//   STRIDE toward it, in two quick hops, so it steps left, right, left...
//   Each stride leans toward a target drifting round the top of the arena,
//   so the steps carry it about; each time a foot plants it fires a led
//   slug and a ring of 12.
class Tripodero : public Enemy {
#define DANCING (hp < max_hp * phase2_at())   // its own phase line (phase2_at): phase 1 runs down to 40%
    static constexpr float SLUG_SPEED = 300.0f;
    static constexpr float STEP_T = 0.26f;   // one pose of the dance (STEP_MS): step out, plant, step, plant
    float lastpx = 320.0f, lastpy = 400.0f, pvx = 0.0f, pvy = 0.0f;
    float dance = 0.0f, home = 320.0f;
    int   dance_frame = -1;
    bool  planted = false;
    // The dance's strides: the swung foot's reach on screen (its front-view
    // frames step the stilts ~14 art px out, drawn 2x), taken in two hops a
    // HOP_T apart; how hard each leans toward the drifting target; and how
    // far in from the side walls it stays (its widest pose reaches 40 px
    // from its middle).
    static constexpr float STRIDE = 28.0f, HOP_T = 0.065f, LEAN = 0.5f, LEAN_MAX = 20.0f, SIDE = 44.0f;
    float hop_left = 0.0f, hop_t = -1.0f;    // the second hop still owed, and when

    // Where to aim for a shot at `speed` to meet the player if they keep
    // going as they are: solve |p + v t - e| = speed t, take the first t.
    float lead(float px, float py, float speed) const {
        float dx = px - x, dy = py - y;
        float a = pvx * pvx + pvy * pvy - speed * speed;
        float b = 2.0f * (dx * pvx + dy * pvy), c = dx * dx + dy * dy;
        float t = -1.0f;
        if (fabsf(a) > 1e-3f) {
            float disc = b * b - 4.0f * a * c;
            if (disc >= 0.0f) {
                float s = sqrtf(disc), t1 = (-b - s) / (2.0f * a), t2 = (-b + s) / (2.0f * a);
                t = (t1 > 0.0f && (t1 < t2 || t2 <= 0.0f)) ? t1 : t2;
            }
        }
        if (t <= 0.0f || t > 3.0f) return aim_at(x, y, px, py);
        return aim_at(x, y, px + pvx * t, py + pvy * t);
    }
    BulletSpawn slug(float px, float py) const { return mk(lead(px, py, SLUG_SPEED), SLUG_SPEED, 4.5f, 5.0f); }
public:
    float phase2_at() const override { return 0.4f; }
    Tripodero() : Enemy(320, 125, 540, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "TRIPODERO"; }
    int         breath_frame()  const override { return 1; }       // legs at full height, slug off the snout
    bool        four_views()    const override { return true; }
    // Dancing it faces the player straight on: the dance's steps are drawn as
    // steps to the screen's left and right in the front view.
    int         move_facing()   const override { return DANCING ? FACE_DOWN : -1; }
    float       fire_interval() const override { return 0.05f; }   // the planted-foot shots
    // Its steps are quick hops (two a stride): the battle's movement rule
    // would smear them into a slide, so it keeps its own pace.
    bool        free_movement() const override { return true; }
    float flap_phase() const override { return DANCING ? fmodf(dance / (STEP_T * 4.0f), 1.0f) : -1.0f; }
    void update(float dt, float px, float py) override {
        if (dt > 0.0f) {                                        // the player's motion, smoothed, for the lead
            pvx += ((px - lastpx) / dt - pvx) * fminf(1.0f, dt * 8.0f);
            pvy += ((py - lastpy) / dt - pvy) * fminf(1.0f, dt * 8.0f);
        }
        lastpx = px; lastpy = py;
        if (!DANCING) return;
        // The dance, as drawn: frames 0 and 2 it stands on one stilt while the
        // other swings out (the body stays put); at the start of 1 and 3 the
        // swung foot plants -- the left on 1, the right on 3 -- and the body
        // shifts a stride toward it, in two quick hops (NES steps, not a
        // slide), leaning toward a target drifting round the top.
        dance += dt;
        int f = (int)(dance / STEP_T) % 4;
        home = 320.0f + 180.0f * sinf(dance * 0.35f);
        y = 125.0f;                                             // on the ground: no bob
        if (hop_t >= 0.0f && (hop_t += dt) >= HOP_T) { x += hop_left; hop_left = 0.0f; hop_t = -1.0f; }
        if ((f == 1 || f == 3) && f != dance_frame) {
            planted = true;
            float lean = fminf(fmaxf((home - x) * LEAN, -LEAN_MAX), LEAN_MAX);
            float to = (f == 1 ? -STRIDE : STRIDE) + lean;      // toward the planted foot
            to = fminf(fmaxf(x + to, SIDE), ARENA_W - SIDE) - x;
            x += to * 0.5f; hop_left = to * 0.5f; hop_t = 0.0f;  // the first hop now, the second HOP_T on
        }
        dance_frame = f;
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        if (!planted) return 0;
        planted = false;
        int n = 0;
        out[n++] = slug(px, py);
        float turn = ernd() * TAU;
        for (int i = 0; i < 12; i++) out[n++] = mk(turn + i * (TAU / 12), 120.0f, 3.0f, 5.0f);
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        if (DANCING) return 0;                                  // dancing: it fires as its feet plant
        int n = 0;
        float l = lead(px, py, SLUG_SPEED);
        for (int i = -1; i <= 1; i++) out[n++] = mk(l + i * 0.16f, SLUG_SPEED, 4.5f, 5.0f);   // the led slug, flanked
        float a = aim_at(x,y,px,py);
        for (int i = 0; i < 7; i++) out[n++] = mk(a + (i - 3) * 0.2f, 165.0f, 3.0f, 5.0f);
        for (int i = 0; i < 6; i++) out[n++] = mk(a + (i - 2.5f) * 0.2f, 125.0f, 3.0f, 5.0f);   // slower, in the gaps
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int) override {
        if (DANCING || frame != 3) return 0;                     // between slugs (idle frame 3, the pouch): a loose spray of clay
        float a = aim_at(x,y,px,py);
        for (int i = 0; i < 9; i++) {
            BulletSpawn b = mk(a + (ernd() * 2.0f - 1.0f) * 0.6f, 150.0f + ernd() * 50.0f, 3.0f, 5.0f);
            b.accel = -60.0f; b.min_speed = 90.0f;
            out[i] = b;
        }
        return 9;
    }
};
#undef DANCING

// The rumptifusel (A Book of Creatures): big and vicious, flat and "very
// flexible", in "a fine pelt not unlike mink"; it drapes itself over a stump
// "looking for all the world like an abandoned expensive fur coat", and when
// a "greedy tenderfoot" comes close it engulfs them -- "tiny sucking pores"
// on its underside drain them off their bones. MEDIUM tier, 560 HP, fur-brown
// bullets. BIG sheet. It lies where it is and never moves (the user: no
// chasing), and every shot forms at its STOMACH (the user) -- the purple
// belly it bares when it rears.
// It's meant to be a DENSE fight (the user), both phases.
// Phase 1:
//   Pore sheet -- each time it rears its hood and bares its pocked belly
//                 (idle frame 2) it throws SHEETS at the player: each a
//                 tight ball at its stomach that blooms (BLOOM_T s) into a
//                 hex lattice of 24 small shots -- its pores -- flying as one
//                 like a coat flung over you, the holes between them just
//                 wide enough to slip through (the user: traversable).
//                 Three at a time, fanned, with a spray of 7 from its
//                 pores. (A fourth on the settle frame made it too hard --
//                 the user.) It throws them however close the player
//                 stands: held back at point-blank, the spot under its
//                 belly was safe all phase (the bot stood there unhit);
//                 the belly bared for two frames first is the warning.
// Phase 2 (half HP): it throws FIVE sheets at a time, fanned across most of
//   the screen; and its pores SUCK: every 2 s a ring of 20 flies out of its
//   stomach to a different reach each time -- anywhere from just past its
//   body to the whole screen -- stops, and collapses back into it.
// Eased after the user's F4 run of 2026-10-31 (10.1 hits/min, MEDIUM):
// sheets fanned a little wider, a spray of 7, not 10.
class Rumptifusel : public Enemy {
    static constexpr float BLOOM_T = 0.8f;
    float suck_t = 0.0f;
    // Its shots' colours (the user): the big pore sheets the dark purple of
    // its belly; every other shot -- the spray, the suck ring -- the light
    // purple of the spores on it (its ENEMY_BULLET_RGB row) and poisonous.
    static constexpr int SHEET_RGB = 0x664B95;   // (102, 75, 149)

    // Its stomach: the middle of the purple belly on the reared frame (art
    // px 27.9, 36.2 of the 56x44 sheet, drawn 2x about its middle; measured
    // by art/enemies/anim/60_rumptifusel/build.py).
    void belly(float* bx, float* by) const { *bx = x + 0.9f; *by = y + 29.3f; }

    // A coat of shots: a hex lattice (rows 4-5-6-5-4, 24 shots), 26 px
    // apart, drifting at 75 -- slow and open enough to thread at a crouch
    // (the tester: at 24 px and 110 the holes' channels needed walk speed to
    // ride) -- a ball at its stomach blooming into the lattice, all flying
    // along `a`.
    int sheet(float a, BulletSpawn out[]) const {
        static const int ROW[5] = { 4, 5, 6, 5, 4 };
        float sx[24], sy[24], bx, by;                            // shape_shots: +x along the throw, +y across it
        int m = 0;
        for (int r = 0; r < 5; r++)
            for (int i = 0; i < ROW[r]; i++) { sx[m] = (r - 2) * 22.5f; sy[m++] = (i - (ROW[r] - 1) * 0.5f) * 26.0f; }
        belly(&bx, &by);
        int n = shape_shots(bx, by, a, 75.0f, 1e-4f, BLOOM_T, sx, sy, m, out);   // (1e-4: no turning, but still one formation)
        for (int k = 0; k < n; k++) out[k].color = SHEET_RGB;   // the big clusters: its belly's dark purple (the user)
        return n;
    }
public:
    Rumptifusel() : Enemy(320, 130, 560, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()           const override { return "RUMPTIFUSEL"; }
    int         breath_frame()   const override { return 2; }     // hood reared, belly bared
    float       fire_interval()  const override { return 0.05f; } // the suck ring on its own clock
    void update(float dt, float, float) override { if (ENRAGED) suck_t += dt; }
    int fire(float, float, BulletSpawn out[], int) override {
        if (suck_t < 2.0f) return 0;
        suck_t = 0.0f;
        // The pores suck: a ring out to a reach picked fresh each time --
        // from just past its body (70 px) to the whole screen (460 px) --
        // where it stops and collapses back in: decelerating so it stops
        // exactly there, v^2 / 2R.
        float reach = 70.0f + ernd() * 390.0f;
        float turn = ernd() * TAU;
        float bx, by;
        belly(&bx, &by);
        for (int i = 0; i < 20; i++) {
            BulletSpawn b = mk(turn + i * (TAU / 20), 170.0f, 3.0f, 5.0f);
            b.from = true; b.ox = bx; b.oy = by;
            b.accel = -(170.0f * 170.0f) / (2.0f * reach); b.max_speed = 170.0f;
            b.poison = true;                                  // the spores: light purple (its table colour), poisonous (the user)
            out[i] = b;
        }
        return 20;
    }
    int breaths = 0;
    int breathe(float px, float py, BulletSpawn out[], int) override {
        if (++breaths % 3 == 0) return 0;   // its loop 1.3 s, was 1.95 (one frame rate, the user 2026-11-18): two in three, a breath every 1.95 s still
        float bx, by;
        belly(&bx, &by);
        float a = aim_at(bx, by, px, py);
        int n = 0;
        int fan = ENRAGED ? 2 : 1;                                   // five in phase 2, three in phase 1, fanned
        for (int k = -fan; k <= fan; k++) n += sheet(a + k * 0.56f, out + n);
        for (int i = 0; i < 7; i++) {                           // a spray from its pores
            BulletSpawn b = mk(a + (ernd() * 2.0f - 1.0f) * 0.8f, 140.0f + ernd() * 60.0f, 2.0f, 5.0f);
            b.from = true; b.ox = bx; b.oy = by;
            b.poison = true;                                  // spores: poisonous (the user)
            out[n++] = b;
        }
        return n;
    }
};

// The trollgadda, Sweden's troll pike (A Book of Creatures): in Lake Bolmen
// one "is as long as the lake is wide, and can barely move", "a willow shrub
// grows on its head and neck". MEDIUM tier (a DENSE one, the user's call),
// 500 HP, moss green bullets. Side view only (the left mirrored).
// Redone (the user, 2026-11-06): "it simply swims around near the top shaking
// its tree more and more aggressively as its hp depletes releasing more and
// more" -- LEAVES ONLY (the bells and the roof-tile scales are gone).
//   Swim   -- a wandering swim round the top of the arena: it steers, curving,
//             toward one spot after another, never leaving the screen.
//   Leaves -- all fight long they drift down out of its tree, fanning out and
//             swaying as they fall -- a light shedding at full health, more
//             and more, wider and faster as it is hurt, a storm near death
//             (every shed ramps smoothly with the damage taken).
//   Shake  -- once the tree is shaken hard (below 2/3 HP) each violent shake
//             FLINGS a flurry of leaves at the player, more and more often,
//             bigger as it thrashes: the falling rain to weave through, the
//             flung fan to sidestep.
// The shake sheet (70_trollgadda_shake, the flap sheet, always on) shows how
// hard: swaying, shaken hard, thrashing -- by its HP thirds.
class Trollgadda : public Enemy {
    // Its 52x40 frame drawn 2x reaches 52 px to the sides and 40 up and down
    // from its middle: it swims inside these.
    static constexpr float MIN_X = 56.0f, MAX_X = ARENA_W - 56.0f, MIN_Y = ARENA_TOP + 44.0f, MAX_Y = 205.0f;
    float t = 0.0f, leaf_t = 0.0f, fling_t = 0.0f;
    float heading = 0.0f, tx = 320.0f, ty = 120.0f, vx = 0.0f, vy = 0.0f;

    float hurt() const { return fminf(fmaxf(1.0f - hp / max_hp, 0.0f), 1.0f); }   // 0 at full health .. 1 near death
    int   band() const { return hp > max_hp * (2.0f / 3.0f) ? 0 : hp > max_hp / 3.0f ? 1 : 2; }
    void  new_target() {
        for (int k = 0; k < 8; k++) {                  // somewhere else round the top, far enough to swim to
            tx = MIN_X + ernd() * (MAX_X - MIN_X); ty = MIN_Y + ernd() * (MAX_Y - MIN_Y);
            if (hypotf(tx - x, ty - y) > 140.0f) break;
        }
    }
public:
    Trollgadda() : Enemy(320, 120, 500, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) { new_target(); heading = aim_at(x, y, tx, ty); }
    const char* name()          const override { return "TROLLGADDA"; }
    float       fire_interval() const override { return 0.05f; }   // the leaves on their own clocks
    // The shake sheet, always: 0-3 swaying (260 ms a pose), 4-7 shaken hard
    // (200 ms), 8-11 thrashing (130 ms), by its HP thirds.
    float flap_phase() const override {
        int b = band(), f = b * 4 + (int)(t / 0.26f) % 4;   // 260 ms a pose: harder shaking shown by the band's poses, not speed
        return (f + 0.5f) / 12.0f;
    }
    int   move_facing() const override { return vx >= 0.0f ? FACE_RIGHT : FACE_LEFT; }   // side view only
    void update(float dt, float, float) override {
        t += dt; leaf_t += dt; fling_t += dt;
        // The swim: it turns toward its spot (a fish's curve, not a pivot),
        // a little quicker as it is hurt.
        if (hypotf(tx - x, ty - y) < 30.0f) new_target();
        float want = aim_at(x, y, tx, ty), turn = remainderf(want - heading, TAU);
        float rate = 1.4f * dt;
        heading += fminf(fmaxf(turn, -rate), rate);
        float speed = 70.0f + 40.0f * hurt();
        vx = cosf(heading) * speed; vy = sinf(heading) * speed;
        x = fminf(fmaxf(x + vx * dt, MIN_X), MAX_X);
        y = fminf(fmaxf(y + vy * dt, MIN_Y), MAX_Y);
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        float d = hurt();
        // Leaves from across the canopy, down and fanning out, swaying --
        // a leaf every 0.16 s at full health down to every 0.03 s near death.
        float every = 0.16f * powf(0.03f / 0.16f, d), spread = 0.45f + 0.5f * d;
        while (leaf_t >= every && n < 12 && n < max) {
            leaf_t -= every;
            BulletSpawn b = mk(PI / 2 + (ernd() * 2.0f - 1.0f) * spread, 60.0f + 25.0f * d + ernd() * 30.0f, 2.5f, 5.0f);
            b.zig = 0.35f; b.zig_every = 0.45f;                  // swaying
            b.from = true; b.ox = x + (ernd() * 2.0f - 1.0f) * 70.0f; b.oy = y - 24.0f + ernd() * 20.0f;
            out[n++] = b;
        }
        // Shaken hard, then thrashing: a flurry of leaves flung at the
        // player -- every 1.6 s down to 0.7 s, 7 leaves up to 13. Not from
        // right by them.
        if (band() > 0) {
            float k = (d - 1.0f / 3.0f) * 1.5f;                // 0 .. 1 over the last two thirds
            float fe = 1.6f - 0.9f * k;
            if (fling_t >= fe) {
                fling_t = 0.0f;
                int m = 7 + (int)(6.0f * k + 0.5f);
                if (hypotf(px - x, py - y) >= 90.0f && n + m <= max) {
                    float a = aim_at(x, y - 20.0f, px, py);
                    for (int i = 0; i < m; i++) {
                        BulletSpawn b = mk(a + (i - (m - 1) * 0.5f) * 0.13f + (ernd() - 0.5f) * 0.06f,
                                           150.0f + ernd() * 40.0f, 2.5f, 5.0f);
                        b.zig = 0.2f; b.zig_every = 0.3f;        // still a leaf: it flutters
                        b.from = true; b.ox = x; b.oy = y - 20.0f;
                        out[n++] = b;
                    }
                }
            }
        }
        return n;
    }
};

// The namungumi of Lake Malawi (A Book of Creatures): for all its "whale"
// name it "has four limbs", webbing between them, prominent tusks, and its
// "whole body is covered in a complex grid pattern"; villagers cut meat from
// it painlessly and "the wounds healed immediately". MEDIUM tier, 520 HP,
// pale vein-blue bullets. BIG sheet. It lies where it is.
// Phase 1:
//   The net  -- Touhou-laser style (the user): a bright beam shoots out of its
//               glowing EYE both ways at once -- harmless while it shoots
//               out (the warning), then it HURTS to touch while it holds,
//               charged, and as it starts to fade -- and dissipates as a
//               dashed line of shots appears all along it, splitting off to
//               both sides of the line. The beams SWEEP round clockwise, each
//               turned one SWEEP step on from the last, so the next one can be
//               read coming (the user: predictable). Crossing beams leave a
//               moving net of cells; the dash gaps are the way through.
//   The eye  -- when its eye glows brightest (idle frame 2) a ring of 12
//               light-nodes, and 3 aimed at the player.
// Phase 2 (half HP): the beams come quicker, the eye's ring is 18, and it
//   HEALS -- left alone for a moment, its wounds close (REGEN HP/s).
// Eased after the user's F4 run of 2026-10-31 (14.4 hits/min, 22 in phase
// 2): beams less often, a thinner, slower breath.
class Namungumi : public Enemy {
    static constexpr float REGEN = 6.0f, REGEN_AFTER = 1.2f;
    static constexpr float GROW_T = 0.4f;        // a beam shoots out of the eye this long...
    static constexpr float HOLD_T = 0.35f;       // ...holds, charged and hurting, this long -- then the shots appear along it
    static constexpr float SWEEP = 0.6f;         // rad each beam turns on from the last: a steady clockwise sweep
    static constexpr float FADE_T = 0.32f;       // ...and the beam dissipates over this long as they do
    static constexpr float STEP = 16.0f;         // px between a line's shots
    static constexpr float REACH = 760.0f;       // a beam's length each way: past the far corner
    static constexpr float FLASH_T = 0.3f, WHITE_T = 0.2f;   // the warning (the user): before a beam leaves, its eye flashes this long, then holds pure white this long
    static constexpr float HOME_X = 320.0f, WALK_SPEED = 14.0f, WALK_REACH = 16.0f;   // it shuffles sideways on its stepping frames (the user): px/s, and how far from where it stands
    static constexpr int   WALK_FROM = 5;        // idle frames 5-7 are its steps (art/enemies/anim/71_namungumi/build.py)
    float beam_t = 0.0f, last_ang = 0.0f, quiet = 0.0f, last_hp = 520.0f;
    float px_ = 320.0f, py_ = 400.0f;
    int   cur = 0;                               // the idle frame showing
    float walk = 1.0f;                           // which way this loop's steps take it: the other way the next
    struct Beam { bool on = false, fired = false; float t = 0.0f, ox = 0.0f, oy = 0.0f, ang = 0.0f; int phase = 0; };
    Beam beams[2];

    float every() const { return ENRAGED ? 1.05f : 1.5f; }
    static bool dash(int k, int phase) { return (k + phase) % 8 < 4; }   // 4 on, 4 off: 64 px gaps
    // Its eye, on the sprite (one front view, 52x40 drawn 2x), from the middle
    // on screen, for each idle frame -- measured by art/enemies/anim/71_namungumi/build.py.
    // A beam is drawn (the beam sheet) on idle frame 0's body, so beams leave from frame 0's eye.
    static constexpr float PUPIL_X[8] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.0f, -1.0f};
    static constexpr float PUPIL_Y[8] = {-4.0f, -8.0f, -11.0f, -9.0f, -6.0f, -6.0f, -10.0f, -6.0f};
    void eye(float& ex, float& ey) const { ex = x + PUPIL_X[0]; ey = y + PUPIL_Y[0]; }
    // How far the beam has shot out: fast, then slowing (ease-out).
    static float grown(const Beam& b) { float k = fminf(b.t / GROW_T, 1.0f); return 1.0f - (1.0f - k) * (1.0f - k); }
    static TeleLine line(const Beam& b, int dir) {
        float k = grown(b) * REACH * dir;
        TeleLine L{ b.ox, b.oy, b.ox + cosf(b.ang) * k, b.oy + sinf(b.ang) * k };
        L.stage = b.t < GROW_T ? 0 : b.t < GROW_T + HOLD_T ? 1 : 2;
        L.fade = L.stage == 2 ? fminf((b.t - GROW_T - HOLD_T) / FADE_T, 1.0f) : 0.0f;
        // Harmless shooting out; it hurts charged, and for the first
        // third of its fade.
        L.hurt_w = (L.stage == 1 || (L.stage == 2 && L.fade < 0.33f)) ? 4.0f : 0.0f;
        return L;
    }
public:
    Namungumi() : Enemy(320, 120, 520, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "NAMUNGUMI"; }
    int         breath_frame()  const override { return 2; }       // its crest at its highest
    float       fire_interval() const override { return 0.05f; }   // the beams, when they're ready
    int         move_facing()   const override { return FACE_DOWN; }   // one drawn view
    // The beam sheet (the user: the laser obvious on the sprite, and which way
    // it goes): 8 angles of the beam's line, k = the nearest eighth of a half
    // turn. Frame 2k the CHARGE (the eye white, the line dashed across its body
    // along the coming beam): blinking, then held, in the warning; frame 2k+1
    // the FIRE (solid, recoiling) while a beam shoots out and holds.
    static int octant(float ang) { int k = (int)lroundf(fmodf(ang + PI, PI) / (PI / 8.0f)); return k % 8; }
    float flap_phase() const override {
        int f = -1;
        for (const Beam& b : beams) if (b.on && b.t < GROW_T + HOLD_T) f = octant(b.ang) * 2 + 1;
        if (f < 0) {
            float left = every() - beam_t;                          // s until the next beam leaves
            int next = octant(fmodf(last_ang + SWEEP, PI)) * 2;
            if (left <= WHITE_T) f = next;
            else if (left <= WHITE_T + FLASH_T && fmodf(left, 0.1f) < 0.05f) f = next;
        }
        return f < 0 ? -1.0f : (f + 0.5f) / 16.0f;
    }
    int on_idle_frame(int frame, float, float, BulletSpawn[], int) override {
        if (frame == WALK_FROM && cur != frame) walk = -walk;       // each loop's steps go the other way
        cur = frame;
        return 0;
    }
    int telegraphs(TeleLine out[], int) const override {
        int n = 0;
        for (const Beam& b : beams)
            if (b.on) { out[n++] = line(b, 1); out[n++] = line(b, -1); }   // both ways from the eye
        return n;
    }
    void update(float dt, float px, float py) override {
        px_ = px; py_ = py;
        if (cur >= WALK_FROM) x = fminf(fmaxf(x + walk * WALK_SPEED * dt, HOME_X - WALK_REACH), HOME_X + WALK_REACH);   // a shuffle, in step with its feet
        beam_t += dt;
        for (Beam& b : beams) if (b.on) { b.t += dt; eye(b.ox, b.oy); }   // a live beam stays on the eye as it shuffles (the user)
        // Its wounds heal: once it's gone REGEN_AFTER s without being hurt.
        if (hp < last_hp) quiet = 0.0f; else quiet += dt;
        if (ENRAGED && quiet >= REGEN_AFTER && hp > 0.0f) hp = fminf(hp + REGEN * max_hp / 520.0f * dt, max_hp * 0.5f - 1.0f);   // REGEN at its base 520 HP, scaled with its tier's   // never back into phase 1
        last_hp = hp;
    }
    int fire(float, float, BulletSpawn out[], int) override {
        int n = 0;
        if (beam_t >= every()) {
            for (Beam& b : beams) if (!b.on) {
                beam_t = 0.0f;
                b = Beam(); b.on = true;
                eye(b.ox, b.oy);
                b.ang = last_ang = fmodf(last_ang + SWEEP, PI);   // one step on, clockwise: predictable
                b.phase = (int)(ernd() * 8);
                break;
            }
        }
        for (Beam& b : beams) {
            if (b.on && b.t >= GROW_T + HOLD_T + FADE_T) b.on = false;   // the beam's gone
            if (!b.on || b.fired || b.t < GROW_T + HOLD_T) continue;
            b.fired = true;
            // Shots all along it, both ways from the eye -- dashed -- each
            // splitting into a pair sliding off either side of the line.
            float ux = cosf(b.ang), uy = sinf(b.ang), nx = -uy, ny = ux;
            int K = (int)(REACH / STEP);
            for (int k = -K; k <= K && n < 220; k++) {
                if (!dash(k + 64, b.phase)) continue;
                float sx = b.ox + ux * k * STEP, sy = b.oy + uy * k * STEP;
                if (sx < 0.0f || sx > ARENA_W || sy < ARENA_TOP || sy > ARENA_H) continue;
                for (int side = -1; side <= 1; side += 2) {
                    BulletSpawn s2 = mk(atan2f(ny * side, nx * side), 60.0f, 3.0f, 5.0f);
                    s2.from = true; s2.ox = sx; s2.oy = sy;
                    out[n++] = s2;
                }
            }
        }
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        int N = ENRAGED ? 14 : 10, n = 0;
        float turn = ernd() * TAU;
        for (int i = 0; i < N; i++) out[n++] = mk(turn + i * (TAU / N), 110.0f, 3.0f, 5.0f);
        float a = aim_at(x,y,px,py);
        for (int i = -1; i <= 1; i++) out[n++] = mk(a + i * 0.18f, 165.0f, 2.5f, 5.0f);
        return n;
    }
};

// The mahwot of the Meuse (A Book of Creatures): a lizard-like amphibious
// monster the size of a calf that "runs back and forth along the riverbed"
// between Revin and Liege, rarely leaving the water, and "pulls in and
// devours children who play too close" -- a bogey to keep them from the
// river. Drawn as a swimming mini-Godzilla. MEDIUM tier, 540 HP, river-green
// bullets. BIG sheet, drawn from the side only (the user): it swims left and
// right, and breathes facing left or right.
// Always swimming fast (the user): it RUNS the arena back and forth along a
// lane near the top, weaving in an S, leaving a WAKE of shots behind it that
// spread slowly as it passes. At each end it turns, rears, and ROARS --
// ATOMIC BREATH: ONE laser from its mouth at where the player is (harmless as
// it shoots out, the warning; it hurts while it holds), with a burst of 12
// as it lets go -- and as the beam fades it starts slowly closing its jaws
// (the close sheet), staying where it is COOL_T s more before it runs
// again: the opening to hit it (the user: "always fires just 1 laser
// toward the player, cooldown after laser fire for player to hit damage").
// Phase 2 (half HP): it runs faster and its wake is thicker; still one beam.
// It runs at its own pace (free_movement): the battle's movement rule had
// held its runs to a crawl (the user: "the speed at which it moved before
// was better").
class Mahwot : public Enemy {
    static constexpr float GROW_T = 0.35f, HOLD_T = 0.4f, FADE_T = 0.3f;
    static constexpr float COOL_T = 1.2f;    // still reared after the beam has gone: the opening
    static constexpr float BREATH_T = GROW_T + HOLD_T + FADE_T;
    static constexpr float CLOSE_AT = GROW_T + HOLD_T;   // the beam starts to fade: the jaws start to close
    // ...shut in 3/4 of the time to the end of the cooldown (the user: ~25%
    // quicker than closing all the way through it): 1.125 s, ~280 ms a pose.
    static constexpr float CLOSE_T = 0.75f * (BREATH_T + COOL_T - CLOSE_AT);
    static constexpr float LANE_L = 70.0f, LANE_R = ARENA_W - 70.0f;
    float dir = 1.0f;                        // which way it's running
    float swim = 0.0f, wake_t = 0.0f;
    float roar = -1.0f;                      // seconds into the roar at a turn (-1 = running)
    float aim = 0.0f, mx = 0.0f, my = 0.0f;  // the breath's aim, and its mouth
    bool  burst = false;

    float speed() const { return ENRAGED ? 420.0f : 340.0f; }
    TeleLine beam(float a) const {
        float k = fminf(roar / GROW_T, 1.0f); k = 1.0f - (1.0f - k) * (1.0f - k);
        float reach = 800.0f * k;
        TeleLine L{ mx, my, mx + cosf(a) * reach, my + sinf(a) * reach };
        L.stage = roar < GROW_T ? 0 : roar < GROW_T + HOLD_T ? 1 : 2;
        L.fade = L.stage == 2 ? fminf((roar - GROW_T - HOLD_T) / FADE_T, 1.0f) : 0.0f;
        L.hurt_w = (L.stage == 1 || (L.stage == 2 && L.fade < 0.33f)) ? 5.0f : 0.0f;
        return L;
    }
public:
    Mahwot() : Enemy(LANE_L, 130, 540, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "MAHWOT"; }
    float       fire_interval() const override { return 0.05f; }   // wake and burst on their own clocks
    bool        free_movement() const override { return true; }    // its runs at full pace (the user)
    int roar_facing = FACE_RIGHT;            // the way it faces through a roar, left or right -- locked with
                                             // the beam, so the open mouth stays on it however the player moves
    int move_facing() const override { return roar < 0.0f ? (dir > 0.0f ? FACE_RIGHT : FACE_LEFT) : roar_facing; }
    bool alt_pose() const override { return roar >= 0.0f && roar < CLOSE_AT; }   // roaring: its breath pose (72_mahwot_roar)
    // Its jaws closing (72_mahwot_close, the flap sheet: wide, half, nearly
    // shut, resting), from the moment the beam starts to dissipate, over
    // CLOSE_T -- CLOSE_T / 4 a pose -- then holding shut, resting, through
    // the rest of the cooldown until it swims (the user). Facing the way it
    // breathed.
    float flap_phase() const override {
        if (roar < CLOSE_AT) return -1.0f;
        return (fminf((roar - CLOSE_AT) / 0.26f, 3.0f) + 0.5f) / 4.0f;   // shutting a pose a beat (260 ms), then shut
    }
    int telegraphs(TeleLine out[], int) const override {
        if (roar < 0.0f || roar >= BREATH_T) return 0;      // the one beam; gone in the cooldown
        out[0] = beam(aim);
        return 1;
    }
    void update(float dt, float px, float py) override {
        if (roar >= 0.0f) {                                  // rearing at the end of a run: the breath, then the opening
            float prev = roar;
            roar += dt;
            if (prev < GROW_T + HOLD_T && roar >= GROW_T + HOLD_T) burst = true;
            if (roar >= BREATH_T + COOL_T) { roar = -1.0f; dir = -dir; }
            return;
        }
        swim += dt; wake_t += dt;
        x += dir * speed() * dt;
        y = 130.0f + 22.0f * sinf(swim * 5.0f);              // the S of its swimming
        if ((dir > 0.0f && x >= LANE_R) || (dir < 0.0f && x <= LANE_L)) {
            x = dir > 0.0f ? LANE_R : LANE_L;
            roar = 0.0f;                                     // turn and roar
            // It turns to the side the player is on to breathe, in its roar
            // pose (drawn from the side only); the beam leaves its open mouth
            // as the roar sheet draws it (measured by
            // art/enemies/anim/72_mahwot/build.py: 25.7, 1.7 px from its middle
            // facing right, mirrored left), held where it is: the beam does
            // not ride its breath.
            roar_facing = px < x ? FACE_LEFT : FACE_RIGHT;
            mx = x + (roar_facing == FACE_RIGHT ? 25.7f : -25.7f); my = y + 1.7f;
            aim = aim_at(mx, my, px, py);                    // one beam, at the player
        }
    }
    int fire(float, float, BulletSpawn out[], int) override {
        int n = 0;
        if (burst) {                                         // the breath let go: a burst of 12
            burst = false;
            float turn = ernd() * TAU;
            for (int i = 0; i < 12; i++) out[n++] = mk(turn + i * (TAU / 12), 120.0f, 3.0f, 5.0f);
        }
        float every = ENRAGED ? 0.07f : 0.1f;
        while (roar < 0.0f && wake_t >= every && n < 20) {   // the wake: shots left behind, spreading slowly
            wake_t -= every;
            for (int side = -1; side <= 1; side += 2) {
                BulletSpawn b = mk(PI / 2 + side * (0.5f + ernd() * 0.6f), 40.0f + ernd() * 30.0f, 3.0f, 5.0f);
                b.from = true; b.ox = x - dir * 30.0f; b.oy = y;
                out[n++] = b;
            }
        }
        return n;
    }
};

// The liderc, Hungary's will-o'-the-wisp (A Book of Creatures): a
// shape-shifter -- a marsh flame, a "shooting star or fiery rod", a
// featherless talking chicken hatched from an egg kept under a man's armpit
// -- that "spits fire and throws sparks when angry". MEDIUM tier, 550 HP,
// wisp-flame bullets. BIG sheet.
// The user's design: you can only SEE it the closer you get -- far off it's
// gone, a ghost; up close, a burning hen. Its fire always shows (fair play).
// Its tell (the lore: one foot is always a goose's): when it DASHES in phase
// 2 it leaves glowing FOOTPRINTS, a human foot and a goose foot by turns,
// seen however far, fading after PRINT_LIFE s -- track the dash by them.
// Phase 1 -- drifting about the upper arena:
//   Sparks -- when its flames flare (idle frame 2) it spits a spray of 9
//             sparks at the player, loose and slowing.
//   Wisps  -- every WISP_EVERY s four little lights appear round it, hang
//             there flickering, then dart at the player one by one.
// Phase 2 (half HP) -- the shooting star: every few seconds it streaks
//   across the arena in a straight line, dropping embers all along its path
//   (it stops and shakes STREAK_WIND s first, aiming as it goes;
//   still unseen unless you're near -- its prints show the way); sparks and
//   wisps both come thicker.
class Liderc : public Enemy {
    static constexpr float NEAR = 70.0f, FAR = 180.0f;    // fully seen within NEAR, gone past FAR (the user pulled it in from 110/300)
    float wander_t = 0.0f, wisp_t = 0.0f, star_t = 0.0f, ember_t = 0.0f;
    static constexpr float STREAK_EVERY = 3.5f, STREAK_WIND = 0.35f;   // s between streaks; the last of it held still, shaking
    float tx = 320.0f, ty = 140.0f;
    bool  streaking = false;
    float sx0 = 0, sy0 = 0, sx1 = 0, sy1 = 0, st = 0.0f;
    // Footprints: a ring of the last PRINTS, stepped every PRINT_STEP px it goes.
    static constexpr int   PRINTS = 24;
    static constexpr float PRINT_STEP = 22.0f, PRINT_LIFE = 3.0f;
    struct Print { float x, y, born; int kind, dir; } prints[PRINTS] = {};
    int   nprint = 0;
    float clock = 0.0f, walked = 0.0f, lx = 320.0f, ly = 140.0f;
    void step_prints() {
        if (!streaking) { lx = x; ly = y; walked = 0.0f; return; }   // only its phase-2 dashes leave prints (the user)
        walked += hypotf(x - lx, y - ly);
        float mx = x - lx, my = y - ly;
        lx = x; ly = y;
        if (walked < PRINT_STEP) return;
        walked = 0.0f;
        int kind = nprint % 2;                                   // human, goose, human, goose...
        float side = kind ? 6.0f : -6.0f, d = hypotf(mx, my) + 1e-3f;
        int dir = fabsf(mx) > fabsf(my) ? (mx > 0 ? 1 : 3) : (my > 0 ? 2 : 0);   // toes the way it goes
        prints[nprint % PRINTS] = { x - my / d * side, y + mx / d * side + 24.0f, clock, kind, dir };
        nprint++;
    }

    float wisp_every() const { return ENRAGED ? 1.6f : 2.2f; }
public:
    Liderc() : Enemy(320, 140, 550, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "LIDERC"; }
    bool        free_movement() const override { return ENRAGED; }   // its streaks at full speed
    bool        winding_up()    const override { return ENRAGED && !streaking && star_t >= STREAK_EVERY - STREAK_WIND; }
    int         breath_frame()  const override { return 2; }       // flames flaring
    float       flap_phase()    const override { return streaking ? 0.5f : -1.0f; }   // the streak pose while it shoots across
    float       fire_interval() const override { return 0.05f; }   // wisps and embers on their own clocks
    float opacity(float px, float py) const override {
        return (FAR - hypotf(px - x, py - y)) / (FAR - NEAR);   // even streaking: only near (the user)
    }
    int marks(Mark out[], int max) const override {
        int n = 0;
        for (int i = 0; i < PRINTS && i < nprint && n < max; i++) {
            const Print& p = prints[i];
            float age = (clock - p.born) / PRINT_LIFE;
            if (age < 1.0f) out[n++] = { p.x, p.y, p.kind, p.dir, age };
        }
        return n;
    }
    int move_facing() const override { return streaking ? facing_toward(sx1 - sx0, sy1 - sy0) : -1; }
    void update(float dt, float px, float py) override {
        wisp_t += dt; clock += dt;
        step_prints();
        if (streaking) {
            st += dt;
            float k = fminf(st / 0.6f, 1.0f);
            x = sx0 + (sx1 - sx0) * k; y = sy0 + (sy1 - sy0) * k;
            ember_t += dt;
            if (k >= 1.0f) { streaking = false; star_t = 0.0f; }
            return;
        }
        if (ENRAGED && (star_t += dt) >= STREAK_EVERY) {
            // A shooting star: from where it is, straight across past the
            // player's side of the arena to the far side.
            streaking = true; st = 0.0f; ember_t = 0.0f;
            sx0 = x; sy0 = y;
            float a = aim_at(x, y, px, py) + (ernd() * 2.0f - 1.0f) * 0.6f;
            sx1 = fminf(fmaxf(x + cosf(a) * 420.0f, 60.0f), ARENA_W - 60.0f);
            sy1 = fminf(fmaxf(y + sinf(a) * 420.0f, ARENA_TOP + 50.0f), 300.0f);
            return;
        }
        if (winding_up()) return;                                // still, shaking: the streak is coming
        // Drifting from spot to spot, slow and wavering.
        wander_t += dt;
        float dx = tx - x, dy = ty - y, d = hypotf(dx, dy);
        if (d < 6.0f || wander_t > 3.0f) {
            wander_t = 0.0f;
            tx = 80.0f + ernd() * (ARENA_W - 160.0f);
            ty = ARENA_TOP + 50.0f + ernd() * 160.0f;
        } else {
            x += dx / d * 55.0f * dt + 12.0f * sinf(wisp_t * 3.0f) * dt;
            y += dy / d * 55.0f * dt;
        }
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        int n = 0;
        if (streaking) {                                         // embers dropped along the streak
            while (ember_t >= 0.04f && n < 30) {
                ember_t -= 0.04f;
                for (int side = -1; side <= 1; side += 2) {
                    float a = atan2f(sy1 - sy0, sx1 - sx0) + side * PI / 2;
                    BulletSpawn b = mk(a + (ernd() - 0.5f) * 0.5f, 35.0f + ernd() * 25.0f, 2.5f, 5.0f);
                    out[n++] = b;
                }
            }
            return n;
        }
        if (wisp_t >= wisp_every()) {
            // Wisps: little lights round it, hanging there flickering, then
            // darting at the player one after another.
            wisp_t = 0.0f;
            int w = ENRAGED ? 6 : 4;
            float turn = ernd() * TAU;
            for (int i = 0; i < w; i++) {
                float a = turn + i * (TAU / w);
                BulletSpawn b = mk(0.0f, 0.0f, 3.5f, 5.0f);
                b.from = true; b.ox = x + cosf(a) * 46.0f; b.oy = y + sinf(a) * 46.0f;
                b.delay = 0.9f + i * 0.18f; b.launch_speed = 170.0f; b.launch_off = 0.0f;
                b.flash_in = true;
                out[n++] = b;
            }
        }
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        if (streaking) return 0;
        float a = aim_at(x,y,px,py);
        int m = ENRAGED ? 13 : 9;
        for (int i = 0; i < m; i++) {
            BulletSpawn b = mk(a + (ernd() * 2.0f - 1.0f) * 0.55f, 150.0f + ernd() * 70.0f, 2.5f, 5.0f);
            b.accel = -80.0f; b.min_speed = 80.0f;
            out[i] = b;
        }
        return m;
    }
};

// Bes Rap, the Jah Hut pig spirit (A Book of Creatures): it lives at the
// roots of the pokok ara tree in the deep jungle, "especially present during
// the tree's fruiting period", and "blows its saliva" at anyone gathering
// the fruit -- they sicken, "foaming at the mouth"; even its droppings are
// hot, and stepping on them brings on "bubbling, frothing saliva". MEDIUM
// tier, 560 HP, foam-white bullets. BIG sheet.
// Phase 1 -- crouched at the roots, never moving (the user):
//   Spit      -- when its head lunges and its jaw drops (idle frame 2) it
//                blows a frothing cone of 19 foam bubbles at the player,
//                loose, fast and slow mixed, slowing as they come. GLUE
//                (the user, 2026-11-09): a hit does 1 damage and sticks the
//                player 1.5 s -- a crawl, no sprint (BulletSpawn::glue).
//                The first dropping of each wave lands where the player
//                stands, so the glue sets it up.
//   Droppings -- every DROP_EVERY s it leaves hot toxic droppings on the
//                ground around where the player is: each spot is marked by a
//                cross for HINT_T s first (the user: a hint before they
//                appear), then a big blob lands there and just SITS a few
//                seconds -- don't step in them.
// Phase 2 (half HP) -- it LUNGES (the user, 2026-11-09): a pause, shaking
//   through its last SHAKE_T s, then a quick dash to where the player
//   was as it set off (never off screen, its
//   body hurting all the way); landing, it spits the glue cone (25) and
//   marks a ring of 8 X's 70 px round the player plus one on them, landing
//   as droppings. Each lunge leaves a TRAIL of shots on its track that sit
//   and fade (the user, 2026-11-17: in place of the figs raining down).
// Made harder after the user's F4 run of 2026-10-31 (never hit, rated 1):
// a spit cone of 19 (25 in phase 2) arriving quicker.
// The GLUE SPIT (Bes's, shared with the hugag's pine-pitch spit): a frothing
// cone of m loose bubbles from (mx, my) at the player, fast and slow mixed,
// slowing as they come. 1 damage and a glued crawl (BulletSpawn::glue).
static int glue_spit(float mx, float my, float px, float py, int m, BulletSpawn out[], int max) {
    float a = aim_at(mx, my, px, py);
    int n = 0;
    for (; n < m && n < max; n++) {
        BulletSpawn b = mk(a + (ernd() * 2.0f - 1.0f) * 0.5f, 120.0f + ernd() * 130.0f, 2.5f, 1.0f);
        b.accel = -90.0f; b.min_speed = 105.0f;
        b.from = true; b.ox = mx; b.oy = my;                   // misses leave soon (at 70 they collected in the corners)
        b.glue = true;                                         // glue spit: 1 damage, a crawl (the user)
        out[n] = b;
    }
    return n;
}
class BesRap : public Enemy {
    static constexpr float DROP_LIFE = 2.5f, HINT_T = 0.8f, HINT_R = 7.0f;
    float drop_t = 1.0f;
    static constexpr int MAX_SPOTS = 16;
    struct Spot { float x, y, t; } spots[MAX_SPOTS];     // droppings about to land, t = seconds marked
    int   nspot = 0;
    // Phase 2's lunge cycle (the user): a pause, then a quick dash to where
    // the player was when it set off; landing, the glue cone and a ring of
    // X's round the player (and one on them).
    static constexpr float LUNGE_SPEED = 560.0f, LUNGE_PAUSE = 1.3f, SHAKE_T = 0.6f, RING_R = 70.0f;
    static constexpr float CLEAR = 80.0f;                       // no spit with the player this near its mouth
    static constexpr float TRAIL_LIFE = 1.4f;                   // a trail shot sits this long, fading at the end
    static constexpr int   RING_N = 8;
    float lunge_wait = 0.6f, ltx = 0.0f, lty = 0.0f;
    bool  lunging = false, landed = false;
    // Its sprite (41x43 drawn 2x) kept whole on screen.
    static float keep_x(float v) { return fminf(fmaxf(v, 42.0f), ARENA_W - 42.0f); }
    static float keep_y(float v) { return fminf(fmaxf(v, ARENA_TOP + 46.0f), ARENA_H - 46.0f); }
    // A dropping's X: marked now, landing HINT_T s on.
    void mark(float sx, float sy) { if (nspot < MAX_SPOTS) spots[nspot++] = { sx, sy, 0.0f }; }
    // The glue cone, from its mouth on the 41x43 front-only sheet (drawn 2x,
    // the same whichever way the player is). Two spots: idle frame 2 (phase
    // 1, head turned to us) has the jaw dropped open at art px (18.5, 18):
    // (-4, -7); landing a lunge (phase 2) it's the resting teeth row, art px
    // (20, 14): (-1, -15).
    int spit(float px, float py, float ox, float oy, BulletSpawn out[]) const {
        if (hypotf(px - x - ox, py - y - oy) < CLEAR) return 0;   // never point-blank
        int m = ENRAGED ? 25 : 19;
        return glue_spit(x + ox, y + oy, px, py, m, out, m);
    }
public:
    BesRap() : Enemy(320, 130, 560, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "BES RAP"; }
    int         breath_frame()  const override { return 2; }       // head lunges, jaw drops
    bool        free_movement() const override { return ENRAGED; }  // phase 2's lunges: the user's dash
    bool        winding_up()    const override { return ENRAGED && !lunging && lunge_wait <= SHAKE_T; }
    float       flap_phase()    const override { return lunging ? 0.0f : -1.0f; }   // the lunge pose, held through the dash
    float       fire_interval() const override { return 0.05f; }   // droppings on their own clock; a trail shot each tick of a lunge (~28 px apart)
    int telegraphs(TeleLine out[], int max) const override {
        // Each spot about to be dropped on: a small blinking X, harmless.
        int n = 0;
        for (int i = 0; i < nspot && n + 2 <= max; i++) {
            const Spot& s = spots[i];
            TeleLine a{ s.x - HINT_R, s.y - HINT_R, s.x + HINT_R, s.y + HINT_R };
            TeleLine b{ s.x + HINT_R, s.y - HINT_R, s.x - HINT_R, s.y + HINT_R };
            a.stage = b.stage = 3;                               // thin and blinking: subtle
            out[n++] = a; out[n++] = b;
        }
        return n;
    }
    void update(float dt, float px, float py) override {
        drop_t += dt;
        for (int i = 0; i < nspot; i++) spots[i].t += dt;
        if (!ENRAGED) return;
        if (!lunging) {
            if ((lunge_wait -= dt) > 0.0f) return;
            lunging = true;                                      // off: at where the player is now
            ltx = keep_x(px); lty = keep_y(py);
        }
        float dx = ltx - x, dy = lty - y, d = hypotf(dx, dy), st = LUNGE_SPEED * dt;
        if (d <= st) { x = ltx; y = lty; lunging = false; landed = true; lunge_wait = LUNGE_PAUSE; }
        else { x += dx / d * st; y += dy / d * st; }
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        int n = 0;
        if (landed) {
            // Landed: the glue cone at the player, and the X's -- one on
            // them, a ring round them (in the arena; any off it skipped).
            landed = false;
            n += spit(px, py, -1.0f, -15.0f, out + n);
            mark(fminf(fmaxf(px, 20.0f), ARENA_W - 20.0f), fminf(fmaxf(py, ARENA_TOP + 20.0f), ARENA_H - 20.0f));
            float a0 = ernd() * TAU;
            for (int i = 0; i < RING_N; i++) {
                float a = a0 + i * TAU / RING_N, cx = px + cosf(a) * RING_R, cy = py + sinf(a) * RING_R;
                if (cx < 20.0f || cx > ARENA_W - 20.0f || cy < ARENA_TOP + 20.0f || cy > ARENA_H - 20.0f) continue;
                mark(cx, cy);
            }
        }
        if (!ENRAGED && drop_t >= 2.6f) {
            // Droppings: one on the player, the rest around them (60-150 px off),
            // sitting still, flashing in so they're seen landing, gone after
            // DROP_LIFE s.
            drop_t = 0.0f;
            int m = 8;                                           // the user: WAY more
            // The first of each wave right where the player stands (the
            // user: plays with the glue), kept in the arena.
            if (nspot < MAX_SPOTS) {
                float ox = fminf(fmaxf(px, 20.0f), ARENA_W - 20.0f), oy = fminf(fmaxf(py, ARENA_TOP + 20.0f), ARENA_H - 20.0f);
                spots[nspot++] = { ox, oy, 0.0f };
                m--;
            }
            for (int i = 0; i < m && nspot < MAX_SPOTS; i++) {
                // A spot that's in the arena as it is -- never clamped back
                // in toward a player at a wall (the tester caught that
                // dropping them 25-40 px off); re-picked until it fits.
                float ox = -1.0f, oy = -1.0f;
                for (int tries = 0; tries < 16; tries++) {
                    float a = ernd() * TAU, r = 60.0f + ernd() * 90.0f;
                    float cx = px + cosf(a) * r, cy = py + sinf(a) * r;
                    if (cx < 20.0f || cx > ARENA_W - 20.0f || cy < ARENA_TOP + 20.0f || cy > ARENA_H - 20.0f) continue;
                    ox = cx; oy = cy; break;
                }
                if (ox < 0.0f) continue;                         // nowhere fits this time: skip it
                spots[nspot++] = { ox, oy, 0.0f };               // marked now, dropped HINT_T s on
            }
        }
        for (int i = 0; i < nspot; ) {                           // marked long enough: it lands
            if (spots[i].t < HINT_T) { i++; continue; }
            BulletSpawn b = mk(0.0f, 0.0f, 6.0f, 5.0f);
            b.from = true; b.ox = spots[i].x; b.oy = spots[i].y;
            b.life = DROP_LIFE; b.flash_in = true;
            out[n++] = b;
            spots[i] = spots[--nspot];
        }
        if (lunging) {                                           // the trail: a shot left at its feet, sitting, then fading
            out[n++] = trail_shot(x, y + 30.0f, 4.0f, TRAIL_LIFE);
        }
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        // The spit, on its jaw-drop frame -- phase 1 only: in phase 2 it
        // spits as each lunge lands (fire).
        if (ENRAGED) return 0;
        return spit(px, py, -4.0f, -7.0f, out);
    }
};

// The makalala of East Africa, "the noisy one" (A Book of Creatures): a
// giant ground bird that SCREAMS, whose horny wingtips clatter together in a
// loud rattle, and that clubs its prey to death with the great bony knob on
// its head. MEDIUM tier, 580 HP, beak-yellow bullets. 45x51 sheets drawn 2x
// (redraws/75_makalala*.png, PixelLab, the first art): the idle in 4 views
// (down, right, up; left = right mirrored), 5 x 260 ms, frame 2 its wings
// flung out and beak gaping. flap = 75_makalala_fly (4 frames per 0.28 s),
// side only, left mirrored: flying, it faces the player's side.
// Bullet redo (the user, 2026-11-18): its three traits, one pattern a beat.
// Phase 1 -- on the ground, facing the player. Every loop, wings flung out
//   (idle frame 2), it GLIDES at them (the user, 2026-11-17): GLIDE_D px over
//   frames 2-3, easing out, never nearer than GLIDE_NEAR; and as it LANDS
//   (the user: "launches when maka lands"), by turns:
//   Scream -- a ring of SCREAM_N from its beak, every other shot SCREAM_V2
//             to SCREAM_V's: a rippled double edge. 16 px+ clear at 100 px:
//             weave through anywhere.
//   Rattle -- the wingtips clatter: a stream of RATTLE_N from each, one
//             every RATTLE_DT s at RATTLE_V, each stream fixed on where the
//             player stood as it landed (+-RATTLE_JIT): one sidestep clears both.
// Phase 2 (half HP) -- it flies: hovering in the upper arena, drifting at the
//   player at DRIFT_V (never nearer than DRIFT_NEAR, never below DRIFT_LOW),
//   and screams from its beak every RING_EVERY s (a ring of 20 at 95). Every
//   HOVER_REST s the CLUB DIVE (the user, 2026-11-09): it shakes DIVE_WIND s
//   (the warning), swoops at DIVE_V to CHASE_NEAR px off them, then CHASES
//   straight at them for CHASE_T s at CHASE_V -- faster than walking (160),
//   slower than a sprint (250): only sprinting gets away; its body (the
//   club) hurts all the while. Chasing, its wings RATTLE: every FLICK_DT s
//   each flicks a shot out square to its flight at FLICK_V, fading in
//   FLICK_LIFE s -- two short walls along its track, never a shot ahead of
//   it. Then back up (BACK_V) to where it was hovering.
// Origins measured on the installed f2 frames / the fly sheet (screen px
// from the frame's middle): see beak() and wingtips().
class Makalala : public Enemy {
    static constexpr int   SCREAM_N = 36, RATTLE_N = 6;
    static constexpr float SCREAM_V = 130.0f, SCREAM_V2 = 112.0f;
    static constexpr float RATTLE_DT = 0.06f, RATTLE_V = 170.0f, RATTLE_JIT = 0.06f;
    static constexpr float GLIDE_D = 60.0f, GLIDE_T = 0.52f, GLIDE_NEAR = 140.0f;  // idle frames 2-3
    static constexpr float HOVER_REST = 1.6f, RING_EVERY = 1.3f;
    static constexpr float HOVER_X = 320.0f, HOVER_Y = 130.0f;
    static constexpr float DRIFT_V = 45.0f, DRIFT_NEAR = 160.0f, DRIFT_LOW = 230.0f;
    static constexpr float DIVE_WIND = 0.6f, DIVE_V = 340.0f, BACK_V = 230.0f;
    static constexpr float CHASE_NEAR = 120.0f, CHASE_V = 235.0f, CHASE_T = 2.0f;   // the user, 2026-11-18: "the bird flys faster", still under a sprint
    static constexpr float FLICK_DT = 0.2f, FLICK_V = 110.0f, FLICK_LIFE = 1.0f;   // 47 px apart along its track at CHASE_V
    float ring_t = 0.0f, bob = 0.0f;
    float glide_t = -1.0f;                   // into phase 1's glide; < 0 not gliding
    int   lands = 0;                         // phase 1's landings: scream, rattle, scream...
    bool  scream_pending = false;
    int   rattle_left = 0, rattle_due = 0;   // rattle shots still to come / due now
    float rattle_clock = 0.0f;
    float ro[4] = {}, ra[2] = {};            // the two streams' origins and aims, fixed at landing
    float hx = HOVER_X, hy = HOVER_Y;        // phase 2: where it hovers, drifting
    // Phase 2's dive: D_NONE hovering, D_WIND shaking, D_DIVE swooping in,
    // D_CHASE after them (rattling), D_BACK up.
    enum { D_NONE, D_WIND, D_DIVE, D_CHASE, D_BACK };
    int   dive = D_NONE;
    float dive_t = 0.0f, flick_clock = 0.0f, cdx = 0.0f, cdy = 1.0f;
    int   flick_due = 0;
    bool  hovering = false;
    float rest = 0.0f;                       // hovering this long
    // Its body (45x51 drawn 2x) kept whole on screen.
    void keep() { x = fminf(fmaxf(x, 46.0f), ARENA_W - 46.0f); y = fminf(fmaxf(y, ARENA_TOP + 52.0f), ARENA_H - 52.0f); }
    // The gaping beak: idle f2 by the view drawn (D, R, U the head; L = R
    // mirrored), or flying, the fly sheet's beak (side, mirrored left).
    void beak(float px, float py, float* ox, float* oy) const {
        if (ENRAGED) { *ox = x + (fly_face == FACE_LEFT ? -40.0f : 40.0f); *oy = y - 9.0f; return; }
        int f = facing_toward4(px - x, py - y);
        float bx = f == FACE_DOWN ? -12.0f : f == FACE_UP ? -1.0f : 26.0f, by = f == FACE_DOWN ? -22.0f : f == FACE_UP ? -36.0f : -25.0f;
        *ox = x + (f == FACE_LEFT ? -bx : bx); *oy = y + by;
    }
    // The two wingtips on idle f2, by view (side views: the near wing's tip
    // and its lower edge). o = { x0, y0, x1, y1 }.
    void wingtips(float px, float py, float o[4]) const {
        static const float D[4] = { -34, 6, 34, 10 }, R[4] = { -34, 4, -26, 18 }, U[4] = { -38, -10, 38, -10 };
        int f = facing_toward4(px - x, py - y);
        const float* t = f == FACE_DOWN ? D : f == FACE_UP ? U : R;
        float m = f == FACE_LEFT ? -1.0f : 1.0f;
        o[0] = x + m * t[0]; o[1] = y + t[1]; o[2] = x + m * t[2]; o[3] = y + t[3];
    }
public:
    Makalala() : Enemy(320, 140, 580, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()           const override { return "MAKALALA"; }
    int         breath_frame()   const override { return 2; }       // wings flung out: the glide
    int         fly_face = FACE_RIGHT;                               // flying: the side the player is on
    int         move_facing()    const override { return ENRAGED ? fly_face : -1; }   // planted: toward the player
    bool        four_views()     const override { return true; }
    bool        free_movement()  const override { return ENRAGED; }   // phase 2's dive: the user's
    bool        winding_up()     const override { return ENRAGED && dive == D_WIND; }
    float       fire_interval()  const override { return 0.05f; }   // everything on its own clocks
    // Phase 2 is FLOWN, a wingbeat per 1.04 s (4 poses at 260 ms).
    float flap_phase() const override { return ENRAGED ? fmodf(bob / 1.04f, 1.0f) : -1.0f; }
    void update(float dt, float px, float py) override {
        bob += dt;
        fly_face = px < x ? FACE_LEFT : FACE_RIGHT;
        if (rattle_left > 0 && (rattle_clock -= dt) <= 0.0f) { rattle_clock += RATTLE_DT; rattle_left--; rattle_due++; }
        if (!ENRAGED) {
            if (glide_t < 0.0f) return;                          // on the ground till the next flap
            float t0 = glide_t / GLIDE_T, t1 = fminf((glide_t += dt) / GLIDE_T, 1.0f);
            float st = GLIDE_D * ((1.0f - t0) * (1.0f - t0) - (1.0f - t1) * (1.0f - t1));   // easing out
            float gx = px - x, gy = py - y, gd = hypotf(gx, gy);
            bool near = st >= gd - GLIDE_NEAR;
            st = fminf(st, fmaxf(gd - GLIDE_NEAR, 0.0f));
            if (gd > 1.0f) { x += gx / gd * st; y += gy / gd * st; }
            keep();
            if (t1 >= 1.0f || near) {                            // landed: a scream or a rattle, by turns
                glide_t = -1.0f;
                if (lands++ % 2 == 0) scream_pending = true;
                else {
                    wingtips(px, py, ro);
                    ra[0] = aim_at(ro[0], ro[1], px, py); ra[1] = aim_at(ro[2], ro[3], px, py);
                    rattle_left = RATTLE_N; rattle_clock = 0.0f;
                }
            }
            return;
        }
        rattle_left = 0;                                         // no rattle carried into the air
        if (!hovering) {
            // Taking off: up to its spot at the top, then hovering.
            float gx = hx - x, gy = hy - y, gd = hypotf(gx, gy);
            if (gd > 6.0f) { float st = fminf(150.0f * dt, gd); x += gx / gd * st; y += gy / gd * st; return; }
            hovering = true; rest = 0.0f;
        }
        if (dive != D_NONE) {                                    // the club dive
            dive_t += dt;
            auto go = [&](float tx, float ty, float v) {         // toward (tx, ty) at v; true there
                float gx = tx - x, gy = ty - y, gd = hypotf(gx, gy), st = v * dt;
                if (gd <= st) { x = tx; y = ty; return true; }
                x += gx / gd * st; y += gy / gd * st; return false;
            };
            if (dive == D_WIND) {                                // shaking in place (winding_up)
                if (dive_t >= DIVE_WIND) { dive = D_DIVE; dive_t = 0.0f; }
            } else if (dive == D_DIVE || dive == D_CHASE) {      // in fast to just off them, then straight at them
                float gx = px - x, gy = py - y, gd = hypotf(gx, gy);
                if (dive == D_DIVE && gd <= CHASE_NEAR) { dive = D_CHASE; dive_t = 0.0f; flick_clock = 0.0f; }
                float st = (dive == D_DIVE ? DIVE_V : CHASE_V) * dt;
                if (gd > 1.0f) { cdx = gx / gd; cdy = gy / gd; x += cdx * fminf(st, gd); y += cdy * fminf(st, gd); }
                keep();
                if (dive == D_CHASE && (flick_clock -= dt) <= 0.0f) { flick_clock += FLICK_DT; flick_due++; }   // the rattle
                if (dive == D_CHASE && dive_t >= CHASE_T) { dive = D_BACK; dive_t = 0.0f; }
            } else if (go(hx, hy, BACK_V)) { dive = D_NONE; rest = 0.0f; }
            return;
        }
        {   // drifting at the player, kept off them and in the upper arena
            float gx = px - hx, gy = py - hy, gd = hypotf(gx, gy);
            if (gd > DRIFT_NEAR) { float st = fminf(DRIFT_V * dt, gd - DRIFT_NEAR); hx += gx / gd * st; hy += gy / gd * st; }
            hx = fminf(fmaxf(hx, 46.0f), ARENA_W - 46.0f); hy = fminf(fmaxf(hy, ARENA_TOP + 52.0f), DRIFT_LOW);
        }
        x = hx; y = hy + 4.0f * sinf(bob * 3.0f);
        ring_t += dt;
        if ((rest += dt) >= HOVER_REST) {                        // rested: it shakes, and comes after them
            rest = 0.0f;
            dive = D_WIND; dive_t = 0.0f;
        }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        float ox, oy;
        if (scream_pending) {                                    // the scream: a rippled ring from its beak
            scream_pending = false;
            beak(px, py, &ox, &oy);
            float turn = ernd() * TAU;
            for (int i = 0; i < SCREAM_N && n < max; i++) {
                BulletSpawn b = mk(turn + i * (TAU / SCREAM_N), i % 2 ? SCREAM_V2 : SCREAM_V, 3.0f, 5.0f);
                b.from = true; b.ox = ox; b.oy = oy;
                out[n++] = b;
            }
        }
        for (; rattle_due > 0; rattle_due--)                     // the rattle: a shot down each stream
            for (int k = 0; k < 2 && n < max; k++) {
                BulletSpawn b = mk(ra[k] + (ernd() * 2.0f - 1.0f) * RATTLE_JIT, RATTLE_V, 3.0f, 5.0f);
                b.from = true; b.ox = ro[2 * k]; b.oy = ro[2 * k + 1];
                out[n++] = b;
            }
        for (; flick_due > 0; flick_due--)                       // chasing: each wing flicks one out square
            for (int k = -1; k <= 1 && n < max; k += 2) {
                float sx = -cdy * k, sy = cdx * k;
                BulletSpawn b = mk(atan2f(sy, sx), FLICK_V, 3.0f, 5.0f);
                b.from = true; b.ox = x + sx * 20.0f; b.oy = y + sy * 20.0f;
                b.life = FLICK_LIFE; b.fade_out = true;
                out[n++] = b;
            }
        if (ENRAGED && hovering && dive == D_NONE && ring_t >= RING_EVERY) {   // the scream from the air: a slow ring of 20
            ring_t = 0.0f;
            beak(px, py, &ox, &oy);
            float turn = ernd() * TAU;
            for (int i = 0; i < 20 && n < max; i++) {
                BulletSpawn b = mk(turn + i * (TAU / 20), 95.0f, 3.0f, 5.0f);
                b.from = true; b.ox = ox; b.oy = oy;
                out[n++] = b;
            }
        }
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int max) override {
        if (!ENRAGED) glide_t = 0.0f;                            // wings flung out (every loop): it glides at them (update)
        return 0;
    }
};

// The roperite (A Book of Creatures; Fearsome Creatures, California): a
// pony-sized runner with a rope-like beak it LASSOES its prey with, then DRAGS
// the catch through the THORNBUSHES till it dies; so fast -- "between
// bounding and flying" -- nothing outruns it; its RATTLE tail whirs like a
// giant rattlesnake's in the chase; it runs in HERDS, said to be the ghosts
// of Spanish ranchers. UPPER tier, 620 HP, ROPE bullets (the user: "all of
// its bullets should be rope themed"): rope-tan, knots brown. The user's
// approved 3/4 FRONT still, animated, one view whichever way it runs: 9
// frames x 260 ms (2.34 s), f6 the LASSO fully out. Ghosts:
// 61_roperite_ghosts, one view, a cell per frame. It MOVES as a fast
// bullet-hell boss (the user, 2026-11-18): in time with its loop it DARTS
// across the upper arena on f0-f2 (the dash sheet), eased in and out, to a
// spot DART_MIN-DART_MAX px off, never into or past the player, then HOLDS
// on f3-f8 (the idle, walking under its rope) and throws. Every shot starts
// at the part that makes it (no pop-in).
// Bullet redo (the user, 2026-11-18):
// Phase 1:
//   Lasso  -- the throw (f6): a LOOP of LASSO_N opens out of its rope's tip
//             and flies at where the player is, slowing to a stop there; it
//             CINCHES shut, then is reeled back to the tip, wherever the
//             roperite has run to -- the catch dragged home. A puppet ring:
//             it places every shot. Not thrown at a player within LASSO_MIN.
//   Knot   -- as a loop cinches shut, a KNOT bursts off it: a ring of KNOT_N;
//             every other knot RICOCHETS off a wall ONCE (BulletSpawn::bouncing,
//             max_bounces 2: gone at the next wall). Not within KNOT_CLEAR of
//             the player. (Lighter: the user found the ricochets too dense.)
//   Rings  -- a ring rolls out of its body as each dart sets off
//             (STRIDE_N), and another as it lands (LAND_N).
// Circles and some ricochet, nothing else (the user, 2026-11-18: "no rope,
// just circles and some ricochet"); no trail when moving.
// Phase 2 (half HP) -- the HERD: GHOSTS of the ranchers (spawners: drawn from
//   their own sheet at half size, untouchable, hurting to touch) dart with
//   it, each to its own spot in the upper arena, and throw lassos with it.
//   Each throw (f6): two loops -- at the player and beside them, by turns
//   either side -- and one from each ghost.
class Roperite : public Enemy {
    static constexpr float LASSO_MIN = 180.0f, LASSO_MAX = 300.0f;
    // The darts: within this box (the upper arena), DART_MIN-DART_MAX px a
    // dart, over the three dash frames (0.78 s: ~320-450 px/s, eased, peaking
    // ~500-670), never within CLEAR of the player on the way.
    static constexpr float BOX_X0 = 70.0f, BOX_X1 = ARENA_W - 70.0f, BOX_Y0 = ARENA_TOP + 60.0f, BOX_Y1 = 230.0f;
    static constexpr float DART_MIN = 250.0f, DART_MAX = 350.0f, DART_T = 0.78f, CLEAR = 110.0f;
    // At each stop it PACES a circle: PACE_R round, one lap over the hold,
    // eased in and out, from where it landed back to it; the other way each
    // time. Dart f0-f2 (the dash sheet), hold f3-f8 (the idle, 1.56 s, the
    // throw on f6). (The user's curling run was tried and dropped, 2026-11-18.)
    static constexpr float PACE_R = 35.0f, HOLD_T = 1.56f;
    static constexpr int   RUN_FRAMES = 3;
    static constexpr int   LASSO_N = 12, LASSOS = 16, LASSO_SLOT0 = 3000, LASSO_SLOTS = 16, GHOSTS = 2, GHOST_FRAMES = 9;
    static constexpr int   FRAMES = 9, THROW_FRAME = 6;      // the 2.34 s loop; the lasso fully out
    static constexpr float LASSO_V = 330.0f, LASSO_R = 30.0f, CINCH_R = 12.0f, OPEN_T = 0.25f, CINCH_T = 0.3f, REEL_V = 600.0f, REEL_MAX = 1.2f;   // reeled faster than it ever runs; gone after REEL_MAX s regardless
    static constexpr int   KNOT_N = 8, DASH_FRAMES = 4;
    static constexpr int   STRIDE_N1 = 16, STRIDE_N2 = 20, LAND_N1 = 20, LAND_N2 = 28;   // a ring setting off, a ring landing
    static constexpr float KNOT_V = 90.0f, KNOT_CLEAR = 90.0f, STRIDE_V = 100.0f;
    static constexpr int   ROPE_RGB = 0xd0c078, KNOT_RGB = 0x9c6b30;   // rope-tan; a knot's brown
    static constexpr float GHOST_HURT = 8.0f, GHOST_SCALE = 1.0f;   // drawn half size (the user: "make them smaller")
    float t = 0.0f;
    int   idle_f = 0;
    bool  set_off_due = false, land_due = false;
    // A darter (it, then the ghosts): from (ax, ay) to (bx, by), dart_t into it.
    struct Dart { float ax = 320, ay = 90, bx = 320, by = 90, cx = 320, cy = 125, a0 = -PI / 2, turn = 1; };
    Dart  me, gh[2];
    float dart_t = 99.0f;
    bool  herd_out = false;
    // A lasso: a puppet ring. Out from (sx, sy) along (ux, uy), slowing to a
    // stop d px out (decel a); there it cinches; then it is reeled back to the
    // rope's tip of whoever threw it (k: -1 it, else ghost k).
    struct Lasso { bool on = false, knot = false; int k = -1; float t0 = 0, sx = 0, sy = 0, ux = 1, uy = 0, d = 0, a = 1, cx = 0, cy = 0, reel_t = -1; };
    Lasso lassos[LASSOS];
    int   next_lasso = 0;

    bool  sprinting() const { return idle_f < RUN_FRAMES; }   // darting: f0-f2, the dash sheet
    int   knots = 0;
    // Where a darter is now: eased in and out along its dart, then held.
    void at_dart(const Dart& d, float* ox, float* oy) const {
        if (dart_t < DART_T) {
            float u = dart_t / DART_T, k = u * u * (3.0f - 2.0f * u);
            *ox = d.ax + (d.bx - d.ax) * k; *oy = d.ay + (d.by - d.ay) * k;
            return;
        }
        float u = fminf((dart_t - DART_T) / HOLD_T, 1.0f), k = u * u * (3.0f - 2.0f * u);   // pacing its circle
        float a = d.a0 + d.turn * TAU * k;
        *ox = d.cx + cosf(a) * PACE_R; *oy = d.cy + sinf(a) * PACE_R;
    }
    // A new spot for a darter at (fx, fy): in the box, DART_MIN-DART_MAX off,
    // its whole path kept CLEAR of the player (the best of a few tries).
    void pick(Dart& d, float fx, float fy, float px, float py) const {
        float best = -1.0f;
        for (int k = 0; k < 16; k++) {
            float a = ernd() * TAU, r = DART_MIN + ernd() * (DART_MAX - DART_MIN);
            float tx = fminf(fmaxf(fx + cosf(a) * r, BOX_X0), BOX_X1), ty = fminf(fmaxf(fy + sinf(a) * r, BOX_Y0), BOX_Y1);
            float sx = tx - fx, sy = ty - fy, l2 = sx * sx + sy * sy;
            float u = l2 > 0.0f ? fminf(fmaxf(((px - fx) * sx + (py - fy) * sy) / l2, 0.0f), 1.0f) : 0.0f;
            float clear = fminf(hypotf(fx + sx * u - px, fy + sy * u - py),     // the path's nearest pass by the player
                                hypotf(tx - px, ty - py) - 2.0f * PACE_R);      // ...and its circle's
            float score = fminf(clear, CLEAR) + 0.001f * sqrtf(l2);
            if (score > best) { best = score; d.bx = tx; d.by = ty; }
            if (clear >= CLEAR && sqrtf(l2) >= DART_MIN * 0.8f) break;
        }
        d.ax = fx; d.ay = fy;
        // Its circle: from where it lands, round a middle PACE_R toward the
        // box's middle (so it stays in the box); the other way each time.
        float mx = (BOX_X0 + BOX_X1) * 0.5f - d.bx, my = (BOX_Y0 + BOX_Y1) * 0.5f - d.by, ml = hypotf(mx, my);
        if (ml < 1.0f) { mx = 0.0f; my = -1.0f; ml = 1.0f; }
        d.cx = d.bx + mx / ml * PACE_R; d.cy = d.by + my / ml * PACE_R;
        d.a0 = atan2f(d.by - d.cy, d.bx - d.cx);
        d.turn = -d.turn;
    }
    // ONE VIEW (the user's approved 3/4 front still, lightly animated): the
    // same frames whichever way it runs. Screen px from the frame's middle,
    // by sprint frame.
    // 60x62 drawn 2x, 9 frames (sprites, measured), walking all through: f0
    // bound (left leg up), f1 contact, f2 bound (right leg up), f3-f5 the
    // rope growing, f6 the LASSO fully out (the throw), f7-f8 drawing back in.
    static void rope_off(int f, float* ox, float* oy) {          // the rope loop's front
        static const float R[FRAMES][2] = { { 35, -23 }, { 35, -19 }, { 35, -23 }, { 41, -11 }, { 43, -11 }, { 53, -17 }, { 57, -21 }, { 43, -11 }, { 41, -11 } };
        *ox = R[f % FRAMES][0]; *oy = R[f % FRAMES][1];
    }
    // The rope's tip of the thrower: it (k < 0) or ghost k.
    void tip(int k, float* ox, float* oy) const {
        float bx = x, by = y;
        if (k >= 0) at_dart(gh[k], &bx, &by);
        rope_off(THROW_FRAME, ox, oy);                           // the throw frame's tip
        if (k >= 0) { *ox *= GHOST_SCALE * 0.5f; *oy *= GHOST_SCALE * 0.5f; }   // a ghost's, drawn at its own scale
        *ox += bx; *oy += by;
    }
    void lasso_at(const Lasso& L, int j, float* ox, float* oy) const {
        float age = t - L.t0, r;
        float stop = sqrtf(2.0f * L.d / L.a);                    // when it comes to rest
        if (L.reel_t < 0.0f) {
            r = LASSO_R * fminf(age / OPEN_T, 1.0f);             // opening out of the tip
            if (age > stop) r = LASSO_R + (CINCH_R - LASSO_R) * fminf((age - stop) / CINCH_T, 1.0f);   // cinching shut
        } else r = CINCH_R;
        float spin = age * 2.0f, c = spin + j * (TAU / LASSO_N);
        *ox = L.cx + cosf(c) * r; *oy = L.cy + sinf(c) * r;
    }
    void throw_lasso(int k, float aim_x, float aim_y, float off, BulletSpawn out[], int max, int* n) {
        float sx, sy;
        tip(k, &sx, &sy);
        float dist = hypotf(aim_x - sx, aim_y - sy);
        if (dist < LASSO_MIN) return;                            // too close to dodge a loop
        int i = next_lasso;
        next_lasso = (next_lasso + 1) % LASSOS;
        if (lassos[i].on) return;                                // all out: none this throw
        Lasso& L = lassos[i];
        float a = aim_at(sx, sy, aim_x, aim_y) + off;
        L.on = true; L.k = k; L.t0 = t; L.sx = L.cx = sx; L.sy = L.cy = sy;
        L.ux = cosf(a); L.uy = sinf(a); L.reel_t = -1.0f;
        L.d = fminf(fmaxf(dist, LASSO_MIN), LASSO_MAX);          // to where the player stands
        L.a = LASSO_V * LASSO_V / (2.0f * L.d);
        L.knot = false;
        for (int j = 0; j < LASSO_N && *n < max; j++) {          // the loop, out of the tip (no pop-in)
            BulletSpawn b = mk(0.0f, 0.0f, 3.0f, 5.0f);
            b.puppet = LASSO_SLOT0 + i * LASSO_SLOTS + j;
            b.color = ROPE_RGB;
            b.from = true; puppet_at(b.puppet, &b.ox, &b.oy);
            out[(*n)++] = b;
        }
    }
public:
    Roperite() : Enemy(320, 90, 620, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "ROPERITE"; }
    int         breath_frame()  const override { return THROW_FRAME; }   // the lasso fully out
    float       fire_interval() const override { return 0.02f; }   // the knots and stride rings as they come due
    int move_facing() const override { return FACE_DOWN; }      // one view, whichever way it runs
    bool free_movement() const override { return true; }        // its darts at full speed
    // Sprinting (its bounding strides), the dash sheet (61_roperite_dash, 4
    // frames: crouch-stride right, airborne, crouch-stride left, airborne), a
    // pose a beat. (Without the sheet the idle shows.)
    float flap_phase() const override { return sprinting() ? fmodf(t / (0.26f * DASH_FRAMES), 1.0f) : -1.0f; }
    bool puppet_at(int slot, float* ox, float* oy) const override {
        int q = slot - LASSO_SLOT0, i = q / LASSO_SLOTS, j = q % LASSO_SLOTS;
        if (q < 0 || i >= LASSOS || j >= LASSO_N || !lassos[i].on) return false;
        lasso_at(lassos[i], j, ox, oy);
        return true;
    }
    // The herd in phase 2, drawn from the spawner sheet: one view, cells 0-8
    // the idle's frames, 9-12 the dash's (as they dart).
    int spawners(Spawner out_s[], int max) const override {
        if (!ENRAGED || !herd_out) return 0;
        int n = 0;
        for (int k = 0; k < GHOSTS && n < max; k++) {
            float gx, gy;
            at_dart(gh[k], &gx, &gy);
            int cell = sprinting() ? GHOST_FRAMES + (int)(flap_phase() * DASH_FRAMES) % DASH_FRAMES   // dashing: cells 9-12
                                   : idle_f % GHOST_FRAMES;
            out_s[n++] = { gx, gy, cell, GHOST_HURT, GHOST_SCALE };
        }
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn[], int) override {
        idle_f = frame;
        if (frame == 0) {                                        // a dart sets off: a new spot for it and each ghost
            pick(me, x, y, px, py);
            if (ENRAGED) {
                if (!herd_out) { herd_out = true; for (Dart& g : gh) { g.ax = g.bx = x; g.ay = g.by = y; } }   // the herd comes out of it
                for (Dart& g : gh) { float gx, gy; at_dart(g, &gx, &gy); pick(g, gx, gy, px, py); }
            }
            dart_t = 0.0f; set_off_due = true;
        } else if (frame == RUN_FRAMES) land_due = true;         // landed: pacing its circle for the throw
        return 0;
    }
    void update(float dt, float, float) override {
        t += dt; dart_t += dt;
        at_dart(me, &x, &y);                                     // darting, or held where it landed
        for (Lasso& L : lassos) {                                // the loops: out, cinch, reeled home
            if (!L.on) continue;
            float age = t - L.t0, stop = sqrtf(2.0f * L.d / L.a);
            if (L.reel_t < 0.0f) {
                float tt = fminf(age, stop), s = LASSO_V * tt - 0.5f * L.a * tt * tt;
                L.cx = L.sx + L.ux * s; L.cy = L.sy + L.uy * s;
                if (age >= stop + CINCH_T) { L.reel_t = 0.0f; L.knot = true; }   // cinched: the knot bursts (fire)
            } else {
                float hx, hy;
                tip(L.k, &hx, &hy);
                float gx = hx - L.cx, gy = hy - L.cy, gd = hypotf(gx, gy), st = REEL_V * dt;
                if (gd <= st + 6.0f || (L.reel_t += dt) >= REEL_MAX) { L.on = false; continue; }   // home: gone into the rope
                L.cx += gx / gd * st; L.cy += gy / gd * st;
            }
        }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        for (Lasso& L : lassos) {                                // a cinched loop: its knot bursts
            if (!L.knot) continue;
            L.knot = false; knots++;
            if (hypotf(px - L.cx, py - L.cy) < KNOT_CLEAR) continue;
            float turn = ernd() * TAU;
            for (int k = 0; k < KNOT_N && n < max; k++) {
                BulletSpawn b = mk(turn + k * (TAU / KNOT_N), KNOT_V, 3.0f, 5.0f);
                b.from = true; b.ox = L.cx; b.oy = L.cy; b.color = KNOT_RGB;
                if (knots & 1) { b.bouncing = true; b.max_bounces = 2; }   // every other knot ricochets, once
                out[n++] = b;
            }
        }
        for (int r = 0; r < 2; r++) {                            // a ring out of its body as a dart sets off, and as it lands
            bool& due = r ? land_due : set_off_due;
            if (!due) continue;
            due = false;
            if (hypotf(px - x, py - y) < CLEAR) continue;
            int m = r ? (ENRAGED ? LAND_N2 : LAND_N1) : (ENRAGED ? STRIDE_N2 : STRIDE_N1);
            float turn = ernd() * TAU;
            for (int k = 0; k < m && n < max; k++) {
                BulletSpawn b = mk(turn + k * (TAU / m), STRIDE_V, 3.0f, 5.0f);
                b.from = true; b.ox = x; b.oy = y; b.color = ROPE_RGB;
                out[n++] = b;
            }
        }
        return n;
    }
    int throws = 0;
    int breathe(float px, float py, BulletSpawn out[], int max) override {
        // The throw, once a 2.34 s loop: a loop at where the player is and
        // one beside it, by turns either side; in phase 2 each of the herd's
        // ghosts throws one with it.
        int n = 0;
        float side = (throws++ & 1) ? 0.5f : -0.5f;
        throw_lasso(-1, px, py, 0.0f, out, max, &n);
        throw_lasso(-1, px, py, side, out, max, &n);
        if (ENRAGED && herd_out) {
            for (int k = 0; k < GHOSTS; k++) throw_lasso(k, px, py, 0.0f, out, max, &n);
        }
        return n;
    }
};

// The hugag (A Book of Creatures; Fearsome Creatures, the Lake States): a
// moose-like giant, 13 ft and 6,000 lb, on legs with no joints -- it can
// never lie down, so it is nearly always on the move, and where it stands
// the ground takes the weight. UPPER tier, 640 HP, coat-gold bullets. 98x65
// drawn 2x, one side view (facing right; mirrored walking left). Idle 5
// frames x 260 ms; flap = 62_hugag_stomp, 4 x 260 ms (1.04 s): f0 a foot
// swung up, f1 SLAM, f2 the other foot, f3 SLAM. Every ring leaves from a
// foot (measured), starting slow and speeding up.
// The user (2026-11-18): "have it walk across the top of screen for first
// attack, every stop it takes makes a ringe of bullets from each foot.
// phase 2 is just aggressive stomp spamming".
// Phase 1 -- it walks across the top, edge to edge, turning at the ends:
//   WALK_T s walking, STOP_T s stopped; each stop a ring of RING1 out of
//   EACH of its four feet, each foot's ring a quarter step over.
// Phase 2 (half HP) -- it plants itself and STOMPS the whole time (the
//   flap): every slam (f1, f3) a ring of RING2 from the slammed foot, half a
//   step over and turned SPIN further each slam.
// GLUE SPIT (the user: "this enemey also spits glue like bes"): Bes's cone
//   (glue_spit), pine pitch, out of its lip open on idle f2: phase 1 at each
//   stop (the stop plays idle f1, f2: the spit on f2, the rings on landing);
//   phase 2 every other stomp cycle (2.08 s), as the foot swings up (f0).
// Harder (the user: "too easy"): RING1 14 a foot, RING2 28 a slam, top speed
//   RING_V1 115 (was 120) so more stays on screen.
// Fairness: no ring or spit from within CLEAR of the player; 4 x RING1 = 56
//   shots round in phase 1, RING2 = 28 a slam in phase 2.
class Hugag : public Enemy {
    static constexpr float STEP_T = 1.04f;   // one stomp cycle, 4 x 260 ms: two slams
    static constexpr float WALK_V = 90.0f, WALK_T = 1.04f, STOP_T = 0.52f, WALK_X0 = 110.0f, WALK_X1 = ARENA_W - 110.0f;
    static constexpr int   RING1 = 14, RING2 = 28, SPIT1 = 19, SPIT2 = 25;   // the spit: Bes's counts
    static constexpr float RING_V0 = 50.0f, RING_ACC = 100.0f, RING_V1 = 115.0f, SPIN = 0.11f, CLEAR = 90.0f;
    static constexpr float LIP[2] = { 68.0f, 17.0f };    // the lip, open on idle f2 (art px)
    // Its feet, art px on the idle (the near pair, the far pair), and the
    // slammed foot on stomp f1 (near front) and f3 (far front).
    static constexpr float FEET[4][2] = { { 25.0f, 63.0f }, { 33.0f, 61.0f }, { 43.0f, 63.0f }, { 51.0f, 61.0f } };
    float walk = 1.0f;                       // +1 right, -1 left
    float leg_t = 0.0f, step_t = 0.0f, turn = 0.0f;
    bool  stopped = false, stop_due = false, spit_due = false;
    int   last_frame = 0, slam_foot = -1, cycles = 0;

    bool mirrored() const { return walk < 0.0f; }
    void at(float fx, float fy, float* ox, float* oy) const {   // art px (98x65, drawn 2x about its middle) -> screen
        if (mirrored()) fx = 98.0f - fx;
        *ox = x + (fx - 49.0f) * 2.0f; *oy = y + (fy - 32.5f) * 2.0f;
    }
    void ring(float fx, float fy, int m, float a0, float px, float py, BulletSpawn out[], int max, int* n) const {
        float ox, oy;
        at(fx, fy, &ox, &oy);
        if (hypotf(px - ox, py - oy) < CLEAR) return;            // never point-blank
        for (int k = 0; k < m && *n < max; k++) {
            BulletSpawn b = mk(a0 + k * (TAU / m), RING_V0, 3.0f, 5.0f);
            b.accel = RING_ACC; b.max_speed = RING_V1;           // out of the foot slow, speeding up
            b.from = true; b.ox = ox; b.oy = oy;
            out[(*n)++] = b;
        }
    }
public:
    Hugag() : Enemy(320, 120, 640, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "HUGAG"; }
    float       fire_interval() const override { return 0.02f; }   // stops and slams on their own clocks
    int   move_facing()   const override { return FACE_DOWN; }      // one view
    bool  mirror_sprite() const override { return mirrored(); }     // facing the way it walks
    float flap_phase()    const override { return ENRAGED ? step_t / STEP_T : -1.0f; }   // phase 2: stomping
    // Phase 1 walking: the walk sheet (the alt, 4 x 260 ms = one leg),
    // each leg from f0 (contact); stopped, the idle.
    bool  walking()       const { return !ENRAGED && !stopped; }
    bool  alt_pose()      const override { return walking(); }
    int   anim_frame()    const override {               // stopped: idle f1 then f2, the lip open for the spit
        if (ENRAGED) return -1;
        return walking() ? (int)(leg_t / (WALK_T / 4.0f)) % 4 : 1 + (leg_t >= STOP_T * 0.5f);
    }
    void update(float dt, float, float) override {
        if (ENRAGED) {                                           // planted, stomping
            step_t = fmodf(step_t + dt, STEP_T);
            int f = (int)(step_t / STEP_T * 4.0f) % 4;           // the stomp frame now
            if (f != last_frame && (f == 1 || f == 3)) slam_foot = f;   // a foot comes down
            if (f != last_frame && f == 0 && (cycles++ & 1)) spit_due = true;   // the foot swung up, every other cycle: a spit
            last_frame = f;
            return;
        }
        leg_t += dt;
        if (stopped) {
            if (leg_t - dt < STOP_T * 0.5f && leg_t >= STOP_T * 0.5f) spit_due = true;   // idle f2: the lip open
            if (leg_t >= STOP_T) { stopped = false; leg_t = 0.0f; }
            return;
        }
        float nx = x + walk * WALK_V * dt;
        if (nx < WALK_X0 || nx > WALK_X1) walk = -walk;          // the edge: turning back
        else x = nx;
        if (leg_t >= WALK_T) { stopped = true; stop_due = true; leg_t = 0.0f; }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (stop_due) {                                          // a stop: a ring out of each foot
            stop_due = false;
            turn = ernd() * TAU;
            for (int k = 0; k < 4; k++) ring(FEET[k][0], FEET[k][1], RING1, turn + k * 0.25f * (TAU / RING1), px, py, out, max, &n);
        }
        if (slam_foot > 0) {                                     // a slam: a ring from the slammed foot
            turn += 0.5f * (TAU / RING2) + SPIN;
            ring(slam_foot == 1 ? 43.0f : 52.0f, 61.0f, RING2, turn, px, py, out, max, &n);
            slam_foot = -1;
        }
        if (spit_due) {                                          // pine-pitch glue out of its lip: Bes's spit
            spit_due = false;
            float ox, oy;
            at(LIP[0], LIP[1], &ox, &oy);
            if (hypotf(px - ox, py - oy) >= CLEAR) n += glue_spit(ox, oy, px, py, ENRAGED ? SPIT2 : SPIT1, out + n, max - n);
        }
        return n;
    }
};

// The hidebehind (Fearsome Creatures, the north woods): it always hides
// behind something -- a tree, your own back -- so no one has ever seen it;
// turn to look and it's already behind you. UPPER tier, 660 HP, claw-ivory
// bullets. 52x48 drawn 2x, front only (PixelLab, the user's pick): a
// faceless shaggy fur cone, a fan of hooked claws raised at each side; idle
// 4 x 260 ms (1.04 s): f0 open, f1 breathing in (claws curling), f2 FISTS
// (eyes shut), f3 breathing out (claws opening). Every shot leaves from the
// part of it that makes it (the user): its claws, its fur.
// Phase 1 -- it stands its ground:
//   Swipe -- on the clench (f2) it slashes: three BARS of 7 claw marks flung from its
//            claws (the side the player is on) at the player, flying past,
//            stopping behind them and coming BACK -- at the player from
//            behind, the way it hunts.
//   Fur   -- every FUR_EVERY s loose shots drift off its shaggy coat, every
//            way, slowly.
// Phase 2 (half HP) -- it STALKS (the user, 2026-11-18: the amixsak's move;
//   the dive is Lurk's, shared): up UP_T s, swiping (five bars) and shedding,
//   then it fades and glides UNSEEN round to BEHIND the player -- the side
//   away from where it set off, BEHIND px past them -- a trail of rustling
//   fur tufts (harmless) giving it away, a shadow swelling there for HEAVE_T
//   (harmless), and it rises. Only hurt while up; untouchable unseen; never
//   up in a corner; no swipe for SWIPE_WAIT s after it rises.
class Hidebehind : public Enemy {
    static constexpr float UP_T = 2.6f, SWIPE_WAIT = 0.5f, BEHIND = 130.0f, CLEAR = 60.0f;   // 2.5 idle loops up: always two swipes past SWIPE_WAIT
    static constexpr float BOX_X0 = 150.0f, BOX_X1 = ARENA_W - 150.0f, BOX_Y0 = ARENA_TOP + 100.0f, BOX_Y1 = ARENA_H - 100.0f;   // where it may rise: never a corner, never pinning the player to a wall
    Lurk  lurk{ 0.6f, 220.0f, 0.8f, 40.0f, 0.4f };              // the amixsak's timings; a shadow its size
    float fur_t = 0.0f, t = 0.0f;
    float ux = 0.0f, uy = 1.0f;                                  // the way it set off toward the player: it rises past them

    float fur_every() const { return ENRAGED ? 0.4f : 0.6f; }   // phase 1 0.45 -> 0.6: the 4-frame idle swipes every 1.04 s (was 1.3), same ~30 shots/s
    bool  up() const { return lurk.state == Lurk::UP; }
    void at(float fx, float fy, float* ox, float* oy) const {   // art px (52x48, drawn 2x about its middle) -> screen
        *ox = x + (fx - 26.0f) * 2.0f; *oy = y + (fy - 24.0f) * 2.0f;
    }
    // Its raised claws, the fan on the player's side: the fan's centre on
    // the swipe frame (sprites measured, per frame).
    void claws(float px, float, float* ox, float* oy) const {
        static const float FAN[4][2][2] = { { { 6.7f, 9.3f }, { 43.3f, 9.3f } }, { { 6.0f, 9.1f }, { 44.1f, 9.1f } },
                                            { { 5.6f, 9.5f }, { 44.6f, 9.6f } }, { { 6.1f, 9.0f }, { 43.9f, 9.1f } } };
        const float* c = FAN[breath_frame() & 3][px < x ? 0 : 1];
        at(c[0], c[1], ox, oy);
    }
    // Where it rises: BEHIND px past the player along the way it came, or
    // the nearest turn of that round them that is in the box -- further out
    // if none is (a player in a corner: not blocking the way out of it).
    void behind(float px, float py, float* gx, float* gy) const {
        float a0 = atan2f(uy, ux);
        for (float r = BEHIND; r <= BEHIND + 80.0f; r += 40.0f)
        for (int k = 0; k <= 8; k++)
            for (int sd = -1; sd <= 1; sd += 2) {
                float a = a0 + sd * k * (PI / 8);
                float qx = px + cosf(a) * r, qy = py + sinf(a) * r;
                if (qx >= BOX_X0 && qx <= BOX_X1 && qy >= BOX_Y0 && qy <= BOX_Y1) { *gx = qx; *gy = qy; return; }
                if (!k) break;
            }
        *gx = fminf(fmaxf(px, BOX_X0), BOX_X1); *gy = fminf(fmaxf(py, BOX_Y0), BOX_Y1);
    }
    // A slash: 7 claw marks flung out of the claws at `a`, all from the claw
    // fan (no pop-in), fanned so that `dist` px out -- where the player is --
    // they lie in a row 24 px apart (an 18 px gap to slip through, the user);
    // each stops 70 px past that and comes back along its own line.
    int bar(float ox, float oy, float a, float dist, float px, float py, BulletSpawn out[]) const {
        if (hypotf(px - ox, py - oy) < CLEAR) return 0;          // never point-blank (a player who has walked up to it)
        float step = 24.0f / fmaxf(dist, 60.0f);
        int n = 0;
        for (int i = 0; i < 7; i++) {
            float ai = a + (i - 3) * step;
            // Never stopping past a wall: out there it would be culled
            // leaving and never come back (the tester).
            float c = cosf(ai), sn = sinf(ai), edge = 1e9f;
            if (c > 1e-3f)  edge = fminf(edge, (ARENA_W - ox) / c);
            if (c < -1e-3f) edge = fminf(edge, -ox / c);
            if (sn > 1e-3f)  edge = fminf(edge, (ARENA_H - oy) / sn);
            if (sn < -1e-3f) edge = fminf(edge, (ARENA_TOP - oy) / sn);
            float reach = fmaxf(fminf(dist + 70.0f, edge - 10.0f), 60.0f);
            BulletSpawn b = mk(ai, 300.0f, 3.0f, 5.0f);
            b.accel = -(300.0f * 300.0f) / (2.0f * reach); b.max_speed = 300.0f;   // stops exactly there
            b.from = true; b.ox = ox; b.oy = oy;
            out[n++] = b;
        }
        return n;
    }
public:
    Hidebehind() : Enemy(320, 130, 660, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {
        lurk.pale = true;                                        // its fur tufts and shadow glow near-white like its bullets (the user)
    }
    const char* name()          const override { return "HIDEBEHIND"; }
    int         breath_frame()  const override { return 2; }       // the clench: fists, eyes shut
    float       fire_interval() const override { return 0.05f; }   // the fur on its own clock
    float opacity(float, float) const override { return lurk.opacity(); }
    float armor()               const override { return up() ? 1.0f : 0.0f; }          // only hurt while seen
    float contact_damage()      const override { return lurk.hidden() ? 0.0f : 5.0f; }  // unseen, there is nothing to touch
    int   telegraphs(TeleLine out[], int max) const override { return lurk.telegraphs(x, y, out, max); }   // the rustling fur; its shadow swelling
    void update(float dt, float px, float py) override {
        t += dt;
        if (up()) fur_t += dt;
        float gx, gy;
        behind(px, py, &gx, &gy);
        if (lurk.update(dt, t, &x, &y, gx, gy)) { fur_t = 0.0f; return; }   // risen behind them
        if (ENRAGED && up() && lurk.state_t >= UP_T) {           // gone again: off round behind the player
            float dx = px - x, dy = py - y, d = fmaxf(hypotf(dx, dy), 1.0f);
            ux = dx / d; uy = dy / d;
            lurk.dive();
        }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        if (!up() || fur_t < fur_every()) return 0;
        fur_t = 0.0f;
        // Loose fur off its coat (art x 8-42, y 15-44: inside it on every frame), drifting every way.
        int n = 0;
        for (int i = 0; i < 6 && n < max; i++) {
            float ox, oy;
            at(8.0f + ernd() * 34.0f, 15.0f + ernd() * 29.0f, &ox, &oy);
            if (hypotf(px - ox, py - oy) < CLEAR) continue;        // never point-blank
            BulletSpawn b = mk(ernd() * TAU, 55.0f + ernd() * 25.0f, 3.0f, 5.0f);
            b.from = true; b.ox = ox; b.oy = oy;
            out[n++] = b;
        }
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        if (!up() || (ENRAGED && lurk.state_t < SWIPE_WAIT)) return 0;   // unseen, or only just risen: no swipe
        float ox, oy;
        claws(px, py, &ox, &oy);
        // A player in a corner: aimed 80 px out of it, toward the middle --
        // a bar thrown straight into a corner lies across the only ways out
        // (the tester).
        float tx = px, ty = py;
        bool wx = px < 70.0f || px > ARENA_W - 70.0f, wy = py < ARENA_TOP + 70.0f || py > ARENA_H - 70.0f;
        if (wx && wy) {
            float cx = ARENA_W * 0.5f - px, cy = (ARENA_TOP + ARENA_H) * 0.5f - py, cd = hypotf(cx, cy);
            tx += cx / cd * 80.0f; ty += cy / cd * 80.0f;
        }
        float a = aim_at(ox, oy, tx, ty);
        // Past the player, stopping BEHIND them, then back at them from
        // behind (the tester: stopping 250 px out never reached them).
        float dist = hypotf(tx - ox, ty - oy);
        int n = 0;
        // Fanned 0.55 rad apart -- ~40 px gaps between bars at the player:
        // three, five in phase 2 (the user: phase 1 was far too easy).
        int side = ENRAGED ? 2 : 1;
        for (int k = -side; k <= side; k++) n += bar(ox, oy, a + k * 0.55f, dist, px, py, out + n);
        return n;
    }
};

// The dungavenhooter (Fearsome Creatures, Maine): a squat crocodilian with
// NO MOUTH that lies in wait beside a trail, pounds whoever passes into
// vapour with the club on its tail, and inhales the vapour through its
// nostrils. UPPER tier, 680 HP, club-grey bullets. BIG sheet, 98x65, 8
// views (UL L DL mirrored in the sheet).
// Phase 1 -- it lies in wait, never moving, and slaps its tail down, the
// slap coming faster as its HP drains -- the run up to it cut shorter (see
// slap_frames), its frames still a beat each.
//   Slap -- as the club hits the ground (IMPACT, f6): five shockwave rings
//           of 24 at once from the dust splash, fast to slower, each easing
//           off as it nears the player, each turned a half step on.
// Phase 2 (half HP; the user, 2026-11-23: "it walks around still slamming
//   its tail but also champing its mouth and walks towards player") -- the
//   walk sheet (alt, 4 x 260 ms): it walks at the player, jaws champing (a
//   look only, no shots), and slams MID-STRIDE on walk f3 every 1.04 s:
//   RINGS2 rings of PER2 from f3's splash, same speeds, half steps. It holds
//   HOLD_R from the player and keeps inside the arena; no slam lands within
//   CLEAR of the player.
// Made harder after the user's F4 run of 2026-10-31 (never hit, feel 2): rings
// of 24, and the slap comes every 1.1 s at full HP.
// Again on 2026-11-01 (still never hit, rated 1, the player on the floor): the
// first ring is laid with a shot on the player, and the rings ease to 90, not
// 65 -- they arrive before the player can walk round them.
class Dungavenhooter : public Enemy {
    static constexpr int   IMPACT = 6;          // the frame the club hits the ground, dust crowning out
    // The slap on its own clock, a frame a beat (every battle sprite at 260
    // ms, the user 2026-11-18): the frames up to IMPACT, fewer as its HP
    // drains -- 4 (a slap every 1.04 s), 3 (0.78), 2 (0.52), as the 1.9x to
    // 3.4x loop gave.
    static constexpr float BEAT = 0.26f;
    // Phase 2's walk: it FOLLOWS the player (the user, play-testing: 40 px/s
    // held 320 off "isnt working as intended") -- brisk, straight at them,
    // turning as they move, re-closing to HOLD_R whenever they step away; its
    // middle kept in the box so the ball never leaves the screen. Close up,
    // a splash within CLEAR of the player (facing D, the tail lands on their
    // side) is a slam with no rings: never point-blank.
    static constexpr float WALK_V = 80.0f, HOLD_R = 140.0f, CLEAR = 150.0f;
    static constexpr float X0 = 90.0f, X1 = ARENA_W - 90.0f, Y0 = ARENA_TOP + 50.0f, Y1 = ARENA_H - 75.0f;
    static constexpr int   RINGS1 = 5, PER1 = 24, RINGS2 = 3, PER2 = 16;   // phase 2 (the user: "too unfair... less bullets so the player can move around through the swarm")
    // Phase 2's rings ease to MIN2 px/s faster: it slams from a new spot
    // each stride, and slow rings from several spots layered over a cornered
    // player left ~0 px gaps (the census bot).
    static constexpr float MIN2 = 25.0f;
    float step_t = 0.0f;
    int   step = 0;
    bool  slap_due = false;
    float walk_t = 0.0f;                         // phase 2: through the 4-frame walk, the slam on f3
    int   slap_frames() const { return hp > max_hp * (2.0f / 3.0f) ? 4 : hp > max_hp / 3.0f ? 3 : 2; }
    int   walk_frame() const { return (int)(walk_t / BEAT) % 4; }
    void at(float fx, float fy, float* ox, float* oy) const {   // art px (98x65, drawn 2x about its middle) -> screen
        *ox = x + (fx - 49.0f) * 2.0f; *oy = y + (fy - 32.5f) * 2.0f;
    }
    // The tail's splash: the middle of the dust burst on IMPACT (f6), or on
    // the walk's f3 in phase 2, as measured on the NES sheets, by facing D
    // DR R UR U UL L DL -- picked as the draw picks it, so it flips with the
    // mirror.
    void club(float px, float py, float* ox, float* oy) const {
        static const float S[8][2] = { {28.4f,56.8f}, {26.1f,57.9f}, {21.1f,57.6f}, {29.8f,57.2f},
                                       {35.4f,56.7f}, {67.2f,57.2f}, {75.9f,57.6f}, {70.9f,57.9f} };
        static const float W[8][2] = { {29.3f,57.4f}, {27.6f,57.9f}, {23.7f,57.7f}, {32.1f,57.9f},   // the walk's f3
                                       {35.1f,57.8f}, {64.9f,57.9f}, {73.3f,57.7f}, {69.4f,57.9f} };
        int f = facing_toward(px - x, py - y);
        int d = f == FACE_DOWN ? 0 : f == FACE_DOWN_RIGHT ? 1 : f == FACE_RIGHT ? 2 : f == FACE_UP_RIGHT ? 3
              : f == FACE_UP ? 4 : f == FACE_UP_LEFT ? 5 : f == FACE_LEFT ? 6 : 7;
        const float* p = ENRAGED ? W[d] : S[d];
        at(p[0], p[1], ox, oy);
    }
public:
    Dungavenhooter() : Enemy(320, 130, 680, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "DUNGAVENHOOTER"; }
    int         breath_frame()  const override { return -1; }      // none: all on the slap frame
    float       fire_interval() const override { return 0.0f; }    // every tick: 0.02 skipped some, the rings a tick after f6
    bool        free_movement() const override { return ENRAGED; }   // phase 2's walk: never paused (it slams mid-stride)
    bool        alt_pose()      const override { return ENRAGED; }   // phase 2: the walk sheet
    int         anim_frame()    const override {
        if (ENRAGED) return walk_frame();
        int n = slap_frames(); return IMPACT - n + 1 + (step < n ? step : n - 1);
    }
    void update(float dt, float px, float py) override {
        if (ENRAGED) {
            int f0 = walk_frame();
            walk_t = fmodf(walk_t + dt, 4.0f * BEAT);
            if (walk_frame() != f0 && walk_frame() == 3) slap_due = true;   // mid-stride, the club comes down
            float dx = px - x, dy = py - y, d = hypotf(dx, dy), sx, sy;
            club(px, py, &sx, &sy);                              // facing D the tail lands toward them: it needs room
            float sd = hypotf(px - sx, py - sy);
            if (d > 1.0f && sd < CLEAR + 10.0f) {                // crowded: backs off (else hugging it silences every slam)
                x -= dx / d * WALK_V * dt; y -= dy / d * WALK_V * dt;
            } else if (d > HOLD_R && sd > CLEAR + 30.0f) {      // re-closing, stopping while the splash still clears them
                float s = fminf(WALK_V * dt, d - HOLD_R);
                x += dx / d * s; y += dy / d * s;
            }
            x = fminf(fmaxf(x, X0), X1); y = fminf(fmaxf(y, Y0), Y1);
            return;
        }
        if ((step_t += dt) < 0.26f) return;
        step_t -= 0.26f;
        if (++step >= slap_frames()) step = 0;
        if (step == slap_frames() - 1) slap_due = true;          // the club comes down
    }
    int fire(float px, float py, BulletSpawn out[], int) override {
        if (!slap_due) return 0;
        slap_due = false;
        float cx, cy;
        club(px, py, &cx, &cy);
        if (hypotf(px - cx, py - cy) < CLEAR) return 0;          // never point-blank
        int n = 0, rings = ENRAGED ? RINGS2 : RINGS1, per = ENRAGED ? PER2 : PER1;
        float turn = aim_at(cx, cy, px, py);                     // the first, fastest ring has a shot on the player
        for (int r = 0; r < rings; r++)
            for (int i = 0; i < per; i++) {
                // Each ring a HALF step on (was a quarter): the ball lands
                // nearer a cornered player now, and where rings of two slaps
                // overlap, quarter steps left ~11 px gaps; halves leave ~29.
                BulletSpawn b = mk(turn + (i + r * 0.5f) * (TAU / per), 230.0f - r * 28.0f, 3.0f, 5.0f);
                b.accel = -140.0f; b.min_speed = 90.0f - r * 4.0f + (ENRAGED ? MIN2 : 0.0f);
                b.from = true; b.ox = cx; b.oy = cy;
                out[n++] = b;
            }
        return n;
    }
};

// The Loch Oich monster (A Book of Creatures): Loch Ness's smaller
// neighbour in the Great Glen, seen as a string of humps -- and with the
// head of a DOG on a long neck. UPPER tier, 600 HP, loch-brown bullets. BIG
// sheet: a dog's head on an eel's body, floating. Every shot leaves from the
// part of it that makes it (the user): its barking mouth, its humps. The page
// has no attacks or sounds: the barks, waves and drops are made up.
// SONIC WAVES are the fight (the user): a bullet hell, but a pretty and
// predictable one, made to be learned.
// It always faces down (the user), its head -- and its mouth, where every
// wave starts -- in the one place on its sprite (53x54, idle f1: the mouth at
// art px (36.5, 12)). Idle: rest, bark, settle; phase 2 swims them (alt).
// Phase 1 -- STATIONARY at the top of the loch (the user), barking without end:
//   Waves  -- every BARK (idle frame 1 of 3 at 260 ms: a bark every 0.78 s) a ring of 144 -- a WALL
//             where the player is -- rolls out of its barking mouth, cut by
//             four gaps; ring after ring the gaps turn on a step, so they
//             trace four SPIRAL corridors turning slowly round it -- follow
//             one. Every SPIN_FLIP s the turn reverses (count it).
//   Splash -- every SPLASH_EVERY s a hump breaks the water, by turns: two
//             drops off its top, ricocheting off the shores.
// Phase 2 (half HP): it SWIMS round the top of the loch (the user), still
//   facing down and barking all the way -- the spiral now carried about
//   with it, each wall 120 shots, not 144 (the user: less busy; the second,
//   counter-turning set of waves it once added is off). BOTH humps splash at
//   once (the user, 2026-12-03): four drops bouncing across the moving corridors.
// Made harder after the user's F4 run of 2026-10-31 (never hit, feel 1.5): the
// waves faster (118), corridors a shot narrower and turning quicker,
// splashes more often and faster.
// Again on 2026-11-01 (still never hit, rated 1, the player on the floor): the
// corridors three shots wide and turning 0.09 a bark -- they have to be walked.
class LochOich : public Enemy {
    static constexpr float SPIN = 0.10f, SPIN_FLIP = 6.0f, SPLASH_EVERY = 1.4f;   // 0.10 a bark (was 0.09 a bark every 0.7 s): the corridors turn as fast
    static constexpr float HOME_X = 320.0f, HOME_Y = 125.0f;   // phase 1's spot
    // Phase 2's swim: round the top, SWIM_RX either side, bobbing SWIM_RY.
    static constexpr float SWIM_RX = 200.0f, SWIM_RY = 22.0f, SWIM_W = 0.5f;
    // The tops of its humps (art px): the bark idle's, then the swim's by frame.
    static constexpr float HUMPS[2][2] = { { 12.0f, 35.0f }, { 24.5f, 30.0f } };
    static constexpr float SWIM_HUMPS[3][2][2] = { { { 12.0f, 35.0f }, { 24.5f, 30.0f } }, { { 12.0f, 32.0f }, { 24.5f, 27.0f } }, { { 11.5f, 33.0f }, { 24.0f, 32.0f } } };
    int   pose = 0;                                            // the idle frame on screen
    float splash_t = 0.0f;
    int   hump = 0;                                            // whose turn to splash
    float turn = 0.0f, spin = 1.0f, flip_t = 0.0f, swim_t = 0.0f;

    void at(float fx, float fy, float* ox, float* oy) const {   // art px (53x54, drawn 2x about its middle) -> screen
        *ox = x + (fx - 26.5f) * 2.0f; *oy = y + (fy - 27.0f) * 2.0f;
    }
    // Its barking mouth: the same spot whatever it does (it always faces down).
    void mouth(float* ox, float* oy) const { at(36.5f, 12.0f, ox, oy); }
    // A wave: a ring of `m` from (ox, oy) at `speed`, `gaps` evenly round it
    // (`gap_w` shots each) starting at `a0`.
    int wave(float ox, float oy, int m, int gaps, int gap_w, float a0, float speed, BulletSpawn out[]) const {
        int n = 0, per = m / gaps;
        for (int i = 0; i < m; i++) {
            if (i % per < gap_w) continue;                         // a gap
            BulletSpawn b = mk(a0 + i * (TAU / m), speed, 2.5f, 5.0f);
            b.from = true; b.ox = ox; b.oy = oy;
            out[n++] = b;
        }
        return n;
    }
public:
    LochOich() : Enemy(320, 125, 600, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "LOCH OICH MONSTER"; }
    int         breath_frame()  const override { return 1; }       // head up, barking (the 3-frame sheet: old 2)
    float       fire_interval() const override { return 0.05f; }   // the splashes on their own clock
    int         move_facing()   const override { return FACE_DOWN; }   // always looking down (the user)
    bool        free_movement() const override { return ENRAGED; }     // phase 2's swim: the user's
    bool        alt_pose()      const override { return ENRAGED; }     // ...and its swim sheet
    int on_idle_frame(int frame, float, float, BulletSpawn[], int) override { pose = frame; return 0; }
    void update(float dt, float, float) override {
        splash_t += dt; flip_t += dt;
        if (flip_t >= SPIN_FLIP) { flip_t = 0.0f; spin = -spin; } // the spiral turns back
        if (!ENRAGED) { x = HOME_X; y = HOME_Y; return; }       // still
        // Swimming round the top: eased in from its spot (the swim starts
        // where it is), side to side, bobbing.
        swim_t += dt;
        float ease = fminf(swim_t / 1.5f, 1.0f);
        x = HOME_X + SWIM_RX * ease * sinf(swim_t * SWIM_W);
        y = HOME_Y + SWIM_RY * ease * sinf(swim_t * SWIM_W * 2.2f);
    }
    int breathe(float, float, BulletSpawn out[], int) override {
        // A bark: the main wave -- a wall, spiralling -- out of its open mouth.
        float ox, oy;
        mouth(&ox, &oy);
        turn += SPIN * spin;
        return wave(ox, oy, ENRAGED ? 120 : 144, 4, 3, turn, 118.0f, out);   // swimming: a thinner wall (the user: less busy, then a bit more)
    }
    int fire(float, float, BulletSpawn out[], int max) override {
        int n = 0;
        if (splash_t >= SPLASH_EVERY && n + 4 <= max) {           // a hump breaks the water; phase 2, both
            splash_t = 0.0f;
            for (int h = 0; h < 2; h++) {
                if (!ENRAGED && h != hump) continue;
                float hx, hy, a = ernd() * TAU;
                const float* top = ENRAGED ? SWIM_HUMPS[pose][h] : HUMPS[h];
                at(top[0], top[1], &hx, &hy);
                for (int i = 0; i < 2; i++) {
                    BulletSpawn b = mk(a + i * PI, 110.0f, 3.0f, 5.0f);
                    b.from = true; b.ox = hx; b.oy = hy;
                    b.bouncing = true;                             // skipping off the shores
                    out[n++] = b;
                }
            }
            hump ^= 1;
        }
        return n;
    }
};

// The hoga (A Book of Creatures): a lake beast of Mexico, "the size of a seal
// or porpoise", "highly aggressive"; when swimming it "seems to change color
// from red to yellow to green". The page gives it a hog's head; the bull head
// and horns are this game's (the user, 2026-12-03: keep them), and the page
// has no attacks, so the spirals and bellow are made up. UPPER tier, 620 HP,
// lake-blue bullets. 52x40 drawn 2x, front only. Every shot leaves from the
// part of it that makes it (the user): its horn tips, its mouth.
// The user, 2026-12-03: "make the screen dense then swim to a new position
// and do the same for a couple seconds"; all its shots one colour.
// Both phases, over and over:
//   Dense -- HOLD_T s in place, both attacks at once:
//     Horns  -- a SPINNING spawner on each horn (the user): ARMS1 spiral arms
//               from each, the left horn's turning one way, the right's the
//               other, the arms crossing into a turning lattice.
//     Bellow -- idle frame 2: a ring of 40 from its mouth.
//   Swim  -- SWIM_T s along a weaving line to a new spot, holding its fire,
//            turned the way it goes: the shots thin out and the next spot
//            can be read. Its path keeps KEEP_R from the player.
// Phase 2 (half HP): ARMS2 arms a horn, turning the other way each new spot;
//   the bellow is two rings, the second slower and half a step over; and it
//   swims faster and further.
class Hoga : public Enemy {
    static constexpr float ARM_EVERY = 0.08f, SPIN = 0.55f;   // spin x interval <= ~0.045 rad: the arms are walls at range, the lattice real cells (the tester)
    static constexpr int   ARMS1 = 4, ARMS2 = 5;
    static constexpr float HOLD_T = 2.6f, SWIM_T1 = 1.3f, SWIM_T2 = 1.04f;   // s: 2.6 = two idle loops, always two bellows
    static constexpr float SWIM_D1 = 150.0f, SWIM_D2 = 190.0f, WEAVE = 22.0f;
    static constexpr float KEEP_R = 170.0f, BOX_X0 = 100.0f, BOX_X1 = ARENA_W - 100.0f, BOX_Y0 = ARENA_TOP + 70.0f, BOX_Y1 = 225.0f;
    float arm_t = 0.0f, spin = 0.0f, spin_dir = 1.0f, t = 0.0f;
    float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
    bool  swimming = false, left = false;    // left: turned to face left (the art mirrored)
    // Art px on the 52x40 frame: its horn tips (left, right; their row by idle
    // frame, the head nodding), its mouth (frame 2, open).
    static constexpr float HORN_LX = 25.0f, HORN_RX = 49.0f, HORN_Y[5] = { 4.0f, 2.0f, 1.0f, 2.0f, 3.0f };
    static constexpr float MOUTH[2] = { 37.0f, 31.8f };
    int   pose = 0;                          // the idle frame on screen

    void at(const float p[2], float* ox, float* oy) const {     // art px (52x40, drawn 2x about its middle, mirrored facing left) -> screen
        float fx = left ? 51.0f - p[0] : p[0];
        *ox = x + (fx + 0.5f - 26.0f) * 2.0f; *oy = y + (p[1] + 0.5f - 20.0f) * 2.0f;
    }
    float swim_t() const { return ENRAGED ? SWIM_T2 : SWIM_T1; }
    // Where to swim: far enough to be a move, its whole path clear of the player.
    void swim_off(float px, float py) {
        x0 = x; y0 = y; x1 = x; y1 = y;
        float want = ENRAGED ? SWIM_D2 : SWIM_D1;
        for (int k = 0; k < 40; k++) {
            float qx = BOX_X0 + ernd() * (BOX_X1 - BOX_X0), qy = BOX_Y0 + ernd() * (BOX_Y1 - BOX_Y0);
            if (hypotf(qx - x, qy - y) < want) continue;
            float f = 0.0f, dx = qx - x, dy = qy - y, l2 = dx * dx + dy * dy;
            f = fminf(fmaxf(((px - x) * dx + (py - y) * dy) / l2, 0.0f), 1.0f);
            if (hypotf(px - (x + dx * f), py - (y + dy * f)) < KEEP_R + WEAVE) continue;
            x1 = qx; y1 = qy;
            break;
        }
        left = x1 < x0 - 1.0f ? true : x1 > x0 + 1.0f ? false : left;
        swimming = true; t = 0.0f;
    }
public:
    Hoga() : Enemy(320, 125, 620, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "HOGA"; }
    int         breath_frame()  const override { return 2; }       // head lifted, bellowing
    bool        mirror_sprite() const override { return left; }
    bool        free_movement() const override { return true; }   // its swims are the motion
    int on_idle_frame(int frame, float, float, BulletSpawn[], int) override { pose = frame; return 0; }
    float       fire_interval() const override { return 0.02f; }   // the streams on their own clock
    void update(float dt, float px, float py) override {
        t += dt;
        if (!swimming) {
            arm_t += dt;
            spin += SPIN * spin_dir * dt;
            if (t >= HOLD_T) swim_off(px, py);
            return;
        }
        arm_t = 0.0f;                                            // swimming: no shots owed
        float k = fminf(t / swim_t(), 1.0f), e = k * k * (3.0f - 2.0f * k);
        float dx = x1 - x0, dy = y1 - y0, len = hypotf(dx, dy) + 0.001f;
        float w = WEAVE * sinf(k * PI * 3.0f) * sinf(PI * k);    // weaving across its line, like a fish
        x = x0 + dx * e - dy / len * w;
        y = y0 + dy * e + dx / len * w;
        if (k >= 1.0f) {
            x = x1; y = y1; swimming = false; t = 0.0f;
            if (ENRAGED) spin_dir = -spin_dir;                   // phase 2: the spirals turn the other way here
        }
    }
    int fire(float, float, BulletSpawn out[], int max) override {
        if (swimming) return 0;
        int n = 0;
        float hx[2], hy[2];
        const float hl[2] = { HORN_LX, HORN_Y[pose] }, hr[2] = { HORN_RX, HORN_Y[pose] };
        at(hl, &hx[0], &hy[0]); at(hr, &hx[1], &hy[1]);
        int arms = ENRAGED ? ARMS2 : ARMS1;
        while (arm_t >= ARM_EVERY && n + 2 * arms <= max) {
            arm_t -= ARM_EVERY;
            for (int h = 0; h < 2; h++)                          // left horn one way, right horn the other
                for (int k = 0; k < arms; k++) {
                    BulletSpawn b = mk((h ? -spin : spin) + k * (TAU / arms), 105.0f, 2.5f, 5.0f);
                    b.from = true; b.ox = hx[h]; b.oy = hy[h];
                    out[n++] = b;
                }
        }
        return n;
    }
    int breathe(float, float, BulletSpawn out[], int) override {
        if (swimming) return 0;
        float ox, oy, turn = ernd() * TAU;
        at(MOUTH, &ox, &oy);
        int n = 0, rings = ENRAGED ? 2 : 1;
        for (int r = 0; r < rings; r++)
            for (int i = 0; i < 40; i++) {
                BulletSpawn b = mk(turn + (i + r * 0.5f) * (TAU / 40), r ? 100.0f : 130.0f, 3.0f, 5.0f);
                b.from = true; b.ox = ox; b.oy = oy;
                out[n++] = b;
            }
        return n;
    }
};

// Zankallala (Hausa folklore, A Book of Creatures): a TINY, boastful
// trickster who rides a jerboa, leans on a snake for a walking stick, wears
// scorpions for spurs and a swarm of bees for a hat, with birds following
// to sing its praises -- swallowed three times by the man-eating Dodo, it
// burst out through its head. UPPER tier, 630 HP, bee-gold bullets. MEDIUM
// sheet, redrawn 2026-10-12 after the user's reference, four drawn
// directions: 10 idle frames of 130 ms (the old loop's 1.3 s; frames 3 and 4
// the boast, its snake staff raised); flap = 78_zankallala_run, the jerboa
// bounding, the staff levelled ahead. Every shot leaves from the part of it
// that makes it (the user): its bee hat, its snake staff, its scorpion spurs.
// Phase 1:
//   Run    -- VERY FAST (the user): it stands a beat, turns to a new spot,
//             and its staff shoots a LASER out ahead along the way it's
//             about to go (the user) -- harmless as it shoots out (AIM_T s,
//             the warning), hot while it bounds down it at RUN_SPEED -- then
//             it fades as it lands.
//   Bees   -- its hat sheds bees all the while it runs: pairs flying out to
//             both sides of its run, buzzing gently -- a ladder in its wake.
// Every shot goes at about the same pace, SPEED (the user): pretty to watch.
//   Boast  -- standing, as it raises its staff (idle frame BOAST_FRAME): the birds'
//             praise-song, a SUN coming down (the user) -- a ring of notes
//             with eight rays round it, sinking from the staff's tip and
//             slowly swelling as it falls.
//   Spurs  -- landing from a run, its scorpion spurs sting: a fan of 5 at
//             the player from its feet.
//   Birds  -- landing too, the birds that follow it dive (the page: they
//             "attack his enemies"; the user, 2026-12-03: add them): BIRDS
//             shots flash along the top edge, home for BIRD_HOME s, then fly
//             straight on -- step aside late.
// The page has no other attacks: the lasers, suns, bees and stings are made up.
// Phase 2 (half HP) -- it bounds back to the middle and stays (the user):
//   Laser sun -- one at a time, a sun forms from a ball at its staff's tip,
//             ALL laser (the user): a giant glowing ball in the lasers' own
//             bands (harmless) with SUN_RAYS rays reaching right across the
//             screen, harmless as they shoot out, then hot -- spinning
//             constantly as the sun sinks down the screen: walk a gap round
//             with it. Near the bottom it dies away -- rays breaking up, the
//             ball shrinking -- then the next.
//   Swarm  -- all the while its bee hat swarms: bees streaming off it in a
//             turning spiral, buzzing.
//   Birds  -- dive every BIRD_EVERY s while the laser sun is hot: two dodges
//             at once.
class Zankallala : public Enemy {
    static constexpr float BEE_EVERY = 0.07f, AIM_T = 0.45f, FADE_T = 0.25f, SUN_FORM = 0.7f;
    static constexpr float SPEED = 100.0f;   // every shot about the same pace (the user): calm, pretty to watch
    static constexpr float CLEAR = 60.0f;    // no shot starts this near the player
    static constexpr int   BIRDS = 3;
    static constexpr float BIRD_HOME = 1.2f, BIRD_EVERY = 2.6f, BIRD_CLEAR = 130.0f;   // none appear this near the player
    float bird_t = 0.0f;
    enum State { STAND, AIM, RUN, HOME, CENTRE };
    static constexpr float HOME_X = 320.0f, HOME_Y = 150.0f;
    static constexpr int   SUN_RAYS = 6;
    static constexpr float SUN_R = 26.0f, RAY_LEN = 800.0f, SUN_GAP = 0.4f;   // rays cross the whole screen
    static constexpr float SUN_BALL = 34.0f;  // its middle: a glowing ball in the lasers' own bands (harmless)
    // The rays spin CONSTANTLY (the user), hot once formed -- fast (the
    // user): a walking player rides a gap round within ~230 px of the ball.
    static constexpr float SUN_SPIN = 0.7f;
    static constexpr float SUN_END_Y = ARENA_H - 70.0f, SUN_FADE = 0.45f;   // it dies away here, before reaching the edge (the user)
    State state = STAND;
    bool  landed = false;
    float t = 0.0f, bee_t = 0.0f, tx = 320.0f, ty = 140.0f;
    float bx = 0.0f, by = 0.0f, fade = -1.0f;   // the laser's far end (latched), its fade after landing
    int   run_face = FACE_DOWN;
    // Phase 2's laser sun: where it started, how long it's been sinking
    // (-1 = none yet / between suns), the turn it started at.
    float sun_x = 0.0f, sun_y = 0.0f, sun_age = -1.0f, sun_wait = 0.0f, swarm_a = 0.0f;
    bool  sun_new = false;
    float ray_rot = 0.0f;                    // the rays' turn
    float sun_fade = -1.0f;                  // dying away at the bottom (-1 = not yet)

    float run_speed() const { return ENRAGED ? 460.0f : 380.0f; }
    float stand_t()   const { return ENRAGED ? 0.9f : 1.3f; }
    void at(float fx, float fy, float* ox, float* oy) const {   // art px (58x53, drawn 2x about its middle) -> screen
        *ox = x + (fx - 29.0f) * 2.0f; *oy = y + (fy - 26.5f) * 2.0f;
    }
    // The sheet's cell for a facing: D DR R UR U UL L DL. Three views are
    // drawn; a diagonal below it shows the front, one above it the side, the
    // left ones mirrored -- the tables below are per cell.
    static int cell(int f) {
        return f == FACE_DOWN ? 0 : f == FACE_DOWN_RIGHT ? 1 : f == FACE_RIGHT ? 2 : f == FACE_UP_RIGHT ? 3
             : f == FACE_UP ? 4 : f == FACE_UP_LEFT ? 5 : f == FACE_LEFT ? 6 : 7;
    }
    static bool side_on(int d) { return d == 2 || d == 3 || d == 5 || d == 6; }
    static constexpr int BOAST_FRAME = 2;    // the idle frame its staff is full up (the 5-frame sheet: old 3)
    int idle_f = 0;                          // the idle frame shown
    // How far the dash frame shown has it off the ground, art px.
    float hop() const {
        static const float UP[4] = { 0, 4, 7, 2 };
        return state == RUN || state == HOME ? UP[(int)(flap_phase() * 4.0f) & 3] : 0.0f;
    }
    // Four drawn directions (the user): it runs facing the nearer axis.
    static int axis_facing(float dx, float dy) {
        return fabsf(dx) > fabsf(dy) ? (dx > 0.0f ? FACE_RIGHT : FACE_LEFT) : (dy > 0.0f ? FACE_DOWN : FACE_UP);
    }
    // The tip of its snake staff as drawn, facing `f`: standing, where the
    // idle frame shown has it (raised on frames 2-5); running, on the dash
    // sheet, levelled ahead from the side and riding its bounds.
    void staff(int f, float* ox, float* oy) const {
        static const float IX[8] = { 44, 44, 36, 36, 14, 22, 22, 14 };   // idle sheet
        static const float RX[8] = { 44, 44, 48, 48, 14, 10, 10, 14 };   // dash sheet
        static const float RAISED[5] = { 0, 2, 5, 0, 0 };   // old frames 0 2 3 6 8
        int d = cell(f);
        if (state == RUN || state == HOME) at(RX[d], (side_on(d) ? 19.5f : 13.5f) - hop(), ox, oy);
        else at(IX[d], 13.5f - RAISED[idle_f % 5], ox, oy);
    }
    // The middle of its beehive hat, facing `f`.
    void hat(int f, float* ox, float* oy) const {
        static const float HX[8] = { 29.5f, 29.5f, 26.5f, 26.5f, 29.5f, 31.5f, 31.5f, 28.5f };
        at(HX[cell(f)], 15.5f - hop(), ox, oy);
    }
    // The birds dive: BIRDS of them, spread along the top edge.
    int birds(float px, float py, BulletSpawn out[], int max) const {
        int n = 0;
        for (int k = 0; k < BIRDS && n < max; k++) {
            float ox = ARENA_W * (k + 0.25f + 0.5f * ernd()) / BIRDS, oy = ARENA_TOP + 8.0f;
            if (hypotf(px - ox, py - oy) < BIRD_CLEAR) continue;
            BulletSpawn b = mkh(aim_at(ox, oy, px, py), SPEED, 3.0f, 5.0f, BIRD_HOME);
            b.from = true; b.ox = ox; b.oy = oy; b.flash_in = true;
            out[n++] = b;
        }
        return n;
    }
public:
    Zankallala() : Enemy(320, 140, 630, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "ZANKALLALA"; }
    bool        free_movement() const override { return true; }   // its runs at full speed: the movement rule held them to a crawl
    int         breath_frame()  const override { return BOAST_FRAME; }   // the boast, staff raised
    int on_idle_frame(int frame, float, float, BulletSpawn[], int) override { idle_f = frame; return 0; }   // the frame its staff is read on
    float       fire_interval() const override { return 0.02f; }   // bees and spurs on their own clocks
    int   move_facing() const override { return state == STAND || state == CENTRE ? -1 : run_face; }
    float flap_phase()  const override { return state == RUN || state == HOME ? fmodf(t / 1.04f, 1.0f) : -1.0f; }   // the run, 260 ms a pose
    // Its idle loop is 1.3 s, one boast, and a stop at least that long: every stop boasts.
    int telegraphs(TeleLine out[], int max) const override {
        if (state == CENTRE) {
            // The laser sun's rays, out from its ring, turning as it sinks.
            if (sun_age < 0.0f || max < SUN_RAYS + 1) return 0;
            float k = fminf(sun_age / SUN_FORM, 1.0f); k = 1.0f - (1.0f - k) * (1.0f - k);
            float cy = fminf(sun_y + SPEED * sun_age, SUN_END_Y);
            float fade = sun_fade < 0.0f ? 0.0f : fminf(sun_fade / SUN_FADE, 1.0f);   // dying away: rays break up, the ball shrinks
            for (int r = 0; r < SUN_RAYS; r++) {                 // the rays, out from the ball's edge
                float a = ray_rot + (r + 0.5f) * (TAU / SUN_RAYS);
                float r0 = SUN_BALL * k * 0.8f;
                TeleLine L{ sun_x + cosf(a) * r0, cy + sinf(a) * r0,
                            sun_x + cosf(a) * (r0 + RAY_LEN * k), cy + sinf(a) * (r0 + RAY_LEN * k) };
                L.stage = sun_age < SUN_FORM ? 0 : fade > 0.0f ? 2 : 1;
                L.fade = fade;
                L.hurt_w = sun_age < SUN_FORM || fade >= 0.33f ? 0.0f : 5.0f;
                out[r] = L;
            }
            TeleLine ball{ sun_x, cy, sun_x, cy };                // the ball, drawn over the rays' roots
            ball.stage = 1; ball.orb = SUN_BALL * k * (1.0f - fade);
            out[SUN_RAYS] = ball;
            return SUN_RAYS + 1;
        }
        // The laser ahead of its run, from its staff's tip.
        if (max < 1 || state == HOME || (state == STAND && fade < 0.0f)) return 0;
        float sx, sy;
        staff(run_face, &sx, &sy);
        TeleLine L{ sx, sy, bx, by };
        if (state == AIM) {                                      // shooting out: harmless
            float k = fminf(t / AIM_T, 1.0f); k = 1.0f - (1.0f - k) * (1.0f - k);
            L.x1 = sx + (bx - sx) * k; L.y1 = sy + (by - sy) * k;
            L.stage = 0;
        } else if (state == RUN) {
            L.stage = 1; L.hurt_w = 5.0f;
        } else {                                                 // landed: fading
            L.stage = 2; L.fade = fminf(fade / FADE_T, 1.0f);
            L.hurt_w = L.fade < 0.33f ? 5.0f : 0.0f;
        }
        out[0] = L;
        return 1;
    }
    void update(float dt, float px, float py) override {
        t += dt;
        if (fade >= 0.0f && (fade += dt) >= FADE_T) fade = -1.0f;
        if (ENRAGED && (state == STAND || state == AIM)) {      // phase 2: back to the middle
            state = HOME; t = 0.0f; tx = HOME_X; ty = HOME_Y; fade = -1.0f;
            run_face = axis_facing(tx - x, ty - y);
        }
        if (state == HOME) {
            float dx = tx - x, dy = ty - y, d = hypotf(dx, dy), st = run_speed() * dt;
            if (d <= st) { x = tx; y = ty; state = CENTRE; t = 0.0f; sun_wait = 0.0f; }
            else { x += dx / d * st; y += dy / d * st; }
            return;
        }
        if (state == CENTRE) {
            bee_t += dt;
            bird_t += sun_age >= SUN_FORM && sun_fade < 0.0f ? dt : 0.0f;   // only while the sun is hot
            if (sun_age >= 0.0f) {
                sun_age += dt;
                ray_rot += SUN_SPIN * dt;                            // spinning, always
                if (sun_fade < 0.0f && sun_y + SPEED * sun_age >= SUN_END_Y) sun_fade = 0.0f;   // low enough: it dies away
                if (sun_fade >= 0.0f && (sun_fade += dt) >= SUN_FADE) { sun_age = -1.0f; sun_fade = -1.0f; sun_wait = 0.0f; }
            } else if ((sun_wait += dt) >= SUN_GAP) {             // the next sun forms at its staff's tip
                staff(facing_toward(px - x, py - y), &sun_x, &sun_y);
                sun_age = 0.0f; ray_rot = ernd() * TAU; sun_new = true;
            }
            return;
        }
        if (state == STAND) {
            if (t >= stand_t()) {
                // A new spot in the upper two thirds, well clear of the player;
                // the laser reaches 60 px on past it.
                for (int k = 0; k < 12; k++) {
                    tx = 70.0f + ernd() * (ARENA_W - 140.0f);
                    ty = ARENA_TOP + 50.0f + ernd() * 200.0f;
                    if (hypotf(tx - px, ty - py) > 160.0f && hypotf(tx - x, ty - y) > 120.0f) break;
                }
                run_face = axis_facing(tx - x, ty - y);
                float dx = tx - x, dy = ty - y, d = hypotf(dx, dy) + 1e-3f;
                bx = tx + dx / d * 60.0f; by = ty + dy / d * 60.0f;
                state = AIM; t = 0.0f;
            }
            return;
        }
        if (state == AIM) {
            if (t >= AIM_T) { state = RUN; t = 0.0f; }
            return;
        }
        bee_t += dt;
        float dx = tx - x, dy = ty - y, d = hypotf(dx, dy), st = run_speed() * dt;
        if (d <= st) { x = tx; y = ty; state = STAND; landed = true; t = 0.0f; fade = 0.0f; }
        else { x += dx / d * st; y += dy / d * st; }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (state == CENTRE) {
            sun_new = false;
            while (bee_t >= BEE_EVERY * 0.6f && n < max) {        // the swarm: a turning spiral off its hat
                bee_t -= BEE_EVERY * 0.6f;
                swarm_a += 0.55f;
                float hx, hy;
                hat(facing_toward(px - x, py - y), &hx, &hy);
                BulletSpawn b = mk(swarm_a, SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = hx; b.oy = hy;
                b.zig = 0.25f; b.zig_every = 0.2f;
                if (hypotf(px - hx, py - hy) >= CLEAR) out[n++] = b;
            }
            if (bird_t >= BIRD_EVERY) { bird_t = 0.0f; n += birds(px, py, out + n, max - n); }
            return n;
        }
        float bee = ENRAGED ? BEE_EVERY * 0.7f : BEE_EVERY;
        while (state == RUN && bee_t >= bee && n + 2 <= max) {   // bees off its hat
            // A pair, out to both sides of its run -- a tidy ladder of bees
            // left in its wake, buzzing gently.
            bee_t -= bee;
            float hx, hy, run = atan2f(ty - y, tx - x);
            hat(run_face, &hx, &hy);
            for (int side = -1; side <= 1; side += 2) {
                BulletSpawn b = mk(run + side * PI / 2, SPEED, 2.5f, 5.0f);
                b.from = true; b.ox = hx; b.oy = hy;
                b.zig = 0.25f; b.zig_every = 0.2f;                 // buzzing
                if (hypotf(px - hx, py - hy) >= CLEAR) out[n++] = b;
            }
        }
        if (landed && n + 5 <= max) {                            // its spurs sting, landing
            landed = false;
            float fx, fy;
            at(29.0f, 50.0f, &fx, &fy);
            float a = aim_at(fx, fy, px, py);
            for (int k = -2; k <= 2; k++) {
                BulletSpawn b = mk(a + k * 0.16f, SPEED, 3.0f, 5.0f);
                b.from = true; b.ox = fx; b.oy = fy;
                if (hypotf(px - fx, py - fy) >= CLEAR) out[n++] = b;
            }
            n += birds(px, py, out + n, max - n);
        }
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int) override {
        if (state != STAND || ENRAGED) return 0;
        // The praise-song: a SUN coming down -- formed from a condensed ball
        // at the staff's tip, every note bursting out to its place in the
        // ring or a ray within SUN_FORM s and easing to a slow swell there,
        // the whole sun sinking and turning slowly as it falls (the user).
        float sx, sy;
        staff(facing_toward(px - x, py - y), &sx, &sy);
        if (hypotf(px - sx, py - sy) < CLEAR) return 0;
        int n = 0, ring = ENRAGED ? 22 : 18, rays = ENRAGED ? 12 : 8;
        // ...flying at where the player is now (the user), not just down.
        float aim = aim_at(sx, sy, px, py), turn = ernd() * TAU;
        float fvx = cosf(aim) * SPEED, fvy = sinf(aim) * SPEED;
        auto shot = [&](float a, float r) {
            float v0 = 2.0f * r / SUN_FORM;                       // there in SUN_FORM s, then easing
            BulletSpawn b = mk(a, v0, 3.0f, 5.0f);
            b.from = true; b.ox = sx; b.oy = sy;
            b.accel = -v0 / SUN_FORM; b.min_speed = 8.0f * r / 26.0f;
            b.orbit_w = 0.25f; b.orbit_vx = fvx; b.orbit_vy = fvy;
            out[n++] = b;
        };
        for (int i = 0; i < ring; i++) shot(turn + i * (TAU / ring), 26.0f);
        for (int k = 0; k < rays; k++)
            for (int j = 0; j < 3; j++) shot(turn + (k + 0.5f) * (TAU / rays), 38.0f + j * 9.0f);
        return n;
    }
};

// Ugjuknarpak (Alaskan Inuit, A Book of Creatures,
// abookofcreatures.com/2020/10/26/ugjuknarpak): "like a field mouse in
// appearance", a giant one, with "impenetrable skin" and "long fangs"; it
// "would pounce upon them", its "long, prehensile tail" "coiled around its
// prey". UPPER tier, 650 HP, ice-grey bullets. Front only, reared up on its
// hind legs (the user). Every shot leaves from the part of it that makes it
// (the user). It SCRATCHES BULLETS EVERYWHERE (the user): four parallel claw
// streaks, three shots long, flying together. The pounce and the tail are the
// page's; their shots, the claws and the bite's burst are made up.
// Phase 1 (one idle loop is 1.3 s):
//   Swipe  -- each time a paw comes up (frames 1 and 3): SWIPE_N scratches out
//             of the paw, fanned at the player. Move between the streaks.
//   Bite   -- jaws widest (frame 2): BITE_DIRS scratches all round. Find the gap.
//   Tail   -- settling (frame 4): a whip of shots off its tail's tip, swept
//             across the player and curving. Step round it.
//   Pounce -- every POUNCE_LOOPS loops, one loop long: it crouches, shaking, then leaps at where
//             the player stands as it leaves the ground (the next one back
//             up top, no shake), landing with a ring of shots with four
//             gaps (Pounce). Its crouch is the warning, leaning left or right
//             the way it will jump (the user: sprite poses, no jump lines).
//             Move off, then slip through a gap.
// Phase 2 (half HP): scratches CURVE, the left paw's one way and the right
//   paw's the other (the bite's alternating), it pounces every other loop, and
//   its tail whips as it lands: the ring and the whip dodged together.
class Ugjuknarpak : public Enemy {
    static constexpr float SPEED = 118.0f;
    static constexpr int   SWIPE_N = 3, BITE_DIRS = 10;
    static constexpr float SWIPE_FAN = 0.3f, CURVE = 0.45f;   // rad between a swipe's scratches; phase 2's curve, rad/s
    static constexpr float LEAN_MIN = 40.0f;                  // a jump this far sideways leans that way
    static constexpr int   WHIP_N = 14;
    static constexpr float WHIP_EVERY = 0.035f, WHIP_SWEEP = 0.8f, WHIP_CURVE = 0.5f;
    static constexpr float CLEAR = 80.0f;                     // no shot starts this near the player
    Pounce pounce{ 80.0f, ARENA_TOP + 70.0f, 290.0f, 260.0f };   // lands 80 px in, no lower than 290; leaps 260 px at most
    int   loops = 0, whip_left = 0, whip_side = 1;
    bool  landed = false, second = false;
    float whip_t = 0.0f, whip_a = 0.0f;

    void at(float fx, float fy, float* ox, float* oy) const {   // art px (64x65, drawn 2x about its middle) -> screen
        *ox = x + (fx - 32.0f) * 2.0f; *oy = y + (fy - 32.5f) * 2.0f;
    }
    void tail(float* ox, float* oy) const { at(pounce.state == Pounce::LAND ? 13.0f : 5.0f, pounce.state == Pounce::LAND ? 44.0f : 47.0f, ox, oy); }
    int pounce_loops() const { return ENRAGED ? 1 : 2; }       // loops stood between pounces
    void start_whip(float px, float py) {
        float ox, oy;
        tail(&ox, &oy);
        whip_left = WHIP_N; whip_t = 0.0f; whip_side = -whip_side;
        whip_a = aim_at(ox, oy, px, py);                       // latched: the sweep passes over where they stood
    }
public:
    Ugjuknarpak() : Enemy(320, 130, 650, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "UGJUKNARPAK"; }
    int         breath_frame()  const override { return 2; }       // the bite, jaws widest
    float       fire_interval() const override { return 0.02f; }   // the ring and the whip on their own clocks
    bool        free_movement() const override { return true; }    // its pounces at full speed
    // The pounce sheet's side: its crouch leans the way it will jump.
    int         move_facing()   const override {
        return pounce.standing() || fabsf(pounce.tx - pounce.x0) < LEAN_MIN ? FACE_DOWN : pounce.tx > pounce.x0 ? FACE_RIGHT : FACE_LEFT;
    }
    bool        winding_up()    const override { return pounce.winding_up(); }
    bool        alt_pose()      const override { return !pounce.standing(); }
    int         anim_frame()    const override { return pounce.frame(); }
    void update(float dt, float px, float py) override {
        whip_t += dt;
        if (ENRAGED && !second) { second = true; loops = 0; }       // a whole loop stood before its first pounce there
        if (pounce.update(dt, &x, &y, px, py)) { landed = true; if (ENRAGED) start_whip(px, py); }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        if (landed) {                                          // the ring, from its feet, gaps turned at random
            landed = false;
            float ox, oy;
            at(32.0f, 60.0f, &ox, &oy);
            n += Pounce::landing_ring(ox, oy, px, py, CLEAR, SPEED, out, max);
        }
        while (whip_left > 0 && whip_t >= WHIP_EVERY && n < max) {
            whip_t -= WHIP_EVERY;
            float ox, oy, k = 1.0f - 2.0f * (WHIP_N - whip_left) / (WHIP_N - 1);   // 1 to -1 across the sweep
            whip_left--;
            tail(&ox, &oy);
            if (hypotf(px - ox, py - oy) < CLEAR) continue;
            BulletSpawn b = mk(whip_a + whip_side * k * WHIP_SWEEP, SPEED, 3.0f, 5.0f);
            b.from = true; b.ox = ox; b.oy = oy;
            b.orbit_w = whip_side * WHIP_CURVE;
            out[n++] = b;
        }
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int max) override {
        if (!pounce.standing()) return 0;
        if (frame == 0 && loops >= pounce_loops()) { loops = 0; pounce.start(x, y, px, py); return 0; }
        if (frame == 4) { loops++; if (!ENRAGED) start_whip(px, py); return 0; }
        if (frame != 1 && frame != 3) return 0;
        // A paw up: a fan of scratches raked at the player.
        float cx, cy;
        at(frame == 1 ? 11.0f : 51.5f, frame == 1 ? 6.0f : 17.0f, &cx, &cy);
        if (hypotf(px - cx, py - cy) < CLEAR) return 0;
        float a = aim_at(cx, cy, px, py), curve = ENRAGED ? (frame == 1 ? CURVE : -CURVE) : 0.0f;
        int n = 0;
        for (int k = 0; k < SWIPE_N && n + 12 <= max; k++) n += scratch_shots(cx, cy, a + (k - (SWIPE_N - 1) * 0.5f) * SWIPE_FAN, SPEED, curve, out + n);
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int max) override {
        // The bite: scratches burst from its jaws all round, set between the swipe's.
        if (!pounce.standing()) return 0;
        float ox, oy;
        at(31.0f, 26.0f, &ox, &oy);
        if (hypotf(px - ox, py - oy) < CLEAR) return 0;
        float a = aim_at(ox, oy, px, py) + PI / BITE_DIRS;
        int n = 0;
        for (int k = 0; k < BITE_DIRS && n + 12 <= max; k++)
            n += scratch_shots(ox, oy, a + k * (TAU / BITE_DIRS), SPEED, ENRAGED ? ((k & 1) ? -CURVE : CURVE) : 0.0f, out + n);
        return n;
    }
};

// Bes kotak, the Jah Hut "box spirit" (A Book of Creatures,
// abookofcreatures.com/2020/11/23/bes-kotak): "box-like in appearance", "a
// river spirit that lives in the muddy hollows of rivers". When someone dives
// in after fish it "presses or sits on that person, causing them to become
// heavy, sink into the mud, and drown". UPPER tier, 660 HP, eye-gold bullets.
// 56x53 drawn 2x, front only (the user, 2026-12-12): a floating wooden box
// with a lid, glowing eyes and stubby hands. Every shot leaves from the part
// of it that makes it (the user). The sit and the mud's weight are the
// page's; the boxes, the blocks and throwing the mud are made up.
// BOXES all the way: its gold shots fly in square formations, all at SPEED.
// Phase 1 -- it floats in place (one idle loop is 1.3 s):
//   Lid    -- as the lid lifts (frame 2): BOXES1 hollow spinning squares of 12
//             burst out of the open box all round, one straight at the player.
//             Slip between them.
//   Sink   -- as the lid slams shut (frame 3) it knocks a heavy BLOCK out of
//             its bottom: a solid 3x3 that HOMES for HOME_T s (the user).
//             Sidestep it late.
//   Mud    -- mouth gaping (frame 4): the glue cone (glue_spit; the user,
//             2026-12-12: both phases) -- a hit is a crawl, and the next block
//             is already coming.
// Phase 2 (half HP) -- it SITS ON YOU (the user, 2026-12-12), over and over:
//   STANDS loops of twelve boxes, every other one turning the other way, and
//     blocks in pairs, with mud in the first loop only;
//   Sit    -- one loop long: it heaves up, SHAKING (the warning; the user), then
//             glides to where the player stands as it sets off, and drops: a
//             ring with four gaps (Pounce). The next sit goes back up top, no
//             shake. No other shots
//             leave while it's up. Move off, then through a gap.
// IN SYNC (the user, 2026-12-12): every volley leaves on its pose, one a loop,
//   in both phases -- nothing here fires on a clock of its own.
// Fairness: phase 2's mud is gone in MUD_LIFE s, so its glue has worn off
//   before the box comes over.
class BesKotak : public Enemy {
    static constexpr float SPEED = 100.0f, FORM_T = 0.6f, BOX_H = 18.0f, HOME_T = 4.0f;   // HOME_T: the user wanted the homing longer (was 2)
    static constexpr int   BOXES1 = 8, BOXES2 = 12;
    static constexpr int   MUD_N = 15, MUD_RGB = 0x967448;    // its own light brown, apart from the gold shots
    static constexpr float MUD_LIFE = 1.6f;
    static constexpr int   STANDS = 3;                        // idle loops between sits
    static constexpr float CLEAR = 80.0f, NEAR = 45.0f;       // no mud or ring starts within CLEAR of the player; no box or block within NEAR
    static constexpr float SIDE = 60.0f;                      // it keeps this far inside the arena
    Pounce sit{ SIDE, ARENA_TOP + SIDE, ARENA_H - SIDE, 0.0f };   // anywhere in the arena, from anywhere
    int   loops = 0;
    bool  landed = false, second = false;

    void at(float fx, float fy, float* ox, float* oy) const {   // art px (56x53, drawn 2x about its middle) -> screen
        *ox = x + (fx - 28.0f) * 2.0f; *oy = y + (fy - 26.5f) * 2.0f;
    }
public:
    BesKotak() : Enemy(320, 130, 660, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "BES KOTAK"; }
    int         breath_frame()  const override { return 2; }       // the lid lifting off
    float       fire_interval() const override { return 0.02f; }   // the ring, the moment it lands
    bool        free_movement() const override { return true; }    // the sit at full speed (the user)
    bool        alt_pose()      const override { return !sit.standing(); }
    bool        winding_up()    const override { return sit.winding_up(); }
    int         anim_frame()    const override { return sit.frame(); }   // the sit sheet: arms up, lifted, dropping, landed
    void update(float dt, float px, float py) override {
        if (ENRAGED && !second) { second = true; loops = 0; }       // the whole run of loops before its first sit
        if (sit.update(dt, &x, &y, px, py)) landed = true;
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        if (!landed) return 0;                                      // the ring, gaps turned at random
        landed = false;
        float ox, oy;
        at(28.0f, 52.0f, &ox, &oy);                                 // its bottom
        return Pounce::landing_ring(ox, oy, px, py, CLEAR, SPEED, out, max);
    }
    int sink(float px, float py, BulletSpawn out[], int max) const {
        // A heavy block from its bottom: a solid 3x3, turning slowly, at the player.
        static float bx[9], by[9];
        for (int k = 0; k < 9; k++) { bx[k] = (k % 3 - 1) * 11.0f; by[k] = (k / 3 - 1) * 11.0f; }
        bx[4] = 0.01f;                                              // the middle one: just off centre, so it has a heading
        float ox, oy;
        at(28.0f, 52.0f, &ox, &oy);
        if (max < 18 || hypotf(px - ox, py - oy) < NEAR) return 0;
        float a = aim_at(ox, oy, px, py);
        int n = 0;
        if (!ENRAGED) n += shape_shots(ox, oy, a, SPEED, 0.6f, FORM_T, bx, by, 9, out);
        else for (int s = -1; s <= 1; s += 2) n += shape_shots(ox, oy, a + s * 0.3f, SPEED, s * 0.6f, FORM_T, bx, by, 9, out + n);
        for (int k = 0; k < n; k++) { out[k].homing = true; out[k].homing_timer = HOME_T; }   // it HOMES (the user), for a while
        return n;
    }
    int on_idle_frame(int frame, float px, float py, BulletSpawn out[], int max) override {
        if (!sit.standing()) return 0;
        if (frame == 0 && ENRAGED && loops >= STANDS) { loops = 0; sit.start(x, y, px, py); return 0; }
        if (frame == 3) return sink(px, py, out, max);             // the lid slammed shut
        if (frame != 4) return 0;
        bool mud = !ENRAGED || loops == 0;
        loops++;
        float ox, oy;
        at(28.0f, 41.0f, &ox, &oy);                                 // its mouth
        if (!mud || hypotf(px - ox, py - oy) < CLEAR) return 0;
        int n = glue_spit(ox, oy, px, py, MUD_N, out, max);
        for (int k = 0; k < n; k++) {
            out[k].color = MUD_RGB;
            if (ENRAGED) { out[k].life = MUD_LIFE; out[k].fade_out = true; }
        }
        return n;
    }
    int breathe(float px, float py, BulletSpawn out[], int max) override {
        // The lid: hollow spinning boxes burst out of the open box all round.
        if (!sit.standing()) return 0;
        static float qx[12], qy[12];
        static const float T[4] = { -1.0f, -1.0f / 3.0f, 1.0f / 3.0f, 1.0f };
        for (int k = 0; k < 3; k++) {                               // round the square: top, right, bottom, left
            qx[k]     = T[k] * BOX_H;      qy[k]     = -BOX_H;
            qx[3 + k] = BOX_H;             qy[3 + k] = T[k] * BOX_H;
            qx[6 + k] = -T[k] * BOX_H;     qy[6 + k] = BOX_H;
            qx[9 + k] = -BOX_H;            qy[9 + k] = -T[k] * BOX_H;
        }
        float ox, oy;
        at(28.0f, 23.0f, &ox, &oy);                                  // the gap under the lid
        if (hypotf(px - ox, py - oy) < NEAR) return 0;
        float a = aim_at(ox, oy, px, py);
        int n = 0, boxes = ENRAGED ? BOXES2 : BOXES1;
        for (int k = 0; k < boxes && n + 12 <= max; k++)
            n += shape_shots(ox, oy, a + k * (TAU / boxes), SPEED, (ENRAGED && (k & 1)) ? -1.0f : 1.0f, FORM_T, qx, qy, 12, out + n);
        return n;
    }
};

// The ieltxu of Gernika's caves and wells (A Book of Creatures,
// abookofcreatures.com/2020/05/18/ieltxu): a Basque spirit, "a bird shooting
// flames from its mouth"; "at night only its burning fire is seen". Its
// appearances are "sudden and terrifying", but it is "merely mischievous": it
// "enjoys leading people astray", then returns them "to where they started".
// UPPER tier, 680 HP, flame-orange bullets. 53x35 drawn 2x, front only, its
// sheet always LIT: 0-4 the breath, 5-6 the heat. The lights' darts, the heat and the crossing are made up.
// The user's design: it's DARK -- unseen (the player's shots go where they
// face) -- and only LIGHTS UP when it breathes fire, or when the player comes
// close... and close is exactly where not to be (the user: it's meant NOT
// to be approached). It flits about at random round a spot that drifts on
// its own -- but it breathes fire from that spot.
// Every shot leaves from the part of it that makes it (the user): its beak,
// its burning wingtips, its body.
// IN SYNC (the user, 2026-12-12): one clock, POSE_T a pose, turns its poses
// and lets its shots go. A wingbeat is 4 poses (1.04 s), a breath 5 (1.3 s).
// Phase 1 -- BEATS1 wingbeats in the dark, then a breath (4.42 s in all):
//   Lights -- FALSE LIGHTS (the user, 2026-12-12): as its wings come down
//             (beat pose 2) LIGHTS feathers fall burning from each wing, hang,
//             then dart at the player one after another. They show the way it
//             flew. Sidestep them late.
//   Fire   -- it lights up and draws breath (poses 0 and 1, the warning), then
//             SPEWS fireballs from its beak (2 and 3) at where the player was
//             as it lit: tons, spraying wide, the part to dodge (the user).
//   Heat   -- while the player is within NEAR px it's lit, and each time its
//             wings are thrown open (every 2nd pose, 0.52 s) two rings of 20
//             embers burst off it. Keep away.
// Phase 2 (half HP) -- the chase (the user, 2026-12-12): BEATS2 wingbeats
//   across to the OTHER SIDE of the arena, its lights left hanging all along the
//   way; as the fire leaves its beak they all dart at once. Lights from one
//   side and fire from the other, the fire thicker and wider.
class Ieltxu : public Enemy {
    static constexpr float NEAR = 150.0f, SPEED = 110.0f;    // don't come close: dense heat, fast
    static constexpr float POSE_T = 0.26f, SPEW_EVERY = 0.03f;
    static constexpr int   BEAT_POSES = 4, BREATH_POSES = 5, BEATS1 = 3, BEATS2 = 2;
    static constexpr int   DOWN = 2, JET = 2, JET_END = 4;   // the beat's wings-down pose; the breath's poses with its beak wide
    static constexpr int   LIGHTS = 3;                       // a wing
    static constexpr float HANG_T = 0.9f, LIGHT_STEP = 0.12f, LIGHT_SPEED = 150.0f, LIGHT_FAN = 0.16f;
    static constexpr float CLEAR = 70.0f;                    // no light falls this near the player
    static constexpr float RING_R = 95.0f;   // it flits about within this of its drifting spot
    static constexpr float DART_T = 0.45f;   // flitting about round its spot
    static constexpr float SIDE_X = 150.0f;  // phase 2's two spots, this far in from each side
    float rcx = 320.0f, rcy = 150.0f, rtx = 320.0f, rty = 150.0f;   // its spot, drifting to (rtx, rty)
    float tx = 320.0f, ty = 150.0f;          // where the bird is darting to, round its spot
    float pose_t = 0.0f, spew_t = 0.0f, aim = 0.0f, dart_t = 0.0f;
    int   pose = 0, beat = 0;
    bool  breathing = false, near = false, drop = false, flare = false;

    int  beats() const { return ENRAGED ? BEATS2 : BEATS1; }
    void at(float fx, float fy, float* ox, float* oy) const {   // art px (53x35, drawn 2x about its middle) -> screen
        *ox = x + (fx - 26.5f) * 2.0f; *oy = y + (fy - 17.5f) * 2.0f;
    }
    void beak(float* ox, float* oy) const { at(26.5f, 10.0f, ox, oy); }
    bool lit() const { return breathing || near; }
    void new_spot() {
        rty = ARENA_TOP + 110.0f + ernd() * (ENRAGED ? 60.0f : 120.0f);
        if (ENRAGED) rtx = rcx < ARENA_W * 0.5f ? ARENA_W - SIDE_X : SIDE_X;   // across to the other side
        else         rtx = 130.0f + ernd() * (ARENA_W - 260.0f);
    }
    void next_pose(float px, float py) {
        pose++;
        if (!breathing && pose == BEAT_POSES) {
            pose = 0;
            if (++beat >= beats()) {                           // it lights up and draws breath -- on its spot (the user)
                breathing = true; spew_t = 0.0f;
                x = rcx; y = rcy;
                float bx, by;
                beak(&bx, &by);
                aim = aim_at(bx, by, px, py);
            }
        } else if (breathing && pose == BREATH_POSES) {
            breathing = false; pose = 0; beat = 0;
            if (ENRAGED) new_spot();
        }
        if (!breathing && pose == DOWN) drop = true;
        if (pose & 1) flare = true;
    }
public:
    Ieltxu() : Enemy(320, 150, 680, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "IELTXU"; }
    float       fire_interval() const override { return 0.0f; }    // every shot waits on a pose
    float opacity(float, float) const override { return lit() ? 1.0f : 0.15f; }
    int   anim_frame()  const override { return breathing ? pose : 5 + (pose & 1); }   // the pose clock: breath 0-4, heat 5-6
    void update(float dt, float px, float py) override {
        near = hypotf(px - x, py - y) < NEAR;
        if (breathing && pose >= JET && pose < JET_END) spew_t += dt;
        if ((pose_t += dt) >= POSE_T) { pose_t -= POSE_T; next_pose(px, py); }
        if (breathing) return;                                 // it breathes from where it lit
        // Its spot drifts about the upper arena on its own -- in phase 2, straight across it...
        float dx = rtx - rcx, dy = rty - rcy, d = hypotf(dx, dy), pace = ENRAGED ? 170.0f : 40.0f;
        if (d >= 4.0f) { float st = fminf(pace * dt, d); rcx += dx / d * st; rcy += dy / d * st; }
        else if (!ENRAGED) new_spot();
        // ...and the bird flits about round it at random (the user): quick
        // darts to new spots, a new one every DART_T s or so.
        float ex = tx - x, ey = ty - y, ed = hypotf(ex, ey);
        dart_t -= dt;
        if (ed < 4.0f || dart_t <= 0.0f || hypotf(tx - rcx, ty - rcy) > RING_R - 25.0f) {
            float a = ernd() * TAU, r = ernd() * (RING_R - 30.0f);
            tx = rcx + cosf(a) * r; ty = rcy + sinf(a) * r;
            dart_t = DART_T * (0.5f + ernd());
        } else { float st = fminf((ENRAGED ? 300.0f : 170.0f) * dt, ed); x += ex / ed * st; y += ey / ed * st; }
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        int n = 0;
        // The fire: TONS of fireballs spewed from its beak at where the
        // player was, spraying wide -- the part to dodge (the user).
        int per = ENRAGED ? 3 : 2;
        float spread = ENRAGED ? 0.9f : 0.55f, bx, by;
        beak(&bx, &by);
        while (breathing && pose >= JET && pose < JET_END && spew_t >= SPEW_EVERY && n + per <= max) {
            spew_t -= SPEW_EVERY;
            for (int k = 0; k < per; k++) {
                BulletSpawn b = mk(aim + (ernd() * 2.0f - 1.0f) * spread, SPEED, 3.0f, 5.0f);
                b.from = true; b.ox = bx; b.oy = by;
                out[n++] = b;
            }
        }
        if (drop) {                                            // the false lights, off its wings' burning feathers
            drop = false;
            float to_jet = (BEAT_POSES - pose + (beats() - 1 - beat) * BEAT_POSES + JET) * POSE_T;   // until its beak opens
            for (int w = 0; w < 2; w++)
                for (int k = 0; k < LIGHTS && n < max; k++) {
                    float ox, oy;
                    at(w ? 48.0f - k * 5.0f : 5.0f + k * 5.0f, 22.0f, &ox, &oy);
                    if (hypotf(px - ox, py - oy) < CLEAR) continue;
                    BulletSpawn b = mk(0.0f, 0.0f, 3.5f, 5.0f);
                    b.from = true; b.ox = ox; b.oy = oy;
                    b.delay = ENRAGED ? fmaxf(to_jet, POSE_T) : HANG_T + (w * LIGHTS + k) * LIGHT_STEP;
                    b.launch_speed = LIGHT_SPEED;
                    b.launch_off = ENRAGED ? (k - (LIGHTS - 1) * 0.5f) * LIGHT_FAN : 0.0f;
                    b.flash_in = true;
                    out[n++] = b;
                }
        }
        if (flare) {                                           // too close: its heat bursts out as its wings fly open
            flare = false;
            float turn = ernd() * TAU;
            for (int i = 0; near && i < 40 && n < max; i++)
                out[n++] = mk(turn + i * (TAU / 40), (i & 1) ? SPEED : SPEED * 1.4f, 3.0f, 5.0f);
        }
        return n;
    }
};

// The nadubi of Arnhem Land (A Book of Creatures,
// abookofcreatures.com/2019/05/03/nadubi): "evil nocturnal spirits" like
// people "but with barbed spines sprouting from their elbows and knees". They
// "creep up on a lone traveler and project a spine into his or her body", who
// "sickens and dies". UPPER tier, 700 HP, bone-pale bullets. Front only: a
// gaunt red spirit on four legs, long bone spines off its back. Every shot
// leaves from the part of it that makes it (the user). DEMONIC IMAGERY AND
// SCRATCHES (the user): claw scratches and sigils, all the user's; the spine
// is the page's one attack.
// The scratches are like MAGIC (the user): wave after wave all moving in the
// same curving motion, each turned a step on -- they wheel out in spiral
// arms, mesmerising, to be learned.
// IN SYNC (the user, 2026-12-12): one clock, POSE_T a pose, turns its poses
// and lets its shots go.
// Phase 1, over and over (6.5 s):
//   Idle    -- one loop (5 poses, 1.3 s): it lifts a claw and RAKES once
//              (pose 2), and a PENTAGRAM grows out from where it scratched --
//              Ebigane's, a star in its ring, 75 shots, until it's bigger than
//              the arena.
//   Skitter -- one loop (4 poses, 1.04 s): a sudden run along the top (one
//              between formations, the user; at full speed, the user
//              2026-12-12), then BRACED, spines flared (pose 3), it throws
//              three SPINES at the player, long bars point first (the user,
//              2026-12-12: added). Sidestep them.
//   Form    -- FORMS loops (4 poses each, 4.16 s in all): it REARS UP on its
//              hind legs and SCRATCHES the air (the user): at each slash (poses
//              1 and 3, left claw then right) WAVE_N scratches all round, spaced
//              ALONG THE RAKE (the user), turned TURN on from the last, every
//              one curving at CURVE. Follow the gaps round the curve.
// Phase 2 (a third of its HP left, the user): it rears up and SCRATCHES
//   UNTIL IT DIES (the user), every other wave curving the other way -- the
//   arms weave -- and every second loop, as a claw goes up (pose 0), a spine
//   straight at the player through them.
class Nadubi : public Enemy {
    static constexpr float SPEED = 120.0f;   // quick enough to clear the screen: a denser fight under the shot cap
    static constexpr float TURN = 0.3f, CURVE = 0.4f;
    static constexpr int   WAVE_N = 14;      // 14 (was 11 at 170 ms a scratch frame; one frame rate, the user 2026-11-18)
    static constexpr float POSE_T = 0.26f;
    static constexpr int   FORMS = 4;        // scratch loops to a formation: 4.16 s (longer, the user)
    static constexpr int   RAKE = 2, BRACE = 3;              // the idle's raking pose; the skitter's braced one
    static constexpr float SPINE_V = 190.0f, SPINE_HALF = 12.0f, CLEAR = 60.0f;   // no spine starts within CLEAR of the player
    static constexpr float SIDE = 150.0f;    // it keeps this far in from the side walls: no scratch starts on a player in the corner
    static constexpr float MID_X = 25.5f, MID_Y = 17.5f;     // the 61x57 frame's middle, in the 51x46 still's art px
    enum State { IDLE, SKITTER, FORM };
    State state = IDLE;
    float pose_t = 0.0f, turn = 0.0f, x0 = 320.0f, tx = 320.0f;
    int   pose = 0, loops = 0, waves = 0;
    bool  fresh = false;                     // this pose's shots are still to leave

    static int poses(State s) { return s == IDLE ? 5 : 4; }
    void at(float fx, float fy, float* ox, float* oy) const {   // the still's art px (51x46, drawn 2x) -> screen
        *ox = x + (fx - MID_X) * 2.0f; *oy = y + (fy - MID_Y) * 2.0f;
    }
    void next_pose() {
        fresh = true;
        if (ENRAGED && state != FORM) { state = FORM; pose = loops = 0; return; }   // up it rears, for good (the user)
        if (++pose < poses(state)) return;
        pose = 0;
        if (state == IDLE) {                                   // off it skitters
            state = SKITTER;
            float step = (ernd() < 0.5f ? -1.0f : 1.0f) * (90.0f + ernd() * 90.0f);
            if (x + step < SIDE || x + step > ARENA_W - SIDE) step = -step;
            x0 = x; tx = fminf(fmaxf(x + step, SIDE), ARENA_W - SIDE);
        }
        else if (state == SKITTER) { state = FORM; loops = 0; }
        else if (++loops >= FORMS && !ENRAGED) state = IDLE;
    }
    // A spine from (fx, fy) in art px at the player: a bar flying point first.
    int spine(float fx, float fy, float px, float py, BulletSpawn out[]) const {
        float ox, oy;
        at(fx, fy, &ox, &oy);
        if (hypotf(px - ox, py - oy) < CLEAR) return 0;
        float a = aim_at(ox, oy, px, py);
        BulletSpawn b = mk(a, SPINE_V, 2.5f, 5.0f);
        b.from = true; b.ox = ox; b.oy = oy;
        b.half_len = SPINE_HALF; b.ang = a;
        out[0] = b;
        return 1;
    }
    // A wave: WAVE_N scratches spaced down a claw's rake, from (hx, hy) high
    // to (sx, sy) where it lands, flying out all round, turned on a step, all
    // curving alike.
    int wave(float hx, float hy, float sx, float sy, BulletSpawn out[]) {
        float curve = (ENRAGED && (waves & 1)) ? -CURVE : CURVE;
        waves++;
        turn += TURN;
        int n = 0;
        for (int k = 0; k < WAVE_N; k++) {
            float u = (k + 0.5f) / WAVE_N, cx, cy;               // down the rake
            at(hx + (sx - hx) * u, hy + (sy - hy) * u, &cx, &cy);
            n += scratch_shots(cx, cy, turn + k * (TAU / WAVE_N), SPEED, curve, out + n);
        }
        return n;
    }
public:
    Nadubi() : Enemy(320, 130, 700, {1.0f,1.0f,1.0f,1.0f,1.0f,1.0f,1.0f}) {}
    const char* name()          const override { return "NADUBI"; }
    float       phase2_at()     const override { return 0.33f; }   // stage 1 for the first two thirds of its HP (the user)
    float       fire_interval() const override { return 0.0f; }    // every shot waits on a pose
    bool        free_movement() const override { return true; }    // the skitter at full speed (the user); it stands still otherwise
    bool        alt_pose()      const override { return state != IDLE; }
    int         anim_frame()    const override { return state == FORM ? 4 + pose : pose; }   // the pose clock: the sheet turns with the shots
    void update(float dt, float, float) override {
        if ((pose_t += dt) >= POSE_T) { pose_t -= POSE_T; next_pose(); }
        if (state == SKITTER) x = x0 + (tx - x0) * fminf((pose + pose_t / POSE_T) / BRACE, 1.0f);   // there as it braces
    }
    int fire(float px, float py, BulletSpawn out[], int max) override {
        if (!fresh || max < WAVE_N * 12) return 0;
        fresh = false;
        int n = 0;
        if (state == IDLE && pose == RAKE) {                     // the idle scratch: the same pentagram as Ebigane's (the user)
            float cx, cy;
            at(28.0f, 43.0f, &cx, &cy);                          // its claw, down
            return pentagram_shots(out, false, true, cx, cy);
        }
        if (state == SKITTER && pose == BRACE) {                 // off both elbows and its back
            n += spine(0.0f, -13.0f, px, py, out + n);
            n += spine(25.0f, -7.0f, px, py, out + n);
            n += spine(50.0f, -13.0f, px, py, out + n);
        }
        if (state == FORM && (pose == 1 || pose == 3)) {         // a slash: left claw, then right
            bool right = pose == 3;
            return wave(right ? 43.5f : 6.5f, -18.0f, right ? 28.0f : 23.0f, 35.0f, out);
        }
        if (state == FORM && pose == 0 && ENRAGED && (loops & 1)) n += spine(25.0f, -5.0f, px, py, out + n);
        return n;
    }
};

// ── Factory ───────────────────────────────────────────────────────────────────

// HP by tier: every enemy's own HP (its constructor, tuned within its tier)
// times its tier's multiplier. The weapon grows faster than the roster's HP --
// ore +50% a rung, oil up to 8x the damage a second, +5% a level -- so from
// emerald on, fights ended in seconds (the user). Measured 2026-10-19: the
// knife in each tier's expected gear (playtest_gear, src/playtest.cpp), fired
// throughout from the start point, median time to kill per tier against a
// target that grows with the tier (the user: ~15-20 s LOW up to 60 s BOSS2):
//   LOW 22 s (20)  MEDIUM 16 (22)  UPPER 10 (26)  HARD 10 (30)  SEVERE 5 (36)
//   BOSS1 7 (42)  ELITE 4 (48)  BOSS2 2 (60)  BOSS3 16 (60)
// SEVERE and BOSS2 have no ready enemies yet: measured on their prototypes.
// Re-measure after a gear or weapon change rather than tuning by hand.
static const float TIER_HP_MULT[] = {
    1.0f,    // T_UNSET
    1.0f,    // T_STARTER
    1.0f,    // T_LOW
    1.35f,   // T_MEDIUM
    2.6f,    // T_UPPER
    2.9f,    // T_HARD
    6.7f,    // T_SEVERE
    11.4f,   // T_ELITE
    5.8f,    // T_BOSS1
    31.0f,   // T_BOSS2
    3.8f,    // T_BOSS3
};
static_assert(sizeof(TIER_HP_MULT) / sizeof(TIER_HP_MULT[0]) == T_BOSS3 + 1, "an HP multiplier per EnemyTier");

static Enemy* enemy_build(int id);

Enemy* enemy_create(int id) {
    Enemy* e = enemy_build(id);
    e->max_hp *= TIER_HP_MULT[enemy_tier(id)];
    e->hp = e->max_hp;
    return e;
}

static Enemy* enemy_build(int id) {
    switch (id) {
        case  0: return new Skvader();
        case  1: return new Wolpertinger();
        case  2: return new Treesqueak();
        case  3: return new Qique();
        case  4: return new Lili();
        case  5: return new CrowingCrestedCobra();
        case  6: return new WakmangganchiAragondi();
        case  7: return new Alber();
        case  8: return new Snawfus();
        case  9: return new QuestingBeast();
        case 10: return new GrandGoule();
        case 11: return new Paoxiao();
        case 12: return new Ebigane();
        case 13: return new BeastOfTheCharredForests();
        case 14: return new Lodsilungur();
        case 15: return new Ofuguggi();
        case 16: return new Kamaitachi();
        case 17: return new Qiqirn();
        case 18: return new Vatnaormur();
        case 19: return new Skeljaskrimsli();
        case 20: return new Sermilik();
        case 21: return new Asp();
        case 22: return new CactusCat();
        case 23: return new OlgoiKhorkhoi();
        case 24: return new Zoureg();
        case 25: return new Myrmecoleon();
        case 26: return new Akhekh();
        case 27: return new Grootslang();
        case 28: return new Opimachus();
        case 29: return new Karnabo();
        case 30: return new Dajna();
        case 31: return new ManEatingBoulder();
        case 32: return new Angont();
        case 33: return new TsenaGahi();
        case 34: return new Anaye();
        case 35: return new Lomie();
        case 36: return new CuSith();
        case 37: return new CelestialStag();
        case 38: return new Igtuk();
        case 39: return new Ajaju();
        case 40: return new SlideRockBolter();
        case 41: return new Sasnalkahi();
        case 42: return new Nykur();
        case 43: return new SazaeOni();
        case 44: return new Itqiirpak();
        case 45: return new KusaKap();
        case 46: return new Lusca();
        case 47: return new MohaMoha();
        case 48: return new Bjarndyrakongur();
        case 49: return new Physeter();
        case 50: return new Teakettler();
        case 51: return new Aspidochelone();
        case 52: return new Sannaja();
        case 53: return new ComeAtABody();
        case 54: return new Billdad();
        case 55: return new Wapaloosie();
        case 56: return new Moskitto();
        case 57: return new Dingbat();
        case 58: return new Agropelter();
        case 59: return new Tripodero();
        case 60: return new Rumptifusel();
        case 61: return new Roperite();
        case 62: return new Hugag();
        case 63: return new Hidebehind();
        case 64: return new Dungavenhooter();
        case 65: return new MiceThatEatIron();
        case 66: return new Ayotochtli();
        case 67: return new Lagopus();
        case 68: return new Shuyu();
        case 69: return new BesChem();
        case 70: return new Trollgadda();
        case 71: return new Namungumi();
        case 72: return new Mahwot();
        case 73: return new Liderc();
        case 74: return new BesRap();
        case 75: return new Makalala();
        case 76: return new LochOich();
        case 77: return new Hoga();
        case 78: return new Zankallala();
        case 79: return new Ugjuknarpak();
        case 80: return new BesKotak();
        case 81: return new Ieltxu();
        case 82: return new Nadubi();
        case 83: return new BeastOfBarrisdale();
        case 84: return new Kigutilik();
        case 85: return new Nanabolele();
        case 86: return new Leucrocotta();
        case 87: return new Corocotta();
        case 88: return new Amixsak();
        case 89: return new Cuero();
        case 90: return new Unfinished("CHIPEKWE", 800, T_SEVERE);
        case 91: return new Unfinished("KURREA", 820, T_SEVERE);
        case 92: return new Unfinished("SIEHNAM", 830, T_SEVERE);
        case 93: return new Unfinished("CHIPIQUE", 840, T_SEVERE);
        case 94: return new Unfinished("TROCHUS", 860, T_SEVERE);
        case 95: return new Unfinished("WENDIGO", 920, T_ELITE);
        case 96: return new Unfinished("BREGDI", 880, T_SEVERE);
        case 97: return new Unfinished("RO", 950, T_ELITE);
        case 98: return new Boiuna();
        case 99: return new FadFelen();
        case 100: return new Unfinished("FLESH PLANET", 6000, T_BOSS3);   // final boss: the ball only for now
        default: return new Skvader();
    }
}

// What each enemy drops, by id: fur and feather give hide, shell, scale and
// stone give bone, spirits and omens give essence. The Treesqueak, a tree
// creature met on the starting island, gives vine -- the lashing for the raft
// that is the way off it.
// Fur only from the bears, and only the hard ones (UPPER and up): the
// sleeping bag's lining is meant to be hard won.
static const MonsterPart ENEMY_PARTS[] = {
    PART_HIDE,    PART_HIDE,    PART_VINE,    PART_FEATHER, PART_HIDE,      //  0-4  (03 Qique: feathers)
    PART_BONE,    PART_HIDE,    PART_ESSENCE, PART_HIDE,    PART_BONE,      //  5-9
    PART_BONE,    PART_HIDE,    PART_WING,    PART_HIDE,    PART_BONE,      // 10-14  (12 Ebigane: its wing, the boat's sailcloth)
    PART_BONE,    PART_ESSENCE, PART_ESSENCE, PART_BONE,    PART_BONE,      // 15-19
    PART_FUR,     PART_BONE,    PART_HIDE,    PART_BONE,    PART_BONE,      // 20-24  (20 Sermilik: white fur)
    PART_BONE,    PART_ESSENCE, PART_BONE,    PART_HIDE,    PART_HIDE,      // 25-29
    PART_ESSENCE, PART_BONE,    PART_BONE,    PART_HIDE,    PART_ESSENCE,   // 30-34
    PART_ESSENCE, PART_HIDE,    PART_ESSENCE, PART_ESSENCE, PART_HIDE,      // 35-39
    PART_BONE,    PART_FUR,     PART_ESSENCE, PART_BONE,    PART_HIDE,      // 40-44  (41 Sasnalkahi: white fur)
    PART_ESSENCE, PART_BONE,    PART_BONE,    PART_FUR,     PART_BONE,      // 45-49  (48 Bjarndyrakongur: white fur)
    PART_HIDE,    PART_BONE,    PART_ESSENCE,                               // 50 Teakettler, 51 Aspidochelone, 52 Sannaja
    PART_HIDE, PART_HIDE, PART_HIDE, PART_ESSENCE, PART_HIDE, PART_HIDE, PART_BONE, PART_HIDE, PART_HIDE, PART_HIDE, PART_HIDE, PART_BONE,   // 53-64
    PART_HIDE, PART_BONE, PART_HIDE, PART_HIDE, PART_ESSENCE, PART_BONE,   // 65-70
    PART_BONE, PART_BONE, PART_ESSENCE, PART_ESSENCE, PART_HIDE, PART_HIDE,   // 71-76
    PART_BONE, PART_ESSENCE, PART_HIDE, PART_ESSENCE, PART_ESSENCE, PART_ESSENCE,   // 77-82
    PART_HIDE, PART_ESSENCE, PART_BONE, PART_HIDE, PART_BONE, PART_ESSENCE,   // 83-88
    PART_HIDE, PART_BONE, PART_BONE, PART_HIDE, PART_BONE, PART_BONE,   // 89-94
    PART_ESSENCE, PART_BONE, PART_BONE, PART_ESSENCE, PART_ESSENCE,   // 95-99
};

// Each enemy's bullet colour, picked from its art and brightened to an exact
// palette entry that stands off the black. Ids past the table get pink until
// their round.
struct BulletRGB { int id; Uint8 r, g, b; };
static const BulletRGB ENEMY_BULLET_RGB[] = {
    {  0, 252, 152,  56 },   // Skvader: orange, its gold-brown fur brightened
    {  1, 236, 132, 118 },   // Wolpertinger: salmon, its red wings
    {  2,  78, 220,  74 },   // Treesqueak: green, its leaf marks
    {  3, 182, 156, 238 },   // Qique: lavender, its dark purple plumage
    {  4, 252, 116, 180 },   // Lili: hot pink, its pink hide
    {  5, 208, 192, 120 },   // Crowing Crested Cobra: pale gold, its scales
    {  7, 250, 228, 136 },   // Alber: pale flame yellow, its electric-fire glow
    {  8, 252, 116, 180 },   // Snawfus: blossom pink, the flowers on its antlers
    {  9, 240, 188,  60 },   // Questing Beast: gold, its leopard's coat
    { 10,  78, 220,  74 },   // Grand'Goule: green, its fire breath
    { 11, 240, 184, 144 },   // Paoxiao: pale skin, its human face
    { 12, 236, 132, 118 },   // Ebigane: wing red, its bat wings
    { 50, 198, 204, 218 },   // Teakettler: steam, white-blue (repick with its sprite)
    { 51,  79, 166, 103 },   // Aspidochelone: sea green (repick with its sprite)
    { 52, 183,   0,   0 },   // Sannaja: deep red, its killing gaze (repick with its sprite)
    { 53, 206, 190, 130 },   // Come-at-a-body: musky pale yellow, its spit and stench (sprite's pale fur)
    { 54, 132, 167, 233 },   // Billdad: pond-water blue, the splash of Boundary Pond
    { 55, 182, 156, 238 },   // Wapaloosie: its velvet violet (sprite's light fur)
    { 56, 240, 188,  60 },   // Moskitto: bee yellow (its bands)
    { 65, 160, 170, 184 },   // Mice That Eat Iron: steel grey, filings of their beam
    { 66, 206, 190, 130 },   // Ayotochtli: shell tan (its light bands)
    { 67, 220, 240, 255 },   // Lagopus: near-white snow (the user wanted it whiter)
    { 68, 236, 132, 118 },   // Shuyu: red feather, the light red of its plumage
    { 69, 240, 232, 128 },   // Bes Chem: its glowing yellow eyes
    { 14, 198, 204, 218 },   // Lodsilungur: mold white (its cottony hair)
    { 15, 236, 132, 118 },   // Ofuguggi: its red flesh
    { 17, 240, 184, 144 },   // Qiqirn: its bare pale skin
    { 57, 206, 190, 130 },   // Dingbat: owl buff (its pale face)
    { 58, 178, 150, 106 },   // Agropelter: bark (its branches)
    { 59, 236, 132, 118 },   // Tripodero: clay red (its slugs)
    { 60, 182, 156, 238 },   // Rumptifusel: its belly's spores (the user: the bullets like the spores)
    { 70,  79, 166, 103 },   // Trollgadda: moss green (its leaves)
    { 71, 198, 204, 218 },   // Namungumi: its pale veins
    { 72,  79, 166, 103 },   // Mahwot: river green (its scales)
    { 73, 252, 152,  56 },   // Liderc: wisp-flame orange
    { 74, 232, 224, 192 },   // Bes Rap: frothing foam
    { 75, 201, 164,  51 },   // Makalala: its beak yellow
    { 61, 216, 152,  48 },   // Roperite: its rattle orange
    { 62, 193, 138,  57 },   // Hugag: its coat's gold tips
    { 63, 232, 224, 192 },   // Hidebehind: its ivory claws
    { 64, 164, 170, 186 },   // Dungavenhooter: its club grey
    { 76, 193, 138,  57 },   // Loch Oich monster: its brown coat, lit
    { 77,  62, 145, 204 },   // Hoga: lake blue (its fins' shine)
    { 21, 183,   0,   0 },   // Asp: venom red (its tongue)
    { 78, 240, 188,  60 },   // Zankallala: bee gold
    { 79, 188, 190, 202 },   // Ugjuknarpak: its grey hide, lit
    { 80, 240, 188,  60 },   // Bes kotak: its glowing eyes
    { 81, 252, 152,  56 },   // Ieltxu: its flame
    { 82, 232, 224, 192 },   // Nadubi: its bone barbs
    { 22, 232, 224, 160 },   // Cactus cat: its pale thorns
    { 24, 248,  88,   0 },   // Zoureg: red-hot orange
    { 25, 240, 188,  60 },   // Myrmecoleon: sand gold, its lit hide brightened
    { 35, 240, 184, 144 },   // Lomie: its bladder's scalding water
    { 26, 248, 216, 120 },   // Akhekh: sun gold
    { 28, 232, 184,  48 },   // Opimachus: its gold beak
    { 32, 168, 240, 188 },   // Angont: its poison skulls' pale green
    { 30, 240, 208, 128 },   // Dajna: desert sand
    {  6, 250, 228, 136 },   // Wakmangganchi Aragondi: its moon eyes
    { 16, 220, 240, 255 },   // Kamaitachi: wind white
    { 18, 132, 167, 233 },   // Vatnaormur: its lake's blue
    { 19, 214, 220, 236 },   // Skeljaskrimsli: shell pearl
    { 20, 160, 216, 255 },   // Sermilik: ice blue
    { 27, 200, 240, 248 },   // Grootslang: its cave's diamonds
    { 33, 224, 144,  96 },   // Tse'nagahi: red sandstone
    { 39, 232,  72,  88 },   // Ajaju: its tongues' red
    { 42, 176, 208, 216 },   // Nykur: lake grey
    { 43, 240, 216, 232 },   // Sazae-oni: mother-of-pearl
    { 83, 248, 152,  56 },   // Beast of Barrisdale: its burning eyes
    { 84, 200, 176, 248 },   // Kigutilik: ice violet
    { 85, 168, 240, 188 },   // Nanabolele: its scale lights
    { 86, 236, 228, 200 },   // Leucrocotta: its bone ridge
    { 87, 196, 200, 220 },   // Corocotta: grey steel, its teeth
    { 88, 120, 200, 184 },   // Amixsak: cold seawater
    { 89, 252, 228, 160 },   // Cuero: its cream hide
    {100, 182,  67,  61 },   // Flesh planet: raw flesh
};

SDL_Color enemy_bullet_color(int id) {
    for (const BulletRGB& c : ENEMY_BULLET_RGB)
        if (c.id == id) return { c.r, c.g, c.b, 255 };
    return { 252, 116, 180, 255 };   // not picked yet: pink
}

MonsterPart enemy_part(int id) {
    if (id < 0 || id >= (int)(sizeof(ENEMY_PARTS) / sizeof(ENEMY_PARTS[0]))) return PART_HIDE;
    return ENEMY_PARTS[id];
}

int enemy_defeat_exp(int id) {
    static const int BASE[] = { 50, 50, 100, 250, 350, 450, 600, 800, 1500, 3000, 6000 };   // by EnemyTier
    EnemyTier t = enemy_tier(id);
    int before = 0;   // earlier members of the same tier
    for (int i = 0; i < id; i++) before += enemy_tier(i) == t;
    return BASE[t] + (t == T_UNSET ? 25 : 15) * before;
}
