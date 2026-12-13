#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include "Voice.h"

// Everything around the voices: the keyboard (mono or poly), the sequencer, the two output channels,
// and a little tap for the oscilloscope.
struct EngineSettings
{
    VoiceSettings voice;
    bool poly = false;
    float out1Level = 0.7f, out2Level = 0.7f, out1Tone = 5.0f, out2Tone = 5.0f, out1Pan = 0.3f, out2Pan = 0.7f;
    float master = 0.7f;
    float joyYBase = 0.0f, joyYScale = 0.0f;   // the mod wheel pushes the joystick up
    bool seqRun = false, seqTrigger = true;
    int seqSteps = 8;
    double seqRateBeats = 0.25;
    float seqPitch[16] {};
    bool seqGate[16] {};
};

struct HostClock
{
    bool playing = false;
    double ppq = 0.0, bpm = 120.0;
};

class PutneyEngine
{
public:
    static constexpr int maxVoices = 8;
    static constexpr int scopeSize = 4096;

    void prepare (double sr)
    {
        sampleRate = sr;
        for (int v = 0; v < maxVoices; ++v) voices[v].prepare (sr, v + 1);
        tone[0] = tone[1] = {};
        dc[0] = dc[1] = 0.0f; dcIn[0] = dcIn[1] = 0.0f;
        freePpq = 0.0;
        held.clear();
    }

    void triggerEnvelope() { manualTrigger.store (true); }

    // the scope reads the last few thousand output samples from here
    float scope[scopeSize] {};
    std::atomic<int> scopeWrite { 0 };
    std::atomic<int> seqStepShown { -1 };
    std::atomic<float> envShown { 0.0f };

    void process (EngineSettings& s, const PinList& pins, const HostClock& clock, juce::AudioBuffer<float>& out, juce::MidiBuffer& midi)
    {
        const int n = out.getNumSamples();
        out.clear();
        if (s.poly != wasPoly) { allOff(); wasPoly = s.poly; }

        // keep the mono voice running all the time, like the real thing
        if (! s.poly && ! voices[0].active) voices[0].hardStart();

        int pos = 0;
        for (const auto meta : midi)
        {
            const int at = juce::jlimit (0, n, meta.samplePosition);
            renderSlice (s, pins, clock, out, pos, at - pos);
            pos = at;
            handleMidi (s, meta.getMessage());
        }
        renderSlice (s, pins, clock, out, pos, n - pos);
    }

private:
    void handleMidi (const EngineSettings& s, const juce::MidiMessage& m)
    {
        if (m.isNoteOn())
        {
            const int note = m.getNoteNumber();
            held.removeAllInstancesOf (note);
            held.add (note);
            if (s.poly)
            {
                auto& v = freeVoice();
                v.prepareIfIdle();
                v.age = ++ageCounter;
                v.noteOn (note, kbdOct (note), false, true);
                v.seqOwned = false;
            }
            else
            {
                const bool legato = held.size() > 1;
                voices[0].noteOn (note, kbdOct (note), legato || s.voice.glideSec > 0.0005f, ! legato);   // glide slides between notes
            }
        }
        else if (m.isNoteOff())
        {
            const int note = m.getNoteNumber();
            held.removeAllInstancesOf (note);
            if (s.poly)
            {
                for (auto& v : voices)
                    if (v.active && v.gate && v.note == note && ! v.seqOwned) v.noteOff();
            }
            else
            {
                if (held.isEmpty()) voices[0].noteOff();
                else voices[0].noteOn (held.getLast(), kbdOct (held.getLast()), true, false);   // back to the last key still down
            }
        }
        else if (m.isPitchWheel())
            bendOct = (float) (m.getPitchWheelValue() - 8192) / 8192.0f * (2.0f / 12.0f);
        else if (m.isController() && m.getControllerNumber() == 1)
            modWheel = (float) m.getControllerValue() / 127.0f;
        else if (m.isAllNotesOff() || m.isAllSoundOff())
            allOff();
    }

    static float kbdOct (int note) { return (float) (note - 60) / 12.0f; }   // middle C = 0

    PutneyVoice& freeVoice()
    {
        for (auto& v : voices) if (! v.active) return v;
        PutneyVoice* oldest = &voices[0];
        for (auto& v : voices) if (! v.gate && v.age < oldest->age) oldest = &v;   // a released voice first
        if (oldest->gate) for (auto& v : voices) if (v.age < oldest->age) oldest = &v;
        return *oldest;
    }

    void allOff()
    {
        held.clear();
        for (auto& v : voices) { v.noteOff(); v.active = false; v.reset(); }
    }

