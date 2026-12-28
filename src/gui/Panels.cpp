/* SPDX-License-Identifier: AGPL-3.0-only */
#include "Panels.h"

#include "AppSettings.h"
#include "InfektLookAndFeel.h"
#include "LayoutEngine.h"
#include "ParamFormat.h"

#include <cmath>
#include <cstring>

namespace infekt::gui {

namespace m = ui::metrics;
using LF = InfektLookAndFeel;

namespace {

void drawArrow(juce::Graphics& g, float x, float cy, float length)
{
    juce::Path p;
    p.startNewSubPath(x, cy);
    p.lineTo(x + length, cy);
    p.startNewSubPath(x + length - 3.5f, cy - 3.5f);
    p.lineTo(x + length, cy);
    p.lineTo(x + length - 3.5f, cy + 3.5f);
    g.setColour(LF::colour(palette().hint));
    g.strokePath(p, juce::PathStrokeType(1.4f));
}

juce::String patchId(int byte)
{
    return "p" + juce::String(byte).paddedLeft('0', 3);
}

} // namespace

/* ------------------------------------------------------------ SectionPanel */

SectionPanel::SectionPanel(ControlContext& context, int section)
    : context_(context), section_(ui::kSections[section])
{
    auto add = [this](int index) {
        auto control = makeControl(context_, ui::kControls[index], section_.small);
        addAndMakeVisible(*control);
        controls_.push_back(std::move(control));
        controlIndex_.push_back(index);
    };
    if (section_.kind == ui::Kind::rows) {
        for (int r = 0; r < section_.rowCount; ++r) {
            const ui::Row& row = ui::kRows[section_.firstRow + r];
            for (int i = 0; i < row.count; ++i)
                add(row.first + i);
        }
    } else if (section_.kind == ui::Kind::grid) {
        for (int i = 0; i < section_.itemCount; ++i)
            add(section_.firstItem + i);
    }
    const juce::String title(section_.title);
    if (title == "OSC 1" || title == "OSC 2") {
        const char* ids[3] = {title == "OSC 1" ? "p017" : "p022",
                              title == "OSC 1" ? "p018" : "p023",
                              title == "OSC 1" ? "p019" : "p024"};
        for (const char* id : ids) {
            if (auto* p = context_.state.getParameter(id)) {
                headerAttachments_.push_back(std::make_unique<juce::ParameterAttachment>(
                    *p, [this](float) { repaint(); }));
            }
        }
    } else if (title == "OSC 3") {
        for (const char* id : {"p169", "p022", "p023", "p024"}) {
            if (auto* p = context_.state.getParameter(id)) {
                headerAttachments_.push_back(std::make_unique<juce::ParameterAttachment>(
                    *p, [this](float) { repaint(); }));
            }
        }
    } else if (title == "FILTERS") {
        flow_ = std::make_unique<RoutingFlowControl>(context_);
        addAndMakeVisible(*flow_);
    } else if (title == "FILTER ENVELOPE") {
        curve_ = std::make_unique<EnvelopeCurveControl>(context_, 54);
        addAndMakeVisible(*curve_);
    } else if (title == "AMP ENVELOPE") {
        curve_ = std::make_unique<EnvelopeCurveControl>(context_, 59);
        addAndMakeVisible(*curve_);
    }
}

juce::String SectionPanel::headerRightText() const
{
    const juce::String title(section_.title);
    auto oscMorphText = [this](const juce::String& shapeId, const juce::String& waveId) {
        int shape = 64, wave = 0;
        if (auto* r = context_.state.getRawParameterValue(shapeId))
            shape = static_cast<int>(std::lround(r->load()));
        if (auto* r = context_.state.getRawParameterValue(waveId))
            wave = static_cast<int>(std::lround(r->load()));
        const int b = juce::jlimit(-64, 63, shape - 64);
        if (b == 0) return juce::String("SAW");
        if (b <= -64) return formatValue(waveId, wave, false);
        const int pct = b < 0 ? juce::roundToInt(-b / 64.0 * 100.0)
                              : juce::roundToInt(b / 63.0 * 100.0);
        const juce::String arrow = juce::String::fromUTF8("\xe2\x86\x92");
        if (b < 0)
            return formatValue(waveId, wave, false) + " " + arrow + " SAW " + juce::String(pct) + "%";
        if (b < 63)
            return juce::String("SAW ") + arrow + " SQR " + juce::String(pct) + "%";
        return juce::String("SQUARE");
    };
    if (title == "OSC 1")
        return oscMorphText("p017", "p019");
    if (title == "OSC 2")
        return oscMorphText("p022", "p024");
    if (title == "OSC 3") {
        int mode = 0;
        if (auto* r = context_.state.getRawParameterValue("p169"))
            mode = static_cast<int>(std::lround(r->load()));
        if (mode == 0) return {};
        if (mode == 1) return oscMorphText("p022", "p024");
        if (mode == 2) return "SAW";
        if (mode == 3) return "SQUARE";
        if (mode == 4) return "SINE";
        if (mode == 5) return "TRI";
        return "WAVE " + juce::String(mode - 4);
    }
    return {};
}

void SectionPanel::drawHeaderRight(juce::Graphics& g) const
{
    const auto text = headerRightText();
    if (text.isEmpty())
        return;
    g.setColour(LF::colour(palette().hint));
    g.setFont(LF::font(m::fHint, LF::medium, 0.04f));
    g.drawText(text, juce::Rectangle<int>(0, 0, getWidth() - 9, m::secHead - 1),
               juce::Justification::centredRight, false);
}

juce::Rectangle<int> SectionPanel::body() const
{
    return layout::bodyOf(getLocalBounds());
}

void SectionPanel::refresh()
{
    for (auto& c : controls_)
        c->refresh();
}

void SectionPanel::resized()
{
    std::vector<layout::Placed> placed;
    separators_.clear();
    if (section_.kind == ui::Kind::rows)
        layout::layoutRows(section_, body(), placed, separators_);
    else if (section_.kind == ui::Kind::grid)
        layout::layoutGrid(section_, body(), placed);
    for (const auto& p : placed) {
        for (std::size_t i = 0; i < controls_.size(); ++i) {
            if (controlIndex_[i] == p.index) {
                auto bounds = p.bounds;
                if (juce::String(section_.title) == "LFO 3"
                    && juce::String(ui::kControls[p.index].id) == "p139")
                    bounds = bounds.expanded(6, 0);
                controls_[i]->setBounds(bounds);
                break;
            }
        }
    }
    if (flow_) {
        /* centred across the CUTOFF and RESO filter columns */
        juce::Rectangle<int> cutoff, reso, balance;
        for (const auto& p : placed) {
            const juce::String id(ui::kControls[p.index].id);
            if (id == "p040") cutoff = p.bounds;
            else if (id == "p042") reso = p.bounds;
            else if (id == "p048") balance = p.bounds;
        }
        if (!cutoff.isEmpty() && !reso.isEmpty() && !balance.isEmpty()) {
            constexpr int flowW = 116;
            const int centre = (cutoff.getCentreX() + reso.getCentreX()) / 2;
            flow_->setBounds(centre - flowW / 2, balance.getY(),
                             flowW, balance.getHeight());
        }
    }
    if (curve_) {
        /* the 96 px CURVE well sits left of the five 56 px knobs */
        const auto b = body();
        const double space = std::max(0.0, (b.getWidth() - 96.0 - 5.0 * 56.0) / 6.0);
        const int graphX = layout::round(b.getX() + space / 2.0);
        int rowY = b.getY();
        for (const auto& p : placed) {
            const juce::String id(ui::kControls[p.index].id);
            if (id == "p054" || id == "p059") { rowY = p.bounds.getY(); break; }
        }
        curve_->setBounds(graphX, rowY, 96, 64);
    }
    layoutBody();
}

void SectionPanel::paint(juce::Graphics& g)
{
    const auto bounds = getLocalBounds().toFloat();
    const auto b = body();

    if (isTactileSkin()) {
        /* the frozen tactile section: flat charcoal face with bevel edges,
         * header plate, row rules and a small drop shadow. The chrome setting
         * is deliberately not consulted here. */
        g.setColour(juce::Colours::black.withAlpha(0.30f));
        g.fillRoundedRectangle(bounds.translated(0.0f, 2.0f).reduced(0.5f), 5.0f);
        g.setColour(palette().panel);
        g.fillRoundedRectangle(bounds.reduced(0.5f), 5.0f);
        g.setColour(juce::Colours::white.withAlpha(0.05f));
        g.fillRect(bounds.getX() + 1.5f, bounds.getY() + 1.0f, bounds.getWidth() - 3.0f, 1.0f);
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.fillRect(bounds.getX() + 1.5f, bounds.getBottom() - 2.0f, bounds.getWidth() - 3.0f, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.02f));
        g.fillRect(bounds.getX() + 1.0f, bounds.getY() + 2.0f, 1.0f, bounds.getHeight() - 4.0f);
        g.setColour(juce::Colours::black.withAlpha(0.15f));
        g.fillRect(bounds.getRight() - 2.0f, bounds.getY() + 2.0f, 1.0f, bounds.getHeight() - 4.0f);

        {
            juce::Graphics::ScopedSaveState saved(g);
            juce::Path clip;
            clip.addRoundedRectangle(bounds.reduced(0.5f), 5.0f);
            g.reduceClipRegion(clip);
            g.setColour(palette().panelHead);
            g.fillRect(0, 0, getWidth(), m::secHead);
            g.setColour(palette().panelLine);
            g.fillRect(0, m::secHead - 1, getWidth(), 1);
            g.setColour(juce::Colours::white.withAlpha(0.04f));
            g.fillRect(1, 0, getWidth() - 2, 1);
        }

        g.setColour(palette().title);
        g.setFont(LF::font(m::fTitle, LF::bold, 0.08f));
        g.drawText(section_.title, juce::Rectangle<int>(17, 0, getWidth() - 25, m::secHead - 1),
                   juce::Justification::centredLeft, false);
        if (section_.hint[0] != '\0') {
            g.setColour(palette().hint);
            g.setFont(LF::font(m::fHint, LF::medium, 0.04f));
            g.drawText(section_.hint, juce::Rectangle<int>(0, 0, getWidth() - 9, m::secHead - 1),
                       juce::Justification::centredRight, false);
        } else {
            drawHeaderRight(g);
        }

        g.setColour(palette().sep);
        for (const int y : separators_)
            g.fillRect(b.getX(), y, b.getWidth(), 1);

        paintBody(g);

        g.setColour(palette().panelLine);
        g.drawRoundedRectangle(bounds.reduced(0.5f), 5.0f, 1.0f);
        return;
    }

