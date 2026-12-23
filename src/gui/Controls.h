/* SPDX-License-Identifier: AGPL-3.0-only */
/* The editor's controls, each bound to one parameter through a
 * juce::ParameterAttachment: a knob (with its value beside it for knobv), a
 * combo (a patch byte that can carry a shimmer route offers SHIM AMT / SHIM
 * MOD too), a numeric drag/type field, a segmented 2–4 state control, an LED
 * toggle, and the matrix's amount slider.  A control paints its label under
 * itself (the value while a plain knob is touched) and tells the editor's
 * display what is being edited. */
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>

#include "ui_layout.h"

namespace infekt::gui {

/* what the controls share with the editor */
struct ControlContext {
    juce::AudioProcessorValueTreeState& state;
    std::function<bool()> reverbMode;
    std::function<void(const juce::String& name, const juce::String& value)> showParam;
};

class ParamControl : public juce::Component {
public:
    ParamControl(ControlContext& context, const ui::Control& spec, bool small);
    ~ParamControl() override;

    const ui::Control& spec() const { return spec_; }

    /* the delay / reverb mode changed: labels, ranges, dimming */
    virtual void refresh();

    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;

protected:
    bool reverb() const { return context_.reverbMode(); }
    juce::String label() const;
    juce::String name() const;
    int value() const { return value_; }
    void touched();
    /* the derived constructor's last call: the first value, the first refresh */
    void start();
    /* the label line's area; the value is shown there instead while hot */
    juce::Rectangle<int> labelArea() const;
    virtual bool showsValueInLabel() const { return false; }
    virtual void valueChanged() {}
    virtual void hotChanged() {}

    ControlContext& context_;
    const ui::Control& spec_;
    const bool small_;
    juce::RangedAudioParameter* parameter_ = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attachment_;
    int value_ = 0;
    bool hot_ = false;
    bool dragging_ = false;
};

class KnobControl final : public ParamControl {
public:
    KnobControl(ControlContext& context, const ui::Control& spec, bool small);
    void refresh() override;
    void resized() override;
    void paint(juce::Graphics&) override;

private:
    bool showsValueInLabel() const override { return spec_.type == ui::Ctl::knob; }
    void valueChanged() override;
    void hotChanged() override;
    void updateRange();

    juce::Slider slider_;
    bool updating_ = false;
};

class StepButton final : public juce::Button {
public:
    StepButton(const juce::String& name, bool next);
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;

private:
    const bool next_;
};

/* A numeric readout field: drag up/down to change, wheel to step, click to
 * type a new value.  Used for VOICES, POLY, PATTERN, OCTAVES and TEMPO. */
class NumericFieldControl final : public ParamControl {
public:
    NumericFieldControl(ControlContext& context, const ui::Control& spec, bool small);
    ~NumericFieldControl() override;

    void refresh() override;
    void resized() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    struct Config {
        int minimum = 0;
        int maximum = 127;
        float dragPixels = 1.0f;
    };

    Config config() const;
    juce::Rectangle<int> fieldArea() const;
    juce::String displayValue() const;
    juce::String editText() const;
    void beginEdit();
    void finishEdit(bool commit);
    void step(int delta);

    juce::TextEditor editor_;
    juce::Component* editMouseTarget_ = nullptr;   /* top level while typing */
    StepButton prev_;
    StepButton next_;
    bool steppable_ = false;
    int dragStartY_ = 0;
    int dragStartValue_ = 0;
    bool gesture_ = false;
    bool moved_ = false;
};

/* A 2–4 state control drawn as a segmented strip or a 2x2 grid. */
class SegmentedControl final : public ParamControl {
public:
    SegmentedControl(ControlContext& context, const ui::Control& spec);

    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    juce::Rectangle<int> fieldArea() const;
    int selectedIndex() const;
    int segmentAt(juce::Point<int> position) const;

    int hoverIndex_ = -1;
};

class ComboControl final : public ParamControl {
public:
    /* bare: no label (the matrix's columns) */
    ComboControl(ControlContext& context, const ui::Control& spec, bool bare = false);
    void refresh() override;
    void resized() override;
    void paint(juce::Graphics&) override;

private:
    void valueChanged() override;
    void rebuild();
    void step(int delta);

    const bool bare_;
    const int route_;                  /* the shimmer route this byte carries, else -1 */
    juce::RangedAudioParameter* routeParameter_ = nullptr;
    std::unique_ptr<juce::ParameterAttachment> routeAttachment_;
    int routeValue_ = 0;
    juce::ComboBox combo_;
    StepButton prev_;
    StepButton next_;
    bool updating_ = false;
};

/* One layout slot whose control changes with the delay / reverb mode: the
 * delay LFO SHAPE combo becomes the reverb DAMPING knob (p118).  Both children
 * bind to the same parameter; only the one for the current mode is visible. */
class ContextControl final : public ParamControl {
public:
    ContextControl(ControlContext& context, const ui::Control& spec, bool small);
    void refresh() override;
    void resized() override;
    void paint(juce::Graphics&) override;

private:
    ui::Control delaySpec_;
    ui::Control reverbSpec_;
    std::unique_ptr<ParamControl> delay_;
    std::unique_ptr<ParamControl> reverb_;
};

class ToggleControl final : public ParamControl {
public:
    ToggleControl(ControlContext& context, const ui::Control& spec);
    void resized() override;

private:
    void valueChanged() override;

    juce::ToggleButton button_;
};

/* the matrix's amount: a horizontal bipolar slider and its value */
class AmountControl final : public ParamControl {
public:
    AmountControl(ControlContext& context, const ui::Control& spec, int valueWidth);
    void resized() override;
    void paint(juce::Graphics&) override;

private:
    void valueChanged() override;

    const int valueWidth_;
    juce::Slider slider_;
    bool updating_ = false;
};

std::unique_ptr<ParamControl> makeControl(ControlContext& context, const ui::Control& spec, bool small);

} // namespace infekt::gui
