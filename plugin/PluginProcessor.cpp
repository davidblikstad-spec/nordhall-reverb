#include "PluginProcessor.h"

namespace {

using APF = juce::AudioParameterFloat;
using Range = juce::NormalisableRange<float>;

Range skewed(float lo, float hi, float centre) {
    Range r(lo, hi);
    r.setSkewForCentre(centre);
    return r;
}

std::unique_ptr<APF> fp(const char* id, const char* name, Range range, float def, const char* unit = "") {
    return std::make_unique<APF>(juce::ParameterID { id, 1 }, name, range, def,
                                 juce::AudioParameterFloatAttributes().withLabel(unit));
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout NordhallProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { "algorithm", 1 }, "Algorithm",
        juce::StringArray { "Vintage Hall", "Natural Hall" }, 0));
    l.add(fp("mix",        "Mix",           Range(0.f, 100.f, 0.1f), 100.f, "%"));
    l.add(fp("predelay",   "Pre-delay",     skewed(0.f, 250.f, 40.f), 20.f, "ms"));
    l.add(fp("size",       "Size",          Range(0.3f, 1.5f, 0.001f), 1.0f));
    l.add(fp("decay",      "Decay",         skewed(0.2f, 20.f, 2.5f), 2.5f, "s"));
    l.add(fp("bassmult",   "Bass Mult",     skewed(0.5f, 2.5f, 1.0f), 1.2f, "x"));
    l.add(fp("bassxover",  "Bass Xover",    skewed(80.f, 1500.f, 400.f), 400.f, "Hz"));
    l.add(fp("highmult",   "High Mult",     Range(0.1f, 1.0f, 0.001f), 0.5f, "x"));
    l.add(fp("highxover",  "High Xover",    skewed(1000.f, 12000.f, 4000.f), 4000.f, "Hz"));
    l.add(fp("diffusion",  "Diffusion",     Range(0.f, 100.f, 0.1f), 75.f, "%"));
    l.add(fp("moddepth",   "Mod Depth",     Range(0.f, 100.f, 0.1f), 50.f, "%"));
    l.add(fp("modrate",    "Mod Rate",      skewed(0.05f, 3.f, 0.6f), 0.6f, "Hz"));
    l.add(fp("early",      "Early Level",   Range(-60.f, 6.f, 0.1f), -6.f, "dB"));
    l.add(fp("late",       "Late Level",    Range(-60.f, 6.f, 0.1f), 0.f, "dB"));
    l.add(fp("width",      "Width",         Range(0.f, 150.f, 0.1f), 100.f, "%"));
    l.add(fp("lowcut",     "Low Cut",       skewed(20.f, 500.f, 80.f), 40.f, "Hz"));
    l.add(fp("highcut",    "High Cut",      skewed(1000.f, 20000.f, 8000.f), 12000.f, "Hz"));
    return l;
}

NordhallProcessor::NordhallProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "NordhallState", createLayout()) {}

bool NordhallProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    const auto in = layouts.getMainInputChannelSet();
    if (out != juce::AudioChannelSet::stereo()) return false;
    return in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo();
}

void NordhallProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    reverb.prepare(sampleRate);
    dry.setSize(2, samplesPerBlock);
    mixSmoothed.reset(sampleRate, 0.05);
    mixSmoothed.setCurrentAndTargetValue(apvts.getRawParameterValue("mix")->load() / 100.f);
    lastAlgorithm = -1;
}

nordhall::Params NordhallProcessor::readParams() const {
    auto v = [this](const char* id) { return apvts.getRawParameterValue(id)->load(); };
    nordhall::Params p;
    p.algorithm    = (int)v("algorithm");
    p.preDelayMs   = v("predelay");
    p.size         = v("size");
    p.decaySec     = v("decay");
    p.bassMult     = v("bassmult");
    p.bassXoverHz  = v("bassxover");
    p.highMult     = v("highmult");
    p.highXoverHz  = v("highxover");
    p.diffusion    = v("diffusion") / 100.f;
    p.modDepth     = v("moddepth") / 100.f;
    p.modRateHz    = v("modrate");
    p.earlyLevelDb = v("early");
    p.lateLevelDb  = v("late");
    p.width        = v("width") / 100.f;
    p.lowCutHz     = v("lowcut");
    p.highCutHz    = v("highcut");
    return p;
}

void NordhallProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    if (n == 0 || buffer.getNumChannels() < 2) return;

    if (numIn == 1) buffer.copyFrom(1, 0, buffer, 0, 0, n);   // mono inn -> begge kanaler
    if (dry.getNumSamples() < n) dry.setSize(2, n, false, false, true);
    dry.copyFrom(0, 0, buffer, 0, 0, n);
    dry.copyFrom(1, 0, buffer, 1, 0, n);

    const auto p = readParams();
    if (p.algorithm != lastAlgorithm) {   // nytt algoritmevalg: tøm halen for å unngå smell
        if (lastAlgorithm >= 0) reverb.reset();
        lastAlgorithm = p.algorithm;
    }
    reverb.setParams(p);

    float* L = buffer.getWritePointer(0);
    float* R = buffer.getWritePointer(1);
    reverb.process(L, R, L, R, n);

    mixSmoothed.setTargetValue(apvts.getRawParameterValue("mix")->load() / 100.f);
    const float* dL = dry.getReadPointer(0);
    const float* dR = dry.getReadPointer(1);
    for (int i = 0; i < n; ++i) {
        const float m = mixSmoothed.getNextValue();
        L[i] = dL[i] * (1.f - m) + L[i] * m;
        R[i] = dR[i] * (1.f - m) + R[i] * m;
    }
}

juce::AudioProcessorEditor* NordhallProcessor::createEditor() {
    return new juce::GenericAudioProcessorEditor(*this);
}

void NordhallProcessor::getStateInformation(juce::MemoryBlock& dest) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, dest);
}

void NordhallProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType()))
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NordhallProcessor(); }
