#include "nomorewaiting/Engine.h"

namespace nmw
{
namespace
{
    // The last stage, at the oversampled rate: exactly linear up to 0.7 (-3 dB), then bends towards 0.9.
    // After the way down (whose steep filter can overshoot a little) a last guard: linear up to 0.9, never above 0.98.
    template <int kneePercent, int roomPercent>
    inline float bend (float x)
    {
        constexpr float knee = 0.01f * kneePercent, room = 0.01f * roomPercent;
        const float a = std::fabs (x);
        if (! (a > knee)) return x;
        const float y = knee + room * std::tanh ((a - knee) / room);
        return x < 0.0f ? -y : y;
    }

    // The random shapes: a value for every cycle, always the same one (so a synced random LFO repeats with the song).
    inline float cycleValue (std::int64_t cycle, int lfo)
    {
        std::uint64_t h = (std::uint64_t) cycle * 0x9E3779B97F4A7C15ull + (std::uint64_t) (lfo + 1) * 0xD1B54A32D192ED03ull;
        h ^= h >> 32; h *= 0xD6E8FEB86659FD93ull; h ^= h >> 32; h *= 0xD6E8FEB86659FD93ull; h ^= h >> 32;
        return (float) ((double) (h >> 11) * (2.0 / 9007199254740992.0) - 1.0);
    }

    // A number that is not one (a faulty plugin earlier in the chain) must never get into the loop: it would stay for ever.
    inline float safe (float x) { return std::fabs (x) < 64.0f ? x : 0.0f; }

