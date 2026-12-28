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
    std::function<void()> onPrev, onNext, onBrowse;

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

    void mouseMove(const juce::MouseEvent& e) override
    {
        const int hover = prevRect().contains(e.getPosition()) ? -1
                        : nextRect().contains(e.getPosition()) ? 1 : 0;
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
        if (hover != hoverArrow_) {
            hoverArrow_ = hover;
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (hoverArrow_ != 0) { hoverArrow_ = 0; repaint(); }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!e.mods.isLeftButtonDown())
            return;
        if (prevRect().contains(e.getPosition())) {
            if (onPrev) onPrev();
        } else if (nextRect().contains(e.getPosition())) {
            if (onNext) onNext();
        } else if (onBrowse) {
            onBrowse();
        }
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

        const auto sourceFont = LF::font(m::fLcdSource, LF::bold);
        const float sourceW = juce::GlyphArrangement::getStringWidth(sourceFont, source_);
        g.setColour(palette().lcdSource);
        g.setFont(sourceFont);
        g.drawText(source_, 10, 6, juce::roundToInt(sourceW) + 2, 22,
                   juce::Justification::centredLeft, false);

        const auto editedFont = LF::font(m::fLcdParam, LF::bold, 0.06f);
        const float editedW = juce::GlyphArrangement::getStringWidth(editedFont, "EDITED");
        const int contentRight = getWidth() - 46;
        const float leftBound = 10.0f + sourceW + 8.0f;
        const float rightBound = static_cast<float>(contentRight) - (edited_ ? editedW + 8.0f : 0.0f);
        const int nameX = juce::roundToInt(leftBound);
        const int nameW = juce::jmax(1, juce::roundToInt(rightBound - leftBound));
        g.setColour(palette().lcdName);
        g.setFont(LF::font(m::fLcdName, LF::bold, 0.02f));
        g.drawFittedText(name_, juce::Rectangle<int>(nameX, 4, nameW, 24),
                         juce::Justification::centred, 1, 0.85f);
        if (edited_) {
            g.setColour(palette().edited);
            g.setFont(editedFont);
            g.drawText("EDITED", contentRight - 80, 6, 80, 22,
                       juce::Justification::centredRight, false);
        }

        for (int dir = -1; dir <= 1; dir += 2) {
            const auto r = dir < 0 ? prevRect() : nextRect();
            const bool hot = hoverArrow_ == dir;
            if (hot) {
                g.setColour(juce::Colours::white.withAlpha(0.06f));
                g.fillRoundedRectangle(r.toFloat().reduced(3.0f, 8.0f), 2.0f);
            }
            const float cx = static_cast<float>(r.getCentreX());
            const float cy = static_cast<float>(r.getCentreY());
            const float d = 3.2f;
            juce::Path p;
            if (dir < 0) {
                p.startNewSubPath(cx + d * 0.5f, cy - d);
                p.lineTo(cx - d * 0.5f, cy);
                p.lineTo(cx + d * 0.5f, cy + d);
            } else {
                p.startNewSubPath(cx - d * 0.5f, cy - d);
                p.lineTo(cx + d * 0.5f, cy);
                p.lineTo(cx - d * 0.5f, cy + d);
            }
            g.setColour(LF::colour(hot ? palette().title : palette().arrow));
            g.strokePath(p, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved,
                                                 juce::PathStrokeType::rounded));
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
    juce::Rectangle<int> prevRect() const { return { getWidth() - 44, 0, 18, getHeight() }; }
    juce::Rectangle<int> nextRect() const { return { getWidth() - 26, 0, 18, getHeight() }; }

    juce::String source_ = "INIT", name_ = "Init Saw", paramName_, paramValue_;
    bool edited_ = false;
    int hoverArrow_ = 0;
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

/* The appearance trigger: a compact square with one light and one dark half,
 * matching the synth's rectangular header controls. */
class AppearanceButton final : public juce::Button {
public:
    AppearanceButton() : juce::Button("Appearance")
    {
        setWantsKeyboardFocus(false);
        setMouseClickGrabsKeyboardFocus(false);
    }

    void setOpen(bool open)
    {
        if (open_ != open) {
            open_ = open;
            repaint();
        }
    }

    void paintButton(juce::Graphics& g, bool highlighted, bool) override
    {
        const auto r = getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(LF::colour(palette().well));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(LF::colour(open_ ? palette().accent
                                    : highlighted ? palette().buttonHot : palette().wellLine));
        g.drawRoundedRectangle(r.reduced(0.5f), 3.0f, 1.0f);

        const auto sq = juce::Rectangle<float>(10.0f, 10.0f).withCentre(r.getCentre());
        g.setColour(LF::colour(palette().accent));
        g.fillRoundedRectangle(sq, 1.5f);
        g.setColour(LF::colour(open_ || highlighted ? palette().title
                                                    : palette().label.withAlpha(0.45f)));
        g.drawRoundedRectangle(sq.reduced(0.5f), 1.5f, 1.0f);
    }

private:
    bool open_ = false;
};

/* The appearance popover under the trigger: GUI, chrome and colorway. */
class AppearancePopover final : public juce::Component {
public:
    AppearancePopover(juce::String gui, juce::String chrome, juce::String colorway,
                      std::function<void(juce::String, juce::String, juce::String)> onApply,
                      std::function<void()> onClose)
        : gui_(std::move(gui)), chrome_(std::move(chrome)), colorway_(std::move(colorway)),
          onApply_(std::move(onApply)), onClose_(std::move(onClose))
    {
        setWantsKeyboardFocus(true);
        setMouseClickGrabsKeyboardFocus(true);
    }

    void paint(juce::Graphics& g) override
    {
        const auto t = modalTheme();
        const auto r = getLocalBounds().toFloat();
        const bool tactile = isTactileSkin();
        const auto bg = palette().panelHead.darker(tactile ? 0.10f : 0.14f);
        g.setColour(bg);
        g.fillRoundedRectangle(r, 7.0f);
        g.setColour(palette().wellLine.withAlpha(tactile ? 0.55f : 0.35f));
        g.drawRoundedRectangle(r.reduced(0.5f), 7.0f, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.03f));
        g.drawHorizontalLine(juce::roundToInt(r.getY() + 1.0f),
                             r.getX() + 8.0f, r.getRight() - 8.0f);

        const int w = getWidth();
        g.setColour(LF::colour(palette().title));
        g.setFont(LF::font(11.0f, LF::bold, 0.10f));
        g.drawText("APPEARANCE", 16, 12, w - 120, 20,
                   juce::Justification::centredLeft, false);
        g.setColour(LF::colour(palette().label));
        g.setFont(LF::font(9.5f, LF::medium, 0.03f));
        g.drawText(gui_.toUpperCase() + " / " + colorway_.replace("-", " ").toUpperCase(),
                   w - 172, 12, 158, 20, juce::Justification::centredRight, false);

        g.setColour(t.panelBorder);
        g.drawHorizontalLine(40, 14.0f, static_cast<float>(w - 14));

        auto rowLabel = [&](const juce::String& text, int y, bool faded, const juce::String& note) {
            g.setColour(LF::colour(palette().label.withAlpha(faded ? 0.68f : 1.0f)));
            g.setFont(LF::font(9.5f, LF::bold, 0.08f));
            g.drawText(text, 16, y, w - 200, 14, juce::Justification::centredLeft, false);
            if (note.isNotEmpty()) {
                g.setColour(LF::colour(palette().label.withAlpha(faded ? 0.68f : 0.9f)));
                g.setFont(LF::font(9.5f, LF::medium, 0.01f));
                g.drawText(note, w - 204, y, 188, 14,
                           juce::Justification::centredRight, false);
            }
        };

        rowLabel("GUI STYLE", 50, false, {});
        paintSegment(g, t, 0, {"TACTILE", "FLAT"}, gui_, false);
        rowLabel("CHROME", 104, gui_ == "tactile",
                 gui_ == "tactile" ? "FIXED FRAMES IN TACTILE" : "FLAT CHROME");
        paintSegment(g, t, 1, {"FRAMELESS CARDS", "QUIET FRAMES", "HAIRLINES"},
                     chrome_, gui_ == "tactile");
        g.setColour(LF::colour(palette().label));
        g.setFont(LF::font(9.5f, LF::medium));
        g.drawText(gui_ == "tactile"
                       ? "Tactile ignores chrome - the selector unlocks on FLAT."
                       : "Frameless Cards, Quiet Frames and Hairlines are the flat section styles.",
                   16, 152, w - 32, 14, juce::Justification::centredLeft, false);
        rowLabel("COLORWAY", 178, false, {});
        paintSegment(g, t, 2, {"COBALT", "VIRUS RED"}, colorway_, false);
    }

    void mouseMove(const juce::MouseEvent& e) override
    {
        int row = -1, col = -1;
        hitOption(e.position, row, col);
        if (row != hoverRow_ || col != hoverCol_) {
            hoverRow_ = row;
            hoverCol_ = col;
            repaint();
        }
    }

    void mouseExit(const juce::MouseEvent&) override
    {
        if (hoverRow_ != -1) {
            hoverRow_ = -1;
            hoverCol_ = -1;
            repaint();
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        int row = -1, col = -1;
        if (!hitOption(e.position, row, col))
            return;
        if (row == 0)
            gui_ = col == 0 ? "tactile" : "flat";
        else if (row == 1) {
            if (gui_ == "tactile")
                return;
            static const char* const id[] = {"frameless-cards", "quiet-frames", "hairlines"};
            chrome_ = id[juce::jlimit(0, 2, col)];
        } else {
            colorway_ = col == 0 ? "cobalt" : "virus-red";
        }
        if (onApply_)
            onApply_(gui_, chrome_, colorway_);
    }

    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey) {
            if (onClose_)
                onClose_();
            return true;
        }
        return false;
    }

