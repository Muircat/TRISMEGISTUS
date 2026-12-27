#include "Engine.h"
#include <algorithm>
#include <cmath>
#include <complex>
#include <numeric>
#include <thread>

namespace azoth
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
double hzToMidi (double hz) { return 69.0 + 12.0 * std::log2 (hz / 440.0); }
double midiToHz (double m) { return 440.0 * std::exp2 ((m - 69.0) / 12.0); }

// Small complex FFT with precomputed twiddles.
class Fft
{
public:
    explicit Fft (int order) : n (1 << order), rev (n), tw (n / 2)
    {
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < order; ++b) r |= ((i >> b) & 1) << (order - 1 - b);
            rev[i] = r;
        }
        for (int i = 0; i < n / 2; ++i) tw[i] = std::polar (1.0f, (float) (-2 * kPi * i / n));
    }
    void forward (std::complex<float>* x) const
    {
        for (int i = 0; i < n; ++i) if (i < rev[i]) std::swap (x[i], x[rev[i]]);
        for (int len = 2, step = n / 2; len <= n; len <<= 1, step >>= 1)
            for (int i = 0, h = len / 2; i < n; i += len)
                for (int k = 0; k < h; ++k)
                {
                    const auto w = tw[k * step];
                    const auto a = x[i + k], b0 = x[i + k + h];
                    const std::complex<float> b (b0.real() * w.real() - b0.imag() * w.imag(), b0.real() * w.imag() + b0.imag() * w.real());
                    x[i + k] = a + b;
                    x[i + k + h] = a - b;
                }
    }
    const int n;
private:
    std::vector<int> rev;
    std::vector<std::complex<float>> tw;
};

void parallel (size_t count, const std::function<void (size_t, size_t)>& work)
{
    const size_t threads = std::max<size_t> (1, std::min<size_t> (std::thread::hardware_concurrency(), 8));
    if (threads == 1 || count < 64) { work (0, count); return; }
    std::vector<std::thread> pool;
    for (size_t t = 0; t < threads; ++t) pool.emplace_back (work, count * t / threads, count * (t + 1) / threads);
    for (auto& t : pool) t.join();
}

// Windowed-sinc reading at fractional positions.
class Sinc
{
public:
    static constexpr int half = 16, phases = 512;
    Sinc() : table ((phases + 1) * half * 2)
    {
        for (int p = 0; p <= phases; ++p)
        {
            double sum = 0;
            for (int k = 0; k < half * 2; ++k)
            {
                const double x = k - half + 1 - (double) p / phases, w = x / half;
                const double s = std::abs (x) < 1e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x);
                const double win = std::abs (w) >= 1 ? 0.0 : 0.5 + 0.5 * std::cos (kPi * w);
                table[(size_t) (p * half * 2 + k)] = (float) (s * win);
                sum += s * win;
            }
            for (int k = 0; k < half * 2; ++k) table[(size_t) (p * half * 2 + k)] /= (float) sum;
        }
    }
    float operator() (const std::vector<float>& x, double pos) const
    {
        const auto whole = (int64_t) std::floor (pos);
        const double f = (pos - whole) * phases;
        const int p = (int) f;
        const float mix = (float) (f - p);
        const float* a = &table[(size_t) (p * half * 2)];
        const float* b = p < phases ? a + half * 2 : a;
        const int64_t first = whole - half + 1, size = (int64_t) x.size();
        float out = 0;
        if (first >= 0 && first + half * 2 <= size)
        {
            const float* s = &x[(size_t) first];
            for (int k = 0; k < half * 2; ++k) out += s[k] * (a[k] + mix * (b[k] - a[k]));
        }
        else
            for (int k = 0; k < half * 2; ++k)
                if (first + k >= 0 && first + k < size) out += x[(size_t) (first + k)] * (a[k] + mix * (b[k] - a[k]));
        return out;
    }
private:
    std::vector<float> table;
};
const Sinc& sinc() { static const Sinc s; return s; }

std::vector<float> mixDown (const Audio& a)
{
    std::vector<float> m ((size_t) a.length(), 0.0f);
    for (auto& c : a.channels) for (size_t i = 0; i < m.size(); ++i) m[i] += c[i];
    if (a.channels.size() > 1) for (auto& v : m) v /= (float) a.channels.size();
    return m;
}

// Halve the rate with a linear-phase low-pass, until it is near 22 kHz.
std::vector<float> decimate (std::vector<float> x, double& rate)
{
    while (rate > 33000)
    {
        constexpr int half = 24;
        float h[half * 2 + 1];
        double sum = 0;
        for (int k = -half; k <= half; ++k)
        {
            const double c = 0.225, s = k == 0 ? 2 * c : std::sin (2 * kPi * c * k) / (kPi * k);
            const double w = 0.42 + 0.5 * std::cos (kPi * k / (half + 1)) + 0.08 * std::cos (2 * kPi * k / (half + 1));
            h[k + half] = (float) (s * w); sum += s * w;
        }
        for (auto& v : h) v /= (float) sum;
        std::vector<float> y (x.size() / 2);
        parallel (y.size(), [&] (size_t a, size_t b)
        {
            for (size_t i = a; i < b; ++i)
            {
                float s = 0;
                const int64_t c = (int64_t) i * 2;
                for (int k = -half; k <= half; ++k)
                    if (c + k >= 0 && c + k < (int64_t) x.size()) s += h[k + half] * x[(size_t) (c + k)];
                y[i] = s;
            }
        });
        x.swap (y);
        rate /= 2;
    }
    return x;
}

