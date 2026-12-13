#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>

// The patch matrix, after the VCS3: 16 sources down the side (rows 1-16), 16 destinations across (A-P).
// A pin joins a source to a destination. Pins come in three colours, as on the original:
//   IVORY  standard (each one a touch off, like an old resistor)
//   RED    precise: exact, for tuned pitch from the keyboard or sequencer
//   GREEN  gentle: a small amount
namespace Matrix
{
constexpr int size = 16;

enum Source
{
    srcOsc1Sine, srcOsc1Saw, srcOsc2Square, srcOsc2Tri, srcOsc3Square, srcOsc3Tri,
    srcNoise, srcRing, srcFilter, srcEnvelope, srcTrapezoid, srcReverb,
    srcJoyX, srcJoyY, srcKeyboard, srcSequencer
};
enum Dest
{
    dstOut1, dstOut2, dstRingA, dstRingB, dstReverb, dstEnvelope, dstFilter,
    dstOsc1Pitch, dstOsc2Pitch, dstOsc3Pitch, dstFilterFreq, dstDecay, dstReverbMix,
    dstOut1Level, dstOut2Level, dstTrigger
};

inline const char* sourceNames[size] {
    "OSC 1 SINE", "OSC 1 SAW", "OSC 2 SQUARE", "OSC 2 TRIANGLE", "OSC 3 SQUARE", "OSC 3 TRIANGLE",
    "NOISE", "RING MOD", "FILTER", "ENVELOPE", "TRAPEZOID", "REVERB",
    "JOYSTICK X", "JOYSTICK Y", "KEYBOARD", "SEQUENCER" };
inline const char* destNames[size] {
    "OUT 1", "OUT 2", "RING A", "RING B", "REVERB", "ENVELOPE", "FILTER",
    "OSC 1 PITCH", "OSC 2 PITCH", "OSC 3 PITCH", "FILTER FREQ", "DECAY", "REV MIX",
    "OUT 1 LEVEL", "OUT 2 LEVEL", "ENV TRIGGER" };

enum Pin { None = 0, Ivory = 1, Red = 2, Green = 3 };

// how much of the source each pin passes
inline float pinGain (int pin, int src, int dst)
{
    switch (pin)
    {
        case Red:   return 1.0f;
        case Green: return 0.12f;
        case Ivory:
        {
            // a fixed, per-hole tolerance of up to +-1.2%: ivory pins put a little drift in tuned paths
            juce::uint32 h = (juce::uint32) (src * 16 + dst) * 2654435761u;
            h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
            return 1.0f + ((float) (h & 0xffff) / 65535.0f - 0.5f) * 0.024f;
        }
        default:    return 0.0f;
    }
}

struct Board
{
    std::array<std::atomic<juce::uint8>, size * size> pins {};
    std::atomic<int> version { 0 };

    int get (int src, int dst) const noexcept { return pins[(size_t) (src * size + dst)].load (std::memory_order_relaxed); }
    void set (int src, int dst, int pin)      { pins[(size_t) (src * size + dst)].store ((juce::uint8) pin); ++version; }
    void clear()                              { for (auto& p : pins) p.store (0); ++version; }

    // saved as 256 characters, row by row: '.' empty, 'w' ivory, 'r' red, 'g' green
    juce::String toString() const
    {
        juce::String s;
        for (auto& p : pins) s << juce::String::charToString (".wrg"[juce::jlimit (0, 3, (int) p.load())]);
        return s;
    }
    void fromString (const juce::String& s)
    {
        for (int i = 0; i < size * size; ++i)
        {
            const auto c = i < s.length() ? s[i] : '.';
            pins[(size_t) i].store ((juce::uint8) (c == 'w' ? Ivory : c == 'r' ? Red : c == 'g' ? Green : None));
        }
        ++version;
    }
};
} // namespace Matrix
