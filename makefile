CXX = g++
# -O2 because the player waits for worldgen. It is two dozen passes over a
# nine-million-tile map, and unoptimised it took twenty-four seconds against
# four with this on -- the same world either way, verified by hashing every tile
# and overlay on four seeds before and after. No -ffast-math and nothing else
# that would let the compiler reassociate float arithmetic: worldgen is seeded
# and reproducible, and a world that differs between builds is a bug that only
# shows up on someone else's machine.
CXXFLAGS = -O2 -w -std=c++17 -Iinclude -MMD -MP
# Lazy on purpose: expanding this outside MSYS2 makes make print a CreateProcess
# warning, so the forwarding decision below is taken without touching it.
SDL_FLAGS = $(shell pkg-config --cflags --libs sdl2 SDL2_image)

# The SDL2 toolchain lives in MSYS2 MINGW64 and pkg-config is only on PATH
# inside it, so `make` from PowerShell, cmd or Git Bash used to link with no SDL
# libraries at all. Re-enter MINGW64 and run the real build there instead.
#
# HAVE_PKGCONF is the test for "already inside MINGW64": that POSIX path only
# resolves for MSYS2's own make. A Windows make reads it as C:\mingw64\... and
# finds nothing, which is exactly the answer we want from cmd or Git Bash.
MSYS2_BASH   := $(wildcard C:/msys64/usr/bin/bash.exe)
HAVE_PKGCONF := $(wildcard /mingw64/bin/pkg-config.exe)

ifneq ($(MSYS2_BASH),)
    ifeq ($(HAVE_PKGCONF),)
        ifneq ($(MSYS2_FORWARDED),1)
            FORWARD_TO_MSYS2 := 1
        endif
    endif
endif

ifeq ($(FORWARD_TO_MSYS2),1)

GOALS := $(if $(MAKECMDGOALS),$(MAKECMDGOALS),all)

.PHONY: $(GOALS) msys2-forward

# Which shell make hands this recipe to is not the same everywhere. Git Bash
# puts sh.exe on PATH so make uses that; from cmd or PowerShell there is no sh
# to find and make falls back to cmd.exe, which understands neither a
# `VAR=value command` prefix nor a backslash-continued recipe line. So the call
# below is one line, and MSYSTEM travels as an exported make variable rather
# than a shell assignment -- make writes it into the child environment itself
# and neither shell has to parse it. It has to be set before bash starts, not
# inside the -lc string: /etc/profile reads MSYSTEM to pick the PATH a login
# shell gets, and by the time that string runs the choice is already made.
export MSYSTEM = MINGW64

# Every goal hangs off the single forwarding rule, so `make clean all` crosses
# into MSYS2 once rather than once per goal.
$(GOALS): msys2-forward
	@:

msys2-forward:
	@"$(MSYS2_BASH)" -lc "cd '$(CURDIR)' && exec make MSYS2_FORWARDED=1 $(GOALS)"

else

ifeq ($(strip $(SDL_FLAGS)),)
ifneq ($(MAKECMDGOALS),clean)
$(error pkg-config found no SDL2 flags. From an MSYS2 MINGW64 shell: pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-pkgconf mingw-w64-x86_64-SDL2 mingw-w64-x86_64-SDL2_image make)
endif
endif

# MinGW's linker appends .exe, so the target name has to match or make will
# relink every time and `make run` won't find the binary it just built. Ask the
# compiler what it targets rather than trusting $(OS), which isn't exported into
# every shell that can run this makefile.
ifneq (,$(findstring mingw,$(shell $(CXX) -dumpmachine)))
    EXE = .exe
endif

