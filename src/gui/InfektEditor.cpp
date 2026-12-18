/* SPDX-License-Identifier: AGPL-3.0-only */
#include "InfektEditor.h"

#include "AppSettings.h"
#include "BankImport.h"
#include "LayoutEngine.h"
#include "Meters.h"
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

float autoScale()
{
    auto* display = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
    const auto area = display ? display->userBounds.toNearestInt()
                              : juce::Rectangle<int>(0, 0, 1920, 1080);
    /* the largest step that leaves room for a host's window frame */
    const float fit = juce::jmin((area.getWidth() - 40.0f) / ui::metrics::canvasW,
                                 (area.getHeight() - 60.0f) / ui::metrics::canvasH);
    static constexpr float ladder[] = {0.9f, 1.0f, 1.1f, 1.25f, 1.5f, 2.0f, 2.5f, 3.0f};
    float scale = ladder[0];
    for (float step : ladder)
        if (step <= fit)
            scale = step;
    return scale;
}

Appearance editorAppearance()
{
    paths::ensureSettingsFile();
    const auto settings = paths::loadAppSettings();
    return resolveAppearance(settings.gui, settings.chrome, settings.colorway);
}

/* Text runs drawn one after another (the logo, the status line). */
struct Run {
    juce::String text;
    juce::Font font;
    juce::Colour colour;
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
        g.setColour(r.colour);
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
        if (isTactileSkin()) {
            const auto r = b.toFloat().reduced(0.5f);
            g.setColour(palette().lcd);
            g.fillRoundedRectangle(r, 3.0f);
            juce::ColourGradient shade(juce::Colours::black.withAlpha(0.55f), 0.0f, r.getY(),
                                       juce::Colours::transparentBlack, 0.0f, r.getY() + 5.0f, false);
            g.setGradientFill(shade);
            g.fillRoundedRectangle(r, 3.0f);
            g.setColour(juce::Colours::white.withAlpha(0.04f));
            g.fillRect(r.getX() + 1.0f, r.getBottom() - 1.0f, r.getWidth() - 2.0f, 1.0f);
            g.setColour(palette().lcdLine);
            g.drawRoundedRectangle(r, 3.0f, 1.0f);
        } else {
            g.setColour(palette().lcd);
            g.fillRect(b);
            g.setColour(palette().lcdLine);
            g.drawRect(b, 1);
        }

        g.setColour(palette().lcdSource);
        g.setFont(LF::font(m::fLcdSource, LF::bold));
        g.drawText(source_, 10, 6, 50, 22, juce::Justification::centredLeft, false);
        g.setColour(palette().lcdName);
        g.setFont(LF::font(m::fLcdName, LF::bold, 0.02f));
        g.drawText(name_, 60, 4, 200, 24, juce::Justification::centredLeft, true);
        if (edited_) {
            g.setColour(palette().edited);
            g.setFont(LF::font(m::fLcdParam, LF::bold, 0.06f));
            g.drawText("EDITED", 260, 6, 80, 22, juce::Justification::centredRight, false);
        }

        const auto line = juce::Rectangle<int>(10, 28, getWidth() - 20, 13);
        if (paramName_.isEmpty()) {
            drawRuns(g, {{"HOVER OR DRAG A CONTROL", LF::font(m::fLcdParam, LF::medium, 0.02f), palette().lcdParam}},
                     line, false);
        } else {
            drawRuns(g, {{paramName_ + "   ", LF::font(m::fLcdParam, LF::medium, 0.02f), palette().lcdParam},
                         {paramValue_, LF::font(m::fLcdParam, LF::bold, 0.02f), palette().lcdValue}},
                     line, false);
        }
    }

private:
    juce::String source_ = "INIT", name_ = "Init Saw", paramName_, paramValue_;
    bool edited_ = false;
};

/* The logo's tooltip carries the engine credit that used to sit in the footer. */
class TooltipArea final : public juce::Component,
                          public juce::SettableTooltipClient {
public:
    TooltipArea()
    {
        setTooltip(juce::String("ENGINE BY J0KERPACK - VERSION ") + kVersion);
        setInterceptsMouseClicks(true, false);
    }
};