    const auto& skin = chrome();
    if (skin.fill) {
        g.setColour(palette().panel);
        g.fillRoundedRectangle(bounds, 5.0f);
    }

    if (skin.headerFill) {
        /* the header strip, inside the rounded frame */
        juce::Graphics::ScopedSaveState saved(g);
        juce::Path clip;
        clip.addRoundedRectangle(bounds, 5.0f);
        g.reduceClipRegion(clip);
        g.setColour(palette().panelHead);
        g.fillRect(0, 0, getWidth(), m::secHead);
    }

    if (skin.headerRule) {
        g.setColour(skin.headerFill ? palette().panelLine : palette().sep);
        g.fillRect(0, m::secHead - 1, getWidth(), 1);
    }

    g.setColour(palette().title);
    g.setFont(LF::font(m::fTitle, LF::bold, 0.08f));
    g.drawText(section_.title, juce::Rectangle<int>(17, 0, getWidth() - 25, m::secHead - 1),
               juce::Justification::centredLeft, false);
    if (section_.hint[0] != '\0') {
        g.setColour(palette().hint);
        g.setFont(LF::font(m::fHint, LF::medium, 0.04f));
        g.drawText(section_.hint, juce::Rectangle<int>(0, 0, getWidth() - 9, m::secHead - 1),
                   juce::Justification::centredRight, false);
    } else {
        drawHeaderRight(g);
    }

