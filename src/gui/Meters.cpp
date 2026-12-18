/* SPDX-License-Identifier: AGPL-3.0-only */
#include "Meters.h"

#include "InfektLookAndFeel.h"
#include "Theme.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace infekt::gui {

namespace {

using LF = InfektLookAndFeel;

constexpr float kMeterFloorDb = -60.0f;

float positionForDb(float db)
{
    if (!(db > kMeterFloorDb))
        return 0.0f;
    if (db >= 0.0f)
        return 1.0f;
    return (db - kMeterFloorDb) / (0.0f - kMeterFloorDb);
}

bool sameReading(const EngineHost::MeterReading& a, const EngineHost::MeterReading& b)
{
    return a.peakL == b.peakL && a.peakR == b.peakR
        && a.levelL == b.levelL && a.levelR == b.levelR
        && a.holdL == b.holdL && a.holdR == b.holdR
        && a.clipL == b.clipL && a.clipR == b.clipR;
}

void drawVerticalMeterBar(juce::Graphics& g, juce::Rectangle<float> bounds,
                          float level, float hold, bool showHold)
{
    if (bounds.getWidth() <= 0.0f || bounds.getHeight() <= 0.0f)
        return;

    g.setColour(meterTrack());
    g.fillRect(bounds);

    const auto inner = bounds.reduced(1.0f);
    if (inner.getWidth() > 0.0f && inner.getHeight() > 0.0f) {
        const float pos = meterPosition(level);
        if (level > 1.0f) {
            /* above 0 dBFS: solid red */
            g.setColour(meterRed());
            g.fillRect(inner);
        } else if (pos > 0.0f) {
            juce::ColourGradient gradient(meterGreen(), inner.getX(), inner.getBottom(),
                                          meterRed(), inner.getX(), inner.getY(), false);
            gradient.addColour(static_cast<double>(positionForDb(-24.0f)), meterGreen());
            gradient.addColour(static_cast<double>(positionForDb(-12.0f)), meterYellow());
            gradient.addColour(static_cast<double>(positionForDb(-6.0f)), meterAmber());
            g.setGradientFill(gradient);
            const float fillH = inner.getHeight() * pos;
            g.fillRect(juce::Rectangle<float>(inner.getX(), inner.getBottom() - fillH,
                                              inner.getWidth(), fillH));
        }

        if (showHold && hold > 0.0f) {
            const float hy = inner.getBottom() - inner.getHeight() * meterPosition(hold);
            const float y = juce::jlimit(inner.getY(), inner.getBottom() - 1.0f, hy - 1.0f);
            g.setColour(hold > 1.0f ? meterRed() : meterHold());
            g.fillRect(juce::Rectangle<float>(inner.getX(), y, inner.getWidth(), 1.0f));
        }
    }

    g.setColour(meterBorder());
    g.drawRect(bounds, 1.0f);
}

} // namespace

float meterDb(float linear)
{
    if (!(linear > 0.0f) || !std::isfinite(linear))
        return -std::numeric_limits<float>::infinity();
    return 20.0f * std::log10(linear);
}

float meterPosition(float linear)
{
    return positionForDb(meterDb(linear));
}

juce::String formatMeterDb(float linear)
{
    const float db = meterDb(linear);
    if (!std::isfinite(db))
        return "-INF";
    if (db > 0.0f)
        return "+" + juce::String(db, 1) + " dB";
    return juce::String(db, 1) + " dB";
}

void drawFlatMeterBar(juce::Graphics& g, juce::Rectangle<float> bounds,
                      float level, float hold, bool showHold)
{
    if (bounds.getWidth() <= 0.0f || bounds.getHeight() <= 0.0f)
        return;

    g.setColour(meterTrack());
    g.fillRect(bounds);

    const auto inner = bounds.reduced(1.0f);
    if (inner.getWidth() > 0.0f && inner.getHeight() > 0.0f) {
        const float pos = meterPosition(level);
        if (level > 1.0f) {
            /* above 0 dBFS: solid red */
            g.setColour(meterRed());
            g.fillRect(inner);
        } else if (pos > 0.0f) {
            juce::ColourGradient gradient(meterGreen(), inner.getX(), inner.getY(),
                                          meterRed(), inner.getRight(), inner.getY(), false);
            gradient.addColour(static_cast<double>(positionForDb(-24.0f)), meterGreen());
            gradient.addColour(static_cast<double>(positionForDb(-12.0f)), meterYellow());
            gradient.addColour(static_cast<double>(positionForDb(-6.0f)), meterAmber());
            g.setGradientFill(gradient);
            g.fillRect(inner.withWidth(inner.getWidth() * pos));
        }

        if (showHold && hold > 0.0f) {
            const float hx = inner.getX()
                           + inner.getWidth() * meterPosition(hold);
            const float x = juce::jlimit(inner.getX(), inner.getRight() - 1.0f, hx);
            g.setColour(hold > 1.0f ? meterRed() : meterHold());
            g.fillRect(juce::Rectangle<float>(x, inner.getY(), 1.0f, inner.getHeight()));
        }
    }

    g.setColour(meterBorder());
    g.drawRect(bounds, 1.0f);
}

HeaderMeter::HeaderMeter()
{
    setComponentID("headerMeter");
    setInterceptsMouseClicks(false, false);
}

void HeaderMeter::setReading(const EngineHost::MeterReading& reading)
{
    if (sameReading(reading_, reading))
        return;
    reading_ = reading;
    repaint();
}

void HeaderMeter::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float gap = 3.0f;
    const float barW = (b.getWidth() - gap) * 0.5f;
    drawVerticalMeterBar(g, {b.getX(), b.getY(), barW, b.getHeight()},
                         reading_.levelL, reading_.holdL, true);
    drawVerticalMeterBar(g, {b.getX() + barW + gap, b.getY(), barW, b.getHeight()},
                         reading_.levelR, reading_.holdR, true);
}

OutputMeterComponent::OutputMeterComponent()
{
    setComponentID("outputMeter");
    setInterceptsMouseClicks(false, false);
}

void OutputMeterComponent::setReading(const EngineHost::MeterReading& reading)
{
    if (sameReading(reading_, reading))
        return;
    reading_ = reading;
    repaint();
}

void OutputMeterComponent::paint(juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    const float barW = juce::jmax(1.0f, b.getWidth() - 58.0f);
    const float barH = 4.0f;
    const float gapY = 2.0f;
    const float totalH = barH * 2.0f + gapY;
    const float y0 = b.getY() + (b.getHeight() - totalH) * 0.5f;

    drawFlatMeterBar(g, {b.getX(), y0, barW, barH},
                     reading_.levelL, reading_.holdL, true);
    drawFlatMeterBar(g, {b.getX(), y0 + barH + gapY, barW, barH},
                     reading_.levelR, reading_.holdR, true);

    const float shown = std::max(reading_.holdL, reading_.holdR);
    const bool over = shown > 1.0f;
    const auto readout = juce::Rectangle<float>(b.getRight() - 54.0f, b.getY(), 54.0f, b.getHeight());
    g.setColour(over ? meterRed() : palette().title);
    g.setFont(LF::font(8.0f, LF::bold, 0.02f));
    g.drawText(formatMeterDb(shown), readout.toNearestInt(),
               juce::Justification::centredRight, false);
}

} // namespace infekt::gui
