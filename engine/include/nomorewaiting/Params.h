// No More Waiting engine: every setting the engine reads, and the curves that turn knob positions into sound settings.
// Plain C++17, no plugin code. The panel's and Logic's read-outs use the same functions, so the number shown is the
// number heard.
//
// The list matches the plugin's control list, which is fixed from the first build (0.1.0): 49 controls.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace nmw
{
    inline constexpr int kNumStages = 3;
    inline int stageBefore (int s) { return (s + 2) % kNumStages; }      // 1 comes after 3: the stages stand in a ring
    inline int stageAfter (int s)  { return (s + 1) % kNumStages; }

    // ------------------------------------------------------------------------------------------ menus (order fixed forever)

    enum Feed { FeedSum = 0, FeedSplit = 1 };                            // the track into the stages: left + right, or L / both / R
    enum MoveSource { MoveOff = 0, MoveLfo1, MoveLfo2, MoveFollow, MoveStage, kNumMoveSources };   // MoveStage: how loud the stage before is
    enum LfoShape { ShapeSine = 0, ShapeTriangle, ShapeSawUp, ShapeSawDown, ShapeSquare, ShapeRandomSteps, ShapeRandomSmooth, kNumShapes };

    // ------------------------------------------------------------------------------------------ curves

    inline float unit (float v) { return std::clamp (v, 0.0f, 1.0f); }

    // Link, Feedback, Back: the share that is passed on, 0 .. 1.2. 1 (100%) loses nothing: the module's own links, and its
    // feedback pots at full (from its schematic: 10k in, 10k round the chip's input stage).
    inline constexpr float kReturnMax = 1.2f;
    inline float returnGain (float v) { return std::clamp (v, 0.0f, kReturnMax); }

    // Delay (0..1): 30 ms .. 3 s, exponential; with Sync on, one of these note lengths (in beats, a bar is 4 beats).
    inline constexpr double kDelayMin = 0.030, kDelayMax = 3.0;
    inline double delaySeconds (float v) { return kDelayMin * std::pow (kDelayMax / kDelayMin, (double) unit (v)); }
    inline float delayKnobFor (double s) { return (float) (std::log (std::clamp (s, kDelayMin, kDelayMax) / kDelayMin) / std::log (kDelayMax / kDelayMin)); }
    inline constexpr int kNumNotes = 14;
    inline constexpr double kNoteBeats[kNumNotes] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.375, 0.5, 2.0 / 3.0, 0.75, 1.0, 4.0 / 3.0, 1.5, 2.0, 3.0, 4.0 };
    inline constexpr const char* kNoteNames[kNumNotes] = { "1/32", "1/16 T", "1/16", "1/8 T", "1/16 D", "1/8", "1/4 T", "1/8 D", "1/4", "1/2 T", "1/4 D", "1/2", "1/2 D", "1 bar" };
    inline int noteIndex (float v) { return std::clamp ((int) (unit (v) * (float) kNumNotes), 0, kNumNotes - 1); }
    inline float noteKnob (int i) { return ((float) i + 0.5f) / (float) kNumNotes; }
    // The note really used: the one chosen, or the longest that fits in 3 s (or the shortest of at least 30 ms).
    inline int noteIndexUsed (float v, double bpm)
    {
        int i = noteIndex (v);
        const double beat = 60.0 / std::clamp (bpm, 20.0, 999.0);
        while (i > 0 && kNoteBeats[i] * beat > kDelayMax + 1.0e-9) --i;
        while (i < kNumNotes - 1 && kNoteBeats[i] * beat < kDelayMin - 1.0e-9) ++i;
        return i;
    }
    inline double delaySecondsUsed (float v, bool sync, double bpm)
    {
        if (! sync) return delaySeconds (v);
        return std::clamp (kNoteBeats[noteIndexUsed (v, bpm)] * 60.0 / std::clamp (bpm, 20.0, 999.0), kDelayMin, kDelayMax);
    }

    // Move (-1..+1) at full: +-2 octaves of delay time (always kept between 10 ms and 6 s).
    inline constexpr float kDelayMoveOct = 2.0f;
    inline constexpr double kDelayFloor = 0.010, kDelayCeil = 6.0;

    // Level and Out (0..1): silent at 0, 0 dB at 0.72, +12 dB at full.
    inline constexpr float kLevelUnity = 0.72f;
    inline float levelGain (float v)
    {
        v = unit (v);
        if (v <= kLevelUnity) { const float r = v / kLevelUnity; return r * r * r; }
        return std::pow (10.0f, 12.0f * (v - kLevelUnity) / (1.0f - kLevelUnity) / 20.0f);
    }
    inline float levelDb (float v) { const float g = levelGain (v); return g <= 1.0e-6f ? -120.0f : 20.0f * std::log10 (g); }
    inline float levelKnobFor (float dB)
    {
        if (dB <= 0.0f) return kLevelUnity * std::pow (10.0f, dB / 60.0f);
        return kLevelUnity + (1.0f - kLevelUnity) * std::min (dB, 12.0f) / 12.0f;
    }

    // Mix (0..1): both at full in the middle; only the dry sound at 0, only the stages at 1.
    inline float dryGain (float m) { return std::min (1.0f, 2.0f * (1.0f - unit (m))); }
    inline float wetGain (float m) { return std::min (1.0f, 2.0f * unit (m)); }

    // Lag (0..1): how slowly the delay times settle when they get longer (10 ms .. 1.5 s). They get shorter four times as
    // fast, like the module's light sensors: quick when the light comes on, slow when it goes off.
    inline float lagMs (float v) { return 10.0f * std::pow (150.0f, unit (v)); }
    inline float lagKnobFor (float ms) { return std::log (std::clamp (ms, 10.0f, 1500.0f) / 10.0f) / std::log (150.0f); }

    inline float lfoHz (float v) { return 0.01f * std::pow (2000.0f, unit (v)); }                 // 0.01 .. 20 Hz
    inline float lfoKnobFor (float hz) { return std::log (std::clamp (hz, 0.01f, 20.0f) / 0.01f) / std::log (2000.0f); }
    inline constexpr int kNumDivisions = 16;                                                     // LFO Sync: one cycle, slowest first
    inline constexpr double kDivisionBeats[kNumDivisions] = { 32.0, 16.0, 8.0, 4.0, 2.0, 1.5, 4.0 / 3.0, 1.0, 0.75, 2.0 / 3.0,
                                                              0.5, 0.375, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };
    inline constexpr const char* kDivisionNames[kNumDivisions] = { "8 bars", "4 bars", "2 bars", "1 bar", "1/2", "1/4 D", "1/2 T", "1/4",
                                                                   "1/8 D", "1/4 T", "1/8", "1/16 D", "1/8 T", "1/16", "1/16 T", "1/32" };
    inline int divisionIndex (float v) { return std::clamp ((int) (unit (v) * (float) kNumDivisions), 0, kNumDivisions - 1); }
    inline float divisionKnob (int i) { return ((float) i + 0.5f) / (float) kNumDivisions; }
    inline float spreadDegrees (float v) { return 120.0f * unit (v); }                            // between one stage and the next

    inline float followGainDb (float v) { return -12.0f + 36.0f * unit (v); }
    inline float followMs (float v) { return 5.0f * std::pow (400.0f, unit (v)); }                // 5 ms .. 2 s
    inline float followKnobFor (float ms) { return std::log (std::clamp (ms, 5.0f, 2000.0f) / 5.0f) / std::log (400.0f); }

    inline void formatSeconds (double s, char* buf, int size)
    {
        if (s >= 0.9995) std::snprintf (buf, (size_t) size, "%.2f s", s);
        else if (s >= 0.0995) std::snprintf (buf, (size_t) size, "%.0f ms", s * 1000.0);
        else std::snprintf (buf, (size_t) size, "%.1f ms", s * 1000.0);
    }

    // ------------------------------------------------------------------------------------------ settings

    struct StageParams
    {
        bool linked = true;                // takes the stage before; off: cut loose
        float in = 0.0f;                   // how much of the track
        float link = 0.62f;                // how much of the stage before
        float delay = 0.5f;
        int source = MoveOff;
        float move = 0.0f;
        bool sync = false;
        float feedback = 0.25f;            // into itself
        float back = 0.0f;                 // into the stage before
        float level = kLevelUnity;
        float pan = 0.0f;                  // -1 left .. +1 right
    };

    struct Params
    {
        StageParams stage[kNumStages];
        int feed = FeedSum;
        bool keepGoing = false;
        float breakdown = 0.12f;
        float lag = 0.4959f;               // about 120 ms
        float lfoRate[2] = { 0.4475f, 0.28125f };      // 0.30 Hz; 1/2 with Sync
        int lfoShape[2] = { ShapeSine, ShapeRandomSmooth };
        bool lfoSync[2] = { false, true };
        float lfoSpread[2] = { 1.0f, 0.5f };
        float followGain = 0.5f, followSpeed = 0.4824f;
        float mix = 0.42f;
        float out = kLevelUnity;

        Params()
        {
            // The first-load sound (the approved draft): the track into stage 1, on through 2 and 3, a little back round.
            auto& a = stage[0]; auto& b = stage[1]; auto& c = stage[2];
            a.in = 1.0f; a.link = 0.30f; a.delay = noteKnob (5); a.sync = true; a.feedback = 0.25f; a.pan = -0.5f;         // 1/8
            b.link = 0.62f; b.delay = noteKnob (7); b.sync = true; b.source = MoveLfo1; b.move = 0.12f;                       // 1/8 D
            b.feedback = 0.20f; b.back = 0.15f; b.pan = 0.5f;
            c.link = 0.62f; c.delay = 0.6645f; c.source = MoveStage; c.move = 0.20f;                                         // 640 ms
            c.feedback = 0.25f; c.back = 0.20f; c.level = 0.6797f;                                                           // -1.5 dB
        }
    };
} // namespace nmw