double medianOf (std::vector<float> v)
{
    if (v.empty()) return 0;
    std::nth_element (v.begin(), v.begin() + (long) v.size() / 2, v.end());
    return v[v.size() / 2];
}
}

float PitchTrack::at (double s) const
{
    if (midi.empty()) return 0;
    const double p = s / kHopSeconds;
    if (p < 0 || p > (double) midi.size() - 1) return 0;
    const auto i = (size_t) p;
    const auto j = std::min (i + 1, midi.size() - 1);
    const float f = (float) (p - (double) i);
    if (midi[i] <= 0 || midi[j] <= 0) return f < 0.5f ? midi[i] : midi[j];
    return midi[i] + f * (midi[j] - midi[i]);
}

bool Note::pitchEdited() const { return std::abs (dstPitch - srcPitch) > 1e-4f || drift != 1 || vibrato != 1; }
bool Note::timeEdited() const { return std::abs (dstStart - srcStart) > 1e-5 || std::abs (dstEnd - srcEnd) > 1e-5; }

std::vector<float> resample (const std::vector<float>& x, double from, double to)
{
    const double step = from / to, cut = std::min (1.0, to / from) * 0.985;
    constexpr int phases = 1024;
    const int half = (int) std::ceil (48 / cut), taps = half * 2;
    std::vector<float> table ((size_t) ((phases + 1) * taps));
    for (int p = 0; p <= phases; ++p)
        for (int k = 0; k < taps; ++k)
        {
            const double t = k - half + 1 - (double) p / phases, w = t / half;
            const double s = std::abs (t) < 1e-9 ? cut : std::sin (kPi * cut * t) / (kPi * t);
            table[(size_t) (p * taps + k)] = (float) (std::abs (w) >= 1 ? 0 : s * (0.42 + 0.5 * std::cos (kPi * w) + 0.08 * std::cos (2 * kPi * w)));
        }
    std::vector<float> y ((size_t) std::ceil ((double) x.size() / step));
    parallel (y.size(), [&] (size_t a, size_t b)
    {
        for (size_t i = a; i < b; ++i)
        {
            const double pos = (double) i * step, f = (pos - std::floor (pos)) * phases;
            const auto whole = (int64_t) std::floor (pos);
            const int p = std::min (phases - 1, (int) f);
            const float mix = (float) (f - p), *u = &table[(size_t) (p * taps)], *v = u + taps;
            float sum = 0;
            for (int k = 0; k < taps; ++k)
            {
                const int64_t at = whole - half + 1 + k;
                if (at >= 0 && at < (int64_t) x.size()) sum += x[(size_t) at] * (u[k] + mix * (v[k] - u[k]));
            }
            y[i] = sum;
        }
    });
    return y;
}

