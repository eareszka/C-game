#ifndef INTERIOR_H
#define INTERIOR_H

#include <SDL2/SDL.h>
#include <stdint.h>
#include "entity.h"
#include "input.h"

// Single-screen building interiors: 20x15 tiles of 32px fills 640x480 exactly,
// so no camera/scrolling is needed. Each building on the starting island has
// its own, drawn (art/structures/interiors) and packed into interiors.h.

#define IMAP_W    20
#define IMAP_H    15
#define IMAP_TILE 32

enum InteriorTile : uint8_t {
    INT_VOID  = 0,   // outside the room — drawn as darkness, solid
    INT_WALL  = 1,
    INT_FLOOR = 2,
    INT_EXIT  = 3,   // doormat — stand on it + confirm to leave
};

struct InteriorMap {
    uint8_t tiles[IMAP_H][IMAP_W];  // semantic layer: void/wall/floor/exit
    int     atlas[IMAP_H][IMAP_W];  // tileset.png index per cell, -1 = none (prebuilt only)
    int     furn[IMAP_H][IMAP_W];   // the furniture's layer over it: the same, -1 = none
    bool    prebuilt;               // true: draw from the atlas; false: flat placeholder colours
    bool    nes;                    // true: its own art, assets/interiors/room_<id>.png (tools/interior_nes.py)
    float enter_x, enter_y;   // where the feet stand coming in: the middle of
                              // the way out's floor (its 'E' cells, walkable part)
    int id;
};

struct InteriorPlayer {
    float x, y;
    float speed;
    int   at_exit;   // 1 if player's feet are on an INT_EXIT tile
};

void interior_load(InteriorMap* im, int interior_id);
// Whether the player, their sprite's top-left at (x, y), can stand there.
bool interior_feet_fit(const InteriorMap* im, float x, float y);
// Whether feet centred at (feet_x, feet_y) are in the way out's hitbox: the
// floor before the door, along the wall it is in.
bool interior_at_exit(const InteriorMap* im, float feet_x, float feet_y);
// Stairs to another floor of the house: the room they reach when feet centred
// at (feet_x, feet_y) are on them, with where the feet arrive there; -1 if none.
int interior_stairs(const InteriorMap* im, float feet_x, float feet_y, float* arrive_x, float* arrive_y,
                    int* face = nullptr);   // face: the way into the room arrived in (FACE_*)
// Room `room`'s stairs number i: the room they reach and where the feet arrive there.
// False past its last. For starting a test run inside a room (main.cpp --room).
bool interior_stairs_info(int room, int i, int* to, float* arrive_x, float* arrive_y);
void interior_player_init(InteriorPlayer* ip, Player* player, const InteriorMap* im);
void interior_player_update(InteriorPlayer* ip, Player* player, const Input* in,
                            float dt, const InteriorMap* im);
// atlas_tex: the tileset.png texture (tilemap_get_town_tex()); may be null,
// in which case prebuilt interiors fall back to flat placeholder colours.
void interior_draw(const InteriorMap* im, SDL_Renderer* ren, SDL_Texture* atlas_tex);
// After the player, as tilemap_draw_over_player: what in a drawn room stands in
// front of them -- the box their sprite covers, feet meeting the floor at feet_y.
// A room's chest (a barn's, room_N_chest.txt): the point its prompt is asked from, screen
// pixels; false if the room has none.
bool interior_chest(const InteriorMap* im, float* px, float* py);
// Whether to draw the room's chest open (the game keeps that per barn: persist_barn_chest_*).
void interior_set_chest_open(bool open);
void interior_draw_over_player(const InteriorMap* im, SDL_Renderer* ren,
                               float x, float y, float w, float h, float feet_y);

#endif
