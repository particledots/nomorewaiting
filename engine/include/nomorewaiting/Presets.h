// No More Waiting engine: the factory presets (Logic's preset menu and the panel's). Header only, plain C++17.
//
// A preset sets every control, starting from the first-load settings. It never changes Zoom. The list runs from a usable
// dirty delay to total collapse; only the last two switch Keep going on.
//
// Level matching: each preset's Out is set so that it comes out as loud as the test material goes in, within 1 dB,
// averaged over pink noise, a drum loop and a bass line (each at -18 dB RMS). The engine test measures this on every
// build ("--match" prints the Out that would match). Init keeps the first-load Out (0 dB).

#pragma once
#include "Params.h"

namespace nmw
{
namespace presets
{
    struct Info
    {
        const char* name;          // Logic's preset menu, and the panel's list
        const char* shortName;     // the panel's menu pill
        const char* line;          // the panel's line about it
    };

    inline constexpr int kNumPresets = 13;
    inline constexpr Info kInfo[kNumPresets] = {
        { "Init",              "INIT",         "first-load settings" },
        { "Dirty Echo",        "DIRTY ECHO",   "one stage, 1/8 D" },
        { "Dotted Chain",      "DOTTED CHAIN", "1 to 2 to 3" },
        { "Three Alone",       "THREE ALONE",  "all cut loose" },
        { "Long Way Round",    "LONG ROUND",   "slow ring of three" },
        { "Back and Forth",    "BACK + FORTH", "2 answers 1" },
        { "Seasick Loop",      "SEASICK",      "delay times sway" },
        { "Drum Smear",        "DRUM SMEAR",   "short and thick" },
        { "Chasing Its Tail",  "CHASING",      "each moves the next" },
        { "Zipper Weather",    "ZIPPER",       "steps and slips" },
        { "Bad Connection",    "BAD CONNECT",  "drop-outs, stutter" },
        { "Runs by Itself",    "RUNS ITSELF",  "needs no track" },
        { "Total Collapse",    "COLLAPSE",     "everything at once" },
    };

    // Each preset's Out (dB), from level matching.
    inline constexpr float kOutDb[kNumPresets] = { 0.0f, -1.9f, -3.3f, -3.2f, -3.6f, -4.1f, -4.0f, -3.1f, -3.2f, -2.7f, -0.1f, -3.8f, -3.9f };

