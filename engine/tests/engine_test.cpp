// No More Waiting engine self-test. Plain C++, no Logic, no JUCE. Exits with an error if any check fails.
// "--match" prints the Out level that would level-match each preset.

#include <nomorewaiting/Engine.h>
#include <nomorewaiting/Presets.h>

#include <chrono>
#include <cstdio>
#include <functional>
#include <random>
#include <string>

using namespace nmw;

static int checks = 0, failures = 0;
#define CHECK(cond, ...)                                          \
    do {                                                          \
        ++checks;                                                 \
        if (! (cond)) {                                           \
            std::printf ("FAIL line %d: %s   ", __LINE__, #cond); \
            std::printf (__VA_ARGS__);                            \
            std::printf ("\n");                                   \
            ++failures;                                           \
        }                                                         \
    } while (0)

using V = std::vector<float>;
struct Out { V l, r; };

// ------------------------------------------------------------------------------------------ helpers

// Only stage 1, not moving, centred, nothing going round, only the stages heard, a chip that works.
static Params plain()
{
    Params p;
    for (auto& x : p.stage)
    {
        x.linked = true; x.in = x.link = x.feedback = x.back = 0.0f; x.source = MoveOff; x.move = 0.0f; x.sync = false;
        x.level = 0.0f; x.pan = 0.0f; x.delay = delayKnobFor (0.2);
    }
    p.stage[0].in = 1.0f; p.stage[0].level = kLevelUnity;
    p.breakdown = 0.0f; p.lag = 0.0f; p.mix = 1.0f;
    return p;
}

static Out run (Engine& e, const V& l, const V& r, int block = 512, const std::function<void (long)>& before = {})
{
    Out o; o.l.assign (l.size(), 0.0f); o.r.assign (l.size(), 0.0f);
    for (std::size_t i = 0; i < l.size(); i += (std::size_t) block)
    {
        if (before) before ((long) i);
        const int n = (int) std::min<std::size_t> ((std::size_t) block, l.size() - i);
        e.process (l.data() + i, r.data() + i, o.l.data() + i, o.r.data() + i, n);
    }
    return o;
}
static Out once (const Params& p, double sr, const V& in, int block = 512)
{
    Engine e; e.setParams (p); e.prepare (sr);
    return run (e, in, in, block);
}
static V sine (double sr, double seconds, double hz, float amp)
{
    V v ((std::size_t) (sr * seconds));
    for (std::size_t i = 0; i < v.size(); ++i) v[i] = amp * (float) std::sin (2.0 * kPi * hz * (double) i / sr);
    return v;
}
static V noise (double sr, double seconds, float amp, unsigned seed)
{
    V v ((std::size_t) (sr * seconds));
    std::mt19937 g (seed); std::uniform_real_distribution<float> u (-amp, amp);
    for (auto& x : v) x = u (g);
    return v;
}
static double rms (const V& v, std::size_t a = 0, std::size_t b = (std::size_t) -1)
{
    b = std::min (b, v.size());
    double s = 0.0;
    for (std::size_t i = a; i < b; ++i) s += (double) v[i] * v[i];
    return b > a ? std::sqrt (s / (double) (b - a)) : 0.0;
}
static double dB (double x) { return 20.0 * std::log10 (std::max (1.0e-12, x)); }
static double amplitudeAt (const V& v, std::size_t a, std::size_t b, double hz, double sr)
{
    b = std::min (b, v.size());
    double re = 0.0, im = 0.0, ws = 0.0;
    for (std::size_t i = a; i < b; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (2.0 * kPi * (double) (i - a) / (double) (b - a - 1));
        re += w * v[i] * std::cos (2.0 * kPi * hz * (double) i / sr);
        im += w * v[i] * std::sin (2.0 * kPi * hz * (double) i / sr);
        ws += w;
    }
    return 2.0 * std::sqrt (re * re + im * im) / ws;
}
static double peakOf (const Out& o)
{
    double m = 0.0;
    for (std::size_t i = 0; i < o.l.size(); ++i)
    {
        if (! std::isfinite (o.l[i]) || ! std::isfinite (o.r[i])) return 1.0e9;
        m = std::max (m, (double) std::max (std::fabs (o.l[i]), std::fabs (o.r[i])));
    }
    return m;
}
// Energy above "hz" (a click on a low tone shows up here).
static double highest (const V& v, double sr, double hz, std::size_t from)
{
    double worst = 0.0, x1[4] = {}, y1[4] = {};
    const double c = std::exp (-2.0 * kPi * hz / sr);
    for (std::size_t i = 0; i < v.size(); ++i)
    {
        double x = v[i];
        for (int k = 0; k < 4; ++k) { const double y = c * (y1[k] + x - x1[k]); x1[k] = x; y1[k] = y; x = y; }
        if (i >= from) worst = std::max (worst, std::fabs (x));
    }
    return worst;
}

// Test material for level matching, each at -18 dB RMS: pink noise, a drum loop and a bass line (120 bpm).
static V material (int which, double sr, double seconds)
{
    const long n = (long) (seconds * sr);
    V v ((std::size_t) n);
    std::mt19937 g (1234u + (unsigned) which);
    std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    double b[7] = {}, hx = 0.0, hy = 0.0, kick = 0.0, phase = 0.0;
    for (long i = 0; i < n; ++i)
    {
        const double t = (double) i / sr;
        double x = 0.0;
        if (which == 0)
        {
            const double w = u (g);
            b[0] = 0.99886 * b[0] + w * 0.0555179; b[1] = 0.99332 * b[1] + w * 0.0750759; b[2] = 0.96900 * b[2] + w * 0.1538520;
            b[3] = 0.86650 * b[3] + w * 0.3104856; b[4] = 0.55000 * b[4] + w * 0.5329522; b[5] = -0.7616 * b[5] - w * 0.0168980;
            const double p = b[0] + b[1] + b[2] + b[3] + b[4] + b[5] + b[6] + w * 0.5362;
            b[6] = w * 0.115926;
            hy = 0.9974 * (hy + p - hx); hx = p; x = hy;
        }
        else if (which == 1)
        {
            const double beat = std::fmod (t, 0.5), eighth = std::fmod (t, 0.25);
            const int no = (int) (t / 0.5) % 4;
            if (no == 0 || no == 2) { kick += (45.0 + 80.0 * std::exp (-beat / 0.03)) / sr; x += 0.9 * std::sin (2.0 * kPi * kick) * std::exp (-beat / 0.18); }
            else x += (0.45 * u (g) + 0.3 * std::sin (2.0 * kPi * 185.0 * beat)) * std::exp (-beat / 0.09);
            const double hat = u (g);
            hy = 0.95 * (hy + hat - hx); hx = hat;
            x += 0.25 * hy * std::exp (-eighth / 0.025);
        }
        else
        {
            static const int notes[8] = { 33, 33, 45, 40, 36, 36, 48, 43 };
            const double in = std::fmod (t, 0.25);
            phase += 440.0 * std::exp2 ((notes[(int) (t / 0.25) % 8] - 69) / 12.0) / sr; phase -= std::floor (phase);
            x = (2.0 * phase - 1.0) * std::exp (-in / 0.12) * std::min (1.0, in / 0.003);
        }
        v[(std::size_t) i] = (float) x;
    }
    const float k = (float) (std::pow (10.0, -18.0 / 20.0) / rms (v));
    for (auto& x : v) x *= k;
    return v;
}

// ------------------------------------------------------------------------------------------ 1. curves

static void testCurves()
{
    for (double s : { 0.03, 0.21, 0.64, 3.0 }) CHECK (std::fabs (delaySeconds (delayKnobFor (s)) - s) < 1.0e-5, "delay knob and time agree at %.3f s", s);
    for (int i = 0; i < kNumNotes; ++i)
    {
        CHECK (noteIndex (noteKnob (i)) == i, "note %d", i);
        const double t = delaySecondsUsed (noteKnob (i), true, 120.0);
        CHECK (std::fabs (t - kNoteBeats[i] * 0.5) < 1.0e-9, "%s at 120 bpm is %.4f s", kNoteNames[i], t);
    }
    CHECK (std::string (kNoteNames[noteIndexUsed (noteKnob (13), 60.0)]) == "1/2 D", "1 bar at 60 bpm (4 s) falls back to the longest that fits: 1/2 D (%s)", kNoteNames[noteIndexUsed (noteKnob (13), 60.0)]);
    CHECK (std::string (kNoteNames[noteIndexUsed (noteKnob (0), 300.0)]) == "1/16 T", "1/32 at 300 bpm (25 ms) moves up to 1/16 T (%s)", kNoteNames[noteIndexUsed (noteKnob (0), 300.0)]);
    const Params d;
    CHECK (std::string (kNoteNames[noteIndex (d.stage[0].delay)]) == "1/8" && std::string (kNoteNames[noteIndex (d.stage[1].delay)]) == "1/8 D"
           && std::fabs (delaySeconds (d.stage[2].delay) - 0.64) < 0.002, "first-load delays are the approved draft's (1/8, 1/8 D, 640 ms: %.4f)", delaySeconds (d.stage[2].delay));
    CHECK (std::fabs (levelDb (d.stage[2].level) + 1.5f) < 0.02f && std::fabs (lfoHz (d.lfoRate[0]) - 0.30f) < 0.002f && ! d.keepGoing && std::fabs (lagMs (d.lag) - 120.0f) < 0.5f,
           "first load: stage 3 at -1.5 dB, LFO 1 at 0.30 Hz, Lag 120 ms, Keep going off (%.3f dB, %.3f Hz)", levelDb (d.stage[2].level), lfoHz (d.lfoRate[0]));
    CHECK (dryGain (0.0f) == 1.0f && wetGain (0.0f) == 0.0f && dryGain (1.0f) == 0.0f && wetGain (1.0f) == 1.0f && dryGain (0.5f) == 1.0f && wetGain (0.5f) == 1.0f, "Mix");
    CHECK (std::fabs (levelDb (kLevelUnity)) < 1.0e-4f && std::fabs (levelDb (1.0f) - 12.0f) < 1.0e-3f && levelGain (0.0f) == 0.0f, "Level");
    CHECK (std::fabs (1.0 / (2.0 * kPi * 10.0e3 * 1.0e-9) - Chip::kToneHz) < 1.0 && std::fabs (1.0 / (2.0 * kPi * 1.0e3 * 10.0e-9) - Chip::kToneHz) < 1.0,
           "the tone filters are the schematic's: 10k with 1 nF before the chip, 1k with 10 nF after it");

    // largestGain, on tables whose answer is known: a stage alone, two stages in a ring, three in a ring, all the same
    auto gain = [] (std::initializer_list<float> v) { float m[3][3]; int k = 0; for (float x : v) { m[k / 3][k % 3] = x; ++k; } return largestGain (m); };
    CHECK (std::fabs (gain ({ 0.7f, 0, 0, 0, 0.2f, 0, 0, 0, 0 }) - 0.7f) < 0.01f, "one stage into itself");
    CHECK (std::fabs (gain ({ 0, 0.9f, 0, 0.4f, 0, 0, 0, 0, 0 }) - 0.6f) < 0.02f, "two stages into each other: %.3f", gain ({ 0, 0.9f, 0, 0.4f, 0, 0, 0, 0, 0 }));
    CHECK (std::fabs (gain ({ 0, 0, 0.8f, 0.8f, 0, 0, 0, 0.8f, 0 }) - 0.8f) < 0.01f, "three stages in a ring");
    CHECK (std::fabs (gain ({ 1, 1, 1, 1, 1, 1, 1, 1, 1 }) - 3.0f) < 0.01f && gain ({ 0, 0, 0, 0, 0, 0, 0, 0, 0 }) < 0.001f, "everything, and nothing");
}

// ------------------------------------------------------------------------------------------ 2. delay times, the chip's sound

// Where the sound comes back: the best match of what came out with what went in.
static double measureDelay (const V& in, const V& out, double sr, double expected, long late)
{
    const long d0 = (long) std::lround (expected * sr) + late, span = std::max<long> (24, (long) (0.004 * sr));
    double best = -1.0e9; long at = d0;
    auto score = [&] (long d) { double s = 0.0; for (std::size_t i = 0; i + (std::size_t) d < out.size(); ++i) if (in[i] != 0.0f) s += (double) in[i] * out[i + (std::size_t) d]; return s; };
    for (long d = d0 - span; d <= d0 + span; ++d) { const double s = score (d); if (s > best) { best = s; at = d; } }
    return (double) (at - late) / sr;
}
static V burst (double sr, double total, double length, double hz, float amp)
{
    V v ((std::size_t) (sr * total), 0.0f);
    const auto n = (std::size_t) (length * sr);
    for (std::size_t i = 0; i < n && i < v.size(); ++i) v[i] = amp * (float) (std::sin (2.0 * kPi * hz * (double) i / sr) * std::sin (kPi * (double) i / (double) n));
    return v;
}

static void testDelay()
{
    double worst = 0.0;
    for (double sr : { 44100.0, 48000.0, 96000.0, 192000.0 })
        for (double t : { 0.030, 0.1234567, 0.375, 1.3, 3.0 })
        {
            if (sr > 50000.0 && t > 0.5) continue;
            for (int s = 0; s < 3; ++s)
            {
                if (s > 0 && t != 0.375) continue;                                                          // (all three stages at one time)
                auto p = plain(); p.stage[0].in = p.stage[0].level = 0.0f; p.stage[s].in = 1.0f; p.stage[s].level = kLevelUnity;
                p.stage[s].delay = delayKnobFor (t);
                V in = noise (sr, t + 0.1, 0.0f, 1); { std::mt19937 g (3); std::uniform_real_distribution<float> u (-0.2f, 0.2f); float a = 0.0f, b = 0.0f; for (std::size_t i = 0; i < (std::size_t) (0.03 * sr); ++i) { a += 0.3f * (u (g) - a); b += 0.3f * (a - b); in[i] = b; } }
                Engine e; e.setParams (p); e.prepare (sr);
                const auto o = run (e, in, in);
                worst = std::max (worst, std::fabs (measureDelay (in, o.l, sr, t, e.latencySamples()) - t));
            }
        }
    CHECK (worst < 0.0002, "delay times are right from 30 ms to 3 s, every stage (worst %.3f ms off)", worst * 1000.0);
    std::printf ("delay times: 30 ms to 3 s at 44.1 to 192 kHz, worst %.3f ms off\n", worst * 1000.0);
    worst = 0.0;
    for (double bpm : { 71.3, 97.0, 120.0, 174.0 })
        for (int note : { 5, 7, 8 })
        {
            auto p = plain(); p.stage[0].sync = true; p.stage[0].delay = noteKnob (note);
            const double t = kNoteBeats[note] * 60.0 / bpm;
            Engine e; e.setParams (p); e.prepare (48000.0); e.setTransport (bpm, true, 0.0); e.reset();
            const V in = burst (48000.0, t + 0.1, 0.02, 1000.0, 0.3f);
            const auto o = run (e, in, in);
            worst = std::max (worst, std::fabs (measureDelay (in, o.l, 48000.0, t, e.latencySamples()) - t));
        }
    CHECK (worst < 0.0002, "synced delays follow the tempo at 71.3 to 174 bpm (worst %.3f ms off)", worst * 1000.0);

    // A changing delay bends the pitch, up when it gets shorter and down when it gets longer.
    {
        auto p = plain(); p.lag = 0.6f; p.stage[0].delay = delayKnobFor (0.4);
        Engine e; e.setParams (p); e.prepare (48000.0);
        const V in = sine (48000.0, 6.0, 200.0, 0.2f);
        const auto o = run (e, in, in, 64, [&] (long i) { p.stage[0].delay = delayKnobFor (i < 96000 ? 0.4 : (i < 192000 ? 0.3 : 0.5)); e.setParams (p); });
        V low = o.l; for (int k = 0; k < 3; ++k) { float z = 0.0f; for (auto& x : low) { z += 0.06f * (x - z); x = z; } }
        auto crossings = [&] (std::size_t a, std::size_t b) { int n = 0; for (std::size_t i = a + 1; i < b; ++i) if (low[i - 1] < 0.0f && low[i] >= 0.0f) ++n; return (double) n / ((double) (b - a) / 48000.0); };
        const double still = crossings (48000, 96000), shorter = crossings (96000, 105600), longer = crossings (192000, 211200);
        CHECK (std::fabs (still - 200.0) < 3.0 && shorter > 215.0 && longer < 190.0, "pitch while the delay stands still, shortens, lengthens: %.0f, %.0f, %.0f Hz", still, shorter, longer);
    }
    // The chip with Breakdown at 0: as loud as what goes in, clean enough to use, grainier as the delay gets longer.
    double grain[4]; int n = 0;
    for (double t : { 0.05, 0.3, 0.8, 3.0 })
    {
        auto p = plain(); p.stage[0].delay = delayKnobFor (t);
        const V in = sine (48000.0, t + 1.5, 500.0, 0.2f);
        const auto o = once (p, 48000.0, in);
        const auto from = (std::size_t) ((t + 0.4) * 48000.0);
        const double tone = amplitudeAt (o.l, from, o.l.size(), 500.0, 48000.0), all = rms (o.l, from);
        grain[n++] = 10.0 * std::log10 (std::max (1.0e-9, all * all / (0.5 * tone * tone) - 1.0));
        CHECK (std::fabs (dB (all / (0.2 / 1.41421356))) < 2.0, "a %.2f s delay is as loud as its input (%.2f dB)", t, dB (all / (0.2 / 1.41421356)));
    }
    CHECK (grain[0] < -18.0 && grain[1] < -18.0 && grain[2] < -15.0 && grain[3] > grain[1] + 4.0, "clean enough to use, and rougher when long: %.1f, %.1f, %.1f, %.1f dB", grain[0], grain[1], grain[2], grain[3]);
    std::printf ("chip: grain at 50 ms, 0.3 s, 0.8 s, 3 s: %.1f, %.1f, %.1f, %.1f dB below the sound\n", grain[0], grain[1], grain[2], grain[3]);
}

// ------------------------------------------------------------------------------------------ 3. every path, on its own

// What LoopTone does to a tone that goes round.
static double toneGain (double hz)
{
    const double a = hz / LoopTone::kLowCutHz, hp = a * a / (1.0 + a * a), b = hz / LoopTone::kShelfHz;      // two high-passes
    const double re = 1.0 - LoopTone::kShelf / (1.0 + b * b), im = LoopTone::kShelf * b / (1.0 + b * b);
    return hp * std::sqrt (re * re + im * im);
}

static void testPaths()
{
    const double sr = 48000.0, hz = 1500.0;
    const double t[3] = { 0.11, 0.17, 0.23 };
    const V in = burst (sr, 0.62, 0.05, hz, 0.3f);
    double worst = 0.0; int wrongPlace = 0, leaks = 0, tried = 0;
    // Into stage "from", one path open, listening to every stage in turn: the sound comes out where that path leads, and nowhere else.
    for (int kind = 0; kind < 3; ++kind)                                                                    // Link, Feedback, Back
        for (int from = 0; from < 3; ++from)
            for (float amount : { 0.5f, 1.0f })
            {
                const int to = kind == 0 ? stageAfter (from) : (kind == 1 ? from : stageBefore (from));
                for (int ear = 0; ear < 3; ++ear)
                {
                    auto p = plain(); p.stage[0].in = 0.0f; p.stage[0].level = 0.0f;
                    for (int s = 0; s < 3; ++s) p.stage[s].delay = delayKnobFor (t[s]);
                    p.stage[from].in = 1.0f; p.stage[ear].level = kLevelUnity;
                    if (kind == 0) p.stage[to].link = amount; else if (kind == 1) p.stage[from].feedback = amount; else p.stage[from].back = amount;
                    const auto o = once (p, sr, in);
                    auto at = [&] (double when) { const auto a = (std::size_t) ((when + 0.002) * sr); return amplitudeAt (o.l, a, a + (std::size_t) (0.05 * sr), hz, sr); };
                    const double direct = t[from], second = t[from] + t[to];
                    ++tried;
                    if (ear == from && at (direct) < 0.1) ++wrongPlace;
                    if (ear != from && at (direct) > 0.01) ++leaks;
                    if (ear == to)
                    {
                        Params q = plain(); q.stage[0].delay = delayKnobFor (0.11);
                        static const double ref = [&] { const auto r = once (q, sr, in); const auto a = (std::size_t) (0.112 * sr); return amplitudeAt (r.l, a, a + (std::size_t) (0.05 * sr), hz, sr); }();
                        worst = std::max (worst, std::fabs (dB (at (second) / (ref * amount * toneGain (hz)))));
                    }
                    else if (at (second) > 0.01) ++leaks;
                }
            }
    CHECK (worst < 1.0, "Link, Feedback and Back carry as much as their knobs say (worst %.2f dB off)", worst);
    CHECK (wrongPlace == 0 && leaks == 0, "every path leads where the schematic says and nowhere else (%d missing, %d leaks in %d)", wrongPlace, leaks, tried);
    std::printf ("paths: all 9 (3 links, 3 into themselves, 3 back) lead where the schematic says, %.2f dB off at worst\n", worst);

    // Cut loose: only the link goes; Feedback and Back stay.
    {
        auto p = plain(); for (int s = 0; s < 3; ++s) p.stage[s].delay = delayKnobFor (t[s]);
        p.stage[1].link = 1.0f; p.stage[1].linked = false; p.stage[1].level = kLevelUnity; p.stage[0].level = 0.0f;
        {
            const auto o = once (p, sr, in);
            const auto a = (std::size_t) ((t[0] + t[1] + 0.002) * sr);
            CHECK (dB (amplitudeAt (o.l, a, a + 2400, hz, sr)) < -65.0 && dB (rms (o.l)) < -48.0, "stage 2 cut loose hears nothing of stage 1 (%.0f dB; its own grain %.0f dB)", dB (amplitudeAt (o.l, a, a + 2400, hz, sr)), dB (rms (o.l)));
        }
        p.stage[1].in = 1.0f; p.stage[1].back = 1.0f; p.stage[1].feedback = 0.8f; p.stage[0].in = 0.0f; p.stage[0].level = kLevelUnity; p.stage[1].level = 0.0f;
        const auto o = once (p, sr, in);
        const auto a = (std::size_t) ((t[1] + t[0] + 0.002) * sr);
        CHECK (amplitudeAt (o.l, a, a + 2400, hz, sr) > 0.1, "but its Back still reaches stage 1, as on the module");
    }
    // Three separate delays: cut loose, nothing back, the same track in all: each its own echo, none of the others'.
    {
        auto p = plain(); for (int s = 0; s < 3; ++s) { p.stage[s].delay = delayKnobFor (t[s]); p.stage[s].linked = false; p.stage[s].link = 1.0f; p.stage[s].in = 1.0f; p.stage[s].level = kLevelUnity; }
        const auto o = once (p, sr, in);
        int right = 0; for (double x : { t[0], t[1], t[2] }) { const auto a = (std::size_t) ((x + 0.002) * sr); if (amplitudeAt (o.l, a, a + 2400, hz, sr) > 0.15) ++right; }
        CHECK (right == 3 && dB (rms (o.l, (std::size_t) (0.34 * sr))) < -44.0, "all three cut loose: three separate delays (%d echoes, then %.0f dB)", right, dB (rms (o.l, (std::size_t) (0.34 * sr))));
    }
    // Feed: Sum gives every stage both sides; Split gives left, both, right
    for (int feed : { FeedSum, FeedSplit })
    {
        double got[3][2];
        for (int s = 0; s < 3; ++s)
            for (int side = 0; side < 2; ++side)
            {
                auto p = plain(); p.feed = feed; p.stage[0].in = p.stage[0].level = 0.0f; p.stage[s].in = 1.0f; p.stage[s].level = kLevelUnity;
                Engine e; e.setParams (p); e.prepare (sr);
                const V a = sine (sr, 1.0, 600.0, 0.2f), z (a.size(), 0.0f);
                const auto o = run (e, side == 0 ? a : z, side == 0 ? z : a);
                got[s][side] = amplitudeAt (o.l, 24000, 48000, 600.0, sr) / 0.2;
            }
        auto near = [] (double a, double b) { return std::fabs (a - b) < 0.05; };
        if (feed == FeedSum) CHECK (near (got[0][0], 0.5) && near (got[0][1], 0.5) && near (got[2][0], 0.5) && near (got[1][1], 0.5), "Sum: every stage gets left + right");
        else CHECK (near (got[0][0], 1.0) && near (got[0][1], 0.0) && near (got[1][0], 0.5) && near (got[1][1], 0.5) && near (got[2][0], 0.0) && near (got[2][1], 1.0), "Split: left, both, right");
    }
    // Mix 0: the dry sound, untouched and lined up, at every rate. Pan, Level.
    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        Params p; p.mix = 0.0f;
        Engine e; e.setParams (p); e.prepare (rate);
        const V l = sine (rate, 0.3, 440.0, 0.5f), r = sine (rate, 0.3, 300.0, 0.4f);
        const auto o = run (e, l, r);
        const auto late = (std::size_t) e.latencySamples();
        double off = 0.0;
        for (std::size_t i = 4000; i < l.size(); ++i) off = std::max (off, (double) std::max (std::fabs (o.l[i] - l[i - late]), std::fabs (o.r[i] - r[i - late])));
        CHECK (off < 0.0005, "Mix 0 is the dry sound at %.0f Hz, %d samples late (off by %.6f)", rate, (int) late, off);
    }
    {
        auto p = plain(); p.stage[0].pan = -1.0f;
        const V a = sine (sr, 1.0, 600.0, 0.1f);
        auto o = once (p, sr, a);
        CHECK (rms (o.r, 24000) < 1.0e-4 && rms (o.l, 24000) > 0.05, "Pan left is left only");
        p.stage[0].pan = 0.0f; const double mid = rms (once (p, sr, a).l, 24000);
        p.stage[0].level = levelKnobFor (-6.0f); CHECK (std::fabs (dB (rms (once (p, sr, a).l, 24000) / mid) + 6.0) < 0.1, "Level -6 dB");
    }
}

