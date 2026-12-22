#include "feedback.h"
#include "core.h"
#include "fc_palette.h"
#include "tilemap.h"
#include <SDL2/SDL_image.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>
#include <filesystem>

static const char* FEEDBACK_DIR = "playtest/feedback";
static const int NOTE_MAX = 500;

bool feedback_wanted(const SDL_Event* e) {
    return e->type == SDL_KEYDOWN && !e->key.repeat && e->key.keysym.sym == SDLK_s
        && (e->key.keysym.mod & KMOD_CTRL);
}

// The frame as the player sees it, at its own pixels (the frame texture is the
// logical size times the frame scale, so no letterbox and no window smoothing).
static SDL_Surface* capture(SDL_Renderer* ren, SDL_Texture* frame_tex, int logical_w, int logical_h) {
    int w, h;
    if (frame_tex) {
        SDL_QueryTexture(frame_tex, nullptr, nullptr, &w, &h);
        SDL_SetRenderTarget(ren, frame_tex);
    } else {
        SDL_GetRendererOutputSize(ren, &w, &h);
    }
    SDL_RenderSetLogicalSize(ren, 0, 0);
    SDL_RenderSetViewport(ren, nullptr);
    SDL_RenderSetScale(ren, 1.0f, 1.0f);
    SDL_Surface* s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (s && SDL_RenderReadPixels(ren, nullptr, SDL_PIXELFORMAT_ARGB8888, s->pixels, s->pitch) != 0) {
        SDL_FreeSurface(s);
        s = nullptr;
    }
    SDL_RenderSetLogicalSize(ren, logical_w, logical_h);
    return s;
}

// Wrapped at words into lines no wider than max_px at scale 2.
static std::vector<std::string> wrap(const std::string& text, int max_px) {
    std::vector<std::string> lines;
    std::string line;
    size_t i = 0;
    while (i < text.size()) {
        size_t j = text.find(' ', i);
        if (j == std::string::npos) j = text.size();
        std::string word = text.substr(i, j - i);
        std::string trial = line.empty() ? word : line + " " + word;
        if (text_width(trial.c_str(), 2) <= max_px) line = trial;
        else {
            if (!line.empty()) lines.push_back(line);
            line.clear();
            for (char c : word) {                      // a word wider than the box is cut
                if (text_width((line + c).c_str(), 2) > max_px) { lines.push_back(line); line.clear(); }
                line += c;
            }
        }
        i = j + 1;
        if (j < text.size() && i == text.size()) line += " ";   // a space just typed shows
    }
    lines.push_back(line);
    return lines;
}

static void draw_note(SDL_Renderer* ren, SDL_Texture* shot, const std::string& note, int lw, int lh) {
    SDL_SetRenderTarget(ren, nullptr);
    SDL_RenderSetLogicalSize(ren, lw, lh);
    fc_draw_color(ren, 10, 10, 20, 255);
    SDL_RenderClear(ren);
    if (shot) SDL_RenderCopy(ren, shot, nullptr, nullptr);
    const int BX = 16, BW = lw - 32, BH = 176, BY = lh - BH - 12, PAD = 16, LINE = 20;
    draw_nes_panel(ren, BX, BY, BW, BH);
    draw_text(ren, "WHAT'S WRONG?", BX + PAD, BY + 12, 2, 255, 255, 80);
    draw_text(ren, "ENTER SAVES   ESC THROWS IT AWAY", BX + BW - PAD - text_width("ENTER SAVES   ESC THROWS IT AWAY", 1),
              BY + 16, 1, 180, 180, 180);
    std::string shown = note + ((SDL_GetTicks() / 400) % 2 ? "_" : " ");
    std::vector<std::string> lines = wrap(shown, BW - PAD * 2);
    const int ROWS = (BH - 40 - 12) / LINE;
    size_t first = lines.size() > (size_t)ROWS ? lines.size() - ROWS : 0;
    for (size_t k = first; k < lines.size(); k++)
        draw_text(ren, lines[k].c_str(), BX + PAD, BY + 40 + (int)(k - first) * LINE, 2, 252, 252, 252);
    SDL_RenderPresent(ren);
}

static void save(SDL_Surface* s, const std::string& note, const char* context) {
    std::error_code ec;
    std::filesystem::create_directories(FEEDBACK_DIR, ec);
    time_t now = time(nullptr);
    struct tm lt = *localtime(&now);
    char stamp[32], when[32];
    strftime(stamp, sizeof(stamp), "%Y-%m-%d_%H%M%S", &lt);
    strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", &lt);
    std::string base = std::string(FEEDBACK_DIR) + "/" + stamp;
    if (IMG_SavePNG(s, (base + ".png").c_str()) != 0)
        printf("feedback: could not save %s.png: %s\n", base.c_str(), IMG_GetError());
    if (FILE* f = fopen((base + ".txt").c_str(), "w")) {
        fprintf(f, "%s\n\n%s\nworldgen %d\nframe %dx%d\ntaken %s\n", note.empty() ? "(no note)" : note.c_str(),
                context, (int)WORLDGEN_VERSION, s->w, s->h, when);
        fclose(f);
    }
    if (FILE* f = fopen((std::string(FEEDBACK_DIR) + "/notes.md").c_str(), "a")) {
        fprintf(f, "- %s `%s.png` -- %s\n", when, stamp, note.empty() ? "(no note)" : note.c_str());
        fclose(f);
    }
    printf("feedback: saved %s.png\n", base.c_str());
}

bool feedback_take(SDL_Renderer* ren, SDL_Texture* frame_tex, int lw, int lh, const char* context) {
    SDL_Surface* s = capture(ren, frame_tex, lw, lh);
    if (!s) { printf("feedback: could not read the frame: %s\n", SDL_GetError()); return false; }
    SDL_Texture* shot = SDL_CreateTextureFromSurface(ren, s);
    std::string note;
    bool done = false, keep = false;
    SDL_StartTextInput();
    SDL_FlushEvent(SDL_TEXTINPUT);                     // not the S of Ctrl+S
    while (!done) {
        draw_note(ren, shot, note, lw, lh);
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 100)) continue;
        do {
            if (e.type == SDL_QUIT) { SDL_PushEvent(&e); done = keep = true; break; }
            if (e.type == SDL_TEXTINPUT) {
                for (const char* c = e.text.text; *c; c++)
                    if (*c >= 32 && *c < 127 && (int)note.size() < NOTE_MAX) note += *c;
            } else if (e.type == SDL_KEYDOWN) {
                SDL_Keycode k = e.key.keysym.sym;
                if (k == SDLK_BACKSPACE && !note.empty()) note.pop_back();
                else if (k == SDLK_RETURN || k == SDLK_KP_ENTER) { done = keep = true; break; }
                else if (k == SDLK_ESCAPE) { done = true; break; }
            }
        } while (SDL_PollEvent(&e));
    }
    if (keep) save(s, note, context);
    if (shot) SDL_DestroyTexture(shot);
    SDL_FreeSurface(s);
    return keep;
}