    inline Params presetParams (int index)
    {
        Params p;
        auto& a = p.stage[0]; auto& b = p.stage[1]; auto& c = p.stage[2];
        const bool other = index > 0;
        if (other)
            for (auto& x : p.stage) { x.in = 0.0f; x.link = x.feedback = x.back = 0.0f; x.source = MoveOff; x.move = 0.0f; x.level = kLevelUnity; x.pan = 0.0f; x.sync = false; }
        auto times = [&] (double t1, double t2, double t3) { a.delay = delayKnobFor (t1); b.delay = delayKnobFor (t2); c.delay = delayKnobFor (t3); };
        auto notes = [&] (int n1, int n2, int n3) { a.delay = noteKnob (n1); b.delay = noteKnob (n2); c.delay = noteKnob (n3); for (auto& x : p.stage) x.sync = true; };
        auto ins = [&] (float v1, float v2, float v3) { a.in = v1; b.in = v2; c.in = v3; };
        auto links = [&] (float v1, float v2, float v3) { a.link = v1; b.link = v2; c.link = v3; };       // from 3, from 1, from 2
        auto feedback = [&] (float v1, float v2, float v3) { a.feedback = v1; b.feedback = v2; c.feedback = v3; };
        auto backs = [&] (float v1, float v2, float v3) { a.back = v1; b.back = v2; c.back = v3; };       // to 3, to 1, to 2
        auto pans = [&] (float v1, float v2, float v3) { a.pan = v1; b.pan = v2; c.pan = v3; };
        auto levels = [&] (float d1, float d2, float d3) { a.level = d1 <= -60.0f ? 0.0f : levelKnobFor (d1); b.level = d2 <= -60.0f ? 0.0f : levelKnobFor (d2); c.level = d3 <= -60.0f ? 0.0f : levelKnobFor (d3); };
        auto moves = [&] (int s1, float m1, int s2, float m2, int s3, float m3) { a.source = s1; a.move = m1; b.source = s2; b.move = m2; c.source = s3; c.move = m3; };
        auto lfo = [&p] (int k, float hz, int shape, float spread) { p.lfoRate[k] = lfoKnobFor (hz); p.lfoSync[k] = false; p.lfoShape[k] = shape; p.lfoSpread[k] = spread; };
        auto lfoNote = [&p] (int k, int division, int shape, float spread) { p.lfoRate[k] = divisionKnob (division); p.lfoSync[k] = true; p.lfoShape[k] = shape; p.lfoSpread[k] = spread; };

        switch (index)
        {
            case 1:     // Dirty Echo: one stage, on the beat, just the chip's own dirt
                notes (7, 7, 7); ins (1, 0, 0); feedback (0.50f, 0, 0); levels (0, -99, -99); p.breakdown = 0.0f; p.mix = 0.42f;
                break;
            case 2:     // Dotted Chain: the track walks through the three stages
                notes (7, 5, 8); ins (1, 0, 0); links (0.35f, 0.80f, 0.80f); feedback (0.15f, 0.10f, 0.20f); pans (-0.6f, 0.0f, 0.6f); p.breakdown = 0.05f; p.mix = 0.45f;
                break;
            case 3:     // Three Alone: all cut loose, three delays side by side
                notes (5, 7, 8); ins (1, 1, 1); for (auto& x : p.stage) { x.linked = false; x.link = 0.6f; }
                feedback (0.45f, 0.40f, 0.35f); pans (-0.8f, 0.8f, 0.0f); levels (0, -2, -4); p.breakdown = 0.0f; p.mix = 0.42f;
                break;
            case 4:     // Long Way Round: a slow ring that takes a long time to fade
                times (0.52, 0.69, 0.87); ins (1, 0, 0); links (0.92f, 0.95f, 0.95f); pans (-0.7f, 0.0f, 0.7f); p.breakdown = 0.10f; p.mix = 0.50f;
                lfo (0, 0.11f, ShapeRandomSmooth, 1.0f); moves (MoveLfo1, 0.04f, MoveLfo1, 0.04f, MoveLfo1, 0.04f); p.lag = lagKnobFor (400.0f);
                break;
            case 5:     // Back and Forth: stages 1 and 2 throw the sound to each other
                notes (4, 5, 8); ins (1, 0, 0); links (0.0f, 0.85f, 0.35f); backs (0.0f, 0.80f, 0.25f); pans (-0.9f, 0.9f, 0.0f); levels (0, 0, -4); p.breakdown = 0.08f; p.mix = 0.48f;
                break;
            case 6:     // Seasick Loop
                times (0.16, 0.24, 0.36); ins (1, 0, 0); links (0.55f, 0.75f, 0.75f); feedback (0.25f, 0.20f, 0.20f); pans (-0.6f, 0.6f, 0.0f); p.breakdown = 0.05f; p.mix = 0.55f;
                lfo (0, 0.6f, ShapeRandomSmooth, 0.7f); moves (MoveLfo1, 0.25f, MoveLfo1, 0.25f, MoveLfo1, 0.25f); p.lag = lagKnobFor (200.0f);
                break;
            case 7:     // Drum Smear: short stages close together, thick rather than long
                times (0.034, 0.053, 0.081); ins (1, 0.5f, 0); links (0.60f, 0.85f, 0.85f); feedback (0.35f, 0.30f, 0.30f); backs (0.15f, 0.20f, 0.20f); pans (-0.7f, 0.7f, 0.0f); p.breakdown = 0.15f; p.mix = 0.55f;
                lfo (0, 0.25f, ShapeTriangle, 1.0f); moves (MoveLfo1, 0.15f, MoveLfo1, 0.15f, MoveLfo1, 0.15f);
                break;
            case 8:     // Chasing Its Tail: the louder one stage is, the shorter (or longer) the next one's delay
                times (0.30, 0.22, 0.41); ins (1, 0, 0); links (0.60f, 0.90f, 0.90f); feedback (0.30f, 0.25f, 0.25f); backs (0.10f, 0.15f, 0.15f); pans (-0.5f, 0.5f, 0.0f); p.breakdown = 0.15f; p.mix = 0.65f;
                moves (MoveStage, -0.60f, MoveStage, -0.70f, MoveStage, 0.60f); p.lag = lagKnobFor (60.0f);
                break;
            case 9:     // Zipper Weather: random steps in the delay times, through chips that are giving up
                notes (5, 7, 8); ins (1, 0, 0); links (0.35f, 0.75f, 0.75f); feedback (0.35f, 0.30f, 0.30f); pans (-0.8f, 0.8f, 0.0f); levels (0, -2, -3); p.breakdown = 0.75f; p.mix = 0.80f;
                lfoNote (1, 10, ShapeRandomSteps, 1.0f); moves (MoveLfo2, 0.60f, MoveLfo2, 0.75f, MoveLfo2, -0.75f); p.lag = lagKnobFor (12.0f);
                break;
            case 10:    // Bad Connection: the track is still there, in pieces
                notes (8, 5, 7); ins (1, 0, 0); links (0.15f, 0.45f, 0.45f); feedback (0.15f, 0.20f, 0.20f); pans (0.0f, -0.8f, 0.8f); levels (0, -7, -9); p.breakdown = 1.0f; p.mix = 1.0f;
                break;
            case 11:    // Runs by Itself: a slow, tuned drift that needs no track
                times (0.030, 0.19, 0.55); ins (0.6f, 0, 0); links (0.70f, 0.75f, 0.75f); feedback (0.95f, 0.30f, 0.20f); backs (0.10f, 0.45f, 0.20f); pans (-0.4f, 0.4f, 0.0f); p.breakdown = 0.18f; p.mix = 0.80f; p.keepGoing = true;
                lfo (0, 0.09f, ShapeRandomSmooth, 0.6f); lfo (1, 0.4f, ShapeRandomSteps, 1.0f); moves (MoveLfo1, 0.45f, MoveLfo2, 0.25f, MoveLfo1, 0.35f); p.lag = lagKnobFor (500.0f);
                break;
            case 12:    // Total Collapse: everything into everything
                times (0.085, 0.19, 0.41); ins (1, 0.5f, 0.5f); links (1.10f, 1.10f, 1.10f); feedback (0.90f, 0.90f, 0.90f); backs (0.70f, 0.70f, 0.70f); pans (-0.6f, 0.6f, 0.0f); p.breakdown = 0.80f; p.mix = 0.90f; p.keepGoing = true;
                lfo (0, 0.37f, ShapeRandomSmooth, 1.0f); lfo (1, 3.3f, ShapeRandomSteps, 1.0f); moves (MoveLfo1, 0.60f, MoveStage, -0.70f, MoveLfo2, 0.60f); p.lag = lagKnobFor (45.0f);
                break;
            default: break;
        }
        p.out = levelKnobFor (kOutDb[std::clamp (index, 0, kNumPresets - 1)]);
        return p;
    }
} // namespace presets
} // namespace nmw