// ------------------------------------------------------------------------------------------ 4. tails, keep going, loudness

static Params anything (std::mt19937& g, bool keep)
{
    std::uniform_real_distribution<float> u (0.0f, 1.0f);
    Params p; p.mix = 1.0f; p.keepGoing = keep; p.breakdown = u (g); p.lag = u (g); p.feed = u (g) > 0.5f ? 1 : 0;
    for (int k = 0; k < 2; ++k) { p.lfoRate[k] = u (g); p.lfoShape[k] = std::min (kNumShapes - 1, (int) (u (g) * kNumShapes)); p.lfoSync[k] = false; }
    for (auto& x : p.stage)
    {
        x.linked = u (g) > 0.15f; x.in = u (g); x.delay = u (g); x.sync = false; x.source = std::min (kNumMoveSources - 1, (int) (u (g) * kNumMoveSources)); x.move = 2.0f * u (g) - 1.0f;
        x.link = u (g) > 0.5f ? kReturnMax : kReturnMax * u (g); x.feedback = kReturnMax * u (g); x.back = kReturnMax * u (g); x.level = kLevelUnity; x.pan = 2.0f * u (g) - 1.0f;
    }
    return p;
}

static void testTails()
{
    const double sr = 48000.0;
    // Keep going off: each kind of return turned up from nothing to full. The tail gets longer, and always ends.
    const V hit = [&] { V v = material (1, sr, 40.0); std::fill (v.begin() + 48000 * 2, v.end(), 0.0f); return v; }();
    const char* names[] = { "Feedback", "Link (the ring of three)", "Back", "everything" };
    for (int kind = 0; kind < 4; ++kind)
    {
        double lasts[4]; int n = 0;
        for (float v : { 0.1f, 0.5f, 0.8f, 1.2f })
        {
            auto p = plain(); const double t[3] = { 0.21, 0.33, 0.47 };
            for (int s = 0; s < 3; ++s)
            {
                auto& x = p.stage[s]; x.delay = delayKnobFor (t[s]); x.level = kLevelUnity;
                if (kind == 0) x.feedback = v;
                if (kind == 1 || kind == 3) x.link = v;
                if (kind == 2) { x.link = s > 0 ? 0.5f : 0.0f; x.back = v; }
                if (kind == 3) x.feedback = x.back = v;
            }
            const auto o = once (p, sr, hit);
            lasts[n] = 0.0;
            for (std::size_t i = 48000 * 2; i + 4800 <= o.l.size(); i += 4800) if (dB (rms (o.l, i, i + 4800)) > -58.0) lasts[n] = (double) (i + 4800) / sr - 2.0;
            CHECK (dB (rms (o.l, 48000 * 38)) < -100.0, "%s at %.0f%%: silent 36 s after the sound stops (%.0f dB)", names[kind], v * 100.0f, dB (rms (o.l, 48000 * 38)));
            ++n;
        }
        CHECK (lasts[1] >= lasts[0] && lasts[2] >= lasts[1] && lasts[3] > 2.0 && lasts[0] < 3.0, "%s at 10, 50, 80, 120%%: the tail lasts %.1f, %.1f, %.1f, %.1f s", names[kind], lasts[0], lasts[1], lasts[2], lasts[3]);
        std::printf ("tails, Keep going off, %s at 10, 50, 80, 120%%: %.1f, %.1f, %.1f, %.1f s\n", names[kind], lasts[0], lasts[1], lasts[2], lasts[3]);
    }
    // Any settings at all: a minute after the track stops it is silent.
    {
        std::mt19937 g (99); int alive = 0; double loudest = 0.0; const int N = 16;
        for (int n = 0; n < N; ++n)
        {
            const auto p = anything (g, false);
            Engine e; e.setParams (p); e.prepare (sr);
            const V in = noise (sr, 2.0, 0.8f, (unsigned) n), z (48000, 0.0f);
            loudest = std::max (loudest, peakOf (run (e, in, in)));
            Out o; for (int s = 0; s < 66; ++s) { o = run (e, z, z); loudest = std::max (loudest, peakOf (o)); }
            if (dB (rms (o.l) + rms (o.r)) > -90.0) ++alive;
        }
        CHECK (alive == 0 && loudest < 1.0, "%d random settings, Keep going off: %d still sound 66 s after the track stops (highest peak %.3f)", N, alive, loudest);
        std::printf ("tails: %d random settings, Keep going off, all silent 66 s after the track stops\n", N);
    }
    // Keep going: starts by itself from silence, stays at a safe loudness, and dies away when it is switched off.
    {
        double least = 0.0, most = -200.0; int started = 0, ended = 0, n = 0;
        for (float v : { 0.6f, 0.8f, 1.2f })
            for (float b : { 0.0f, 0.5f, 1.0f })
            {
                auto p = plain(); p.keepGoing = true; p.breakdown = b; const double t[3] = { 0.09, 0.16, 0.27 };
                for (int s = 0; s < 3; ++s) { auto& x = p.stage[s]; x.delay = delayKnobFor (t[s]); x.link = x.feedback = x.back = v; x.level = kLevelUnity; }
                Engine e; e.setParams (p); e.prepare (sr);
                const V z (48000 * 4, 0.0f);
                run (e, z, z); run (e, z, z);
                const auto o = run (e, z, z); const double l = dB (rms (o.l));
                if (l > -30.0) ++started;
                least = std::min (least, l); most = std::max (most, l); ++n;
                p.keepGoing = false; e.setParams (p);
                Out q; for (int k = 0; k < 10; ++k) q = run (e, z, z);
                if (dB (rms (q.l)) < -100.0) ++ended;
            }
        CHECK (started == n && most < -12.0, "Keep going on, nothing in: starts by itself in %d of %d settings, %.1f to %.1f dB RMS", started, n, least, most);
        CHECK (ended == n, "Keep going switched off: silent within 50 s in %d of %d", ended, n);
        std::printf ("keep going: from silence %.1f to %.1f dB RMS, never louder; silent again after switching off\n", least, most);
    }
    // First load, nothing in: nothing out.
    CHECK (dB (rms (once (Params(), sr, V (48000 * 8, 0.0f)).l, 48000 * 6)) < -100.0, "first load with silence in is silent");

    // Two minutes of loud noise with everything at full: always below full scale, never stuck, never broken numbers.
    for (bool keep : { false, true })
    {
        Params p; p.mix = 0.7f; p.out = 1.0f; p.breakdown = 1.0f; p.keepGoing = keep;
        for (auto& x : p.stage) { x.in = 1.0f; x.link = x.feedback = x.back = kReturnMax; x.level = 1.0f; x.source = MoveLfo2; x.move = 1.0f; }
        Engine e; e.setParams (p); e.prepare (sr);
        double mx = 0.0; std::mt19937 g (5); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
        for (int s = 0; s < 120; ++s) { V in (48000); for (auto& x : in) x = u (g); mx = std::max (mx, peakOf (run (e, in, in))); }
        CHECK (mx < 1.0, "two minutes of full-scale noise, everything at full, Keep going %s: peak %.3f of full scale", keep ? "on" : "off", mx);
        std::printf ("safety: 2 min of full-scale noise, all at full, Keep going %s: peak %.3f\n", keep ? "on" : "off", mx);
    }
    // One bad number from a plugin earlier in the chain must not stay in the loop.
    {
        Params p; p.keepGoing = true; Engine e; e.setParams (p); e.prepare (sr);
        V in = noise (sr, 1.0, 0.3f, 4); in[1000] = std::nanf (""); in[2000] = INFINITY; in[3000] = 1.0e30f;
        const auto o = run (e, in, in);
        CHECK (peakOf (o) < 1.0, "bad numbers in the input do no harm");
    }
}

