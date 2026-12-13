#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters.h"
#include "Matrix.h"
#include "Engine.h"

class PutneyProcessor : public juce::AudioProcessor
{
public:
    PutneyProcessor();

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "The Putney"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    // the factory patch charts are Logic's preset list too
    int getNumPrograms() override;
    int getCurrentProgram() override { return currentPatch; }
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    Matrix::Board board;
    PutneyEngine engine;
    std::atomic<int> patchVersion { 0 };   // bumps when a patch chart is loaded, so the panel refreshes

    float raw (int p) const { return apvts.getRawParameterValue (Params::id (p))->load(); }

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void readSettings();
    EngineSettings settings;
    PinList pins;
    juce::AudioBuffer<float> scratch;
    int pinsVersion = -1;
    int currentPatch = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PutneyProcessor)
};
