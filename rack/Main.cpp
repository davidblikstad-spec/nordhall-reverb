// Nordhall Rack – lite frittstående effektrack for VST3 (10 kanaler, ASIO / WASAPI / DirectSound).
#include "RackEngine.h"

namespace {

const juce::Colour kBg       { 0xff1c1f24 };
const juce::Colour kPanel    { 0xff262a31 };
const juce::Colour kAccent   { 0xff4fb3ff };
const juce::Colour kText     { 0xffe6e9ee };
const juce::Colour kDim      { 0xff8a93a0 };
const char* kRunKey = "HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Run\\NordhallRack";

// ---------------------------------------------------------------------------------------------
class PluginWindow final : public juce::DocumentWindow {
public:
    PluginWindow(const juce::String& name, juce::AudioProcessorEditor* ed)
        : DocumentWindow(name, kPanel, DocumentWindow::closeButton) {
        setUsingNativeTitleBar(true);
        setContentOwned(ed, true);
        setResizable(ed->isResizable(), false);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }
    void closeButtonPressed() override { setVisible(false); }   // skjules, slettes når slot fjernes
};

// ---------------------------------------------------------------------------------------------
class Meters final : public juce::Component {
public:
    explicit Meters(RackEngine& e) : engine(e) {}
    void tick() {
        for (int c = 0; c < kRackChannels; ++c) {
            inLvl[c] = juce::jmax(engine.takeInPeak(c), inLvl[c] * 0.85f);
            outLvl[c] = juce::jmax(engine.takeOutPeak(c), outLvl[c] * 0.85f);
        }
        repaint();
    }
    void paint(juce::Graphics& g) override {
        g.fillAll(kPanel);
        auto r = getLocalBounds().reduced(8);
        auto half = r.getWidth() / 2;
        drawGroup(g, r.removeFromLeft(half - 6), "INN", inLvl);
        r.removeFromLeft(12);
        drawGroup(g, r, "UT", outLvl);
    }
private:
    void drawGroup(juce::Graphics& g, juce::Rectangle<int> r, const char* title, const float* lv) {
        g.setColour(kDim);
        g.setFont(juce::Font(juce::FontOptions(12.f)));
        g.drawText(title, r.removeFromTop(16), juce::Justification::centredLeft);
        auto labels = r.removeFromBottom(14);
        const int w = r.getWidth() / kRackChannels;
        for (int c = 0; c < kRackChannels; ++c) {
            auto bar = juce::Rectangle<int>(r.getX() + c * w + 2, r.getY(), w - 4, r.getHeight());
            g.setColour(kBg);
            g.fillRect(bar);
            const float db = juce::Decibels::gainToDecibels(lv[c], -60.f);
            const float frac = juce::jlimit(0.f, 1.f, (db + 60.f) / 60.f);
            auto fill = bar.withTrimmedTop((int)(bar.getHeight() * (1.f - frac)));
            g.setColour(db > -1.f ? juce::Colours::red : db > -12.f ? juce::Colours::orange : juce::Colour(0xff3ddc84));
            g.fillRect(fill);
            g.setColour(kDim);
            g.drawText(juce::String(c + 1), labels.getX() + c * w, labels.getY(), w, 14, juce::Justification::centred);
        }
    }
    RackEngine& engine;
    float inLvl[kRackChannels] {}, outLvl[kRackChannels] {};
};

// ---------------------------------------------------------------------------------------------
class SlotRow final : public juce::Component {
public:
    std::function<void()> onRouting, onShow, onUp, onDown, onRemove, onBypass;

