#pragma once
#include <juce_core/juce_core.h>
#include <cmath>
#include "Matrix.h"
#include "Parameters.h"

// One complete Putney: every module, wired through the matrix one sample at a time.
// (Each destination hears its sources as they were one sample ago, so any patch, loops included, is stable.)

// Everything the voices read from the panel, gathered once per block.
struct VoiceSettings
{
    float oscBaseHz[3] { 261.63f, 261.63f, 5.0f };
    float oscShape[3] { 5.0f, 5.0f, 5.0f };
    float osc1Sine = 0.0f, osc1Saw = 0.0f, osc2Square = 0.0f, osc2Tri = 0.0f, osc3Square = 0.0f, osc3Tri = 0.0f;
    float noiseColour = 5.0f, noiseLevel = 0.0f, ringLevel = 0.0f;
    float filterHz = 1000.0f, filterResponse = 0.0f, filterLevel = 0.0f;
    float attack = 0.01f, on = 0.0f, decay = 0.5f, off = 1.0f; bool repeat = false;
    float trapezoid = 0.0f, signal = 0.0f;
    float reverbMix = 0.5f, reverbLevel = 0.0f;
    float joyX = 0.0f, joyY = 0.0f;   // already scaled by range
    float tuneOct = 0.0f, drift = 0.0f, glideSec = 0.0f;
    float seqCv = 0.0f;               // octaves
    double sampleRate = 44100.0;
};

namespace PutneyDsp
{
inline float polyBlep (float t, float dt)
{
    if (t < dt)        { t /= dt; return t + t - t * t - 1.0f; }
    if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
    return 0.0f;
}

// A TPT one-pole, the building block for the filter and tone controls.
struct OnePole
{
    float s = 0.0f;
    float lp (float x, float g) { const float v = (x - s) * g / (1.0f + g); const float y = v + s; s = y + v; return y; }
};

// The spring: chirpy dispersion (cascaded all-passes) inside a short feedback loop; two springs, summed.
struct Spring
{
    static constexpr int maxDelay = 4096;
    float buf[2][maxDelay] {};
    int pos = 0;
    float ap[2][14] {}, apIn[2][14] {}, apIn2[2][14] {}, ap2[2][14] {};
    OnePole damp[2], hp[2];
    int len[2] { 1500, 1820 };

    void prepare (double sr)
    {
        len[0] = juce::jlimit (64, maxDelay - 1, (int) (sr * 0.0338));
        len[1] = juce::jlimit (64, maxDelay - 1, (int) (sr * 0.0413));
        reset();
    }
    void reset()
    {
        for (auto& b : buf) std::fill (std::begin (b), std::end (b), 0.0f);
        for (int s = 0; s < 2; ++s) for (int i = 0; i < 14; ++i) ap[s][i] = apIn[s][i] = apIn2[s][i] = ap2[s][i] = 0.0f;
        damp[0].s = damp[1].s = hp[0].s = hp[1].s = 0.0f;
    }
    float process (float x, float gDamp, float gHp)
    {
        float out = 0.0f;
        for (int s = 0; s < 2; ++s)
        {
            const int rd = (pos - len[s] + maxDelay) % maxDelay;
            float v = x + buf[s][rd] * 0.72f;
            // second-order-spaced all-passes: the "boing" chirp
            for (int i = 0; i < 14; ++i)
            {
                const float a = 0.62f;
                const float y = -a * v + apIn2[s][i] + a * ap2[s][i];
                apIn2[s][i] = apIn[s][i]; apIn[s][i] = v;
                ap2[s][i] = ap[s][i];     ap[s][i] = y;
                v = y;
            }
            v = damp[s].lp (v, gDamp);
            v -= hp[s].lp (v, gHp);
            buf[s][pos] = std::tanh (v);
            out += v;
        }
        pos = (pos + 1) % maxDelay;
        return out * 0.5f;
    }
};

// The trapezoid: ATTACK up, ON at the top, DECAY down, OFF at the bottom, then round again (unless OFF is at 10).
struct Trapezoid
{
    enum Stage { Idle, Attack, On, Decay, Off };
    Stage stage = Idle;
    float level = 0.0f, timer = 0.0f;

