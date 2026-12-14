#ifndef MUSIC_H
#define MUSIC_H

// Music. Songs are text files in assets/music/*.song, played live by a small
// sequencer and synth inside the mixer's callback (src/audio.cpp calls
// music_mix). Every song draws on the one set of instruments in src/music.cpp
// and goes out through the same echo and low-pass: that is what makes the
// soundtrack one thing, NES leads over an SNES body.
//
// The leitmotifs live once, in assets/music/motifs.txt, and songs quote them
// (@home), so changing a motif changes every track that uses it. The format of
// both files is in docs/music.md.

// Read every song in assets/music. A bad file is reported and left out; the
// game runs on without it. Returns how many loaded.
int  music_load_all();

// Play a song by its file name without .song, looping. Whatever is playing
// fades out over fade_secs first. Asking for the song already on does nothing,
// so it can be called every frame. A name with no song is silence. Asking for
// the song the current one runs on into (its "next" line) leaves it to get there.
void music_play(const char* name, float fade_secs = 0.8f);
void music_stop(float fade_secs = 0.8f);

// For the mixer's callback: adds frames of stereo into out, at volume vol.
void music_mix(float* out, int frames, float vol);

// For tools/musicdump, no device needed: one song file rendered through its
// loop `passes` times, then left to ring out. Interleaved stereo; free with
// SDL_free. Returns frames, or 0 with the reason in err. loop_at gets the frame
// where the first pass ends.
int  music_render_file(const char* path, int passes, float** out, int* loop_at, char* err, int err_size);

#endif
