/* SPDX-License-Identifier: AGPL-3.0-only */
/* A tiny host for the plugin editor: no DAW, no audio device. It instantiates
 * the processor, loads A001, renders the editor at a chosen page and scale to
 * a PNG, and can optionally show the same editor in a plain window. */
#include "gui/AppSettings.h"
#include "gui/InfektEditor.h"
#include "juce/PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>

namespace {

struct Options {
    juce::String out = juce::File::getSpecialLocation(juce::File::tempDirectory)
                           .getChildFile("infekt-tinyhost.png")
                           .getFullPathName();
    juce::String gui = "flat";
    juce::String colorway = "cobalt";
    int page = 0;
    float scale = 1.0f;
    bool show = false;
    bool raw = false;
    bool browser = false;
    bool demo = false;
};

void usage()
{
    std::printf(
        "usage: infekt-tinyhost [--out FILE] [--gui flat|tactile]\n"
        "                       [--colorway cobalt|virus-red] [--page 0..4]\n"
        "                       [--scale 1.35] [--raw] [--browser] [--demo] [--show]\n");
}

bool parse(Options& options, int argc, char** argv)
{
    for (int i = 1; i < argc; ++i) {
        const juce::String arg(argv[i]);
        const auto next = [&]() -> juce::String {
            return i + 1 < argc ? juce::String(argv[++i]) : juce::String();
        };
        if (arg == "--out")
            options.out = next();
        else if (arg == "--gui")
            options.gui = next();
        else if (arg == "--colorway")
            options.colorway = next();
        else if (arg == "--page")
            options.page = next().getIntValue();
        else if (arg == "--scale")
            options.scale = next().getFloatValue();
        else if (arg == "--show")
            options.show = true;
        else if (arg == "--raw")
            options.raw = true;
        else if (arg == "--browser")
            options.browser = true;
        else if (arg == "--demo")
            options.demo = true;
        else if (arg == "--help" || arg == "-h") {
            usage();
            return false;
        } else {
            std::fprintf(stderr, "unknown argument: %s\n", argv[i]);
            usage();
            return false;
        }
    }
    if (options.gui != "flat" && options.gui != "tactile") {
        std::fprintf(stderr, "unknown GUI: %s\n", options.gui.toRawUTF8());
        return false;
    }
    if (options.colorway != "cobalt" && options.colorway != "virus-red") {
        std::fprintf(stderr, "unknown colorway: %s\n", options.colorway.toRawUTF8());
        return false;
    }
    options.page = juce::jlimit(0, 4, options.page);
    options.scale = juce::jlimit(0.5f, 3.0f, options.scale);
    return true;
}

class HostWindow final : public juce::DocumentWindow {
public:
    explicit HostWindow(const juce::String& title)
        : DocumentWindow(title, juce::Colours::black, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar(true);
    }

    void closeButtonPressed() override
    {
        juce::MessageManager::getInstance()->stopDispatchLoop();
    }
};

} // namespace

int main(int argc, char** argv)
{
    Options options;
    if (!parse(options, argc, argv))
        return 2;

    juce::ScopedJuceInitialiser_GUI juceInit;

    const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("infekt-tinyhost-"
                                        + juce::String(juce::Time::currentTimeMillis()));
    root.deleteRecursively();
    const auto config = root.getChildFile("config");
    const auto data = root.getChildFile("data");
    config.createDirectory();
    data.createDirectory();
    infekt::gui::paths::setPathsForTesting(config, data);
    const int scalePercent = static_cast<int>(std::lround(options.scale * 100.0f));
    const bool namedScale = scalePercent == 90 || scalePercent == 100 || scalePercent == 110
                            || scalePercent == 125 || scalePercent == 150 || scalePercent == 200;
    infekt::gui::paths::writeSettings({
        {"uiScale", namedScale ? juce::String(scalePercent) : juce::String("auto")},
        {"gui", options.gui},
        {"chrome", "frameless-cards"},
        {"colorway", options.colorway},
    });

    infekt::InfektJuceProcessor processor;
    processor.prepareToPlay(44100.0, 128);
    if (!processor.loadFactoryPatch(0, 0)) {
        std::fprintf(stderr, "could not load factory patch A001\n");
        return 1;
    }
    if (options.demo) {
        struct DemoValue { int byte; int value; };
        static const DemoValue demo[] = {
            {17, 0}, {19, 14}, {18, 64},       /* OSC 1: WAVE 14, SINE */
            {22, 0}, {24, 8}, {23, 64},        /* OSC 2: WAVE 8, SINE */
            {169, 11}, {170, 96},              /* OSC 3: WAVE 7, audible */
        };
        for (const auto& d : demo)
            if (auto* p = processor.parameters().getParameter("p" + juce::String(d.byte).paddedLeft('0', 3)))
                p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(d.value)));
    }

    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    if (!editor) {
        std::fprintf(stderr, "could not create the editor\n");
        return 1;
    }

    const int width = std::lround(1120.0f * options.scale);
    const int height = std::lround(620.0f * options.scale);
    editor->setSize(width, height);
    if (auto* infektEditor = dynamic_cast<infekt::gui::InfektEditor*>(editor.get())) {
        if (options.raw) {
            infektEditor->requestShowRawBytes();
            infektEditor->confirmShowRawBytes();
        }
        infektEditor->showPage(options.page);
        if (options.browser)
            infektEditor->showPatchBrowser();
    }

    const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
    const auto png = juce::File::getCurrentWorkingDirectory().getChildFile(options.out);
    png.deleteFile();
    if (auto stream = png.createOutputStream()) {
        juce::PNGImageFormat format;
        if (!format.writeImageToStream(image, *stream)) {
            std::fprintf(stderr, "could not write %s\n", png.getFullPathName().toRawUTF8());
            return 1;
        }
    } else {
        std::fprintf(stderr, "could not open %s\n", png.getFullPathName().toRawUTF8());
        return 1;
    }
    std::printf("wrote %s (%dx%d)\n", png.getFullPathName().toRawUTF8(), width, height);

    if (options.show) {
        auto window = std::make_unique<HostWindow>("InfeKt-FM1 - tiny host");
        window->setContentOwned(editor.release(), true);
        window->centreWithSize(width, height);
        window->setVisible(true);
        juce::MessageManager::getInstance()->runDispatchLoop();
    }

    editor.reset();
    infekt::gui::paths::clearPathsForTesting();
    root.deleteRecursively();
    return 0;
}