    if (skin.rowSeparators) {
        g.setColour(palette().sep);
        for (const int y : separators_)
            g.fillRect(b.getX(), y, b.getWidth(), 1);
    }

    paintBody(g);

    if (skin.border) {
        g.setColour(palette().panelLine);
        g.drawRoundedRectangle(bounds.reduced(0.5f), 5.0f, 1.0f);
    }
}

/* ------------------------------------------------------------ MatrixSection */

MatrixSection::MatrixSection(ControlContext& context, int section)
    : SectionPanel(context, section)
{
    static const char* const kParts[3] = {"SOURCE", "DESTINATION", "AMOUNT"};
    for (int i = 0; i < 9; ++i) {
        const ui::MatrixSlot& def = ui::kMatrix[i];
        Slot& slot = slots_[static_cast<std::size_t>(i)];
        const int bytes[3] = {def.source, def.dest, def.amount};
        for (int k = 0; k < 3; ++k) {
            slot.ids[k] = patchId(bytes[k]);
            slot.names[k] = "MATRIX " + juce::String(def.slot) + " " + kParts[k];
            const ui::Ctl type = k == 2 ? ui::Ctl::knob : ui::Ctl::combo;
            slot.specs[k] = ui::Control{slot.ids[k].toRawUTF8(), kParts[k], slot.names[k].toRawUTF8(), "",
                                        type, type, 0, 1, ui::Ctx::none};
        }
        if (def.sharedSource) {
            if (auto* p = context_.state.getParameter(slot.ids[0])) {
                slot.sharedSource = std::make_unique<juce::ParameterAttachment>(
                    *p, [this, i](float v) {
                        slots_[static_cast<std::size_t>(i)].sharedValue = static_cast<int>(std::lround(v));
                        repaint();
                    });
                slot.sharedSource->sendInitialUpdate();
            }
        } else {
            slot.source = std::make_unique<ComboControl>(context_, slot.specs[0], true);
            addAndMakeVisible(*slot.source);
        }
        slot.dest = std::make_unique<ComboControl>(context_, slot.specs[1], true);
        addAndMakeVisible(*slot.dest);
        slot.amount = std::make_unique<AmountControl>(context_, slot.specs[2], layout::kMatrixValueW);
        addAndMakeVisible(*slot.amount);
    }
}

