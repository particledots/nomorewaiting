// No More Waiting engine: the building blocks. Header only, plain C++17.
//
//   softLimit   the limiter every sound passes on its way into a stage (so it sits in every feedback path).
//   SlowLight   a value that follows its target like a light sensor: quick one way, slow the other.
//   Chip        the delay chip: 44,000 one-bit cells with an adaptive delta coder in front and behind (what the PT2399's
//               data sheet describes), the module's two tone filters round it, and the ways it breaks down (Breakdown).
//   LoopTone    trims the bass of what goes round (this plugin's choice; without it the loop sinks into a rumble).
//   largestGain how much one trip round all the paths can give back at most.
//
// The chip, the limiter and the light follower come from Disperson Delayed. New here: the Zipper breakdown, the tone
// filters' places (from this module's schematic), LoopTone and largestGain.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#if defined (__SSE2__) || defined (_M_X64)
 #include <xmmintrin.h>
#endif

namespace nmw
{
    // While one of these exists, numbers too small to matter count as zero (they would make silence slow to work out).
    class NoTinyNumbers
    {
    public:
       #if defined (__SSE2__) || defined (_M_X64)
        NoTinyNumbers() : was (_mm_getcsr()) { _mm_setcsr (was | 0x8040u); }
        ~NoTinyNumbers() { _mm_setcsr (was); }
    private:
        unsigned was;
       #elif defined (__aarch64__) && (defined (__GNUC__) || defined (__clang__))
        NoTinyNumbers() { asm volatile ("mrs %0, fpcr" : "=r" (was)); const std::uint64_t now = was | (1ull << 24); asm volatile ("msr fpcr, %0" : : "r" (now)); }
        ~NoTinyNumbers() { asm volatile ("msr fpcr, %0" : : "r" (was)); }
    private:
        std::uint64_t was = 0;
       #else
        NoTinyNumbers() {}
        ~NoTinyNumbers() {}
       #endif
        NoTinyNumbers (const NoTinyNumbers&) = delete;
        NoTinyNumbers& operator= (const NoTinyNumbers&) = delete;
    };

    inline constexpr double kPi = 3.14159265358979323846;
    inline float onePole (double seconds, double rate) { return (float) (1.0 - std::exp (-1.0 / (std::max (1.0e-6, seconds) * rate))); }
    inline float lowpass (double hz, double rate) { return onePole (1.0 / (2.0 * kPi * hz), rate); }

    struct Random                          // xorshift: the same numbers on every computer
    {
        std::uint32_t s = 0x9E3779B9u;
        std::uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
        float unit() { return (float) (next() >> 8) * (1.0f / 16777216.0f); }           // 0 .. <1
    };

    // From Mimic-Phon (through Anamnesis): exactly linear below 0.8, bends smoothly towards 1.0 and never goes above it.
    inline float softLimit (float x)
    {
        constexpr float knee = 0.8f, room = 1.0f - knee;
        const float a = std::fabs (x);
        if (! (a > knee)) return x;
        const float y = knee + room * std::tanh ((a - knee) / room);
        return x < 0.0f ? -y : y;
    }

    struct SlowLight
    {
        float v = 0.0f, up = 0.1f, down = 0.1f;
        void setTimes (double secondsUp, double secondsDown, double rate) { up = onePole (secondsUp, rate); down = onePole (secondsDown, rate); }
        float to (float target) { v += (target > v ? up : down) * (target - v); return v; }
    };

    // Two 100 Hz high-passes and a gentle cut below 900 Hz. Never louder than what goes in, at any frequency.
    struct LoopTone
    {
        static constexpr double kLowCutHz = 100.0, kShelfHz = 900.0;
        static constexpr float kShelf = 0.35f;
        float a = 0.0f, b = 0.0f, c = 0.0f;
        void reset() { a = b = c = 0.0f; }
        float process (float x, float low, float shelf)
        {
            a += low * (x - a); x -= a;
            b += low * (x - b); x -= b;
            c += shelf * (x - c);
            return x - kShelf * c;
        }
    };

