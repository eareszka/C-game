// musicdump: songs written out as WAVs, to audition in any player, and checked:
// the file parses, nothing is NaN or silent or clipping, and the loop doesn't
// click. Each is played through its loop twice, then left to ring.
// Exits non-zero on a bad song, so it can gate a build like sfxdump.
//
//   make musicdump && ./musicdump        every song in assets/music
//   ./musicdump a.song b.song ...        just those
//                                        -> build_tmp/music/<name>.wav
#include "audio.h"
#include "music.h"
#include <SDL2/SDL.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

int main(int argc, char** argv) {
    namespace fs = std::filesystem;
    const std::string dir = "build_tmp/music";
    std::error_code ec;
    fs::create_directories(dir, ec);
    std::vector<std::string> files;
    for (int i = 1; i < argc; i++) files.push_back(argv[i]);
    if (files.empty())
        for (fs::directory_iterator it("assets/music", ec), end; !ec && it != end; it.increment(ec))
            if (it->path().extension() == ".song") files.push_back(it->path().string());
    std::sort(files.begin(), files.end());
    int bad = 0;
    printf("%-16s %7s %6s %6s %6s\n", "song", "loop s", "peak", "rms", "seam");
    for (const std::string& f : files) {
        std::string name = fs::path(f).stem().string();
        float* buf = nullptr;
        int loop = 0;
        char err[200] = "";
        int n = music_render_file(f.c_str(), 2, &buf, &loop, err, sizeof err);
        if (n <= 0) { printf("%-16s BAD: %s\n", name.c_str(), err); bad++; continue; }
        float peak = 0.0f, jump = 0.0f, seam = 0.0f;
        double sq = 0.0;
        bool nan = false;
        for (int i = 0; i < n * 2; i++) {
            if (buf[i] != buf[i]) { nan = true; break; }
            peak = fmaxf(peak, fabsf(buf[i]));
            sq += (double)buf[i] * buf[i];
            if (i < 2) continue;
            // The biggest step between samples at the seam, against the rest.
            float d = fabsf(buf[i] - buf[i - 2]);
            if (abs(i / 2 - loop) < 64) seam = fmaxf(seam, d); else jump = fmaxf(jump, d);
        }
        float rms = (float)sqrt(sq / (n * 2.0));
        const char* why = nullptr;
        if (nan)                     why = "NAN";
        else if (peak > 1.0f)        why = "CLIPS";
        else if (rms < 0.01f)        why = "SILENT";
        else if (seam > jump * 1.2f) why = "LOOP CLICKS";
        std::string path = dir + "/" + name + ".wav";
        if (!why && !audio_write_wav(path.c_str(), buf, n, audio_rate(), 2)) why = "UNWRITABLE";
        printf("%-16s %7.2f %6.3f %6.3f %6.2f %s\n", name.c_str(), loop / (float)audio_rate(), peak, rms,
               jump > 0.0f ? seam / jump : 0.0f, why ? why : "");
        if (why) bad++;
        SDL_free(buf);
    }
    printf("%d songs in %s%s\n", (int)files.size(), dir.c_str(), bad ? ", BAD" : "");
    return bad || files.empty() ? 1 : 0;
}
