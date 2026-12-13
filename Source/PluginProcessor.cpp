#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "Patches.h"

using namespace Params;

namespace
{
// a VCS3-style dial: 0 to 10, shown with one decimal
std::unique_ptr<juce::AudioParameterFloat> dial (int i, const juce::String& name, float def,
                                                 std::function<juce::String (float, int)> text = {})
{
    auto attrs = juce::AudioParameterFloatAttributes();
    attrs = text ? attrs.withStringFromValueFunction (text)
                 : attrs.withStringFromValueFunction ([] (float v, int) { return juce::String (v, 1); });
    return std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id (i), 1 }, name, juce::NormalisableRange<float> (0.0f, 10.0f), def, attrs);
}

juce::String hzText (float hz)
{
    return (hz < 10.0f ? juce::String (hz, 2) + " Hz" : hz < 1000.0f ? juce::String (hz, 1) + " Hz" : juce::String (hz / 1000.0f, 2) + " kHz");
}
juce::String secText (float s) { return s < 1.0f ? juce::String (juce::roundToInt (s * 1000.0f)) + " ms" : juce::String (s, 2) + " s"; }

float level (float dial)  { return std::pow (dial * 0.1f, 1.5f); }   // how the level dials feel
}

PutneyProcessor::PutneyProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "PUTNEY", createLayout())
{
    setCurrentProgram (0);
}

juce::AudioProcessorValueTreeState::ParameterLayout PutneyProcessor::createLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;
    auto oscFreq = [] (bool low) { return [low] (float v, int) { const float hz = oscHz (v, low); return hzText (hz) + (low ? juce::String() : "  " + noteName (hz)); }; };

    p.push_back (dial (osc1Freq, "Osc 1 Frequency", dialForHz (261.6256f, false), oscFreq (false)));
    p.push_back (dial (osc1Shape, "Osc 1 Shape", 5.0f));
    p.push_back (dial (osc1Sine, "Osc 1 Sine Level", 0.0f));
    p.push_back (dial (osc1Saw, "Osc 1 Saw Level", 8.0f));
    p.push_back (dial (osc2Freq, "Osc 2 Frequency", dialForHz (262.4f, false), oscFreq (false)));
    p.push_back (dial (osc2Shape, "Osc 2 Shape", 5.0f));
    p.push_back (dial (osc2Square, "Osc 2 Square Level", 6.0f));
    p.push_back (dial (osc2Tri, "Osc 2 Triangle Level", 0.0f));
    p.push_back (dial (osc3Freq, "Osc 3 Frequency", dialForHz (5.0f, true), oscFreq (true)));
    p.push_back (dial (osc3Shape, "Osc 3 Shape", 5.0f));
    p.push_back (dial (osc3Square, "Osc 3 Square Level", 0.0f));
    p.push_back (dial (osc3Tri, "Osc 3 Triangle Level", 5.0f));
    p.push_back (dial (noiseColour, "Noise Colour", 5.0f, [] (float v, int) { return v < 4.9f ? "Dark " + juce::String (v, 1) : v > 5.1f ? "Bright " + juce::String (v, 1) : juce::String ("White"); }));
    p.push_back (dial (noiseLevel, "Noise Level", 0.0f));
    p.push_back (dial (ringLevel, "Ring Mod Level", 0.0f));
    p.push_back (dial (filterFreq, "Filter Frequency", 5.0f, [] (float v, int) { return hzText (filterHz (v)); }));
    p.push_back (dial (filterResponse, "Filter Response", 4.0f));
    p.push_back (dial (filterLevel, "Filter Level", 9.0f));
    p.push_back (dial (envAttack, "Attack", 1.0f, [] (float v, int) { return secText (attackSec (v)); }));
    p.push_back (dial (envOn, "On", 0.0f, [] (float v, int) { return secText (onSec (v)); }));
    p.push_back (dial (envDecay, "Decay", 4.0f, [] (float v, int) { return secText (decaySec (v)); }));
    p.push_back (dial (envOff, "Off", 10.0f, [] (float v, int) { return v > 9.95f ? juce::String ("No repeat") : secText (offSec (v)); }));
    p.push_back (dial (envTrapezoid, "Trapezoid Level", 6.0f));
    p.push_back (dial (envSignal, "Envelope Signal Level", 9.0f));
    p.push_back (dial (reverbMix, "Reverb Mix", 3.0f));
    p.push_back (dial (reverbLevel, "Reverb Level", 0.0f));
    p.push_back (dial (out1Level, "Output 1 Level", 7.0f));
    p.push_back (dial (out1Filter, "Output 1 Filter", 5.0f));
    p.push_back (dial (out1Pan, "Output 1 Pan", 3.0f));
    p.push_back (dial (out2Level, "Output 2 Level", 7.0f));
    p.push_back (dial (out2Filter, "Output 2 Filter", 5.0f));
    p.push_back (dial (out2Pan, "Output 2 Pan", 7.0f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id (joyX), 1 }, "Joystick X", juce::NormalisableRange<float> (-1.0f, 1.0f), 0.0f));
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id (joyY), 1 }, "Joystick Y", juce::NormalisableRange<float> (-1.0f, 1.0f), 0.0f));
    p.push_back (dial (joyXRange, "Joystick X Range", 5.0f));
    p.push_back (dial (joyYRange, "Joystick Y Range", 5.0f));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id (voiceMode), 1 }, "Voice Mode", voiceModeNames, 0));
    p.push_back (dial (glide, "Glide", 0.0f, [] (float v, int) { return v < 0.05f ? juce::String ("Off") : secText (glideSec (v)); }));
    p.push_back (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { id (tune), 1 }, "Tune", juce::NormalisableRange<float> (-100.0f, 100.0f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel ("cents").withStringFromValueFunction ([] (float v, int) { return (v > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " cents"; })));
    p.push_back (dial (drift, "Drift", 2.0f));
    p.push_back (dial (master, "Master", 7.0f));
    p.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id (seqRun), 1 }, "Sequencer Run", false));
    p.push_back (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { id (seqRate), 1 }, "Sequencer Rate", seqRateNames, 3));
    p.push_back (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id (seqSteps), 1 }, "Sequencer Steps", 1, 16, 8));
    p.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id (seqTrigger), 1 }, "Sequencer Triggers Envelope", true));
    for (int k = 0; k < 16; ++k)
        p.push_back (std::make_unique<juce::AudioParameterInt> (juce::ParameterID { id (seqPitch1 + k), 1 }, "Step " + juce::String (k + 1) + " Pitch", -12, 12, 0,
            juce::AudioParameterIntAttributes().withStringFromValueFunction ([] (int v, int) { return (v > 0 ? "+" : "") + juce::String (v) + " st"; })));
    for (int k = 0; k < 16; ++k)
        p.push_back (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { id (seqGate1 + k), 1 }, "Step " + juce::String (k + 1) + " On", true));
    return { p.begin(), p.end() };
}

