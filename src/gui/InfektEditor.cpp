/* SPDX-License-Identifier: AGPL-3.0-only */
#include "InfektEditor.h"

#include "AppSettings.h"
#include "LayoutEngine.h"
#include "Panels.h"
#include "ParamFormat.h"
#include "PatchBrowser.h"
#include "PluginProcessor.h"
#include "init_patch.h"
#include "patch/patch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace infekt::gui {

namespace m = ui::metrics;
using LF = InfektLookAndFeel;

namespace {

#ifdef JucePlugin_VersionString
constexpr const char* kVersion = JucePlugin_VersionString;
#else
constexpr const char* kVersion = "0.1.0";
#endif

Patch initPatch()
{
    Patch patch;
    std::copy(INIT_PATCH, INIT_PATCH + 256, patch.bytes.begin());
    for (int i = 0; i < 8; ++i)
        patch.shim[static_cast<std::size_t>(i)] = kShimDefaults[i];
    patch.routes = {};
    patch.wGlide = kShimDefaultWGlide;
    patch.hasExtension = false;
    return patch;
}

/* Text runs drawn one after another (the logo, the status line). */
struct Run {
    juce::String text;
    juce::Font font;
    juce::uint32 colour;
};

void drawRuns(juce::Graphics& g, const std::vector<Run>& runs, juce::Rectangle<int> area,
              bool rightAligned)
{
    float total = 0.0f;
    for (const auto& r : runs)
        total += juce::GlyphArrangement::getStringWidth(r.font, r.text);
    float x = rightAligned ? static_cast<float>(area.getRight()) - total : static_cast<float>(area.getX());
    for (const auto& r : runs) {
        const float w = juce::GlyphArrangement::getStringWidth(r.font, r.text);
        g.setColour(LF::colour(r.colour));
        g.setFont(r.font);
        g.drawText(r.text, juce::Rectangle<float>(x, static_cast<float>(area.getY()), w + 2.0f,
                                                  static_cast<float>(area.getHeight())),
                   juce::Justification::centredLeft, false);
        x += w;
    }
}

/* The patch display: the source and the name, EDITED, and the parameter being
 * touched with its value. */
class Lcd final : public juce::Component {
public:
    void setPatch(const juce::String& source, const juce::String& name, bool edited)
    {
        if (source == source_ && name == name_ && edited == edited_)
            return;
        source_ = source;
        name_ = name;
        edited_ = edited;
        repaint();
    }

    void setParam(const juce::String& name, const juce::String& value)
    {
        paramName_ = name;
        paramValue_ = value;
        repaint();
    }

    void paint(juce::Graphics& g) override
    {
        const auto b = getLocalBounds();
        g.setColour(LF::colour(ui::theme::lcd));
        g.fillRect(b);
        g.setColour(LF::colour(ui::theme::lcdLine));
        g.drawRect(b, 1);

        g.setColour(LF::colour(ui::theme::lcdSource));
        g.setFont(LF::font(m::fLcdSource, LF::bold));
        g.drawText(source_, 10, 6, 50, 22, juce::Justification::centredLeft, false);
        g.setColour(LF::colour(ui::theme::lcdName));
        g.setFont(LF::font(m::fLcdName, LF::bold, 0.02f));
        g.drawText(name_, 60, 4, 200, 24, juce::Justification::centredLeft, true);
        if (edited_) {
            g.setColour(LF::colour(ui::theme::edited));
            g.setFont(LF::font(m::fLcdParam, LF::bold, 0.06f));
            g.drawText("EDITED", 260, 6, 80, 22, juce::Justification::centredRight, false);
        }

        const auto line = juce::Rectangle<int>(10, 28, getWidth() - 20, 13);
        if (paramName_.isEmpty()) {
            drawRuns(g, {{"HOVER OR DRAG A CONTROL", LF::font(m::fLcdParam, LF::medium, 0.02f), ui::theme::lcdParam}},
                     line, false);
        } else {
            drawRuns(g, {{paramName_ + "   ", LF::font(m::fLcdParam, LF::medium, 0.02f), ui::theme::lcdParam},
                         {paramValue_, LF::font(m::fLcdParam, LF::bold, 0.02f), ui::theme::lcdValue}},
                     line, false);
        }
    }

private:
    juce::String source_ = "INIT", name_ = "Init Saw", paramName_, paramValue_;
    bool edited_ = false;
};

} // namespace

