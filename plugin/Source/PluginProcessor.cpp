#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace NmwParams;

namespace
{
    // The order of the fast-access table: the stages' eleven controls each, then these (the same as the control list).
    enum Slot
    {
        sFeed = nmw::kNumStages * kPerStage, sKeepGoing, sBreakdown, sLag,
        sLfo1Rate, sLfo1Shape, sLfo1Sync, sLfo1Spread, sLfo2Rate, sLfo2Shape, sLfo2Sync, sLfo2Spread,
        sFollowGain, sFollowSpeed, sMix, sOut, kSlots
    };
    static_assert (kSlots == kNumControls, "every control has a slot");
}

NoMoreWaitingAudioProcessor::NoMoreWaitingAudioProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "Parameters", createLayout (readout))
{
    int i = 0;
    for (auto* base : getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (base))
            if (i < kNumControls) { prm[i] = rp; p[i++] = apvts.getRawParameterValue (rp->paramID); }
    jassert (i == kNumControls);
    for (int k = 0; k < nmw::kNumStages; ++k) readout->stageSync[k] = p[k * kPerStage + Sync];
    readout->lfoSync[0] = p[sLfo1Sync];
    readout->lfoSync[1] = p[sLfo2Sync];
    // So the panel shows the right numbers even before Logic starts the audio (Logic prepares it again anyway).
    engine.setParams (readParams());
    engine.prepare (48000.0);
}

nmw::Params NoMoreWaitingAudioProcessor::readParams() const
{
    auto v = [this] (int s) { return p[s]->load (std::memory_order_relaxed); };
    auto n = [this] (int s) { return juce::roundToInt (p[s]->load (std::memory_order_relaxed)); };
    auto b = [this] (int s) { return p[s]->load (std::memory_order_relaxed) > 0.5f; };
    nmw::Params P;
    for (int k = 0; k < nmw::kNumStages; ++k)
    {
        const int o = k * kPerStage;
        auto& x = P.stage[k];
        x.linked = b (o + Linked); x.in = v (o + In); x.link = v (o + Link); x.delay = v (o + Delay); x.source = n (o + Source); x.move = v (o + Move);
        x.sync = b (o + Sync); x.feedback = v (o + Feedback); x.back = v (o + Back); x.level = v (o + Level); x.pan = v (o + Pan);
    }
    P.feed = n (sFeed); P.keepGoing = b (sKeepGoing); P.breakdown = v (sBreakdown); P.lag = v (sLag);
    for (int k = 0; k < 2; ++k)
    {
        const int o = k * (sLfo2Rate - sLfo1Rate);
        P.lfoRate[k] = v (o + sLfo1Rate); P.lfoShape[k] = n (o + sLfo1Shape); P.lfoSync[k] = b (o + sLfo1Sync); P.lfoSpread[k] = v (o + sLfo1Spread);
    }
    P.followGain = v (sFollowGain); P.followSpeed = v (sFollowSpeed);
    P.mix = v (sMix); P.out = v (sOut);
    return P;
}

void NoMoreWaitingAudioProcessor::writeParams (const nmw::Params& P)
{
    auto set = [this] (int s, float real)
    {
        auto* r = prm[s];
        const float v = r->convertTo0to1 (real);
        if (std::fabs (r->getValue() - v) > 1.0e-7f) r->setValueNotifyingHost (v);
    };
    auto setOn = [&set] (int s, bool on) { set (s, on ? 1.0f : 0.0f); };
    for (int k = 0; k < nmw::kNumStages; ++k)
    {
        const int o = k * kPerStage;
        const auto& x = P.stage[k];
        setOn (o + Linked, x.linked); set (o + In, x.in); set (o + Link, x.link); set (o + Delay, x.delay); set (o + Source, (float) x.source); set (o + Move, x.move);
        setOn (o + Sync, x.sync); set (o + Feedback, x.feedback); set (o + Back, x.back); set (o + Level, x.level); set (o + Pan, x.pan);
    }
    set (sFeed, (float) P.feed); setOn (sKeepGoing, P.keepGoing); set (sBreakdown, P.breakdown); set (sLag, P.lag);
    for (int k = 0; k < 2; ++k)
    {
        const int o = k * (sLfo2Rate - sLfo1Rate);
        set (o + sLfo1Rate, P.lfoRate[k]); set (o + sLfo1Shape, (float) P.lfoShape[k]); setOn (o + sLfo1Sync, P.lfoSync[k]); set (o + sLfo1Spread, P.lfoSpread[k]);
    }
    set (sFollowGain, P.followGain); set (sFollowSpeed, P.followSpeed);
    set (sMix, P.mix); set (sOut, P.out);
}

