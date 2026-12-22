// Music: the song files, the sequencer and the instruments. See music.h, and
// docs/music.md for the song format.
#include "music.h"
#include "audio.h"
#include <SDL2/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

static const float PI_F  = 3.14159265f;
static const float TAU_F = 6.28318530f;
static const char* MUSIC_DIR    = "assets/music";
static const int   MAX_PARTS    = 8;    // voices a song may have, as the SNES
static const int   SYNTH_VOICES = 40;   // notes sounding at once: chords and tails

// ── The instruments ──────────────────────────────────────────────────────────

enum Source { S_PULSE, S_TRI, S_SAWS, S_FM, S_FLUTE, S_CHOIR, S_AMP, S_DRUMS, S_BIPOLAR };

struct Inst {
    const char* name;
    Source src;
    float  shape;           // PULSE: width.  SAWS: how many.  FM: modulator ratio.  AMP: drive
    float  depth;           // SAWS, CHOIR, AMP: cents either side.  FM: modulation depth
    float  mod_decay;       // FM: seconds the depth takes to die, 0 = it stays
    float  a, d, s, r;      // attack, decay, sustain level, release
    float  lp;              // low-pass, Hz
    float  lp_env, lp_d;    // extra cutoff at the attack, and how fast it closes
    float  vib;             // vibrato depth (fraction), arriving after a moment
    int    crush;           // hold each sample this many frames: a cheap sampler
    float  gain;
    float  bite = 2.2f;     // AMP: how far its 2-5 kHz is pushed forward, 0 = rolled off instead
    float  fifth = 0.8f;    // AMP: how loud the fifth it brings is
};

static const Inst INSTS[] = {
    // Untitled.wav has strong odd harmonics, especially on the low sustained voice.
    { "reed8", S_BIPOLAR, 0.108f, 0, 0, 0.008f, 0.36f, 0.62f, 0.105f, 4300, 0, 0, 0, 1, 0.51f },
    { "pipe8", S_BIPOLAR, 0.057f, 0, 0, 0.012f, 0.48f, 0.76f, 0.090f, 3200, 0, 0, 0, 1, 0.63f },
    // The NES: the leads, and the bass
    { "pulse12", S_PULSE, 0.125f, 0,    0,     0.004f, 0.25f, 0.60f, 0.07f, 6500, 0,    0,     0.006f, 1, 0.50f },
    { "pulse25", S_PULSE, 0.25f,  0,    0,     0.004f, 0.25f, 0.60f, 0.07f, 6000, 0,    0,     0.006f, 1, 0.45f },
    { "pulse50", S_PULSE, 0.50f,  0,    0,     0.004f, 0.25f, 0.60f, 0.07f, 4500, 0,    0,     0.006f, 1, 0.42f },
    { "tri",     S_TRI,   0,      0,    0,     0.003f, 0.40f, 0.85f, 0.04f, 5000, 0,    0,     0,      1, 0.80f },
    // The SNES: what stands under them
    { "pad",     S_SAWS,  2,      7,    0,     0.18f,  0.60f, 0.80f, 0.45f, 1300, 0,    0,     0,      1, 0.30f },
    { "strings", S_SAWS,  3,      9,    0,     0.07f,  0.50f, 0.80f, 0.25f, 2600, 0,    0,     0.004f, 1, 0.26f },
    { "brass",   S_SAWS,  2,      6,    0,     0.028f, 0.45f, 0.78f, 0.14f, 1500, 2600, 0.30f, 0.003f, 1, 0.36f },   // opens bright, then rounds off
    { "pluck",   S_SAWS,  1,      0,    0,     0.002f, 0.28f, 0.00f, 0.10f, 900,  4200, 0.07f, 0,      1, 0.60f },
    { "guitar",  S_SAWS,  2,      4,    0,     0.002f, 1.10f, 0.15f, 0.30f, 1700, 3300, 0.22f, 0.002f, 1, 0.42f },
    { "crunch",  S_AMP,   16,     8,    0,     0.002f, 1.60f, 0.30f, 0.12f, 9000, 0,    0,     0.002f, 1, 0.30f },   // a note with its fifth, overdriven
    // Fitted to the band in "Pokey Means Business!": the first three or four
    // harmonics about level, then a steep fall. Nothing pushed at 2-5 kHz.
    { "fuzz",    S_AMP,   7,      6,    0,     0.004f, 1.40f, 0.45f, 0.10f, 3600, 0,    0,     0.003f, 1, 0.42f, 0.8f, 0 },      // one note: it can carry a tune
    { "fuzz5",   S_AMP,   9,      7,    0,     0.003f, 1.20f, 0.40f, 0.08f, 3000, 0,    0,     0,      1, 0.42f, 0.8f, 0.7f },   // with its fifth, for rhythm
    { "growl",   S_AMP,   5,      3,    0,     0.003f, 0.90f, 0.55f, 0.05f, 900,  0,    0,     0,      1, 0.80f, 0.3f, 0 },      // the bass guitar
    { "bell",    S_FM,    3.5f,   2.2f, 0.35f, 0.002f, 0.70f, 0.00f, 0.50f, 8000, 0,    0,     0,      1, 0.45f },
    { "chime",   S_FM,    2.0f,   0.5f, 0.20f, 0.014f, 0.75f, 0.00f, 0.50f, 1900, 0,    0,     0,      1, 0.50f },   // a clock in the next room: the bell without its strike
    { "keys",    S_FM,    1.0f,   1.5f, 0.18f, 0.003f, 0.55f, 0.12f, 0.12f, 4500, 0,    0,     0,      1, 0.50f },
    { "flute",   S_FLUTE, 0,      0,    0,     0.035f, 0.30f, 0.80f, 0.10f, 4000, 0,    0,     0.007f, 1, 0.55f },
    { "choir",   S_CHOIR, 0,      8,    0,     0.14f,  0.50f, 0.85f, 0.35f, 5000, 0,    0,     0.005f, 1, 0.60f },
    { "vox",     S_CHOIR, 0,      4,    0,     0.004f, 0.16f, 0.35f, 0.03f, 4200, 0,    0,     0,      4, 0.75f },
    // A buzzing plucked string and a tuned hand drum with a short, bright strike.
    { "sitar",   S_FM,    2.006f, 2.8f, 0.29f, 0.003f, 0.62f, 0.14f, 0.28f, 3200, 3800, 0.16f, 0.005f, 1, 0.45f },
    { "tabla",   S_FM,    1.49f,  2.1f, 0.03f, 0.001f, 0.10f, 0.00f, 0.08f, 2300, 4700, 0.03f, 0,      1, 0.68f },
    // Paired oud strings lose their pick noise quickly. The darbuka's
    // inharmonic attack gives way to a short pitched body.
    { "oud",     S_SAWS,  2,      3,    0,     0.002f, 0.29f, 0.05f, 0.11f,  920, 2600, 0.055f, 0,     1, 0.55f },
    { "darbuka", S_FM,    2.73f,  2.4f, 0.012f,0.001f, 0.068f,0.00f, 0.04f, 1600, 5100, 0.014f, 0,     1, 0.82f },
    { "drums",   S_DRUMS, 0,      0,    0,     0.001f, 0,     0,     0,     0,    0,    0,     0,      1, 0.90f },
};
static const int INST_COUNT = sizeof(INSTS) / sizeof(INSTS[0]);