class InfektEditor::Content final : public juce::Component,
                                    private juce::Timer {
public:
    Content(InfektEditor& owner, InfektJuceProcessor& processor)
        : owner_(owner),
          processor_(processor),
          context_{processor.parameters(),
                   [this] { return reverb_; },
                   [this](const juce::String& name, const juce::String& value) { lcd_.setParam(name, value); }},
          browser_(processor)
    {
        setOpaque(true);

        /* the delay / reverb mode relabels and dims controls on every page */
        if (auto* mode = processor_.parameters().getParameter("p112")) {
            modeAttachment_ = std::make_unique<juce::ParameterAttachment>(
                *mode, [this](float v) {
                    const bool reverb = isReverbMode(static_cast<int>(std::lround(v)));
                    if (reverb != reverb_) {
                        reverb_ = reverb;
                        for (auto& s : sections_)
                            s->refresh();
                    }
                });
        }

        setupButton(prev_, "<", [this] { step(-1); });
        setupButton(next_, ">", [this] { step(1); });
        addAndMakeVisible(lcd_);
        setupButton(browse_, "BROWSE", [this] { browser_.show(); });
        browse_.getProperties().set("primary", true);
        setupButton(init_, "INIT", [this] { loadInit(); });
        setupButton(save_, "SAVE", [this] { save(); });
        setupButton(saveAs_, "SAVE AS", [this] { saveDialog(true); });
        setupButton(import_, "IMPORT", [this] { importDialog(); });
        setupButton(export_, "EXPORT", [this] { saveDialog(false); });

        static const char* const kScales[] = {"AUTO", "90%", "100%", "110%", "125%", "150%", "200%"};
        for (int i = 0; i < 7; ++i)
            scale_.addItem(kScales[i], i + 1);
        scale_.onChange = [this] {
            const auto text = scale_.getText();
            owner_.applyScale(text == "AUTO" ? juce::String("auto") : text.upToFirstOccurrenceOf("%", false, false));
        };
        addAndMakeVisible(scale_);

        for (int i = 0; i < ui::kPageCount; ++i) {
            auto& tab = tabs_[static_cast<std::size_t>(i)];
            tab.setButtonText(ui::kPages[i].name);
            tab.getProperties().set("tab", true);
            tab.setClickingTogglesState(false);
            tab.onClick = [this, i] { showPage(i); };
            addAndMakeVisible(tab);
        }

        buildPages();

        browser_.onPatchLoaded = [this] {
            updateHeader();
            lcd_.setParam("PATCH LOADED", {});
        };
        browser_.onUserPatchLoaded = [this](const juce::File& file) { currentUserFile_ = file; };
        addChildComponent(browser_);

        showPage(0);
        if (modeAttachment_)
            modeAttachment_->sendInitialUpdate();
        updateHeader();
        refreshScaleCombo();
        startTimerHz(5);
    }

    void showPatchBrowser() { browser_.show(); }
    void hidePatchBrowser() { browser_.hide(); }
    void syncScaleCombo() { refreshScaleCombo(); }

    void showPage(int page)
    {
        for (int i = 0; i < ui::kPageCount; ++i) {
            const bool on = i == page;
            tabs_[static_cast<std::size_t>(i)].setToggleState(on, juce::dontSendNotification);
            pages_[static_cast<std::size_t>(i)]->setVisible(on);
        }
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(LF::colour(ui::theme::bg));

        /* the header */
        g.setColour(LF::colour(ui::theme::header));
        g.fillRect(0, 0, m::canvasW, m::headerH);
        g.setColour(LF::colour(ui::theme::headerLine));
        g.fillRect(0, m::headerH - 1, m::canvasW, 1);
        const auto logoFont = LF::font(m::fLogo, LF::bold, 0.03f);
        drawRuns(g, {{"INFEKT", logoFont, ui::theme::title}, {"-FM1", logoFont, ui::theme::accent}},
                 {14, 10, 160, 26}, false);
        g.setColour(LF::colour(ui::theme::hint));
        g.setFont(LF::font(m::fLogoSub, LF::medium, 0.2f));
        g.drawText("FM SYNTHESIZER", 15, 36, 160, 12, juce::Justification::centredLeft, false);
        g.setFont(LF::font(m::fHint, LF::bold, 0.1f));
        g.drawText("UI", 1004, 16, 24, 26, juce::Justification::centredRight, false);

        /* the page tabs' strip */
        g.setColour(LF::colour(ui::theme::headerLine));
        g.fillRect(0, m::headerH + m::navH - 1, m::canvasW, 1);

        /* the status line */
        const int y = m::canvasH - m::footerH;
        g.setColour(LF::colour(ui::theme::footer));
        g.fillRect(0, y, m::canvasW, m::footerH);
        g.setColour(LF::colour(ui::theme::footerLine));
        g.fillRect(0, y, m::canvasW, 1);
        const auto plain = LF::font(m::fFooter, LF::medium, 0.06f);
        const auto strong = LF::font(m::fFooter, LF::bold, 0.06f);
        const auto rate = [](double hz) { return juce::String(hz / 1000.0, 1) + " kHz"; };
        drawRuns(g, {{"ENGINE ", plain, ui::theme::footerText},
                     {rate(status_.engine), strong, ui::theme::footerValue},
                     {"  /  HOST ", plain, ui::theme::footerText},
                     {rate(status_.host), strong, ui::theme::footerValue},
                     {"  /  LATENCY ", plain, ui::theme::footerText},
                     {juce::String(status_.latency), strong, ui::theme::footerValue},
                     {"  /  VOICES ", plain, ui::theme::footerText},
                     {juce::String(status_.voices), strong, ui::theme::footerValue}},
                 {12, y, 700, m::footerH}, false);
        drawRuns(g, {{"INFEKT-FM1 " + juce::String(kVersion) + "  /  ENGINE BY J0KERPACK", plain,
                      ui::theme::footerText}},
                 {600, y, 508, m::footerH}, true);
    }

    void resized() override
    {
        prev_.setBounds(172, 7, 24, 44);
        lcd_.setBounds(196, 7, 352, 44);
        next_.setBounds(548, 7, 24, 44);
        int x = 584;
        const std::array<std::pair<juce::TextButton*, int>, 6> buttons = {{
            {&browse_, 72}, {&init_, 50}, {&save_, 54}, {&saveAs_, 72}, {&import_, 66}, {&export_, 66}}};
        for (const auto& [button, width] : buttons) {
            button->setBounds(x, 16, width, 26);
            x += width + 5;
        }
        scale_.setBounds(1032, 16, 76, 26);

        for (int i = 0; i < ui::kPageCount; ++i)
            tabs_[static_cast<std::size_t>(i)].setBounds(12 + i * (m::tabW + m::tabGap), m::headerH + 4,
                                                         m::tabW, m::navH - 4);
        for (auto& page : pages_)
            page->setBounds(getLocalBounds());
        browser_.setBounds(getLocalBounds());
    }

private:
    struct Status {
        double engine = 44100.0, host = 44100.0;
        int latency = 128, voices = 32;
        bool operator!=(const Status& o) const
        {
            return engine != o.engine || host != o.host || latency != o.latency || voices != o.voices;
        }
    };

    void setupButton(juce::TextButton& button, const juce::String& text, std::function<void()> callback)
    {
        button.setButtonText(text);
        button.onClick = std::move(callback);
        addAndMakeVisible(button);
    }

    /* Each page: a transparent component over the canvas holding its sections
     * at their layout rectangles. */
    void buildPages()
    {
        const auto area = layout::contentArea();
        for (int p = 0; p < ui::kPageCount; ++p) {
            auto page = std::make_unique<juce::Component>();
            page->setInterceptsMouseClicks(false, true);
            for (const auto& placed : layout::layoutPage(p, area)) {
                auto section = makeSection(
                    context_, placed.index,
                    [this] { return sourceText(); },
                    [this] {
                        Patch current;
                        processor_.getCurrentPatch(current);
                        return juce::String(current.name());
                    },
                    [this](const juce::String& name) { setPatchName(name); });
                section->setBounds(placed.bounds);
                page->addAndMakeVisible(*section);
                if (auto* patch = dynamic_cast<PatchSection*>(section.get()))
                    patchSections_.push_back(patch);
                sections_.push_back(std::move(section));
            }
            addAndMakeVisible(*page);
            pages_[static_cast<std::size_t>(p)] = std::move(page);
        }
    }

    juce::String sourceText() const
    {
        const int8_t bank = processor_.getSourceBank();
        const int8_t slot = processor_.getSourceSlot();
        if (bank == 0 || bank == 1)
            return (bank == 0 ? "A" : "B") + juce::String(slot + 1).paddedLeft('0', 3);
        if (bank == InfektJuceProcessor::kSourceInit)
            return "INIT";
        if (bank == InfektJuceProcessor::kSourceUser)
            return "USER";
        return "EDIT";
    }

    /* the name's bytes 240..249: printable ASCII, padded with spaces */
    void setPatchName(const juce::String& name)
    {
        for (int i = 0; i < 10; ++i) {
            const juce::juce_wchar ch = i < name.length() ? name[i] : ' ';
            const int byte = ch >= 32 && ch < 127 ? static_cast<int>(ch) : 32;
            if (auto* p = processor_.parameters().getParameter("p" + juce::String(240 + i))) {
                if (static_cast<int>(std::lround(p->convertFrom0to1(p->getValue()))) != byte) {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(byte)));
                    p->endChangeGesture();
                }
            }
        }
        updateHeader();
    }

    void step(int direction)
    {
        const int8_t bank = processor_.getSourceBank();
        const int8_t slot = processor_.getSourceSlot();
        int index = (bank == 0 || bank == 1) && slot >= 0 ? bank * 128 + slot
                                                          : (direction > 0 ? -1 : 256);
        index = (index + direction + 256) % 256;
        if (processor_.loadFactoryPatch(index / 128, index % 128)) {
            currentUserFile_ = juce::File();
            updateHeader();
            lcd_.setParam("PATCH LOADED", {});
        }
    }

    void loadInit()
    {
        processor_.loadInitPatch();
        currentUserFile_ = juce::File();
        updateHeader();
        lcd_.setParam("INIT SAW", {});
    }

    void updateHeader()
    {
        Patch current;
        processor_.getCurrentPatch(current);
        const auto name = current.name();

        const int8_t bank = processor_.getSourceBank();
        const int8_t slot = processor_.getSourceSlot();
        bool edited = false;
        if ((bank == 0 || bank == 1) && slot >= 0 && slot < 128)
            edited = !(current == processor_.factoryBank().bank(bank).slots[static_cast<std::size_t>(slot)]);
        else if (bank == InfektJuceProcessor::kSourceInit)
            edited = !(current == initPatch());
        lcd_.setPatch(sourceText(), name.empty() ? juce::String("UNTITLED") : juce::String(name), edited);

        for (auto* patch : patchSections_)
            patch->update();
    }

    void timerCallback() override
    {
        updateHeader();
        Status s;
        s.engine = processor_.engineSampleRate();
        s.host = processor_.hostSampleRate();
        s.latency = processor_.getLatencySamples();
        if (auto* v = processor_.parameters().getRawParameterValue("maxVoices"))
            s.voices = static_cast<int>(std::lround(v->load()));
        if (s != status_) {
            status_ = s;
            repaint(0, m::canvasH - m::footerH, m::canvasW, m::footerH);
        }
    }

    void refreshScaleCombo()
    {
        const auto mode = owner_.scaleMode();
        static const char* const kModes[] = {"auto", "90", "100", "110", "125", "150", "200"};
        for (int i = 0; i < 7; ++i)
            if (mode.equalsIgnoreCase(kModes[i]))
                scale_.setSelectedId(i + 1, juce::dontSendNotification);
    }

    void save()
    {
        if (currentUserFile_.existsAsFile()) {
            saveToFile(currentUserFile_, true);
            return;
        }
        saveDialog(true);
    }

    juce::File defaultFile() const
    {
        Patch current;
        processor_.getCurrentPatch(current);
        return paths::patchesDir().getChildFile(paths::safeFileName(current.name()) + ".syx");
    }

    void saveDialog(bool changeSource)
    {
        paths::patchesDir().createDirectory();
        fileChooser_ = std::make_unique<juce::FileChooser>(
            "Save InfeKt-FM1 Patch", defaultFile(), "*.syx", true, false, this);

        juce::Component::SafePointer<Content> safe(this);
        fileChooser_->launchAsync(
            juce::FileBrowserComponent::saveMode
                | juce::FileBrowserComponent::canSelectFiles
                | juce::FileBrowserComponent::warnAboutOverwriting,
            [safe, changeSource](const juce::FileChooser& chooser) {
                if (!safe)
                    return;
                auto file = chooser.getResult();
                if (file == juce::File())
                    return;
                if (!file.hasFileExtension("syx"))
                    file = file.withFileExtension(".syx");
                safe->saveToFile(file, changeSource);
            });
    }

    void saveToFile(const juce::File& file, bool changeSource)
    {
        Patch current;
        processor_.getCurrentPatch(current);

        ParsedPatch parsed;
        parsed.patch = current;
        parsed.bank = 1;
        parsed.program = 0;
        parsed.checksumOk = true;
        parsed.source = "user";

        const auto bytes = PatchFile::writeSingle(parsed, true);
        if (!paths::writeFileAtomically(file, bytes.data(), bytes.size())) {
            lcd_.setParam("COULD NOT WRITE", file.getFileName());
            return;
        }
        if (changeSource) {
            currentUserFile_ = file;
            processor_.loadPatch(current, InfektJuceProcessor::kSourceUser, -1);
        }
        lcd_.setParam("SAVED", file.getFileName());
        updateHeader();
    }

    void importDialog()
    {
        paths::patchesDir().createDirectory();
        fileChooser_ = std::make_unique<juce::FileChooser>(
            "Import InfeKt-FM1 Patch", paths::patchesDir(), "*.syx", true, false, this);

        juce::Component::SafePointer<Content> safe(this);
        fileChooser_->launchAsync(
            juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safe](const juce::FileChooser& chooser) {
                if (!safe)
                    return;
                const auto file = chooser.getResult();
                if (file == juce::File())
                    return;
                juce::MemoryBlock data;
                if (!file.loadFileAsData(data)) {
                    safe->lcd_.setParam("COULD NOT READ", file.getFileName());
                    return;
                }
                const auto parsed = PatchFile::parse(
                    static_cast<const uint8_t*>(data.getData()),
                    static_cast<std::size_t>(data.getSize()), file.getFileName().toStdString());
                if (parsed.patches.empty()) {
                    safe->lcd_.setParam("NO PATCH IN", file.getFileName());
                    return;
                }
                safe->processor_.loadPatch(parsed.patches.front().patch,
                                           InfektJuceProcessor::kSourceUser, -1);
                safe->currentUserFile_ = file;
                safe->updateHeader();
                safe->lcd_.setParam("IMPORTED", file.getFileName());
            });
    }

    InfektEditor& owner_;
    InfektJuceProcessor& processor_;
    bool reverb_ = false;
    ControlContext context_;
    std::unique_ptr<juce::ParameterAttachment> modeAttachment_;

    juce::TextButton prev_, next_;
    Lcd lcd_;
    juce::TextButton browse_, init_, save_, saveAs_, import_, export_;
    juce::ComboBox scale_;
    std::array<juce::TextButton, ui::kPageCount> tabs_;
    std::array<std::unique_ptr<juce::Component>, ui::kPageCount> pages_;
    std::vector<std::unique_ptr<SectionPanel>> sections_;
    std::vector<PatchSection*> patchSections_;
    PatchBrowser browser_;
    Status status_;
    std::unique_ptr<juce::FileChooser> fileChooser_;
    juce::File currentUserFile_;
};

