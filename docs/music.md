# Music

The sound is NES leads over an SNES body. Every track uses the same instruments (`src/music.cpp`), echo and low-pass, and the story's leitmotifs recur across them.

Listen to a song without the game: `make musicdump && ./musicdump` writes `build_tmp/music/<name>.wav`. Name a file to render only that one: `./musicdump art/music/sketches/home_a.song`.

## Leitmotifs
| Motif | Idea | Where it goes | State |
|---|---|---|---|
| Home / dog | The lost dog, and the main theme. Warm, over a bass that walks down through two borrowed chords; its first 4 notes (D F A G, `@home,n4`) work alone | Whole on the title; only fragments once the dog is gone; whole again at the ending | **Approved 2026-12-13** (sketch D): `@home`, `@home_ask`, `@home_answer` in `motifs.txt`; whole in `title.song` |
| Writers | Home's first notes upside down, on a cold bell, unresolved | Fallen pages | Not started |
| Hand (44) | E–G–A over a sustained A, answered by a high C dropping through B and G | The Hand rises and fights in the intro, then returns for the rematch | `@hand`, `@hand_answer`, `@hand_peak` in `motifs.txt` |
| Hive (100) | The other three layered, detuned, looping out of step | The last boss | Not started |

References for mood: EarthBound and Link's Awakening (home); Giygas, Yume Nikki and Touhou bosses (the dark ones).

## Songs in the game
| Song | Plays | Notes |
|---|---|---|
| `desert` | Outdoor desert sand and sandy village streets | Snow's melody at 97.78 BPM, with the high line lowered an octave. Flute, dry oud responses, low strings and a maqsum rhythm on darbuka |
| `snow` | Outdoor exploration on snow, including snow village streets | Bell and chime carry the first eight bars over a full backbeat. Guitar and pulse take the overworld riff up a tone in bar 9. The piano plays four notes of Home in bar 17 |
| `graveyard` | Small and large graveyards, catacombs and Stonehenge | 36 bars at 120 BPM. A bell rings over moving keys and sustained choir. The house chime plays four notes of Home in bar 31 |
| `ruins` | Ruins dungeons | 44 bars at 104.35 BPM. Rain leads in bars 1, 19 and 37. Army Dillo 2 answers in bars 9 and 27. Two-bar transitions connect the phrases and lead back to the opening |
| `cave1` | Inside the starting island's cave | A 16-bar loop at 97 BPM. Hollow keys knock in groups of 3, 3 and 2 eighths over a low C. Four notes of Home surface on the pulse lead in bar 13 |
| `title` | The title screen, until NEW GAME or CONTINUE | F major, the dog's theme whole |
| `dawn` | First step outside the morning after the dog disappears | The door fades for one second, the house chime plays four notes of Home as the fog lifts, then B7 leads into the overworld at 5.5 seconds |
| `overworld` | Outdoor exploration after the scripted intro | 56 bars at 149 BPM (90 seconds). Pulse and guitar open with the riff, answered by the house chime. A second tune in G leads to a quiet piano quote of Home in bar 21. The closing pickup leads straight back to the opening E |
| `shop` | Inside the book shop after the intro | House instruments at 76 BPM. The keys open the 24-bar loop, with the pulse and clock chime carrying the higher refrain |
| `house` | Inside homes, after the scripted intro. Not the book shop, town hall or lighthouse | F major, a swung 84 BPM. A soft chime plays the Westminster Quarters as a clock on the wall, a small pulse tune answers, and Home's four notes open the middle |
| `battle1` | Fights with the STARTER and LOW tiers (tiers 0 and 1: `battle_song` in `src/main.cpp`), from the first instant of the encounter | A quiet 2-bar build-up (3.2 s, played once) comes first. C minor at 148 BPM. The tune grows out of Home's four notes in the minor; when the band stops dead, the keys play those notes alone. Riff, tune, the tune higher, a quiet stretch that climbs, the tune at full cry. Earlier versions: `battle1_slow` and `battle1_fast` in `art/music/sketches/` |
| `battle2` | MEDIUM enemies (Tier 2), starting with the encounter flashes | A quiet 4-bar build-up (6.5 s, played once), then 64 looping bars at 148 BPM. Pulse and brass trade the riff. A piano break quotes Home before a D minor variation and the return to C minor |
| `hand_intro` | Itqiirpak rising from the sea and the forced-loss fight | 82 BPM. Six beats cover the rise and roar. The first two bars play once, then 16 bars loop |
| `hand` | Itqiirpak rematch (enemy 44) | A quiet 4-bar build-up (6.5 s, played once) comes first. 48 bars at 148 BPM. The pulse plays the three-note call, the brass takes the answer and both return in octaves |
| `battle3` | UPPER enemies (Tier 3), starting with the encounter flashes | A quiet 4-bar build-up (6.5 s, played once) comes first. 56 bars at 148 BPM. Clipped brass opens the battle. A rising pulse melody over descending bass gives way to a half-time piano and choir break in bar 25 |
| `battle4` | HARD and SEVERE enemies (Tiers 4 and 5), starting with the encounter flashes | The bass opens alone with its picked octave for two bars (3.1 s). The band enters at 154 BPM for a 40-bar loop. The two-bar pulse lick returns in the breakdown and final refrain |
| `battle5` | ELITE enemies, starting with the encounter flashes | KXRVD alone on square waves comes first (8.3 s, played once), easing in voice by voice over the first 3.7 s. Then 54 two-beat bars loop at 130 BPM. Two riffs take turns, always whole, over one gallop and drum groove, and each section ends on the same lick. `fuzz`, `fuzz5` and `growl` play the band. Earlier starts: `battle5_pokey_long_start` and `battle5_pokey_short_start` in `art/music/sketches/` |
| `boss1` | Tier 1 bosses from the first encounter flash, unless the encounter has its own song | 40 bars at 145 BPM. Pulse and fuzz guitar carry sample1 in octaves. Brass takes the Army Dillo 2 riff in bars 17–24 before the lead returns |
| `gameover` | GAME OVER after a battle defeat | Eight bars at 100 BPM. The old defeat cue plays when music is muted. Trials keep their own ending |
| `victory` | From the last enemy of a pack falling until the map is back | A one-bar E-major bell leads into an eight-bar guitar loop. The guitars descend E–D–C♯–B–A over a low E. With MUSIC at 0 the old jingle plays instead |