void MatrixSection::layoutBody()
{
    const auto b = body();
    const auto cols = layout::matrixColumns(b);
    for (int i = 0; i < 9; ++i) {
        Slot& slot = slots_[static_cast<std::size_t>(i)];
        const auto row = layout::matrixRow(b, i);
        const int cy = row.getY() + layout::round((row.getHeight() - m::comboH) / 2.0);
        if (slot.source)
            slot.source->setBounds(cols.x[1], cy, cols.sourceWidth, m::comboH);
        slot.dest->setBounds(cols.x[3], cy, cols.destWidth, m::comboH);
        const int amountRight = juce::jmin(cols.x[5] + layout::kMatrixValueW, b.getRight() - 6);
        slot.amount->setBounds(cols.x[4], row.getY(),
                               juce::jmax(40, amountRight - cols.x[4]), row.getHeight());
    }
}

void MatrixSection::paintBody(juce::Graphics& g)
{
    const auto b = body();
    const auto cols = layout::matrixColumns(b);

    g.setColour(LF::colour(palette().hint));
    g.setFont(LF::font(m::fMatrixHead, LF::bold, 0.1f));
    const int headY = b.getY();
    g.drawText("SLOT", cols.x[0], headY, layout::kMatrixSlotW, layout::kMatrixHeadH,
               juce::Justification::centredLeft, false);
    g.drawText("SOURCE", cols.x[1], headY, cols.sourceWidth, layout::kMatrixHeadH,
               juce::Justification::centred, false);
    g.drawText("DESTINATION", cols.x[3], headY, cols.destWidth, layout::kMatrixHeadH,
               juce::Justification::centred, false);
    {
        const int amountRight = juce::jmin(cols.x[5] + layout::kMatrixValueW, b.getRight() - 6);
        const int ctrlW = juce::jmax(40, amountRight - cols.x[4]);
        const int baseW = juce::jmax(0, ctrlW - layout::kMatrixValueW - 6);
        const int sliderW = juce::jmin(ctrlW - layout::kMatrixValueW - 2,
                                       baseW + juce::roundToInt(baseW * 0.25));
        g.drawText("AMOUNT", cols.x[4], headY, sliderW, layout::kMatrixHeadH,
                   juce::Justification::centred, false);
    }

    for (int i = 0; i < 9; ++i) {
        const auto row = layout::matrixRow(b, i);
        if (i < 8 && (isTactileSkin() || chrome().rowSeparators)) {
            g.setColour(palette().sep);
            g.fillRect(b.getX(), row.getBottom() - 1, b.getWidth(), 1);
        }
        g.setColour(LF::colour(palette().label));
        g.setFont(LF::font(m::fMatrixSlot, LF::bold));
        g.drawText(ui::kMatrix[i].slot, cols.x[0], row.getY(), layout::kMatrixSlotW, row.getHeight(),
                   juce::Justification::centredLeft, false);

        const Slot& slot = slots_[static_cast<std::size_t>(i)];
        if (slot.sharedSource) {
            g.setColour(LF::colour(palette().hint));
            g.setFont(LF::font(m::fCombo, LF::medium));
            g.drawText("SAME: " + formatValue(slot.ids[0], slot.sharedValue, false),
                       cols.x[1] + 6, row.getY(), cols.sourceWidth - 6, row.getHeight(),
                       juce::Justification::centredLeft, false);
        }
        drawArrow(g, static_cast<float>(cols.x[2]) + 1.0f,
                  static_cast<float>(row.getY()) + row.getHeight() * 0.5f, 11.0f);
    }
}