/* The raw-bytes warning.  It is a child of the scaled content so it covers the
 * whole canvas and grows with the editor. */
class RawWarningDialog final : public juce::Component {
public:
    RawWarningDialog()
    {
        setComponentID("rawWarningDialog");
        setWantsKeyboardFocus(true);
        setInterceptsMouseClicks(true, true);
        setVisible(false);

        cancel_.setButtonText("CANCEL");
        cancel_.onClick = [this] {
            if (onCancel)
                onCancel();
        };
        addAndMakeVisible(cancel_);

        confirm_.setButtonText("I UNDERSTAND - SHOW");
        confirm_.getProperties().set("primary", true);
        confirm_.onClick = [this] {
            if (onConfirm)
                onConfirm();
        };
        addAndMakeVisible(confirm_);
    }

    std::function<void()> onCancel, onConfirm;

    void showWarning()
    {
        setVisible(true);
        toFront(true);
        cancel_.grabKeyboardFocus();
    }

    void hideWarning() { setVisible(false); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colours::black.withAlpha(0.66f));

        g.setColour(palette().panel);
        g.fillRoundedRectangle(panel_.toFloat(), 10.0f);
        g.setColour(palette().panelLine);
        g.drawRoundedRectangle(panel_.toFloat().reduced(0.5f), 10.0f, 1.0f);

        const int x = panel_.getX() + 24;
        const int w = panel_.getWidth() - 48;
        g.setColour(palette().title);
        g.setFont(LF::font(15.0f, LF::bold, 0.08f));
        g.drawText("SHOW RAW PATCH BYTES?", x, panel_.getY() + 18, w, 24,
                   juce::Justification::centredLeft, false);

        g.setColour(palette().hint);
        g.setFont(LF::font(m::fHint, LF::bold, 0.08f));
        g.drawText("PRESERVATION / DEBUG", x, panel_.getY() + 46, w, 16,
                   juce::Justification::centredLeft, false);

        const juce::String body =
            "These 60 bytes are part of the patch format, but they have no supported controls.\n\n"
            "Most of them do nothing. Some can change the sound or behave unpredictably, and the "
            "change is saved with the patch.\n\n"
            "EDIT AT YOUR OWN RISK. Reload the patch to undo changes.\n\n"
            "The setting is global. You can turn it off again in the DEFAULTS panel.";
        g.setColour(palette().label);
        g.setFont(LF::font(12.5f, LF::medium));
        g.drawFittedText(body, x, panel_.getY() + 72, w, panel_.getHeight() - 140,
                         juce::Justification::topLeft, 12);
    }

    void resized() override
    {
        panel_ = juce::Rectangle<int>(660, 330).withCentre(getLocalBounds().getCentre());
        const int y = panel_.getBottom() - 46;
        confirm_.setBounds(panel_.getRight() - 24 - 210, y, 210, 26);
        cancel_.setBounds(panel_.getRight() - 24 - 210 - 8 - 96, y, 96, 26);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!panel_.contains(e.getPosition()) && onCancel)
            onCancel();
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey) {
            if (onCancel)
                onCancel();
            return true;
        }
        return false;
    }

private:
    juce::Rectangle<int> panel_;
    juce::TextButton cancel_, confirm_;
};

} // namespace

