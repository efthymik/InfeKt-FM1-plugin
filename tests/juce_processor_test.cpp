/* SPDX-License-Identifier: AGPL-3.0-only */
/* JUCE processor smoke test: factory load, render parity, state round-trip. */
#include "juce/PluginProcessor.h"

#include "engine_host.h"
#include "gui/InfektEditor.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    infekt::InfektJuceProcessor processor;
    processor.prepareToPlay(44100.0, 128);

    if (!processor.loadFactoryPatch(0, 0)) {
        std::fprintf(stderr, "JUCE loadFactoryPatch(A001) failed\n");
        return 1;
    }

    const auto& a001 = processor.factoryBank().bank(0).slots[0];
    infekt::Patch current;
    processor.getCurrentPatch(current);
    if (!(current == a001) || !current.hasExtension) {
        std::fprintf(stderr, "JUCE A001 did not load exactly\n");
        return 1;
    }

    infekt::EngineHost reference;
    reference.prepare(44100.0);
    reference.setPatch(a001.bytes.data());
    reference.setShimmer(a001.shim.data(), a001.wGlide);
    reference.setShimRoutes(a001.routes.data());
    reference.midi(0x90, 60, 100);

    juce::AudioBuffer<float> buffer(2, 128);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 100.0f / 127.0f), 0);

    bool ok = true;
    float referenceLeft[128];
    float referenceRight[128];
    for (int block = 0; block < 64; ++block) {
        buffer.clear();
        processor.processBlock(buffer, midi);
        midi.clear();

        reference.process(nullptr, nullptr, referenceLeft, referenceRight, 128, nullptr, 0);

        for (int i = 0; i < 128; ++i) {
            if (buffer.getSample(0, i) != referenceLeft[i]
                || buffer.getSample(1, i) != referenceRight[i]) {
                if (ok)
                    std::fprintf(stderr, "JUCE difference at block %d frame %d\n", block, i);
                ok = false;
            }
        }
    }

    if (auto* reverb = processor.parameters().getParameter("reverbFull"))
        reverb->setValueNotifyingHost(1.0f);

    juce::MemoryBlock state;
    processor.getStateInformation(state);
    infekt::InfektJuceProcessor restored;
    restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    infekt::Patch restoredPatch;
    restored.getCurrentPatch(restoredPatch);
    if (!(restoredPatch == a001)) {
        std::fprintf(stderr, "JUCE state did not restore A001\n");
        return 1;
    }
    if (restored.parameters().getRawParameterValue("reverbFull")->load() < 0.5f) {
        std::fprintf(stderr, "JUCE state did not restore Reverb Full\n");
        return 1;
    }

    infekt::InfektJuceProcessor second;
    second.prepareToPlay(44100.0, 128);
    if (!second.loadFactoryPatch(1, 0)) {
        std::fprintf(stderr, "JUCE second instance failed to load B001\n");
        return 1;
    }
    infekt::Patch b001;
    second.getCurrentPatch(b001);
    if (!(b001 == second.factoryBank().bank(1).slots[0])
        || (b001 == a001)) {
        std::fprintf(stderr, "JUCE instances share patch state\n");
        return 1;
    }

    if (!ok) {
        std::printf("mismatch\n");
        return 1;
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    if (!editor) {
        std::fprintf(stderr, "JUCE editor was not created\n");
        return 1;
    }
    const auto snapshotDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("infekt-gui");
    snapshotDir.createDirectory();
    auto snapshot = [&editor, &snapshotDir](const char* name, int width, int height) {
        editor->setSize(width, height);
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
        const auto png = snapshotDir.getChildFile(name);
        png.deleteFile();
        auto stream = png.createOutputStream();
        if (!stream)
            return false;
        juce::PNGImageFormat format;
        return format.writeImageToStream(image, *stream);
    };

    if (!snapshot("infekt_gui_100.png", 1120, 620)
        || !snapshot("infekt_gui_150.png", 1680, 930)
        || !snapshot("infekt_gui_090.png", 1008, 558)) {
        std::fprintf(stderr, "JUCE editor snapshot write failed\n");
        return 1;
    }

    if (auto* infektEditor = dynamic_cast<infekt::gui::InfektEditor*>(editor.get())) {
        static const char* const kPages[] = {"infekt_page_osc.png", "infekt_page_lfo.png",
                                             "infekt_page_fx.png", "infekt_page_arp.png"};
        for (int page = 0; page < 4; ++page) {
            infektEditor->showPage(page);
            if (!snapshot(kPages[page], 1120, 620)) {
                std::fprintf(stderr, "JUCE page %d snapshot failed\n", page);
                return 1;
            }
        }
        infektEditor->showPage(0);
        infektEditor->showPatchBrowser();
        if (!snapshot("infekt_patches_100.png", 1120, 620)) {
            std::fprintf(stderr, "JUCE patch browser snapshot failed\n");
            return 1;
        }
        infektEditor->hidePatchBrowser();
    }
    std::printf("snapshots in %s\n", snapshotDir.getFullPathName().toRawUTF8());

    std::printf("ok\n");
    return 0;
}