    // The largest gain of the table "how much of stage j goes into stage i" (its Perron root). At 1 or less no sound can
    // grow, whatever the three delay times are.
    inline float largestGain (const float m[3][3])
    {
        constexpr float shift = 0.05f;                                      // so it settles for every table
        float v[3] = { 1.0f, 1.0f, 1.0f }, r = 0.0f;
        for (int k = 0; k < 40; ++k)
        {
            float w[3];
            for (int i = 0; i < 3; ++i) w[i] = 1.0e-9f + m[i][0] * v[0] + m[i][1] * v[1] + m[i][2] * v[2] + shift * v[i];
            r = std::max (w[0], std::max (w[1], w[2]));
            for (int i = 0; i < 3; ++i) v[i] = w[i] / r;
        }
        return std::max (0.0f, r - shift);
    }

    // The adaptive delta coder: each bit says "go up" or "go down"; a run of equal bits makes the steps bigger, a mix makes
    // them smaller. The same circuit rebuilds the sound from the bits. The steps are counted in ticks of the clock, so a
    // slower clock plays the same sound lower and rougher, not louder.
    struct DeltaCoder
    {
        static constexpr float kStepMin = 0.0012f, kStepMax = 0.40f;       // of full scale, for one tick
        float est = 0.0f, steep = 0.0f, step = 0.0f;
        unsigned run = 2;
        void reset() { est = steep = step = 0.0f; run = 2; }
        // "settle": 1 / how many ticks the step size takes to settle.
        void take (bool b, float settle)
        {
            run = ((run << 1) | (b ? 1u : 0u)) & 7u;
            const bool same = run == 7u || run == 0u;
            steep += settle * ((same ? 1.0f : 0.0f) - steep);
            const float s = kStepMin + kStepMax * steep * steep;
            step = b ? s : -s;
        }
        // The integrator between bits: "ticks" is the part of a tick that passes (a small leak keeps it centred).
        void advance (float ticks, float leak) { est += step * ticks; est -= leak * est; }
    };

    class Chip
    {
    public:
        enum Event { None = 0, Slip, Stall, Zipper, Stutter };
        static constexpr double kCells = 44000.0;
        static constexpr double kFastest = 384000.0;       // the clock's ceiling (short delays then use fewer cells)
        static constexpr double kToneHz = 15915.5;         // the schematic's filters: 10k and 1 nF before, 1k and 10 nF after
        static constexpr int kRing = 1 << 18;

        void prepare (double overRate)
        {
            if (bits.empty()) bits.assign (kRing, 0);
            sub = std::max (1, (int) std::lround (kFastest / overRate));
            dt = 1.0 / (overRate * sub);
            ceiling = 0.999 / dt;
            leak = (float) (dt / 0.020);
            tone = lowpass (kToneHz, overRate);
            block = lowpass (32.0, overRate);
            reset();
        }
        void reset()
        {
            in.reset(); out.reset();
            tick = 0; phase = 0.0; before = after = centre = 0.0f;
            eventLeft = 0; event = None; loopLen = 0; clockMul = 1.0f; nextFlip = 500; wobble = 0.0f; stress = 0.0f; inc = 0.1;
        }
        void seed (std::uint32_t s) { rnd.s = s; }

        // About 12,000 times a second ("rate"): the delay time wanted, and how badly the chip is doing (Breakdown, 0 = perfectly).
        void control (double delaySeconds, float breakdown, double rate)
        {
            const double wanted = kCells / delaySeconds;
            const double clock = std::min (wanted, ceiling);
            cells = (int) std::lround (clock * delaySeconds);
            settle = (float) (1.0 / std::max (180.0, 0.004 * clock));                    // 4 ms, or 180 ticks of a slow clock

            // The longer the delay, the more the chip is outside what it was made for, and the more goes wrong.
            const float longness = (float) std::clamp (std::log2 (delaySeconds / 0.2) / std::log2 (15.0), 0.0, 1.0);     // 0.2 s .. 3 s
            stress = breakdown * (0.30f + 0.70f * longness);
            if (event != None && --eventLeft <= 0) { event = None; loopLen = 0; }
            if (event == None && stress > 0.0f)
            {
                const float perSecond = 9.0f * std::pow (stress, 1.6f);
                if (rnd.unit() < perSecond / (float) rate) begin (clock, rate);
            }
            float target = 1.0f;
            if (event == Slip) target = slipTo;
            else if (event == Stall) target = 0.0f;
            else if (event == Zipper)                                       // the clock falls in audible steps, 55 a second
            {
                const float gone = (float) (1.0 - (double) eventLeft / eventLen), steps = (float) (eventLen / rate * 55.0);
                target = std::exp2 (-zipTo * std::floor (gone * steps) / std::max (1.0f, steps));
            }
            if (std::fabs (rate - rateWas) > 0.0) { rateWas = rate; quick = onePole (0.0004, rate); soon = onePole (0.0015, rate); }
            clockMul += (event == Zipper ? quick : soon) * (target - clockMul);        // the clock takes a moment
            if (stress > 0.0f) wobble += 0.01f * ((rnd.unit() - 0.5f) - wobble);                         // a slightly unsteady clock
            else wobble = 0.0f;
            inc = std::min (0.999, clock * std::max (0.0, (double) clockMul * (1.0 + 1.5 * stress * wobble)) * dt);
        }