// ------------------------------------------------------------------------------------------ 5. breakdowns, repeatability

static void testBreakdown()
{
    const double sr = 48000.0;
    double wrong[5]; std::uint64_t events[5]; double longest = 0.0; int k = 0; bool seen[5] = {};
    V clean;
    for (float b : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        auto p = plain(); p.stage[0].delay = delayKnobFor (0.6); p.breakdown = b;
        const V in = sine (sr, 60.0, 500.0, 0.2f);
        Engine e; e.setParams (p); e.prepare (sr);
        const auto o = run (e, in, in, 512, [&] (long) { seen[e.eventNow (0)] = true; });
        if (k == 0) clean = o.l;
        events[k] = e.troubles (0);
        int odd = 0, all = 0; double quietFor = 0.0;
        for (std::size_t i = 48000; i + 960 < o.l.size(); i += 960)
        {
            const double a = amplitudeAt (o.l, i, i + 960, 500.0, sr), whole = rms (o.l, i, i + 960) * 1.41421356, ref = amplitudeAt (clean, i, i + 960, 500.0, sr);
            ++all; if (std::fabs (dB (a / ref)) > 1.5 || whole > 1.25 * a) ++odd;
            if (whole < 0.1 * ref) { quietFor += 0.02; longest = std::max (longest, quietFor); } else quietFor = 0.0;
        }
        wrong[k++] = 100.0 * odd / all;
    }
    CHECK (events[0] == 0 && wrong[0] < 2.0, "Breakdown 0: nothing goes wrong (%.1f%%)", wrong[0]);
    CHECK (wrong[1] > wrong[0] + 1.0 && wrong[2] > wrong[1] && wrong[3] > wrong[2] && wrong[4] > wrong[3] && wrong[4] > 28.0,
           "Breakdown 0, 25, 50, 75, 100%%: %.0f, %.0f, %.0f, %.0f, %.0f%% of the time disturbed", wrong[0], wrong[1], wrong[2], wrong[3], wrong[4]);
    CHECK (longest < 1.6, "it always recovers: the longest silence at any Breakdown is %.2f s", longest);
    CHECK (seen[Chip::Slip] && seen[Chip::Stall] && seen[Chip::Zipper] && seen[Chip::Stutter], "slips, stalls, zippers and stutters all happen, and the panel is told");
    // and more goes wrong with a longer delay
    std::uint64_t at[2]; int j = 0;
    for (double t : { 0.1, 2.5 }) { auto p = plain(); p.stage[0].delay = delayKnobFor (t); p.breakdown = 0.5f; Engine e; e.setParams (p); e.prepare (sr); const V in = sine (sr, 40.0, 300.0, 0.2f); run (e, in, in); at[j++] = e.troubles (0); }
    CHECK (at[1] > 2 * at[0], "a longer delay breaks down more often (%d and %d in 40 s)", (int) at[0], (int) at[1]);
    std::printf ("breakdown 0, 25, 50, 75, 100%%: %.0f, %.0f, %.0f, %.0f, %.0f%% of the time disturbed; %d, %d, %d, %d breakdowns a minute; longest silence %.2f s\n",
                 wrong[0], wrong[1], wrong[2], wrong[3], wrong[4], (int) events[1], (int) events[2], (int) events[3], (int) events[4], longest);
}

