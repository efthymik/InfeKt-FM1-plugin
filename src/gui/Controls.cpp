/* SPDX-License-Identifier: AGPL-3.0-only */
#include "Controls.h"

#include "InfektLookAndFeel.h"
#include "ParamFormat.h"

#include <cmath>

namespace infekt::gui {

namespace m = ui::metrics;
using LF = InfektLookAndFeel;

namespace {

bool isWaveDropdownId(const juce::String& id)
{
    return id == "p019" || id == "p024";
}

bool isNumericFieldId(const juce::String& id)
{
    return id == "p097" || id == "maxVoices" || id == "p130"
        || id == "p131" || id == "p144";
}

bool isSegmentedId(const juce::String& id)
{
    return id == "p158" || id == "p159" || id == "p035" || id == "p102"
        || id == "p053" || id == "p070" || id == "p082" || id == "p137"
        || id == "p153";
}

/* The shared layout only flags the reverb context. These are the delay/reverb
 * controls that sleep while the FX mode selector is OFF. */
/* SEND (p113) stays live even in FX mode OFF (it still takes the dry
 * down); the rest sleep while the FX is off. */
bool isFxOffMuted(const juce::String& id)
{
    return id == "p114" || id == "p115" || id == "p116" || id == "p117"
        || id == "p118" || id == "p119" || id == "reverbFull";
}

juce::String patternLabel(int v)
{
    return v == 0 || v > 61 ? juce::String("STR") : "PAT " + juce::String(v);
}

struct SegmentOption {
    const char* text;
    int value;
};

struct SegmentSet {
    const SegmentOption* options = nullptr;
    int count = 0;
    bool grid = false;
};

const SegmentOption kNegPos[] = {{"NEG", 0}, {"POS", 1}};
const SegmentOption kSubShape[] = {{"SQR", 0}, {"TRI", 1}};
const SegmentOption kInputSelect[] = {{"L", 0}, {"LR", 1}, {"R", 2}};
const SegmentOption kRouting[] = {{"SER 4", 0}, {"SER 6", 1}, {"PAR", 2}, {"SPL", 3}};
const SegmentOption kPolyMono[] = {{"POLY", 0}, {"MONO", 1}};
const SegmentOption kSmooth[] = {{"STEP", 0}, {"GLIDE", 1}, {"STEP 2", 2}, {"GLIDE 2", 3}};

SegmentSet segmentSet(const juce::String& id)
{
    if (id == "p158" || id == "p159")
        return {kNegPos, 2, false};
    if (id == "p035")
        return {kSubShape, 2, false};
    if (id == "p102")
        return {kInputSelect, 3, false};
    if (id == "p053")
        return {kRouting, 4, true};
    if (id == "p070" || id == "p082" || id == "p137")
        return {kPolyMono, 2, false};
    if (id == "p153")
        return {kSmooth, 4, true};
    return {};
}

} // namespace

/* ------------------------------------------------------------ ParamControl */

ParamControl::ParamControl(ControlContext& context, const ui::Control& spec, bool small)
    : context_(context), spec_(spec), small_(small)
{
    parameter_ = context_.state.getParameter(juce::String(spec_.id));
    jassert(parameter_ != nullptr);
    if (parameter_ != nullptr) {
        attachment_ = std::make_unique<juce::ParameterAttachment>(
            *parameter_, [this](float v) {
                value_ = static_cast<int>(std::lround(v));
                valueChanged();
                if (hot_ || dragging_)
                    touched();
                repaint();
            });
    }
    /* (the knob, the combo and the button inside report their mouse here) */
    addMouseListener(this, true);
}

ParamControl::~ParamControl()
{
    removeMouseListener(this);
}

void ParamControl::start()
{
    if (attachment_)
        attachment_->sendInitialUpdate();
    refresh();
}

juce::String ParamControl::label() const
{
    if (reverb() && spec_.alt[0] != '\0')
        return spec_.alt;
    return spec_.label;
}

juce::String ParamControl::name() const
{
    if (reverb() && spec_.alt[0] != '\0')
        return "REVERB " + juce::String(spec_.alt);
    return spec_.name;
}

void ParamControl::touched()
{
    if (context_.showParam)
        context_.showParam(name(), formatValue(spec_.id, value_, reverb()));
}

juce::Rectangle<int> ParamControl::labelArea() const
{
    return small_ ? juce::Rectangle<int>(0, 34, getWidth(), 13)
                  : juce::Rectangle<int>(0, 48, getWidth(), 15);
}

void ParamControl::refresh()
{
    /* a control that belongs to one mode is dimmed in the other; with the FX
     * mode OFF everything in DELAY / REVERB and SHIMMER sleeps, including the
     * MODE selector (which stays clickable at the reduced opacity). */
    bool muted = false;
    const juce::String id(spec_.id);
    int fx = -1;
    /* Read the parameter itself: inside a ParameterAttachment callback the
     * APVTS raw-value atomic still holds the previous value (its adapter runs
     * after the editor's listeners), which dimmed the new mode's controls. */
    if (auto* param = context_.state.getParameter("p112"))
        fx = static_cast<int>(std::lround(
            param->convertFrom0to1(param->getValue())));

    if (fx >= 0) {
        const bool rev = fx >= 2 && fx <= 4;
        if (id == "p112" || id == "p148")
            muted = fx == 0;   /* (p148 also sets the reverb pre-delay clock) */
        else if (fx == 0 && isFxOffMuted(id))
            muted = true;
        else if (spec_.ctx == ui::Ctx::reverb && !rev)
            muted = true;
        else if (spec_.ctx == ui::Ctx::delay && rev)
            muted = true;
    } else {
        if (spec_.ctx == ui::Ctx::reverb && !reverb())
            muted = true;
        else if (spec_.ctx == ui::Ctx::delay && reverb())
            muted = true;
    }
    setAlpha(muted ? 0.35f : 1.0f);
    repaint();
}

void ParamControl::paint(juce::Graphics& g)
{
    const bool lit = hot_ || dragging_;
    const juce::String text = showsValueInLabel() && lit
        ? formatValue(spec_.id, value_, reverb()) : label();
    g.setColour(LF::colour(lit ? palette().labelHot : palette().label));
    g.setFont(LF::font(small_ ? m::fSmallLabel : m::fLabel, LF::bold, 0.02f));
    g.drawText(text, labelArea(), juce::Justification::centred, false);
}

void ParamControl::mouseEnter(const juce::MouseEvent&)
{
    if (!hot_) {
        hot_ = true;
        hotChanged();
        touched();
        repaint();
    }
}

void ParamControl::mouseExit(const juce::MouseEvent&)
{
    const bool over = isMouseOver(true);
    if (hot_ != over) {
        hot_ = over;
        hotChanged();
        repaint();
    }
}

/* ------------------------------------------------------------ KnobControl */

KnobControl::KnobControl(ControlContext& context, const ui::Control& spec, bool small)
    : ParamControl(context, spec, small)
{
    slider_.setSliderStyle(juce::Slider::RotaryVerticalDrag);
    slider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider_.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f,
                                juce::MathConstants<float>::pi * 2.75f, true);
    slider_.setMouseDragSensitivity(200);
    /* (shift: the velocity mode, slow movements step finely) */
    slider_.setVelocityModeParameters(0.5, 1, 0.0, true, juce::ModifierKeys::shiftModifier);
    slider_.setScrollWheelEnabled(true);
    updateRange();
    if (parameter_ != nullptr) {
        const double def = std::round(parameter_->convertFrom0to1(parameter_->getDefaultValue()));
        slider_.setDoubleClickReturnValue(true, def);
    }

