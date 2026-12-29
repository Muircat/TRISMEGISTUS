#include "Tuner.h"
#include <algorithm>
#include <cmath>

namespace azoth
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr int kHalf = 12, kPhases = 512;
// Chosen by scoring badly sung vocals with a known right answer: see tests/bad.py.
constexpr float kSlide = 12, kLate = 0.15f;                    // semitones a second that count as sliding; seconds early or late for the guide
constexpr float kChangeAhead = 40, kChangeLive = 12, kNeighbour = 30;     // reluctance to change note, and to flutter between neighbours
constexpr float kMemory = 25, kDoubt = 0.08f, kEnough = 3, kMargin = 0.008f;      // learning how flat someone sings
constexpr float kBreath = 0.5f, kFlicker = 0.22f, kDip = 0.8f; // what counts as singing rather than breath
}

void Tuner::prepare (double r, int ch, float lowestHz, float lookAhead)
{
    rate = r; channels = std::max (1, ch);
    factor = std::max (1, (int) std::lround (rate / 22050));
    slowRate = rate / factor;
    hop = factor * std::max (1, (int) std::lround (slowRate * 0.0025));       // look at the pitch every 2.5 ms
    maxLag = (int) std::ceil (slowRate / lowestHz) + 1;
    minLag = std::max (3, (int) std::floor (slowRate / 1400));
    window = (int) (maxLag * 1.1);
    longest = rate / lowestHz;
    plain = std::round (rate * 0.004);
    delay = (int) std::ceil (longest * 2.2) + kHalf + 16;
    ahead = std::clamp ((int) std::lround (lookAhead * rate / hop), 0, 200); delay += ahead * hop;
    cameFrom.assign (kFrames, {});

    in.assign ((size_t) channels, std::vector<float> (kRing, 0)); out = in;
    mono.assign (kRing, 0); low = slow = mono;
    frames.assign (kFrames, {}); marks.assign (kMarks, {});
    diff.assign ((size_t) maxLag + 2, 0); norm = diff;
    points.assign (4096, {});

    fir.clear();
    if (factor > 1)
    {
        const int half = 8 * factor; double sum = 0;
        for (int k = -half; k <= half; ++k)
        {
            const double c = 0.42 / factor, s = k == 0 ? 2 * c : std::sin (2 * kPi * c * k) / (kPi * k), w = 0.5 + 0.5 * std::cos (kPi * k / (half + 1));
            fir.push_back ((float) (s * w)); sum += s * w;
        }
        for (auto& v : fir) v /= (float) sum;
    }
    else fir = { 1.0f };

    sinc.assign ((size_t) ((kPhases + 1) * kHalf * 2), 0);
    for (int p = 0; p <= kPhases; ++p)
    {
        double sum = 0;
        for (int k = 0; k < kHalf * 2; ++k)
        {
            const double x = k - kHalf + 1 - (double) p / kPhases, w = x / kHalf;
            const double v = (std::abs (x) < 1e-9 ? 1.0 : std::sin (kPi * x) / (kPi * x)) * (std::abs (w) >= 1 ? 0 : 0.5 + 0.5 * std::cos (kPi * w));
            sinc[(size_t) (p * kHalf * 2 + k)] = (float) v; sum += v;
        }
        for (int k = 0; k < kHalf * 2; ++k) sinc[(size_t) (p * kHalf * 2 + k)] /= (float) sum;
    }
    reset();
}

void Tuner::reset()
{
    for (auto& c : in) std::fill (c.begin(), c.end(), 0.0f);
    for (auto& c : out) std::fill (c.begin(), c.end(), 0.0f);
    for (auto* v : { &mono, &low, &slow }) std::fill (v->begin(), v->end(), 0.0f);
    std::fill (frames.begin(), frames.end(), Frame {}); std::fill (marks.begin(), marks.end(), Mark {});
    lowA = lowB = dcX = dcY = 0; now = slowCount = laidTo = 0; frameCount = 0; lastCount = 0; lastScore.fill (0);
    marks[0] = { -plain, false }; marks[1] = { 0, false }; markCount = 2; near = 1; nextOut = 0;
    pathCost.fill (0); octaveMiss.fill (0); quickPitch = 0; silentFrames = restFrames = 1000; guideOctave = 0; guideHeld.fill (false); guideCount = guideNote = 0; guideAge = 0;
    centre = glide = note = given = 0;
}

