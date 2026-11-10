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

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& dest) override;
    void setStateInformation(const void* data, int size) override;

    juce::AudioProcessorValueTreeState apvts;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    nordhall::Params readParams() const;

    nordhall::Reverb reverb;
    juce::AudioBuffer<float> dry;
    juce::SmoothedValue<float> mixSmoothed;
    int lastAlgorithm = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(NordhallProcessor)
};