//==============================================================================
PitchTrack trackPitch (const Audio& audio, const TrackerSettings& set, Progress progress)
{
    PitchTrack out;
    if (audio.length() < 64) return out;
    double rate = audio.rate;
    auto x = decimate (mixDown (audio), rate);
    {   // remove rumble below the voice
        const double a = std::exp (-2 * kPi * 35.0 / rate);
        float px = 0, py = 0;
        for (auto& v : x) { const float y = (float) a * (py + v - px); px = v; py = y; v = y; }
    }

    const int maxLag = (int) std::ceil (rate / set.lowestHz) + 2;
    const int minLag = std::max (2, (int) std::floor (rate / set.highestHz) - 1);
    const int window = (int) (rate * 0.0235);
    const int span = window + maxLag;
    int order = 1;
    while ((1 << order) < span + window) ++order;
    const Fft fft (order);
    const size_t frames = (size_t) (audio.seconds() / kHopSeconds) + 1;

    struct Candidate { float lag, strength; };
    constexpr int kMax = 8;
    std::vector<std::vector<Candidate>> found (frames);
    std::vector<float> level (frames, -120.0f);
    std::atomic<size_t> done { 0 };
    std::atomic<bool> stop { false };

    parallel (frames, [&] (size_t from, size_t to)
    {
        std::vector<std::complex<float>> buf ((size_t) fft.n);
        std::vector<float> frame ((size_t) span), diff ((size_t) maxLag + 1), norm ((size_t) maxLag + 1);
        std::vector<double> energy ((size_t) span + 1);
        for (size_t f = from; f < to && ! stop; ++f)
        {
            const int64_t start = (int64_t) std::llround ((double) f * kHopSeconds * rate) - span / 2;
            energy[0] = 0;
            for (int i = 0; i < span; ++i)
            {
                const int64_t p = start + i;
                const float v = p >= 0 && p < (int64_t) x.size() ? x[(size_t) p] : 0.0f;
                frame[(size_t) i] = v;
                energy[(size_t) i + 1] = energy[(size_t) i] + (double) v * v;
            }
            level[f] = (float) (10 * std::log10 (energy[(size_t) span] / span + 1e-12));
            if (level[f] > -75)
            {
                // Two real signals in one complex transform: the whole frame, and its first window.
                for (int i = 0; i < fft.n; ++i)
                    buf[(size_t) i] = { i < span ? frame[(size_t) i] : 0.0f, i < window ? frame[(size_t) i] : 0.0f };
                fft.forward (buf.data());
                std::vector<std::complex<float>> cross ((size_t) fft.n);
                for (int k = 0; k < fft.n; ++k)
                {
                    const auto a = buf[(size_t) k], b = std::conj (buf[(size_t) ((fft.n - k) & (fft.n - 1))]);
                    const auto whole = (a + b) * 0.5f;
                    const auto part = (a - b) * std::complex<float> (0, -0.5f);
                    cross[(size_t) k] = std::conj (whole * std::conj (part));      // conj, so forward() inverts
                }
                fft.forward (cross.data());
                double run = 0;
                diff[0] = 0; norm[0] = 1;
                for (int l = 1; l <= maxLag; ++l)
                {
                    const double d = energy[(size_t) window] + energy[(size_t) (l + window)] - energy[(size_t) l] - 2.0 * cross[(size_t) l].real() / fft.n;
                    diff[(size_t) l] = (float) std::max (0.0, d);
                    run += diff[(size_t) l];
                    norm[(size_t) l] = run > 1e-12 ? (float) (diff[(size_t) l] * l / run) : 1.0f;
                }
                auto& c = found[f];
                for (int l = minLag; l < maxLag; ++l)
                    if (norm[(size_t) l] < norm[(size_t) l - 1] && norm[(size_t) l] <= norm[(size_t) l + 1] && norm[(size_t) l] < 0.7f)
                    {
                        const float a = diff[(size_t) l - 1], b = diff[(size_t) l], e = diff[(size_t) l + 1], q = a - 2 * b + e;
                        const float shift = q > 1e-12f ? std::clamp (0.5f * (a - e) / q, -0.5f, 0.5f) : 0.0f;
                        // Read the depth between samples too, or high notes lose to their octave below.
                        const float depth = std::max (0.0f, b - 0.25f * (a - e) * shift);
                        c.push_back ({ l + shift, 1.0f - norm[(size_t) l] * (b > 1e-12f ? depth / b : 1.0f) });
                    }
                std::sort (c.begin(), c.end(), [] (auto& p, auto& q) { return p.strength > q.strength; });
                if (c.size() > (size_t) kMax) c.resize ((size_t) kMax);
            }
            if ((++done & 255) == 0 && progress && ! progress ((float) done / (float) frames)) stop = true;
        }
    });
    if (stop) return out;

    // Best path: strong candidates, few octave jumps, few voiced/unvoiced flips.
    const float peak = *std::max_element (level.begin(), level.end());
    const float octaveJump = 0.9f, flip = 0.22f, octaveCost = 0.035f, unvoiced = 0.85f - 0.32f * set.voicing;
    std::vector<std::vector<float>> score (frames);
    std::vector<std::vector<int>> from (frames);
    for (size_t f = 0; f < frames; ++f)
    {
        const auto& c = found[f];
        const float quiet = std::clamp ((peak - 42 - level[f]) / 14, 0.0f, 1.0f);
        score[f].assign (c.size() + 1, 0);
        from[f].assign (c.size() + 1, 0);
        for (size_t i = 0; i <= c.size(); ++i)
        {
            const float own = i == 0 ? unvoiced + 0.5f * quiet : c[i - 1].strength - octaveCost * std::log2 (c[i - 1].lag / minLag);
            float best = f == 0 ? 0.0f : -1e9f;
            if (f > 0)
                for (size_t j = 0; j < score[f - 1].size(); ++j)
                {
                    float cost = 0;
                    if ((i == 0) != (j == 0)) cost = flip;
                    else if (i > 0) cost = octaveJump * std::abs (std::log2 (c[i - 1].lag / found[f - 1][j - 1].lag));
                    const float s = score[f - 1][j] - cost;
                    if (s > best) { best = s; from[f][i] = (int) j; }
                }
            score[f][i] = best + own;
        }
    }
    std::vector<int> path (frames);
    path[frames - 1] = (int) (std::max_element (score.back().begin(), score.back().end()) - score.back().begin());
    for (size_t f = frames - 1; f > 0; --f) path[f - 1] = from[f][(size_t) path[f]];

    // Each lag was measured around a slightly different moment, so put them back on an even grid.
    std::vector<double> when (frames), pitch (frames, 0.0);
    out.midi.assign (frames, 0); out.clarity.assign (frames, 0); out.level = level;
    for (size_t f = 0; f < frames; ++f)
    {
        when[f] = (double) f * kHopSeconds;
        if (path[f] == 0) continue;
        const auto& c = found[f][(size_t) path[f] - 1];
        when[f] += ((window + c.lag) / 2 - span / 2) / rate;
        pitch[f] = hzToMidi (rate / c.lag);
        out.clarity[f] = c.strength;
    }
    for (size_t f = 0; f < frames; ++f)
    {
        if (pitch[f] <= 0) continue;
        const double t = (double) f * kHopSeconds;
        size_t j = f;
        while (j + 1 < frames && pitch[j + 1] > 0 && when[j + 1] <= t) ++j;
        while (j > 0 && pitch[j - 1] > 0 && when[j] > t) --j;
        if (j + 1 < frames && pitch[j + 1] > 0 && when[j] <= t && when[j + 1] > when[j] && std::abs (pitch[j + 1] - pitch[j]) < 3)
            out.midi[f] = (float) (pitch[j] + (pitch[j + 1] - pitch[j]) * (t - when[j]) / (when[j + 1] - when[j]));
        else
            out.midi[f] = (float) pitch[j];
    }
    // Drop blips too short to be sung.
    for (size_t a = 0; a < frames;)
    {
        if (out.midi[a] <= 0) { ++a; continue; }
        size_t b = a;
        while (b < frames && out.midi[b] > 0) ++b;
        if (b - a < 6) std::fill (out.midi.begin() + (long) a, out.midi.begin() + (long) b, 0.0f);
        a = b;
    }
    if (progress) progress (1);
    return out;
}