/* ------------------------------------------------------------ ChainSection */

ChainSection::ChainSection(ControlContext& context, int section)
    : SectionPanel(context, section)
{
    static const char* const kWatched[] = {"p101", "p228", "p105", "p112", "s0", "p213"};
    for (const char* id : kWatched) {
        if (auto* p = context_.state.getParameter(id)) {
            watches_.push_back(std::make_unique<juce::ParameterAttachment>(
                *p, [this](float) { repaint(); }));
        }
    }
}

int ChainSection::valueOf(const char* id) const
{
    if (auto* v = context_.state.getRawParameterValue(id))
        return static_cast<int>(std::lround(v->load()));
    return 0;
}

bool ChainSection::active(const char* activity) const
{
    if (std::strcmp(activity, "input") == 0) return valueOf("p101") > 0;
    if (std::strcmp(activity, "dist") == 0) return valueOf("p228") > 0;
    if (std::strcmp(activity, "chorus") == 0) return valueOf("p105") > 0;
    if (std::strcmp(activity, "delay") == 0) return valueOf("p112") > 0;
    if (std::strcmp(activity, "shimmer") == 0) return isReverbMode(valueOf("p112")) && valueOf("s0") > 0;
    if (std::strcmp(activity, "phaser") == 0) return valueOf("p213") > 0;
    return true;   /* (the EQ and the output are always in the chain) */
}

