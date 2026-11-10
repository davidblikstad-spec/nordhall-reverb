// Nordhall – custom editor. Built around feel: a living "space" view plus knobs named for what they do
// to the sound (SPACE, TIME, BLOOM ...) with the technical parameter shown underneath.
#pragma once

#include "PluginProcessor.h"
#include <vector>

struct Palette {
    juce::Colour warm, cool, accent, bgTop, bgBottom;
    static Palette forAlgorithm(int algo);
};

class NordhallLook final : public juce::LookAndFeel_V4 {
public:
    NordhallLook();
    void setPalette(const Palette& p);
    Palette pal;

    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos,
                          float startAngle, float endAngle, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&,
                              bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
};

// ---------------------------------------------------------------------------------------------
class Knob final : public juce::Component {
public:
    Knob(juce::AudioProcessorValueTreeState&, const juce::String& paramId,
         const juce::String& feeling, const juce::String& technical, bool big);
    void paint(juce::Graphics&) override;
    void resized() override;

    juce::Slider slider;

private:
    juce::String feeling, technical;
    bool big;
    juce::RangedAudioParameter* param;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

// ---------------------------------------------------------------------------------------------
// The living room: particles are born from the input, travel outwards as far as SIZE lets them,
// glow for as long as TIME says, shimmer with MOTION, and take their colour from WARMTH / AIR.
class SpaceView final : public juce::Component {
public:
    explicit SpaceView(NordhallProcessor&);
    void advance(float dt);
    void paint(juce::Graphics&) override;
    void setPalette(const Palette& p) { pal = p; }

    float simulatedInput = -1.f;   // >= 0 overrides the processor level (used for snapshots)

private:
    struct Particle { float x, y, vx, vy, age, life, size, phase, hue; };
    struct Ripple   { float r, alpha; bool echo; };
    struct Pending  { float due, amp; };

    void spawn(float energy);
    juce::String moodText() const;
    float rtAt(float hz) const;
    void drawDecayCurve(juce::Graphics&, juce::Rectangle<float>);

    NordhallProcessor& proc;
    Palette pal;
    nordhall::Params p;
    float mix = 1.f;
    std::vector<Particle> particles;
    std::vector<Ripple> ripples;
    std::vector<Pending> pendingEchoes;
    juce::Random rng { 960 };
    float time = 0.f, spawnAcc = 0.f, fastEnv = 0.f, slowEnv = 0.f, glow = 0.f;
};

// ---------------------------------------------------------------------------------------------
class NordhallEditor final : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit NordhallEditor(NordhallProcessor&);
    ~NordhallEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    // Runs the animation offline (snapshot tool) with a pulsing fake input.
    void advanceForSnapshot(float seconds, float inputLevel);

private:
    void timerCallback() override;
    void syncFromProcessor();

    NordhallProcessor& proc;
    NordhallLook look;
    SpaceView space;
    juce::ComboBox presetBox;
    juce::TextButton vintageBtn, naturalBtn;
    juce::OwnedArray<Knob> bigKnobs, smallKnobs, echoKnobs;
    int lastAlgo = -1, lastProgram = -1;
    double lastTime = 0.0;
};