    slider_.onDragStart = [this] {
        dragging_ = true;
        if (attachment_)
            attachment_->beginGesture();
        touched();
        repaint();
    };
    slider_.onDragEnd = [this] {
        dragging_ = false;
        if (attachment_)
            attachment_->endGesture();
        repaint();
    };
    slider_.onValueChange = [this] {
        if (updating_ || !attachment_)
            return;
        float v = static_cast<float>(slider_.getValue());
        if (dragging_ && isBipolar(spec_.id, reverb()) && std::abs(v - 64.0f) <= 2.0f) {
            v = 64.0f;
            if (slider_.getValue() != 64.0) {
                updating_ = true;
                slider_.setValue(64.0, juce::dontSendNotification);
                updating_ = false;
            }
        }
        if (dragging_)
            attachment_->setValueAsPartOfGesture(v);
        else
            attachment_->setValueAsCompleteGesture(v);   /* (the wheel, a double-click) */
    };
    addAndMakeVisible(slider_);
    start();
}

void KnobControl::updateRange()
{
    const double lo = knobMinimum(spec_.id);
    const double hi = knobMaximum(spec_.id, reverb());
    updating_ = true;
    slider_.setRange(lo, hi, 1.0);
    slider_.getProperties().set("bipolar", isBipolar(spec_.id, reverb()));
    slider_.setValue(juce::jlimit(lo, hi, static_cast<double>(value_)), juce::dontSendNotification);
    updating_ = false;
}