    SlotRow(int index, RackSlot& s) : slot(s) {
        number.setText(juce::String(index + 1), juce::dontSendNotification);
        name.setText(s.desc.manufacturerName.isEmpty() ? s.desc.name : s.desc.name + "  -  " + s.desc.manufacturerName,
                     juce::dontSendNotification);
        for (auto* l : { &number, &name }) { l->setColour(juce::Label::textColourId, kText); addAndMakeVisible(l); }
        name.setFont(juce::Font(juce::FontOptions(15.f, juce::Font::bold)));

        inBox.addItemList(rackInputChoices(), 1);
        outBox.addItemList(rackOutputChoices(), 1);
        modeBox.addItemList({ "Erstatt", "Legg til" }, 1);
        inBox.setSelectedItemIndex(s.inSel, juce::dontSendNotification);
        outBox.setSelectedItemIndex(s.outPair, juce::dontSendNotification);
        modeBox.setSelectedItemIndex(s.add ? 1 : 0, juce::dontSendNotification);
        modeBox.setTooltip("Erstatt: pluginen skriver over utgangsparet. Legg til: summeres med det som allerede er der.");
        for (auto* b : { &inBox, &outBox, &modeBox }) { b->onChange = [this] { if (onRouting) onRouting(); }; addAndMakeVisible(b); }

        bypass.setButtonText("Bypass");
        bypass.setToggleState(s.bypass.load(), juce::dontSendNotification);
        bypass.onClick = [this] { slot.bypass = bypass.getToggleState(); if (onBypass) onBypass(); };
        addAndMakeVisible(bypass);

        show.setButtonText("Vis");
        up.setButtonText(juce::String::fromUTF8("\xe2\x96\xb2"));
        down.setButtonText(juce::String::fromUTF8("\xe2\x96\xbc"));
        remove.setButtonText(juce::String::fromUTF8("\xe2\x9c\x95"));
        show.onClick = [this] { if (onShow) onShow(); };
        up.onClick = [this] { if (onUp) onUp(); };
        down.onClick = [this] { if (onDown) onDown(); };
        remove.onClick = [this] { if (onRemove) onRemove(); };
        for (auto* b : { &show, &up, &down, &remove }) addAndMakeVisible(b);
    }

    int inSel() const { return inBox.getSelectedItemIndex(); }
    int outPair() const { return outBox.getSelectedItemIndex(); }
    bool addMode() const { return modeBox.getSelectedItemIndex() == 1; }

    void paint(juce::Graphics& g) override {
        g.setColour(kPanel);
        g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(2.f), 6.f);
    }
    void resized() override {
        auto r = getLocalBounds().reduced(8, 6);
        number.setBounds(r.removeFromLeft(28));
        remove.setBounds(r.removeFromRight(32)); r.removeFromRight(4);
        down.setBounds(r.removeFromRight(32));
        up.setBounds(r.removeFromRight(32)); r.removeFromRight(8);
        show.setBounds(r.removeFromRight(56)); r.removeFromRight(4);
        bypass.setBounds(r.removeFromRight(80)); r.removeFromRight(8);
        modeBox.setBounds(r.removeFromRight(100)); r.removeFromRight(4);
        outBox.setBounds(r.removeFromRight(100)); r.removeFromRight(4);
        inBox.setBounds(r.removeFromRight(130)); r.removeFromRight(8);
        name.setBounds(r);
    }
private:
    RackSlot& slot;
    juce::Label number, name;
    juce::ComboBox inBox, outBox, modeBox;
    juce::ToggleButton bypass;
    juce::TextButton show, up, down, remove;
};

