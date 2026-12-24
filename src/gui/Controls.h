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

#include <array>
#include <functional>
#include <memory>

#include "ui_layout.h"

namespace infekt::gui {

/* what the controls share with the editor */
struct ControlContext {
    juce::AudioProcessorValueTreeState& state;
    std::function<bool()> reverbMode;
    std::function<void(const juce::String& name, const juce::String& value)> showParam;
    std::function<void(const juce::String& paramId, juce::Component* anchor)> showWavePicker;
    std::function<void(const juce::String& paramId, juce::Component* anchor)> showDistortionPicker;
    std::function<void(const juce::String& paramId, juce::Component* anchor)> showPatternPicker;
    std::function<void(const juce::String& paramId, juce::Component* anchor)> showFilterPicker;
    std::function<void()> showRoutingPicker;
    std::function<void(int which, juce::Component* anchor)> showEnvelopeEditor;
};

/* The envelope editor: a large live curve with draggable A/D/S/Slope/R handles. */
class EnvelopeEditorOverlay final : public juce::Component {
public:
    EnvelopeEditorOverlay(int which, std::array<int, 5> values,
                          std::function<void(int which, int param, int value)> onValue,
                          std::function<void(int which)> onSwitch,
                          std::function<void()> onClose);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    juce::Rectangle<float> graphArea() const;
    juce::Rectangle<int> tabRect(int which) const;
    void updateHandle(juce::Point<float> pos);

    int which_;
    std::array<int, 5> vals_;
    int activeHandle_ = -1;
    juce::Rectangle<int> panel_;
    std::function<void(int, int, int)> onValue_;
    std::function<void(int)> onSwitch_;
    std::function<void()> onClose_;
};

/* The FILTER 1 / FILTER 2 mode picker: ideal-curve cards, no dynamic plots. */
class FilterPickerOverlay final : public juce::Component {
public:
    FilterPickerOverlay(int filterIndex, int current,
                        std::function<void(int)> onPick,
                        std::function<void()> onClose);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    int modeCount() const { return filterIndex_ == 2 ? 4 : 8; }
    juce::Rectangle<float> gridArea() const;
    int cardAt(juce::Point<float>) const;

    int filterIndex_, current_;
    int hover_ = -1;
    juce::Rectangle<int> panel_;
    std::function<void(int)> onPick_;
    std::function<void()> onClose_;
};

/* The routing picker: four schematic cards for SER 4 / SER 6 / PARALLEL / SPLIT. */
class RoutingPickerOverlay final : public juce::Component {
public:
    RoutingPickerOverlay(int current,
                         std::function<void(int)> onPick,
                         std::function<void()> onClose);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    juce::Rectangle<float> gridArea() const;
    int cardAt(juce::Point<float>) const;

    int current_;
    int hover_ = -1;
    juce::Rectangle<int> panel_;
    std::function<void(int)> onPick_;
    std::function<void()> onClose_;
};

class DistortionPickerOverlay final : public juce::Component {
public:
    DistortionPickerOverlay(juce::String title, bool oscSaturation, int current,
                            int drive, bool hasDrive,
                            std::function<void(int)> onPick,
                            std::function<void(int)> onDrive,
                            std::function<void()> onClose);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    juce::Rectangle<float> gridArea() const;
    juce::Rectangle<float> driveArea() const;
    int cardAt(juce::Point<float>) const;
    juce::String label(int v) const;
    juce::String description(int v) const;

    juce::String title_;
    bool oscSat_;
    int current_, drive_;
    bool hasDrive_;
    bool draggingDrive_ = false;
    int hover_ = -1;
    juce::Rectangle<int> panel_;
    std::function<void(int)> onPick_, onDrive_;
    std::function<void()> onClose_;
};

/* The visual waveform selector modal shared by OSC 1/2 and OSC 3. */
class WavePickerOverlay final : public juce::Component {
public:
    WavePickerOverlay(juce::String title, juce::String subtitle, int current,
                      int maximum, bool osc3Labels, bool lfoLabels,
                      std::function<void(int)> onPick,
                      std::function<void()> onClose,
                      bool modal = true);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    juce::Rectangle<float> gridArea() const;
    float maxScroll() const;
    juce::Rectangle<int> panel_;
    juce::String title_, subtitle_;
    int current_, maximum_;
    bool osc3Labels_;
    bool lfoLabels_;
    bool modal_;
    float scrollY_ = 0.0f;
    int hover_ = -1;
    std::function<void(int)> onPick_;
    std::function<void()> onClose_;
};

/* The arpeggiator pattern dropdown: a grid of the straight rhythm and patterns 1-61. */
class PatternPickerOverlay final : public juce::Component {
public:
    PatternPickerOverlay(int current,
                         std::function<void(int)> onPick,
                         std::function<void()> onClose);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    juce::Rectangle<float> gridArea() const;
    int cellAt(juce::Point<float>) const;