static void testRepeatable()
{
    // The same settings on the same audio give the same result: with everything random going on, bounced twice.
    const double sr = 48000.0;
    const V in = material (1, sr, 6.0), z (48000 * 12, 0.0f);
    std::mt19937 g (12);
    int same = 0, tries = 0;
    for (int n = 0; n < 6; ++n)
    {
        auto p = anything (g, n % 2 == 1); p.breakdown = 1.0f; p.lfoSync[1] = true;
        Engine a, b; Out x, y;
        for (Engine* e : { &a, &b })
        {
            e->setParams (p); e->prepare (sr);
            if (e == &b) { run (*e, z, z); run (*e, in, in); }                                              // (this one was in use before)
            e->reset();                                                                                     // what a host does before a bounce
            e->setTransport (110.0, true, 0.0);
            (e == &a ? x : y) = run (*e, in, in);
        }
        ++tries; if (x.l == y.l && x.r == y.r) ++same;
    }
    CHECK (same == tries, "bounced twice, sample for sample the same (%d of %d)", same, tries);
    // And without a reset: Stop, wait until the tail is gone, Play again from the same place.
    same = 0;
    for (int n = 0; n < 4; ++n)
    {
        auto p = anything (g, false); p.breakdown = 1.0f;
        for (auto& s : p.stage) { s.delay = std::min (s.delay, 0.5f); s.feedback *= 0.3f; s.back *= 0.3f; s.link = 0.4f; }
        Engine e; e.setParams (p); e.prepare (sr);
        Out x[2];
        for (auto& o : x) { e.setTransport (110.0, false, 0.0); run (e, z, z); run (e, z, z); e.setTransport (110.0, true, 0.0); o = run (e, in, in); }
        double off = 0.0; for (std::size_t i = 0; i < in.size(); ++i) off = std::max (off, (double) std::fabs (x[0].l[i] - x[1].l[i]));
        if (off < 1.0e-4) ++same; else std::printf ("  pass %d differs by %.5f\n", n, off);
    }
    CHECK (same == 4, "played twice from the same place, the same again (%d of 4)", same);
    if (same == 4) std::printf ("repeatable: bounces identical sample for sample; Stop and Play again the same too\n");
}

