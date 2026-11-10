// Renders the Nordhall editor to PNG files without a host (used in CI so the GUI can be reviewed).
//   NordhallSnapshot <out-dir>
#include "PluginProcessor.h"
#include "PluginEditor.h"

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI init;
    const juce::File outDir = juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "snapshots");
    outDir.createDirectory();

    struct Shot { int preset; float level; const char* file; };
    const Shot shots[] = {
        { 0, 0.30f, "01_concert_hall.png" },
        { 1, 0.35f, "02_cathedral_dusk.png" },
        { 3, 0.30f, "03_honest_wood_room.png" },
        { 9, 0.25f, "04_endless_snowfield.png" },
        { 8, 0.30f, "05_dark_cave.png" },
        { 0, 0.00f, "06_idle.png" },
        { 12, 0.35f, "07_ghost_repeats.png" },
        { 10, 0.35f, "08_echo_cathedral.png" },
    };
    for (const auto& s : shots) {
        NordhallProcessor proc;
        proc.prepareToPlay(48000.0, 512);
        proc.setCurrentProgram(s.preset);
        std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
        if (auto* ne = dynamic_cast<NordhallEditor*>(ed.get())) ne->advanceForSnapshot(4.0f, s.level);
        const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.0f);
        juce::File f = outDir.getChildFile(s.file);
        f.deleteFile();
        juce::FileOutputStream os(f);
        juce::PNGImageFormat().writeImageToStream(img, os);
        std::printf("wrote %s (%dx%d)\n", f.getFullPathName().toRawUTF8(), img.getWidth(), img.getHeight());
        ed.reset();
    }
    return 0;
}