    void renderSlice (EngineSettings& s, const PinList& pins, const HostClock& clock, juce::AudioBuffer<float>& out, int start, int len)
    {
        if (len <= 0) return;
        const bool manual = manualTrigger.exchange (false);
        float* L = out.getWritePointer (0, start);
        float* R = out.getNumChannels() > 1 ? out.getWritePointer (1, start) : nullptr;

        // render in short chunks so the sequencer steps land within a millisecond or so
        for (int done = 0; done < len; )
        {
            const int chunk = juce::jmin (32, len - done);
            const bool seqGateNow = runSequencer (s, clock, chunk);
            s.voice.joyY = juce::jlimit (-2.0f, 2.0f, s.joyYBase + modWheel * s.joyYScale);

            juce::FloatVectorOperations::clear (ch1, chunk);
            juce::FloatVectorOperations::clear (ch2, chunk);
            if (s.poly)
            {
                // the sequencer plays its own voice when nothing is held
                if (s.seqRun && s.seqTrigger)
                {
                    if (seqGateNow && ! lastSeqGate)
                    {
                        bool any = false;
                        for (auto& v : voices) if (v.active && v.gate) { any = true; v.retrigger(); }
                        if (! any)
                        {
                            auto& v = freeVoice();
                            v.prepareIfIdle();
                            v.age = ++ageCounter;
                            v.noteOn (60, 0.0f, false, true);
                            v.seqOwned = true;
                        }
                    }
                    if (! seqGateNow && lastSeqGate)
                        for (auto& v : voices) if (v.seqOwned && v.gate) v.noteOff();
                }
                for (auto& v : voices) v.render (s.voice, pins, ch1, ch2, chunk, false, bendOct, false, manual && done == 0);
            }
            else
            {
                const bool extra = s.seqRun && s.seqTrigger && seqGateNow;
                voices[0].render (s.voice, pins, ch1, ch2, chunk, true, bendOct, extra, manual && done == 0);
            }
            lastSeqGate = seqGateNow;
            envShown.store (s.poly ? 0.0f : voices[0].envelopeLevel());

            // the two output channels: level, a tone control (darker below 5, thinner above) and pan
            const float outGain = s.master * (s.poly ? 1.0f : 1.8f);   // poly stacks several voices: give it headroom
            for (int i = 0; i < chunk; ++i)
            {
                const float a = shapeTone (0, ch1[i], s.out1Tone) * s.out1Level;
                const float b = shapeTone (1, ch2[i], s.out2Tone) * s.out2Level;
                float l = a * std::cos (s.out1Pan * juce::MathConstants<float>::halfPi) + b * std::cos (s.out2Pan * juce::MathConstants<float>::halfPi);
                float r = a * std::sin (s.out1Pan * juce::MathConstants<float>::halfPi) + b * std::sin (s.out2Pan * juce::MathConstants<float>::halfPi);
                l = dcBlock (0, l) * outGain; r = dcBlock (1, r) * outGain;
                l = std::tanh (l * 0.9f) / 0.9f; r = std::tanh (r * 0.9f) / 0.9f;   // soft limit, never harsh
                L[done + i] = l;
                if (R != nullptr) R[done + i] = r;
                const int w = scopeWrite.load (std::memory_order_relaxed);
                scope[w] = 0.5f * (l + r);
                scopeWrite.store ((w + 1) % scopeSize, std::memory_order_relaxed);
            }
            done += chunk;
        }
    }

    float shapeTone (int c, float x, float dial)
    {
        auto& t = tone[c];
        if (std::abs (dial - 5.0f) < 0.05f) return x;
        if (dial < 5.0f)
        {
            const float hz = 500.0f * std::pow (40.0f, dial / 5.0f);   // 500 Hz .. 20 kHz
            const float g = std::tan (juce::MathConstants<float>::pi * juce::jmin (hz, (float) sampleRate * 0.45f) / (float) sampleRate);
            return t.lp (x, g);
        }
        const float hz = 10.0f * std::pow (200.0f, (dial - 5.0f) / 5.0f);   // 10 Hz .. 2 kHz
        const float g = std::tan (juce::MathConstants<float>::pi * hz / (float) sampleRate);
        return x - t.lp (x, g);
    }

    float dcBlock (int c, float x)
    {
        const float y = x - dcIn[c] + 0.9995f * dc[c];
        dcIn[c] = x; dc[c] = y;
        return y;
    }

    // a 16-step sequencer: follows Logic's beat when it's playing, free-runs at Logic's tempo otherwise
    bool runSequencer (EngineSettings& s, const HostClock& clock, int chunk)
    {
        if (! s.seqRun) { seqStepShown.store (-1); s.voice.seqCv = 0.0f; return false; }
        double ppq;
        if (clock.playing) { ppq = clock.ppq + (double) chunkOffset / sampleRate * clock.bpm / 60.0; }
        else ppq = freePpq;
        freePpq += (double) chunk / sampleRate * clock.bpm / 60.0;
        chunkOffset += chunk;

        const int steps = juce::jlimit (1, 16, s.seqSteps);
        const double stepPos = ppq / s.seqRateBeats;
        const auto stepIndex = (juce::int64) std::floor (stepPos);
        const int step = (int) (((stepIndex % steps) + steps) % steps);
        const double within = stepPos - std::floor (stepPos);
        seqStepShown.store (step);
        s.voice.seqCv = s.seqPitch[step] / 12.0f;
        return s.seqGate[step] && within < 0.5;
    }

public:
    void beginBlock (const HostClock& clock)
    {
        chunkOffset = 0;
        if (clock.playing) freePpq = clock.ppq;
    }

private:
    double sampleRate = 44100.0;
    PutneyVoice voices[maxVoices];
    juce::Array<int> held;
    juce::uint64 ageCounter = 0;
    float bendOct = 0.0f, modWheel = 0.0f;
    float ch1[32] {}, ch2[32] {};
    PutneyDsp::OnePole tone[2];
    float dc[2] {}, dcIn[2] {};
    bool wasPoly = false, lastSeqGate = false;
    std::atomic<bool> manualTrigger { false };
    double freePpq = 0.0;
    int chunkOffset = 0;
};