void KnobControl::refresh()
{
    ParamControl::refresh();
    updateRange();
    slider_.repaint();
}

void KnobControl::valueChanged()
{
    updating_ = true;
    slider_.setValue(static_cast<double>(value_), juce::dontSendNotification);   /* (clamped to the knob's range) */
    updating_ = false;
}

void KnobControl::hotChanged()
{
    slider_.getProperties().set("hot", hot_);
    slider_.repaint();
}

void KnobControl::resized()
{
    if (small_)
        slider_.setBounds((getWidth() - m::smallKnob) / 2, 2, m::smallKnob, m::smallKnob);
    else if (spec_.type == ui::Ctl::knobv)
        slider_.setBounds(4, 4, m::knob, m::knob);
    else
        slider_.setBounds((getWidth() - m::knob) / 2, 4, m::knob, m::knob);
}

void KnobControl::paint(juce::Graphics& g)
{
    ParamControl::paint(g);
    if (spec_.type == ui::Ctl::knobv) {
        g.setColour(LF::colour(palette().value));
        g.setFont(LF::font(m::fValue, LF::bold));
        g.drawText(formatValue(spec_.id, value_, reverb()),
                   juce::Rectangle<int>(48, 16, getWidth() - 50, 16),
                   juce::Justification::centredLeft, false);
    }
}

/* ------------------------------------------------------------ NumericFieldControl */

NumericFieldControl::NumericFieldControl(ControlContext& context, const ui::Control& spec, bool small)
    : ParamControl(context, spec, small),
      prev_("Previous", false),
      next_("Next", true)
{
    /* the field is one component; the base's child-event listener would deliver
     * each click and wheel twice */
    removeMouseListener(this);
    setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    steppable_ = juce::String(spec.id) == "p097" || juce::String(spec.id) == "maxVoices";
    if (steppable_) {
        setMouseCursor(juce::MouseCursor::NormalCursor);
        prev_.onClick = [this] { step(-1); };
        next_.onClick = [this] { step(1); };
        addAndMakeVisible(prev_);
        addAndMakeVisible(next_);
    }
    editor_.setVisible(false);
    editor_.setJustification(juce::Justification::centred);
    editor_.setFont(LF::font(13.0f, LF::bold));
    editor_.setColour(juce::TextEditor::textColourId, LF::colour(palette().wellText));
    editor_.setColour(juce::TextEditor::backgroundColourId, juce::Colours::transparentBlack);
    editor_.setIndents(2, 0);
    editor_.setBorder(juce::BorderSize<int>(1, 1, 1, 1));
    editor_.setInputRestrictions(4, "0123456789+-");
    editor_.onReturnKey = [this] { finishEdit(true); };
    editor_.onEscapeKey = [this] { finishEdit(false); };
    editor_.onFocusLost = [this] { finishEdit(true); };
    addChildComponent(editor_);
    start();
}

NumericFieldControl::~NumericFieldControl()
{
    if (editMouseTarget_ != nullptr)
        editMouseTarget_->removeMouseListener(this);
}

NumericFieldControl::Config NumericFieldControl::config() const
{
    const juce::String id(spec_.id);
    if (id == "p097")     return {0, 15, 5.0f};
    if (id == "maxVoices") return {1, 128, 0.75f};
    if (id == "p130")     return {0, 127, 1.0f};
    if (id == "p131")     return {0, 3, 4.0f};
    if (id == "p144")     return {0, 127, 0.75f};
    return {0, 127, 1.0f};
}

juce::Rectangle<int> NumericFieldControl::fieldArea() const
{
    /* the same strip geometry as the dropdowns beside it */
    if (steppable_)
        return {15, 13, juce::jmax(0, getWidth() - 30), m::comboH};
    return {3, 13, juce::jmax(0, getWidth() - 6), m::comboH};
}

void NumericFieldControl::step(int delta)
{
    const Config c = config();
    const int next = juce::jlimit(c.minimum, c.maximum, value_ + delta);
    if (next == value_)
        return;
    if (attachment_)
        attachment_->setValueAsCompleteGesture(static_cast<float>(next));
    touched();
}

juce::String NumericFieldControl::displayValue() const
{
    const juce::String id(spec_.id);
    if (id == "p097")
        return value_ == 0 ? juce::String("OFF") : formatValue(id, value_, false) + "v";
    if (id == "maxVoices")
        return formatValue(id, value_, false) + "v";
    if (id == "p130")
        return patternLabel(value_);
    return formatValue(id, value_, false);
}