class InfektEditor::Content final : public juce::Component,
                                    private juce::MultiTimer {
public:
    Content(InfektEditor& owner, InfektJuceProcessor& processor, bool rawVisible)
        : owner_(owner),
          processor_(processor),
          context_{processor.parameters(),
                   [this] { return reverb_; },
                   [this](const juce::String& name, const juce::String& value) { lcd_.setParam(name, value); }},
          browser_(processor),
          rawVisible_(rawVisible)
    {
        setOpaque(true);
        currentUserFile_ = processor_.getSourceBank() == InfektJuceProcessor::kSourceUser
                               ? processor_.getUserPatchFile()
                               : juce::File();

        /* the delay / reverb mode relabels and dims controls on every page */
        if (auto* mode = processor_.parameters().getParameter("p112")) {
            modeAttachment_ = std::make_unique<juce::ParameterAttachment>(
                *mode, [this](float v) {
                    /* refresh on every mode change: OFF <-> delay keeps the
                     * same reverb flag but changes the FX-off muting */
                    reverb_ = isReverbMode(static_cast<int>(std::lround(v)));
                    for (auto& s : sections_)
                        s->refresh();
                });
        }

        setupButton(prev_, "<", [this] { step(-1); });
        setupButton(next_, ">", [this] { step(1); });
        addAndMakeVisible(lcd_);
        setupButton(browse_, "BROWSE", [this] { browser_.show(); });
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
            owner_.applyScale(text == "AUTO" ? juce::String("auto")
                                             : text.upToFirstOccurrenceOf("%", false, false));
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

        if (auto* resampler = processor_.parameters().getParameter("resampler")) {
            resamplerAttachment_ = std::make_unique<juce::ParameterAttachment>(
                *resampler, [this](float) {
                    if (defaultsSection_)
                        defaultsSection_->refresh();
                });
            resamplerAttachment_->sendInitialUpdate();
        }

        browser_.onPatchLoaded = [this] {
            /* A factory or init patch has no user file: SAVE must prompt, not
             * overwrite whatever user patch was loaded before. */
            if (processor_.getSourceBank() != InfektJuceProcessor::kSourceUser) {
                currentUserFile_ = juce::File();
                processor_.setUserPatchFile({});
            }
            updateHeader();
            lcd_.setParam("PATCH LOADED", {});
        };
        browser_.onUserPatchLoaded = [this](const juce::File& file) {
            currentUserFile_ = file;
            processor_.setUserPatchFile(file);
        };
        browser_.onBankFileImport = [this](const juce::File& file) { importFile(file); };
        addChildComponent(browser_);
        addChildComponent(dialog_);
        dialog_.onCancel = [this] { cancelShowRawBytes(); };
        dialog_.onConfirm = [this] { confirmShowRawBytes(); };

        addAndMakeVisible(headerMeter_);
        addAndMakeVisible(logoHit_);

        refreshRawTab();
        showPage(0);
        if (modeAttachment_)
            modeAttachment_->sendInitialUpdate();
        updateHeader();
        refreshScaleCombo();
        updateMeters();
        startTimer(0, 200);
        startTimer(1, 33);
    }

    ~Content() override
    {
        stopTimer(0);
        stopTimer(1);
    }

    void showPatchBrowser() { browser_.show(); }
    void hidePatchBrowser() { browser_.hide(); }
    void syncScaleCombo()
    {
        refreshScaleCombo();
        if (defaultsSection_)
            defaultsSection_->refresh();
    }

    void showPage(int page)
    {
        if (page == 4 && !rawVisible_)
            return;
        currentPage_ = juce::jlimit(0, ui::kPageCount - 1, page);
        for (int i = 0; i < ui::kPageCount; ++i) {
            const bool on = i == currentPage_;
            tabs_[static_cast<std::size_t>(i)].setToggleState(on, juce::dontSendNotification);
            pages_[static_cast<std::size_t>(i)]->setVisible(on);
        }
        if (currentPage_ == 3 && defaultsSection_)
            defaultsSection_->refresh();
    }

    int currentPage() const { return currentPage_; }
    bool rawBytesTabVisible() const { return rawVisible_; }

    void requestShowRawBytes()
    {
        if (!rawVisible_)
            dialog_.showWarning();
    }

    void confirmShowRawBytes()
    {
        paths::writeSettings({{"showRawPatchBytes", true}});
        rawVisible_ = true;
        dialog_.hideWarning();
        refreshRawTab();
        showPage(4);
        if (defaultsSection_)
            defaultsSection_->refresh();
    }

    void cancelShowRawBytes()
    {
        paths::writeSettings({{"showRawPatchBytes", false}});
        dialog_.hideWarning();
        if (defaultsSection_)
            defaultsSection_->refresh();
    }

    void setShowRawBytes(bool enabled)
    {
        if (enabled) {
            requestShowRawBytes();
            return;
        }
        if (!rawVisible_)
            return;
        paths::writeSettings({{"showRawPatchBytes", false}});
        rawVisible_ = false;
        refreshRawTab();
        if (currentPage_ == 4)
            showPage(3);
        if (defaultsSection_)
            defaultsSection_->refresh();
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette().bg);

        /* the header and the tab strip are one plate */
        g.setColour(palette().header);
        g.fillRect(0, 0, m::canvasW, m::headerH + m::navH);
        if (isTactileSkin()) {
            g.setColour(juce::Colours::white.withAlpha(0.04f));
            g.fillRect(0, 0, m::canvasW, 1);
            g.setColour(juce::Colours::black.withAlpha(0.20f));
            g.fillRect(0, m::headerH + m::navH - 2, m::canvasW, 1);
        }

        const auto logoFont = LF::font(m::fLogo, LF::bold, 0.03f);
        if (isTactileSkin()) {
            /* soft cobalt/red glow behind the wordmark, like the mockup's
             * 0 0 14px text-shadow */
            const auto glow = LF::colour(palette().accent).withAlpha(0.11f);
            for (const auto offset : {juce::Point<int>(0, 1), juce::Point<int>(1, 0),
                                      juce::Point<int>(-1, 0), juce::Point<int>(0, -1)})
                drawRuns(g, {{"INFEKT-FM1", logoFont, glow}},
                         {14 + offset.x, 10 + offset.y, 160, 26}, false);
        }
        drawRuns(g, {{"INFEKT", logoFont, palette().title}, {"-FM1", logoFont, palette().accent}},
                 {14, 10, 160, 26}, false);
        g.setColour(palette().hint);
        g.setFont(LF::font(m::fLogoSub, LF::medium, 0.2f));
        g.drawText("VA SYNTHESIZER", 15, 36, 160, 11, juce::Justification::centredLeft, false);
        g.setColour(palette().hint);
        g.setFont(LF::font(m::fHint, LF::bold, 0.1f));
        g.drawText("UI", 1004, 16, 24, 26, juce::Justification::centredRight, false);

        /* the status line lives in the free end of the tab strip; the raw
         * tab takes the fifth slot, so the line compacts when it is shown */
        const bool compact = rawVisible_;
        const auto plain = LF::font(compact ? 7.5f : 9.0f, LF::medium, compact ? 0.02f : 0.04f);
        const auto strong = LF::font(compact ? 8.0f : 9.5f, LF::bold, compact ? 0.02f : 0.04f);
        const auto sep = juce::String(compact ? " / " : "  /  ");
        const auto rate = [](double hz) { return juce::String(hz / 1000.0, 1) + " kHz"; };
        const int statusX = compact ? m::padX + 5 * (m::tabW + m::tabGap) + 8
                                    : m::padX + 4 * (m::tabW + m::tabGap) + 10;
        drawRuns(g, {{"ENGINE ", plain, palette().footerText},
                     {rate(status_.engine), strong, palette().footerValue},
                     {sep + "HOST ", plain, palette().footerText},
                     {rate(status_.host), strong, palette().footerValue},
                     {sep + "LATENCY ", plain, palette().footerText},
                     {juce::String(status_.latency), strong, palette().footerValue},
                     {sep + "VOICES ", plain, palette().footerText},
                     {juce::String(status_.voices), strong, palette().footerValue}},
                 {statusX, m::headerH + 11, m::canvasW - m::padX - statusX, 12}, true);

        /* one rule under the whole chrome */
        g.setColour(palette().headerLine);
        g.fillRect(0, m::headerH + m::navH - 1, m::canvasW, 1);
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
        headerMeter_.setBounds(140, 15, 15, 28);
        logoHit_.setBounds(14, 10, 160, 26);

        for (int i = 0; i < ui::kPageCount; ++i)
            tabs_[static_cast<std::size_t>(i)].setBounds(m::padX + i * (m::tabW + m::tabGap),
                                                         m::headerH + 4, m::tabW - 8, m::navH - 9);
        for (auto& page : pages_)
            page->setBounds(getLocalBounds());
        browser_.setBounds(getLocalBounds());
        dialog_.setBounds(getLocalBounds());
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

    void refreshRawTab()
    {
        tabs_[4].setVisible(rawVisible_);
        repaint(698, m::headerH + 11, m::canvasW - m::padX - 698, 12);
    }

    int resamplerIndex() const
    {
        if (auto* p = dynamic_cast<const juce::AudioParameterChoice*>(
                processor_.parameters().getParameter("resampler")))
            return p->getIndex();
        return 3;
    }

    juce::String resamplerText() const
    {
        if (auto* p = dynamic_cast<const juce::AudioParameterChoice*>(
                processor_.parameters().getParameter("resampler")))
            return p->getCurrentValueAsText();
        return "HIGH";
    }

    juce::String zoomText() const
    {
        const auto mode = owner_.scaleMode();
        return mode == "auto" ? juce::String("AUTO") : mode + "%";
    }

    bool boolParam(const char* id) const
    {
        if (auto* v = processor_.parameters().getRawParameterValue(id))
            return v->load() > 0.5f;
        return false;
    }

    juce::String soundDefaultsText() const
    {
        return juce::String("REV FULL ") + (boolParam("reverbFull") ? "ON" : "OFF")
             + "   OSC CLEAN " + (boolParam("oscClean") ? "ON" : "OFF")
             + "   FLT SMOOTH " + (boolParam("filterSmooth") ? "ON" : "OFF")
             + "   LIMITER " + (boolParam("limiter") ? "ON" : "OFF");
    }

    void saveDefaults()
    {
        const auto mode = owner_.scaleMode();
        paths::writeSettings({
            {"uiScale", mode},
            {"resamplerDefault", resamplerIndex()},
            {"reverbFullDefault", boolParam("reverbFull")},
            {"oscCleanDefault", boolParam("oscClean")},
            {"filterSmoothDefault", boolParam("filterSmooth")},
            {"limiterDefault", boolParam("limiter")},
        });
        if (defaultsSection_)
            defaultsSection_->refresh();
    }

    /* Each page: a transparent component over the canvas holding its sections
     * at their layout rectangles. */
    void buildPages()
    {
        const auto area = layout::contentArea();
        for (int p = 0; p < ui::kPageCount; ++p) {
            auto page = std::make_unique<juce::Component>();
            page->setInterceptsMouseClicks(false, true);
            page->setComponentID("page" + juce::String(p));
            for (const auto& placed : layout::layoutPage(p, area)) {
                SectionActions actions;
                actions.saveDefaults = [this] { saveDefaults(); };
                actions.setRawVisible = [this](bool on) { setShowRawBytes(on); };
                actions.rawVisible = [this] { return rawVisible_; };
                actions.zoomText = [this] { return zoomText(); };
                actions.resamplingText = [this] { return resamplerText(); };
                actions.soundDefaultsText = [this] { return soundDefaultsText(); };

                auto section = makeSection(
                    context_, placed.index,
                    [this] { return sourceText(); },
                    [this] {
                        Patch current;
                        processor_.getCurrentPatch(current);
                        return juce::String(current.name());
                    },
                    [this](const juce::String& name) { setPatchName(name); },
                    actions);
                section->setBounds(placed.bounds);
                page->addAndMakeVisible(*section);
                if (auto* patch = dynamic_cast<PatchSection*>(section.get()))
                    patchSections_.push_back(patch);
                if (auto* defaults = dynamic_cast<DefaultsSection*>(section.get()))
                    defaultsSection_ = defaults;
                if (auto* output = dynamic_cast<OutputSection*>(section.get()))
                    outputSection_ = output;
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

        /* A user patch belongs to the folder it was loaded from: the top
         * buttons walk that folder's .syx files, not the factory banks. */
        if (bank == InfektJuceProcessor::kSourceUser && currentUserFile_.existsAsFile()) {
            std::vector<juce::File> files;
            for (const auto& file : currentUserFile_.getParentDirectory().findChildFiles(
                     juce::File::findFiles, false, "*.syx"))
                files.push_back(file);
            std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b) {
                return a.getFileName().compareIgnoreCase(b.getFileName()) < 0;
            });

            int index = -1;
            for (int i = 0; i < static_cast<int>(files.size()); ++i)
                if (files[static_cast<std::size_t>(i)] == currentUserFile_)
                    index = i;

            if (index >= 0) {
                const int count = static_cast<int>(files.size());
                for (int attempt = 1; attempt <= count; ++attempt) {
                    const int next = ((index + direction * attempt) % count + count) % count;
                    const auto& file = files[static_cast<std::size_t>(next)];
                    juce::MemoryBlock data;
                    if (!file.loadFileAsData(data))
                        continue;
                    const auto parsed = PatchFile::parse(
                        static_cast<const uint8_t*>(data.getData()),
                        static_cast<std::size_t>(data.getSize()),
                        file.getFileName().toStdString());
                    if (parsed.patches.empty())
                        continue;
                    if (parsed.patches.size() > 1)
                        continue;   /* a bank is imported, never stepped as one patch */
                    processor_.loadPatch(parsed.patches.front().patch,
                                         InfektJuceProcessor::kSourceUser, -1);
                    currentUserFile_ = file;
                    processor_.setUserPatchFile(file);
                    updateHeader();
                    lcd_.setParam("PATCH LOADED", file.getFileName());
                    return;
                }
            }
            return;
        }

        const int8_t slot = processor_.getSourceSlot();
        int index = (bank == 0 || bank == 1) && slot >= 0 ? bank * 128 + slot
                                                          : (direction > 0 ? -1 : 256);
        index = (index + direction + 256) % 256;
        if (processor_.loadFactoryPatch(index / 128, index % 128)) {
            currentUserFile_ = juce::File();
            processor_.setUserPatchFile({});
            updateHeader();
            lcd_.setParam("PATCH LOADED", {});
        }
    }

    void loadInit()
    {
        processor_.loadInitPatch();
        currentUserFile_ = juce::File();
        processor_.setUserPatchFile({});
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

    void timerCallback(int timerID) override
    {
        if (timerID == 1) {
            updateMeters();
            return;
        }
        updateHeader();
        Status s;
        s.engine = processor_.engineSampleRate();
        s.host = processor_.hostSampleRate();
        s.latency = processor_.getLatencySamples();
        if (auto* v = processor_.parameters().getRawParameterValue("maxVoices"))
            s.voices = static_cast<int>(std::lround(v->load()));
        if (s != status_) {
            status_ = s;
            repaint(698, m::headerH + 11, m::canvasW - m::padX - 698, 12);
        }
        if (currentPage_ == 3 && defaultsSection_)
            defaultsSection_->refresh();
    }

    void updateMeters()
    {
        const auto reading = processor_.outputMeter();
        headerMeter_.setReading(reading);
        if (outputSection_)
            outputSection_->setMeter(reading);
    }

    void refreshScaleCombo()
    {
        const auto mode = owner_.scaleMode();
        static const char* const kModes[] = {"auto", "90", "100", "110", "125", "150", "200"};
        for (int i = 0; i < 7; ++i) {
            if (mode.equalsIgnoreCase(kModes[i])) {
                scale_.setSelectedId(i + 1, juce::dontSendNotification);
                return;
            }
        }
        const int percent = juce::jlimit(90, 300, mode.getIntValue());
        scale_.setText(juce::String(percent) + "%", juce::dontSendNotification);
    }

    void save()
    {
        if (processor_.getSourceBank() == InfektJuceProcessor::kSourceUser
            && currentUserFile_.existsAsFile()) {
            saveToFile(currentUserFile_, true);
            return;
        }
        saveDialog(true);
    }

    juce::File defaultFile() const
    {
        Patch current;
        processor_.getCurrentPatch(current);
        auto folder = paths::patchesDir();
        if (currentUserFile_.existsAsFile())
            folder = currentUserFile_.getParentDirectory();
        return folder.getChildFile(paths::safeFileName(current.name()) + ".syx");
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

        /* Never replace a multi-patch bank with one patch. */
        if (file.existsAsFile()) {
            juce::MemoryBlock existing;
            if (file.loadFileAsData(existing)) {
                const auto existingParsed = PatchFile::parse(
                    static_cast<const uint8_t*>(existing.getData()),
                    static_cast<std::size_t>(existing.getSize()),
                    file.getFileName().toStdString());
                if (existingParsed.multi || existingParsed.patches.size() > 1) {
                    lcd_.setParam("BANK FILE", "USE IMPORT");
                    return;
                }
            }
        }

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
            processor_.setPatchSource(InfektJuceProcessor::kSourceUser, -1);
            processor_.setUserPatchFile(file);
        }
        lcd_.setParam("SAVED", file.getFileName());
        updateHeader();
    }

    void importFile(const juce::File& file)
    {
        const auto result = importPatchFile(file, paths::patchesDir());
        switch (result.status) {
        case ImportResult::Status::single:
            processor_.loadPatch(result.patches.front().patch,
                                 InfektJuceProcessor::kSourceUser, -1);
            currentUserFile_ = file;
            processor_.setUserPatchFile(file);
            updateHeader();
            lcd_.setParam("IMPORTED", file.getFileName());
            break;
        case ImportResult::Status::bank:
            processor_.loadPatch(result.patches.front().patch,
                                 InfektJuceProcessor::kSourceUser, -1);
            currentUserFile_ = result.files.front();
            processor_.setUserPatchFile(result.files.front());
            browser_.refresh();
            updateHeader();
            lcd_.setParam("IMPORTED BANK",
                          result.folder.getFileName() + " / "
                              + juce::String(result.patches.size()) + " PATCHES");
            break;
        case ImportResult::Status::unsupportedMulti:
            lcd_.setParam("UNSUPPORTED", "MULTI-PROGRAM DUMP");
            break;
        case ImportResult::Status::noPatch:
            lcd_.setParam("NO PATCH IN", file.getFileName());
            break;
        case ImportResult::Status::error:
            lcd_.setParam("IMPORT FAILED", result.error);
            break;
        case ImportResult::Status::none:
        default:
            break;
        }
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
                safe->importFile(file);
            });
    }

    InfektEditor& owner_;
    InfektJuceProcessor& processor_;
    bool reverb_ = false;
    ControlContext context_;
    std::unique_ptr<juce::ParameterAttachment> modeAttachment_;
    std::unique_ptr<juce::ParameterAttachment> resamplerAttachment_;

    juce::TextButton prev_, next_;
    Lcd lcd_;
    HeaderMeter headerMeter_;
    juce::TextButton browse_, init_, save_, saveAs_, import_, export_;
    juce::ComboBox scale_;
    std::array<juce::TextButton, ui::kPageCount> tabs_;
    std::array<std::unique_ptr<juce::Component>, ui::kPageCount> pages_;
    std::vector<std::unique_ptr<SectionPanel>> sections_;
    std::vector<PatchSection*> patchSections_;
    DefaultsSection* defaultsSection_ = nullptr;
    OutputSection* outputSection_ = nullptr;
    PatchBrowser browser_;
    RawWarningDialog dialog_;
    TooltipArea logoHit_;
    Status status_;
    std::unique_ptr<juce::FileChooser> fileChooser_;
    juce::File currentUserFile_;
    bool rawVisible_ = false;
    int currentPage_ = 0;
};