enum Drum { D_KICK, D_SNARE, D_HAT, D_OPEN, D_TOM, D_CRASH, DRUM_COUNT };
static const char  DRUM_KEYS[DRUM_COUNT + 1] = "kshotc";
static const float DRUM_DECAY[DRUM_COUNT] = { 0.11f, 0.09f, 0.025f, 0.12f, 0.13f, 0.55f };

// ── Songs ────────────────────────────────────────────────────────────────────

struct Note { double beat, dur; int key; float vel; };   // key: MIDI note, or a Drum

struct Part {
    std::string name;
    int   inst = 0;
    float vol = 0.5f, pan = 0.0f, echo = 0.4f, detune = 0.0f, gate = 0.92f;
    float glide_ms = 0.0f;
    std::vector<Note> notes;
    double at = 0.0;                          // where the next line carries on
};

struct Event { int at, len; int part, key; float vel; int slide = 0; };   // in frames, slide in semitones

struct Song {
    std::string name;
    float bpm = 120.0f, bar = 4.0f, swing = 0.5f, gain = 1.0f;
    float echo_ms = 220.0f, echo_fb = 0.35f, echo_level = 0.35f;
    int   loop_bar = 1;                       // the bar the end goes back to
    std::vector<Part>  parts;
    std::vector<Event> events;                // sorted by at
    int   loop_from = 0, length = 0;          // frames
    std::string follow;                       // "next": the song its end runs on into, instead of looping
    const Song* next = nullptr;               // the same, found once every song is loaded
};

typedef std::map<std::string, std::string> Motifs;   // name -> its notes, as written

static bool fail(std::string* err, const std::string& why) { *err = why; return false; }

// "c#5" -> its MIDI note. Middle C is c4.
static bool parse_key(const std::string& s, int* out) {
    static const int SEMI[7] = { 9, 11, 0, 2, 4, 5, 7 };   // a b c d e f g
    if (s.size() < 2 || s[0] < 'a' || s[0] > 'g') return false;
    int k = SEMI[s[0] - 'a'];
    size_t i = 1;
    if (s[i] == '#')      { k++; i++; }
    else if (s[i] == 'b') { k--; i++; }
    if (i + 1 != s.size() || s[i] < '0' || s[i] > '8') return false;
    *out = k + 12 * (s[i] - '0' + 1);
    return true;
}

static bool parse_num(const std::string& s, double* out) {   // 2, 0.5, 1/2, 3/2
    char* end = nullptr;
    double v = strtod(s.c_str(), &end);
    if (end == s.c_str()) return false;
    if (*end == '/') {
        const char* d = end + 1;
        double q = strtod(d, &end);
        if (end == d || q == 0.0) return false;
        v /= q;
    }
    if (*end || !(fabs(v) <= 1e6)) return false;
    *out = v;
    return true;
}