//==============================================================================
void measure (Note& n, const PitchTrack& t)
{
    // Ignore the slides at each end, and trust clear, loud frames most.
    const double len = n.srcEnd - n.srcStart, trim = std::min (0.05, len * 0.2);
    std::vector<std::pair<float, float>> v;
    for (int pass = 0; pass < 2 && v.empty(); ++pass)
        for (auto i = (size_t) std::max (0.0, std::ceil ((n.srcStart + (pass ? 0 : trim)) / kHopSeconds)); i < t.size() && t.timeOf (i) <= n.srcEnd - (pass ? 0 : trim); ++i)
            if (t.midi[i] > 0) v.push_back ({ t.midi[i], std::pow (10.0f, t.level[i] / 20) * t.clarity[i] });
    if (v.empty()) return;
    std::sort (v.begin(), v.end());
    // Mean of the middle, so vibrato averages out and slides don't pull.
    float total = 0;
    for (auto& p : v) total += p.second;
    float run = 0, sum = 0, w = 0;
    for (auto& p : v)
    {
        const float mid = (run + p.second / 2) / total;
        run += p.second;
        if (mid > 0.1f && mid < 0.9f) { sum += p.first * p.second; w += p.second; }
    }
    n.srcPitch = w > 0 ? sum / w : v[v.size() / 2].first;
}