juce::String NumericFieldControl::editText() const
{
    const juce::String id(spec_.id);
    if (id == "p097")
        return value_ == 0 ? juce::String("0") : formatValue(id, value_, false);
    if (id == "p131")
        return juce::String(value_ + 1);
    if (id == "p144")
        return juce::String(value_ + 63);
    return juce::String(value_);
}

void NumericFieldControl::refresh()
{
    ParamControl::refresh();
    editor_.setBounds(fieldArea());
}

void NumericFieldControl::resized()
{
    editor_.setBounds(fieldArea());
    if (steppable_) {
        constexpr int stepW = 13;
        prev_.setBounds(1, 13, stepW, m::comboH);
        next_.setBounds(getWidth() - 1 - stepW, 13, stepW, m::comboH);
    }
}

void NumericFieldControl::paint(juce::Graphics& g)
{
    const auto f = fieldArea().toFloat();
    g.setColour(LF::colour(palette().well));
    g.fillRoundedRectangle(f, 2.0f);
    if (isTactileSkin()) {
        juce::ColourGradient shade(juce::Colours::black.withAlpha(0.45f), 0.0f, f.getY(),
                                   juce::Colours::transparentBlack, 0.0f, f.getY() + 4.0f, false);
        g.setGradientFill(shade);
        g.fillRoundedRectangle(f, 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.03f));
        g.fillRect(f.getX() + 1.0f, f.getBottom() - 1.0f, f.getWidth() - 2.0f, 1.0f);
    }
    g.setColour(LF::colour(hot_ ? palette().accent : palette().wellLine));
    g.drawRoundedRectangle(f.reduced(0.5f), 2.0f, 1.0f);

    g.setColour(LF::colour(palette().wellText));
    g.setFont(LF::font(13.0f, LF::bold));
    g.drawText(displayValue(), fieldArea(), juce::Justification::centred, false);

    ParamControl::paint(g);
}

void NumericFieldControl::beginEdit()
{
    if (editor_.isVisible())
        return;
    editor_.setBounds(fieldArea());
    editor_.setText(editText(), false);
    editor_.setVisible(true);
    editor_.toFront(false);
    editor_.grabKeyboardFocus();
    editor_.selectAll();

    /* clicking a plain panel does not move focus, so listen to the whole
     * editor while the field is open and commit the edit on any outside click */
    if (auto* top = getTopLevelComponent(); top != nullptr && top != this) {
        editMouseTarget_ = top;
        top->addMouseListener(this, true);
    }
}

void NumericFieldControl::finishEdit(bool commit)
{
    if (!editor_.isVisible())
        return;

    if (editMouseTarget_ != nullptr) {
        editMouseTarget_->removeMouseListener(this);
        editMouseTarget_ = nullptr;
    }

    const auto text = editor_.getText().trim();
    editor_.setVisible(false);
    editor_.setBounds(fieldArea());

    if (commit && text.isNotEmpty() && text.containsOnly("0123456789+-")) {
        const int shown = text.getIntValue();
        int raw = shown;
        const juce::String id(spec_.id);
        if (id == "p097")
            raw = shown <= 0 ? 0 : juce::jlimit(1, 11, shown - 1);
        else if (id == "maxVoices")
            raw = juce::jlimit(1, 128, shown);
        else if (id == "p130")
            raw = juce::jlimit(0, 127, shown);
        else if (id == "p131")
            raw = juce::jlimit(0, 3, shown - 1);
        else if (id == "p144")
            raw = juce::jlimit(0, 127, shown - 63);
        if (attachment_)
            attachment_->setValueAsCompleteGesture(static_cast<float>(raw));
        touched();
    }
    repaint();
}

void NumericFieldControl::mouseDown(const juce::MouseEvent& e)
{
    if (editor_.isVisible()) {
        if (!editor_.getScreenBounds().contains(e.getScreenPosition()))
            finishEdit(true);
        return;
    }
    if (e.eventComponent != this || !e.mods.isLeftButtonDown())
        return;
    gesture_ = true;
    moved_ = false;
    dragging_ = false;
    dragStartY_ = e.getPosition().y;
    dragStartValue_ = value_;
    if (attachment_)
        attachment_->beginGesture();
    touched();
}