struct Cursor { double at = 0.0, len = 1.0; float vel = 1.0f, gate = 0.92f; };

static bool parse_notes(const std::string& body, const Motifs& motifs, bool drums, double bar,
                        Cursor& c, std::vector<Note>& out, std::string* err, int depth = 0);

// @home,t-5,s2,inv,n4: a motif, transposed, stretched, upside down, cut short.
static bool parse_quote(const std::string& tok, const Motifs& motifs, Cursor& c,
                        std::vector<Note>& out, std::string* err, int depth) {
    if (depth > 4) return fail(err, "motifs quote each other in a ring: " + tok);
    std::stringstream ss(tok.substr(1));
    std::string name, opt;
    std::getline(ss, name, ',');
    auto it = motifs.find(name);
    if (it == motifs.end()) return fail(err, "no motif called " + name);
    Cursor m;
    m.gate = c.gate;
    std::vector<Note> ns;
    if (!parse_notes(it->second, motifs, false, 0.0, m, ns, err, depth + 1)) return false;
    if (ns.empty()) return fail(err, "motif " + name + " has no notes");
    double speed = 1.0, total = m.at;
    int shift = 0;
    bool inv = false;
    while (std::getline(ss, opt, ',')) {
        double v = 0.0;
        if (opt == "inv") { inv = true; continue; }
        if (opt.size() < 2 || !parse_num(opt.substr(1), &v)) return fail(err, "bad motif option " + opt);
        if (opt[0] == 't') shift = (int)v;
        else if (opt[0] == 's' && v > 0.0) speed = v;
        else if (opt[0] == 'n' && v >= 1.0) {
            size_t n = (size_t)v;
            if (n < ns.size()) { total = ns[n].beat; ns.resize(n); }
        } else return fail(err, "bad motif option " + opt);
    }
    for (const Note& n : ns) {
        int k = inv ? 2 * ns[0].key - n.key : n.key;
        out.push_back({ c.at + n.beat * speed, n.dur * speed, k + shift, n.vel * c.vel });
    }
    c.at += total * speed;
    return true;
}

static bool parse_notes(const std::string& body, const Motifs& motifs, bool drums, double bar,
                        Cursor& c, std::vector<Note>& out, std::string* err, int depth) {
    if (depth > 8) return fail(err, "nested too deep");
    std::vector<std::string> toks;
    { std::stringstream ss(body); std::string t; while (ss >> t) toks.push_back(t); }
    for (size_t i = 0; i < toks.size(); i++) {
        std::string t = toks[i];
        double v;
        if (t == "|") {                       // a bar line: a check, not a sound
            double b = bar > 0.0 ? c.at / bar : 0.0;
            if (fabs(b - round(b)) > 1e-4) {
                char m[96];
                snprintf(m, sizeof m, "bar line off the bar, at beat %.3f (bar %d)", c.at, (int)b + 1);
                return fail(err, m);
            }
        } else if (t == "(") {                // ( ... )x4
            int open = 1;
            size_t j = i + 1;
            std::string inner;
            for (; j < toks.size(); j++) {
                if (toks[j] == "(") open++;
                else if (toks[j][0] == ')' && --open == 0) break;
                inner += toks[j] + " ";
            }
            if (j >= toks.size()) return fail(err, "( without )");
            double times = 1;
            if (toks[j].size() > 1 && (toks[j][1] != 'x' || !parse_num(toks[j].substr(2), &times) || times < 1 || times > 256))
                return fail(err, "bad repeat " + toks[j]);
            for (int k = 0; k < (int)times; k++)
                if (!parse_notes(inner, motifs, drums, bar, c, out, err, depth + 1)) return false;
            i = j;
        } else if (t[0] == '@') {
            if (drums) return fail(err, "drums can't play a motif");
            if (!parse_quote(t, motifs, c, out, err, depth)) return false;
        } else if (t.rfind("vol=", 0) == 0 && parse_num(t.substr(4), &v)) {
            c.vel = (float)v;
        } else if (t.rfind("gate=", 0) == 0 && parse_num(t.substr(5), &v)) {
            c.gate = (float)v;
        } else {                              // a note, a chord a+b+c, a drum or r, then :beats
            size_t colon = t.find(':');
            if (colon != std::string::npos) {
                if (!parse_num(t.substr(colon + 1), &v) || v <= 0.0) return fail(err, "bad length in " + t);
                c.len = v;
                t = t.substr(0, colon);
            }
            if (t != "r") {
                std::stringstream ss(t);
                std::string one;
                int n = 0;
                while (std::getline(ss, one, '+')) {
                    int key;
                    if (drums) {
                        const char* p = one.size() == 1 ? strchr(DRUM_KEYS, one[0]) : nullptr;
                        if (!p) return fail(err, "no drum " + one);
                        key = (int)(p - DRUM_KEYS);
                    } else if (!parse_key(one, &key)) return fail(err, "not a note: " + one);
                    out.push_back({ c.at, c.len * c.gate, key, c.vel });
                    n++;
                }
                if (!n) return fail(err, "not a note: " + toks[i]);
            }
            c.at += c.len;
        }
    }
    return true;
}