private:
    juce::Rectangle<int> optionRect(int row, int col) const
    {
        const int x0 = 14, total = getWidth() - 28, gap = 4;
        const int count = row == 1 ? 3 : 2;
        const int cw = (total - gap * (count - 1)) / count;
        const int y = row == 0 ? 66 : row == 1 ? 120 : 194;
        return {x0 + col * (cw + gap), y, cw, 28};
    }

    bool hitOption(juce::Point<float> p, int& row, int& col) const
    {
        for (int r = 0; r < 3; ++r) {
            const int count = r == 1 ? 3 : 2;
            for (int c = 0; c < count; ++c)
                if (optionRect(r, c).toFloat().contains(p)) {
                    row = r;
                    col = c;
                    return true;
                }
        }
        return false;
    }

    void paintSegment(juce::Graphics& g, const ModalTheme& t, int row,
                      std::initializer_list<const char*> labels,
                      const juce::String& current, bool faded)
    {
        int c = 0;
        for (const char* text : labels) {
            const auto rect = optionRect(row, c);
            const bool on = current.equalsIgnoreCase(text);
            const bool hov = hoverRow_ == row && hoverCol_ == c;
            g.setColour(t.cardTop);
            g.fillRoundedRectangle(rect.toFloat(), 3.0f);
            g.setColour(faded ? t.cardBorder
                              : on ? selectionRingColour()
                                   : hov ? palette().accent.withAlpha(0.38f) : t.cardBorder);
            g.drawRoundedRectangle(rect.toFloat().reduced(0.5f), 3.0f, 1.0f);
            g.setColour(faded ? palette().label.withAlpha(0.62f)
                              : on || hov ? palette().title : palette().label);
            g.setFont(LF::font(9.5f, LF::bold, 0.04f));
            g.drawText(text, rect, juce::Justification::centred, false);
            ++c;
        }
    }

    juce::String gui_, chrome_, colorway_;
    std::function<void(juce::String, juce::String, juce::String)> onApply_;
    std::function<void()> onClose_;
    int hoverRow_ = -1, hoverCol_ = -1;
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
                   [this](const juce::String& name, const juce::String& value) { lcd_.setParam(name, value); },
                   [this](const juce::String& id, juce::Component* anchor) { showWavePicker(id, anchor); },
                   [this](const juce::String& id, juce::Component* anchor) { showDistortionPicker(id, anchor); },
                   [this](const juce::String& id, juce::Component* anchor) { showPatternPicker(id, anchor); },
                   [this](const juce::String& id, juce::Component* anchor) { showFilterPicker(id, anchor); },
                   [this] { showRoutingPicker(); },
                   [this](int which, juce::Component* anchor) { showEnvelopeEditor(which, anchor); }},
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

        lcd_.onPrev = [this] { step(-1); };
        lcd_.onNext = [this] { step(1); };
        lcd_.onBrowse = [this] { browser_.show(); };
        lcd_.setComponentID("patchDisplay");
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

        appearanceButton_.setComponentID("appearanceButton");
        appearanceButton_.onClick = [this] { toggleAppearancePopover(); };
        addAndMakeVisible(appearanceButton_);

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
            /* soft cobalt/red glow behind the wordmark, 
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
        g.drawText("UI", 980, 16, 22, 26, juce::Justification::centredRight, false);

        /* the status line lives in the free end of the tab strip; the raw
         * tab takes the fifth slot, so the line compacts when it is shown */
        const bool compact = rawVisible_;
        const auto plain = LF::font(compact ? 8.0f : 10.5f, LF::medium, compact ? 0.02f : 0.04f);
        const auto strong = LF::font(compact ? 8.5f : 11.0f, LF::bold, compact ? 0.02f : 0.04f);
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
        lcd_.setBounds(200, 7, 344, 44);
        int x = 580;
        const std::array<std::pair<juce::TextButton*, int>, 6> buttons = {{
            {&browse_, 72}, {&init_, 50}, {&save_, 54}, {&saveAs_, 72}, {&import_, 66}, {&export_, 66}}};
        for (const auto& [button, width] : buttons) {
            button->setBounds(x, 16, width, 25);
            x += width + 4;
        }
        scale_.setBounds(1006, 16, 70, 26);
        appearanceButton_.setBounds(1082, 16, 26, 26);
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
        else if (bank == InfektJuceProcessor::kSourceUser) {
            edited = true;
            if (currentUserFile_.existsAsFile()) {
                const auto modified = currentUserFile_.getLastModificationTime();
                if (!baselineValid_ || baselineFile_ != currentUserFile_ || baselineTime_ != modified) {
                    baselineValid_ = false;
                    juce::MemoryBlock data;
                    if (currentUserFile_.loadFileAsData(data)) {
                        const auto parsed = PatchFile::parse(
                            static_cast<const uint8_t*>(data.getData()),
                            static_cast<std::size_t>(data.getSize()),
                            currentUserFile_.getFileName().toStdString());
                        if (!parsed.patches.empty()) {
                            baselinePatch_ = parsed.patches.front().patch;
                            baselineFile_ = currentUserFile_;
                            baselineTime_ = modified;
                            baselineValid_ = true;
                        }
                    }
                }
                if (baselineValid_)
                    edited = !(current == baselinePatch_);
            }
        }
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

    void hideAppearancePopover()
    {
        if (appearancePopover_) {
            appearancePopover_.reset();
            appearanceButton_.setOpen(false);
        }
    }

    void hideWavePicker()
    {
        removeMouseListener(this);
        wavePicker_.reset();
        distPicker_.reset();
        patternPicker_.reset();
        filterPicker_.reset();
        routingPicker_.reset();
        envelopeEditor_.reset();
        hideAppearancePopover();
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        const auto pos = e.getEventRelativeTo(this).getPosition();
        if (wavePicker_ && !wavePicker_->getBounds().contains(pos))
            hideWavePicker();
        if (distPicker_ && !distPicker_->getBounds().contains(pos))
            hideWavePicker();
        if (patternPicker_ && !patternPicker_->getBounds().contains(pos))
            hideWavePicker();
        if (filterPicker_ && !filterPicker_->getBounds().contains(pos))
            hideWavePicker();
        if (routingPicker_ && !routingPicker_->getBounds().contains(pos))
            hideWavePicker();
        if (envelopeEditor_ && !envelopeEditor_->getBounds().contains(pos))
            hideWavePicker();
        if (appearancePopover_ && !appearancePopover_->getBounds().contains(pos)
            && !appearanceButton_.getBounds().contains(pos))
            hideWavePicker();
    }

    void toggleAppearancePopover()
    {
        if (appearancePopover_) {
            hideAppearancePopover();
            return;
        }
        hideWavePicker();
        const auto settings = paths::loadAppSettings();
        juce::Component::SafePointer<Content> safe(this);
        appearancePopover_ = std::make_unique<AppearancePopover>(
            settings.gui, settings.chrome, settings.colorway,
            [safe](juce::String gui, juce::String chrome, juce::String colorway) {
                if (safe == nullptr)
                    return;
                juce::Component::SafePointer<InfektEditor> editor(&safe->owner_);
                juce::MessageManager::callAsync([editor, gui, chrome, colorway] {
                    if (editor != nullptr)
                        editor->applyAppearance(gui, chrome, colorway);
                });
            },
            [safe] {
                if (safe != nullptr)
                    safe->hideAppearancePopover();
            });
        addAndMakeVisible(*appearancePopover_);
        const auto area = getLocalArea(&appearanceButton_, appearanceButton_.getLocalBounds());
        constexpr int w = 392, h = 236;
        int x = juce::jlimit(0, juce::jmax(0, getWidth() - w), area.getRight() - w);
        int y = area.getBottom() + 4;
        if (y + h > getHeight())
            y = area.getY() - h - 4;
        y = juce::jlimit(0, juce::jmax(0, getHeight() - h), y);
        appearancePopover_->setBounds(x, y, w, h);
        appearancePopover_->toFront(true);
        appearancePopover_->grabKeyboardFocus();
        appearanceButton_.setOpen(true);
        juce::MessageManager::callAsync([safe] {
            if (safe != nullptr && safe->appearancePopover_ != nullptr)
                safe->addMouseListener(safe, true);
        });
    }

    void showPatternPicker(const juce::String& id, juce::Component* anchor)
    {
        hideWavePicker();
        int current = 0;
        if (auto* raw = processor_.parameters().getRawParameterValue(id))
            current = juce::jlimit(0, 61, static_cast<int>(std::lround(raw->load())));
        constexpr int w = 520, h = 316;
        patternPicker_ = std::make_unique<PatternPickerOverlay>(
            current,
            [this, id](int v) {
                if (auto* p = processor_.parameters().getParameter(id))
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(v)));
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                    if (safe != nullptr) safe->hideWavePicker();
                });
            },
            [this] {
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                    if (safe != nullptr) safe->hideWavePicker();
                });
            });
        addAndMakeVisible(*patternPicker_);
        const auto area = anchor ? getLocalArea(anchor, anchor->getLocalBounds())
                                 : juce::Rectangle<int>(20, 20, 100, 24);
        const int x = juce::jlimit(0, juce::jmax(0, getWidth() - w), area.getX());
        int y = area.getBottom() + 4;
        if (y + h > getHeight())
            y = area.getY() - h - 4;
        y = juce::jlimit(0, juce::jmax(0, getHeight() - h), y);
        patternPicker_->setBounds(x, y, w, h);
        patternPicker_->toFront(true);
        patternPicker_->grabKeyboardFocus();
        juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
            if (safe != nullptr && safe->patternPicker_ != nullptr)
                safe->addMouseListener(safe, true);
        });
    }

    void showDistortionPicker(const juce::String& id, juce::Component*)
    {
        hideWavePicker();
        const bool oscSat = id == "p049";
        int current = 0, drive = 64;
        if (auto* r = processor_.parameters().getRawParameterValue(id))
            current = static_cast<int>(std::lround(r->load()));
        if (auto* r = processor_.parameters().getRawParameterValue("p229"))
            drive = static_cast<int>(std::lround(r->load()));
        distPicker_ = std::make_unique<DistortionPickerOverlay>(
            oscSat ? "Saturation Type" : "Distortion Type", oscSat, current, drive, !oscSat,
            [this, id](int v) {
                if (auto* p = processor_.parameters().getParameter(id))
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(v)));
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                    if (safe != nullptr) safe->hideWavePicker();
                });
            },
            [this](int d) {
                if (auto* p = processor_.parameters().getParameter("p229"))
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(d)));
            },
            [this] {
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                    if (safe != nullptr) safe->hideWavePicker();
                });
            });
        addAndMakeVisible(*distPicker_);
        distPicker_->setBounds(getLocalBounds());
        distPicker_->toFront(true);
        distPicker_->grabKeyboardFocus();
    }

    void showFilterPicker(const juce::String& id, juce::Component*)
    {
        hideWavePicker();
        const int which = id == "p052" ? 2 : 1;
        int current = 0;
        if (auto* r = processor_.parameters().getRawParameterValue(id))
            current = static_cast<int>(std::lround(r->load()));
        filterPicker_ = std::make_unique<FilterPickerOverlay>(
            which, current,
            [this, id](int v) {
                if (auto* p = processor_.parameters().getParameter(id))
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(v)));
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                    if (safe != nullptr) safe->hideWavePicker();
                });
            },
            [this] {
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                    if (safe != nullptr) safe->hideWavePicker();
                });
            });
        addAndMakeVisible(*filterPicker_);
        filterPicker_->setBounds(getLocalBounds());
        filterPicker_->toFront(true);
        filterPicker_->grabKeyboardFocus();
    }

    void showRoutingPicker()
    {
        hideWavePicker();
        int current = 0;
        if (auto* r = processor_.parameters().getRawParameterValue("p053"))
            current = static_cast<int>(std::lround(r->load()));
        routingPicker_ = std::make_unique<RoutingPickerOverlay>(
            current,
            [this](int v) {
                if (auto* p = processor_.parameters().getParameter("p053"))
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(v)));
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                    if (safe != nullptr) safe->hideWavePicker();
                });
            },
            [this] {
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                    if (safe != nullptr) safe->hideWavePicker();
                });
            });
        addAndMakeVisible(*routingPicker_);
        routingPicker_->setBounds(getLocalBounds());
        routingPicker_->toFront(true);
        routingPicker_->grabKeyboardFocus();
    }

    void showEnvelopeEditor(int which, juce::Component*)
    {
        hideWavePicker();
        const int base = which == 2 ? 59 : 54;
        std::array<int, 5> values{};
        for (int i = 0; i < 5; ++i) {
            const juce::String id = "p" + juce::String(base + i).paddedLeft('0', 3);
            if (auto* r = processor_.parameters().getRawParameterValue(id))
                values[static_cast<std::size_t>(i)] = static_cast<int>(std::lround(r->load()));
        }
        envelopeEditor_ = std::make_unique<EnvelopeEditorOverlay>(
            which, values,
            [this](int w, int param, int value) {
                const int byte = (w == 2 ? 59 : 54) + param;
                const juce::String id = "p" + juce::String(byte).paddedLeft('0', 3);
                if (auto* p = processor_.parameters().getParameter(id))
                    p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(value)));
            },
            [this](int w) {
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this), w] {
                    if (safe != nullptr) safe->showEnvelopeEditor(w, nullptr);
                });
            },
            [this] {
                juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                    if (safe != nullptr) safe->hideWavePicker();
                });
            });
        addAndMakeVisible(*envelopeEditor_);
        envelopeEditor_->setBounds(getLocalBounds());
        envelopeEditor_->toFront(true);
        envelopeEditor_->grabKeyboardFocus();
    }

    void showWavePicker(const juce::String& id, juce::Component* anchor)
    {
        const bool osc3 = id == "p169";
        const bool lfo = id == "p068" || id == "p080" || id == "p136" || id == "p110" || id == "p118";
        if (auto* raw = processor_.parameters().getRawParameterValue(id))
            current = static_cast<int>(std::lround(raw->load()));
        juce::String title;
        if (lfo) {
            title = id == "p068" ? "LFO 1 Shape"
                  : id == "p080" ? "LFO 2 Shape"
                  : id == "p136" ? "LFO 3 Shape"
                  : id == "p110" ? "Chorus Shape"
                                 : "Delay LFO Shape";
        } else if (osc3) {
            title = juce::String::fromUTF8("Wave \xe2\x80\xa2 OSC 3");
        } else if (id == "p019") {
            title = juce::String::fromUTF8("Base Wave \xe2\x80\xa2 OSC 1");
        } else {
            title = juce::String::fromUTF8("Base Wave \xe2\x80\xa2 OSC 2");
        }
        juce::String subtitle = {};
        if (lfo) {
            wavePicker_ = std::make_unique<WavePickerOverlay>(
                title, subtitle, current, 5, false, true,
                [this, id](int v) {
                    if (auto* p = processor_.parameters().getParameter(id))
                        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(v)));
                    juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                        if (safe != nullptr) safe->hideWavePicker();
                    });
                },
                [this] {
                    juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                        if (safe != nullptr) safe->hideWavePicker();
                    });
                }, false);
            wavePicker_->setSize(570, 128);
            addAndMakeVisible(*wavePicker_);
            const auto area = anchor ? getLocalArea(anchor, anchor->getLocalBounds())
                                     : juce::Rectangle<int>(20, 20, 100, 24);
            const int x = juce::jlimit(0, juce::jmax(0, getWidth() - 570), area.getX());
            int y = area.getBottom() + 4;
            if (y + 128 > getHeight())
                y = area.getY() - 128 - 4;
            y = juce::jlimit(0, juce::jmax(0, getHeight() - 128), y);
            wavePicker_->setBounds(x, y, 570, 128);
            wavePicker_->toFront(true);
            juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                if (safe != nullptr && safe->wavePicker_ != nullptr)
                    safe->addMouseListener(safe, true);
            });
        } else {
            wavePicker_ = std::make_unique<WavePickerOverlay>(
                title, subtitle, current, osc3 ? 68 : 64, osc3, false,
                [this, id](int v) {
                    if (auto* p = processor_.parameters().getParameter(id))
                        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(v)));
                    juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                        if (safe != nullptr) safe->hideWavePicker();
                    });
                },
                [this] {
                    juce::MessageManager::callAsync([safe = juce::Component::SafePointer<Content>(this)] {
                        if (safe != nullptr) safe->hideWavePicker();
                    });
                });
            addAndMakeVisible(*wavePicker_);
            wavePicker_->setBounds(getLocalBounds());
            wavePicker_->toFront(true);
            wavePicker_->grabKeyboardFocus();
        }
    }
    int current = 0;

    InfektEditor& owner_;
    InfektJuceProcessor& processor_;
    bool reverb_ = false;
    ControlContext context_;
    std::unique_ptr<juce::ParameterAttachment> modeAttachment_;
    std::unique_ptr<juce::ParameterAttachment> resamplerAttachment_;

    Lcd lcd_;
    HeaderMeter headerMeter_;
    juce::TextButton browse_, init_, save_, saveAs_, import_, export_;
    juce::ComboBox scale_;
    AppearanceButton appearanceButton_;
    std::unique_ptr<AppearancePopover> appearancePopover_;
    std::array<juce::TextButton, ui::kPageCount> tabs_;
    std::array<std::unique_ptr<juce::Component>, ui::kPageCount> pages_;
    std::vector<std::unique_ptr<SectionPanel>> sections_;
    std::vector<PatchSection*> patchSections_;
    DefaultsSection* defaultsSection_ = nullptr;
    OutputSection* outputSection_ = nullptr;
    PatchBrowser browser_;
    RawWarningDialog dialog_;
    std::unique_ptr<WavePickerOverlay> wavePicker_;
    std::unique_ptr<DistortionPickerOverlay> distPicker_;
    std::unique_ptr<PatternPickerOverlay> patternPicker_;
    std::unique_ptr<FilterPickerOverlay> filterPicker_;
    std::unique_ptr<RoutingPickerOverlay> routingPicker_;
    std::unique_ptr<EnvelopeEditorOverlay> envelopeEditor_;
    TooltipArea logoHit_;
    Status status_;
    std::unique_ptr<juce::FileChooser> fileChooser_;
    juce::File currentUserFile_;
    juce::File baselineFile_;
    juce::Time baselineTime_;
    Patch baselinePatch_;
    bool baselineValid_ = false;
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

void InfektEditor::applyAppearance(const juce::String& gui, const juce::String& chrome,
                                   const juce::String& colorway)
{
    paths::writeSettings({{"gui", gui}, {"chrome", chrome}, {"colorway", colorway}});
    const auto appearance = resolveAppearance(gui, chrome, colorway);
    setActiveAppearance(appearance);
    lookAndFeel_.setAppearance(appearance);

    const int page = currentPage();
    const bool raw = rawBytesTabVisible();
    content_.reset();
    content_ = std::make_unique<Content>(*this, processor_, raw);
    addAndMakeVisible(*content_);
    resized();
    if (page > 0 && page < ui::kPageCount)
        showPage(page);
    repaint();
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