void ChainSection::paintBody(juce::Graphics& g)
{
    const auto boxes = layout::layoutChain(body());
    for (std::size_t i = 0; i < boxes.size(); ++i) {
        const ui::ChainNode& node = ui::kChain[i];
        const auto r = boxes[i];
        if (i > 0 && ui::kChain[i - 1].line == node.line)
            drawArrow(g, static_cast<float>(r.getX() - layout::kChainArrowW + 4),
                      static_cast<float>(r.getY()) + layout::kChainNodeH * 0.5f, 10.0f);
        const bool live = active(node.activity);
        const float corner = isTactileSkin() ? 2.0f : 3.0f;
        g.setColour(LF::colour(palette().well));
        g.fillRoundedRectangle(r.toFloat(), corner);
        g.setColour(LF::colour(live ? palette().accent : palette().wellLine));
        g.drawRoundedRectangle(r.toFloat().reduced(0.5f), corner, 1.0f);
        g.setColour(live ? juce::Colours::white : LF::colour(palette().hint));
        g.setFont(LF::font(m::fChain, LF::bold, 0.04f));
        g.drawText(node.label, r, juce::Justification::centred, false);
    }
}

/* ------------------------------------------------------------ PatchSection */

PatchSection::PatchSection(ControlContext& context, int section,
                           std::function<juce::String()> sourceText,
                           std::function<juce::String()> patchName,
                           std::function<void(const juce::String&)> setPatchName)
    : SectionPanel(context, section),
      sourceText_(std::move(sourceText)),
      patchName_(std::move(patchName)),
      setPatchName_(std::move(setPatchName))
{
    name_.setFont(LF::font(13.0f, LF::bold, 0.04f));
    name_.setInputRestrictions(10, " !\"#$%&'()*+,-./0123456789:;<=>?@ABCDEFGHIJKLMNOPQRSTUVWXYZ"
                                   "[\\]^_`abcdefghijklmnopqrstuvwxyz{|}~");
    name_.setIndents(8, 5);
    name_.onTextChange = [this] {
        if (setPatchName_)
            setPatchName_(name_.getText());
    };
    name_.onReturnKey = [this] { unfocusAllComponents(); };
    name_.onEscapeKey = [this] { unfocusAllComponents(); };
    addAndMakeVisible(name_);
    update();
}

void PatchSection::layoutBody()
{
    const auto b = body();
    name_.setBounds(b.getX() + 62, b.getY() + 8, 170, 26);
}

void PatchSection::update()
{
    if (!name_.hasKeyboardFocus(true) && patchName_) {
        const auto current = patchName_();
        if (name_.getText() != current)
            name_.setText(current, juce::dontSendNotification);
    }
    const auto source = sourceText_ ? sourceText_() : juce::String();
    if (source != shownSource_) {
        shownSource_ = source;
        repaint();
    }
}

void PatchSection::paintBody(juce::Graphics& g)
{
    const auto b = body();
    g.setFont(LF::font(m::fInfo, LF::bold, 0.06f));
    g.setColour(LF::colour(palette().hint));
    g.drawText("NAME", b.getX() + 8, b.getY() + 8, 50, 26, juce::Justification::centredLeft, false);

    const juce::String lines[4][2] = {
        {"SOURCE", shownSource_},
        {"BANKS", "FACTORY A / B READ-ONLY"},
        {"SAVE AS", "WRITES A USER .SYX FILE"},
        {"FOLDER", paths::patchesDir().getFullPathName()},
    };
    for (int i = 0; i < 4; ++i) {
        const int y = b.getY() + 46 + i * 22;
        g.setColour(LF::colour(palette().hint));
        g.setFont(LF::font(m::fInfo, LF::bold, 0.06f));
        g.drawText(lines[i][0], b.getX() + 8, y, 70, 18, juce::Justification::centredLeft, false);
        g.setColour(LF::colour(palette().title));
        g.setFont(LF::font(m::fInfo, LF::bold));
        g.drawText(lines[i][1], b.getX() + 80, y, b.getWidth() - 88, 18,
                   juce::Justification::centredLeft, true);
    }
}

