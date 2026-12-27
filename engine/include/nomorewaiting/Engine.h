// No More Waiting engine: three delay chips that feed one another in a ring. Plain C++17, no plugin code.
// Inspired by the Nonlinearcircuits Delay No More 3 (not a copy, not affiliated).
//
//   track ─► Feed ─► In ─►(+)─► limiter ─► chip ─┬─► Level ─► Pan ─► leveller ─┐
//                          ▲ ▲ ▲                 │                             ├─► Mix ─► Out ─► limiter ─► out
//        stage before ─ Link │ └── next stage's  ├─► Feedback, into itself      │
//                            │     Back          ├─► Back, into the stage before│
//                            └── own Feedback    └─► the next stage's Link      │
//   track ────────────────────────────── dry ──────────────────────────────────┘
//
// From the module's schematic: which path goes where, the two 15.9 kHz filters round each chip, links that lose nothing at
// 100%, and that cutting a stage loose cuts only its link. Everything else is this plugin's own; the README lists it.
//
// Every path round passes the limiter in front of a chip. "total" is the most that one trip round all the paths can give
// back (largestGain). Keep going off: it is held at 1 or less, and turned down as the track stays silent, so every tail ends.
// Keep going on: it is held at 2.4. Everything runs at 4x the project's sample rate (2x at 88.2 / 96 kHz, 1x above).

#pragma once

#include "Params.h"
#include "Parts.h"
#include "Resampling.h"

#include <atomic>

namespace nmw
{
    class Engine
    {
    public:
        static constexpr int kMaxFactor = 4, kMemoryBars = 80;
        static constexpr float kTopKeep = 2.4f, kTopOff = 1.0f;            // the limits of "total"
        static constexpr float kLevellerRms = 0.2f;                        // the stages together: -14 dB RMS over a longer time
        enum Path { PathIn = 0, PathLink, PathFeedback, PathBack, kNumPaths };
        static int factorFor (double sampleRate) { return sampleRate >= 176000.0 ? 1 : (sampleRate >= 88000.0 ? 2 : 4); }

        Engine();
        void prepare (double sampleRate);
        void reset();                                                      // everything empty, every random number from the start

        // Audio thread only.
        void setParams (const Params& p) { params = p; }
        void setTransport (double bpm, bool playing, double ppq);          // ppq < 0: not known
        // inR may be nullptr (a mono track). Never writes to the inputs.
        void process (const float* inL, const float* inR, float* outL, float* outR, int numSamples);

        int latencySamples() const { return latency; }

        // For the panel (any thread).
        float delayNow (int s) const      { return shownDelay[s].load (std::memory_order_relaxed); }      // seconds
        float stagePeak (int s) const     { return shownPeak[s].load (std::memory_order_relaxed); }
        // How loud each path really is right now: the track into stage s, the stage before into s, s into itself, s into the stage before.
        float pathPeak (int s, int path) const { return shownPath[s][path].load (std::memory_order_relaxed); }
        int eventNow (int s) const        { return shownEvent[s].load (std::memory_order_relaxed); }      // Chip::Event
        float inPeak (int c) const        { return shownIn[c].load (std::memory_order_relaxed); }
        float outPeak (int c) const       { return shownOut[c].load (std::memory_order_relaxed); }
        float lfoNow (int k) const        { return shownLfo[k].load (std::memory_order_relaxed); }         // stage 1's, -1 .. 1
        float followNow() const           { return shownFollow.load (std::memory_order_relaxed); }         // 0 .. 1
        // What is in a delay right now: bar 0 went in last, bar kMemoryBars - 1 is about to come out.
        float memoryBar (int s, int bar) const;
        // For tests.
        std::uint64_t troubles (int s) const { return stages[s].chip.troubles(); }
        float loopScale() const { return scale; }

        static float lfoValue (int shape, double phase, int lfo);           // -1 .. 1; phase counts whole cycles

    private:
        struct Stage
        {
            Chip chip;
            SlowLight light;                                               // -log2 (seconds)
            LoopTone tone;
            float y = 0.0f;                                                // the chip's output, one oversampled step ago
            float in = 0.0f, gainL = 0.0f, gainR = 0.0f, linked = 1.0f, move = 0.0f;
            float link = 0.0f, feedback = 0.0f, back = 0.0f;
            int source = 0, sourceWas = 0;
            float sourceMix = 1.0f;
            double delay = 0.3;
            float loud = 0.0f;                                             // its loudness, for the next stage's Move
            float awake = 0.0f, gate = 1.0f, wrote = 0.0f;
        };

        void restart();                                                    // the random numbers, the free LFOs, and every stage that is asleep
        float sourceValue (int source, int stage) const;
        void move (const float* baseD, const double* lfoInc);

        Params params;
        double sr = 48000.0, overRate = 192000.0;
        int fac = 4, latency = 0;
        Stage stages[kNumStages];
        float table[3][3] = {};                                            // how much of stage j goes into stage i
        float tableWas[3][3] = {}, total = 0.0f;
        float scale = 1.0f, keep = 0.0f;
        double quiet = 0.0;                                                // seconds since the track last played
        Random hiss;

        double lfoPhase[2] = {};                                           // whole cycles since the start (or the song's start)
        float lfoOut[2][kNumStages] = {};
        double bpm = 120.0, ppqNow = -1.0;
        bool playing = false, transportNew = false, snap = false;
        float follow = 0.0f, followOut = 0.0f;

        float split = 0.0f, mixDry = 1.0f, mixWet = 1.0f, outGain = 1.0f, breakdown = 0.0f;
        float knob = 0.01f, step20 = 0.001f, loudUp = 0.1f, loudDown = 0.01f, gateUp = 0.1f, gateDown = 0.01f;
        int every = 4, untilMove = 0;                                      // the movers are worked out about 12,000 times a second
        float knobSlow = 0.04f, step20Slow = 0.004f;
        float lowCut = 0.0f, shelf = 0.0f;
        float power = 0.0f, levelled = 1.0f, powerRate = 0.0f, levelDown = 0.0f, levelUp = 0.0f;

        Upsampler up[2];
        Decimator dec[2];

        std::atomic<float> shownDelay[kNumStages], shownPeak[kNumStages], shownPath[kNumStages][kNumPaths], shownIn[2], shownOut[2], shownLfo[2], shownFollow;
        std::atomic<int> shownEvent[kNumStages];
        int eventHeld[kNumStages] = {}, eventShown[kNumStages] = {};
        static constexpr int kBarRing = 256;
        std::atomic<float> bars[kNumStages][kBarRing];
        std::atomic<std::int64_t> barHead[kNumStages];
        double barPhase[kNumStages] = {};
        float barPeak[kNumStages] = {};
    };
} // namespace nmw