    inline void panGains (const StageParams& s, float& l, float& r)        // equal power; the middle is 0 dB
    {
        const float a = (std::clamp (s.pan, -1.0f, 1.0f) + 1.0f) * 0.25f * (float) kPi, g = levelGain (s.level) * 1.41421356f;
        l = g * std::cos (a); r = g * std::sin (a);
    }
}

float Engine::lfoValue (int shape, double phase, int lfo)
{
    const double whole = std::floor (phase);
    const float p = (float) (phase - whole);
    const auto cycle = (std::int64_t) whole;
    switch (shape)
    {
        case ShapeTriangle:     return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
        case ShapeSawUp:        return 2.0f * p - 1.0f;
        case ShapeSawDown:      return 1.0f - 2.0f * p;
        case ShapeSquare:       return p < 0.5f ? 1.0f : -1.0f;
        case ShapeRandomSteps:  return cycleValue (cycle, lfo);
        case ShapeRandomSmooth:
        {
            const float a = cycleValue (cycle, lfo), b = cycleValue (cycle + 1, lfo);
            return a + (b - a) * (0.5f - 0.5f * (float) std::cos (kPi * (double) p));
        }
        default:                return (float) std::sin (2.0 * kPi * (double) p);
    }
}

Engine::Engine()
{
    for (int s = 0; s < kNumStages; ++s)
    {
        shownDelay[s].store ((float) delaySecondsUsed (params.stage[s].delay, params.stage[s].sync, 120.0));
        shownPeak[s].store (0.0f);
        shownEvent[s].store (0);
        for (auto& a : shownPath[s]) a.store (0.0f);
        for (auto& b : bars[s]) b.store (0.0f);
        barHead[s].store (0);
    }
    for (auto& a : shownIn) a.store (0.0f);
    for (auto& a : shownOut) a.store (0.0f);
    for (auto& a : shownLfo) a.store (0.0f);
    shownFollow.store (0.0f);
}

void Engine::prepare (double sampleRate)
{
    sr = sampleRate > 0.0 ? sampleRate : 48000.0;
    fac = factorFor (sr);
    overRate = sr * fac;
    for (auto& u : up) u.prepare (sr, fac);
    for (auto& d : dec) d.prepare (sr, fac);
    latency = (int) std::lround (up[0].latency() + dec[0].latency() - (double) (fac - 1) / fac);
    for (auto& S : stages) S.chip.prepare (overRate);
    knob = onePole (0.010, sr);
    step20 = (float) (1.0 / (0.020 * sr));
    every = std::max (1, (int) std::lround (sr / 12000.0));
    knobSlow = onePole (0.010, sr / every);
    step20Slow = step20 * (float) every;
    loudUp = onePole (0.004, sr); loudDown = onePole (0.12, sr);
    gateUp = onePole (0.004, sr); gateDown = onePole (0.12, sr);
    lowCut = lowpass (LoopTone::kLowCutHz, overRate);
    shelf = lowpass (LoopTone::kShelfHz, overRate);
    powerRate = onePole (0.15, sr); levelDown = onePole (0.02, sr); levelUp = onePole (0.40, sr);
    reset();
}

void Engine::restart()
{
    for (int s = 0; s < kNumStages; ++s) stages[s].chip.seed (0x9E3779B9u + 0x5BD1E995u * (unsigned) s);
    hiss.s = 777u;
    lfoPhase[0] = lfoPhase[1] = 0.0;
    untilMove = 0;
    // When nothing is sounding, the stages start afresh too, so a second pass is the first one again, sample for sample.
    snap = true;
    for (const auto& S : stages) snap = snap && S.gate <= 0.0f;
    if (snap) { quiet = 0.0; power = 0.0f; levelled = 1.0f; for (auto& S : stages) { S.chip.reset(); S.tone.reset(); S.y = S.loud = 0.0f; } }
}

void Engine::reset()
{
    restart();
    follow = followOut = 0.0f;
    power = 0.0f; levelled = 1.0f;
    quiet = 0.0;
    playing = snap = false;
    for (int k = 0; k < 2; ++k)
        for (int s = 0; s < kNumStages; ++s)
            lfoOut[k][s] = lfoValue (params.lfoShape[k], -(double) s * spreadDegrees (params.lfoSpread[k]) / 360.0, k);
    for (auto& u : up) u.reset();
    for (auto& d : dec) d.reset();
    split = params.feed == FeedSplit ? 1.0f : 0.0f;
    mixDry = dryGain (params.mix); mixWet = wetGain (params.mix);
    outGain = levelGain (params.out);
    breakdown = unit (params.breakdown);
    keep = params.keepGoing ? 1.0f : 0.0f;
    scale = 0.0f;                                                          // opens in a few ms, once the table is known
    for (int s = 0; s < kNumStages; ++s)
    {
        auto& S = stages[s];
        const auto& p = params.stage[s];
        S.chip.reset(); S.tone.reset();
        S.y = S.loud = S.wrote = 0.0f; S.awake = 0.0f; S.gate = 1.0f;
        S.in = unit (p.in); S.linked = p.linked ? 1.0f : 0.0f;
        S.link = returnGain (p.link); S.feedback = returnGain (p.feedback); S.back = returnGain (p.back);
        panGains (p, S.gainL, S.gainR);
        S.move = p.move; S.source = S.sourceWas = p.source; S.sourceMix = 1.0f;
        S.light.v = -std::log2 ((float) delaySecondsUsed (p.delay, p.sync, bpm));
        S.delay = std::exp2 (-(double) S.light.v);
        shownDelay[s].store ((float) S.delay);
        shownEvent[s].store (0); eventHeld[s] = eventShown[s] = 0;
        barPhase[s] = 0.0; barPeak[s] = 0.0f;
        for (auto& b : bars[s]) b.store (0.0f, std::memory_order_relaxed);
    }
}

void Engine::setTransport (double tempo, bool isPlaying, double ppq)
{
    bpm = (tempo > 1.0 && tempo < 2000.0) ? tempo : 120.0;
    if (isPlaying && ! playing) restart();                                 // every pass and every bounce starts from the same numbers
    playing = isPlaying;
    ppqNow = ppq;
    transportNew = true;
}

float Engine::sourceValue (int source, int s) const
{
    switch (source)
    {
        case MoveLfo1:   return lfoOut[0][s];
        case MoveLfo2:   return lfoOut[1][s];
        case MoveFollow: return followOut;
        case MoveStage:  return std::min (1.0f, 1.6f * stages[stageBefore (s)].loud);
        default:         return 0.0f;
    }
}

float Engine::memoryBar (int s, int bar) const
{
    const auto head = barHead[s].load (std::memory_order_relaxed);
    const auto at = head - 1 - (std::int64_t) std::clamp (bar, 0, kMemoryBars - 1);
    return at < 0 ? 0.0f : bars[s][(std::size_t) (at & (kBarRing - 1))].load (std::memory_order_relaxed);
}

// About 12,000 times a second: the LFOs, the follower's reading, the slow lights, the delay times and how much may go round.
void Engine::move (const float* baseD, const double* lfoInc)
{
    const Params& P = params;
    for (int k = 0; k < 2; ++k)
    {
        lfoPhase[k] += lfoInc[k] * every;
        const double apart = spreadDegrees (P.lfoSpread[k]) / 360.0;
        for (int s = 0; s < kNumStages; ++s) lfoOut[k][s] = lfoValue (P.lfoShape[k], lfoPhase[k] - s * apart, k);
    }
    followOut = follow > 0.0039810717f ? std::min (1.0f, (20.0f * std::log10 (follow) + 48.0f) / 48.0f) : 0.0f;
    breakdown += knobSlow * (unit (P.breakdown) - breakdown);

    const float shortest = -std::log2 ((float) kDelayFloor), longest = -std::log2 ((float) kDelayCeil);
    float moved[kNumStages];
    for (int s = 0; s < kNumStages; ++s)
    {
        auto& S = stages[s];
        const int wanted = P.stage[s].source;
        if (wanted != S.source) { S.sourceWas = S.source; S.source = wanted; S.sourceMix = 0.0f; }
        if (S.sourceMix < 1.0f) S.sourceMix = std::min (1.0f, S.sourceMix + step20Slow);
        moved[s] = S.sourceMix * sourceValue (S.source, s);
        if (S.sourceMix < 1.0f) moved[s] += (1.0f - S.sourceMix) * sourceValue (S.sourceWas, s);
    }
    for (int s = 0; s < kNumStages; ++s)
    {
        auto& S = stages[s];
        S.move += knobSlow * (std::clamp (P.stage[s].move, -1.0f, 1.0f) - S.move);
        const float target = std::clamp (-(baseD[s] + kDelayMoveOct * S.move * moved[s]), longest, shortest);
        if (snap) S.light.v = target;
        const float v = S.light.to (target);
        S.delay = std::exp2 (-(double) v);
        S.chip.control (S.delay, breakdown, sr / every);
    }

    // How much may go round
    for (int s = 0; s < kNumStages; ++s)
    {
        const auto& S = stages[s];
        table[s][stageBefore (s)] = S.linked * S.link;
        table[s][s] = S.feedback;
        table[s][stageAfter (s)] = stages[stageAfter (s)].back;
    }
    const float off = kTopOff * (1.0f - 0.5f * (float) std::clamp ((quiet - 4.0) / 26.0, 0.0, 1.0)) * (float) std::clamp ((45.0 - quiet) / 20.0, 0.0, 1.0);
    const float top = off + keep * (kTopKeep - off);
    if (! std::equal (&table[0][0], &table[0][0] + 9, &tableWas[0][0]))      // (worked out again only when a knob has moved)
    {
        std::copy (&table[0][0], &table[0][0] + 9, &tableWas[0][0]);
        total = largestGain (table);
    }
    const float want = std::min (1.0f, top / std::max (1.0e-6f, total));
    // (down at once, up over a few ms: turning a knob can never let more round than is allowed)
    scale = want < scale || snap ? want : scale + 2.0f * knobSlow * (want - scale);
    snap = false;
}

void Engine::process (const float* inL, const float* inR, float* outL, float* outR, int numSamples)
{
    const NoTinyNumbers fast;
    const Params& P = params;
    float xl[kMaxFactor], xr[kMaxFactor], yl[kMaxFactor], yr[kMaxFactor], wl[kMaxFactor], wr[kMaxFactor];
    float peakIn[2] = {}, peakOut[2] = {}, peakStage[kNumStages] = {}, peakPath[kNumStages][kNumPaths] = {};

    // ---- once per block: what the knobs ask for
    double lfoInc[2];
    for (int k = 0; k < 2; ++k)
    {
        const double beats = kDivisionBeats[divisionIndex (P.lfoRate[k])];
        lfoInc[k] = (P.lfoSync[k] ? bpm / 60.0 / beats : (double) lfoHz (P.lfoRate[k])) / sr;
        if (transportNew && playing && ppqNow > -1.0e6 && P.lfoSync[k]) lfoPhase[k] = ppqNow / beats;      // follows the song
    }
    transportNew = false;
    const double fms = followMs (P.followSpeed) * 0.001;
    const float followUp = onePole (std::max (0.0005, 0.1 * fms), sr), followDown = onePole (fms, sr);
    const float followBoost = std::pow (10.0f, followGainDb (P.followGain) / 20.0f);
    const double lag = lagMs (P.lag) * 0.001;
    const float tDry = dryGain (P.mix), tWet = wetGain (P.mix), tOut = levelGain (P.out);
    float baseD[kNumStages], tL[kNumStages], tR[kNumStages];
    for (int s = 0; s < kNumStages; ++s)
    {
        stages[s].light.setTimes (0.25 * lag, lag, sr / every);              // brighter = shorter: quick
        baseD[s] = std::log2 ((float) delaySecondsUsed (P.stage[s].delay, P.stage[s].sync, bpm));
        panGains (P.stage[s], tL[s], tR[s]);
    }
    const double tick = 1.0 / sr;
    // towards the knob over about 10 ms, and exactly there in the end
    auto glide = [this] (float v, float target) { const float n = v + knob * (target - v); return std::fabs (target - n) < 1.0e-5f ? target : n; };

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = inL != nullptr ? safe (inL[i]) : 0.0f, r = inR != nullptr ? safe (inR[i]) : l;
        const float loudest = std::max (std::fabs (l), std::fabs (r));
        peakIn[0] = std::max (peakIn[0], std::fabs (l));
        peakIn[1] = std::max (peakIn[1], std::fabs (r));

        // ---- the movers
        follow += (loudest * followBoost > follow ? followUp : followDown) * (loudest * followBoost - follow);
        if (follow < 1.0e-9f) follow = 0.0f;
        if (loudest > 0.001f) quiet = 0.0; else quiet += tick;
        {
            const float target = P.keepGoing ? 1.0f : 0.0f;
            if (keep != target)
            {
                keep = keep < target ? std::min (target, keep + step20) : std::max (target, keep - step20);
                if (! P.keepGoing) quiet = 0.0;                              // switched off: the tail gets its time to die away
            }
        }
        if (--untilMove <= 0) { untilMove = every; move (baseD, lfoInc); }

        // ---- smoothed settings
        split += knob * ((P.feed == FeedSplit ? 1.0f : 0.0f) - split);
        mixDry += knob * (tDry - mixDry);
        mixWet += knob * (tWet - mixWet);
        outGain += knob * (tOut - outGain);
        float fIn[kNumStages], rIn[kNumStages];
        for (int s = 0; s < kNumStages; ++s)
        {
            auto& S = stages[s];
            const auto& p = P.stage[s];
            S.in = glide (S.in, unit (p.in));
            S.link = glide (S.link, returnGain (p.link));
            S.feedback = glide (S.feedback, returnGain (p.feedback));
            S.back = glide (S.back, returnGain (p.back));
            S.linked = p.linked ? std::min (1.0f, S.linked + step20) : std::max (0.0f, S.linked - step20);
            S.gainL += knob * (tL[s] - S.gainL);
            S.gainR += knob * (tR[s] - S.gainR);
            const float side = split * (s == 0 ? 0.5f : (s == 2 ? -0.5f : 0.0f));                          // Sum: both; Split: L, both, R
            fIn[s] = S.in * (0.5f + side); rIn[s] = S.in * (0.5f - side);
        }

        up[0].process (l, xl);
        up[1].process (r, xr);
        float g[kNumStages][3];                                             // link, feedback, the next stage's back: what really goes round
        for (int s = 0; s < kNumStages; ++s)
        {
            const auto& S = stages[s];
            g[s][0] = scale * S.linked * S.link; g[s][1] = scale * S.feedback; g[s][2] = scale * stages[stageAfter (s)].back;
        }

        // ---- the ring
        float put[kNumStages] = {}, heard[kNumStages] = {};
        for (int k = 0; k < fac; ++k)
        {
            float into[kNumStages];
            for (int s = 0; s < kNumStages; ++s)
            {
                const float back = g[s][0] * stages[stageBefore (s)].y + g[s][1] * stages[s].y + g[s][2] * stages[stageAfter (s)].y;
                float x = stages[s].tone.process (back, lowCut, shelf) + fIn[s] * xl[k] + rIn[s] * xr[k];
                if (keep > 0.0f) x += 0.0006f * keep * (hiss.unit() - 0.5f);                               // something to start from
                into[s] = softLimit (x);
            }
            wl[k] = wr[k] = 0.0f;
            for (int s = 0; s < kNumStages; ++s)
            {
                auto& S = stages[s];
                S.y = S.chip.process (into[s]) * S.gate;
                put[s] = std::max (put[s], std::fabs (into[s]));
                heard[s] = std::max (heard[s], std::fabs (S.y));
                wl[k] += S.gainL * S.y;
                wr[k] += S.gainR * S.y;
            }
        }

        // ---- a stage falls silent once nothing but its own grain is left in its memory (Keep going off)
        const double all = stages[0].delay + stages[1].delay + stages[2].delay + 0.3;
        for (int s = 0; s < kNumStages; ++s)
        {
            auto& S = stages[s];
            if (put[s] > 0.006f + 0.05f * S.chip.strain() || quiet < all) S.awake = (float) S.delay + 0.1f;
            else S.awake -= (float) tick;
            const float open = P.keepGoing || S.awake > 0.0f ? 1.0f : 0.0f;
            S.gate += (open > S.gate ? gateUp : gateDown) * (open - S.gate);
            if (S.gate < 1.0e-5f) S.gate = 0.0f;
            S.loud += (heard[s] > S.loud ? loudUp : loudDown) * (heard[s] - S.loud);
            if (S.loud < 1.0e-9f) S.loud = 0.0f;
        }

        // ---- the leveller: loud sound that goes on and on is held at a safe loudness
        {
            float e = 0.0f;
            for (int k = 0; k < fac; ++k) e += wl[k] * wl[k] + wr[k] * wr[k];
            power += powerRate * (0.5f * e / (float) fac - power);
            const float want = power > kLevellerRms * kLevellerRms ? kLevellerRms / std::sqrt (power) : 1.0f;
            levelled += (want < levelled ? levelDown : levelUp) * (want - levelled);
        }

        // ---- out
        const float wet = mixWet * levelled;
        for (int k = 0; k < fac; ++k)
        {
            yl[k] = bend<70, 20> (outGain * (mixDry * xl[k] + wet * wl[k]));
            yr[k] = bend<70, 20> (outGain * (mixDry * xr[k] + wet * wr[k]));
        }
        outL[i] = bend<90, 8> (dec[0].process (yl));
        outR[i] = bend<90, 8> (dec[1].process (yr));
        peakOut[0] = std::max (peakOut[0], std::fabs (outL[i]));
        peakOut[1] = std::max (peakOut[1], std::fabs (outR[i]));

        // ---- for the panel
        for (int s = 0; s < kNumStages; ++s)
        {
            const auto& S = stages[s];
            peakStage[s] = std::max (peakStage[s], heard[s] * levelled * std::max (S.gainL, S.gainR));
            peakPath[s][PathIn] = std::max (peakPath[s][PathIn], std::fabs (fIn[s] * l + rIn[s] * r));
            peakPath[s][PathLink] = std::max (peakPath[s][PathLink], g[s][0] * heard[stageBefore (s)]);
            peakPath[s][PathFeedback] = std::max (peakPath[s][PathFeedback], g[s][1] * heard[s]);
            peakPath[s][PathBack] = std::max (peakPath[s][PathBack], g[stageBefore (s)][2] * heard[s]);
            barPeak[s] = std::max (barPeak[s], put[s]);
            barPhase[s] += (double) kMemoryBars / (S.delay * sr);
            if (barPhase[s] >= 1.0)
            {
                barPhase[s] = std::min (barPhase[s] - 1.0, 0.999);
                const auto h = barHead[s].load (std::memory_order_relaxed);
                bars[s][(std::size_t) (h & (kBarRing - 1))].store (barPeak[s], std::memory_order_relaxed);
                barHead[s].store (h + 1, std::memory_order_relaxed);
                barPeak[s] = 0.0f;
            }
            // a breakdown's name stays readable for a third of a second (only while there is a sound to break)
            const int e = S.loud > 0.003f ? (int) S.chip.now() : 0;
            if (e != 0 && (eventHeld[s] <= 0 || e == eventShown[s])) { eventShown[s] = e; eventHeld[s] = (int) (0.33 * sr); }
            else if (eventHeld[s] > 0 && --eventHeld[s] == 0) eventShown[s] = 0;
        }
    }

    const float fall = (float) std::exp (-(double) numSamples / (0.15 * sr));
    auto show = [fall] (std::atomic<float>& a, float v) { a.store (std::max (v, a.load (std::memory_order_relaxed) * fall), std::memory_order_relaxed); };
    for (int k = 0; k < 2; ++k)
    {
        show (shownIn[k], peakIn[k]);
        show (shownOut[k], peakOut[k]);
        shownLfo[k].store (lfoOut[k][0], std::memory_order_relaxed);
    }
    shownFollow.store (followOut, std::memory_order_relaxed);
    for (int s = 0; s < kNumStages; ++s)
    {
        shownDelay[s].store ((float) stages[s].delay, std::memory_order_relaxed);
        show (shownPeak[s], peakStage[s]);
        for (int k = 0; k < kNumPaths; ++k) show (shownPath[s][k], peakPath[s][k]);
        shownEvent[s].store (eventShown[s], std::memory_order_relaxed);
    }
}
} // namespace nmw