bool PutneyProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
}

void PutneyProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    engine.prepare (sampleRate);
    settings.voice.sampleRate = sampleRate;
    scratch.setSize (2, juce::jmax (512, samplesPerBlock));
}

void PutneyProcessor::readSettings()
{
    auto& v = settings.voice;
    v.oscBaseHz[0] = oscHz (raw (osc1Freq), false);
    v.oscBaseHz[1] = oscHz (raw (osc2Freq), false);
    v.oscBaseHz[2] = oscHz (raw (osc3Freq), true);
    v.oscShape[0] = raw (osc1Shape); v.oscShape[1] = raw (osc2Shape); v.oscShape[2] = raw (osc3Shape);
    v.osc1Sine = level (raw (osc1Sine)); v.osc1Saw = level (raw (osc1Saw));
    v.osc2Square = level (raw (osc2Square)); v.osc2Tri = level (raw (osc2Tri));
    v.osc3Square = level (raw (osc3Square)); v.osc3Tri = level (raw (osc3Tri));
    v.noiseColour = raw (noiseColour); v.noiseLevel = level (raw (noiseLevel));
    v.ringLevel = level (raw (ringLevel));
    v.filterHz = filterHz (raw (filterFreq)); v.filterResponse = raw (filterResponse); v.filterLevel = level (raw (filterLevel));
    v.attack = attackSec (raw (envAttack)); v.on = onSec (raw (envOn)); v.decay = decaySec (raw (envDecay));
    v.off = offSec (raw (envOff)); v.repeat = raw (envOff) < 9.95f;
    v.trapezoid = raw (envTrapezoid) * 0.1f; v.signal = level (raw (envSignal));
    v.reverbMix = raw (reverbMix) * 0.1f; v.reverbLevel = level (raw (reverbLevel));
    v.joyX = raw (joyX) * raw (joyXRange) * 0.2f;
    v.tuneOct = raw (tune) / 1200.0f; v.drift = raw (drift); v.glideSec = glideSec (raw (glide));

    settings.joyYBase = raw (joyY) * raw (joyYRange) * 0.2f;
    settings.joyYScale = raw (joyYRange) * 0.2f;
    settings.poly = raw (voiceMode) > 0.5f;
    settings.out1Level = level (raw (out1Level)); settings.out2Level = level (raw (out2Level));
    settings.out1Tone = raw (out1Filter); settings.out2Tone = raw (out2Filter);
    settings.out1Pan = raw (out1Pan) * 0.1f; settings.out2Pan = raw (out2Pan) * 0.1f;
    settings.master = std::pow (raw (master) * 0.1f, 2.0f) * 1.4f;
    settings.seqRun = raw (seqRun) > 0.5f;
    settings.seqTrigger = raw (seqTrigger) > 0.5f;
    settings.seqSteps = juce::roundToInt (raw (seqSteps));
    settings.seqRateBeats = seqRateBeats[juce::jlimit (0, 5, juce::roundToInt (raw (seqRate)))];
    for (int k = 0; k < 16; ++k)
    {
        settings.seqPitch[k] = raw (seqPitch1 + k);
        settings.seqGate[k] = raw (seqGate1 + k) > 0.5f;
    }
}

void PutneyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    readSettings();
    if (board.version.load() != pinsVersion) { pinsVersion = board.version.load(); pins.build (board); }

    HostClock clock;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            clock.playing = pos->getIsPlaying();
            if (auto b = pos->getBpm()) clock.bpm = *b;
            if (auto q = pos->getPpqPosition()) clock.ppq = *q;
        }

    if (scratch.getNumSamples() < buffer.getNumSamples()) scratch.setSize (2, buffer.getNumSamples(), false, false, true);   // only if the host lied
    juce::AudioBuffer<float> stereo (scratch.getArrayOfWritePointers(), 2, buffer.getNumSamples());
    engine.beginBlock (clock);
    engine.process (settings, pins, clock, stereo, midi);
    if (buffer.getNumChannels() >= 2)
    {
        buffer.copyFrom (0, 0, stereo, 0, 0, buffer.getNumSamples());
        buffer.copyFrom (1, 0, stereo, 1, 0, buffer.getNumSamples());
        for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear (ch, 0, buffer.getNumSamples());
    }
    else if (buffer.getNumChannels() == 1)
    {
        buffer.copyFrom (0, 0, stereo, 0, 0, buffer.getNumSamples());
        buffer.addFrom (0, 0, stereo, 1, 0, buffer.getNumSamples());
        buffer.applyGain (0, 0, buffer.getNumSamples(), 0.5f);
    }
}

int PutneyProcessor::getNumPrograms() { return (int) Patches::all().size(); }

const juce::String PutneyProcessor::getProgramName (int index)
{
    const auto& all = Patches::all();
    return juce::isPositiveAndBelow (index, (int) all.size()) ? juce::String (all[(size_t) index].name) : juce::String();
}

void PutneyProcessor::setCurrentProgram (int index)
{
    const auto& all = Patches::all();
    if (! juce::isPositiveAndBelow (index, (int) all.size())) return;
    currentPatch = index;
    const auto& patch = all[(size_t) index];
    // every control back to where it starts, then the chart's settings
    for (int i = 0; i < Params::count; ++i)
        if (auto* p = apvts.getParameter (id (i)))
            if (i != voiceMode && i != master && i != tune)   // leave how you play it alone
                p->setValueNotifyingHost (p->getDefaultValue());
    for (const auto& [param, value] : patch.values)
        if (auto* p = apvts.getParameter (id (param)))
            p->setValueNotifyingHost (p->convertTo0to1 (value));
    board.clear();
    for (const auto& pin : patch.pins) board.set (pin.src, pin.dst, pin.colour);
    ++patchVersion;
}

void PutneyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.setProperty ("matrix", board.toString(), nullptr);
    state.setProperty ("patch", currentPatch, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary (*xml, dest);
}

void PutneyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
        if (xml->hasTagName (apvts.state.getType()))
        {
            auto state = juce::ValueTree::fromXml (*xml);
            board.fromString (state.getProperty ("matrix", juce::String()).toString());
            currentPatch = (int) state.getProperty ("patch", 0);
            apvts.replaceState (state);
            ++patchVersion;
        }
}

juce::AudioProcessorEditor* PutneyProcessor::createEditor() { return new PutneyEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PutneyProcessor(); }