// ------------------------------------------------------------------------------------------ 6. movement

static void testMovement()
{
    const double sr = 48000.0;
    for (int s = 0; s < kNumShapes; ++s)
    {
        double lo = 9.0, hi = -9.0;
        for (int i = 0; i < 40000; ++i) { const double v = Engine::lfoValue (s, i * 0.005, 0); lo = std::min (lo, v); hi = std::max (hi, v); }
        CHECK (lo >= -1.0 && hi <= 1.0 && lo < -0.9 && hi > 0.9, "LFO shape %d covers -1 to 1 (%.2f to %.2f)", s, lo, hi);
    }
    {
        // the three delay times follow LFO 1, a third of a turn apart
        Params p = plain();
        for (auto& x : p.stage) { x.source = MoveLfo1; x.move = 0.5f; x.delay = delayKnobFor (0.3); }
        p.lfoRate[0] = lfoKnobFor (1.0f); p.lfoSpread[0] = 1.0f; p.lfoShape[0] = ShapeSine; p.lfoSync[0] = false;
        Engine e; e.setParams (p); e.prepare (sr);
        V z (64, 0.0f), a (64), b (64); std::vector<double> f[3];
        for (int i = 0; i < 1500; ++i) { e.process (z.data(), z.data(), a.data(), b.data(), 64); for (int k = 0; k < 3; ++k) f[k].push_back (std::log2 (e.delayNow (k))); }
        double at[3] = {}, lo = 99.0, hi = -99.0;
        for (int k = 0; k < 3; ++k)
        {
            double re = 0.0, im = 0.0;
            for (std::size_t i = 0; i < f[k].size(); ++i) { const double w = 2.0 * kPi * (double) i * 64.0 / sr; re += f[k][i] * std::sin (w); im += f[k][i] * std::cos (w); }
            at[k] = std::atan2 (im, re) * 180.0 / kPi;
            for (double x : f[k]) { lo = std::min (lo, x); hi = std::max (hi, x); }
        }
        auto apart = [] (double x) { while (x < 0.0) x += 360.0; while (x >= 360.0) x -= 360.0; return x; };
        CHECK (std::fabs (apart (at[0] - at[1]) - 120.0) < 3.0 && std::fabs (apart (at[1] - at[2]) - 120.0) < 3.0, "Spread 120 degrees: the stages are %.0f and %.0f apart", apart (at[0] - at[1]), apart (at[1] - at[2]));
        CHECK (std::fabs ((hi - lo) - 2.0) < 0.2, "Move 50%% swings the delay by 1 octave each way (%.2f in all)", hi - lo);
    }
    {
        // a synced LFO follows the song: the same bar always gives the same value, also from a different start
        auto valueAt = [&] (double startPpq, double wantPpq)
        {
            Params p = plain(); p.lfoShape[0] = ShapeRandomSmooth; p.lfoSync[0] = true; p.lfoRate[0] = divisionKnob (3);
            Engine e; e.setParams (p); e.prepare (sr);
            V z (256, 0.0f), a (256), b (256); double ppq = startPpq;
            while (ppq < wantPpq) { e.setTransport (120.0, true, ppq); e.process (z.data(), z.data(), a.data(), b.data(), 256); ppq += 256.0 / sr * 2.0; }
            return (double) e.lfoNow (0);
        };
        const double a = valueAt (0.0, 33.0), b = valueAt (28.0, 33.0);
        CHECK (std::fabs (a - b) < 0.03, "a synced random LFO gives the same at the same place in the song (%.3f, %.3f)", a, b);
    }
    {
        // Follower: to the minus side a loud sound shortens the delay. Lag: shorter quickly, longer slowly.
        Params p = plain(); p.stage[0].source = MoveFollow; p.stage[0].move = -0.75f; p.stage[0].delay = delayKnobFor (0.6); p.followSpeed = 0.0f; p.lag = 0.5f;
        Engine e; e.setParams (p); e.prepare (sr);
        V in (96000, 0.0f); for (int i = 24000; i < 60000; ++i) in[(std::size_t) i] = 0.9f * (float) std::sin (2.0 * kPi * 300.0 * i / sr);
        std::vector<double> f; V a (48), b (48);
        for (std::size_t i = 0; i + 48 <= in.size(); i += 48) { e.process (in.data() + i, in.data() + i, a.data(), b.data(), 48); f.push_back (-std::log2 (e.delayNow (0))); }
        const double low = f[480], high = f[1240];
        int up = 0, down = 0;
        for (int i = 500; i < 1250 && f[(std::size_t) i] < low + 0.63 * (high - low); ++i) ++up;
        for (int i = 1250; i < 1999 && f[(std::size_t) i] > high - 0.63 * (high - low); ++i) ++down;
        CHECK (high - low > 1.2, "Follower: a loud sound shortens the delay by %.1f octaves", high - low);
        CHECK (up < 60 && down > 90 && down < 170, "Lag at 12:00: shorter in %d ms, longer in %d ms", up, down);
        std::printf ("lag at 12:00: %d ms shorter, %d ms longer\n", up, down);
    }
    {
        // Stage before: stage 2's delay moves while stage 1 is sounding, and goes back
        Params p = plain(); p.stage[0].delay = delayKnobFor (0.05); p.stage[1].source = MoveStage; p.stage[1].move = 1.0f; p.stage[1].delay = delayKnobFor (0.2); p.lag = 0.2f;
        Engine e; e.setParams (p); e.prepare (sr);
        const V loud = sine (sr, 1.0, 300.0, 0.5f), z (96000, 0.0f);
        const double before = e.delayNow (1); run (e, loud, loud); const double during = e.delayNow (1); run (e, z, z); const double after = e.delayNow (1);
        CHECK (std::fabs (before - 0.2) < 0.002 && during > 0.4 && std::fabs (after - 0.2) < 0.01, "Move from the stage before: %.0f ms, %.0f ms while it sounds, %.0f ms after", before * 1000, during * 1000, after * 1000);
    }
}

