/* SPDX-License-Identifier: AGPL-3.0-only */
/* Passive output meters: the header mini L/R rectangles and the detailed
 * OUTPUT panel meter.  Both read the EngineHost's final host-rate peak atomics;
 * nothing here touches the signal path. */
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include "engine_host.h"

namespace infekt::gui {

/* 0..1 on the meter's -60 .. 0 dBFS scale (above 0 dBFS stays at 1). */
float meterPosition(float linear);
float meterDb(float linear);
juce::String formatMeterDb(float linear);

/* Flat, border-only meter bar: neutral track/border, continuous semantic
 * gradient, optional peak-hold marker.  No bevel, glow or tactile treatment. */
void drawFlatMeterBar(juce::Graphics& g, juce::Rectangle<float> bounds,
                      float level, float hold, bool showHold);

class HeaderMeter final : public juce::Component {
public:
    HeaderMeter();
    void setReading(const EngineHost::MeterReading& reading);
    void paint(juce::Graphics& g) override;

private:
    EngineHost::MeterReading reading_;
};

class OutputMeterComponent final : public juce::Component {
public:
    OutputMeterComponent();
    void setReading(const EngineHost::MeterReading& reading);
    void paint(juce::Graphics& g) override;

private:
    EngineHost::MeterReading reading_;
};

} // namespace infekt::gui