float Tuner::read (const std::vector<float>& x, double pos) const
{
    const auto whole = (int64_t) std::floor (pos);
    const double f = (pos - (double) whole) * kPhases;
    const int p = std::min (kPhases - 1, (int) f); const float mix = (float) (f - p);
    const float *a = &sinc[(size_t) (p * kHalf * 2)], *b = a + kHalf * 2;
    const int64_t first = whole - kHalf + 1;
    float s = 0;
    for (int k = 0; k < kHalf * 2; ++k) s += x[(size_t) ((first + k) & (kRing - 1))] * (a[k] + mix * (b[k] - a[k]));
    return s;
}

float Tuner::valueAt (double sample, float Frame::*field, bool pitchOnly) const
{
    if (frameCount == 0) return 0;
    // The pitch is known at once; the correction only once the look-ahead has passed.
    const auto count = pitchOnly ? frameCount : frameCount - ahead;
    if (count <= 0) return 0;
    const auto& newest = frameAt (count - 1);
    if (sample >= newest.centre) return newest.*field;
    const double back = (newest.centre - sample) / hop;
    const auto i = count - 1 - (int64_t) std::ceil (back);
    if (i < 0 || back > kFrames - 4) return 0;
    const auto &a = frameAt (i), &b = frameAt (i + 1);
    const float f = (float) std::clamp ((sample - a.centre) / hop, 0.0, 1.0);
    if (a.midi <= 0 || b.midi <= 0) { const auto& pick = f < 0.5f ? a : b; return pitchOnly || pick.midi > 0 ? pick.*field : 0; }
    return a.*field + f * (b.*field - a.*field);
}

//== Pitch following ==
void Tuner::analyse (const TuneSettings& set)
{
    const int span = window + maxLag;
    const int64_t start = slowCount - span;
    const auto at = [&] (int i) { return slow[(size_t) ((start + i) & (kRing - 1))]; };
    // Copy out of the ring, so the inner loops are plain arrays.
    thread_local std::vector<float> x; x.resize ((size_t) span);
    double energy = 0; for (int i = 0; i < span; ++i) { x[(size_t) i] = at (i); energy += (double) x[(size_t) i] * x[(size_t) i]; }

    Frame f;
    f.centre = (double) (slowCount - 1) * factor - (double) (span - 1) / 2 * factor - (double) (fir.size() / 2);
    f.level = (float) (10 * std::log10 (energy / span + 1e-12));

    std::array<Candidate, kMax> cand {}; int count = 0;
    if (f.level > -62)
    {
        // The two compared stretches sit evenly around the middle, so every lag describes the same moment.
        double run = 0; diff[0] = 0; norm[0] = 1;
        for (int l = 1; l <= maxLag; ++l)
        {
            const float *a = &x[(size_t) ((maxLag - l) / 2)], *b = a + l; float d = 0;
            for (int i = 0; i < window; ++i) { const float e = a[i] - b[i]; d += e * e; }
            diff[(size_t) l] = d; run += d; norm[(size_t) l] = run > 1e-12 ? (float) (d * l / run) : 1.0f;
        }
        for (int l = minLag; l < maxLag; ++l)
            if (norm[(size_t) l] < norm[(size_t) l - 1] && norm[(size_t) l] <= norm[(size_t) l + 1] && norm[(size_t) l] < kDip)
            {
                const float a = diff[(size_t) l - 1], b = diff[(size_t) l], e = diff[(size_t) l + 1], q = a - 2 * b + e;
                const float s = q > 1e-12f ? std::clamp (0.5f * (a - e) / q, -0.5f, 0.5f) : 0.0f, depth = std::max (0.0f, b - 0.25f * (a - e) * s);
                const Candidate c { l + s, 1.0f - norm[(size_t) l] * (b > 1e-12f ? depth / b : 1.0f) };
                int p = std::min (count, kMax - 1);
                if (count == kMax && cand[(size_t) p].strength >= c.strength) continue;
                while (p > 0 && cand[(size_t) p - 1].strength < c.strength) { cand[(size_t) p] = cand[(size_t) p - 1]; --p; }
                cand[(size_t) p] = c; count = std::min (kMax, count + 1);
            }
    }
    // Follow the likeliest path so far: octave jumps and flickering on and off both cost.
    std::array<float, kMax + 1> score {}; int best = 0;
    for (int i = 0; i <= count; ++i)
    {
        const float own = i == 0 ? kBreath : cand[(size_t) i - 1].strength - 0.04f * std::log2 (cand[(size_t) i - 1].lag / minLag);
        float top = -1e9f;
        for (int j = 0; j <= lastCount; ++j)
        {
            float cost = 0;
            if ((i == 0) != (j == 0)) cost = kFlicker;
            else if (i > 0) cost = 1.1f * std::abs (std::log2 (cand[(size_t) i - 1].lag / last[(size_t) j - 1].lag));
            top = std::max (top, lastScore[(size_t) j] * 0.94f - cost);
        }
        score[(size_t) i] = top + own;
        if (score[(size_t) i] > score[(size_t) best]) best = i;
    }
    float peak = score[(size_t) best];
    for (int i = 0; i <= count; ++i) score[(size_t) i] -= peak;
    lastScore = score; last = cand; lastCount = count;
    if (best > 0) f.midi = (float) (69 + 12 * std::log2 (slowRate / cand[(size_t) best - 1].lag / 440));
    f.guide = guideNow();
    choose (f, set);
}

