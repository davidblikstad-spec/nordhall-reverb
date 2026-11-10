#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace {

using APF = juce::AudioParameterFloat;
using Range = juce::NormalisableRange<float>;

Range skewed(float lo, float hi, float centre) {
    Range r(lo, hi);
    r.setSkewForCentre(centre);
    return r;
}

// Clean, unit-aware value text (also what the host shows). Units are part of the text, so no label.
juce::String formatValue(float v, const juce::String& unit) {
    if (unit == "s")  return juce::String(v, v < 10.f ? 2 : 1) + " s";
    if (unit == "ms") return juce::String(v, v < 10.f ? 1 : 0) + " ms";
    if (unit == "Hz") return v >= 1000.f ? juce::String(v / 1000.f, v < 10000.f ? 2 : 1) + " kHz"
                                         : v < 10.f ? juce::String(v, 2) + " Hz"
                                         : juce::String(juce::roundToInt(v)) + " Hz";
    if (unit == "x")  return juce::String(v, 2) + juce::String::fromUTF8("\xc3\x97");
    if (unit == "%")  return juce::String(juce::roundToInt(v)) + " %";
    if (unit == "dB") return v <= -59.9f ? juce::String("off") : juce::String(v, 1) + " dB";
    return juce::String(v, 2);
}

float parseValue(const juce::String& t) {
    const float v = t.retainCharacters("0123456789.-").getFloatValue();
    return t.containsIgnoreCase("k") ? v * 1000.f : v;
}

std::unique_ptr<APF> fp(const char* id, const char* name, Range range, float def, const char* unit = "") {
    const juce::String u(unit);
    return std::make_unique<APF>(juce::ParameterID { id, 1 }, name, range, def,
                                 juce::AudioParameterFloatAttributes()
                                     .withStringFromValueFunction([u](float v, int) { return formatValue(v, u); })
                                     .withValueFromStringFunction([](const juce::String& t) { return parseValue(t); }));
}

struct FactoryPreset {
    const char* name;
    int algo;
    float predelay, size, decay, bassmult, bassxover, highmult, highxover,
          diffusion, moddepth, modrate, early, late, width, lowcut, highcut;
    float echotime = 250.f, echofeedback = 35.f, echotone = 6000.f, echospread = 60.f,
          echosend = -60.f, echodirect = -60.f;
};

// Mix endres ikke av presets (den hører til hvordan pluginen er satt inn, ikke til rommet).
const FactoryPreset kPresets[] = {
    { "Concert Hall",        0,  20.f, 1.00f,  2.5f, 1.20f, 400.f, 0.50f, 4000.f,  75.f, 50.f, 0.60f,  -6.f,  0.f, 100.f,  40.f, 12000.f },
    { "Cathedral Dusk",      0,  40.f, 1.50f,  7.5f, 1.40f, 300.f, 0.35f, 3500.f,  85.f, 60.f, 0.35f, -10.f,  0.f, 120.f,  30.f,  9000.f },
    { "Velvet Vocal",        0,  60.f, 0.90f,  2.2f, 0.90f, 500.f, 0.55f, 5000.f,  80.f, 45.f, 0.70f, -12.f,  0.f, 110.f, 120.f, 11000.f },
    { "Honest Wood Room",    1,   5.f, 0.45f,  0.9f, 1.10f, 400.f, 0.60f, 4000.f,  70.f, 10.f, 0.50f,  -2.f, -3.f,  90.f,  60.f, 14000.f },
    { "Scoring Stage",       1,  15.f, 1.10f,  2.0f, 1.15f, 350.f, 0.55f, 4500.f,  75.f, 15.f, 0.40f,  -4.f,  0.f, 100.f,  40.f, 13000.f },
    { "Small Stone Chapel",  1,  12.f, 0.75f,  3.2f, 1.30f, 300.f, 0.50f, 3500.f,  65.f,  8.f, 0.40f,  -3.f,  0.f, 100.f,  40.f, 12000.f },
    { "Snare Plate Glow",    0,  10.f, 0.60f,  1.6f, 0.70f, 600.f, 0.80f, 8000.f, 100.f, 35.f, 1.10f, -30.f,  0.f, 130.f, 150.f, 16000.f },
    { "Distant Memory",      0, 150.f, 1.30f,  4.5f, 0.80f, 500.f, 0.30f, 2500.f,  70.f, 70.f, 0.50f, -40.f, -2.f, 140.f, 200.f,  5000.f },
    { "Dark Cave",           1,  30.f, 1.40f,  5.5f, 1.80f, 250.f, 0.20f, 2000.f,  60.f, 20.f, 0.30f,  -6.f,  0.f, 110.f,  25.f,  4000.f },
    { "Endless Snowfield",   0,  80.f, 1.50f, 18.0f, 1.00f, 400.f, 0.45f, 4000.f,  90.f, 80.f, 0.25f, -20.f,  0.f, 150.f,  80.f,  8000.f },
    // echoes feeding the room
    { "Echo Cathedral",      0,  20.f, 1.40f,  6.0f, 1.20f, 350.f, 0.40f, 3500.f,  85.f, 55.f, 0.40f, -12.f,  0.f, 130.f,  60.f,  9000.f,
                             375.f, 45.f, 4500.f,  70.f,  -3.f, -14.f },
    { "Slapback Chamber",    1,   5.f, 0.60f,  1.2f, 1.00f, 400.f, 0.60f, 5000.f,  70.f, 10.f, 0.50f,  -4.f, -2.f, 100.f,  80.f, 12000.f,
                             110.f, 12.f, 7000.f,  20.f,  -6.f,  -9.f },
    { "Ghost Repeats",       0,  30.f, 1.20f,  3.5f, 0.90f, 450.f, 0.35f, 3000.f,  80.f, 65.f, 0.45f, -20.f,  0.f, 140.f, 150.f,  7000.f,
                             500.f, 62.f, 2800.f, 100.f,   0.f,  -8.f },
    { "Rhythmic Bloom",      1,  10.f, 1.00f,  2.4f, 1.10f, 400.f, 0.55f, 5000.f,  95.f, 20.f, 0.50f,  -8.f,  0.f, 120.f, 100.f, 11000.f,
                             250.f, 40.f, 6000.f,  60.f,  -2.f, -60.f },
};
constexpr int kNumPresets = (int)(sizeof(kPresets) / sizeof(kPresets[0]));

} // namespace