void NumericFieldControl::mouseDrag(const juce::MouseEvent& e)
{
    if (!gesture_ || e.eventComponent != this)
        return;

    const auto cfg = config();
    const int dy = dragStartY_ - e.getPosition().y;
    if (std::abs(dy) > 2)
        moved_ = true;
    const float px = e.mods.isShiftDown() ? cfg.dragPixels * 3.0f : cfg.dragPixels;
    const int next = juce::jlimit(cfg.minimum, cfg.maximum,
                                  dragStartValue_ + static_cast<int>(std::lround(dy / px)));
    if (next != value_) {
        moved_ = true;
        dragging_ = true;
        if (attachment_)
            attachment_->setValueAsPartOfGesture(static_cast<float>(next));
        touched();
    }
}

void NumericFieldControl::mouseUp(const juce::MouseEvent& e)
{
    if (!gesture_ || e.eventComponent != this)
        return;
    gesture_ = false;
    if (attachment_)
        attachment_->endGesture();
    const bool dragged = moved_ || dragging_;
    dragging_ = false;
    if (!dragged)
        beginEdit();
    repaint();
}

void NumericFieldControl::mouseWheelMove(const juce::MouseEvent& e,
                                         const juce::MouseWheelDetails& wheel)
{
    if (editor_.isVisible() || e.eventComponent != this || wheel.deltaY == 0.0f)
        return;
    const auto cfg = config();
    const int next = juce::jlimit(cfg.minimum, cfg.maximum,
                                  value_ + (wheel.deltaY > 0.0f ? 1 : -1));
    if (next != value_ && attachment_)
        attachment_->setValueAsCompleteGesture(static_cast<float>(next));
    touched();
}

/* ------------------------------------------------------------ SegmentedControl */

SegmentedControl::SegmentedControl(ControlContext& context, const ui::Control& spec)
    : ParamControl(context, spec, false)
{
    removeMouseListener(this);
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    start();
}

juce::Rectangle<int> SegmentedControl::fieldArea() const
{
    return {3, 13, juce::jmax(0, getWidth() - 6), segmentSet(spec_.id).grid ? 30 : 26};
}

int SegmentedControl::selectedIndex() const
{
    const auto set = segmentSet(spec_.id);
    if (set.count <= 0)
        return -1;
    const juce::String id(spec_.id);
    if (id == "p035")
        return value_ > 0 ? 1 : 0;
    if (id == "p102")
        return value_ > 2 ? 0 : juce::jlimit(0, 2, value_);
    return juce::jlimit(0, set.count - 1, value_);
}

int SegmentedControl::segmentAt(juce::Point<int> p) const
{
    const auto set = segmentSet(spec_.id);
    if (set.count <= 0)
        return -1;
    const auto area = fieldArea();
    if (!area.contains(p))
        return -1;
    if (set.grid) {
        const int col = juce::jlimit(0, 1, (p.x - area.getX()) * 2 / juce::jmax(1, area.getWidth()));
        const int row = juce::jlimit(0, 1, (p.y - area.getY()) * 2 / juce::jmax(1, area.getHeight()));
        const int index = row * 2 + col;
        return index < set.count ? index : -1;
    }
    return juce::jlimit(0, set.count - 1,
                        (p.x - area.getX()) * set.count / juce::jmax(1, area.getWidth()));
}

