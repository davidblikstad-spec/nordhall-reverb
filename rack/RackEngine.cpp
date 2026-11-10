#include "RackEngine.h"

RackEngine::RackEngine() {
    formatManager.addDefaultFormats();
    bus.setSize(kRackChannels, blockSize);
}

RackEngine::~RackEngine() {
    deviceManager.removeAudioCallback(this);
    deviceManager.closeAudioDevice();
    for (auto* s : slots) s->editorWindow.reset();   // editor må bort før pluginen
    slots.clear();
}

void RackEngine::prepareSlot(RackSlot& s) {
    auto& p = *s.plugin;
    auto layout = p.getBusesLayout();
    for (int i = 0; i < layout.inputBuses.size(); ++i)
        layout.inputBuses.getReference(i) = i == 0 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
    for (int i = 0; i < layout.outputBuses.size(); ++i)
        layout.outputBuses.getReference(i) = i == 0 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::disabled();
    if (!p.setBusesLayout(layout)) {
        // pluginen godtar ikke ren stereo (f.eks. krever sidechain) – behold standardoppsettet
    }
    p.setRateAndBufferSizeDetails(sampleRate, blockSize);
    p.prepareToPlay(sampleRate, blockSize);
    const int ch = juce::jmax(2, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels());
    s.buf.setSize(ch, blockSize);
    s.midi.ensureSize(512);
}

bool RackEngine::addPlugin(const juce::PluginDescription& d, juce::String& error,
                           const juce::MemoryBlock* state, int inSel, int outPair, bool add) {
    auto inst = formatManager.createPluginInstance(d, sampleRate, blockSize, error);
    if (!inst) return false;
    if (state && state->getSize() > 0) inst->setStateInformation(state->getData(), (int)state->getSize());

    auto slot = std::make_unique<RackSlot>();
    slot->plugin = std::move(inst);
    slot->desc = d;
    slot->inSel = juce::jlimit(0, kNumPairs + kRackChannels - 1, inSel);
    slot->outPair = juce::jlimit(0, kNumPairs - 1, outPair);
    slot->add = add;
    prepareSlot(*slot);

    const juce::ScopedLock sl(lock);
    slots.add(slot.release());
    return true;
}

void RackEngine::removeSlot(int index) {
    RackSlot* s = nullptr;
    {
        const juce::ScopedLock sl(lock);
        s = slots.removeAndReturn(index);
    }
    if (s) {
        s->editorWindow.reset();
        s->plugin->releaseResources();
        delete s;
    }
}

void RackEngine::moveSlot(int index, int delta) {
    const int to = index + delta;
    if (to < 0 || to >= slots.size()) return;
    const juce::ScopedLock sl(lock);
    slots.move(index, to);
}

void RackEngine::setRouting(int index, int inSel, int outPair, bool add) {
    const juce::ScopedLock sl(lock);
    if (auto* s = slots[index]) {
        s->inSel = inSel;
        s->outPair = outPair;
        s->add = add;
    }
}

int RackEngine::getTotalLatencySamples() const {
    int total = 0;
    for (auto* s : slots)
        if (!s->bypass) total += s->plugin->getLatencySamples();
    return total;
}

// ---------------------------------------------------------------------------------------------
void RackEngine::audioDeviceAboutToStart(juce::AudioIODevice* dev) {
    const juce::ScopedLock sl(lock);
    sampleRate = dev->getCurrentSampleRate();
    blockSize = juce::jmax(16, dev->getCurrentBufferSizeSamples());
    bus.setSize(kRackChannels, blockSize);
    for (auto* s : slots) prepareSlot(*s);
    running = true;
}

void RackEngine::audioDeviceStopped() {
    const juce::ScopedLock sl(lock);
    for (auto* s : slots) s->plugin->releaseResources();
    running = false;
}