    int current_;
    int hover_ = -1;
    std::function<void(int)> onPick_;
    std::function<void()> onClose_;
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
    virtual juce::String valueText() const;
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
    std::unique_ptr<juce::ParameterAttachment> osc3ModeAttachment_;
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

/* LFO / chorus shape: waveform scope + stepper, like the oscillator displays. */
class LfoShapeControl final : public ParamControl {
public:
    LfoShapeControl(ControlContext& context, const ui::Control& spec);
    void resized() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    void valueChanged() override;
    void paintScope(juce::Graphics& g);
    void step(int delta);

    juce::ComboBox combo_;
    StepButton prev_;
    StepButton next_;
};

/* OSC 3's display-only waveform view (driven by the OSC 3 MODE combo). */
class WaveDisplayControl final : public ParamControl {
public:
    WaveDisplayControl(ControlContext& context, const ui::Control& spec);
    void refresh() override;
    void resized() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    void drawGraph(juce::Graphics& g);
    void stepOsc3(int delta);

    int mode_ = 0;
    std::unique_ptr<juce::ParameterAttachment> modeAttachment_;
    std::vector<std::unique_ptr<juce::ParameterAttachment>> mirrorAttachments_;
    juce::ComboBox combo_;
    StepButton prev_;
    StepButton next_;
};

/* FILTER 1 / FILTER 2 mode selector: ideal-curve scope + F1/F2 stepper. */
class FilterSelectorControl final : public ParamControl {
public:
    FilterSelectorControl(ControlContext& context, const ui::Control& spec);
    void refresh() override;
    void resized() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    void valueChanged() override;
    void step(int delta);
    int filterIndex() const { return juce::String(spec_.id) == "p052" ? 2 : 1; }
    int modeCount() const { return filterIndex() == 2 ? 4 : 8; }

    StepButton prev_;
    StepButton next_;
    std::vector<std::unique_ptr<juce::ParameterAttachment>> watchedAttachments_;
};

/* The FILTERS middle row's live routing-flow schematic. */
class RoutingFlowControl final : public juce::Component {
public:
    explicit RoutingFlowControl(ControlContext& context);
    ~RoutingFlowControl() override;

    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    ControlContext& context_;
    std::unique_ptr<juce::ParameterAttachment> attachment_;
    int routing_ = 0;
    bool hot_ = false;
};

/* The live envelope CURVE well inline in FILTER ENVELOPE / AMP ENVELOPE. */
class EnvelopeCurveControl final : public juce::Component {
public:
    EnvelopeCurveControl(ControlContext& context, int attackByte);
    ~EnvelopeCurveControl() override;

    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    ControlContext& context_;
    const int attackByte_;
    bool hot_ = false;
    std::vector<std::unique_ptr<juce::ParameterAttachment>> watchedAttachments_;
};

class ComboControl final : public ParamControl {
public:
    /* bare: no label (the matrix's columns) */
    ComboControl(ControlContext& context, const ui::Control& spec, bool bare = false);
    void refresh() override;
    void resized() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    void valueChanged() override;
    void rebuild();
    void step(int delta);
    void drawWaveGraph(juce::Graphics& g);
    juce::String valueText() const override;

    const bool bare_;
    const bool waveGraph_;
    const bool lfoShape_;
    const bool distShape_;
    const int route_;                  /* the shimmer route this byte carries, else -1 */
    juce::RangedAudioParameter* routeParameter_ = nullptr;
    std::unique_ptr<juce::ParameterAttachment> routeAttachment_;
    std::unique_ptr<juce::ParameterAttachment> shapeAttachment_;
    std::unique_ptr<juce::ParameterAttachment> pwAttachment_;
    int shape_ = 64;
    int pw_ = 64;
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
