// live_cli in.f32 rate channels lowestHz out.f32 block speed strength steady throat notes(12 of 0/1) [lookahead seconds] [guide file: sample note on/off]
#include "../src/live/Tuner.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <memory>
#include <string>
using namespace azoth;
int main (int argc, char** v)
{
    const double rate = atof (v[2]); const int ch = atoi (v[3]); std::ifstream f (v[1], std::ios::binary | std::ios::ate); const size_t n = (size_t) f.tellg() / 4 / (size_t) ch; f.seekg (0);
    std::vector<std::vector<float>> a ((size_t) ch, std::vector<float> (n)); for (auto& c : a) f.read ((char*) c.data(), (std::streamsize) n * 4);
    auto t = std::make_unique<Tuner>(); t->prepare (rate, ch, (float) atof (v[4]), argc > 12 ? (float) atof (v[12]) : 0); TuneSettings s; s.speedMs = (float) atof (v[7]); s.strength = (float) atof (v[8]); s.steady = (float) atof (v[9]); s.throat = (float) atof (v[10]);
    for (size_t i = 0; i < 12; ++i) s.notes[i] = v[11][i] == '1';
    const int block = atoi (v[6]); unsigned seed = 7; double worst = 0, total = 0; std::vector<TunePoint> pts;
    struct Ev { size_t at; int note, on; }; std::vector<Ev> evs; if (argc > 13) { std::ifstream g (v[13]); Ev e; while (g >> e.at >> e.note >> e.on) evs.push_back (e); } size_t ev = 0;
    for (size_t i = 0; i < n;)
    {
        size_t b = block > 0 ? (size_t) block : 1 + (seed = seed * 1103515245u + 12345u) / 65536u % 700u; b = std::min (b, n - i);
        while (ev < evs.size() && evs[ev].at <= i) { if (evs[ev].on) t->guideOn (evs[ev].note); else t->guideOff (evs[ev].note); ++ev; }
        if (ev < evs.size()) b = std::min (b, evs[ev].at - i);
        std::vector<float*> p; for (auto& c : a) p.push_back (c.data() + i);
        const auto t0 = std::chrono::steady_clock::now(); t->process (p.data(), (int) b, s);
        const double d = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count(); total += d; worst = std::max (worst, d / ((double) b / rate)); i += b;
        TunePoint q; while (t->pop (q)) pts.push_back (q);
    }
    std::ofstream w (v[5], std::ios::binary); for (auto& c : a) w.write ((char*) c.data(), (std::streamsize) n * 4);
    const auto g = guessKey (t->heardNotes());
    printf ("INFO latency %d load %.4f worst %.3f hop %.6f key %d %d %.3f offset %.2f\n", t->latency(), total / ((double) n / rate), worst, t->pointSeconds(), g.key, (int) g.minor, g.sureness, t->usualOffset());
    for (auto& q : pts) printf ("P %.4f %.4f %.1f %.1f\n", q.sung, q.heard, q.target, q.level);
}
