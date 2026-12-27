// Every control of No More Waiting, as Logic sees it.
//
// IMPORTANT: these ids, their order, ranges and menu lists were fixed in the first build (0.1.0) and must never change.
// Saved projects and automation refer to them. If something must be added one day, add it at the END with ParameterID
// version 2.
//
// Not controls: Zoom (saved with the project), the Preset menu (Logic's own preset list).

#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <nomorewaiting/Params.h>
#include <atomic>
#include <memory>

namespace NmwParams
{
    // Each stage has these eleven, in this order.
    enum StageControl { Linked = 0, In, Link, Delay, Source, Move, Sync, Feedback, Back, Level, Pan, kPerStage };
    inline constexpr const char* stage[nmw::kNumStages][kPerStage] = {
        { "s1Linked", "s1In", "s1Link", "s1Delay", "s1Source", "s1Move", "s1Sync", "s1Feedback", "s1Back", "s1Level", "s1Pan" },
        { "s2Linked", "s2In", "s2Link", "s2Delay", "s2Source", "s2Move", "s2Sync", "s2Feedback", "s2Back", "s2Level", "s2Pan" },
        { "s3Linked", "s3In", "s3Link", "s3Delay", "s3Source", "s3Move", "s3Sync", "s3Feedback", "s3Back", "s3Level", "s3Pan" },
    };
    inline constexpr const char* feed         = "feed";           // Sum / Split
    inline constexpr const char* keepGoing    = "keepGoing";
    inline constexpr const char* breakdown    = "breakdown";
    inline constexpr const char* lag          = "lag";
    inline constexpr const char* lfoRate[2]   = { "lfo1Rate", "lfo2Rate" };
    inline constexpr const char* lfoShape[2]  = { "lfo1Shape", "lfo2Shape" };
    inline constexpr const char* lfoSync[2]   = { "lfo1Sync", "lfo2Sync" };
    inline constexpr const char* lfoSpread[2] = { "lfo1Spread", "lfo2Spread" };
    inline constexpr const char* followGain   = "followGain";
    inline constexpr const char* followSpeed  = "followSpeed";
    inline constexpr const char* mix          = "mix";
    inline constexpr const char* out          = "out";

    inline constexpr int kNumControls = 49;

    // What the read-outs need to know besides the value itself: whether Sync is on, and Logic's tempo.
    struct ReadoutContext
    {
        std::atomic<float>* stageSync[nmw::kNumStages] = {};
        std::atomic<float>* lfoSync[2] = {};
        std::atomic<double> bpm { 120.0 };
    };

    // The texts Logic shows (and the panel), for the knobs.
    juce::String delayText (float v, bool sync, double bpm);
    juce::String moveText (float v);
    juce::String percentText (float v);
    juce::String levelText (float v);
    juce::String panText (float v);
    juce::String msText (float ms);
    juce::String rateText (float v, bool sync);
    juce::String spreadText (float v);
    juce::String followGainText (float v);

    juce::AudioProcessorValueTreeState::ParameterLayout createLayout (std::shared_ptr<ReadoutContext>);
}