InfektEditor::InfektEditor(InfektJuceProcessor& processor)
    : AudioProcessorEditor(&processor), processor_(processor)
{
    setLookAndFeel(&lookAndFeel_);
    setOpaque(true);
    setResizable(true, true);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio(static_cast<double>(canvasWidth) / canvasHeight);
    setResizeLimits(canvasWidth * 9 / 10, canvasHeight * 9 / 10, canvasWidth * 3, canvasHeight * 3);

    content_ = std::make_unique<Content>(*this, processor_);
    addAndMakeVisible(*content_);
    applyScale(paths::loadScaleMode());
}

InfektEditor::~InfektEditor()
{
    content_.reset();
    setLookAndFeel(nullptr);
}

void InfektEditor::paint(juce::Graphics& g)
{
    g.fillAll(LF::colour(ui::theme::bg));
}

void InfektEditor::resized()
{
    if (!content_)
        return;
    const float scale = juce::jmin(static_cast<float>(getWidth()) / canvasWidth,
                                   static_cast<float>(getHeight()) / canvasHeight);
    content_->setBounds(0, 0, canvasWidth, canvasHeight);
    content_->setTransform(juce::AffineTransform::scale(scale));
}

void InfektEditor::showPatchBrowser()
{
    if (content_)
        content_->showPatchBrowser();
}