//== The tune, from the piano roll ==
void Tuner::guideOn (int m)
{
    if (m < 0 || m > 127) return;
    guideHeld[(size_t) m] = true; guideNote = m; guideAge = 0;
}
void Tuner::guideOff (int m)
{
    if (m < 0 || m > 127) return;
    guideHeld[(size_t) m] = false;
    if (m == guideNote) for (int i = 127; i >= 0; --i) if (guideHeld[(size_t) i]) { guideNote = i; break; }
}
int Tuner::guideNow()
{
    if (guideNote == 0) { guideShown = false; return 0; }
    // Singers hang on after the note ends, so it lasts until the next one or a proper rest.
    if (guideHeld[(size_t) guideNote]) guideAge = 0; else if ((guideAge += hop / rate) > 1.5) guideNote = 0;
    guideShown = guideNote != 0;
    return guideNote;
}

//== Some people always sing flat. Find the offset that fits their notes to the scale best ==
void Tuner::setUsualOffset (float o) { usual = std::clamp (o, -0.9f, 0.9f); scaleKnown = false; }
void Tuner::learnOffset (float midi, float weight, const TuneSettings& set)
{
    if (forget.exchange (false) || (scaleKnown.load() && set.notes != learnedOn)) { offsetMiss.fill (0); offsetHeard = 0; usual = 0; }
    learnedOn = set.notes; scaleKnown = true;
    int on = 0; for (bool b : set.notes) on += b;
    if (on == 0 || on > 9) return;                                               // with nearly every note allowed there is nothing to compare with
    const float dt = (float) (hop / rate) * weight; offsetHeard = std::min (kMemory, offsetHeard + dt);
    int best = kOffsets / 2; float least = 1e9f;
    for (int i = 0; i < kOffsets; ++i)
    {
        const float o = (float) (i - kOffsets / 2) * 0.1f, p = midi - o; float d = 9;
        for (int n = (int) p - 3; n <= (int) p + 4; ++n) if (set.notes[(size_t) (((n % 12) + 12) % 12)]) d = std::min (d, std::abs (p - (float) n));
        auto& m = offsetMiss[(size_t) i]; m += dt / std::max (dt, offsetHeard) * (d * d - m);
        const float cost = m + kDoubt * o * o; if (cost < least) { least = cost; best = i; }
    }
    const float o = (float) (best - kOffsets / 2) * 0.1f, now2 = usual.load(); const int current = std::clamp ((int) std::lround (now2 * 10) + kOffsets / 2, 0, kOffsets - 1);
    if (offsetHeard > kEnough && std::abs (o - now2) > 0.01f && offsetMiss[(size_t) current] + kDoubt * now2 * now2 > least + kMargin) usual = o;
}