static std::string trim(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}

// "name: notes" into motifs. A second line for a name carries it on.
static bool parse_motif(const std::string& line, Motifs& motifs) {
    size_t c = line.find(':');
    std::string name = c == std::string::npos ? "" : trim(line.substr(0, c));
    if (name.empty() || name.find(' ') != std::string::npos) return false;
    motifs[name] += " " + line.substr(c + 1);
    return true;
}

static void load_motifs(const std::string& path, Motifs& motifs) {
    std::ifstream f(path);                    // none yet is fine
    std::string line;
    int no = 0;
    while (std::getline(f, line)) {
        no++;
        line = trim(line.substr(0, line.find(';')));
        if (!line.empty() && !parse_motif(line, motifs))
            printf("Music: %s:%d: expected name: notes\n", path.c_str(), no);
    }
}

// Late off-beats: swing 0.5 is straight, 0.66 a shuffle.
static double swung(double beat, double sw) {
    double whole = floor(beat + 1e-9), f = beat - whole;
    if (f < 0.0) f = 0.0;
    return whole + (f < 0.5 ? f * 2.0 * sw : sw + (f - 0.5) * 2.0 * (1.0 - sw));
}

static bool load_song(const std::string& path, Motifs motifs, Song& s, std::string* err) {
    std::ifstream f(path);
    if (!f) return fail(err, "can't open it");
    s = Song();
    s.name = std::filesystem::path(path).stem().string();
    std::string line;
    int no = 0;
    std::set<std::string> own;                // motifs this song has written itself
    auto bad = [&](const std::string& why) { *err = "line " + std::to_string(no) + ": " + why; return false; };
    while (std::getline(f, line)) {
        no++;
        line = trim(line.substr(0, line.find(';')));
        if (line.empty()) continue;
        std::stringstream ss(line);
        std::string word;
        ss >> word;
        if (word == "motif") {
            std::string m = trim(line.substr(5)), name = trim(m.substr(0, m.find(':')));
            if (own.insert(name).second) motifs.erase(name);   // in place of the shared one, not after it
            if (!parse_motif(m, motifs)) return bad("expected motif name: notes");
        } else if (word == "voice") {         // voice lead pulse25 vol=0.5 pan=-0.2
            Part p;
            std::string inst, opt;
            ss >> p.name >> inst;
            p.inst = -1;
            for (int i = 0; i < INST_COUNT; i++) if (inst == INSTS[i].name) p.inst = i;
            if (p.inst < 0) return bad("no instrument " + inst);
            for (const Part& q : s.parts) if (q.name == p.name) return bad("two voices called " + p.name);
            while (ss >> opt) {
                size_t e = opt.find('=');
                double v;
                if (e == std::string::npos || !parse_num(opt.substr(e + 1), &v)) return bad("bad voice option " + opt);
                std::string k = opt.substr(0, e);
                if      (k == "vol")    p.vol    = (float)v;
                else if (k == "pan")    p.pan    = (float)(v < -1 ? -1 : v > 1 ? 1 : v);
                else if (k == "echo")   p.echo   = (float)v;
                else if (k == "detune") p.detune = (float)v;   // cents
                else if (k == "gate")   p.gate   = (float)v;
                else if (k == "glide" && v >= 0 && v <= 1000 && INSTS[p.inst].src != S_DRUMS)
                    p.glide_ms = (float)v;
                else return bad("bad voice option " + opt);
            }
            if ((int)s.parts.size() >= MAX_PARTS) return bad("more than 8 voices");
            s.parts.push_back(p);
        } else if (word.size() > 1 && word.back() == ':') {   // lead: notes
            std::string name = word.substr(0, word.size() - 1), why;
            Part* p = nullptr;
            for (Part& q : s.parts) if (q.name == name) p = &q;
            if (!p) return bad("no voice " + name);
            Cursor c;
            c.at = p->at; c.gate = p->gate;
            if (!parse_notes(line.substr(line.find(':') + 1), motifs, INSTS[p->inst].src == S_DRUMS, s.bar, c, p->notes, &why))
                return bad(why);
            p->at = c.at;
        } else if (word == "next") {
            if (!(ss >> s.follow)) return bad("next needs a song's name");
        } else {
            double v[3] = { 0, 0, 0 };
            int n = 0;
            std::string a;
            while (n < 3 && ss >> a) if (!parse_num(a, &v[n++])) return bad("bad number " + a);
            if      (word == "bpm"   && n == 1 && v[0] >= 20 && v[0] <= 400) s.bpm = (float)v[0];
            else if (word == "bar"   && n == 1 && v[0] >= 1)                 s.bar = (float)v[0];
            else if (word == "loop"  && n == 1 && v[0] >= 1)                 s.loop_bar = (int)v[0];
            else if (word == "swing" && n == 1 && v[0] >= 0.5 && v[0] < 0.9) s.swing = (float)v[0];
            else if (word == "gain"  && n == 1 && v[0] > 0)                  s.gain = (float)v[0];
            else if (word == "echo"  && n == 3 && v[0] >= 1 && v[0] <= 900 && v[1] >= 0 && v[1] < 0.9) {
                s.echo_ms = (float)v[0]; s.echo_fb = (float)v[1]; s.echo_level = (float)v[2];
            } else return bad("don't understand: " + line);
        }
    }
    if (s.parts.empty()) return fail(err, "no voices");
    // Every voice runs the song's whole length, so a miscounted one is caught
    // here and not by ear.
    double len = s.parts[0].at;
    for (const Part& p : s.parts)
        if (fabs(p.at - len) > 1e-4) {
            char m[160];
            snprintf(m, sizeof m, "voice %s is %.3f beats long, %s is %.3f",
                     p.name.c_str(), p.at, s.parts[0].name.c_str(), len);
            return fail(err, m);
        }
    double from = (s.loop_bar - 1) * (double)s.bar, spb = 60.0 / s.bpm * audio_rate();
    if (len <= 0.0 || from >= len) return fail(err, "nothing to loop");
    s.length    = (int)lround(len * spb);
    s.loop_from = (int)lround(from * spb);
    for (int p = 0; p < (int)s.parts.size(); p++)
        for (const Note& n : s.parts[p].notes) {
            int at  = (int)lround(swung(n.beat, s.swing) * spb);
            int off = (int)lround(swung(n.beat + n.dur, s.swing) * spb);
            Event event{ at, off > at ? off - at : 1, p, n.key, n.vel };
            if (s.parts[p].glide_ms > 0 && !s.events.empty()) {
                const Event& prev = s.events.back();
                if (prev.part == p && prev.at + prev.len == at)
                    event.slide = prev.key - n.key;
            }
            s.events.push_back(event);
        }
    if (s.events.empty()) return fail(err, "no notes");
    std::stable_sort(s.events.begin(), s.events.end(), [](const Event& a, const Event& b) { return a.at < b.at; });
    return true;
}