// ---------------------------------------------------------------------------------------------
class MainComponent final : public juce::Component, private juce::Timer, private juce::ChangeListener {
public:
    explicit MainComponent(juce::ApplicationProperties& p) : props(p), meters(engine) {
        auto* settings = props.getUserSettings();

        if (auto list = settings->getXmlValue("plugins")) engine.knownPlugins.recreateFromXml(*list);
        auto audioXml = settings->getXmlValue("audio");
        const auto err = engine.deviceManager.initialise(kRackChannels, kRackChannels, audioXml.get(), true);
        if (err.isNotEmpty()) startupMessage = "Lydkort: " + err;
        engine.deviceManager.addAudioCallback(&engine);
        engine.deviceManager.addChangeListener(this);
        engine.knownPlugins.addChangeListener(this);

        if (auto rack = settings->getXmlValue("rack")) {
            const auto errors = engine.loadRack(*rack);
            if (!errors.isEmpty()) startupMessage += (startupMessage.isEmpty() ? "" : "\n") + errors.joinIntoString("\n");
        }

        title.setText("Nordhall Rack", juce::dontSendNotification);
        title.setFont(juce::Font(juce::FontOptions(20.f, juce::Font::bold)));
        title.setColour(juce::Label::textColourId, kText);
        status.setColour(juce::Label::textColourId, kDim);
        status.setJustificationType(juce::Justification::centredRight);
        empty.setText("Ingen plugins ennå. Trykk «Plugins...» for å skanne, så «+ Legg til plugin».",
                      juce::dontSendNotification);
        empty.setColour(juce::Label::textColourId, kDim);
        empty.setJustificationType(juce::Justification::centred);
        for (auto* l : { &title, &status }) addAndMakeVisible(l);

        audioBtn.setButtonText("Lydkort...");
        scanBtn.setButtonText("Plugins...");
        addBtn.setButtonText("+ Legg til plugin");
        addBtn.setColour(juce::TextButton::buttonColourId, kAccent.darker(0.4f));
        audioBtn.onClick = [this] { showAudioSettings(); };
        scanBtn.onClick = [this] { showPluginScanner(); };
        addBtn.onClick = [this] { showAddMenu(); };
        for (auto* b : { &audioBtn, &scanBtn, &addBtn }) addAndMakeVisible(b);

        passBtn.setButtonText("Slipp gjennom urørte kanaler");
        passBtn.setToggleState(engine.passthrough.load(), juce::dontSendNotification);
        passBtn.onClick = [this] { engine.passthrough = passBtn.getToggleState(); saveRack(); };
        addAndMakeVisible(passBtn);

        autoBtn.setButtonText("Start med Windows");
#if JUCE_WINDOWS
        autoBtn.setToggleState(juce::WindowsRegistry::valueExists(kRunKey), juce::dontSendNotification);
        autoBtn.onClick = [this] {
            if (autoBtn.getToggleState())
                juce::WindowsRegistry::setValue(kRunKey, "\"" + juce::File::getSpecialLocation(
                    juce::File::currentExecutableFile).getFullPathName() + "\"");
            else
                juce::WindowsRegistry::deleteValue(kRunKey);
        };
#else
        autoBtn.setEnabled(false);
#endif
        addAndMakeVisible(autoBtn);

        viewport.setViewedComponent(&slotList, false);
        viewport.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport);
        slotList.addAndMakeVisible(empty);
        addAndMakeVisible(meters);

        rebuildRows();
        setSize(980, 600);
        startTimerHz(30);

        if (startupMessage.isNotEmpty())
            juce::MessageManager::callAsync([m = startupMessage] {
                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon, "Nordhall Rack", m);
            });
    }

    ~MainComponent() override {
        stopTimer();
        saveAll();
        engine.knownPlugins.removeChangeListener(this);
        engine.deviceManager.removeChangeListener(this);
        rows.clear();
    }

    void saveAll() {
        auto* s = props.getUserSettings();
        if (auto x = engine.deviceManager.createStateXml()) s->setValue("audio", x.get());
        if (auto x = engine.knownPlugins.createXml()) s->setValue("plugins", x.get());
        saveRack();
    }

    void paint(juce::Graphics& g) override { g.fillAll(kBg); }

    void resized() override {
        auto r = getLocalBounds().reduced(12);
        auto top = r.removeFromTop(32);
        title.setBounds(top.removeFromLeft(170));
        audioBtn.setBounds(top.removeFromLeft(100)); top.removeFromLeft(6);
        scanBtn.setBounds(top.removeFromLeft(100)); top.removeFromLeft(6);
        addBtn.setBounds(top.removeFromLeft(140));
        status.setBounds(top);
        r.removeFromTop(6);
        auto opts = r.removeFromTop(26);
        passBtn.setBounds(opts.removeFromLeft(240));
        autoBtn.setBounds(opts.removeFromLeft(180));
        r.removeFromTop(6);
        meters.setBounds(r.removeFromBottom(130));
        r.removeFromBottom(8);
        viewport.setBounds(r);
        layoutRows();
    }

