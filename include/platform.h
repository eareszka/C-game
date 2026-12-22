#ifndef PLATFORM_H
#define PLATFORM_H

#include <SDL2/SDL.h>

typedef struct Platform {
    SDL_Window* window;
    SDL_Renderer* renderer;
    int width;
    int height;
} Platform;

bool platform_init(Platform* p, const char* title, int width, int height);
void platform_shutdown(Platform* p);
// Ends the process here, without waiting for other threads or running any
// destructors. Everything worth keeping must already be written and closed.
[[noreturn]] void platform_exit_now();

#endif