SRC = $(wildcard src/*.cpp)
OBJ = $(SRC:.cpp=.o)
DEP = $(OBJ:.o=.d)

TARGET = game$(EXE)

.PHONY: all run clean tile_editor dngshot dngcensus spawncensus battlecensus oreprof dngportals shot coastprobe sheetcensus cliffprobe sfxdump musicdump biomecensus propcheck poicensus roomcensus wildcensus chasecheck tumblecheck cliff_leak_check movecensus

all: $(TARGET)

$(TARGET): $(OBJ)
	$(CXX) $(OBJ) -o $(TARGET) $(SDL_FLAGS) -lm -lpthread

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

-include $(DEP)

run: $(TARGET)
	./$(TARGET)

# Alias so `make tile_editor` still works when the real output is tile_editor.exe
tile_editor: tile_editor$(EXE)

tile_editor$(EXE): tools/tile_editor.cpp
	$(CXX) -std=c++17 -O2 tools/tile_editor.cpp -o $@ $(SDL_FLAGS)

# Shared recipe for the headless console tools -- they link the game's own
# objects minus its main() and run without a window. dungeon.h pulls in SDL.h,
# which #defines main to SDL_main unless SDL_MAIN_HANDLED is set first -- and
# pkg-config's own --cflags injects -Dmain=SDL_main independently of that, same
# gotcha documented in tools/genprof.cpp. -Umain cancels the latter;
# SDL_MAIN_HANDLED stops the former; stripping -lSDL2main/-mwindows keeps these
# plain console exes instead of windowed ones wanting a WinMain.
HEADLESS_OBJ  = $(filter-out src/main.o,$(OBJ))
# The same set again for a probe that brings its own tilemap.o -- see coastprobe.
TRACE_OBJ     = $(filter-out src/tilemap.o,$(HEADLESS_OBJ))
HEADLESS_LIBS = $(shell pkg-config --libs sdl2 SDL2_image | sed 's/-lSDL2main//; s/-mwindows//')
HEADLESS_CXX  = $(CXX) -std=c++17 -O2 -Iinclude -w -DSDL_MAIN_HANDLED \
                $(shell pkg-config --cflags sdl2 SDL2_image) -Umain

# Does the way behind a cliff wall join ground that was apart? Exits 1 if so.
cliff_leak_check: cliff_leak_check$(EXE)

cliff_leak_check$(EXE): tools/cliff_leak_check.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/cliff_leak_check.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Headless cave-art preview tool.
dngshot: dngshot$(EXE)

dngshot$(EXE): tools/dngshot.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/dngshot.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Dungeon archetype census across many world seeds. Run it from the repo root --
# it reads assets/tileset.png by relative path.
dngcensus: dngcensus$(EXE)

dngcensus$(EXE): tools/dngcensus.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/dngcensus.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Spawn census: dungeon difficulty quantiles (src/dungeon.cpp TIER_CUTS) and
# which enemies the spawn picker chooses where. Same repo-root rule as dngcensus.
spawncensus: spawncensus$(EXE)

spawncensus$(EXE): tools/spawncensus.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/spawncensus.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Battle census: one fight played headless by a dodge bot -- hits, bullet
# peak against the cap, point-blank spawns (tools/battlecensus.cpp). Repo root.
battlecensus: battlecensus$(EXE)

battlecensus$(EXE): tools/battlecensus.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/battlecensus.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Movement census: every enemy's aimed-shot hit rate with the battle's
# movement rule off and on, worst first (tools/movecensus.cpp). Repo root.
movecensus: movecensus$(EXE)
	./movecensus$(EXE)

movecensus$(EXE): tools/movecensus.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/movecensus.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Cave difficulty census: which material band each cave system lands in, and
# the quantile cut points that give the shares in include/dungeon_kinds.h.
# Same repo-root rule as dngcensus.
oreprof: oreprof$(EXE)

oreprof$(EXE): tools/oreprof.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/oreprof.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Stair audit across every archetype and every way one can be bound to the
# overworld. Exits non-zero on a broken invariant, so it can gate a build.
dngportals: dngportals$(EXE)

dngportals$(EXE): tools/dngportals.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/dngportals.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Every synthesized sound effect written out as a WAV (build_tmp/sfx/) to
# audition, and checked for silence, NaN and clipping. Exits non-zero on a bad clip.
biomecensus: biomecensus$(EXE)

biomecensus$(EXE): tools/biomecensus.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/biomecensus.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# The desert's rolling tumbleweeds stay out of shut ground and go somewhere (src/tumbleweed.cpp).
tumblecheck: tumblecheck$(EXE)

tumblecheck$(EXE): tools/tumblecheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/tumblecheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# The walking chasers find their way, and none where there is none (src/chase_path.cpp).
chasecheck: chasecheck$(EXE)

chasecheck$(EXE): tools/chasecheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/chasecheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# The overworld's packs (src/wilds.cpp): where they stand, how far from a
# track, what they hold. Exits non-zero on a pack by a road. Repo root.
wildcensus: wildcensus$(EXE)

wildcensus$(EXE): tools/wildcensus.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/wildcensus.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# The villages' rooms over 200 worlds: caps held, no room twice in a world (src/village_rooms.inc).
# Stops each world after the villages, on the traced tilemap object (see coastprobe).
roomcensus: roomcensus$(EXE)

roomcensus$(EXE): tools/roomcensus.cpp src/tilemap_trace.o $(TRACE_OBJ)
	$(HEADLESS_CXX) -DGEN_TRACE tools/roomcensus.cpp src/tilemap_trace.o $(TRACE_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# The props break as they should: blows, cells cleared and kept gone, drops paid.
# The unique places over eight worlds: each laid once, whole, on its ground, reachable.
poicensus: poicensus$(EXE)

poicensus$(EXE): tools/poicensus.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/poicensus.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

propcheck: propcheck$(EXE)

propcheck$(EXE): tools/propcheck.cpp src/props.inc $(HEADLESS_OBJ)
	$(HEADLESS_CXX) -Isrc tools/propcheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

sfxdump: sfxdump$(EXE)

sfxdump$(EXE): tools/sfxdump.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/sfxdump.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Every song rendered to a WAV and checked (docs/music.md).
musicdump: musicdump$(EXE)

musicdump$(EXE): tools/musicdump.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/musicdump.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Nothing comes back: beaten spawners and broken veins stay so (persist.h).
killcheck: killcheck$(EXE)

killcheck$(EXE): tools/killcheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/killcheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Is the join where the world wraps as invisible as any other line of it?
# Same repo-root rule as dngcensus.
seamcensus: seamcensus$(EXE)

seamcensus$(EXE): tools/seamcensus.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/seamcensus.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# The crafting rules (costs, re-forging, caps), asserted. Exits non-zero on a
# broken one.
# The story's rules (src/story.cpp): stage from the beaten bits, which boss
# sites stand, the lead's compass, and every laid site on real worlds.
storycheck: storycheck$(EXE)

storycheck$(EXE): tools/storycheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/storycheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

couriercheck: couriercheck$(EXE)

couriercheck$(EXE): tools/couriercheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/couriercheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

gardenercheck: gardenercheck$(EXE)

gardenercheck$(EXE): tools/gardenercheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/gardenercheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

residentcheck: residentcheck$(EXE)

residentcheck$(EXE): tools/residentcheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/residentcheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

fishercheck: fishercheck$(EXE)

fishercheck$(EXE): tools/fishercheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/fishercheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

chopcheck: chopcheck$(EXE)

chopcheck$(EXE): tools/chopcheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/chopcheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

craftcheck: craftcheck$(EXE)

craftcheck$(EXE): tools/craftcheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/craftcheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Headless overworld screenshot, and the whole-world mask views behind its
# SHOT_* environment switches.
shot: shot$(EXE)

shot$(EXE): tools/shot.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/shot.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Does the coastal town stand out over the water? Needs a tilemap object of its
# own: GEN_TRACE turns the pass-boundary hook into a real call so the probe can
# see the world before the towns pave what they cover, and the shipping build
# must not carry that.
coastprobe: coastprobe$(EXE)

src/tilemap_trace.o: src/tilemap.cpp
	$(HEADLESS_CXX) -DGEN_TRACE -MMD -MP -c src/tilemap.cpp -o $@

-include src/tilemap_trace.d

coastprobe$(EXE): tools/coastprobe.cpp src/tilemap_trace.o $(TRACE_OBJ)
	$(HEADLESS_CXX) -DGEN_TRACE tools/coastprobe.cpp src/tilemap_trace.o $(TRACE_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Which cliff pass shaped a window of the world: the height grid after every
# stage of place_cliffs(). Same traced tilemap object as coastprobe.
cliffprobe: cliffprobe$(EXE)

cliffprobe$(EXE): tools/cliffprobe.cpp src/tilemap_trace.o $(TRACE_OBJ)
	$(HEADLESS_CXX) -DGEN_TRACE tools/cliffprobe.cpp src/tilemap_trace.o $(TRACE_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

# Which sheet cells does the game draw? A second copy of every game object,
# built with each SDL_RenderCopy reporting its source rect -- see
# include/sheet_trace.h. Its own directory, so the shipping objects never carry
# the hook. Same repo-root rule as dngcensus.
sheetcensus: sheetcensus$(EXE)

SHEET_TRACE_OBJ = $(patsubst src/%.cpp,src/sheettrace/%.o,$(filter-out src/main.cpp,$(SRC)))

src/sheettrace/%.o: src/%.cpp
	@mkdir -p src/sheettrace
	$(HEADLESS_CXX) -DSHEET_TRACE -include include/sheet_trace.h -MMD -MP -c $< -o $@

-include $(SHEET_TRACE_OBJ:.o=.d)

sheetcensus$(EXE): tools/sheetcensus.cpp $(SHEET_TRACE_OBJ)
	$(HEADLESS_CXX) -DSHEET_TRACE -include include/sheet_trace.h tools/sheetcensus.cpp $(SHEET_TRACE_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

clean:
	rm -f src/*.o src/*.d $(TARGET) tile_editor$(EXE) dngshot$(EXE) dngcensus$(EXE) spawncensus$(EXE) battlecensus$(EXE) oreprof$(EXE) dngportals$(EXE) shot$(EXE) craftcheck$(EXE) storycheck$(EXE) coastprobe$(EXE) sheetcensus$(EXE) cliffprobe$(EXE)
	rm -rf src/sheettrace


sailorfishercheck: sailorfishercheck$(EXE)

sailorfishercheck$(EXE): tools/sailorfishercheck.cpp $(HEADLESS_OBJ)
	$(HEADLESS_CXX) tools/sailorfishercheck.cpp $(HEADLESS_OBJ) -o $@ $(HEADLESS_LIBS) -lm -lpthread

endif