void RackEngine::audioDeviceIOCallbackWithContext(const float* const* in, int numIn, float* const* out, int numOut,
                                                  int n, const juce::AudioIODeviceCallbackContext&) {
    juce::ScopedNoDenormals noDenormals;
    auto clearOut = [&] { for (int c = 0; c < numOut; ++c) if (out[c]) juce::FloatVectorOperations::clear(out[c], n); };

    if (n > bus.getNumSamples()) { clearOut(); return; }

    // inn -> buss
    for (int c = 0; c < kRackChannels; ++c) {
        if (c < numIn && in[c] != nullptr) {
            bus.copyFrom(c, 0, in[c], n);
            const float pk = bus.getMagnitude(c, 0, n);
            if (pk > inPeak[c].load()) inPeak[c].store(pk);
        } else {
            bus.clear(c, 0, n);
        }
    }

    uint32_t written = 0;
    {
        const juce::ScopedLock sl(lock);
        for (auto* s : slots) {
            if (s->buf.getNumSamples() < n) continue;
            const bool byp = s->bypass.load();
            if (byp && s->add) continue;   // bypass i summeringsmodus = ingenting

            const int nc = s->buf.getNumChannels();
            juce::AudioBuffer<float> view(s->buf.getArrayOfWritePointers(), nc, n);
            for (int c = 2; c < nc; ++c) view.clear(c, 0, n);
            if (s->inSel < kNumPairs) {
                view.copyFrom(0, 0, bus, s->inSel * 2, 0, n);
                view.copyFrom(1, 0, bus, s->inSel * 2 + 1, 0, n);
            } else {
                const int m = s->inSel - kNumPairs;
                view.copyFrom(0, 0, bus, m, 0, n);
                view.copyFrom(1, 0, bus, m, 0, n);
            }

            int outCh = 2;
            if (!byp) {
                s->midi.clear();
                s->plugin->processBlock(view, s->midi);
                outCh = s->plugin->getTotalNumOutputChannels();
            }

            const int o = s->outPair * 2;
            const int src1 = outCh > 1 ? 1 : 0;
            if (s->add) {
                bus.addFrom(o, 0, view, 0, 0, n);
                bus.addFrom(o + 1, 0, view, src1, 0, n);
            } else {
                bus.copyFrom(o, 0, view, 0, 0, n);
                bus.copyFrom(o + 1, 0, view, src1, 0, n);
            }
            written |= 3u << o;
        }
    }

    // buss -> ut
    const bool pass = passthrough.load();
    for (int c = 0; c < numOut; ++c) {
        if (out[c] == nullptr) continue;
        if (c < kRackChannels && (pass || (written & (1u << c)))) {
            juce::FloatVectorOperations::copy(out[c], bus.getReadPointer(c), n);
            const float pk = bus.getMagnitude(c, 0, n);
            if (pk > outPeak[c].load()) outPeak[c].store(pk);
        } else {
            juce::FloatVectorOperations::clear(out[c], n);
        }
    }
}

// ---------------------------------------------------------------------------------------------
std::unique_ptr<juce::XmlElement> RackEngine::saveRack() const {
    auto x = std::make_unique<juce::XmlElement>("RACK");
    x->setAttribute("passthrough", passthrough.load() ? 1 : 0);
    for (auto* s : slots) {
        auto* e = x->createNewChildElement("SLOT");
        e->setAttribute("in", s->inSel);
        e->setAttribute("out", s->outPair);
        e->setAttribute("add", s->add ? 1 : 0);
        e->setAttribute("bypass", s->bypass.load() ? 1 : 0);
        e->addChildElement(s->desc.createXml().release());
        juce::MemoryBlock mb;
        s->plugin->getStateInformation(mb);
        e->createNewChildElement("STATE")->addTextElement(mb.toBase64Encoding());
    }
    return x;
}

juce::StringArray RackEngine::loadRack(const juce::XmlElement& x) {
    juce::StringArray errors;
    while (numSlots() > 0) removeSlot(numSlots() - 1);
    passthrough = x.getIntAttribute("passthrough", 0) != 0;

    for (auto* e : x.getChildWithTagNameIterator("SLOT")) {
        juce::PluginDescription d;
        auto* pe = e->getChildByName("PLUGIN");
        if (pe == nullptr || !d.loadFromXml(*pe)) { errors.add("Ugyldig slot i lagret rack"); continue; }
        juce::MemoryBlock mb;
        if (auto* st = e->getChildByName("STATE")) mb.fromBase64Encoding(st->getAllSubText());
        juce::String err;
        if (!addPlugin(d, err, &mb, e->getIntAttribute("in"), e->getIntAttribute("out"), e->getIntAttribute("add") != 0)) {
            errors.add(d.name + ": " + err);
            continue;
        }
        slots.getLast()->bypass = e->getIntAttribute("bypass") != 0;
    }
    return errors;
}