void SegmentedControl::paint(juce::Graphics& g)
{
    ParamControl::paint(g);
    const auto set = segmentSet(spec_.id);
    if (set.count <= 0)
        return;

    const auto area = fieldArea();
    const int selected = selectedIndex();
    const float fontHeight = set.grid ? 7.0f : 8.0f;
    for (int i = 0; i < set.count; ++i) {
        const int col = set.grid ? i % 2 : i;
        const int row = set.grid ? i / 2 : 0;
        const int cols = set.grid ? 2 : set.count;
        const int rows = set.grid ? 2 : 1;
        const auto cell = juce::Rectangle<int>(
            area.getX() + col * area.getWidth() / cols,
            area.getY() + row * area.getHeight() / rows,
            area.getWidth() / cols,
            area.getHeight() / rows).reduced(1);

        const bool on = i == selected;
        const bool hovered = i == hoverIndex_;
        if (isTactileSkin()) {
            /* tactile buttons: sharp charcoal key; selected = lit pressed cap
             * (accent-tinted gradient, inset shading, no border ring) */
            if (on) {
                const auto accent = LF::colour(palette().accent);
                const auto top = juce::Colour(0xff2d3239u).interpolatedWith(accent, 0.30f);
                const auto bottom = juce::Colour(0xff23272cu).interpolatedWith(accent, 0.15f);
                g.setGradientFill(juce::ColourGradient(
                    top, 0.0f, static_cast<float>(cell.getY()),
                    bottom, 0.0f, static_cast<float>(cell.getBottom()), false));
                g.fillRect(cell);
                const juce::ColourGradient shade(
                    juce::Colours::black.withAlpha(0.45f), 0.0f,
                    static_cast<float>(cell.getY() + 1),
                    juce::Colours::transparentBlack, 0.0f,
                    static_cast<float>(cell.getY() + 4), false);
                g.setGradientFill(shade);
                g.fillRect(cell.getX() + 1, cell.getY() + 1,
                           cell.getWidth() - 2, 3);
                g.setColour(juce::Colours::white.withAlpha(0.08f));
                g.fillRect(cell.getX() + 1, cell.getBottom() - 2,
                           cell.getWidth() - 2, 1);
                g.setColour(LF::colour(palette().buttonLine));
                g.drawRect(cell, 1);
                g.setColour(juce::Colours::white);
            } else {
                g.setColour(juce::Colour(0xff26292eu));
                g.fillRect(cell);
                g.setColour(juce::Colours::white.withAlpha(0.05f));
                g.fillRect(cell.getX() + 1, cell.getY() + 1,
                           cell.getWidth() - 2, 1);
                g.setColour(LF::colour(palette().buttonLine));
                g.drawRect(cell, 1);
                g.setColour(juce::Colour(0xffb4bdc8u));
            }
        } else if (on) {
            /* pressed / selected: the flat button style in every skin (no outer
             * wireframe or glow, accent fill and accent border) */
            g.setColour(LF::colour(palette().accent));
            g.fillRoundedRectangle(cell.toFloat(), 2.0f);
            g.setColour(LF::colour(palette().accent));
            g.drawRoundedRectangle(cell.toFloat().reduced(0.5f), 2.0f, 1.0f);
            g.setColour(LF::colour(palette().lcd));
        } else {
            g.setColour(LF::colour(palette().well));
            g.fillRoundedRectangle(cell.toFloat(), 2.0f);
            g.setColour(LF::colour(hovered ? palette().knobRimHot : palette().wellLine));
            g.drawRoundedRectangle(cell.toFloat().reduced(0.5f), 2.0f, 1.0f);
            g.setColour(LF::colour(palette().label));
        }
        g.setFont(LF::font(fontHeight, LF::bold, 0.01f));
        g.drawText(set.options[i].text, cell, juce::Justification::centred, false);
    }
}

void SegmentedControl::mouseEnter(const juce::MouseEvent& e)
{
    ParamControl::mouseEnter(e);
    hoverIndex_ = segmentAt(e.getPosition());
    repaint();
}

void SegmentedControl::mouseMove(const juce::MouseEvent& e)
{
    const int index = segmentAt(e.getPosition());
    if (index != hoverIndex_) {
        hoverIndex_ = index;
        repaint();
    }
}

void SegmentedControl::mouseExit(const juce::MouseEvent& e)
{
    ParamControl::mouseExit(e);
    if (hoverIndex_ != -1) {
        hoverIndex_ = -1;
        repaint();
    }
}

void SegmentedControl::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown())
        return;
    const auto set = segmentSet(spec_.id);
    const int index = segmentAt(e.getPosition());
    if (index < 0 || index >= set.count)
        return;
    if (attachment_)
        attachment_->setValueAsCompleteGesture(static_cast<float>(set.options[index].value));
    touched();
}

/* ------------------------------------------------------------ ComboControl */

StepButton::StepButton(const juce::String& name, bool next)
    : juce::Button(name), next_(next)
{
    setMouseClickGrabsKeyboardFocus(false);
    setWantsKeyboardFocus(false);
}

void StepButton::paintButton(juce::Graphics& g, bool highlighted, bool down)
{
    auto r = getLocalBounds().toFloat().reduced(1.0f);
    if (highlighted || down) {
        g.setColour(juce::Colours::white.withAlpha(down ? 0.08f : 0.05f));
        g.fillRoundedRectangle(r, 2.0f);
    }
    const float cx = r.getCentreX();
    const float cy = r.getCentreY();
    const float d = 3.5f;
    juce::Path p;
    if (next_) {
        p.startNewSubPath(cx - d * 0.5f, cy - d);
        p.lineTo(cx + d * 0.5f, cy);
        p.lineTo(cx - d * 0.5f, cy + d);
    } else {
        p.startNewSubPath(cx + d * 0.5f, cy - d);
        p.lineTo(cx - d * 0.5f, cy);
        p.lineTo(cx + d * 0.5f, cy + d);
    }
    g.setColour(LF::colour(highlighted ? palette().title : palette().tabText));
    g.strokePath(p, juce::PathStrokeType(1.5f, juce::PathStrokeType::curved,
                                         juce::PathStrokeType::rounded));
}

