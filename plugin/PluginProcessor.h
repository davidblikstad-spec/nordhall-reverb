#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "NordhallReverb.h"

class NordhallProcessor final : public juce::AudioProcessor {
public:
    NordhallProcessor();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 20.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override { return currentProgram; }
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    juce::AudioProcessorValueTreeState apvts;
    nordhall::Params readParams() const;

    // nivåer for GUI-visualisering (RMS, lineært)
    std::atomic<float> inputLevel { 0.f }, outputLevel { 0.f };

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    int currentProgram = 0;

    nordhall::Reverb reverb;
    juce::AudioBuffer<float> dry;
    juce::SmoothedValue<float> mixSmoothed;
    int lastAlgorithm = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NordhallProcessor)
};