private:
    void changeListenerCallback(juce::ChangeBroadcaster* src) override {
        auto* s = props.getUserSettings();
        if (src == &engine.deviceManager) {
            if (auto x = engine.deviceManager.createStateXml()) s->setValue("audio", x.get());
        } else if (src == &engine.knownPlugins) {
            if (auto x = engine.knownPlugins.createXml()) s->setValue("plugins", x.get());
        }
        s->saveIfNeeded();
    }

    void timerCallback() override {
        meters.tick();
        if (++ticks % 15 == 0) updateStatus();
        if (ticks % (30 * 30) == 0) saveRack();   // fanger opp endringer gjort i plugin-vinduer
    }

    void updateStatus() {
        auto* dev = engine.deviceManager.getCurrentAudioDevice();
        if (dev == nullptr) { status.setText("Ingen lydenhet valgt", juce::dontSendNotification); return; }
        const double sr = dev->getCurrentSampleRate();
        const int bs = dev->getCurrentBufferSizeSamples();
        const int lat = dev->getInputLatencyInSamples() + dev->getOutputLatencyInSamples() + engine.getTotalLatencySamples();
        status.setText(engine.deviceManager.getCurrentAudioDeviceType() + ": " + dev->getName()
                           + "  |  " + juce::String(sr / 1000.0, 1) + " kHz, " + juce::String(bs) + " smp"
                           + "  |  latens " + juce::String(lat / sr * 1000.0, 1) + " ms"
                           + "  |  CPU " + juce::String(engine.deviceManager.getCpuUsage() * 100.0, 0) + " %",
                       juce::dontSendNotification);
    }

    void saveRack() {
        if (auto x = engine.saveRack()) {
            props.getUserSettings()->setValue("rack", x.get());
            props.getUserSettings()->saveIfNeeded();
        }
    }

    void rebuildRows() {
        rows.clear();
        for (int i = 0; i < engine.numSlots(); ++i) {
            auto* row = rows.add(new SlotRow(i, *engine.getSlot(i)));
            row->onRouting = [this, i, row] { engine.setRouting(i, row->inSel(), row->outPair(), row->addMode()); saveRack(); };
            row->onBypass = [this] { saveRack(); };
            row->onShow = [this, i] { showEditor(i); };
            row->onUp = [this, i] { deferred([this, i] { engine.moveSlot(i, -1); }); };
            row->onDown = [this, i] { deferred([this, i] { engine.moveSlot(i, +1); }); };
            row->onRemove = [this, i] { deferred([this, i] { engine.removeSlot(i); }); };
            slotList.addAndMakeVisible(row);
        }
        empty.setVisible(rows.isEmpty());
        layoutRows();
    }

    // Endrer strukturen etter at knappens callback er ferdig (raden som ble trykket blir slettet).
    void deferred(std::function<void()> change) {
        juce::MessageManager::callAsync([sp = juce::Component::SafePointer<MainComponent>(this), change] {
            if (sp == nullptr) return;
            change();
            sp->rebuildRows();
            sp->saveRack();
        });
    }

    void layoutRows() {
        const int w = viewport.getMaximumVisibleWidth();
        const int rowH = 46;
        slotList.setSize(w, juce::jmax(viewport.getHeight(), rows.size() * rowH));
        for (int i = 0; i < rows.size(); ++i) rows[i]->setBounds(0, i * rowH, w, rowH);
        empty.setBounds(0, 0, w, juce::jmax(60, viewport.getHeight()));
    }

    void showEditor(int i) {
        auto* s = engine.getSlot(i);
        if (s == nullptr) return;
        if (s->editorWindow) { s->editorWindow->setVisible(true); s->editorWindow->toFront(true); return; }
        auto* ed = s->plugin->createEditorIfNeeded();
        if (ed == nullptr) ed = new juce::GenericAudioProcessorEditor(*s->plugin);
        s->editorWindow = std::make_unique<PluginWindow>(s->desc.name, ed);
    }

    void showAudioSettings() {
        auto* sel = new juce::AudioDeviceSelectorComponent(engine.deviceManager, 0, kRackChannels, 0, kRackChannels,
                                                           false, false, false, false);
        sel->setSize(560, 520);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned(sel);
        o.dialogTitle = "Lydkort og kanaler";
        o.dialogBackgroundColour = kPanel;
        o.useNativeTitleBar = true;
        o.resizable = true;
        o.launchAsync();
    }

    void showPluginScanner() {
        auto dir = props.getUserSettings()->getFile().getParentDirectory();
        auto* list = new juce::PluginListComponent(engine.formatManager, engine.knownPlugins,
                                                   dir.getChildFile("scan-crash.txt"), props.getUserSettings(), true);
        list->setSize(640, 480);
        juce::DialogWindow::LaunchOptions o;
        o.content.setOwned(list);
        o.dialogTitle = "Plugins (VST3) - trykk Options > Scan for new or updated VST3 plug-ins";
        o.dialogBackgroundColour = kPanel;
        o.useNativeTitleBar = true;
        o.resizable = true;
        o.launchAsync();
    }

    void showAddMenu() {
        auto types = engine.knownPlugins.getTypes();
        if (types.isEmpty()) {
            juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::InfoIcon, "Ingen plugins",
                "Trykk «Plugins...» og skann etter VST3-plugins først.");
            return;
        }
        juce::PopupMenu m;
        juce::KnownPluginList::addToMenu(m, types, juce::KnownPluginList::sortByManufacturer);
        m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&addBtn),
                        [this, types](int result) {
                            const int idx = juce::KnownPluginList::getIndexChosenByMenu(types, result);
                            if (idx < 0) return;
                            juce::String err;
                            // ny slot: første ledige utgangspar
                            const int pair = juce::jmin(engine.numSlots(), kNumPairs - 1);
                            if (!engine.addPlugin(types[idx], err, nullptr, pair, pair, false))
                                juce::AlertWindow::showMessageBoxAsync(juce::MessageBoxIconType::WarningIcon,
                                                                       "Kunne ikke laste plugin", err);
                            rebuildRows();
                            saveRack();
                        });
    }

    juce::ApplicationProperties& props;
    RackEngine engine;
    juce::String startupMessage;
    int ticks = 0;

    juce::Label title, status, empty;
    juce::TextButton audioBtn, scanBtn, addBtn;
    juce::ToggleButton passBtn, autoBtn;
    juce::Component slotList;   // før viewport: viewporten må forsvinne først
    juce::Viewport viewport;
    juce::OwnedArray<SlotRow> rows;
    Meters meters;
};

// ---------------------------------------------------------------------------------------------
class MainWindow final : public juce::DocumentWindow {
public:
    explicit MainWindow(juce::ApplicationProperties& p)
        : DocumentWindow("Nordhall Rack", kBg, DocumentWindow::allButtons) {
        setUsingNativeTitleBar(true);
        setContentOwned(new MainComponent(p), true);
        setResizable(true, false);
        setResizeLimits(760, 420, 4000, 3000);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }
    void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
};

class RackApp final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "Nordhall Rack"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    bool moreThanOneInstanceAllowed() override { return false; }

    void initialise(const juce::String&) override {
        juce::PropertiesFile::Options o;
        o.applicationName = "NordhallRack";
        o.folderName = "NordhallRack";
        o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        props.setStorageParameters(o);
        window = std::make_unique<MainWindow>(props);
    }
    void shutdown() override {
        window.reset();
        props.closeFiles();
    }
    void systemRequestedQuit() override { quit(); }
    void anotherInstanceStarted(const juce::String&) override {
        if (window) { window->setMinimised(false); window->toFront(true); }
    }

private:
    juce::ApplicationProperties props;
    std::unique_ptr<MainWindow> window;
};

} // namespace

START_JUCE_APPLICATION(RackApp)