ComboControl::ComboControl(ControlContext& context, const ui::Control& spec, bool bare)
    : ParamControl(context, spec, false),
      bare_(bare),
      route_(shimmerRouteOf(patchByteOf(spec.id))),
      prev_("Previous", false),
      next_("Next", true)
{
    if (route_ >= 0) {
        routeParameter_ = context_.state.getParameter("r" + juce::String(route_));
        if (routeParameter_ != nullptr) {
            routeAttachment_ = std::make_unique<juce::ParameterAttachment>(
                *routeParameter_, [this](float v) {
                    routeValue_ = static_cast<int>(std::lround(v));
                    rebuild();
                });
        }
    }

    combo_.onChange = [this] {
        if (updating_)
            return;
        const int id = combo_.getSelectedId();
        if (id > 10000) {
            /* a shimmer target: the route says which, the byte is "off" */
            if (routeAttachment_)
                routeAttachment_->setValueAsCompleteGesture(static_cast<float>(id - 10000));
            if (attachment_)
                attachment_->setValueAsCompleteGesture(static_cast<float>(shimmerRouteOffValue(route_)));
        } else if (id > 0) {
            if (routeAttachment_ && routeValue_ != 0)
                routeAttachment_->setValueAsCompleteGesture(0.0f);
            if (attachment_)
                attachment_->setValueAsCompleteGesture(static_cast<float>(id - 1));
        }
        touched();
    };
    addAndMakeVisible(combo_);
    if (!bare_) {
        combo_.getProperties().set("stepper", true);
        prev_.onClick = [this] { step(-1); };
        next_.onClick = [this] { step(1); };
        addAndMakeVisible(prev_);
        addAndMakeVisible(next_);
    }
    if (routeAttachment_)
        routeAttachment_->sendInitialUpdate();
    start();
}

void ComboControl::step(int delta)
{
    const int count = combo_.getNumItems();
    if (count < 2)
        return;
    int index = combo_.getSelectedItemIndex();
    index = index < 0 ? 0 : (index + delta + count) % count;
    combo_.setSelectedId(combo_.getItemId(index), juce::sendNotificationSync);
}

void ComboControl::rebuild()
{
    updating_ = true;
    combo_.clear(juce::dontSendNotification);
    for (const auto& e : comboEntries(spec_.id, value_, reverb()))
        combo_.addItem(e.text, e.route > 0 ? 10000 + e.route : e.value + 1);
    combo_.setSelectedId(routeValue_ > 0 ? 10000 + routeValue_ : value_ + 1,
                         juce::dontSendNotification);
    updating_ = false;
}

void ComboControl::refresh()
{
    ParamControl::refresh();
    rebuild();
}

void ComboControl::valueChanged()
{
    rebuild();
}

void ComboControl::resized()
{
    if (bare_) {
        combo_.setBounds(getLocalBounds());
        return;
    }
    constexpr int stepW = 13;
    prev_.setBounds(1, 13, stepW, m::comboH);
    next_.setBounds(getWidth() - 1 - stepW, 13, stepW, m::comboH);
    combo_.setBounds(1 + stepW, 13, getWidth() - 2 - 2 * stepW, m::comboH);
}

void ComboControl::paint(juce::Graphics& g)
{
    if (!bare_)
        ParamControl::paint(g);
}

/* ------------------------------------------------------------ ContextControl */

ContextControl::ContextControl(ControlContext& context, const ui::Control& spec, bool small)
    : ParamControl(context, spec, small),
      delaySpec_(spec),
      reverbSpec_(spec)
{
    /* the children bind the same parameter; their specs carry the type and
     * the mode's label, while the outer slot only holds the geometry */
    delaySpec_.type = spec.type;
    delaySpec_.type2 = spec.type;
    delaySpec_.ctx = ui::Ctx::none;
    reverbSpec_.type = spec.type2;
    reverbSpec_.type2 = spec.type2;
    reverbSpec_.ctx = ui::Ctx::none;

    delay_ = std::make_unique<ComboControl>(context, delaySpec_);
    reverb_ = std::make_unique<KnobControl>(context, reverbSpec_, small);
    addAndMakeVisible(*delay_);
    addAndMakeVisible(*reverb_);
    setInterceptsMouseClicks(false, true);
    removeMouseListener(this);          /* the children report their own value */
    refresh();
}