std::vector<Note> findNotes (const PitchTrack& t)
{
    std::vector<Note> notes;
    const size_t frames = t.size();
    for (size_t a = 0; a < frames;)
    {
        if (t.midi[a] <= 0) { ++a; continue; }
        size_t b = a;
        while (b < frames && t.midi[b] > 0) ++b;
        const size_t n = b - a;

        // Remove vibrato: average over about one cycle, leaning on a short median for the edges.
        std::vector<double> sum (n + 1, 0.0), sq (n + 1, 0.0);
        std::vector<float> med (n), smooth (n);
        for (size_t i = 0; i < n; ++i)
        {
            std::vector<float> w;
            for (size_t j = i < 4 ? 0 : i - 4; j < std::min (n, i + 5); ++j) w.push_back (t.midi[a + j]);
            med[i] = (float) medianOf (w);
        }
        std::vector<double> ms (n + 1, 0.0);
        for (size_t i = 0; i < n; ++i) ms[i + 1] = ms[i] + med[i];
        for (size_t i = 0; i < n; ++i)
        {
            const size_t r = std::min<size_t> ({ 16, i, n - 1 - i });
            smooth[i] = (float) ((ms[i + r + 1] - ms[i - r]) / (double) (2 * r + 1));
        }
        for (size_t i = 0; i < n; ++i) { sum[i + 1] = sum[i] + smooth[i]; sq[i + 1] = sq[i] + (double) smooth[i] * smooth[i]; }

        // Places where the singer re-attacked the same pitch.
        std::vector<uint8_t> dip (n, 0);
        for (size_t i = 6; i + 6 < n; ++i)
        {
            const float here = t.level[a + i];
            float before = -120, after = -120;
            bool lowest = true;
            for (size_t k = 1; k <= 24; ++k)
            {
                if (i >= k) before = std::max (before, t.level[a + i - k]);
                if (i + k < n) after = std::max (after, t.level[a + i + k]);
                if (k <= 6 && (t.level[a + i - k] < here || t.level[a + i + k] < here)) lowest = false;
            }
            dip[i] = lowest && std::min (before, after) - here > 7;
        }

        // Split into flat stretches at the lowest total cost.
        const size_t minimum = 15;
        const double penalty = 6.0;
        std::vector<double> best (n + 1, 1e18);
        std::vector<size_t> prev (n + 1, 0);
        best[0] = 0;
        for (size_t e = 1; e <= n; ++e)
            for (size_t s = e > 1600 ? e - 1600 : 0; s < e; ++s)
            {
                if (best[s] > 1e17) continue;
                const double len = (double) (e - s), m = (sum[e] - sum[s]) / len;
                double c = (sq[e] - sq[s] - len * m * m) + penalty * (s > 0 && dip[s] ? 0.15 : 1.0);
                if (e - s < minimum && ! (s == 0 && e == n)) c += dip[s] || (e < n && dip[e]) ? 1.5 : 40;
                if (best[s] + c < best[e]) { best[e] = best[s] + c; prev[e] = s; }
            }
        std::vector<size_t> cuts;
        for (size_t e = n; e > 0; e = prev[e]) cuts.push_back (e);
        cuts.push_back (0);
        std::reverse (cuts.begin(), cuts.end());

        const auto mean = [&] (size_t p, size_t q) { return (sum[q] - sum[p]) / (double) std::max<size_t> (1, q - p); };
        const auto recentre = [&] (size_t c)
        {
            if (dip[cuts[c]]) return;
            const double mid = (mean (cuts[c - 1], cuts[c]) + mean (cuts[c], cuts[c + 1])) / 2;
            size_t pick = cuts[c];
            double nearest = 1e9;
            for (size_t i = std::max (cuts[c - 1] + 5, cuts[c] > 24 ? cuts[c] - 24 : 1); i + 5 < cuts[c + 1] && i < cuts[c] + 24; ++i)
                if ((med[i - 1] - mid) * (med[i] - mid) <= 0)
                {
                    const double d = std::abs ((double) i - (double) cuts[c]);
                    if (d < nearest) { nearest = d; pick = i; }
                }
            cuts[c] = pick;
        };
        // A short stretch that only passes between its neighbours is a slide, not a note.
        for (size_t c = 1; c + 2 < cuts.size();)
        {
            const double l = mean (cuts[c - 1], cuts[c]), here = mean (cuts[c], cuts[c + 1]), r = mean (cuts[c + 1], cuts[c + 2]);
            const bool between = (here - l) * (r - here) > 0 && std::abs (r - l) > 0.5;
            const double travelled = std::abs (med[cuts[c + 1] - 1] - med[cuts[c]]);
            if (cuts[c + 1] - cuts[c] < 30 && between && travelled > 0.45 * std::abs (r - l) && ! dip[cuts[c]] && ! dip[cuts[c + 1]])
            {
                cuts[c] = (cuts[c] + cuts[c + 1]) / 2;
                cuts.erase (cuts.begin() + (long) c + 1);
            }
            else ++c;
        }
        for (size_t c = 1; c + 1 < cuts.size(); ++c) recentre (c);      // cut in the middle of each slide
        for (size_t c = 0; c + 1 < cuts.size(); ++c)
        {
            if (cuts[c + 1] <= cuts[c]) continue;
            Note note;
            note.srcStart = (double) (a + cuts[c]) * kHopSeconds;
            note.srcEnd = (double) (a + cuts[c + 1]) * kHopSeconds;
            measure (note, t);
            note.dstStart = note.srcStart; note.dstEnd = note.srcEnd; note.dstPitch = note.srcPitch;
            notes.push_back (note);
        }
        a = b;
    }
    return notes;
}

//==============================================================================
PitchPlan::PitchPlan (const PitchTrack& t, const std::vector<Note>& notes)
{
    const size_t frames = t.size();
    shift.assign (frames, 0); gain.assign (frames, 1); formant.assign (frames, 0);
    src.push_back (0); dst.push_back (0);
    std::vector<const Note*> order;
    for (auto& n : notes) order.push_back (&n);
    std::sort (order.begin(), order.end(), [] (auto a, auto b) { return a->srcStart < b->srcStart; });

    auto anchor = [this] (double s, double d)
    {
        if (s <= src.back() + 1e-6) return;
        src.push_back (s); dst.push_back (std::max (d, dst.back() + (s - src[src.size() - 2]) * 0.1));
    };
    for (auto n : order)
    {
        anchor (n->srcStart, n->dstStart);
        anchor (n->srcEnd, n->dstEnd);
        const auto a = (size_t) std::llround (n->srcStart / kHopSeconds), b = std::min (frames, (size_t) std::llround (n->srcEnd / kHopSeconds) + 1);
        if (a >= b) continue;
        const float g = std::pow (10.0f, n->gainDb / 20);
        for (size_t i = a; i < b; ++i) { gain[i] = g; formant[i] = n->formant; }
        if (! n->pitchEdited()) continue;

        // Slow wander is what is left after averaging out a vibrato cycle.
        const size_t len = b - a;
        std::vector<float> p (len);
        float last = n->srcPitch;
        for (size_t i = 0; i < len; ++i) { if (t.midi[a + i] > 0) last = t.midi[a + i]; p[i] = last - n->srcPitch; }
        std::vector<double> run (len + 1, 0.0);
        for (size_t i = 0; i < len; ++i) run[i + 1] = run[i] + p[i];
        for (size_t i = 0; i < len; ++i)
        {
            const size_t r = std::min<size_t> ({ 18, i, len - 1 - i });
            const float slow = (float) ((run[i + r + 1] - run[i - r]) / (double) (2 * r + 1)), fast = p[i] - slow;
            shift[a + i] = (n->dstPitch - n->srcPitch) + (n->drift - 1) * slow + (n->vibrato - 1) * fast;
        }
    }
    // Glide between joined notes instead of stepping, keeping the singer's own slide.
    for (size_t k = 0; k + 1 < order.size(); ++k)
    {
        const Note &l = *order[k], &r = *order[k + 1];
        if (r.srcStart - l.srcEnd > 0.011) continue;
        const auto c = (int64_t) std::llround (r.srcStart / kHopSeconds);
        const auto half = std::min<int64_t> ({ 8, (int64_t) ((l.srcEnd - l.srcStart) / kHopSeconds / 3), (int64_t) ((r.srcEnd - r.srcStart) / kHopSeconds / 3) });
        if (half < 1 || c - half < 0 || c + half >= (int64_t) frames) continue;
        for (auto* curve : { &shift, &gain, &formant })
        {
            const float a = (*curve)[(size_t) (c - half)], b = (*curve)[(size_t) (c + half)];
            for (int64_t i = -half; i <= half; ++i)
                (*curve)[(size_t) (c + i)] = a + (b - a) * (0.5f - 0.5f * (float) std::cos (kPi * (double) (i + half) / (double) (2 * half)));
        }
    }
}