void NoMoreWaitingAudioProcessor::setCurrentProgram (int index)
{
    index = juce::jlimit (0, nmw::presets::kNumPresets - 1, index);
    writeParams (nmw::presets::presetParams (index));
    currentPreset = index;
}

void NoMoreWaitingAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.setParams (readParams());
    engine.prepare (sampleRate);
    setLatencySamples (engine.latencySamples());
    const size_t n = (size_t) juce::jmax (samplesPerBlock, 8192);
    for (auto* v : { &inL, &inR, &outL, &outR }) v->assign (n, 0.0f);
}

void NoMoreWaitingAudioProcessor::reset()
{
    engine.setParams (readParams());
    engine.reset();
}

bool NoMoreWaitingAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return (in == mono && out == mono) || (in == mono && out == stereo) || (in == stereo && out == stereo);
}

void NoMoreWaitingAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    midi.clear();
    engine.setParams (readParams());
    {
        // Logic's tempo and song position (120 bpm, free-running, if Logic does not say)
        double bpm = 120.0, ppq = -1.0e9;
        bool playing = false;
        if (auto* ph = getPlayHead())
            if (const auto pos = ph->getPosition())
            {
                bpm = pos->getBpm().orFallback (120.0);
                playing = pos->getIsPlaying();
                if (const auto q = pos->getPpqPosition()) ppq = *q;
            }
        engine.setTransport (bpm, playing, ppq);
        readout->bpm = (bpm > 1.0 && bpm < 2000.0) ? bpm : 120.0;
    }

    const int numIn = getMainBusNumInputChannels(), numOut = getMainBusNumOutputChannels();
    if (numIn == 0 || numOut == 0 || buffer.getNumChannels() < juce::jmax (numIn, numOut)) return;

    // The input and the output share memory, so the input is copied out first (in pieces, whatever block size comes).
    for (int done = 0; done < buffer.getNumSamples();)
    {
        const int n = juce::jmin ((int) inL.size(), buffer.getNumSamples() - done);
        if (n <= 0) return;
        juce::FloatVectorOperations::copy (inL.data(), buffer.getReadPointer (0, done), n);
        if (numIn > 1) juce::FloatVectorOperations::copy (inR.data(), buffer.getReadPointer (1, done), n);
        engine.process (inL.data(), numIn > 1 ? inR.data() : nullptr, outL.data(), outR.data(), n);
        if (numOut == 1)
        {
            auto* o = buffer.getWritePointer (0, done);
            for (int i = 0; i < n; ++i) o[i] = 0.5f * (outL[(size_t) i] + outR[(size_t) i]);
        }
        else
        {
            juce::FloatVectorOperations::copy (buffer.getWritePointer (0, done), outL.data(), n);
            juce::FloatVectorOperations::copy (buffer.getWritePointer (1, done), outR.data(), n);
        }
        done += n;
    }
}

juce::AudioProcessorEditor* NoMoreWaitingAudioProcessor::createEditor()
{
    return new NoMoreWaitingAudioProcessorEditor (*this);
}

void NoMoreWaitingAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("zoom", zoom.load(), nullptr);
    state.setProperty ("preset", currentPreset.load(), nullptr);   // the Preset menu's entry (0 = Init)
    if (auto xml = state.createXml())
    {
        xml->setAttribute ("pluginVersion", JucePlugin_VersionString);
        copyXmlToBinary (*xml, destData);
    }
}

void NoMoreWaitingAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (auto xml = getXmlFromBinary (data, sizeInBytes))
        if (xml->hasTagName (apvts.state.getType()))
        {
            const auto tree = juce::ValueTree::fromXml (*xml);
            apvts.replaceState (tree);
            if (tree.hasProperty ("zoom")) setZoom ((int) tree["zoom"]);
            currentPreset = tree.hasProperty ("preset") ? juce::jlimit (0, nmw::presets::kNumPresets - 1, (int) tree["preset"]) : 0;
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new NoMoreWaitingAudioProcessor();
}