        // One oversampled sample.
        float process (float x)
        {
            const float d = (float) inc;
            before += tone * (x - before);
            for (int s = 0; s < sub; ++s)
            {
                in.advance (d, leak);
                out.advance (d, leak);
                phase += inc;
                if (phase >= 1.0)
                {
                    phase -= 1.0;
                    const bool b = before > in.est;
                    in.take (b, settle);
                    bits[(std::size_t) (tick & (kRing - 1))] = b ? 1 : 0;
                    ++tick;
                    out.take (fetch(), settle);
                }
            }
            after += tone * (out.est - after);
            centre += block * (after - centre);
            return after - centre;
        }

        Event now() const { return event; }
        float strain() const { return stress; }
        std::uint64_t troubles() const { return count; }

    private:
        // Something goes wrong: the clock slips down, stalls, falls in steps, or a scrap of memory repeats. Always ends by itself.
        void begin (double clock, double rate)
        {
            ++count;
            const float r = rnd.unit(), how = rnd.unit();
            if (r < 0.28f)
            {
                event = Slip;
                slipTo = std::exp2 (-1.0f - 3.0f * stress * rnd.unit());
                eventLeft = (int) (rate * (0.010 + 0.160 * how));
            }
            else if (r < 0.45f)
            {
                event = Stall;
                eventLeft = (int) (rate * (0.015 + (0.05 + 0.45 * stress) * how * how));
            }
            else if (r < 0.68f)
            {
                event = Zipper;
                zipTo = 1.0f + 3.0f * stress * rnd.unit();
                eventLen = eventLeft = std::max (1, (int) (rate * (0.08 + 0.45 * how * stress)));
            }
            else
            {
                event = Stutter;
                const double len = 0.004 + 0.070 * how * how;               // 4 .. 74 ms, two to nine times
                const int times = 2 + (int) (rnd.unit() * (2.0f + 6.0f * stress));
                loopLen = std::max (16, (int) (len * clock));
                loopFrom = tick - cells;
                loopAt = 0;
                eventLeft = (int) (rate * std::min (0.6, len * times));
            }
        }
        bool fetch()
        {
            std::int64_t at = tick - 1 - cells;
            if (event == Stutter && loopLen > 0) { at = loopFrom + loopAt; if (++loopAt >= loopLen) loopAt = 0; }
            if (at < 0 || tick - at >= kRing) return (tick & 1) != 0;       // nothing there yet: the bit pattern of silence
            bool b = bits[(std::size_t) (at & (kRing - 1))] != 0;
            // (only while there is a sound in the memory: forgotten bits of silence would crackle for ever)
            if (stress > 0.0f && out.steep > 0.002f && --nextFlip <= 0)
            {
                b = ! b;                                                    // a cell that forgot
                nextFlip = 1 + (int) (-std::log (1.0f - rnd.unit()) / (0.0002f + 0.030f * stress * stress));
            }
            else if (stress <= 0.0f) nextFlip = 0;
            return b;
        }

        std::vector<std::uint8_t> bits;
        DeltaCoder in, out;
        Random rnd;
        int sub = 2, cells = 44000, eventLeft = 0, eventLen = 1, loopLen = 0, loopAt = 0, nextFlip = 0;
        double rateWas = 0.0;
        float quick = 0.2f, soon = 0.05f;
        double dt = 1.0 / 384000.0, ceiling = 384000.0, phase = 0.0, inc = 0.1;
        std::int64_t tick = 0, loopFrom = 0;
        std::uint64_t count = 0;
        float leak = 0.0f, settle = 1.0f / 180.0f, tone = 1.0f, block = 0.0f, before = 0.0f, after = 0.0f, centre = 0.0f;
        float clockMul = 1.0f, slipTo = 1.0f, zipTo = 1.0f, stress = 0.0f, wobble = 0.0f;
        Event event = None;
    };
} // namespace nmw
