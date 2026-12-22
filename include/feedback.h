#ifndef FEEDBACK_H
#define FEEDBACK_H

#include <SDL2/SDL.h>

// Ctrl+S in game (the user, 2026-12-16: "takes a picture of the current screen
// and i can type a message explaining whats wrong"): the frame as drawn, a note
// typed over it, both kept in playtest/feedback/ with where it was taken, and a
// line in playtest/feedback/notes.md.

// Is this event the Ctrl+S that asks for it?
bool feedback_wanted(const SDL_Event* e);

// Take the frame (frame_tex, or the window without one), ask for the note, and
// save. `context` is a few lines of where the game was. Blocks until Enter
// (saved) or Esc (thrown away); returns false if the window was closed meanwhile.
bool feedback_take(SDL_Renderer* ren, SDL_Texture* frame_tex, int logical_w, int logical_h,
                   const char* context);

#endif
