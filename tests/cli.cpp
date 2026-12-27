// azoth_cli in.f32 rate channels out.f32 [edits] -> prints pitch track and notes; used by the accuracy tests.
#include "../src/Engine.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
using namespace azoth;
int main (int c, char** v)
{
    Audio a; a.rate = atof (v[2]); const int ch = atoi (v[3]);
    std::ifstream f (v[1], std::ios::binary | std::ios::ate); const size_t n = (size_t) f.tellg() / 4 / ch; f.seekg (0);
    a.channels.assign (ch, std::vector<float> (n)); for (auto& x : a.channels) f.read ((char*) x.data(), (std::streamsize) n * 4);
    auto now = [] { return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count(); };
    double t0 = now(); auto t = trackPitch (a, {}); double t1 = now(); auto notes = findNotes (t); double t2 = now(); auto m = findMarks (a, t); double t3 = now();
    std::string mode = c > 5 ? v[5] : "none"; const double amount = c > 6 ? atof (v[6]) : 0;
    double push = 0;
    for (auto& k : notes)
    {
        if (mode == "shift") k.dstPitch += (float) amount;
        if (mode == "snap") k.dstPitch = std::round (k.srcPitch);
        if (mode == "flat") { k.dstPitch = std::round (k.srcPitch); k.drift = k.vibrato = 0; }
        if (mode == "stretch") { k.dstStart = k.srcStart * amount; k.dstEnd = k.srcEnd * amount; }
        if (mode == "formant") k.formant = (float) amount;
    } (void) push;
    double t4 = now(); auto o = render (a, t, m, notes); double t5 = now();
    std::ofstream w (v[4], std::ios::binary); for (auto& x : o.channels) w.write ((char*) x.data(), (std::streamsize) x.size() * 4);
    printf ("TIME track %.3f notes %.3f marks %.3f render %.3f audio %.1f\n", t1 - t0, t2 - t1, t3 - t2, t5 - t4, a.seconds());
    for (auto& k : notes) printf ("N %.4f %.4f %.4f %.4f\n", k.srcStart, k.srcEnd, k.srcPitch, k.dstPitch);
    for (size_t i = 0; i < t.size(); ++i) printf ("P %.4f %.2f\n", t.midi[i], t.level[i]);
}