// ── The synth ────────────────────────────────────────────────────────────────

static float alpha_for(float hz)   { return 1.0f - expf(-TAU_F * hz / audio_rate()); }
static float decay_for(float secs) { return expf(-1.0f / (fmaxf(secs, 1e-4f) * audio_rate())); }

// Rounds off the step a pulse or saw makes, so high notes don't alias.
static float blep(float t, float dt) {
    if (t < dt)        { t /= dt;             return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}
static float saw(float p, float dt) { return 2.0f * p - 1.0f - blep(p, dt); }
static float pulse(float p, float dt, float width) {   // two saws apart: centred on 0 at any width
    float q = p - width;
    if (q < 0.0f) q += 1.0f;
    return saw(p, dt) - saw(q, dt);
}

struct Band { float b0, a1, a2, x1, x2, y1, y2; };     // a band-pass: one formant of a vowel
static Band band(float hz, float q) {
    float w = TAU_F * hz / audio_rate(), al = sinf(w) / (2.0f * q), a0 = 1.0f + al;
    return { al / a0, -2.0f * cosf(w) / a0, (1.0f - al) / a0, 0, 0, 0, 0 };
}
static float run(Band& b, float x) {
    float y = b.b0 * (x - b.x2) - b.a1 * b.y1 - b.a2 * b.y2;
    b.x2 = b.x1; b.x1 = x; b.y2 = b.y1; b.y1 = y;
    return y;
}

struct Tone {                                // one note sounding
    bool  on = false, risen = false;
    const Inst* in = nullptr;
    int   key = 0, age = 0, len = 0;         // age and len in frames
    float hz = 0, amp = 0, l = 0, r = 0, send = 0;
    float slide_hz = 0;
    int slide_frames = 0;
    float ph[3] = { 0, 0, 0 }, det[3] = { 1, 1, 1 };
    float env = 0, ak = 0, dk = 0, rk = 0;   // the envelope and its rates
    float mod = 1, mk = 1;                   // FM depth left, and its rate
    float lp = 1, open = 1, ok = 1;          // low-pass, how far open it still is, its rate
    float y = 0, held = 0;
    unsigned rng = 1;
    Band  f[3];
};

static float noise(Tone& t) {
    t.rng ^= t.rng << 13; t.rng ^= t.rng >> 17; t.rng ^= t.rng << 5;
    return (t.rng >> 8) * (1.0f / 8388608.0f) - 1.0f;
}

static void tone_start(Tone& t, const Part& p, const Event& e, unsigned seed) {
    const Inst& in = INSTS[p.inst];
    t = Tone();
    t.on = true; t.in = &in; t.key = e.key; t.len = e.len;
    t.hz  = 440.0f * powf(2.0f, (e.key - 69 + p.detune * 0.01f) / 12.0f);
    if (e.slide) {
        t.slide_frames = std::min(e.len, (int)(p.glide_ms * 0.001f * audio_rate()));
        t.slide_hz = t.hz * (powf(2.0f, e.slide / 12.0f) - 1.0f);
    }
    t.amp = in.gain * p.vol * e.vel;
    float a = (p.pan + 1.0f) * 0.25f * PI_F;           // equal power
    t.l = cosf(a) * 1.41421356f; t.r = sinf(a) * 1.41421356f;
    t.send = p.echo;
    t.rng  = seed * 2654435769u | 1u;
    if (in.src == S_DRUMS) { t.dk = decay_for(DRUM_DECAY[e.key]); t.env = 1.0f; return; }
    t.ak = 1.0f / (fmaxf(in.a, 0.001f) * audio_rate());
    t.dk = decay_for(in.d);
    t.rk = decay_for(in.r / 3.0f);
    t.lp = alpha_for(in.lp);
    if (in.mod_decay > 0.0f) t.mk = decay_for(in.mod_decay);
    if (in.lp_env > 0.0f)    t.ok = decay_for(in.lp_d);
    if ((in.src == S_SAWS && in.shape >= 2) || in.src == S_CHOIR || in.src == S_AMP) {
        float c = powf(2.0f, in.depth / 1200.0f);
        t.det[0] = c; t.det[1] = 1.0f / c;
        t.ph[1] = 0.37f; t.ph[2] = 0.71f;              // out of step, or they start as one loud saw
    }
    if (in.src == S_CHOIR) { t.f[0] = band(680, 5); t.f[1] = band(1120, 7); t.f[2] = band(2600, 8); }
}

static float step(float& ph, float dt) { float p = ph; ph += dt; if (ph >= 1.0f) ph -= 1.0f; return p; }

static float drum_sample(Tone& t) {
    float secs = t.age++ / (float)audio_rate(), n = noise(t);
    t.env *= t.dk;
    if (t.env < 0.001f) t.on = false;
    switch (t.key) {
    case D_KICK: {
        float p = step(t.ph[0], (46.0f + 130.0f * expf(-secs * 38.0f)) / audio_rate());
        return (sinf(TAU_F * p) + (secs < 0.004f ? n * 0.25f : 0.0f)) * t.env;
    }
    case D_TOM: {
        float p = step(t.ph[0], (95.0f + 90.0f * expf(-secs * 18.0f)) / audio_rate());
        return sinf(TAU_F * p) * t.env * 0.8f;
    }
    case D_SNARE: {
        float p = step(t.ph[0], (175.0f + 60.0f * expf(-secs * 40.0f)) / audio_rate());
        t.y += 0.55f * (n - t.y);                      // the hiss, its top taken off
        return (t.y * 0.65f + sinf(TAU_F * p) * 0.45f * expf(-secs * 22.0f)) * t.env;
    }
    default:                                           // the hats: noise with the bottom taken out
        t.y += 0.45f * (n - t.y);
        return (n - t.y) * t.env * 0.45f;
    }
}

// The next sample of a note, before its loudness and pan. Turns itself off.
static float tone_sample(Tone& t) {
    const Inst& in = *t.in;
    if (in.src == S_DRUMS) return drum_sample(t);
    if (t.age >= t.len)  { t.env *= t.rk; if (t.env < 0.0005f) t.on = false; }
    else if (!t.risen)   { t.env += t.ak; if (t.env >= 1.0f) { t.env = 1.0f; t.risen = true; } }
    else                 { t.env = in.s + (t.env - in.s) * t.dk; if (t.env < 0.0005f) t.on = false; }

    float hz = t.hz;
    if (t.age < t.slide_frames) {
        float remaining = 1.0f - t.age / (float)t.slide_frames;
        hz += t.slide_hz * remaining * remaining;
    }
    float dt = hz / audio_rate();
    if (in.vib > 0.0f) {                               // held notes only: it arrives after a quarter second
        float secs = t.age / (float)audio_rate();
        if (secs > 0.25f) dt *= 1.0f + in.vib * fminf((secs - 0.25f) * 3.0f, 1.0f) * sinf(TAU_F * 5.4f * secs);
    }
    float x = 0.0f;
    switch (in.src) {
    case S_PULSE: x = pulse(step(t.ph[0], dt), dt, in.shape); break;
    case S_BIPOLAR: {
        // Opposite pulses half a cycle apart cancel the even harmonics.
        float p = step(t.ph[0], dt);
        float q = p < 0.5f ? p + 0.5f : p - 0.5f;
        x = 0.5f * (pulse(p, dt, in.shape) - pulse(q, dt, in.shape));
        break;
    }
    case S_TRI: {                                      // the NES's own: 16 levels up and down
        float v = 1.0f - fabsf(step(t.ph[0], dt) - 0.5f) * 2.0f;
        x = floorf(v * 15.99f) / 7.5f - 1.0f;
        break;
    }
    case S_SAWS:
        for (int k = 0; k < (int)in.shape; k++) { float d = dt * t.det[k]; x += saw(step(t.ph[k], d), d); }
        x /= sqrtf(in.shape);
        break;
    case S_FM: {
        t.mod *= t.mk;
        float m = sinf(TAU_F * step(t.ph[1], fmodf(dt * in.shape, 1.0f)));
        x = sinf(TAU_F * step(t.ph[0], dt) + m * in.depth * (0.12f + 0.88f * t.mod));
        break;
    }
    case S_FLUTE: {
        float p = step(t.ph[0], dt);
        x = sinf(TAU_F * p) + 0.22f * sinf(TAU_F * 2.0f * p) + 0.10f * sinf(TAU_F * 3.0f * p) + noise(t) * 0.035f;
        break;
    }
    case S_CHOIR: {
        float d0 = dt * t.det[0], d1 = dt * t.det[1];
        float s = saw(step(t.ph[0], d0), d0) + saw(step(t.ph[1], d1), d1);
        x = run(t.f[0], s) * 1.6f + run(t.f[1], s) * 1.1f + run(t.f[2], s) * 0.5f + s * 0.06f;
        break;
    }
    case S_AMP: {                                      // two strings and the fifth, into one amplifier: the
        float d0 = dt * t.det[0], d1 = dt * t.det[1], d2 = dt * 1.4983f;   // grit is in how they clash there
        float s = saw(step(t.ph[0], d0), d0) + saw(step(t.ph[1], d1), d1) + in.fifth * saw(step(t.ph[2], d2), d2);
        t.held += 0.016f * (s - t.held);               // its low end, kept out of the drive or it farts
        x = tanhf((s - t.held) * in.shape * (0.08f + 0.5f * t.env));
        t.open += 0.2f * (x - t.open);                 // the speaker: its bite, about 2-5 kHz, pushed forward
        x = t.open + in.bite * (x - t.open);
        break;
    }
    default: break;
    }
    if (in.crush > 1) {
        if (t.age % in.crush == 0) t.held = roundf(x * 40.0f) / 40.0f;
        x = t.held;
    }
    if (in.lp_env > 0.0f) {
        t.open *= t.ok;
        if (t.age % 16 == 0) t.lp = alpha_for(in.lp + in.lp_env * t.open);
    }
    t.y += t.lp * (x - t.y);
    t.age++;
    return t.y * t.env;
}

// ── The player ───────────────────────────────────────────────────────────────

struct Player {
    const Song* song = nullptr;
    int    pos = 0, next = 0;                // the frame in the song, and the event due
    int    passes = -1;                      // times through left; -1 for ever
    float  fade = 1.0f, fade_step = 0.0f;
    const Song* queued = nullptr;            // starts when the fade is done
    bool   changing = false;
    float  vol = -1.0f;                      // eased, so the OPTIONS blocks don't click
    unsigned count = 0;
    Tone   tones[SYNTH_VOICES];
    std::vector<float> el, er;               // the echo's lines
    int    ew = 0;
    float  elp = 0, erp = 0, bl = 0, br = 0;
};

static void player_init(Player& p) {
    p.el.assign(audio_rate(), 0.0f);
    p.er.assign(audio_rate(), 0.0f);
}

static void player_start(Player& p, const Song* s) {
    p.song = s;
    p.pos = p.next = 0;
    p.fade = 1.0f; p.fade_step = 0.0f;
    p.queued = nullptr; p.changing = false;
    for (Tone& t : p.tones) t.on = false;
    std::fill(p.el.begin(), p.el.end(), 0.0f);
    std::fill(p.er.begin(), p.er.end(), 0.0f);
    p.elp = p.erp = p.bl = p.br = 0.0f;
}

static void player_mix(Player& p, float* out, int frames, float vol) {
    static const float BUS = alpha_for(10500.0f), ECHO_LP = alpha_for(3200.0f);
    if (p.vol < 0.0f) p.vol = vol;
    int cap = (int)p.el.size();
    for (int i = 0; i < frames && p.song; i++) {
        // Into the next song on the very frame this one ends. Only the notes
        // change hands: what is ringing, and the echo, carry across.
        if (p.pos >= p.song->length && p.song->next) {
            p.song = p.song->next;
            p.pos = p.next = 0;
        }
        const Song& s = *p.song;
        if (p.pos >= s.length && p.passes != 0) {
            if (p.passes > 0) p.passes--;
            if (p.passes != 0) {                       // round again; what is ringing rings on
                p.pos  = s.loop_from;
                p.next = 0;
                while (p.next < (int)s.events.size() && s.events[p.next].at < p.pos) p.next++;
            }
        }
        while (p.next < (int)s.events.size() && s.events[p.next].at <= p.pos) {
            const Event& e = s.events[p.next++];
            Tone* t = nullptr;
            for (Tone& c : p.tones) if (!c.on) { t = &c; break; }
            if (!t) {                                  // all busy: the quietest goes
                t = &p.tones[0];
                for (Tone& c : p.tones) if (c.env * c.amp < t->env * t->amp) t = &c;
            }
            tone_start(*t, s.parts[e.part], e, ++p.count);
        }
        p.pos++;

        float l = 0.0f, r = 0.0f, sl = 0.0f, sr = 0.0f;
        for (Tone& t : p.tones) {
            if (!t.on) continue;
            float x = tone_sample(t) * t.amp;
            l  += x * t.l;          r  += x * t.r;
            sl += x * t.l * t.send; sr += x * t.r * t.send;
        }
        // The echo: each side feeds mostly itself and a little the other, and
        // every repeat is duller than the last, as the SNES's filter made it.
        int rd = p.ew - std::min((int)(s.echo_ms * 0.001f * audio_rate()), cap - 1);
        if (rd < 0) rd += cap;
        p.elp += ECHO_LP * (p.el[rd] - p.elp);
        p.erp += ECHO_LP * (p.er[rd] - p.erp);
        p.el[p.ew] = sl + (p.elp * 0.7f + p.erp * 0.3f) * s.echo_fb;
        p.er[p.ew] = sr + (p.erp * 0.7f + p.elp * 0.3f) * s.echo_fb;
        if (++p.ew >= cap) p.ew = 0;

        p.bl  += BUS * (l + p.elp * s.echo_level - p.bl);
        p.br  += BUS * (r + p.erp * s.echo_level - p.br);
        p.vol += 0.002f * (vol - p.vol);
        float g = 0.5f * s.gain * p.vol * p.fade;
        out[i * 2]     += p.bl * g;
        out[i * 2 + 1] += p.br * g;

        if (p.changing && (p.fade -= p.fade_step) <= 0.0f) player_start(p, p.queued);
    }
}

// ── The game's one player ────────────────────────────────────────────────────

static std::vector<Song> s_songs;            // filled once, before the device opens
static Player            s_player;
static std::string       s_want;             // what was last asked for

int music_load_all() {
    s_songs.clear();
    player_init(s_player);
    Motifs motifs;
    load_motifs(std::string(MUSIC_DIR) + "/motifs.txt", motifs);
    std::error_code ec;
    std::filesystem::directory_iterator it(MUSIC_DIR, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        if (it->path().extension() != ".song") continue;
        Song s;
        std::string err;
        if (load_song(it->path().string(), motifs, s, &err)) s_songs.push_back(std::move(s));
        else printf("Music: %s: %s\n", it->path().string().c_str(), err.c_str());
    }
    for (Song& s : s_songs) {                // the list is whole now: these pointers hold
        for (const Song& c : s_songs) if (c.name == s.follow) s.next = &c;
        if (!s.follow.empty() && !s.next) printf("Music: %s: no song called %s to go on to\n", s.name.c_str(), s.follow.c_str());
    }
    return (int)s_songs.size();
}

void music_play(const char* name, float fade_secs) {
    if (!audio_ready() || s_want == name) return;
    s_want = name;
    const Song* s = nullptr;
    for (const Song& c : s_songs) if (c.name == name) s = &c;
    if (!s && *name) printf("Music: no song called %s\n", name);
    audio_lock();
    // Already running on into it, or about to: the song does it on the beat,
    // whichever of the game's clock and the sound card's is ahead.
    const Song* on = s_player.changing ? nullptr : s_player.song;
    if (s && on && (on == s || on->next == s)) { audio_unlock(); return; }
    if (!s_player.song || fade_secs <= 0.0f) player_start(s_player, s);
    else {
        s_player.queued    = s;
        s_player.changing  = true;
        s_player.fade_step = 1.0f / (fade_secs * audio_rate());
    }
    audio_unlock();
}

void music_stop(float fade_secs) { music_play("", fade_secs); }

void music_mix(float* out, int frames, float vol) { player_mix(s_player, out, frames, vol); }

int music_render_file(const char* path, int passes, float** out, int* loop_at, char* err, int err_size) {
    Motifs motifs;
    Song s;
    std::string why;
    load_motifs(std::string(MUSIC_DIR) + "/motifs.txt", motifs);
    if (!load_song(path, motifs, s, &why)) { snprintf(err, err_size, "%s", why.c_str()); return 0; }
    Song after;                              // a song with a "next": the join, then that song once
    if (!s.follow.empty()) {
        std::string ap = (std::filesystem::path(path).parent_path() / (s.follow + ".song")).string();
        if (!load_song(ap, motifs, after, &why)) { snprintf(err, err_size, "next: %s", why.c_str()); return 0; }
        s.next = &after;
        passes = 1;
    }
    Player p;
    player_init(p);
    player_start(p, &s);
    p.passes = passes;
    int n = s.length + after.length + (passes - 1) * (s.length - s.loop_from) + 2 * audio_rate();
    float* buf = (float*)SDL_calloc((size_t)n * 2, sizeof(float));
    for (int i = 0; i < n; i += 512) player_mix(p, buf + i * 2, std::min(512, n - i), 1.0f);
    *out = buf;
    *loop_at = s.length;
    return n;
}