double PitchPlan::sourceTime (double t) const
{
    const auto i = (size_t) (std::upper_bound (dst.begin(), dst.end(), t) - dst.begin());
    if (i >= dst.size()) return src.back() + (t - dst.back());
    if (i == 0) return t;
    return src[i - 1] + (t - dst[i - 1]) * (src[i] - src[i - 1]) / (dst[i] - dst[i - 1]);
}
double PitchPlan::outputTime (double t) const
{
    const auto i = (size_t) (std::upper_bound (src.begin(), src.end(), t) - src.begin());
    if (i >= src.size()) return dst.back() + (t - src.back());
    if (i == 0) return t;
    return dst[i - 1] + (t - src[i - 1]) * (dst[i] - dst[i - 1]) / (src[i] - src[i - 1]);
}
double PitchPlan::outputLength (double s) const { return std::max (0.0, outputTime (s)); }

namespace
{
float grid (const std::vector<float>& v, double t, float none)
{
    if (v.empty()) return none;
    const double p = std::clamp (t / kHopSeconds, 0.0, (double) v.size() - 1);
    const auto i = (size_t) p;
    const auto j = std::min (i + 1, v.size() - 1);
    return v[i] + (float) (p - (double) i) * (v[j] - v[i]);
}
}
float PitchPlan::shiftAtSource (double t) const { return grid (shift, t, 0); }
float PitchPlan::gainAtSource (double t) const { return grid (gain, t, 1); }
float PitchPlan::formantAtSource (double t) const { return grid (formant, t, 0); }
bool PitchPlan::untouched (double a, double b) const
{
    const auto i0 = (size_t) std::max (0.0, std::floor (a / kHopSeconds)), i1 = std::min (shift.size(), (size_t) std::ceil (std::max (0.0, b / kHopSeconds)) + 1);
    for (size_t i = i0; i < i1; ++i) if (shift[i] != 0 || gain[i] != 1 || formant[i] != 0) return false;
    if (std::abs (outputTime (a) - a) > 1e-7 || std::abs (outputTime (b) - b) > 1e-7) return false;
    for (size_t i = 0; i < src.size(); ++i) if (src[i] > a && src[i] < b && std::abs (src[i] - dst[i]) > 1e-7) return false;
    return true;
}