/* ------------------------------------------------------------ StateSection */

StateSection::StateSection(ControlContext& context, int section)
    : SectionPanel(context, section)
{
}

void StateSection::paintBody(juce::Graphics& g)
{
    const auto b = body();
    static const char* const kRows[5][2] = {
        {"PATCH / SHIMMER / ROUTES", "WITH THE PROJECT"},
        {"RESAMPLING", "PROJECT + DEFAULT"},
        {"MAX VOICES", "WITH THE PROJECT"},
        {"UI ZOOM", "GLOBAL + SESSION"},
        {"RAW PATCH BYTES", "PRESERVED / HIDDEN"},
    };

    const int col = layout::round(b.getWidth() * 0.60);
    int y = b.getY() + 4;
    for (const auto& row : kRows) {
        g.setColour(palette().hint);
        g.setFont(LF::font(m::fHint, LF::medium, 0.04f));
        g.drawText(row[0], b.getX() + 8, y, col - 8, 17,
                   juce::Justification::centredLeft, false);
        g.setColour(palette().title);
        g.setFont(LF::font(m::fHint, LF::bold, 0.03f));
        g.drawText(row[1], b.getX() + col, y, b.getWidth() - col - 8, 17,
                   juce::Justification::centredRight, false);
        y += 19;
    }

    if (b.getHeight() >= 145) {
        g.setColour(palette().hint);
        g.setFont(LF::font(m::fHint, LF::medium, 0.03f));
        g.drawText("SOUND SETTINGS FOLLOW THE PROJECT; UI PREFERENCES ARE GLOBAL.",
                   b.getX() + 8, b.getY() + b.getHeight() - 20, b.getWidth() - 16, 16,
                   juce::Justification::centredLeft, false);
    }
}

/* ------------------------------------------------------------ OutputSection */

OutputSection::OutputSection(ControlContext& context, int section)
    : SectionPanel(context, section)
{
    addAndMakeVisible(meter_);
}

void OutputSection::layoutBody()
{
    const auto b = body();
    const int h = 12;
    meter_.setBounds(b.getX(), b.getBottom() - h - 1, b.getWidth(), h);
}

/* ------------------------------------------------------------ DefaultsSection */

DefaultsSection::DefaultsSection(ControlContext& context, int section,
                                 SectionActions actions)
    : SectionPanel(context, section), actions_(std::move(actions))
{
    save_.setButtonText("SAVE DEFAULTS");
    save_.onClick = [this] {
        if (actions_.saveDefaults)
            actions_.saveDefaults();
        status_ = "DEFAULTS SAVED";
        repaint();
    };
    addAndMakeVisible(save_);

    raw_.setButtonText({});
    raw_.onClick = [this] {
        if (actions_.setRawVisible)
            actions_.setRawVisible(raw_.getToggleState());
    };
    addAndMakeVisible(raw_);
    refresh();
}

void DefaultsSection::refresh()
{
    SectionPanel::refresh();
    if (actions_.rawVisible)
        raw_.setToggleState(actions_.rawVisible(), juce::dontSendNotification);
    zoom_ = actions_.zoomText ? actions_.zoomText() : juce::String();
    resampling_ = actions_.resamplingText ? actions_.resamplingText() : juce::String();
    sound_ = actions_.soundDefaultsText ? actions_.soundDefaultsText() : juce::String();
    repaint();
}

void DefaultsSection::layoutBody()
{
    const auto b = body();
    save_.setBounds(b.getX() + 4, b.getY() + 10, 140, 25);
    const int rx = b.getX() + layout::round(b.getWidth() * 0.52);
    raw_.setBounds(rx, b.getY() + 12, m::ledW, m::ledH);
}