//== Which note was meant ==
void Tuner::choose (Frame& f, const TuneSettings& set)
{
    const float dt = (float) (hop / rate);
    auto& back = cameFrom[(size_t) (frameCount & (kFrames - 1))];
    for (int i = 0; i < kNotes; ++i) back[(size_t) i] = (uint8_t) i;
    if (f.midi > 0)
    {
        if (silentFrames * dt > 0.06f) { for (auto& c : pathCost) c *= 0.25f; quickPitch = f.midi; }             // a new phrase owes little to the last note
        silentFrames = 0;
        const float before = quickPitch; quickPitch += (1 - std::exp (-dt / 0.012f)) * (f.midi - quickPitch);
        // Slides say little about which note is meant; settled singing says a lot.
        const float speed = std::abs (quickPitch - before) / dt, trust = 1 / (1 + (speed / kSlide) * (speed / kSlide));

        // Notes the piano roll allows about now, early or late by a little.
        std::array<int, 16> guides {}; int guideTotal = 0; const int late = (int) (kLate / dt);
        const auto offer = [&] (int g) { if (g == 0) return; for (int i = 0; i < guideTotal; ++i) if (guides[(size_t) i] == g) return; if (guideTotal < 16) guides[(size_t) guideTotal++] = g; };
        offer (f.guide); if (f.guide != 0) for (int64_t i = std::max<int64_t> (0, frameCount - late); i < frameCount; ++i) offer (frameAt (i).guide);
        if (guideTotal > 0)
        {   // someone singing an octave under the tune stays there
            int best = 0;
            for (int o = 0; o < 5; ++o) { auto& miss = octaveMiss[(size_t) o]; miss += dt / 2.0f * (std::min (12.0f, std::abs (f.midi - (float) (f.guide + 12 * (o - 2)))) - miss); if (miss < octaveMiss[(size_t) best]) best = o; }
            if (octaveMiss[(size_t) best] < octaveMiss[(size_t) (guideOctave + 2)] - 1.5f) guideOctave = best - 2;
        }
        if (guideTotal == 0) learnOffset (f.midi, trust, set);
        const float meant = guideTotal > 0 ? f.midi : f.midi - usual.load();
        const float changing = ahead > 0 ? kChangeAhead : kChangeLive, beside = ahead > 0 ? kChangeAhead : kNeighbour;
        const auto was = pathCost;
        int cheapest = 0; for (int i = 1; i < kNotes; ++i) if (was[(size_t) i] < was[(size_t) cheapest]) cheapest = i;
        float least = 1e9f;
        for (int i = 0; i < kNotes; ++i)
        {
            const int n = i + kLowNote; float& c = pathCost[(size_t) i];
            const auto from = [&] (int j, float cost) { if (j >= 0 && j < kNotes && was[(size_t) j] + cost < c) { c = was[(size_t) j] + cost; back[(size_t) i] = (uint8_t) j; } };
            from (cheapest, std::abs (cheapest - i) == 1 ? beside : changing); from (i - 1, beside); from (i + 1, beside);
            bool on = false;
            if (guideTotal > 0) { for (int g = 0; g < guideTotal; ++g) on = on || guides[(size_t) g] + 12 * guideOctave == n; }
            else on = set.notes[(size_t) (n % 12)];
            const float d = std::abs (meant - (float) n);
            // Without a guide nobody is pulled more than a few semitones, however briefly.
            const float miss = guideTotal > 0 ? trust * std::min (30.0f, d * d) : d > 3.2f ? 9.0f + d : trust * d * d;
            c += miss * dt * 400 + (on ? 0.0f : 1000.0f);
            least = std::min (least, c);
        }
        for (auto& c : pathCost) c = std::min (c - least, 4000.0f);
    }
    else ++silentFrames;

    frames[(size_t) (frameCount & (kFrames - 1))] = f; ++frameCount;

    // Trace the best path back to the moment about to be heard.
    const int64_t due = frameCount - 1 - ahead;
    if (due < 0) return;
    int state = 0; for (int i = 1; i < kNotes; ++i) if (pathCost[(size_t) i] < pathCost[(size_t) state]) state = i;
    for (int64_t i = frameCount - 1; i > due; --i) state = cameFrom[(size_t) (i & (kFrames - 1))][(size_t) state];
    auto& g = frames[(size_t) (due & (kFrames - 1))];
    retune (g, state, set);

    const auto w = pushed.load (std::memory_order_relaxed);
    if (w - popped.load (std::memory_order_acquire) < points.size())
    {
        points[w % points.size()] = { g.midi, g.midi > 0 ? g.midi + g.shift : 0, g.target, g.level, g.guide != 0 ? (float) (g.guide + 12 * guideOctave) : 0 };
        pushed.store (w + 1, std::memory_order_release);
    }
}