//==============================================================================
PitchMarks findMarks (const Audio& audio, const PitchTrack& t)
{
    PitchMarks m;
    const auto x = mixDown (audio);
    const double rate = audio.rate, length = (double) x.size();
    const double plain = std::round (rate * 0.005);
    auto fill = [&] (double to)
    {
        double at = m.at.empty() ? 0.0 : m.at.back() + plain;
        for (; at < to - plain * 0.5; at += plain) { m.at.push_back (at); m.voiced.push_back (0); }
    };
    // Low-passed copy: its shape repeats cleanly from one pulse to the next.
    std::vector<float> low (x.size());
    {
        const double k = 1 - std::exp (-2 * kPi * 1200 / rate);
        double a = 0, b = 0;
        for (size_t i = 0; i < x.size(); ++i) { a += k * (x[i] - a); b += k * (a - b); low[i] = (float) b; }
        a = b = 0;
        for (size_t i = x.size(); i-- > 0;) { a += k * (low[i] - a); b += k * (a - b); low[i] = (float) b; }
    }
    const size_t frames = t.size();
    for (size_t f = 0; f < frames;)
    {
        if (t.midi[f] <= 0) { ++f; continue; }
        size_t g = f;
        while (g < frames && t.midi[g] > 0) ++g;
        const double begin = (double) f * kHopSeconds * rate, end = std::min (length - 1, (double) (g - 1) * kHopSeconds * rate);
        auto period = [&] (double s) { const float p = t.at (std::clamp (s / rate, (double) f * kHopSeconds, (double) (g - 1) * kHopSeconds)); return rate / midiToHz (p > 0 ? p : t.midi[f]); };

        // Start on the strongest pulse near the loudest part, then walk both ways.
        size_t loud = f;
        for (size_t i = f; i < g; ++i) if (t.level[i] + 20 * t.clarity[i] > t.level[loud] + 20 * t.clarity[loud]) loud = i;
        const double c = std::min ((double) loud * kHopSeconds * rate, end), p0 = period (c);
        double pos = 0, neg = 0;
        const auto s0 = (int64_t) std::max (0.0, c - 2 * p0), s1 = (int64_t) std::min (length - 1, c + 2 * p0);
        for (int64_t i = s0; i < s1; ++i) { pos = std::max (pos, (double) x[(size_t) i]); neg = std::max (neg, (double) -x[(size_t) i]); }
        const float sign = pos >= neg ? 1.0f : -1.0f;
        int64_t seed = (int64_t) c;
        float top = -1e9f;
        for (auto i = (int64_t) std::max (0.0, c - p0 / 2); i < (int64_t) std::min (length, c + p0 / 2); ++i)
            if (sign * x[(size_t) i] > top) { top = sign * x[(size_t) i]; seed = i; }

        auto likeness = [&] (double a, double b, int half)
        {
            const auto ia = (int64_t) std::llround (a), ib = (int64_t) std::llround (b);
            double ab = 0, aa = 1e-9, bb = 1e-9;
            for (int k = -half; k <= half; ++k)
            {
                const int64_t p = ia + k, q = ib + k;
                if (p < 0 || q < 0 || p >= (int64_t) low.size() || q >= (int64_t) low.size()) continue;
                const double u = low[(size_t) p], v = low[(size_t) q];
                ab += u * v; aa += u * u; bb += v * v;
            }
            return ab / std::sqrt (aa * bb);
        };
        auto walk = [&] (double at, int way)
        {
            std::vector<double> list;
            for (;;)
            {
                const double p = period (at + way * period (at) / 2), guess = at + way * p;
                if (guess < begin - p * 0.5 || guess > end + p * 0.5 || guess < 0 || guess >= length) break;
                const int reach = std::max (2, (int) (p * 0.08)), half = (int) (p * 0.75);
                const double origin = std::round (at), base = std::round (guess);
                double best = -2, bestAt = 0;
                std::vector<double> s ((size_t) (reach * 2 + 1));
                for (int d = -reach; d <= reach; ++d)
                {
                    const double off = (base + d - guess) / p;
                    s[(size_t) (d + reach)] = likeness (origin, base + d, half) - off * off * 0.6;
                    if (s[(size_t) (d + reach)] > best) { best = s[(size_t) (d + reach)]; bestAt = d; }
                }
                const auto i = (size_t) ((int) bestAt + reach);
                if (i > 0 && i + 1 < s.size())
                {
                    const double q = s[i - 1] - 2 * s[i] + s[i + 1];
                    if (q < -1e-12) bestAt += std::clamp (0.5 * (s[i - 1] - s[i + 1]) / q, -0.5, 0.5);
                }
                // Keep fractions: whole-sample marks would add a faint roughness.
                at = base + bestAt + (at - origin);
                list.push_back (at);
            }
            return list;
        };
        auto back = walk ((double) seed, -1), ahead = walk ((double) seed, 1);
        const double first = back.empty() ? (double) seed : back.back();
        while (! m.at.empty() && m.at.back() > first - plain * 0.5) { m.at.pop_back(); m.voiced.pop_back(); }
        fill (first);
        for (size_t i = back.size(); i-- > 0;) { m.at.push_back (back[i]); m.voiced.push_back (1); }
        m.at.push_back ((double) seed); m.voiced.push_back (1);
        for (double a : ahead) { m.at.push_back (a); m.voiced.push_back (1); }
        f = g;
    }
    fill (length + plain);
    return m;
}