void ContextControl::refresh()
{
    ParamControl::refresh();
    const bool rev = reverb();
    delay_->setVisible(!rev);
    reverb_->setVisible(rev);
    delay_->refresh();
    reverb_->refresh();
}

void ContextControl::resized()
{
    delay_->setBounds(getLocalBounds());
    reverb_->setBounds(getLocalBounds());
}

void ContextControl::paint(juce::Graphics&) {}

/* ------------------------------------------------------------ ToggleControl */

ToggleControl::ToggleControl(ControlContext& context, const ui::Control& spec)
    : ParamControl(context, spec, false)
{
    button_.setButtonText({});
    button_.onClick = [this] {
        if (attachment_)
            attachment_->setValueAsCompleteGesture(button_.getToggleState() ? 1.0f : 0.0f);
        touched();
    };
    addAndMakeVisible(button_);
    start();
}

void ToggleControl::valueChanged()
{
    button_.setToggleState(value_ != 0, juce::dontSendNotification);
}

void ToggleControl::resized()
{
    button_.setBounds((getWidth() - m::ledW) / 2, 14, m::ledW, m::ledH);
}

/* ------------------------------------------------------------ AmountControl */

AmountControl::AmountControl(ControlContext& context, const ui::Control& spec, int valueWidth)
    : ParamControl(context, spec, false), valueWidth_(valueWidth)
{
    slider_.setSliderStyle(juce::Slider::LinearHorizontal);
    slider_.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    slider_.setRange(0.0, 127.0, 1.0);
    slider_.setDoubleClickReturnValue(true, 64.0);
    slider_.setScrollWheelEnabled(true);
    slider_.onDragStart = [this] {
        dragging_ = true;
        if (attachment_)
            attachment_->beginGesture();
        touched();
    };
    slider_.onDragEnd = [this] {
        dragging_ = false;
        if (attachment_)
            attachment_->endGesture();
    };
    slider_.onValueChange = [this] {
        if (updating_ || !attachment_)
            return;
        float v = static_cast<float>(slider_.getValue());
        if (dragging_ && std::abs(v - 64.0f) <= 2.0f) {
            v = 64.0f;
            if (slider_.getValue() != 64.0) {
                updating_ = true;
                slider_.setValue(64.0, juce::dontSendNotification);
                updating_ = false;
            }
        }
        if (dragging_)
            attachment_->setValueAsPartOfGesture(v);
        else
            attachment_->setValueAsCompleteGesture(v);
    };
    addAndMakeVisible(slider_);
    start();
}

void AmountControl::valueChanged()
{
    updating_ = true;
    slider_.setValue(static_cast<double>(value_), juce::dontSendNotification);
    updating_ = false;
}

void AmountControl::resized()
{
    slider_.setBounds(0, 0, juce::jmax(0, getWidth() - valueWidth_ - 6), getHeight());
}

void AmountControl::paint(juce::Graphics& g)
{
    g.setColour(LF::colour(palette().title));
    g.setFont(LF::font(m::fValue, LF::bold));
    g.drawText(formatValue(spec_.id, value_, reverb()),
               juce::Rectangle<int>(getWidth() - valueWidth_, 0, valueWidth_, getHeight()),
               juce::Justification::centredRight, false);
}

std::unique_ptr<ParamControl> makeControl(ControlContext& context, const ui::Control& spec, bool small)
{
    const juce::String id(spec.id);
    if (spec.type2 != spec.type)
        return std::make_unique<ContextControl>(context, spec, small);
    if (isWaveDropdownId(id))
        return std::make_unique<ComboControl>(context, spec);
    if (isNumericFieldId(id))
        return std::make_unique<NumericFieldControl>(context, spec, small);
    if (isSegmentedId(id))
        return std::make_unique<SegmentedControl>(context, spec);

    switch (spec.type) {
    case ui::Ctl::combo:
        return std::make_unique<ComboControl>(context, spec);
    case ui::Ctl::toggle:
        return std::make_unique<ToggleControl>(context, spec);
    case ui::Ctl::knob:
    case ui::Ctl::knobv:
    default:
        return std::make_unique<KnobControl>(context, spec, small);
    }
}

} // namespace infekt::gui