//== How to get there ==
void Tuner::retune (Frame& f, int state, const TuneSettings& set)
{
    const float dt = (float) (hop / rate);
    if (f.midi <= 0) { ++restFrames; f.shift = f.target = 0; return; }
    bool any = f.guide != 0; for (bool b : set.notes) any = any || b;
    if (! any) { note = 0; f.shift = f.target = 0; return; }                        // every note is switched off

    const float want = (float) (state + kLowNote), tau = set.speedMs / 3000;              // all but there in the time shown
    const auto ease = [dt] (float t) { return t < 0.0005f ? 1.0f : 1 - std::exp (-dt / t); };
    if (restFrames * dt > 0.03f || note <= 0)
    {   // a fresh start: a slow setting lets a little of the scoop through
        centre = f.midi; glide = want + std::clamp (f.midi - want, -1.0f, 1.0f) * std::min (1.0f, tau / 0.03f);
    }
    else if (want != note) { centre = f.midi; glide = given; }                     // carry on from the pitch just heard
    restFrames = 0; note = want;
    centre += ease (0.09f) * (f.midi - centre);
    glide += ease (tau) * (note - glide);
    // What is left of the singer: movement around their own centre, never their tuning.
    const float life = std::clamp (f.midi - centre, -0.8f, 0.8f) * (1 - set.steady);
    given = glide + life;
    f.shift = (given - f.midi) * set.strength; f.target = note;
    if (f.level > -45) { auto& c = chroma[(size_t) ((((int) std::lround (f.midi) % 12) + 12) % 12)]; c.store (c.load (std::memory_order_relaxed) + dt, std::memory_order_relaxed); }
}