InfektEditor::InfektEditor(InfektJuceProcessor& processor)
    : AudioProcessorEditor(&processor), processor_(processor), lookAndFeel_(editorAppearance())
{
    setActiveAppearance(lookAndFeel_.appearance());
    setLookAndFeel(&lookAndFeel_);
    setOpaque(true);
    setResizable(true, true);
    if (auto* constrainer = getConstrainer())
        constrainer->setFixedAspectRatio(static_cast<double>(canvasWidth) / canvasHeight);
    setResizeLimits(canvasWidth * 9 / 10, canvasHeight * 9 / 10, canvasWidth * 3, canvasHeight * 3);

    const auto settings = paths::loadAppSettings();
    content_ = std::make_unique<Content>(*this, processor_, settings.showRawPatchBytes);
    addAndMakeVisible(*content_);

    juce::String mode = settings.uiScale;
    const int code = processor_.editorScaleCode();
    if (code == 1)
        mode = "auto";
    else if (code >= 2)
        mode = juce::String(code);
    applyScale(mode);
}

InfektEditor::~InfektEditor()
{
    content_.reset();
    setLookAndFeel(nullptr);
}

void InfektEditor::paint(juce::Graphics& g)
{
    g.fillAll(palette().bg);
}

void InfektEditor::resized()
{
    if (!content_)
        return;
    const float scale = juce::jmin(static_cast<float>(getWidth()) / canvasWidth,
                                   static_cast<float>(getHeight()) / canvasHeight);
    content_->setBounds(0, 0, canvasWidth, canvasHeight);
    content_->setTransform(juce::AffineTransform::scale(scale));

    if (applyingScale_)
        return;

    const bool matchesAuto = scaleMode_ == "auto"
        && getWidth() == static_cast<int>(std::lround(canvasWidth * autoScale()))
        && getHeight() == static_cast<int>(std::lround(canvasHeight * autoScale()));
    if (matchesAuto) {
        processor_.setEditorScaleCode(1);
        content_->syncScaleCombo();
        return;
    }

    const int percent = juce::jlimit(90, 300, static_cast<int>(std::lround(scale * 100.0f)));
    scaleMode_ = juce::String(percent);
    processor_.setEditorScaleCode(percent);
    content_->syncScaleCombo();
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

int InfektEditor::currentPage() const
{
    return content_ ? content_->currentPage() : 0;
}

bool InfektEditor::rawBytesTabVisible() const
{
    return content_ && content_->rawBytesTabVisible();
}

void InfektEditor::requestShowRawBytes()
{
    if (content_)
        content_->requestShowRawBytes();
}

void InfektEditor::confirmShowRawBytes()
{
    if (content_)
        content_->confirmShowRawBytes();
}

void InfektEditor::cancelShowRawBytes()
{
    if (content_)
        content_->cancelShowRawBytes();
}

void InfektEditor::setShowRawBytes(bool enabled)
{
    if (content_)
        content_->setShowRawBytes(enabled);
}

void InfektEditor::applyScale(const juce::String& mode)
{
    float scale = 1.0f;
    if (mode.equalsIgnoreCase("auto")) {
        scaleMode_ = "auto";
        scale = autoScale();
    } else {
        const int percent = juce::jlimit(90, 300, static_cast<int>(std::lround(mode.getFloatValue())));
        scaleMode_ = juce::String(percent);
        scale = static_cast<float>(percent) / 100.0f;
    }

    const int width = static_cast<int>(std::lround(canvasWidth * scale));
    const int height = static_cast<int>(std::lround(canvasHeight * scale));
    applyingScale_ = true;
    if (getWidth() != width || getHeight() != height)
        setSize(width, height);
    resized();
    applyingScale_ = false;

    processor_.setEditorScaleCode(scaleMode_ == "auto" ? 1 : scaleMode_.getIntValue());
    if (content_)
        content_->syncScaleCombo();
}

} // namespace infekt::gui