void InfektEditor::hidePatchBrowser()
{
    if (content_)
        content_->hidePatchBrowser();
}

void InfektEditor::showPage(int page)
{
    if (content_)
        content_->showPage(juce::jlimit(0, ui::kPageCount - 1, page));
}

void InfektEditor::applyScale(const juce::String& mode)
{
    const juce::String previous = scaleMode_;
    float scale = 1.0f;
    if (mode.equalsIgnoreCase("auto")) {
        scaleMode_ = "auto";
        auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
        const auto area = display ? display->userBounds.toNearestInt()
                                  : juce::Rectangle<int>(0, 0, 1920, 1080);
        /* the largest step that leaves room for a host's window frame */
        const float fit = juce::jmin((area.getWidth() - 40.0f) / canvasWidth,
                                     (area.getHeight() - 60.0f) / canvasHeight);
        static constexpr float ladder[] = {0.9f, 1.0f, 1.1f, 1.25f, 1.5f, 2.0f, 2.5f, 3.0f};
        scale = ladder[0];
        for (float step : ladder)
            if (step <= fit)
                scale = step;
    } else {
        const int percent = juce::jlimit(90, 300, static_cast<int>(std::lround(mode.getFloatValue())));
        scaleMode_ = juce::String(percent);
        scale = static_cast<float>(percent) / 100.0f;
    }

    const int width = static_cast<int>(std::lround(canvasWidth * scale));
    const int height = static_cast<int>(std::lround(canvasHeight * scale));
    if (getWidth() != width || getHeight() != height)
        setSize(width, height);

    if (scaleMode_ != previous)
        paths::saveScaleMode(scaleMode_);   /* (persist only a real change, not every editor open) */
    resized();
    if (content_)
        content_->syncScaleCombo();
}

} // namespace infekt::gui