//== One mark per vocal-cord pulse, placed as the sound arrives ==
void Tuner::extendMarks()
{
    if (frameCount == 0) return;
    for (;;)
    {
        const auto& m = marks[(size_t) ((markCount - 1) & (kMarks - 1))];
        const float p = valueAt (m.at + plain, &Frame::midi, true);
        Mark next;
        if (p <= 0)
        {
            next = { m.at + plain, false };
            if (next.at + plain + kHalf + 2 > now) return;
            // Switching back to unpitched sound: return to whole samples, so breaths pass through untouched.
            next.at = std::round (next.at);
        }
        else
        {
            const double t = rate / (440 * std::exp2 ((p - 69) / 12.0));
            if (m.at + t * 2.1 + kHalf + 2 > now) return;
            next.voiced = true;
            if (! m.voiced)
            {
                // A new sung sound: start on its strongest pulse.
                double pos = 0, neg = 0; const auto a = (int64_t) std::ceil (m.at + t * 0.45), b = (int64_t) (m.at + t * 1.0);
                int64_t hi = a, lo = a;
                for (int64_t i = a; i <= b; ++i) { const double v = mono[(size_t) (i & (kRing - 1))]; if (v > pos) { pos = v; hi = i; } if (-v > neg) { neg = -v; lo = i; } }
                next.at = (double) (pos >= neg ? hi : lo);
            }
            else
            {
                const int reach = std::max (2, (int) (t * 0.10)), half = (int) (t * 0.6);
                const auto origin = (int64_t) std::llround (m.at); const double guess = m.at + t; const auto base = (int64_t) std::llround (guess);
                float s[256]; const int n = std::min (127, reach); int top = 0; double aa = 1e-9;
                for (int k = -half; k <= half; ++k) { const double u = low[(size_t) ((origin + k) & (kRing - 1))]; aa += u * u; }
                for (int d = -n; d <= n; ++d)
                {
                    double ab = 0, bb = 1e-9;
                    for (int k = -half; k <= half; ++k) { const double u = low[(size_t) ((origin + k) & (kRing - 1))], v = low[(size_t) ((base + d + k) & (kRing - 1))]; ab += u * v; bb += v * v; }
                    const double off = ((double) (base + d) - guess) / t;
                    s[d + n] = (float) (ab / std::sqrt (aa * bb) - off * off * 1.2);
                    if (s[d + n] > s[top]) top = d + n;
                }
                double fine = 0;
                if (top > 0 && top < 2 * n) { const double q = s[top - 1] - 2.0 * s[top] + s[top + 1]; if (q < -1e-12) fine = std::clamp (0.5 * (s[top - 1] - s[top + 1]) / q, -0.5, 0.5); }
                next.at = (double) (base + top - n) + fine + (m.at - (double) origin);
            }
        }
        marks[(size_t) (markCount & (kMarks - 1))] = next; ++markCount;
    }
}

void Tuner::lay (int64_t readyTo, const TuneSettings& set)
{
    const auto mark = [&] (int64_t i) -> const Mark& { return marks[(size_t) (i & (kMarks - 1))]; };
    const double stretch = std::exp2 (set.throat / 12.0);
    while (true)
    {
        // Choose the pulse nearest to where the output has got to.
        while (near + 2 < markCount && std::abs (mark (near + 1).at - nextOut) <= std::abs (mark (near).at - nextOut)) ++near;
        const auto& m = mark (near);
        if (near + 1 >= markCount) return;
        const double left = m.at - mark (near - 1).at, right = mark (near + 1).at - m.at;
        if (nextOut - left > (double) readyTo + 1) return;

        double step = right; float gain = 1;
        const bool sung = m.voiced;
        if (sung)
        {
            if (mark (near + 1).voiced)
            {
                const double f = std::clamp ((nextOut - m.at) / right, 0.0, 1.0);
                if (f > 0 && near + 2 < markCount && mark (near + 2).voiced) step += f * (mark (near + 2).at - mark (near + 1).at - right);
            }
            const double ratio = std::exp2 (valueAt (nextOut + step / 2, &Frame::shift, false) / 12.0);
            step /= ratio; gain = (float) (1 / std::sqrt (ratio)) * (stretch > 1 ? (float) std::pow (stretch, 0.7) : 1.0f);
        }
        else
        {
            const double slip = nextOut - m.at;                       // drift back into line during breaths
            step -= std::clamp (slip, -right * 0.12, right * 0.12);
        }
        const double shape = sung ? stretch : 1.0, wl = left / std::max (1.0, shape), wr = right / std::max (1.0, shape);
        const double inner = shape / std::max (1.0, shape);
        const auto first = std::max (laidTo, (int64_t) std::ceil (nextOut - wl)), end = (int64_t) std::floor (nextOut + wr);
        const bool exact = shape == 1.0 && std::abs (nextOut - m.at - std::round (nextOut - m.at)) < 1e-6 && std::abs (m.at - std::round (m.at)) < 1e-6;
        for (int64_t p = first; p <= end; ++p)
        {
            const double off = (double) p - nextOut, w = off < 0 ? -off / wl : off / wr;
            if (w >= 1) continue;
            const float win = gain * (float) (0.5 + 0.5 * std::cos (kPi * w));
            const double from = m.at + off * (shape > 1 ? shape : inner);
            for (int c = 0; c < channels; ++c)
                out[(size_t) c][(size_t) (p & (kRing - 1))] += win * (exact ? in[(size_t) c][(size_t) (std::llround (from) & (kRing - 1))] : read (in[(size_t) c], from));
        }
        nextOut += step;
    }
}

