#pragma once
#include <vector>
#include <utility>
#include "Matrix.h"
#include "Parameters.h"

// Factory patch charts: starting points, the way EMS printed patch charts for the VCS3.
// Each sets every control back to its default, then the ones listed, and puts in its pins.
namespace Patches
{
struct PinSpec { int src, dst, colour; };
struct Patch
{
    const char* name;
    std::vector<PinSpec> pins;
    std::vector<std::pair<int, float>> values;   // parameter, value (as shown on the dial)
};

inline const std::vector<Patch>& all()
{
    using namespace Matrix;
    using namespace Params;
    static const std::vector<Patch> list {
        { "KEYBOARD SYNTH",
          { { srcKeyboard, dstOsc1Pitch, Red }, { srcKeyboard, dstOsc2Pitch, Red }, { srcKeyboard, dstFilterFreq, Red },
            { srcOsc1Saw, dstFilter, Ivory }, { srcOsc2Square, dstFilter, Ivory }, { srcFilter, dstEnvelope, Ivory },
            { srcEnvelope, dstOut1, Ivory }, { srcEnvelope, dstOut2, Ivory }, { srcTrapezoid, dstFilterFreq, Ivory } },
          {} },

        { "RING BELLS",
          { { srcKeyboard, dstOsc1Pitch, Red }, { srcKeyboard, dstOsc2Pitch, Red },
            { srcOsc1Sine, dstRingA, Ivory }, { srcOsc2Tri, dstRingB, Ivory }, { srcRing, dstEnvelope, Ivory },
            { srcEnvelope, dstOut1, Ivory }, { srcEnvelope, dstOut2, Ivory }, { srcEnvelope, dstReverb, Ivory },
            { srcReverb, dstOut1, Green }, { srcReverb, dstOut2, Green } },
          { { osc1Sine, 9.0f }, { osc1Saw, 0.0f }, { osc2Square, 0.0f }, { osc2Tri, 9.0f }, { osc2Freq, 7.32f }, { ringLevel, 8.0f },
            { envAttack, 0.0f }, { envDecay, 6.5f }, { reverbLevel, 7.0f }, { reverbMix, 6.0f } } },

        { "WIND AND SURF",
          { { srcNoise, dstFilter, Ivory }, { srcFilter, dstEnvelope, Ivory }, { srcEnvelope, dstOut1, Ivory }, { srcEnvelope, dstOut2, Ivory },
            { srcOsc3Tri, dstFilterFreq, Ivory }, { srcJoyX, dstFilterFreq, Ivory }, { srcJoyY, dstOut2Level, Ivory },
            { srcEnvelope, dstReverb, Ivory }, { srcReverb, dstOut1, Green }, { srcReverb, dstOut2, Green } },
          { { noiseLevel, 8.0f }, { noiseColour, 4.0f }, { osc3Freq, 2.4f }, { osc3Tri, 7.0f }, { osc1Saw, 0.0f }, { osc2Square, 0.0f },
            { filterFreq, 6.2f }, { filterResponse, 6.5f }, { envAttack, 6.0f }, { envOn, 8.0f }, { envDecay, 7.0f }, { envOff, 7.5f },
            { reverbLevel, 6.0f } } },

        { "SPACE DRONE",
          { { srcOsc1Sine, dstOut1, Ivory }, { srcOsc2Tri, dstOut2, Ivory }, { srcOsc3Tri, dstOsc1Pitch, Green }, { srcOsc3Square, dstOsc2Pitch, Green },
            { srcOsc1Sine, dstReverb, Ivory }, { srcReverb, dstOut1, Ivory }, { srcReverb, dstOut2, Ivory }, { srcKeyboard, dstOsc1Pitch, Red },
            { srcKeyboard, dstOsc2Pitch, Red } },
          { { osc1Sine, 6.0f }, { osc1Saw, 0.0f }, { osc2Square, 0.0f }, { osc2Tri, 5.0f }, { osc2Freq, 6.80f }, { osc3Freq, 3.2f },
            { osc3Tri, 6.0f }, { osc3Square, 4.0f }, { reverbLevel, 6.0f }, { reverbMix, 7.0f }, { drift, 6.0f }, { out1Level, 5.0f }, { out2Level, 5.0f } } },

        { "LASER ZAPS",
          { { srcTrapezoid, dstOsc1Pitch, Ivory }, { srcOsc1Saw, dstEnvelope, Ivory }, { srcEnvelope, dstOut1, Ivory }, { srcEnvelope, dstOut2, Ivory },
            { srcKeyboard, dstOsc1Pitch, Red }, { srcEnvelope, dstReverb, Green }, { srcReverb, dstOut1, Ivory }, { srcReverb, dstOut2, Ivory } },
          { { osc1Freq, 6.9f }, { osc2Square, 0.0f }, { envAttack, 0.0f }, { envDecay, 3.5f }, { envTrapezoid, 9.0f }, { envSignal, 8.0f },
            { reverbLevel, 6.0f } } },

        { "RUNNING SEQUENCE",
          { { srcSequencer, dstOsc1Pitch, Red }, { srcSequencer, dstOsc2Pitch, Red }, { srcKeyboard, dstOsc1Pitch, Red }, { srcKeyboard, dstOsc2Pitch, Red },
            { srcOsc1Saw, dstFilter, Ivory }, { srcOsc2Square, dstFilter, Ivory }, { srcFilter, dstEnvelope, Ivory },
            { srcEnvelope, dstOut1, Ivory }, { srcEnvelope, dstOut2, Ivory }, { srcTrapezoid, dstFilterFreq, Ivory },
            { srcOsc3Tri, dstFilterFreq, Ivory }, { srcEnvelope, dstReverb, Green }, { srcReverb, dstOut1, Green }, { srcReverb, dstOut2, Green } },
          { { seqRun, 1.0f }, { seqRate, 3.0f }, { seqSteps, 8.0f }, { osc3Freq, 2.0f }, { osc3Tri, 6.0f }, { envAttack, 0.0f }, { envDecay, 3.0f },
            { filterResponse, 6.0f }, { reverbLevel, 5.0f },
            { seqPitch1, 0.0f }, { seqPitch1 + 1, 0.0f }, { seqPitch1 + 2, 12.0f }, { seqPitch1 + 3, 0.0f },
            { seqPitch1 + 4, 7.0f }, { seqPitch1 + 5, 10.0f }, { seqPitch1 + 6, 12.0f }, { seqPitch1 + 7, 3.0f } } },

        { "SPRING DRIPS",
          { { srcOsc1Sine, dstEnvelope, Ivory }, { srcEnvelope, dstReverb, Ivory }, { srcReverb, dstOut1, Ivory }, { srcReverb, dstOut2, Ivory },
            { srcOsc3Square, dstOsc1Pitch, Green }, { srcKeyboard, dstOsc1Pitch, Red } },
          { { osc1Sine, 8.0f }, { osc1Saw, 0.0f }, { osc2Square, 0.0f }, { osc3Freq, 4.6f }, { osc3Square, 8.0f },
            { envAttack, 0.0f }, { envDecay, 1.8f }, { envOff, 5.5f }, { reverbMix, 8.5f }, { reverbLevel, 8.0f } } },

        { "JOYSTICK LEAD",
          { { srcKeyboard, dstOsc1Pitch, Red }, { srcKeyboard, dstOsc2Pitch, Red }, { srcKeyboard, dstFilterFreq, Red },
            { srcJoyX, dstOsc1Pitch, Green }, { srcJoyX, dstOsc2Pitch, Green }, { srcJoyY, dstFilterFreq, Ivory },
            { srcOsc1Saw, dstFilter, Ivory }, { srcOsc2Square, dstFilter, Ivory }, { srcFilter, dstEnvelope, Ivory },
            { srcEnvelope, dstOut1, Ivory }, { srcEnvelope, dstOut2, Ivory } },
          { { glide, 3.5f }, { envAttack, 2.0f }, { envDecay, 5.0f }, { envOn, 3.0f }, { filterResponse, 6.5f }, { filterFreq, 4.5f },
            { joyYRange, 8.0f } } },

        { "EMPTY MATRIX", {}, {} },
    };
    return list;
}
} // namespace Patches