Audio render (const Audio& in, const PitchTrack& t, const PitchMarks& m, const std::vector<Note>& notes, const std::atomic<bool>* cancel)
{
    const PitchPlan plan (t, notes);
    const double rate = in.rate;
    Audio out;
    out.rate = rate;
    const auto length = std::max (in.length(), (int64_t) std::ceil (plan.outputLength (in.seconds()) * rate));
    out.channels.assign (in.channels.size(), std::vector<float> ((size_t) length, 0.0f));
    if (m.at.size() < 3 || in.length() == 0) { for (size_t c = 0; c < in.channels.size(); ++c) std::copy (in.channels[c].begin(), in.channels[c].end(), out.channels[c].begin()); return out; }

    struct Grain { size_t mark; double at; float gain; float formant; };
    const size_t count = m.at.size();
    std::vector<Grain> grains;
    std::vector<std::pair<int64_t, int64_t>> copied;    // left exactly as recorded

    auto gapAfter = [&] (size_t i) { return i + 1 < count ? m.at[i + 1] - m.at[i] : m.at[i] - m.at[i - 1]; };
    auto gapBefore = [&] (size_t i) { return i > 0 ? m.at[i] - m.at[i - 1] : m.at[1] - m.at[0]; };

    // Work through runs of marks: untouched runs are copied, the rest are rebuilt pulse by pulse.
    size_t i = 0;
    bool lastSame = false;
    while (i < count)
    {
        size_t j = i;
        while (j + 1 < count && m.voiced[j + 1] == m.voiced[i]) ++j;
        const double a = m.at[i], b = m.at[j] + gapAfter (j);
        const bool same = plan.untouched ((a - gapBefore (i)) / rate, b / rate);
        if (same)
        {
            for (size_t k = i; k <= j; ++k) grains.push_back ({ k, m.at[k], 1, 0 });
            const bool joined = lastSame && ! copied.empty();
            if (joined) copied.back().second = (int64_t) std::floor (m.at[j]);
            else copied.push_back ({ i == 0 ? 0 : (int64_t) std::ceil (m.at[i]), (int64_t) std::floor (m.at[j]) });
        }
        else
        {
            const double endOut = plan.outputTime (b / rate) * rate;
            double at = plan.outputTime (a / rate) * rate;
            size_t k = i;
            // Lock to the original pulses until something actually changes, so joins are seamless.
            while (at < endOut - 0.25 * gapAfter (j))
            {
                const double s = plan.sourceTime (at / rate) * rate;
                while (k < j && std::abs (m.at[k + 1] - s) <= std::abs (m.at[k] - s)) ++k;
                while (k > i && std::abs (m.at[k - 1] - s) < std::abs (m.at[k] - s)) --k;
                const double own = k < j ? gapAfter (k) : gapBefore (k);
                float g = plan.gainAtSource (s / rate);
                double step = own;
                if (m.voiced[i])
                {
                    // Local spacing, smoothed over neighbours, then moved to the new pitch.
                    const size_t lo = k > i ? k - 1 : k, hi = std::min (j, k + 1);
                    if (hi > lo) step = (m.at[hi] - m.at[lo]) / (double) (hi - lo);
                    if (k < j) { const double f = std::clamp ((s - m.at[k]) / own, 0.0, 1.0); step = own; if (f > 0 && k + 1 < j) step += f * (gapAfter (k + 1) - own); }
                    const double ratio = std::exp2 (plan.shiftAtSource ((s + step / 2) / rate) / 12);
                    g *= (float) (1 / std::sqrt (ratio));           // keeps loudness level
                    step /= ratio;
                }
                grains.push_back ({ k, at, g, plan.formantAtSource (s / rate) });
                at += step;
            }
        }
        lastSame = same;
        i = j + 1;
    }

    // Lay the pulses down. Split the output so threads never share samples.
    const size_t threads = std::max<size_t> (1, std::min<size_t> (std::thread::hardware_concurrency(), 8));
    std::vector<std::thread> pool;
    const auto& read = sinc();
    auto lay = [&] (int64_t from, int64_t to)
    {
        for (auto& g : grains)
        {
            if (cancel != nullptr && cancel->load()) return;
            const double left = gapBefore (g.mark), right = gapAfter (g.mark), centre = m.at[g.mark];
            const double stretch = std::exp2 (g.formant / 12);
            const auto first = std::max (from, (int64_t) std::ceil (g.at - left / stretch)), last = std::min (to, (int64_t) std::floor (g.at + right / stretch) + 1);
            if (first >= last) continue;
            const bool whole = std::abs (g.at - centre) < 1e-9 && stretch == 1.0;
            for (int64_t p = first; p < last; ++p)
            {
                const double off = ((double) p - g.at) * stretch;
                double w = off < 0 ? -off / left : off / right;
                if ((g.mark == 0 && off < 0) || (g.mark + 1 == count && off > 0)) w = 0;      // nothing to overlap with out here
                if (w >= 1) continue;
                const float win = g.gain * (float) (0.5 + 0.5 * std::cos (kPi * w));
                for (size_t c = 0; c < in.channels.size(); ++c)
                {
                    const auto& x = in.channels[c];
                    const float v = whole ? (p < (int64_t) x.size() ? x[(size_t) p] : 0.0f) : read (x, centre + off);
                    out.channels[c][(size_t) p] += win * v;
                }
            }
        }
    };
    for (size_t k = 0; k < threads; ++k) pool.emplace_back (lay, length * (int64_t) k / (int64_t) threads, length * (int64_t) (k + 1) / (int64_t) threads);
    for (auto& p : pool) p.join();
    for (auto& r : copied)
        for (size_t c = 0; c < in.channels.size(); ++c)
            for (int64_t p = std::max<int64_t> (0, r.first); p <= std::min ({ r.second, length - 1, in.length() - 1 }); ++p) out.channels[c][(size_t) p] = in.channels[c][(size_t) p];
    return out;
}
}
