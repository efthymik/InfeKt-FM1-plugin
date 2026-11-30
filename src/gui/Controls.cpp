/* SPDX-License-Identifier: AGPL-3.0-only */
#include "Controls.h"

#include "InfektLookAndFeel.h"
#include "ParamFormat.h"

#include <cmath>

namespace infekt::gui {

namespace m = ui::metrics;
using LF = InfektLookAndFeel;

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
    /* a control that belongs to one mode is dimmed in the other */
    float alpha = 1.0f;
    if (spec_.ctx == ui::Ctx::reverb && !reverb())
        alpha = 0.35f;
    else if (spec_.ctx == ui::Ctx::delay && reverb())
        alpha = 0.35f;
    setAlpha(alpha);
    repaint();
}

void ParamControl::paint(juce::Graphics& g)
{
    const bool lit = hot_ || dragging_;
    const juce::String text = showsValueInLabel() && lit
        ? formatValue(spec_.id, value_, reverb()) : label();
    g.setColour(LF::colour(lit ? ui::theme::labelHot : ui::theme::label));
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
        const float v = static_cast<float>(slider_.getValue());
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
        g.setColour(LF::colour(ui::theme::value));
        g.setFont(LF::font(m::fValue, LF::bold));
        g.drawText(formatValue(spec_.id, value_, reverb()),
                   juce::Rectangle<int>(48, 16, getWidth() - 50, 16),
                   juce::Justification::centredLeft, false);
    }
}

/* ------------------------------------------------------------ ComboControl */

ComboControl::ComboControl(ControlContext& context, const ui::Control& spec, bool bare)
    : ParamControl(context, spec, false),
      bare_(bare),
      route_(shimmerRouteOf(patchByteOf(spec.id)))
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
    if (routeAttachment_)
        routeAttachment_->sendInitialUpdate();
    start();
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
    if (bare_)
        combo_.setBounds(getLocalBounds());
    else
        combo_.setBounds(3, 13, getWidth() - 6, m::comboH);
}

void ComboControl::paint(juce::Graphics& g)
{
    if (!bare_)
        ParamControl::paint(g);
}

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
        const float v = static_cast<float>(slider_.getValue());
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
    g.setColour(LF::colour(ui::theme::title));
    g.setFont(LF::font(m::fValue, LF::bold));
    g.drawText(formatValue(spec_.id, value_, reverb()),
               juce::Rectangle<int>(getWidth() - valueWidth_, 0, valueWidth_, getHeight()),
               juce::Justification::centredRight, false);
}

std::unique_ptr<ParamControl> makeControl(ControlContext& context, const ui::Control& spec, bool small)
{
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
