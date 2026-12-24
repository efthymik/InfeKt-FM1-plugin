/* SPDX-License-Identifier: AGPL-3.0-only */
/* A page's sections: the frame with its header strip, and the content of each
 * kind (rows / grid of controls, the matrix, the signal flow, the patch). */
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <array>
#include <functional>
#include <memory>
#include <vector>

#include "Controls.h"
#include "Meters.h"
#include "ui_layout.h"

namespace infekt::gui {

/* The DEFAULTS panel's callbacks into the editor/content. */
struct SectionActions {
    std::function<void()> saveDefaults;
    std::function<void(bool)> setRawVisible;
    std::function<bool()> rawVisible;
    std::function<juce::String()> zoomText;
    std::function<juce::String()> resamplingText;
    std::function<juce::String()> soundDefaultsText;
};

class SectionPanel : public juce::Component {
public:
    SectionPanel(ControlContext& context, int section);

    /* the delay / reverb mode changed */
    virtual void refresh();

    void paint(juce::Graphics&) override;
    void resized() override;

protected:
    juce::Rectangle<int> body() const;
    virtual void paintBody(juce::Graphics&) {}
    virtual void layoutBody() {}
    juce::String headerRightText() const;
    void drawHeaderRight(juce::Graphics& g) const;

    ControlContext& context_;
    const ui::Section& section_;
    std::vector<std::unique_ptr<juce::ParameterAttachment>> headerAttachments_;
    std::vector<std::unique_ptr<ParamControl>> controls_;
    std::vector<int> controlIndex_;   /* kControls index of each control */
    std::vector<int> separators_;
    std::unique_ptr<RoutingFlowControl> flow_;   /* FILTERS middle row */
    std::unique_ptr<EnvelopeCurveControl> curve_; /* FILTER / AMP ENVELOPE inline scope */
};

class MatrixSection final : public SectionPanel {
public:
    MatrixSection(ControlContext& context, int section);

private:
    void paintBody(juce::Graphics&) override;
    void layoutBody() override;

    struct Slot {
        juce::String ids[3], names[3];
        ui::Control specs[3]{};
        std::unique_ptr<ParamControl> source, dest, amount;
        std::unique_ptr<juce::ParameterAttachment> sharedSource;   /* repaints "SAME: x" */
        int sharedValue = 0;
    };
    std::array<Slot, 9> slots_;
};

class ChainSection final : public SectionPanel {
public:
    ChainSection(ControlContext& context, int section);

private:
    void paintBody(juce::Graphics&) override;
    bool active(const char* activity) const;
    int valueOf(const char* id) const;

    std::vector<std::unique_ptr<juce::ParameterAttachment>> watches_;
};

class PatchSection final : public SectionPanel {
public:
    PatchSection(ControlContext& context, int section,
                 std::function<juce::String()> sourceText,
                 std::function<juce::String()> patchName,
                 std::function<void(const juce::String&)> setPatchName);

    /* (the editor's timer) the source and, unless being edited, the name */
    void update();

private:
    void paintBody(juce::Graphics&) override;
    void layoutBody() override;

    std::function<juce::String()> sourceText_, patchName_;
    std::function<void(const juce::String&)> setPatchName_;
    juce::TextEditor name_;
    juce::String shownSource_;
};

/* PROJECT / GLOBAL: static read-only rows. */
class StateSection final : public SectionPanel {
public:
    StateSection(ControlContext& context, int section);

private:
    void paintBody(juce::Graphics&) override;
};

/* OUTPUT: the DRY / VOLUME / PAN rows plus the detailed passive meter. */
class OutputSection final : public SectionPanel {
public:
    OutputSection(ControlContext& context, int section);

    void setMeter(const EngineHost::MeterReading& reading) { meter_.setReading(reading); }

private:
    void layoutBody() override;

    OutputMeterComponent meter_;
};

/* DEFAULTS: SAVE DEFAULTS, the SHOW RAW gate and the current defaults. */
class DefaultsSection final : public SectionPanel {
public:
    DefaultsSection(ControlContext& context, int section, SectionActions actions);

    void refresh() override;

private:
    void paintBody(juce::Graphics&) override;
    void layoutBody() override;

    SectionActions actions_;
    juce::TextButton save_;
    juce::ToggleButton raw_;
    juce::String zoom_, resampling_, sound_, status_;
};

std::unique_ptr<SectionPanel> makeSection(ControlContext& context, int section,
                                          std::function<juce::String()> sourceText,
                                          std::function<juce::String()> patchName,
                                          std::function<void(const juce::String&)> setPatchName,
                                          SectionActions actions = {});

} // namespace infekt::gui
