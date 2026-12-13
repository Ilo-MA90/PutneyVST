#pragma once
#include <juce_core/juce_core.h>

// Every knob, switch and selector on The Putney. Most dials read 0-10, like the original.
namespace Params
{
enum Index
{
    osc1Freq, osc1Shape, osc1Sine, osc1Saw,
    osc2Freq, osc2Shape, osc2Square, osc2Tri,
    osc3Freq, osc3Shape, osc3Square, osc3Tri,
    noiseColour, noiseLevel,
    ringLevel,
    filterFreq, filterResponse, filterLevel,
    envAttack, envOn, envDecay, envOff, envTrapezoid, envSignal,
    reverbMix, reverbLevel,
    out1Level, out1Filter, out1Pan, out2Level, out2Filter, out2Pan,
    joyX, joyY, joyXRange, joyYRange,
    voiceMode, glide, tune, drift, master,
    seqRun, seqRate, seqSteps, seqTrigger,
    seqPitch1, seqPitch16 = seqPitch1 + 15,
    seqGate1, seqGate16 = seqGate1 + 15,
    count
};

inline juce::String id (int i)
{
    static const char* ids[] = {
        "osc1Freq", "osc1Shape", "osc1Sine", "osc1Saw",
        "osc2Freq", "osc2Shape", "osc2Square", "osc2Tri",
        "osc3Freq", "osc3Shape", "osc3Square", "osc3Tri",
        "noiseColour", "noiseLevel",
        "ringLevel",
        "filterFreq", "filterResponse", "filterLevel",
        "envAttack", "envOn", "envDecay", "envOff", "envTrapezoid", "envSignal",
        "reverbMix", "reverbLevel",
        "out1Level", "out1Filter", "out1Pan", "out2Level", "out2Filter", "out2Pan",
        "joyX", "joyY", "joyXRange", "joyYRange",
        "voiceMode", "glide", "tune", "drift", "master",
        "seqRun", "seqRate", "seqSteps", "seqTrigger" };
    if (i >= seqPitch1 && i <= seqPitch16) return "seqPitch" + juce::String (i - seqPitch1 + 1);
    if (i >= seqGate1 && i <= seqGate16)   return "seqGate" + juce::String (i - seqGate1 + 1);
    return ids[i];
}

inline const juce::StringArray voiceModeNames { "MONO", "POLY" };
inline const juce::StringArray seqRateNames   { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" };
inline constexpr double seqRateBeats[]        { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 };

// dial (0-10) to the real-world value
inline float oscHz (float dial, bool low)   // oscillators 1 and 2: 1 Hz - 10 kHz; oscillator 3: 0.025 - 500 Hz
{
    return low ? 0.025f * std::pow (20000.0f, dial * 0.1f) : std::pow (10.0f, dial * 0.4f);
}
inline float dialForHz (float hz, bool low)
{
    return low ? 10.0f * std::log (hz / 0.025f) / std::log (20000.0f) : 2.5f * std::log10 (hz);
}
inline float filterHz (float dial)   { return 5.0f * std::pow (2000.0f, dial * 0.1f); }          // 5 Hz - 10 kHz
inline float attackSec (float dial)  { return 0.002f * std::pow (500.0f, dial * 0.1f); }         // 2 ms - 1 s
inline float onSec (float dial)      { return 2.5f * std::pow (dial * 0.1f, 2.0f); }             // 0 - 2.5 s
inline float decaySec (float dial)   { return 0.003f * std::pow (5000.0f, dial * 0.1f); }        // 3 ms - 15 s
inline float offSec (float dial)     { return 0.002f * std::pow (5000.0f, dial * 0.1f); }        // 2 ms - 10 s (10 = no repeat)
inline float glideSec (float dial)   { return 2.0f * std::pow (dial * 0.1f, 2.0f); }

inline juce::String noteName (float hz)
{
    const float n = 69.0f + 12.0f * std::log2 (juce::jmax (0.001f, hz) / 440.0f);
    const int ni = juce::roundToInt (n);
    static const char* names[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int cents = juce::roundToInt ((n - (float) ni) * 100.0f);
    return juce::String (names[((ni % 12) + 12) % 12]) + juce::String (ni / 12 - 1) + (cents == 0 ? "" : (cents > 0 ? " +" : " ") + juce::String (cents) + "c");
}
} // namespace Params