## Changing songs
Songs change as they do in *Mother* (checked 2026-12-13 against the fan disassemblies Nathan-R-Og/mother and Herringway/ebsrc):

- **Doors:** the old song plays on at full volume while the screen darkens. It cuts at the black, and the new one starts from its first bar as the room appears.
- **Same song on both sides:** it plays on, never restarted (upstairs in a house).
- **Battles:** the map song cuts the moment the encounter starts, before the flashes. The victory theme plays through the fade out, then the map song starts over.
- **The morning into the overworld:** `dawn` ends with `next overworld`, so the player starts the overworld on the exact sample where the pickup ends. The notes still ringing and the echo carry across, and the scene's clock running early or late can't cut or delay it.
- **No crossfades and no picking up where it left off.** Only the title fades, under NEW GAME's LOADING.

## Reference songs
The user will name these. The method is EarthBound's: short, sample-like fragments with a lot of new music around them. The game will be free but public, and free doesn't clear a copyright, so a published song lends its mood, tempo, groove and structure. Its melody and recording stay out of the game unless cleared.

| Song | Part the user likes | Motif |
|---|---|---|
| Pink Floyd, Obscured by Clouds | Lead around 1:32 and higher return around 2:06 in the supplied MP3. The score approximates the guitar slides with short passing notes. Clearance for public release is unconfirmed | Hand |
| SimCity 2000 Music 10005, MoldyPond | Eight-bar melody and bass rhythm transcribed from the supplied MP3, sped up and extended. Clearance for public release is unconfirmed | Battle 2 |
| OFF, Pepper Steak and ScreenRecording_12-13-2026 01-06-03_1.mp4 | Brass cuts from the MP3 opening and the high line and descending bass from the first 15 seconds of the recording, replayed with game instruments. Clearance for public release is unconfirmed | Battle 3 |
| Nirvana, "Lounge Act" (instrumental) and MOTHER, "Mt. Itoi" (extended) | The bass hook at 0:04 and guitar turnaround around 0:46 from the first recording support a pulse lick adapted from the second recording's repeated D and E pickup and descending answer. Clearance for public release is unconfirmed | Battle 4 |
| "KXRVD" and "Kerosene" | Both riffs, from the supplied recordings; KXRVD a tone lower. Clearance for public release is unconfirmed | Battle 5 |
| *EarthBound*, "Pokey Means Business!" | Only the sound: its harmonics were measured and the synth fitted to them. No notes or samples | Battle 5 |
| sample1.wav and Untitled.wav | The descending melody comes from the WAV export. The strong odd harmonics in Untitled inspired the reed8 and pipe8 pulse voices | Game over |
| sample1.aup4 and Donkey Kong 64, Army Dillo 2 (Caves Boss) | The lead follows the 26.44-second Audacity clip. Brass reuses the opening boss riff transcribed for Ruins. Clearance for public release is unconfirmed | Boss 1 |
| Yume 2kki, Bloom 99 | Transcribed from the supplied extended MP3. Clearance for public release is unconfirmed | Shop |
| Age of Empires, Rain (track 6), Donkey Kong 64, Army Dillo 2 (Caves Boss) and Yume Nikki, Barracks Settlement | The 24-note Rain phrase at 0:01.83–0:11.61 alternates with two boss riffs at dungeon tempo. Barracks Settlement guided the soft attack and lingering octave. Clearance for public release is unconfirmed | Ruins |
| The Beatles, "Within You Without You" | Initial inspiration for bowed strings and hand drums. The current arrangement uses Arabic oud and darbuka sounds | Desert |
| [Yume 2kki, Azure Garden](https://www.youtube.com/watch?v=5IFEe8tVrJg) | High melody transcribed from the first 20 seconds of the supplied MP3. The second four bars end on a high F#. Clearance for public release is unconfirmed | Snow and desert |
| [SimCity 2000, 10007](https://www.youtube.com/watch?v=Lb0FenojNDA) | A 72-second cycle with steady eighth notes in C minor. The sustained chords give way to short, separated attacks around 0:41 | Graveyard |
| [“House of Vases”, Yume 2kki](https://youtu.be/CFYqjxuQSKY) | The opening repeats over a pulse near 97 BPM. The cave takes its pace and uses an offset pattern of echoing knocks | Cave 1 |
| [“Underground Theme”, MOTHER](https://youtu.be/41Llis68IUs) | The recurring low C anchors the opening. The cave uses that pedal under a hollow pulse melody | Cave 1 |
| Ryuichi Sakamoto, "Self Portrait" (the main one) | Opening ~42 s. Measured: ~125 bpm, E major leaning on C# minor, mostly descending bass, opens up at ~11 s | Home |
| Pink Floyd, "Pigs on the Wing 1" | Opening ~25 s. Measured: G major, almost all G and C, bare and dry | Home |
| Pink Floyd, "Sheep", the ending from 8:08 | The first two guitar phrases in the supplied 01-09-12 recording at 136 BPM. The low E continues under the held A and three short strums. Clearance for public release is unconfirmed | Victory |
| Pink Floyd, "Atom Heart Mother", around 14:50 | The current game build uses a close transcription of the supplied clip's riff, approved for in-game review. Clearance for public release is unconfirmed | Overworld |
| "Pollyanna", MOTHER | A bright, singable overworld refrain and a buoyant pop beat | Overworld |
| secret crates, "Springtime Stroll // Westminster Quarters"; *MOTHER*, "House Theme" | Not measured: the user gave links only. Taken from them: a lazy lo-fi beat, a small NES tune, and the clock chime | House |
| *SimCity 2000*, MIDI 10004, the upbeat part (from bar 27, ~0:52) | Read from the MIDI: 120 bpm, C minor with blues notes; kick 1 and 3, snare 2 and 4, paired 16ths between them, off-beat stabs, metal hits | Battle 1 |

Any cleared or public domain sample gets listed here with its source and licence.
- Westminster Quarters, the clock chime (1793, public domain): the chime in `house.song`.

## Files
- `assets/music/<name>.song`: one song, played by `music_play("<name>")`.
- `assets/music/motifs.txt`: the approved motifs, one `name: notes` a line. Change one here and every song quoting it changes.
- `art/music/sketches/`: candidates. These don't ship.

## Song format
`;` starts a comment.

```
bpm 92               ; quarter notes a minute
bar 4                ; beats in a bar
swing 0.54           ; 0.5 straight, 0.66 a shuffle
loop 3               ; the end goes back to bar 3 (default 1)
next overworld       ; or: the end runs on into that song, no gap, echo and all
echo 245 0.36 0.36   ; milliseconds, feedback, loudness
gain 1               ; the whole song's loudness

voice lead pulse25 vol=0.5 pan=-0.1 echo=0.5    ; up to 8 voices
voice bass tri     vol=0.36 gate=0.8 detune=5   ; gate: how much of its length a note holds; detune in cents

lead: c5:1/2 e5 g5:1 r:2 |       ; note:beats. The length carries on until changed
lead: @home,t-5,s2 |             ; another line carries the voice on
bass: ( c2:1 g2 )x2 | c2:4 |     ; repeats
```

- **Notes:** `c4` is middle C; `c#4`, `eb4`; `r` is a rest; `c4+e4+g4` is a chord.
- **`|`** checks that the bar adds up. All voices must be the same length.
- **In a line:** `vol=0.7` and `gate=0.5` change what follows, until the end of that line.
- **Quoting a motif:** `@home`, then any of `t-5` (semitones), `s2` (twice as long), `inv` (upside down), `n4` (first 4 notes).
- **A song's own motif:** `motif name: notes`. It replaces a shared one of that name, in that song only.
- **Drums:** `k` kick, `s` snare, `h` hat, `o` open hat, `t` tom, `c` crash.

## Instruments

The desert uses `oud` for a short, paired-string pluck and `darbuka` for low and rim strokes. The earlier `sitar` and `tabla` voices are also available.
| From the NES | From the SNES |
|---|---|
| `pulse12` thin, `pulse25` the lead, `pulse50` hollow | `pad`, `strings`, `choir` |
| `tri` the bass | `pluck`, `keys`, `bell`, `flute`, `guitar` (left to ring), `crunch` (overdriven; each note brings its fifth), `fuzz` (a darker overdrive, one note, for tunes), `fuzz5` (the same with its fifth, for rhythm), `growl` (overdriven bass guitar), `brass` (horns, for fanfares), `chime` (a soft, muffled clock) |
| `drums` | `vox` a short "ah", for chopped-sample hooks |