int NordhallProcessor::getNumPrograms() { return kNumPresets; }

const juce::String NordhallProcessor::getProgramName(int index) {
    return juce::isPositiveAndBelow(index, kNumPresets) ? juce::String(kPresets[index].name) : juce::String();
}

void NordhallProcessor::setCurrentProgram(int index) {
    if (!juce::isPositiveAndBelow(index, kNumPresets)) return;
    currentProgram = index;
    const auto& p = kPresets[index];
    auto set = [this](const char* id, float v) {
        if (auto* prm = apvts.getParameter(id)) prm->setValueNotifyingHost(prm->convertTo0to1(v));
    };
    set("algorithm", (float)p.algo);
    set("predelay", p.predelay);   set("size", p.size);           set("decay", p.decay);
    set("bassmult", p.bassmult);   set("bassxover", p.bassxover); set("highmult", p.highmult);
    set("highxover", p.highxover); set("diffusion", p.diffusion); set("moddepth", p.moddepth);
    set("modrate", p.modrate);     set("early", p.early);         set("late", p.late);
    set("width", p.width);         set("lowcut", p.lowcut);       set("highcut", p.highcut);
    set("echotime", p.echotime);   set("echofeedback", p.echofeedback); set("echotone", p.echotone);
    set("echospread", p.echospread); set("echosend", p.echosend); set("echodirect", p.echodirect);
    apvts.state.setProperty("program", index, nullptr);
}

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
    l.add(fp("echotime",     "Echo Time",     skewed(1.f, 2000.f, 300.f), 250.f, "ms"));
    l.add(fp("echofeedback", "Echo Repeats",  Range(0.f, 95.f, 0.1f), 35.f, "%"));
    l.add(fp("echotone",     "Echo Tone",     skewed(800.f, 16000.f, 4000.f), 6000.f, "Hz"));
    l.add(fp("echospread",   "Echo Ping-Pong", Range(0.f, 100.f, 0.1f), 60.f, "%"));
    l.add(fp("echosend",     "Echo Into Room", Range(-60.f, 6.f, 0.1f), -60.f, "dB"));
    l.add(fp("echodirect",   "Echo Direct",   Range(-60.f, 6.f, 0.1f), -60.f, "dB"));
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
    p.echoTimeMs   = v("echotime");
    p.echoFeedback = v("echofeedback") / 100.f;
    p.echoToneHz   = v("echotone");
    p.echoSpread   = v("echospread") / 100.f;
    p.echoSendDb   = v("echosend");
    p.echoDirectDb = v("echodirect");
    return p;
}

void NordhallProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    const int numIn = getTotalNumInputChannels();
    if (n == 0 || buffer.getNumChannels() < 2) return;

    if (numIn == 1) buffer.copyFrom(1, 0, buffer, 0, 0, n);   // mono inn -> begge kanaler
    inputLevel.store(juce::jmax(buffer.getRMSLevel(0, 0, n), buffer.getRMSLevel(1, 0, n)));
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
    outputLevel.store(juce::jmax(buffer.getRMSLevel(0, 0, n), buffer.getRMSLevel(1, 0, n)));
}

juce::AudioProcessorEditor* NordhallProcessor::createEditor() {
    return new NordhallEditor(*this);
}

void NordhallProcessor::getStateInformation(juce::MemoryBlock& dest) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, dest);
}

void NordhallProcessor::setStateInformation(const void* data, int size) {
    if (auto xml = getXmlFromBinary(data, size))
        if (xml->hasTagName(apvts.state.getType()))
        {
            apvts.replaceState(juce::ValueTree::fromXml(*xml));
            currentProgram = juce::jlimit(0, kNumPresets - 1, (int)apvts.state.getProperty("program", 0));
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new NordhallProcessor(); }