void DefaultsSection::paintBody(juce::Graphics& g)
{
    const auto b = body();
    const int bx = b.getX(), by = b.getY(), bw = b.getWidth();

    if (status_.isNotEmpty()) {
        g.setColour(palette().accent);
        g.setFont(LF::font(m::fInfo, LF::bold, 0.04f));
        g.drawText(status_, bx + 154, by + 12, 300, 22,
                   juce::Justification::centredLeft, false);
    }

    g.setColour(palette().hint);
    g.setFont(LF::font(m::fInfo, LF::bold, 0.06f));
    g.drawText("UI ZOOM", bx + 4, by + 46, 70, 18, juce::Justification::centredLeft, false);
    g.drawText("RESAMPLING", bx + 180, by + 46, 90, 18,
               juce::Justification::centredLeft, false);

    g.setColour(palette().title);
    g.setFont(LF::font(m::fInfo, LF::bold));
    g.drawText(zoom_, bx + 78, by + 46, 80, 18, juce::Justification::centredLeft, false);
    g.drawText(resampling_, bx + 274, by + 46, 80, 18,
               juce::Justification::centredLeft, false);

    g.setColour(palette().hint);
    g.setFont(LF::font(m::fHint, LF::bold, 0.06f));
    g.drawText("SOUND DEFAULTS", bx + 4, by + 67, 108, 16,
               juce::Justification::centredLeft, false);
    g.setColour(palette().title);
    g.setFont(LF::font(m::fHint, LF::bold, 0.03f));
    g.drawText(sound_, bx + 112, by + 67, layout::round(bw * 0.52) - 120, 16,
               juce::Justification::centredLeft, true);

    g.setColour(palette().hint);
    g.setFont(LF::font(m::fHint, LF::medium, 0.03f));
    g.drawText("SAVE DEFAULTS STORES ZOOM, RESAMPLING, SOUND QUALITY AND LIMITER FOR NEW INSTANCES.",
               bx + 4, by + 86, layout::round(bw * 0.52) - 12, 15,
               juce::Justification::centredLeft, true);

    const int rx = bx + layout::round(bw * 0.52);
    g.setColour(palette().label);
    g.setFont(LF::font(m::fInfo, LF::bold, 0.04f));
    g.drawText("SHOW RAW PATCH BYTES", rx + m::ledW + 10, by + 11, 220, 20,
               juce::Justification::centredLeft, false);
    g.setColour(palette().hint);
    g.setFont(LF::font(m::fHint, LF::medium, 0.03f));
    g.drawText("PRESERVED IN THE PATCH; THE RAW PAGE IS HIDDEN BY DEFAULT.",
               rx, by + 46, bw - (rx - bx) - 8, 18, juce::Justification::centredLeft, true);
    g.drawText("FACTORY PATCHES USE 27 OF THE 60 UNNAMED BYTES.",
               rx, by + 66, bw - (rx - bx) - 8, 18, juce::Justification::centredLeft, true);
}

std::unique_ptr<SectionPanel> makeSection(ControlContext& context, int section,
                                          std::function<juce::String()> sourceText,
                                          std::function<juce::String()> patchName,
                                          std::function<void(const juce::String&)> setPatchName,
                                          SectionActions actions)
{
    if (std::strcmp(ui::kSections[section].title, "OUTPUT") == 0)
        return std::make_unique<OutputSection>(context, section);

    switch (ui::kSections[section].kind) {
    case ui::Kind::matrix:
        return std::make_unique<MatrixSection>(context, section);
    case ui::Kind::chain:
        return std::make_unique<ChainSection>(context, section);
    case ui::Kind::patch:
        return std::make_unique<PatchSection>(context, section, std::move(sourceText),
                                              std::move(patchName), std::move(setPatchName));
    case ui::Kind::state:
        return std::make_unique<StateSection>(context, section);
    case ui::Kind::defaults:
        return std::make_unique<DefaultsSection>(context, section, std::move(actions));
    default:
        return std::make_unique<SectionPanel>(context, section);
    }
}

} // namespace infekt::gui