void Tuner::process (float* const* io, int samples, const TuneSettings& set)
{
    const double k = 1 - std::exp (-2 * kPi * 1200 / rate), dc = std::exp (-2 * kPi * 40 / rate);
    for (int done = 0; done < samples;)
    {
        // Small pieces, so the result never depends on the host's block size.
        const int n = std::min (samples - done, factor - (int) (now % factor));
        for (int i = 0; i < n; ++i)
        {
            float s = 0;
            for (int c = 0; c < channels; ++c) { float v = io[c][done + i]; if (! std::isfinite (v)) v = 0; in[(size_t) c][(size_t) (now & (kRing - 1))] = v; s += v; }
            s /= (float) channels;
            dcY = dc * (dcY + s - dcX); dcX = s;
            mono[(size_t) (now & (kRing - 1))] = (float) dcY;
            lowA += k * (dcY - lowA); lowB += k * (lowA - lowB); low[(size_t) (now & (kRing - 1))] = (float) lowB;
            ++now;
        }
        if (now % factor == 0)
        {
            float s = 0; const auto taps = (int64_t) fir.size();
            for (int64_t t = 0; t < taps; ++t) s += fir[(size_t) t] * mono[(size_t) ((now - taps + t) & (kRing - 1))];
            slow[(size_t) (slowCount & (kRing - 1))] = s; ++slowCount;
            if (now % hop == 0) { analyse (set); extendMarks(); lay (now - delay + hop + 1, set); }
        }
        for (int i = 0; i < n; ++i)
        {
            const int64_t t = now - n + i - delay;
            for (int c = 0; c < channels; ++c) { auto& v = out[(size_t) c][(size_t) (t & (kRing - 1))]; io[c][done + i] = v; v = 0; }
            laidTo = t + 1;
        }
        done += n;
    }
}

bool Tuner::pop (TunePoint& p)
{
    const auto r = popped.load (std::memory_order_relaxed);
    if (r == pushed.load (std::memory_order_acquire) || points.empty()) return false;
    p = points[r % points.size()]; popped.store (r + 1, std::memory_order_release); return true;
}
std::array<float, 12> Tuner::heardNotes() const { std::array<float, 12> a; for (size_t i = 0; i < 12; ++i) a[i] = chroma[i].load(); return a; }
void Tuner::forgetNotes() { for (auto& c : chroma) c = 0; forget = true; }

KeyGuess guessKey (const std::array<float, 12>& s)
{
    static const float major[] { 6.35f, 2.23f, 3.48f, 2.33f, 4.38f, 4.09f, 2.52f, 5.19f, 2.39f, 3.66f, 2.29f, 2.88f }, minor[] { 6.33f, 2.68f, 3.52f, 5.38f, 2.60f, 3.53f, 2.54f, 4.75f, 3.98f, 2.69f, 3.34f, 3.17f };
    KeyGuess g; float best = -2, second = -2, mean = 0; for (float v : s) mean += v / 12;
    for (int mode = 0; mode < 2; ++mode)
    {
        const float* p = mode ? minor : major; float pm = 0; for (int i = 0; i < 12; ++i) pm += p[i] / 12;
        for (int key = 0; key < 12; ++key)
        {
            float ab = 0, aa = 1e-9f, bb = 1e-9f;
            for (int i = 0; i < 12; ++i) { const float a = s[(size_t) ((key + i) % 12)] - mean, b = p[i] - pm; ab += a * b; aa += a * a; bb += b * b; }
            const float r = ab / std::sqrt (aa * bb);
            if (r > best) { second = best; best = r; g.key = key; g.minor = mode == 1; } else second = std::max (second, r);
        }
    }
    g.sureness = best - second; return g;
}
}