// ------------------------------------------------------------------------------------------ 7. smoothness, automation, rates

static void testSmooth()
{
    const double sr = 48000.0;
    // Every switch and knob thrown while a low tone plays: nothing sharper than the chip's own grain.
    auto base = [] { auto p = plain(); p.mix = 0.5f; p.lag = 0.3f; const double t[3] = { 0.12, 0.17, 0.21 };
                     for (int s = 0; s < 3; ++s) { auto& x = p.stage[s]; x.delay = delayKnobFor (t[s]); x.in = 0.6f; x.link = 0.3f; x.feedback = 0.2f; x.back = 0.1f; x.level = levelKnobFor (-9.0f); } return p; };
    const V in = sine (sr, 6.0, 110.0, 0.15f);
    struct Move { const char* name; std::function<void (Params&, bool)> fn; };
    const std::vector<Move> moves = {
        { "nothing", [] (Params&, bool) {} },
        { "Linked", [] (Params& p, bool b) { p.stage[1].linked = b; } },
        { "In", [] (Params& p, bool b) { p.stage[0].in = b ? 0.0f : 1.0f; } },
        { "Link", [] (Params& p, bool b) { p.stage[1].link = b ? 0.0f : 0.8f; } },
        { "Delay", [] (Params& p, bool b) { p.stage[0].delay = delayKnobFor (b ? 0.12 : 0.15); } },
        { "Move source", [] (Params& p, bool b) { p.stage[0].move = 0.1f; p.stage[0].source = b ? MoveLfo1 : MoveOff; } },
        { "Feedback", [] (Params& p, bool b) { p.stage[0].feedback = b ? 0.7f : 0.0f; } },
        { "Back", [] (Params& p, bool b) { p.stage[1].back = b ? 0.7f : 0.0f; } },
        { "everything up to its limit", [] (Params& p, bool b) { for (auto& x : p.stage) x.feedback = x.back = b ? 0.9f : 0.1f; } },
        { "Level", [] (Params& p, bool b) { p.stage[0].level = b ? 0.0f : 0.6f; } },
        { "Pan", [] (Params& p, bool b) { p.stage[0].pan = b ? -1.0f : 1.0f; } },
        { "Feed", [] (Params& p, bool b) { p.feed = b ? FeedSplit : FeedSum; } },
        { "Keep going", [] (Params& p, bool b) { p.keepGoing = b; } },
        { "Mix", [] (Params& p, bool b) { p.mix = b ? 0.0f : 1.0f; } },
        { "Out", [] (Params& p, bool b) { p.out = b ? 0.2f : kLevelUnity; } },
    };
    double grain = 0.0;
    for (const auto& m : moves)
    {
        auto p = base();
        Engine e; e.setParams (p); e.prepare (sr);
        const auto o = run (e, in, in, 256, [&] (long i) { m.fn (p, (i / 12032) % 2 != 0); e.setParams (p); });
        const double c = highest (o.l, sr, 6000.0, 24000);
        if (grain == 0.0) { grain = c; CHECK (grain < 0.01, "the chip's own grain (%.5f)", grain); std::printf ("clicks: the chips' own grain peaks at %.5f", grain); continue; }
        CHECK (c < 2.0 * grain + 0.0015, "%s thrown back and forth: no clicks (%.5f, the grain alone %.5f)", m.name, c, grain);
        std::printf ("%s %s %.5f", &m == &moves[1] ? "; thrown:" : ",", m.name, c);
    }
    std::printf ("\n");
    // The same sound whatever the block size
    {
        Params p; const V n = noise (sr, 3.0, 0.3f, 9);
        const auto a = once (p, sr, n, 512), b = once (p, sr, n, 37), c = once (p, sr, n, 1);
        double off = 0.0;
        for (std::size_t i = 0; i < n.size(); ++i) off = std::max (off, (double) std::max (std::fabs (a.l[i] - b.l[i]), std::fabs (a.r[i] - c.r[i])));
        CHECK (off < 1.0e-6, "the same sound at block sizes 512, 37 and 1 (off by %.7f)", off);
    }
    // Everything automated at random, every rate
    for (double rate : { 22050.0, 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    {
        std::mt19937 g ((unsigned) rate); std::uniform_real_distribution<float> u (0.0f, 1.0f);
        Params p; Engine e; e.setParams (p); e.prepare (rate);
        const auto o = run (e, noise (rate, 12.0, 0.9f, 4), noise (rate, 12.0, 0.9f, 5), 200, [&] (long)
        {
            auto pick = [&] (int n) { return std::min (n - 1, (int) (u (g) * (float) n)); };
            auto& x = p.stage[pick (3)];
            switch (pick (21))
            {
                case 0: x.linked = u (g) > 0.3f; break;   case 1: x.in = u (g); break;              case 2: x.link = kReturnMax * u (g); break;
                case 3: x.delay = u (g); break;           case 4: x.source = pick (kNumMoveSources); break; case 5: x.move = 2.0f * u (g) - 1.0f; break;
                case 6: x.sync = u (g) > 0.5f; break;     case 7: x.feedback = kReturnMax * u (g); break; case 8: x.back = kReturnMax * u (g); break;
                case 9: x.level = u (g); break;           case 10: x.pan = 2.0f * u (g) - 1.0f; break; case 11: p.feed = pick (2); break;
                case 12: p.keepGoing = u (g) > 0.5f; break; case 13: p.breakdown = u (g); break;    case 14: p.lag = u (g); break;
                case 15: p.lfoRate[pick (2)] = u (g); break; case 16: p.lfoShape[pick (2)] = pick (kNumShapes); break; case 17: p.mix = u (g); break;
                case 18: p.out = u (g); break;            case 19: p.lfoSync[pick (2)] = u (g) > 0.5f; break;
                default: p.lfoSpread[pick (2)] = u (g); e.setTransport (40.0 + 200.0 * u (g), u (g) > 0.3f, 500.0 * u (g)); break;
            }
            e.setParams (p);
        });
        const double m = peakOf (o);
        CHECK (m < 1.0 && rms (o.l) > 0.001, "random automation of everything at %.0f Hz: alive and below full scale (%.3f)", rate, m);
    }
    // The same loudness and tone at every sample rate
    {
        double apart = 0.0;
        for (double f : { 300.0, 1000.0, 3000.0, 8000.0 })
        {
            double lo = 99.0, hi = -99.0;
            for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
            {
                const auto o = once (plain(), rate, sine (rate, 1.2, f, 0.1f));
                const double l = dB (amplitudeAt (o.l, (std::size_t) (0.4 * rate), o.l.size(), f, rate) / 0.1); lo = std::min (lo, l); hi = std::max (hi, l);
            }
            apart = std::max (apart, hi - lo);
            CHECK (hi < 1.0 && lo > (f > 5000.0 ? -6.0 : -1.5), "a %.0f Hz tone comes through at %.2f to %.2f dB", f, lo, hi);
        }
        CHECK (apart < 1.0, "the same tone and loudness at every sample rate (%.2f dB apart)", apart);
    }
    {
        Params p; Engine e; e.setParams (p); e.prepare (sr);
        V a (512, 0.1f), l (512), r (512);
        e.setTransport (0.0, true, -4.0); e.process (a.data(), nullptr, l.data(), r.data(), 512);
        e.setTransport (120.0, true, -1.0e9); e.process (nullptr, nullptr, l.data(), r.data(), 512); e.process (a.data(), a.data(), l.data(), r.data(), 0);
        CHECK (std::isfinite (l[511]) && std::isfinite (r[511]), "odd input from the host is harmless");
    }
}

// ------------------------------------------------------------------------------------------ 8. first load, presets

static void testFirstLoad()
{
    const double sr = 48000.0;
    V in = material (1, sr, 6.0); std::fill (in.begin() + 48000 * 4, in.end(), 0.0f);
    const auto o = once (Params(), sr, in);
    const double dry = rms (in, 48000, 48000 * 4), tail = rms (o.l, (std::size_t) (48000 * 4.1), (std::size_t) (48000 * 4.6));
    double side = 0.0; for (std::size_t i = 48000; i < 48000 * 4; ++i) side += std::fabs (o.l[i] - o.r[i]);
    CHECK (dB (tail / dry) > -16.0, "first load on drums: after they stop, the echoes are clearly there (%.1f dB against the drums)", dB (tail / dry));
    CHECK (side / (48000.0 * 3) > 0.003, "first load on a mono sound: a stereo result");
    double e = 0.0; { Engine x; x.prepare (sr); const auto lat = (std::size_t) x.latencySamples(); for (std::size_t i = 48000; i < 48000 * 4; ++i) { const double d = o.l[i] - in[i - lat]; e += d * d; } }
    const double change = std::sqrt (e / (48000.0 * 3));
    CHECK (dB (change / dry) > -8.0, "first load: obviously different from the dry sound (%.1f dB)", dB (change / dry));
    std::printf ("first load: echoes %.1f dB against the drums just after they stop\n", dB (tail / dry));
}

static double presetLevel (const Params& p)
{
    double sum = 0.0;
    for (int m = 0; m < 3; ++m)
    {
        const V in = material (m, 48000.0, 16.0);
        const auto o = once (p, 48000.0, in);
        const double a = rms (o.l, 48000 * 4), b = rms (o.r, 48000 * 4);
        sum += dB (std::sqrt (0.5 * (a * a + b * b)) / rms (in, 48000 * 4));
    }
    return sum / 3.0;
}

static void testPresets (bool match)
{
    for (int i = 0; i < presets::kNumPresets; ++i)
    {
        auto p = presets::presetParams (i);
        if (match)
        {
            float out = 0.0f;
            for (int k = 0; k < 5; ++k) { p.out = levelKnobFor (out); out -= (float) presetLevel (p); }
            std::printf ("%-20s %.1f\n", presets::kInfo[i].name, out);
            continue;
        }
        const double l = presetLevel (p);
        if (i > 0) CHECK (std::fabs (l) < 1.0, "%s: level matched (%.2f dB)", presets::kInfo[i].name, l);
        else       CHECK (l > 0.0 && l < 4.0, "Init: %.2f dB", l);
        CHECK (p.keepGoing == (i >= presets::kNumPresets - 2), "%s: Keep going is on only in the last two", presets::kInfo[i].name);
        const auto o = once (p, 48000.0, noise (48000.0, 6.0, 0.9f, 8));
        CHECK (peakOf (o) < 1.0, "%s with loud noise: %.3f", presets::kInfo[i].name, peakOf (o));
        if (p.keepGoing)
        {
            const auto q = once (p, 48000.0, V (48000 * 14, 0.0f));
            CHECK (dB (rms (q.l, 48000 * 6)) > -30.0 && dB (rms (q.l, 48000 * 6)) < -11.0, "%s sounds without a track, at a safe loudness (%.1f dB)", presets::kInfo[i].name, dB (rms (q.l, 48000 * 6)));
        }
    }
}

// ------------------------------------------------------------------------------------------ 9. CPU

static void testCpu()
{
    Params p; p.keepGoing = true; p.breakdown = 1.0f; p.lfoShape[0] = p.lfoShape[1] = ShapeRandomSmooth; p.lfoSync[1] = false; p.lfoRate[1] = 0.8f;
    for (auto& x : p.stage) { x.in = 1.0f; x.link = x.feedback = x.back = kReturnMax; x.source = MoveLfo2; x.move = 1.0f; x.delay = delayKnobFor (0.04); x.sync = false; }
    auto measure = [&] (double sr)
    {
        Engine e; e.setParams (p); e.prepare (sr);
        const V in = noise (sr, 1.0, 0.5f, 2); V l (512), r (512);
        for (int s = 0; s < 2; ++s) for (std::size_t i = 0; i + 512 <= in.size(); i += 512) e.process (in.data() + i, in.data() + i, l.data(), r.data(), 512);
        double best = 1.0e9;
        for (int t = 0; t < 5; ++t)
        {
            const auto t0 = std::chrono::steady_clock::now();
            for (std::size_t i = 0; i + 512 <= in.size(); i += 512) e.process (in.data() + i, in.data() + i, l.data(), r.data(), 512);
            best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
        }
        return 100.0 * best;
    };
    const double at48 = measure (48000.0), at96 = measure (96000.0), at192 = measure (192000.0);
    std::printf ("CPU: worst case (short delays, everything moving and going round), %% of one core: 48 kHz %.2f (limit 12), 96 kHz %.2f, 192 kHz %.2f\n", at48, at96, at192);
    CHECK (at48 < 12.0, "CPU limit: under 12%% of one core at 48 kHz (%.2f)", at48);
}

int main (int argc, char** argv)
{
    std::setvbuf (stdout, nullptr, _IOLBF, 0);
    if (argc > 1 && std::string (argv[1]) == "--match") { testPresets (true); return 0; }
    struct Part { const char* name; void (*run)(); };
    const Part parts[] = { { "curves", testCurves }, { "delay", testDelay }, { "paths", testPaths }, { "tails", testTails }, { "breakdown", testBreakdown },
                           { "repeatable", testRepeatable }, { "movement", testMovement }, { "smooth", testSmooth }, { "firstload", testFirstLoad },
                           { "presets", [] { testPresets (false); } }, { "cpu", testCpu } };
    for (const auto& p : parts)
    {
        if (argc > 1 && std::string (argv[1]) != p.name) continue;                    // (a name runs that part alone)
        const auto t0 = std::chrono::steady_clock::now();
        p.run();
        std::printf ("  (%s: %.0f s)\n", p.name, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    }
    std::printf ("engine tests: %d checks, %d failed\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
