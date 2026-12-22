#ifndef POI_H
#define POI_H

#include <stdint.h>
#include <functional>
#include <initializer_list>
#include "entity.h"
#include "crafting.h"

// The unique places (the user, 2026-12-12: "how many individual pois unique ones will be
// needed to make the world feel fun to explore"): each stands exactly once in a world, on
// its own ground. Their pieces are art/structures/pois/, what stands where in each is
// src/poi_layout.inc (worldgen), and what they do is src/poi.cpp.
enum PoiId {
    POI_CHARCOAL,       // forest: the charcoal burner's clearing
    POI_SAME_TREE,      // forest: nine trees the same, but one
    POI_MUSHROOMS,      // forest: the mushrooms' court
    POI_DUEL,           // plains: the duelling ground
    POI_SCARECROWS,     // plains: twelve scarecrows in a ring
    POI_TABLE,          // plains: a long table laid for nobody
    POI_WAGONS,         // desert: the wagon ring
    POI_CACTUS,         // desert: the cactus in a coat and hat
    POI_CHESS,          // desert: the giant chessboard
    POI_SPRING,         // snow: the hot spring
    POI_SCULPTOR,       // snow: the ice sculptor
    POI_FOOTPRINTS,     // snow: one set of footprints
    POI_CONGREGATION,   // wasteland: the red figures at their pulpit
    POI_LANTERNS,       // wasteland: the lantern path
    POI_EYE,            // wasteland: the eye in the pool
    // batch 2 (2026-12-15): none like anything already in the world
    POI_PIANO,          // forest: a piano in a clearing, played
    POI_BATHTUB,        // forest: a clawfoot tub of rainwater, the door's key at its bottom
    POI_LAUNDRY,        // forest: washing on the line, nobody about
    POI_BANDSTAND,      // plains: an empty bandstand that plays when you come near
    POI_BOOT,           // plains: a boot as big as a cottage, a chest by its heel
    POI_BALLOON,        // plains: a balloon come down, its basket tipped
    POI_BIRDHOUSES,     // plains: a pole hung with birdhouses
    POI_GLASS,          // desert: sand fused to glass, your reflection late
    POI_HOURGLASS,      // desert: a giant hourglass; flip it and wait
    POI_RAIN,           // desert: one small cloud raining on flowers
    POI_DOOR,           // snow: a door with no house, locked, to another place
    POI_FISHING,        // snow: a fishing hole in the ice
    POI_GLOBE,          // snow: a snow globe a house wide
    POI_STAIRCASE,      // wasteland: steps climbing to nothing
    POI_BLANK,          // wasteland: no texture, no sound
    POI_BOTTLES,        // coast: bottles along the water, one with a letter
    POI_CHAIR,          // coast: an armchair on a one-tile island
    POI_COUNT
};

// Where each stands: the top left tile of its ground (poi_size), and whether this world
// has it laid.
struct PoiPlacement { short x, y; uint8_t laid; };

// What has been done at each, a bit a thing: saved whole (save.cpp), and read by worldgen
// as it lays them, so a mound dug open is still open when the world regrows.
enum { POI_DONE = 1,        // its one thing done: the gift taken, the meal eaten, the hat gone, the mound dug, the game won
       POI_OPENED = 2 };    // its chest opened
// The sculptor's: bit i, a statue of STORY_BOSSES[i]. The congregation's and the eye's are
// how they stand this moment, set by poi_update from where the player is.
enum { POI_TURNED = 1 << 8, POI_HALF = 1 << 9, POI_SHUT = 1 << 10 };
// Any place's: come within sight of it (the door goes to one not yet seen), and marked on the
// map by the bottle's letter. The hourglass is TURNED while its sand runs.
enum { POI_SEEN = 1 << 11, POI_MARKED = 1 << 12 };
// The bottle shore's: bit POI_BOTTLE_READ << k, bottle k's note read (each marks a place);
// DONE once all of them are.
enum { POI_BOTTLE_READ = 1 << 2, POI_BOTTLE_COUNT = 6 };
// The rooms of their own (assets/interiors/room_<n>, art/interiors_nes/): inside the Giant's
// Boot, and the lighthouse keeper's at the foot of the tower.
enum { POI_BOOT_ROOM = 8, LIGHTHOUSE_ROOM = 9 };
uint16_t* poi_states();     // POI_COUNT of them

struct Tilemap;
struct Camera;
struct SDL_Renderer;
struct SDL_Texture;
void poi_size(int id, int* w, int* h);                       // its ground, in tiles
const char* poi_name(int id);
int  poi_at(const Tilemap* map, int x, int y, int margin = 0);   // the place whose ground (and margin tiles round it) holds tile (x, y), or -1
void poi_refresh(Tilemap* map, int id);                      // its pieces laid again as its state now has them
int  poi_take_opened();                                      // the place whose chest was just opened, once, or -1
bool poi_whole(const Tilemap* map, int id);                  // every piece of it still in the overlay (tools/poicensus.cpp)

// Each frame out of doors, the feet at (fx, fy): what looks back at the player.
void poi_update(Tilemap* map, float fx, float fy);
// What is in reach of the feet: what it is, and what pressing Z would do.
struct PoiSpot { int poi, what; const char* prompt; };
bool poi_spot_at(const Tilemap* map, float fx, float fy, PoiSpot* out);
// Z pressed there. The speech box is the game's own (main.cpp say / ask).
struct PoiUi {
    std::function<void(const char*)> say;
    std::function<void(const char*, std::initializer_list<const char*>, std::function<void(int)>)> ask;
    std::function<void(int, int)> go;      // put the player's feet on tile (x, y): the door in the snow
    std::function<void(int)> enter;        // go into room n by the place's door (the Giant's Boot)
};
// The tile to arrive at for place `id`: the nearest open one to the middle of its front edge.
bool poi_arrival(const Tilemap* map, int id, int* tx, int* ty);
// What the places do to the sound: nullptr, nothing; "" silence (the Blank); else a song
// (the bandstand). From the last poi_update.
const char* poi_song();
// The glass patch's reflection: the player's frame, drawn late and upside down on the glass.
// Call each frame before the player is drawn, with the feet's sprite origin and frame.
void poi_draw_reflection(SDL_Renderer* renderer, const Camera* cam, const Tilemap* map,
                         SDL_Texture* sprite, float x, float y, int frame, int w, int h);
// The animated pieces (laundry, hourglass, rain, the globe's snow): the sheet cell drawn for
// laid cell `id` on the world's beat, or id. And the map's marks (the bottle's letter).
int  poi_frame_cell(int id);
void poi_use(const PoiSpot& spot, Tilemap* map, Player* player, PoiUi ui);
// Where the people at a place stand: the top left of a player-sized frame, world pixels.
bool poi_person_at(const Tilemap* map, int poi, int tx, int ty, float* x, float* y);
// The charcoal burner's trade, and what the ice sculptor says for what has been beaten.
const char* poi_hermit_trade(Player* player);
const char* poi_sculptor_line();
// The hot spring's steam, over everyone.
void poi_draw_over(SDL_Renderer* renderer, const Camera* cam, const Tilemap* map);

#endif