    void trigger() { stage = Attack; timer = 0.0f; }
    bool idle() const { return stage == Idle || (stage == Off && level <= 0.0f); }

    float process (const VoiceSettings& s, bool gate, float decayCv, float dt, bool mayRepeat)
    {
        switch (stage)
        {
            case Idle:
                level = 0.0f;
                if (s.repeat && mayRepeat) trigger();   // with OFF below 10 the trapezoid cycles on its own
                break;
            case Attack:
                level += dt / juce::jmax (0.001f, s.attack);
                if (level >= 1.0f) { level = 1.0f; stage = On; timer = 0.0f; }
                break;
            case On:
                timer += dt;
                if (timer >= s.on && ! gate) { stage = Decay; }
                break;
            case Decay:
            {
                const float d = juce::jlimit (0.002f, 60.0f, s.decay * std::exp2 (decayCv * 2.0f));
                level -= dt / d;
                if (level <= 0.0f) { level = 0.0f; stage = Off; timer = 0.0f; }
                break;
            }
            case Off:
                timer += dt;
                if (s.repeat && mayRepeat && timer >= s.off) trigger();
                break;
        }
        return level;
    }
};
} // namespace PutneyDsp

struct PinList
{
    struct P { int src, dst; float gain; };
    P pins[Matrix::size * Matrix::size];
    int count = 0;
    void build (const Matrix::Board& b)
    {
        count = 0;
        for (int s = 0; s < Matrix::size; ++s)
            for (int d = 0; d < Matrix::size; ++d)
                if (const int p = b.get (s, d)) pins[count++] = { s, d, Matrix::pinGain (p, s, d) };
    }
};

class PutneyVoice
{
public:
    // keyboard state
    int note = -1;
    bool gate = false, active = false, seqOwned = false;
    juce::uint64 age = 0;

    void prepare (double sr, int seed)
    {
        sampleRate = sr;
        rng.setSeed (seed * 7919 + 17);
        spring.prepare (sr);
        reset();
    }
    void reset()
    {
        for (auto& p : phase) p = rng.nextFloat();
        for (auto& s : src) s = 0.0f;
        for (auto& f : flt) f.s = 0.0f;
        for (auto& d : driftState) d = 0.0f;
        fb = 0.0f; env = {}; fade = 0.0f; prevTrig = 0.0f; glidePos = 0.0f; noiseLp.s = noiseHp.s = 0.0f;
        spring.reset();
    }

    void noteOn (int n, float kbdOct, bool legato, bool retrigger)
    {
        note = n; gate = true; active = true; targetKbd = kbdOct;
        if (! legato) glidePos = kbdOct;
        if (retrigger) env.trigger();
        fadeTarget = 1.0f;
    }
    void noteOff() { gate = false; }
    void retrigger() { env.trigger(); }
    void prepareIfIdle() { if (! active) reset(); }
    void hardStart() { active = true; fade = fadeTarget = 1.0f; }

