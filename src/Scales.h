// Keys and scales, shared by both plugins.
#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

namespace azoth
{
struct ScaleDef { const char* name; std::vector<int> steps; };
inline const std::vector<ScaleDef>& scales()
{
    static const std::vector<ScaleDef> s {
        { "Chromatic", { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } }, { "Major", { 0, 2, 4, 5, 7, 9, 11 } }, { "Minor", { 0, 2, 3, 5, 7, 8, 10 } },
        { "Harmonic minor", { 0, 2, 3, 5, 7, 8, 11 } }, { "Melodic minor", { 0, 2, 3, 5, 7, 9, 11 } }, { "Dorian", { 0, 2, 3, 5, 7, 9, 10 } },
        { "Phrygian", { 0, 1, 3, 5, 7, 8, 10 } }, { "Lydian", { 0, 2, 4, 6, 7, 9, 11 } }, { "Mixolydian", { 0, 2, 4, 5, 7, 9, 10 } },
        { "Locrian", { 0, 1, 3, 5, 6, 8, 10 } }, { "Major pentatonic", { 0, 2, 4, 7, 9 } }, { "Minor pentatonic", { 0, 3, 5, 7, 10 } }, { "Blues", { 0, 3, 5, 6, 7, 10 } } };
    return s;
}
inline float nearestInScale (float midi, int key, int scale)
{
    float best = std::round (midi), gap = 100;
    for (int n = (int) midi - 7; n <= (int) midi + 8; ++n)
        for (int step : scales()[(size_t) std::clamp (scale, 0, (int) scales().size() - 1)].steps)
            if (((n - key) % 12 + 12) % 12 == step && std::abs ((float) n - midi) < gap) { gap = std::abs ((float) n - midi); best = (float) n; }
    return best;
}
}
