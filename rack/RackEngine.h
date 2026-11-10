// Nordhall Rack – lydmotor: 10 kanaler inn/ut, seriell kjede av VST3-plugins med per-slot routing.
#pragma once

#include <juce_audio_utils/juce_audio_utils.h>
#include <atomic>

constexpr int kRackChannels = 10;
constexpr int kNumPairs = kRackChannels / 2;

// Inngangsvalg: 0..4 = stereopar (1–2 … 9–10), 5..14 = mono kanal 1..10 (sendes til begge plugin-innganger)
inline juce::StringArray rackInputChoices() {
    juce::StringArray s;
    for (int p = 0; p < kNumPairs; ++p) s.add("Inn " + juce::String(p * 2 + 1) + "-" + juce::String(p * 2 + 2));
    for (int c = 0; c < kRackChannels; ++c) s.add("Inn " + juce::String(c + 1) + " (mono)");
    return s;
}
inline juce::StringArray rackOutputChoices() {
    juce::StringArray s;
    for (int p = 0; p < kNumPairs; ++p) s.add("Ut " + juce::String(p * 2 + 1) + "-" + juce::String(p * 2 + 2));
    return s;
}

struct RackSlot {
    std::unique_ptr<juce::AudioPluginInstance> plugin;
    juce::PluginDescription desc;
    int inSel = 0;
    int outPair = 0;
    bool add = false;                     // false = erstatt utgangsparet, true = legg til (summer)
    std::atomic<bool> bypass { false };
    juce::AudioBuffer<float> buf;
    juce::MidiBuffer midi;
    std::unique_ptr<juce::DocumentWindow> editorWindow;
};

class RackEngine final : public juce::AudioIODeviceCallback {
public:
    RackEngine();
    ~RackEngine() override;

    juce::AudioDeviceManager deviceManager;
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    std::atomic<bool> passthrough { false };   // slipp urørte inngangskanaler rett til samme utgang

    // --- kalles fra GUI-tråden ---
    bool addPlugin(const juce::PluginDescription&, juce::String& error,
                   const juce::MemoryBlock* state = nullptr, int inSel = 0, int outPair = 0, bool add = false);
    void removeSlot(int index);
    void moveSlot(int index, int delta);
    void setRouting(int index, int inSel, int outPair, bool add);
    int numSlots() const { return slots.size(); }
    RackSlot* getSlot(int index) const { return slots[index]; }

    std::unique_ptr<juce::XmlElement> saveRack() const;
    juce::StringArray loadRack(const juce::XmlElement&);   // returnerer feilmeldinger

    float takeInPeak(int ch)  { return inPeak[ch].exchange(0.f); }
    float takeOutPeak(int ch) { return outPeak[ch].exchange(0.f); }
    double getSampleRate() const { return sampleRate; }
    int getBlockSize() const { return blockSize; }
    int getTotalLatencySamples() const;

    // --- lydtråd ---
    void audioDeviceIOCallbackWithContext(const float* const* in, int numIn, float* const* out, int numOut,
                                          int numSamples, const juce::AudioIODeviceCallbackContext&) override;
    void audioDeviceAboutToStart(juce::AudioIODevice*) override;
    void audioDeviceStopped() override;

private:
    void prepareSlot(RackSlot&);

    juce::CriticalSection lock;
    juce::OwnedArray<RackSlot> slots;
    juce::AudioBuffer<float> bus;
    double sampleRate = 48000.0;
    int blockSize = 512;
    bool running = false;
    std::atomic<float> inPeak[kRackChannels] {};
    std::atomic<float> outPeak[kRackChannels] {};
};