    // render into ch1 / ch2 (summed in). freeRun: the mono voice keeps going even with no key down.
    void render (const VoiceSettings& s, const PinList& pl, float* ch1, float* ch2, int n, bool freeRun, float bendOct,
                 bool extraGate, bool manualTrigger)
    {
        if (! active) return;
        const float dt = 1.0f / (float) sampleRate;
        const float nyq = (float) sampleRate * 0.45f;
        const float glideCoef = s.glideSec > 0.0005f ? 1.0f - std::exp (-dt / (s.glideSec * 0.35f)) : 1.0f;
        const float noiseLpG = std::tan (juce::MathConstants<float>::pi * juce::jlimit (200.0f, nyq, 200.0f * std::pow (60.0f, juce::jmin (1.0f, s.noiseColour / 5.0f))) / (float) sampleRate);
        const float noiseHpG = std::tan (juce::MathConstants<float>::pi * juce::jlimit (5.0f, 6000.0f, 5.0f * std::pow (1200.0f, juce::jmax (0.0f, s.noiseColour - 5.0f) / 5.0f)) / (float) sampleRate);
        const float springDamp = std::tan (juce::MathConstants<float>::pi * 4200.0f / (float) sampleRate);
        const float springHp = std::tan (juce::MathConstants<float>::pi * 160.0f / (float) sampleRate);
        const float k = 9.5f * std::pow (s.filterResponse * 0.1f, 1.4f);
        if (manualTrigger) env.trigger();

        // slow per-oscillator drift: wandering a few cents (DRIFT 10 = about a third of a semitone)
        for (int o = 0; o < 3; ++o)
        {
            driftTarget[o] += (rng.nextFloat() - 0.5f) * 0.25f * (float) n / 512.0f;
            driftTarget[o] = juce::jlimit (-1.0f, 1.0f, driftTarget[o] * 0.995f);
        }

        for (int i = 0; i < n; ++i)
        {
            // --- the matrix: every destination gathers its pinned sources
            float d[Matrix::size] {};
            for (int p = 0; p < pl.count; ++p) d[pl.pins[p].dst] += src[pl.pins[p].src] * pl.pins[p].gain;

            // --- keyboard with glide
            glidePos += (targetKbd - glidePos) * glideCoef;
            const float kbd = glidePos + bendOct;

            // --- oscillators
            float oscOut[6];
            for (int o = 0; o < 3; ++o)
            {
                driftState[o] += (driftTarget[o] - driftState[o]) * 0.00005f;
                const float oct = d[Matrix::dstOsc1Pitch + o] + s.tuneOct + driftState[o] * s.drift * 0.0028f;
                const float hz = juce::jlimit (0.01f, nyq, s.oscBaseHz[o] * std::exp2 (oct));
                const float inc = hz * dt;
                float& ph = phase[o];
                ph += inc; ph -= std::floor (ph);
                const float shape = (s.oscShape[o] - 5.0f) * 0.1f;   // -0.5 .. 0.5
                if (o == 0)
                {
                    // sine with a lean: SHAPE tilts its peak
                    const float kk = 0.5f + shape * 0.9f;
                    const float pw = ph < kk ? 0.5f * ph / kk : 0.5f + 0.5f * (ph - kk) / (1.0f - kk);
                    oscOut[0] = std::sin (juce::MathConstants<float>::twoPi * pw);
                    oscOut[1] = (2.0f * ph - 1.0f) - PutneyDsp::polyBlep (ph, inc);
                }
                else
                {
                    const float pwid = juce::jlimit (0.04f, 0.96f, 0.5f + shape * 0.92f);
                    float sq = ph < pwid ? 1.0f : -1.0f;
                    sq += PutneyDsp::polyBlep (ph, inc);
                    float t2 = ph - pwid; t2 -= std::floor (t2);
                    sq -= PutneyDsp::polyBlep (t2, inc);
                    const float tri = ph < pwid ? -1.0f + 2.0f * ph / pwid : 1.0f - 2.0f * (ph - pwid) / (1.0f - pwid);
                    oscOut[o * 2] = sq; oscOut[o * 2 + 1] = tri;
                }
            }

            // --- noise with colour (dark below 5, bright above)
            float nz = rng.nextFloat() * 2.0f - 1.0f;
            nz = noiseLp.lp (nz, noiseLpG);
            nz -= noiseHp.lp (nz, noiseHpG);
            nz *= s.noiseColour < 5.0f ? 1.0f + (5.0f - s.noiseColour) * 0.5f : 1.0f;

            // --- ring modulator
            const float ring = std::tanh (d[Matrix::dstRingA]) * std::tanh (d[Matrix::dstRingB]) * s.ringLevel * 1.6f;

            // --- the filter: three poles with feedback, rings at RESPONSE 10
            const float fHz = juce::jlimit (5.0f, nyq * 0.9f, s.filterHz * std::exp2 (d[Matrix::dstFilterFreq]));
            const float g = std::tan (juce::MathConstants<float>::pi * fHz / (float) sampleRate);
            float x = std::tanh (d[Matrix::dstFilter] * 0.9f - k * fb);
            for (auto& f : flt) x = f.lp (x, g);
            fb = x;
            const float filtered = x * (1.0f + k * 0.25f) * s.filterLevel;

            // --- envelope: keyboard gate, the TRIGGER button, the sequencer, or a pulse into ENV TRIGGER
            const float trigIn = d[Matrix::dstTrigger];
            if (trigIn > 0.3f && prevTrig <= 0.3f) env.trigger();
            prevTrig = trigIn;
            const bool g8 = gate || extraGate;
            if (g8 && ! lastGate && env.stage != PutneyDsp::Trapezoid::Attack) env.trigger();
            lastGate = g8;
            const float e = env.process (s, g8, d[Matrix::dstDecay], dt, freeRun || g8);
            const float envSig = d[Matrix::dstEnvelope] * e * s.signal;
            const float trap = e * s.trapezoid * 0.4f;   // TRAPEZOID 10 = 4 octaves of sweep

            // --- reverb
            const float mix = juce::jlimit (0.0f, 1.0f, s.reverbMix + d[Matrix::dstReverbMix] * 0.5f);
            const float rin = d[Matrix::dstReverb];
            const float wet = spring.process (rin, springDamp, springHp);
            const float rev = (rin * (1.0f - mix) + wet * mix * 1.8f) * s.reverbLevel;

            // --- voice fade (poly voices end cleanly once their envelope has finished)
            fade += (fadeTarget - fade) * (fadeTarget > fade ? 0.05f : 0.002f);

            ch1[i] += d[Matrix::dstOut1] * juce::jmax (0.0f, 1.0f + d[Matrix::dstOut1Level]) * fade;
            ch2[i] += d[Matrix::dstOut2] * juce::jmax (0.0f, 1.0f + d[Matrix::dstOut2Level]) * fade;

            // --- new sources for the next sample
            src[Matrix::srcOsc1Sine] = oscOut[0] * s.osc1Sine;
            src[Matrix::srcOsc1Saw] = oscOut[1] * s.osc1Saw;
            src[Matrix::srcOsc2Square] = oscOut[2] * s.osc2Square;
            src[Matrix::srcOsc2Tri] = oscOut[3] * s.osc2Tri;
            src[Matrix::srcOsc3Square] = oscOut[4] * s.osc3Square;
            src[Matrix::srcOsc3Tri] = oscOut[5] * s.osc3Tri;
            src[Matrix::srcNoise] = nz * s.noiseLevel;
            src[Matrix::srcRing] = ring;
            src[Matrix::srcFilter] = filtered;
            src[Matrix::srcEnvelope] = envSig;
            src[Matrix::srcTrapezoid] = trap;
            src[Matrix::srcReverb] = rev;
            src[Matrix::srcJoyX] = s.joyX;
            src[Matrix::srcJoyY] = s.joyY;
            src[Matrix::srcKeyboard] = kbd;
            src[Matrix::srcSequencer] = s.seqCv;
        }

        // a poly voice is done when its key is up and its envelope has come to rest
        if (! freeRun)
        {
            if (! gate && ! extraGate && env.idle()) fadeTarget = 0.0f;
            if (fadeTarget == 0.0f && fade < 0.0005f) { active = false; reset(); }
        }
        else fadeTarget = 1.0f;
    }

    float envelopeLevel() const { return env.level; }

private:
    double sampleRate = 44100.0;
    juce::Random rng;
    float phase[3] {};
    float src[Matrix::size] {};
    PutneyDsp::OnePole flt[3], noiseLp, noiseHp;
    float fb = 0.0f;
    PutneyDsp::Trapezoid env;
    PutneyDsp::Spring spring;
    float driftState[3] {}, driftTarget[3] {};
    float targetKbd = 0.0f, glidePos = 0.0f, prevTrig = 0.0f;
    float fade = 0.0f, fadeTarget = 0.0f;
    bool lastGate = false;
};
