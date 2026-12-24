/* SPDX-License-Identifier: AGPL-3.0-only */
#include "Controls.h"

#include "FilterResponse.h"
#include "InfektLookAndFeel.h"
#include "ParamFormat.h"

#include <cmath>

extern "C" void sy_waves_harm(int id, float* amp, float* phs);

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
    return id == "maxVoices" || id == "p130" || id == "p144";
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

/* Clicks on the stepper arrows step only; the rest of a picker control opens
 * its visual dialog. */
bool isStepButtonEvent(const juce::MouseEvent& e, const juce::Component& prev,
                       const juce::Component& next)
{
    return e.eventComponent == &prev || e.eventComponent == &next;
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

namespace {
juce::String wavePickerLabel(int v, bool osc3, bool lfo = false);
std::vector<float> wavePickerSamples(int v, bool osc3, bool lfo = false);
}

LfoShapeControl::LfoShapeControl(ControlContext& context, const ui::Control& spec)
    : ParamControl(context, spec, false),
      prev_("Previous", false),
      next_("Next", true)
{
    combo_.setVisible(false);
    for (int v = 0; v < 6; ++v)
        combo_.addItem(wavePickerLabel(v, false, true), v + 1);
    addChildComponent(combo_);
    prev_.onClick = [this] { step(-1); };
    next_.onClick = [this] { step(1); };
    addAndMakeVisible(prev_);
    addAndMakeVisible(next_);
    start();
}

void LfoShapeControl::valueChanged()
{
    combo_.setSelectedId(value_ + 1, juce::dontSendNotification);
    repaint();
}

void LfoShapeControl::step(int delta)
{
    const int next = (value_ + delta + 6) % 6;
    if (attachment_)
        attachment_->setValueAsCompleteGesture(static_cast<float>(next));
}

void LfoShapeControl::resized()
{
    prev_.setBounds(2, 46, 15, 18);
    next_.setBounds(getWidth() - 17, 46, 15, 18);
    combo_.setBounds(2, 4, getWidth() - 4, juce::jmax(10, getHeight() - 26));
}

void LfoShapeControl::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown() || isStepButtonEvent(e, prev_, next_))
        return;
    if (context_.showWavePicker)
        context_.showWavePicker(spec_.id, this);
}

void LfoShapeControl::paintScope(juce::Graphics& g)
{
    auto area = juce::Rectangle<float>(2.0f, 2.0f, static_cast<float>(getWidth() - 4), 40.0f);
    if (area.getWidth() < 4.0f || area.getHeight() < 4.0f)
        return;
    g.setColour(LF::colour(palette().well));
    g.fillRoundedRectangle(area, 3.0f);
    g.setColour(LF::colour(palette().wellLine));
    g.drawRoundedRectangle(area.reduced(0.5f), 3.0f, 1.0f);
    const auto sample = wavePickerSamples(value_, false, true);
    const int n = static_cast<int>(sample.size());
    float lo = sample[0], hi = sample[0];
    for (float v : sample) { lo = juce::jmin(lo, v); hi = juce::jmax(hi, v); }
    const float span = juce::jmax(1.0e-4f, hi - lo);
    const float padX = 2.0f, padY = area.getHeight() * 0.18f;
    const float plotH = area.getHeight() - 2.0f * padY;
    auto point = [&](int i) {
        const float x = area.getX() + padX + (area.getWidth() - 2.0f * padX)
                      * static_cast<float>(i) / static_cast<float>(n - 1);
        const float y = area.getY() + padY
                      + plotH * (1.0f - (sample[static_cast<std::size_t>(i)] - lo) / span);
        return juce::Point<float>(x, y);
    };
    juce::Path stroke, fill;
    const float baseY = area.getBottom() - padY * 0.35f;
    stroke.startNewSubPath(point(0));
    fill.startNewSubPath(point(0).x, baseY);
    fill.lineTo(point(0));
    for (int i = 1; i < n; ++i) {
        const auto p = point(i);
        stroke.lineTo(p);
        fill.lineTo(p);
    }
    const auto last = point(n - 1);
    const auto first = point(0);
    stroke.lineTo(last.x, first.y);
    fill.lineTo(last.x, first.y);
    fill.lineTo(last.x, baseY);
    fill.closeSubPath();
    const auto accent = LF::colour(palette().accent);
    g.setGradientFill(juce::ColourGradient(
        accent.withAlpha(0.20f), area.getX(), area.getY(),
        accent.withAlpha(0.0f), area.getX(), area.getBottom(), false));
    g.fillPath(fill);
    g.setColour(accent);
    g.strokePath(stroke, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
}

void LfoShapeControl::paint(juce::Graphics& g)
{
    paintScope(g);
    auto stepper = juce::Rectangle<float>(2.0f, 46.0f, static_cast<float>(getWidth() - 4), 18.0f);
    g.setColour(LF::colour(palette().well));
    g.fillRoundedRectangle(stepper, 2.0f);
    g.setColour(LF::colour(palette().wellLine));
    g.drawRoundedRectangle(stepper.reduced(0.5f), 2.0f, 1.0f);
    g.setColour(LF::colour(palette().wellText));
    g.setFont(LF::font(8.5f, LF::bold, 0.02f));
    g.drawText(wavePickerLabel(value_, false, true),
               stepper.withTrimmedLeft(15.0f).withTrimmedRight(15.0f),
               juce::Justification::centred, false);
}

/* ------------------------------------------------------------ WavePickerOverlay */

namespace {

juce::String wavePickerLabel(int v, bool osc3, bool lfo)
{
    if (lfo) {
        static const char* const names[] = {"SINE", "TRI", "SAW", "SQUARE", "S&H", "S&G"};
        return v >= 0 && v < 6 ? juce::String(names[v]) : juce::String(v);
    }
    if (osc3) {
        if (v == 0) return "OFF";
        if (v == 1) return "SLAVE";
        if (v == 2) return "SAW";
        if (v == 3) return "SQUARE";
        if (v == 4) return "SINE";
        if (v == 5) return "TRI";
        return "WAVE " + juce::String(v - 4);
    }
    if (v == 0) return "SINE";
    if (v == 1) return "TRI";
    if (v == 64) return "WIDE PULSE";
    return "WAVE " + juce::String(v);
}

std::vector<float> wavePickerSamples(int v, bool osc3, bool lfo)
{
    const int n = 40;
    std::vector<float> out(static_cast<std::size_t>(n), 0.0f);
    if (lfo) {
        static const float sh[8] = {0.7f, -0.4f, 0.9f, 0.1f, -0.8f, 0.3f, -0.2f, 0.5f};
        static const float sg[8] = {0.7f, 0.4f, -0.4f, -0.8f, -0.2f, 0.1f, 0.3f, 0.5f};
        for (int i = 0; i < n; ++i) {
            const float t = i / (float)n;
            float y = 0.0f;
            if (v == 0) y = std::sin(6.2831853f * t);
            else if (v == 1) y = 1.0f - 4.0f * std::abs(t - 0.5f);
            else if (v == 2) y = 2.0f * t - 1.0f;
            else if (v == 3) y = t < 0.5f ? 1.0f : -1.0f;
            else if (v == 4) y = sh[juce::jlimit(0, 7, (int)(t * 8))];
            else y = sg[juce::jlimit(0, 7, (int)(t * 8))];
            out[static_cast<std::size_t>(i)] = y;
        }
        return out;
    }
    if (osc3) {
        if (v == 0) return out;
        if (v == 1) { for (int i = 0; i < n; ++i) out[i] = std::sin(6.2831853f * i / n); return out; }
        if (v == 2) { for (int i = 0; i < n; ++i) out[i] = 1.0f - 2.0f * i / n; return out; }
        if (v == 3) { for (int i = 0; i < n; ++i) out[i] = i < n / 2 ? 1.0f : -1.0f; return out; }
        if (v == 4) { for (int i = 0; i < n; ++i) out[i] = std::sin(6.2831853f * i / n); return out; }
        if (v == 5) { for (int i = 0; i < n; ++i) { const float t = i / (float)n; out[i] = (t < 0.25f ? 4*t : t < 0.75f ? 2-4*t : 4*t-4) * 1.23370055f; } return out; }
        v = juce::jlimit(2, 64, v - 4);
    }
    if (v == 0) { for (int i = 0; i < n; ++i) out[i] = std::sin(6.2831853f * i / n); return out; }
    if (v == 1) { for (int i = 0; i < n; ++i) { const float t = i / (float)n; out[i] = (t < 0.25f ? 4*t : t < 0.75f ? 2-4*t : 4*t-4) * 1.23370055f; } return out; }
    if (v == 64) { for (int i = 0; i < n; ++i) out[i] = i < 2 || i >= n - 2 ? 1.0f : -1.0f; return out; }
    float amp[65], phs[65];
    sy_waves_harm(v, amp, phs);
    for (int i = 0; i < n; ++i) {
        const float t = i / (float)n;
        float s = 0.0f;
        for (int h = 1; h <= 64; ++h)
            s += amp[h] * std::sin(6.2831853f * (h * t + phs[h]));
        out[static_cast<std::size_t>(i)] = s;
    }
    return out;
}

void paintMiniWave(juce::Graphics& g, juce::Rectangle<float> r, const std::vector<float>& s,
                   juce::Colour c)
{
    if (s.empty()) return;
    float lo = s[0], hi = s[0];
    for (float x : s) { lo = juce::jmin(lo, x); hi = juce::jmax(hi, x); }
    const float span = juce::jmax(1.0e-4f, hi - lo);
    const float padY = r.getHeight() * 0.18f;
    const float plotH = r.getHeight() - 2 * padY;
    juce::Path p;
    for (int i = 0; i < (int)s.size(); ++i) {
        const float x = r.getX() + r.getWidth() * i / (float)(s.size() - 1);
        const float y = r.getY() + padY + plotH * (1.0f - (s[static_cast<std::size_t>(i)] - lo) / span);
        if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
    }
    g.setColour(c);
    g.strokePath(p, juce::PathStrokeType(1.5f));
}

void paintOsc3Symbol(juce::Graphics& g, juce::Rectangle<float> r, int value, juce::Colour c)
{
    if (value == 0)
        return;
    if (value == 1) {
        auto wave = [&](float phaseShift, bool dashed, float alpha) {
            juce::Path p;
            const int n = 32;
            for (int i = 0; i < n; ++i) {
                const float t = i / (float)(n - 1);
                const float x = r.getX() + r.getWidth() * t;
                const float y = r.getCentreY() + std::sin(6.2831853f * t + phaseShift) * r.getHeight() * 0.30f;
                if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
            }
            g.setColour(c.withAlpha(alpha));
            if (dashed) {
                juce::PathStrokeType st(1.3f);
                const float dashes[] = {3.0f, 3.0f};
                juce::Path dashedPath;
                st.createDashedStroke(dashedPath, p, dashes, 2);
                g.strokePath(dashedPath, st);
            } else {
                g.strokePath(p, juce::PathStrokeType(1.4f));
            }
        };
        wave(0.0f, false, 0.95f);
        wave(0.55f, true, 0.55f);
        g.setColour(c.withAlpha(0.85f));
        g.setFont(LF::font(8.0f, LF::bold));
        g.drawText("\u00b1", juce::Rectangle<float>(r.getCentreX() - 8.0f, r.getY() + 1.0f, 16.0f, r.getHeight() - 2.0f),
                   juce::Justification::centred, false);
    } else {
        paintMiniWave(g, r, wavePickerSamples(value, true, false), c);
    }
}

int pickerColumns() { return 6; }

void paintModalPanel(juce::Graphics& g, juce::Rectangle<int> panel, const ModalTheme& t,
                     bool shadow)
{
    const auto r = panel.toFloat();
    if (shadow && t.cardShadow) {
        g.setColour(juce::Colours::black.withAlpha(0.38f));
        g.fillRoundedRectangle(r.reduced(2.0f).translated(0.0f, 4.0f), t.panelRadius + 1.0f);
    }
    if (t.panelGradient) {
        g.setGradientFill(juce::ColourGradient(t.panelTop, r.getX(), r.getY(),
                                               t.panelBottom, r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, t.panelRadius);
    } else {
        g.setColour(t.panelTop);
        g.fillRoundedRectangle(r, t.panelRadius);
    }
    g.setColour(t.panelBorder);
    g.drawRoundedRectangle(r.reduced(0.5f), t.panelRadius, 1.0f);
    if (t.panelGradient) {
        g.setColour(juce::Colours::white.withAlpha(0.045f));
        g.drawHorizontalLine(juce::roundToInt(r.getY() + 1.0f),
                             r.getX() + t.panelRadius + 1.0f,
                             r.getRight() - t.panelRadius - 1.0f);
    }
}

void paintModalCard(juce::Graphics& g, juce::Rectangle<float> cell, const ModalTheme& t,
                    bool on, bool hov)
{
    if (t.cardShadow) {
        g.setColour(juce::Colours::black.withAlpha(0.30f));
        g.fillRoundedRectangle(cell.translated(0.0f, 2.0f), t.cardRadius);
    }
    if (t.cardGradient) {
        g.setGradientFill(juce::ColourGradient(t.cardTop, cell.getX(), cell.getY(),
                                               t.cardBottom, cell.getX(), cell.getBottom(), false));
        g.fillRoundedRectangle(cell, t.cardRadius);
    } else {
        g.setColour(t.cardTop);
        g.fillRoundedRectangle(cell, t.cardRadius);
    }
    g.setColour(on ? selectionRingColour()
                   : hov ? palette().accent.withAlpha(0.38f) : t.cardBorder);
    g.drawRoundedRectangle(cell.reduced(0.5f), t.cardRadius, 1.0f);
    if (on && t.offsetSelectionRing) {
        g.setColour(selectionRingColour().withAlpha(0.24f));
        g.drawRoundedRectangle(cell.expanded(2.0f), t.cardRadius, 1.0f);
    }
}

void paintModalHeading(juce::Graphics& g, juce::Rectangle<int> panel, const juce::String& title,
                       const ModalTheme& t, int rightInset)
{
    const int y = panel.getY() + 8, h = 24;
    int x = panel.getX() + 18;
    if (t.titleAccentBar) {
        g.setColour(LF::colour(palette().accent));
        g.fillRect(x, y + 2, 3, h - 4);
        x += 10;
    }
    if (t.titleSlash) {
        g.setColour(LF::colour(palette().accent));
        g.setFont(LF::font(15.0f, LF::bold, 0.02f));
        g.drawText("//", x, y, 18, h, juce::Justification::centredLeft, false);
        x += 18;
    }
    g.setColour(LF::colour(palette().title));
    g.setFont(LF::font(15.0f, LF::bold, 0.02f));
    g.drawText(title, x, y, juce::jmax(0, panel.getRight() - 18 - rightInset - x), h,
               juce::Justification::centredLeft, false);
}

/* ------------------------------------------------------------ filter visuals */

struct FilterModeInfo {
    const char* label;
    const char* desc;
    const char* detail;
};

const FilterModeInfo& filterModeInfo(int v)
{
    static const FilterModeInfo table[] = {
        {"LP",       "2-pole low-pass",   "12 dB/oct · digital SVF"},
        {"HP",       "2-pole high-pass",  "12 dB/oct · digital SVF"},
        {"BP",       "2-pole band-pass",  "12 dB/oct · level-compensated"},
        {"BS",       "2-pole band-stop",  "notch · 12 dB/oct"},
        {"MUTE",     "silent output",     "filter off"},
        {"ANALOG 2", "2-pole ladder",     "warm shoulder · feedback"},
        {"BYPASS",   "pass-through",      "dry oscillator mix"},
        {"ANALOG 4", "4-pole ladder",     "24 dB/oct · resonant"}
    };
    return table[juce::jlimit(0, 7, v)];
}

juce::String filterModeLabel(int v)
{
    return juce::String::fromUTF8(filterModeInfo(v).label);
}

/* The selector scope and picker cards use fixed ideal-response shapes, one per
 * mode; they are icons, not live response plots. */
void paintFilterCurve(juce::Graphics& g, juce::Rectangle<float> area, int modeValue,
                      float strokeWidth)
{
    if (area.getWidth() < 6.0f || area.getHeight() < 4.0f)
        return;
    const int mode = juce::jlimit(0, 7, modeValue);
    const float pad = juce::jmin(4.0f, area.getHeight() * 0.12f);
    const float x0 = area.getX() + pad, x1 = area.getRight() - pad;
    const float top = area.getY() + pad, bottom = area.getBottom() - pad;
    const float plotH = bottom - top;
    const int N = 56;
    auto lpMag = [](float r, float Q) {
        const float d = 1.0f - r * r;
        return 1.0f / std::sqrt(d * d + (r / Q) * (r / Q));
    };
    auto mapDb = [&](float db) {
        const float u = juce::jlimit(0.0f, 1.0f, (db + 42.0f) / 54.0f);
        return bottom - u * plotH;
    };

    if (mode == 4) {
        /* MUTE: a dim dashed line near the floor */
        g.setColour(LF::colour(palette().dim));
        const float y = bottom - juce::jmin(2.0f, plotH * 0.1f);
        const float step = juce::jmax(4.0f, area.getWidth() * 0.06f);
        for (float x = x0; x < x1; x += step)
            g.drawLine(x, y, juce::jmin(x + step * 0.6f, x1), y, strokeWidth);
        return;
    }

    juce::Path stroke, fill;
    for (int i = 0; i < N; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(N - 1);
        const float x = x0 + t * (x1 - x0);
        const float r = std::pow(2.0f, (t - 0.44f) * 8.0f);
        float mag = 1.0f;
        if (mode == 0 || mode == 5 || mode == 7) {
            const float Q = mode == 0 ? 0.707f : mode == 5 ? 1.40f : 1.25f;
            const float m = lpMag(r, Q);
            mag = mode == 7 ? m * m : m;
        } else if (mode == 1) {
            mag = r * r * lpMag(r, 0.707f);
        } else if (mode == 2) {
            mag = (r / 0.9f) * lpMag(r, 0.9f);
        } else if (mode == 3) {
            mag = std::abs(1.0f - r * r) * lpMag(r, 0.707f);
        }
        const float y = mapDb(20.0f * std::log10(juce::jmax(mag, 1.0e-4f)));
        if (i == 0) {
            stroke.startNewSubPath(x, y);
            fill.startNewSubPath(x, bottom);
            fill.lineTo(x, y);
        } else {
            stroke.lineTo(x, y);
            fill.lineTo(x, y);
        }
    }
    fill.lineTo(x1, bottom);
    fill.closeSubPath();

    const auto accent = LF::colour(palette().accent);
    g.setColour(accent.withAlpha(0.16f));
    g.fillPath(fill);
    g.setColour(accent.withAlpha(mode == 6 ? 0.78f : 0.95f));
    g.strokePath(stroke, juce::PathStrokeType(strokeWidth, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
}

/* The live selector scope: magnitude response on a log frequency axis from
 * 20 Hz to 22 kHz, mapped to a fixed dB window. */
void paintFilterResponseCurve(juce::Graphics& g, juce::Rectangle<float> area,
                              const FilterResponseParams& params, float strokeWidth)
{
    if (area.getWidth() < 6.0f || area.getHeight() < 4.0f)
        return;
    const float pad = juce::jmin(4.0f, area.getHeight() * 0.12f);
    const float x0 = area.getX() + pad, x1 = area.getRight() - pad;
    const float top = area.getY() + pad, bottom = area.getBottom() - pad;
    const float plotH = bottom - top;

    if (params.mode == 4) {
        g.setColour(LF::colour(palette().dim));
        const float y = bottom - juce::jmin(2.0f, plotH * 0.1f);
        const float step = juce::jmax(4.0f, area.getWidth() * 0.06f);
        for (float x = x0; x < x1; x += step)
            g.drawLine(x, y, juce::jmin(x + step * 0.6f, x1), y, strokeWidth);
        return;
    }

    auto mapDb = [&](float db) {
        const float u = juce::jlimit(0.0f, 1.0f, (db + 48.0f) / 72.0f);   /* -48..+24 dB */
        return bottom - u * plotH;
    };

    const int N = 64;
    juce::Path stroke, fill;
    for (int i = 0; i < N; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(N - 1);
        const float freq = 20.0f * std::pow(1100.0f, t);   /* 20 Hz .. 22 kHz */
        const float db = filterResponseDb(params, freq);
        const float x = x0 + t * (x1 - x0);
        const float y = mapDb(db);
        if (i == 0) {
            stroke.startNewSubPath(x, y);
            fill.startNewSubPath(x, bottom);
            fill.lineTo(x, y);
        } else {
            stroke.lineTo(x, y);
            fill.lineTo(x, y);
        }
    }
    fill.lineTo(x1, bottom);
    fill.closeSubPath();

    const auto accent = LF::colour(palette().accent);
    g.setColour(accent.withAlpha(0.16f));
    g.fillPath(fill);
    g.setColour(accent.withAlpha(params.mode == 6 ? 0.78f : 0.95f));
    g.strokePath(stroke, juce::PathStrokeType(strokeWidth, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
}

/* The compact FLOW widget: boxes sized in pixels so the labels stay legible. */
void paintRoutingMiniDiagram(juce::Graphics& g, juce::Rectangle<float> area, int routing)
{
    const float w = area.getWidth(), h = area.getHeight();
    if (w < 24.0f || h < 12.0f)
        return;
    const int r = juce::jlimit(0, 3, routing);
    const auto accent = LF::colour(palette().accent);
    const auto boxFill = juce::Colour(0xff131c26);
    const auto boxLine = juce::Colour(0xff6c7c92);
    const float lineW = juce::jmax(1.2f, h * 0.06f);
    const float fontA = juce::jlimit(7.0f, 10.0f, h * 0.34f);
    const float fontB = juce::jlimit(6.0f, 8.5f, h * 0.27f);
    const float cx = area.getCentreX(), cy = area.getCentreY();

    auto box = [&](juce::Rectangle<float> rr, const juce::String& text, float fontSize) {
        g.setColour(boxFill);
        g.fillRoundedRectangle(rr, 2.0f);
        g.setColour(boxLine);
        g.drawRoundedRectangle(rr.reduced(0.5f), 2.0f, juce::jmax(0.9f, lineW * 0.7f));
        g.setColour(LF::colour(palette().title));
        g.setFont(LF::font(fontSize, LF::bold));
        g.drawText(text, rr, juce::Justification::centred, false);
    };
    auto line = [&](float x1, float y1, float x2, float y2) {
        g.setColour(accent);
        g.drawLine(x1, y1, x2, y2, lineW);
    };
    auto arrow = [&](float x1, float y1, float x2, float y2) {
        line(x1, y1, x2, y2);
        const float ang = std::atan2(y2 - y1, x2 - x1);
        const float len = juce::jmax(4.0f, h * 0.16f);
        juce::Path head;
        head.startNewSubPath(x2, y2);
        head.lineTo(x2 - len * std::cos(ang) + len * 0.55f * std::sin(ang),
                    y2 - len * std::sin(ang) - len * 0.55f * std::cos(ang));
        head.lineTo(x2 - len * std::cos(ang) - len * 0.55f * std::sin(ang),
                    y2 - len * std::sin(ang) + len * 0.55f * std::cos(ang));
        head.closeSubPath();
        g.setColour(accent);
        g.fillPath(head);
    };

    if (r == 0 || r == 1) {
        const float bh = h * 0.56f;
        const float by = cy - bh * 0.5f;
        const float leftW = r == 1 ? w * 0.36f : w * 0.28f;
        const float rightW = w * 0.26f;
        const auto left = juce::Rectangle<float>(area.getX() + 2.0f, by, leftW, bh);
        const auto right = juce::Rectangle<float>(area.getRight() - 2.0f - rightW, by, rightW, bh);
        box(left, r == 1 ? juce::String("F1 x2") : juce::String("F1"), fontA);
        box(right, "F2", fontA);
        arrow(left.getRight() + 2.0f, cy, right.getX() - 2.0f, cy);
        return;
    }

    const float bh = juce::jlimit(9.0f, 14.0f, h * 0.38f);
    const float gap = juce::jmax(2.0f, h * 0.12f);
    const float bw = w * 0.30f;
    const float topY = cy - gap * 0.5f - bh;
    const float botY = cy + gap * 0.5f;
    const auto top = juce::Rectangle<float>(cx - bw * 0.5f, topY, bw, bh);
    const auto bot = juce::Rectangle<float>(cx - bw * 0.5f, botY, bw, bh);
    box(top, "F1", fontB);
    box(bot, "F2", fontB);
    if (r == 2) {
        const float splitX = area.getX() + w * 0.24f;
        const float mergeX = area.getRight() - w * 0.24f;
        line(area.getX() + 2.0f, cy, splitX, cy);
        line(splitX, cy, splitX, top.getCentreY());
        line(splitX, cy, splitX, bot.getCentreY());
        arrow(splitX, top.getCentreY(), top.getX() - 1.5f, top.getCentreY());
        arrow(splitX, bot.getCentreY(), bot.getX() - 1.5f, bot.getCentreY());
        line(top.getRight() + 1.5f, top.getCentreY(), mergeX, top.getCentreY());
        line(bot.getRight() + 1.5f, bot.getCentreY(), mergeX, bot.getCentreY());
        line(mergeX, top.getCentreY(), mergeX, bot.getCentreY());
        arrow(mergeX, cy, area.getRight() - 2.0f, cy);
    } else {
        arrow(area.getX() + 2.0f, top.getCentreY(), top.getX() - 1.5f, top.getCentreY());
        arrow(area.getX() + 2.0f, bot.getCentreY(), bot.getX() - 1.5f, bot.getCentreY());
        arrow(top.getRight() + 1.5f, top.getCentreY(), area.getRight() - 2.0f, top.getCentreY());
        arrow(bot.getRight() + 1.5f, bot.getCentreY(), area.getRight() - 2.0f, bot.getCentreY());
    }
}

void paintRoutingDiagram(juce::Graphics& g, juce::Rectangle<float> area, int routing, bool large)
{
    if (!large) {
        paintRoutingMiniDiagram(g, area, routing);
        return;
    }
    const float scale = juce::jmin(area.getWidth() / 84.0f, area.getHeight() / 22.0f);
    if (scale <= 0.01f)
        return;
    const float ox = area.getX() + (area.getWidth() - 84.0f * scale) * 0.5f;
    const float oy = area.getY() + (area.getHeight() - 22.0f * scale) * 0.5f;
    auto px = [&](float x) { return ox + x * scale; };
    auto py = [&](float y) { return oy + y * scale; };
    const auto accent = LF::colour(palette().accent);
    const auto boxFill = juce::Colour(0xff131c26);
    const auto boxLine = juce::Colour(0xff6c7c92);
    const float lineW = juce::jmax(0.7f, 1.0f * scale);

    auto box = [&](float x, float y, float w, float h, const juce::String& text) {
        auto r = juce::Rectangle<float>(px(x), py(y), w * scale, h * scale);
        g.setColour(boxFill);
        g.fillRoundedRectangle(r, 1.5f * scale);
        g.setColour(boxLine);
        g.drawRoundedRectangle(r.reduced(0.5f * scale), 1.5f * scale, lineW);
        g.setColour(LF::colour(palette().title));
        g.setFont(LF::font(juce::jlimit(4.0f, 12.0f, 5.2f * scale), LF::bold));
        g.drawText(text, r, juce::Justification::centred, false);
    };
    auto line = [&](float x1, float y1, float x2, float y2) {
        g.setColour(accent);
        g.drawLine(px(x1), py(y1), px(x2), py(y2), lineW);
    };
    auto arrow = [&](float x1, float y1, float x2, float y2) {
        const juce::Point<float> p1(px(x1), py(y1)), p2(px(x2), py(y2));
        line(x1, y1, x2, y2);
        const float ang = std::atan2(p2.y - p1.y, p2.x - p1.x);
        const float len = juce::jmax(2.5f, 4.0f * scale);
        juce::Path head;
        head.startNewSubPath(p2);
        head.lineTo(p2.x - len * std::cos(ang) + len * 0.55f * std::sin(ang),
                    p2.y - len * std::sin(ang) - len * 0.55f * std::cos(ang));
        head.lineTo(p2.x - len * std::cos(ang) - len * 0.55f * std::sin(ang),
                    p2.y - len * std::sin(ang) + len * 0.55f * std::cos(ang));
        head.closeSubPath();
        g.setColour(accent);
        g.fillPath(head);
    };

    const juce::String f1 = large ? "F1" : "1";
    const juce::String f2 = large ? "F2" : "2";
    switch (juce::jlimit(0, 3, routing)) {
    case 0:   /* SER 4 */
        box(10, 5, 22, 12, f1);
        box(52, 5, 22, 12, f2);
        arrow(32, 11, 52, 11);
        break;
    case 1:   /* SER 6 */
        box(4, 5, 18, 12, f1);
        box(33, 5, 18, 12, f1);
        box(62, 5, 18, 12, f2);
        arrow(22, 11, 33, 11);
        arrow(51, 11, 62, 11);
        break;
    case 2:   /* PARALLEL */
        box(30, 2, 22, 8, f1);
        box(30, 12, 22, 8, f2);
        line(6, 11, 20, 11);
        line(20, 6, 20, 16);
        arrow(20, 6, 30, 6);
        arrow(20, 16, 30, 16);
        line(52, 6, 64, 6);
        line(52, 16, 64, 16);
        line(64, 6, 64, 16);
        arrow(64, 11, 78, 11);
        break;
    default:  /* SPLIT */
        box(27, 2, 22, 8, f1);
        box(27, 12, 22, 8, f2);
        arrow(4, 6, 27, 6);
        arrow(4, 16, 27, 16);
        arrow(49, 6, 78, 6);
        arrow(49, 16, 78, 16);
        break;
    }
}

} // namespace

WavePickerOverlay::WavePickerOverlay(juce::String title, juce::String subtitle, int current,
                                     int maximum, bool osc3Labels, bool lfoLabels,
                                     std::function<void(int)> onPick,
                                     std::function<void()> onClose,
                                     bool modal)
    : title_(std::move(title)), subtitle_(std::move(subtitle)),
      current_(current), maximum_(maximum), osc3Labels_(osc3Labels), lfoLabels_(lfoLabels),
      modal_(modal),
      onPick_(std::move(onPick)), onClose_(std::move(onClose))
{
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(true);
}

juce::Rectangle<float> WavePickerOverlay::gridArea() const
{
    return juce::Rectangle<float>(panel_.getX() + 14.0f, panel_.getY() + 36.0f,
                                  static_cast<float>(panel_.getWidth() - 40),
                                  static_cast<float>(panel_.getHeight() - 50));
}

float WavePickerOverlay::maxScroll() const
{
    const int rows = (maximum_ + 1 + pickerColumns() - 1) / pickerColumns();
    const float rowH = (lfoLabels_ ? 68.0f : 104.0f) + 6.0f;
    return juce::jmax(0.0f, rows * rowH - gridArea().getHeight());
}

void WavePickerOverlay::paint(juce::Graphics& g)
{
    if (modal_) {
        g.fillAll(juce::Colours::black.withAlpha(0.70f));
        panel_ = juce::Rectangle<int>(760, 500).withCentre(getLocalBounds().getCentre());
        panel_ = panel_.constrainedWithin(getLocalBounds().reduced(16));
    } else {
        panel_ = getLocalBounds().reduced(1);
    }
    const auto t = modalTheme();
    paintModalPanel(g, panel_, t, modal_);
    paintModalHeading(g, panel_, title_, t, 60);
    const auto closeRect = juce::Rectangle<float>(static_cast<float>(panel_.getRight() - 34),
                                                  static_cast<float>(panel_.getY() + 9), 20.0f, 18.0f);
    g.setColour(t.cardTop);
    g.fillRect(closeRect);
    g.setColour(t.cardBorder);
    g.drawRect(closeRect, 1.0f);
    g.setColour(LF::colour(palette().title));
    const auto cc = closeRect.getCentre();
    g.drawLine(cc.x - 3.5f, cc.y - 3.5f, cc.x + 3.5f, cc.y + 3.5f, 1.5f);
    g.drawLine(cc.x - 3.5f, cc.y + 3.5f, cc.x + 3.5f, cc.y - 3.5f, 1.5f);

    const auto grid = gridArea();
    scrollY_ = juce::jlimit(0.0f, maxScroll(), scrollY_);
    g.saveState();
    g.reduceClipRegion(grid.toNearestInt());
    const int cols = pickerColumns();
    const float cellW = grid.getWidth() / cols;
    const float cellH = lfoLabels_ ? 68.0f : 104.0f;
    for (int v = 0; v <= maximum_; ++v) {
        const int col = v % cols, row = v / cols;
        juce::Rectangle<float> cell(grid.getX() + col * cellW + 3.0f,
                                    grid.getY() + row * (cellH + 6.0f) - scrollY_ + 2.0f,
                                    cellW - 6.0f, cellH);
        if (cell.getBottom() < grid.getY() || cell.getY() > grid.getBottom())
            continue;
        const bool on = v == current_;
        const bool hov = v == hover_;
        paintModalCard(g, cell, t, on, hov);
        const auto well = juce::Rectangle<float>(cell.getX() + 8.0f, cell.getY() + 6.0f,
                                                 cell.getWidth() - 16.0f,
                                                 juce::jmax(18.0f, cell.getHeight() - 32.0f));
        g.setColour(LF::colour(t.well));
        g.fillRoundedRectangle(well, 2.0f);
        g.setColour(LF::colour(t.wellBorder));
        g.drawRoundedRectangle(well.reduced(0.5f), 2.0f, 1.0f);
        auto waveArea = well.reduced(8.0f, 5.0f);
        if (osc3Labels_ && v <= 1)
            paintOsc3Symbol(g, waveArea, v, LF::colour(palette().accent));
        else
            paintMiniWave(g, waveArea, wavePickerSamples(v, osc3Labels_, lfoLabels_),
                          LF::colour(palette().accent));
        g.setColour(LF::colour(on || hov ? palette().title : palette().label));
        g.setFont(LF::font(9.5f, LF::bold));
        g.drawText(wavePickerLabel(v, osc3Labels_, lfoLabels_),
                   cell.withTrimmedTop(cell.getHeight() - 20.0f),
                   juce::Justification::centred, false);
    }
    g.restoreState();

    if (maxScroll() > 0.0f) {
        const auto bar = juce::Rectangle<float>(grid.getRight() + 8.0f, grid.getY(), 6.0f, grid.getHeight());
        g.setColour(LF::colour(t.well));
        g.fillRoundedRectangle(bar, 3.0f);
        const float total = maxScroll() + grid.getHeight();
        const float thumbH = juce::jmax(26.0f, bar.getHeight() * grid.getHeight() / juce::jmax(1.0f, total));
        const float thumbY = grid.getY() + (grid.getHeight() - thumbH) * (scrollY_ / maxScroll());
        g.setColour(LF::colour(t.cardBorder));
        g.fillRoundedRectangle(juce::Rectangle<float>(bar.getX(), thumbY, bar.getWidth(), thumbH), 3.0f);
    }
}

void WavePickerOverlay::mouseDown(const juce::MouseEvent& e)
{
    const auto closeRect = juce::Rectangle<int>(panel_.getRight() - 34, panel_.getY() + 9, 20, 18);
    if (closeRect.contains(e.getPosition()) || (modal_ && !panel_.contains(e.getPosition()))) {
        if (onClose_) onClose_();
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
        return;
    }
    const auto grid = gridArea();
    if (!grid.contains(e.position))
        return;
    const int cols = pickerColumns();
    const float cellW = grid.getWidth() / cols;
    const int col = static_cast<int>((e.position.x - grid.getX()) / cellW);
    const int row = static_cast<int>((e.position.y - grid.getY() + scrollY_) / ((lfoLabels_ ? 68.0f : 104.0f) + 6.0f));
    if (col < 0 || col >= cols || row < 0) return;
    const int v = row * cols + col;
    if (v <= maximum_) {
        if (onPick_) onPick_(v);
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>())
            box->dismiss();
    }
}

void WavePickerOverlay::mouseMove(const juce::MouseEvent& e)
{
    const auto grid = gridArea();
    int found = -1;
    if (grid.contains(e.position)) {
        const int cols = pickerColumns();
        const float cellW = grid.getWidth() / cols;
        const int col = static_cast<int>((e.position.x - grid.getX()) / cellW);
        const int row = static_cast<int>((e.position.y - grid.getY() + scrollY_) / ((lfoLabels_ ? 68.0f : 104.0f) + 6.0f));
        const int v = row * cols + col;
        if (col >= 0 && col < cols && row >= 0 && v <= maximum_)
            found = v;
    }
    if (found != hover_) {
        hover_ = found;
        repaint();
    }
}

void WavePickerOverlay::mouseExit(const juce::MouseEvent&)
{
    if (hover_ >= 0) {
        hover_ = -1;
        repaint();
    }
}

void WavePickerOverlay::mouseWheelMove(const juce::MouseEvent&,
                                       const juce::MouseWheelDetails& wheel)
{
    scrollY_ = juce::jlimit(0.0f, maxScroll(), scrollY_ - wheel.deltaY * 260.0f);
    repaint();
}

bool WavePickerOverlay::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey) {
        if (onClose_) onClose_();
        return true;
    }
    return false;
}

/* ------------------------------------------------------------ PatternPickerOverlay */

namespace {
constexpr int kPatternCols = 8;
constexpr int kPatternCount = 62;
constexpr float kPatternCellH = 30.0f;
constexpr float kPatternGap = 4.0f;
}

PatternPickerOverlay::PatternPickerOverlay(int current,
                                           std::function<void(int)> onPick,
                                           std::function<void()> onClose)
    : current_(current < 0 || current > 61 ? 0 : current),
      onPick_(std::move(onPick)), onClose_(std::move(onClose))
{
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(true);
}

juce::Rectangle<float> PatternPickerOverlay::gridArea() const
{
    const auto r = getLocalBounds().toFloat();
    return {r.getX() + 14.0f, r.getY() + 34.0f,
            r.getWidth() - 28.0f, kPatternCellH * 8.0f + kPatternGap * 7.0f};
}

int PatternPickerOverlay::cellAt(juce::Point<float> p) const
{
    const auto grid = gridArea();
    if (!grid.contains(p))
        return -1;
    const float cellW = (grid.getWidth() - kPatternGap * (kPatternCols - 1)) / kPatternCols;
    if (cellW <= 0.0f)
        return -1;
    const int col = static_cast<int>((p.x - grid.getX()) / (cellW + kPatternGap));
    const int row = static_cast<int>((p.y - grid.getY()) / (kPatternCellH + kPatternGap));
    if (col < 0 || col >= kPatternCols || row < 0 || row > 7)
        return -1;
    if (p.x - grid.getX() - col * (cellW + kPatternGap) > cellW)
        return -1;
    if (p.y - grid.getY() - row * (kPatternCellH + kPatternGap) > kPatternCellH)
        return -1;
    const int v = row * kPatternCols + col;
    return v < kPatternCount ? v : -1;
}

void PatternPickerOverlay::paint(juce::Graphics& g)
{
    const auto t = modalTheme();
    paintModalPanel(g, getLocalBounds(), t, true);
    const int x = 18;
    const int w = getWidth() - 36;
    paintModalHeading(g, getLocalBounds(), "ARP PATTERN", t, 90);
    g.setColour(LF::colour(palette().accent));
    g.setFont(LF::font(11.0f, LF::bold));
    g.drawText(current_ == 0 ? juce::String("STR") : "PAT " + juce::String(current_),
               x, 9, w - 42, 22, juce::Justification::centredRight, false);

    const auto closeRect = juce::Rectangle<float>(static_cast<float>(getWidth() - 34), 9.0f, 20.0f, 18.0f);
    g.setColour(t.cardTop);
    g.fillRect(closeRect);
    g.setColour(t.cardBorder);
    g.drawRect(closeRect, 1.0f);
    g.setColour(LF::colour(palette().title));
    const auto cc = closeRect.getCentre();
    g.drawLine(cc.x - 3.5f, cc.y - 3.5f, cc.x + 3.5f, cc.y + 3.5f, 1.5f);
    g.drawLine(cc.x - 3.5f, cc.y + 3.5f, cc.x + 3.5f, cc.y - 3.5f, 1.5f);

    const auto grid = gridArea();
    const float cellW = (grid.getWidth() - kPatternGap * (kPatternCols - 1)) / kPatternCols;
    for (int v = 0; v < kPatternCount; ++v) {
        const int col = v % kPatternCols;
        const int row = v / kPatternCols;
        const juce::Rectangle<float> cell(grid.getX() + col * (cellW + kPatternGap),
                                          grid.getY() + row * (kPatternCellH + kPatternGap),
                                          cellW, kPatternCellH);
        const bool on = v == current_;
        const bool hov = v == hover_;
        paintModalCard(g, cell, t, on, hov);

        g.setColour(LF::colour(on || hov ? palette().title : palette().label));
        g.setFont(LF::font(10.0f, LF::bold));
        g.drawText(v == 0 ? juce::String("STR") : "PAT " + juce::String(v),
                   cell, juce::Justification::centred, false);
    }
}

void PatternPickerOverlay::mouseDown(const juce::MouseEvent& e)
{
    const auto closeRect = juce::Rectangle<int>(getWidth() - 34, 9, 20, 18);
    if (closeRect.contains(e.getPosition())) {
        if (onClose_) onClose_();
        return;
    }
    const int v = cellAt(e.position);
    if (v >= 0 && onPick_)
        onPick_(v);
}

void PatternPickerOverlay::mouseMove(const juce::MouseEvent& e)
{
    const int found = cellAt(e.position);
    if (found != hover_) {
        hover_ = found;
        repaint();
    }
}

void PatternPickerOverlay::mouseExit(const juce::MouseEvent&)
{
    if (hover_ >= 0) {
        hover_ = -1;
        repaint();
    }
}

bool PatternPickerOverlay::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey) {
        if (onClose_) onClose_();
        return true;
    }
    return false;
}

/* ------------------------------------------------------------ DistortionPickerOverlay */

namespace {
float distShapeSample(int v, bool oscSat, float x, const std::vector<float>& in, int i)
{
    const float drive = oscSat ? 1.6f : 1.0f;
    auto lowpass = [&]() {
        float acc = 0.0f, w = 1.0f;
        for (int k = i; k >= 0; --k) {
            acc += in[static_cast<std::size_t>(k)] * w;
            w *= 0.55f;
        }
        return acc * 0.5f;
    };
    auto highpass = [&]() {
        return i > 0 ? (x - in[static_cast<std::size_t>(i - 1)]) * 1.8f : 0.0f;
    };
    auto sh = [&](float u) -> float {
        const bool keyFlw = oscSat && v >= 10;
        switch (v) {
        case 0: return u;
        case 1: return std::tanh(u * 1.3f * drive);
        case 2: return std::tanh(u * 2.1f * drive);
        case 3: return std::tanh(u * 3.4f * drive);
        case 4: return juce::jlimit(-0.72f, 0.72f, u * 1.4f);
        case 5: return std::round(u * 6.0f) / 6.0f;
        case 6: return std::sin(u * 1.5707963f) * 0.9f;
        case 7: return std::abs(u) * 1.3f - 0.45f;
        case 8: return std::round(u * 3.0f) / 3.0f;
        case 9: return in[static_cast<std::size_t>((i / 5) * 5)];            /* rate red */
        case 10: return keyFlw ? in[static_cast<std::size_t>((i / 4) * 4)]  /* rate+flw */
                               : lowpass();                                 /* distortion lowpass */
        case 11: return keyFlw ? lowpass() : highpass();                    /* sat lowpass / dist highpass */
        case 12: return lowpass();                                          /* lp+flw */
        case 13: case 14: return highpass();                                /* highpass / hp+flw */
        default: return u;
        }
    };
    return juce::jlimit(-1.0f, 1.0f, sh(x));
}
}

DistortionPickerOverlay::DistortionPickerOverlay(juce::String title, bool oscSaturation, int current,
                                                 int drive, bool hasDrive,
                                                 std::function<void(int)> onPick,
                                                 std::function<void(int)> onDrive,
                                                 std::function<void()> onClose)
    : title_(std::move(title)), oscSat_(oscSaturation), current_(current), drive_(drive),
      hasDrive_(hasDrive), onPick_(std::move(onPick)), onDrive_(std::move(onDrive)),
      onClose_(std::move(onClose))
{
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(true);
}

juce::String DistortionPickerOverlay::label(int v) const
{
    static const char* const dist[] = {"OFF","LIGHT","SOFT","MIDDLE","HARD","DIGITAL","SHAPER",
                                       "RECTIFY","BIT RED","RATE RED","LOWPASS","HIGHPASS"};
    static const char* const sat[] = {"OFF","LIGHT","SOFT","MIDDLE","HARD","DIGITAL","SHAPER",
                                      "RECTIFY","BIT RED","RATE RED","RATE+FLW","LOWPASS",
                                      "LP+FLW","HIGHPASS","HP+FLW"};
    const int max = oscSat_ ? 14 : 11;
    if (v < 0 || v > max) return {};
    return oscSat_ ? sat[v] : dist[v];
}

juce::String DistortionPickerOverlay::description(int v) const
{
    static const char* const dist[] = {
        "x -> x", "tanh soft", "soft knee", "medium drive", "hard clip",
        "bit/crush digital", "sine shaper", "rectified", "4-level bit reduction",
        "sample & hold (time)", "smoothed (time)", "differentiated (time)"};
    static const char* const sat[] = {
        "x -> x", "tanh soft", "soft knee", "medium drive", "hard clip",
        "bit/crush digital", "sine shaper", "rectified", "4-level bit reduction",
        "sample & hold (time)", "rate follows key", "smoothed (time)",
        "lowpass follows key", "differentiated (time)", "highpass follows key"};
    const int max = oscSat_ ? 14 : 11;
    if (v < 0 || v > max) return {};
    return oscSat_ ? sat[v] : dist[v];
}

namespace {
constexpr int kDistCols = 4;
constexpr float kDistGapX = 10.0f;
constexpr float kDistGapY = 10.0f;
constexpr float kDistCardH = 108.0f;
}

juce::Rectangle<float> DistortionPickerOverlay::gridArea() const
{
    const int count = oscSat_ ? 15 : 12;
    const int rows = (count + kDistCols - 1) / kDistCols;
    const float top = panel_.getY() + (hasDrive_ ? 78.0f : 44.0f);
    return { static_cast<float>(panel_.getX() + 14), top,
             static_cast<float>(panel_.getWidth() - 28),
             rows * kDistCardH + (rows - 1) * kDistGapY };
}

juce::Rectangle<float> DistortionPickerOverlay::driveArea() const
{
    return { static_cast<float>(panel_.getX() + 70), static_cast<float>(panel_.getY() + 47),
             static_cast<float>(panel_.getWidth() - 150), 18.0f };
}

int DistortionPickerOverlay::cardAt(juce::Point<float> pos) const
{
    const auto grid = gridArea();
    if (!grid.contains(pos)) return -1;
    const int count = oscSat_ ? 15 : 12;
    const int rows = (count + kDistCols - 1) / kDistCols;
    const float cw = (grid.getWidth() - (kDistCols - 1) * kDistGapX) / kDistCols;
    const float ch = (grid.getHeight() - (rows - 1) * kDistGapY) / rows;
    const float lx = pos.x - grid.getX();
    const float ly = pos.y - grid.getY();
    const int col = static_cast<int>(lx / (cw + kDistGapX));
    const int row = static_cast<int>(ly / (ch + kDistGapY));
    if (col < 0 || col >= kDistCols || row < 0 || row >= rows) return -1;
    if (lx - col * (cw + kDistGapX) > cw) return -1;
    if (ly - row * (ch + kDistGapY) > ch) return -1;
    const int v = row * kDistCols + col;
    return v < count ? v : -1;
}

void DistortionPickerOverlay::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.70f));
    const int count = oscSat_ ? 15 : 12;
    const int rows = (count + kDistCols - 1) / kDistCols;
    const float panelW = 1020.0f;
    const float headerH = hasDrive_ ? 78.0f : 44.0f;
    const float panelH = headerH + rows * kDistCardH + (rows - 1) * kDistGapY + 14.0f;
    panel_ = juce::Rectangle<int>(juce::roundToInt(panelW), juce::roundToInt(panelH))
                 .withCentre(getLocalBounds().getCentre());
    panel_ = panel_.constrainedWithin(getLocalBounds().reduced(16));
    const auto t = modalTheme();
    paintModalPanel(g, panel_, t, true);
    paintModalHeading(g, panel_, title_, t, 60);
    if (t.headerRule) {
        g.setColour(t.panelBorder);
        g.drawHorizontalLine(panel_.getY() + 38, panel_.getX() + 14.0f, panel_.getRight() - 14.0f);
    }

    const auto closeRect = juce::Rectangle<float>(static_cast<float>(panel_.getRight() - 34),
                                                  static_cast<float>(panel_.getY() + 9), 20.0f, 18.0f);
    g.setColour(t.cardTop);
    g.fillRect(closeRect);
    g.setColour(t.cardBorder);
    g.drawRect(closeRect, 1.0f);
    g.setColour(LF::colour(palette().title));
    const auto cc = closeRect.getCentre();
    g.drawLine(cc.x - 3.5f, cc.y - 3.5f, cc.x + 3.5f, cc.y + 3.5f, 1.5f);
    g.drawLine(cc.x - 3.5f, cc.y + 3.5f, cc.x + 3.5f, cc.y - 3.5f, 1.5f);

    if (hasDrive_) {
        g.setColour(LF::colour(palette().hint));
        g.setFont(LF::font(9.0f, LF::bold));
        g.drawText("DRIVE", panel_.getX() + 18, panel_.getY() + 46, 48, 18,
                   juce::Justification::centredLeft, false);
        const auto d = driveArea();
        g.setColour(t.well);
        g.fillRect(d.withHeight(5.0f).withCentre({ d.getCentreX(), d.getCentreY() }));
        g.setColour(t.wellBorder);
        g.drawRect(d.withHeight(5.0f).withCentre({ d.getCentreX(), d.getCentreY() }), 1.0f);
        const float p = juce::jlimit(0.0f, 1.0f, drive_ / 127.0f);
        const auto thumb = juce::Rectangle<float>(6.0f, 16.0f).withCentre({ d.getX() + p * d.getWidth(), d.getCentreY() });
        g.setColour(LF::colour(palette().accent));
        g.fillRect(d.withWidth(p * d.getWidth()).withHeight(3.0f).withCentre({ d.getX() + p * d.getWidth() * 0.5f, d.getCentreY() }));
        g.fillRect(thumb);
        g.setColour(LF::colour(palette().title));
        g.setFont(LF::font(9.0f, LF::bold));
        g.drawText(juce::String(drive_), panel_.getRight() - 66, panel_.getY() + 46, 40, 18,
                   juce::Justification::centredRight, false);
    }

    const auto grid = gridArea();
    const float cw = (grid.getWidth() - (kDistCols - 1) * kDistGapX) / kDistCols;
    const float ch = (grid.getHeight() - (rows - 1) * kDistGapY) / rows;
    const float driveScale = hasDrive_ ? juce::jmax(0.2f, drive_ / 64.0f) : 1.0f;
    std::vector<float> rampIn(49), sineIn(49);
    for (int i = 0; i < 49; ++i) {
        const float t = i / 48.0f;
        rampIn[static_cast<std::size_t>(i)] = (t * 2.0f - 1.0f) * driveScale;
        sineIn[static_cast<std::size_t>(i)] = std::sin(6.2831853f * t) * 0.8f * driveScale;
    }

    auto drawPlotBox = [&](juce::Rectangle<float> box) {
        g.setColour(t.well);
        g.fillRoundedRectangle(box, 1.5f);
        g.setColour(t.wellBorder);
        g.drawRoundedRectangle(box.reduced(0.5f), 1.5f, 1.0f);
        g.setColour(LF::colour(palette().sep.withAlpha(0.55f)));
        g.drawHorizontalLine(juce::roundToInt(box.getCentreY()), box.getX() + 3.0f, box.getRight() - 3.0f);
        g.drawVerticalLine(juce::roundToInt(box.getCentreX()), box.getY() + 3.0f, box.getBottom() - 3.0f);
    };

    for (int v = 0; v < count; ++v) {
        const int col = v % kDistCols, row = v / kDistCols;
        const juce::Rectangle<float> cell(grid.getX() + col * (cw + kDistGapX),
                                          grid.getY() + row * (ch + kDistGapY), cw, ch);
        const bool on = v == current_, hov = v == hover_;
        paintModalCard(g, cell, t, on, hov);

        g.setColour(LF::colour(palette().title));
        g.setFont(LF::font(11.0f, LF::bold, 0.03f));
        g.drawText(label(v), juce::Rectangle<float>(cell.getX() + 6.0f, cell.getY() + 6.0f,
                                                    cell.getWidth() - 12.0f, 16.0f),
                   juce::Justification::centred, false);

        const auto plotArea = juce::Rectangle<float>(cell.getX() + 10.0f, cell.getY() + 26.0f,
                                                     cell.getWidth() - 20.0f, 58.0f);
        const float boxW = (plotArea.getWidth() - 6.0f) * 0.5f;
        const auto curveBox = plotArea.withWidth(boxW);
        const auto sineBox = juce::Rectangle<float>(plotArea.getX() + boxW + 6.0f, plotArea.getY(),
                                                    boxW, plotArea.getHeight());
        drawPlotBox(curveBox);
        drawPlotBox(sineBox);

        const auto curveR = curveBox.reduced(4.0f, 5.0f);
        const auto scopeR = sineBox.reduced(4.0f, 5.0f);
        juce::Path curve, scope, inputSine;
        for (int i = 0; i < 49; ++i) {
            const float t = i / 48.0f;
            const float y = distShapeSample(v, oscSat_, rampIn[static_cast<std::size_t>(i)], rampIn, i);
            const juce::Point<float> p(curveR.getX() + t * curveR.getWidth(),
                                       curveR.getCentreY() - y * curveR.getHeight() * 0.45f);
            if (i == 0) curve.startNewSubPath(p); else curve.lineTo(p);

            const float yin = std::sin(6.2831853f * t) * 0.8f;
            const juce::Point<float> ip(scopeR.getX() + t * scopeR.getWidth(),
                                        scopeR.getCentreY() - yin * scopeR.getHeight() * 0.45f);
            if (i == 0) inputSine.startNewSubPath(ip); else inputSine.lineTo(ip);

            const float yo = distShapeSample(v, oscSat_, sineIn[static_cast<std::size_t>(i)], sineIn, i);
            const juce::Point<float> sp(scopeR.getX() + t * scopeR.getWidth(),
                                        scopeR.getCentreY() - yo * scopeR.getHeight() * 0.45f);
            if (i == 0) scope.startNewSubPath(sp); else scope.lineTo(sp);
        }

        {
            const float dashes[] = {3.0f, 3.0f};
            juce::Path dashed;
            juce::PathStrokeType st(1.0f);
            st.createDashedStroke(dashed, inputSine, dashes, 2);
            g.setColour(LF::colour(palette().label.withAlpha(0.35f)));
            g.strokePath(dashed, st);
        }
        g.setColour(LF::colour(palette().accent.withAlpha(on || hov ? 1.0f : 0.85f)));
        g.strokePath(curve, juce::PathStrokeType(1.5f));
        g.strokePath(scope, juce::PathStrokeType(1.5f));

        g.setColour(LF::colour(on || hov ? palette().title : palette().label));
        g.setFont(LF::font(10.0f, LF::medium, 0.0f));
        const juce::String caption = juce::String::fromUTF8("curve \xc2\xb7 sine \xe2\x86\x92 out \xe2\x80\x94 ")
                                   + description(v);
        g.drawFittedText(caption,
                         juce::Rectangle<int>(juce::roundToInt(cell.getX() + 6.0f),
                                              juce::roundToInt(cell.getBottom() - 21.0f),
                                              juce::roundToInt(cell.getWidth() - 12.0f), 16),
                         juce::Justification::centred, 1, 0.85f);
    }
}

void DistortionPickerOverlay::mouseDown(const juce::MouseEvent& e)
{
    const auto closeRect = juce::Rectangle<int>(panel_.getRight() - 34, panel_.getY() + 9, 20, 18);
    if (closeRect.contains(e.getPosition()) || !panel_.contains(e.getPosition())) {
        if (onClose_) onClose_();
        return;
    }
    if (hasDrive_ && driveArea().expanded(8.0f, 8.0f).contains(e.position)) {
        draggingDrive_ = true;
        const auto d = driveArea();
        drive_ = juce::jlimit(0, 127, juce::roundToInt((e.position.x - d.getX()) / d.getWidth() * 127.0f));
        if (onDrive_) onDrive_(drive_);
        repaint();
        return;
    }
    const int v = cardAt(e.position);
    if (v >= 0 && onPick_) onPick_(v);
}

void DistortionPickerOverlay::mouseDrag(const juce::MouseEvent& e)
{
    if (!draggingDrive_) return;
    const auto d = driveArea();
    drive_ = juce::jlimit(0, 127, juce::roundToInt((e.position.x - d.getX()) / d.getWidth() * 127.0f));
    if (onDrive_) onDrive_(drive_);
    repaint();
}

void DistortionPickerOverlay::mouseUp(const juce::MouseEvent&) { draggingDrive_ = false; }

void DistortionPickerOverlay::mouseMove(const juce::MouseEvent& e)
{
    const int h = cardAt(e.position);
    if (h != hover_) { hover_ = h; repaint(); }
}

bool DistortionPickerOverlay::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey) { if (onClose_) onClose_(); return true; }
    return false;
}

/* ------------------------------------------------------------ FilterPickerOverlay */

namespace {
constexpr int kFilterCardCols = 4;
constexpr float kFilterCardW = 124.0f;
constexpr float kFilterCardH = 128.0f;
constexpr float kFilterCardGap = 10.0f;
constexpr float kFilterGridPadX = 16.0f;
constexpr float kFilterGridTop = 54.0f;
constexpr float kFilterGridBottom = 16.0f;
}

FilterPickerOverlay::FilterPickerOverlay(int filterIndex, int current,
                                         std::function<void(int)> onPick,
                                         std::function<void()> onClose)
    : filterIndex_(filterIndex), current_(current),
      onPick_(std::move(onPick)), onClose_(std::move(onClose))
{
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(true);
}

juce::Rectangle<float> FilterPickerOverlay::gridArea() const
{
    const int rows = modeCount() == 8 ? 2 : 1;
    const float h = rows * kFilterCardH + (rows - 1) * kFilterCardGap;
    return { static_cast<float>(panel_.getX()) + kFilterGridPadX,
             static_cast<float>(panel_.getY()) + kFilterGridTop,
             static_cast<float>(panel_.getWidth()) - 2.0f * kFilterGridPadX, h };
}

int FilterPickerOverlay::cardAt(juce::Point<float> pos) const
{
    const auto grid = gridArea();
    if (!grid.contains(pos))
        return -1;
    const int col = static_cast<int>((pos.x - grid.getX()) / (kFilterCardW + kFilterCardGap));
    const int row = static_cast<int>((pos.y - grid.getY()) / (kFilterCardH + kFilterCardGap));
    if (col < 0 || col >= kFilterCardCols || row < 0)
        return -1;
    const float lx = pos.x - grid.getX() - col * (kFilterCardW + kFilterCardGap);
    const float ly = pos.y - grid.getY() - row * (kFilterCardH + kFilterCardGap);
    if (lx > kFilterCardW || ly > kFilterCardH)
        return -1;
    const int v = row * kFilterCardCols + col;
    return v < modeCount() ? v : -1;
}

void FilterPickerOverlay::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.70f));
    const int rows = modeCount() == 8 ? 2 : 1;
    const int panelH = juce::roundToInt(40.0f + 14.0f + rows * kFilterCardH
                                       + (rows - 1) * kFilterCardGap + kFilterGridBottom);
    panel_ = juce::Rectangle<int>(560, panelH)
                 .withCentre(getLocalBounds().getCentre())
                 .constrainedWithin(getLocalBounds().reduced(16));
    const auto t = modalTheme();
    paintModalPanel(g, panel_, t, true);
    const juce::String dot = juce::String::fromUTF8("\xc2\xb7");
    paintModalHeading(g, panel_, "FILTER " + juce::String(filterIndex_) + " " + dot + " MODE", t, 60);

    const auto closeRect = juce::Rectangle<float>(static_cast<float>(panel_.getRight() - 34),
                                                  static_cast<float>(panel_.getY() + 9), 20.0f, 18.0f);
    g.setColour(t.cardTop);
    g.fillRect(closeRect);
    g.setColour(t.cardBorder);
    g.drawRect(closeRect, 1.0f);
    g.setColour(LF::colour(palette().title));
    const auto cc = closeRect.getCentre();
    g.drawLine(cc.x - 3.5f, cc.y - 3.5f, cc.x + 3.5f, cc.y + 3.5f, 1.5f);
    g.drawLine(cc.x - 3.5f, cc.y + 3.5f, cc.x + 3.5f, cc.y - 3.5f, 1.5f);

    const auto grid = gridArea();
    for (int v = 0; v < modeCount(); ++v) {
        const int col = v % kFilterCardCols, row = v / kFilterCardCols;
        const juce::Rectangle<float> cell(grid.getX() + col * (kFilterCardW + kFilterCardGap),
                                          grid.getY() + row * (kFilterCardH + kFilterCardGap),
                                          kFilterCardW, kFilterCardH);
        const bool on = v == current_, hov = v == hover_;
        paintModalCard(g, cell, t, on, hov);
        const auto well = juce::Rectangle<float>(cell.getX() + 8.0f, cell.getY() + 8.0f,
                                                 cell.getWidth() - 16.0f, 52.0f);
        g.setColour(LF::colour(t.well));
        g.fillRoundedRectangle(well, 2.0f);
        g.setColour(LF::colour(t.wellBorder));
        g.drawRoundedRectangle(well.reduced(0.5f), 2.0f, 1.0f);
        paintFilterCurve(g, well.reduced(2.0f, 1.0f), v, 1.5f);

        const auto& info = filterModeInfo(v);
        g.setColour(LF::colour(on || hov ? palette().title : palette().label));
        g.setFont(LF::font(10.5f, LF::bold, 0.03f));
        g.drawText(juce::String::fromUTF8(info.label),
                   juce::Rectangle<float>(cell.getX() + 4.0f, cell.getY() + 68.0f,
                                          cell.getWidth() - 8.0f, 13.0f),
                   juce::Justification::centred, false);
        g.setColour(LF::colour(palette().label));
        g.setFont(LF::font(8.5f, LF::medium, 0.0f));
        g.drawFittedText(juce::String::fromUTF8(info.desc),
                         juce::Rectangle<int>(juce::roundToInt(cell.getX() + 4.0f),
                                              juce::roundToInt(cell.getY() + 82.0f),
                                              juce::roundToInt(cell.getWidth() - 8.0f), 21),
                         juce::Justification::centred, 2, 0.82f);
        g.setColour(LF::colour(palette().hint));
        g.setFont(LF::font(7.5f, LF::medium, 0.0f));
        g.drawFittedText(juce::String::fromUTF8(info.detail),
                         juce::Rectangle<int>(juce::roundToInt(cell.getX() + 4.0f),
                                              juce::roundToInt(cell.getY() + 105.0f),
                                              juce::roundToInt(cell.getWidth() - 8.0f), 19),
                         juce::Justification::centred, 2, 0.82f);
    }
}

void FilterPickerOverlay::mouseDown(const juce::MouseEvent& e)
{
    const auto closeRect = juce::Rectangle<int>(panel_.getRight() - 34, panel_.getY() + 9, 20, 18);
    if (closeRect.contains(e.getPosition()) || !panel_.contains(e.getPosition())) {
        if (onClose_) onClose_();
        return;
    }
    const int v = cardAt(e.position);
    if (v >= 0 && onPick_) onPick_(v);
}

void FilterPickerOverlay::mouseMove(const juce::MouseEvent& e)
{
    const int found = cardAt(e.position);
    if (found != hover_) { hover_ = found; repaint(); }
}

void FilterPickerOverlay::mouseExit(const juce::MouseEvent&)
{
    if (hover_ >= 0) { hover_ = -1; repaint(); }
}

bool FilterPickerOverlay::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey) { if (onClose_) onClose_(); return true; }
    return false;
}

/* ------------------------------------------------------------ RoutingPickerOverlay */

namespace {
constexpr int kRoutingCols = 2;
constexpr float kRoutingCardW = 258.0f;
constexpr float kRoutingCardH = 150.0f;
constexpr float kRoutingGap = 12.0f;
const char* const kRoutingNames[] = {"SER 4", "SER 6", "PARALLEL", "SPLIT"};
const char* const kRoutingDescs[] = {
    "Filter 1 -> Filter 2. Two 2-pole stages: 24 dB/oct when both are low-pass.",
    "Filter 1 runs twice, then Filter 2. Steeper, more solid, less peaky resonance.",
    "Both filters receive the oscillator mix; their outputs are summed with constant-power balance.",
    "Filter 1 (osc 1 + sub) -> left; Filter 2 (osc 2 + noise) -> right."
};
}

RoutingPickerOverlay::RoutingPickerOverlay(int current,
                                           std::function<void(int)> onPick,
                                           std::function<void()> onClose)
    : current_(current), onPick_(std::move(onPick)), onClose_(std::move(onClose))
{
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(true);
}

juce::Rectangle<float> RoutingPickerOverlay::gridArea() const
{
    return { static_cast<float>(panel_.getX() + 16),
             static_cast<float>(panel_.getY() + 54),
             static_cast<float>(panel_.getWidth() - 32),
             2.0f * kRoutingCardH + kRoutingGap };
}

int RoutingPickerOverlay::cardAt(juce::Point<float> pos) const
{
    const auto grid = gridArea();
    if (!grid.contains(pos))
        return -1;
    const int col = static_cast<int>((pos.x - grid.getX()) / (kRoutingCardW + kRoutingGap));
    const int row = static_cast<int>((pos.y - grid.getY()) / (kRoutingCardH + kRoutingGap));
    if (col < 0 || col >= kRoutingCols || row < 0 || row >= 2)
        return -1;
    const float lx = pos.x - grid.getX() - col * (kRoutingCardW + kRoutingGap);
    const float ly = pos.y - grid.getY() - row * (kRoutingCardH + kRoutingGap);
    if (lx > kRoutingCardW || ly > kRoutingCardH)
        return -1;
    return row * kRoutingCols + col;
}

void RoutingPickerOverlay::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.70f));
    const int panelH = juce::roundToInt(40.0f + 14.0f + 2.0f * kRoutingCardH + kRoutingGap + 16.0f);
    panel_ = juce::Rectangle<int>(560, panelH)
                 .withCentre(getLocalBounds().getCentre())
                 .constrainedWithin(getLocalBounds().reduced(16));
    const auto t = modalTheme();
    paintModalPanel(g, panel_, t, true);
    const juce::String dot = juce::String::fromUTF8("\xc2\xb7");
    paintModalHeading(g, panel_, "ROUTING " + dot + " SIGNAL FLOW", t, 60);

    const auto closeRect = juce::Rectangle<float>(static_cast<float>(panel_.getRight() - 34),
                                                  static_cast<float>(panel_.getY() + 9), 20.0f, 18.0f);
    g.setColour(t.cardTop);
    g.fillRect(closeRect);
    g.setColour(t.cardBorder);
    g.drawRect(closeRect, 1.0f);
    g.setColour(LF::colour(palette().title));
    const auto cc = closeRect.getCentre();
    g.drawLine(cc.x - 3.5f, cc.y - 3.5f, cc.x + 3.5f, cc.y + 3.5f, 1.5f);
    g.drawLine(cc.x - 3.5f, cc.y + 3.5f, cc.x + 3.5f, cc.y - 3.5f, 1.5f);

    const auto grid = gridArea();
    for (int v = 0; v < 4; ++v) {
        const int col = v % kRoutingCols, row = v / kRoutingCols;
        const juce::Rectangle<float> cell(grid.getX() + col * (kRoutingCardW + kRoutingGap),
                                          grid.getY() + row * (kRoutingCardH + kRoutingGap),
                                          kRoutingCardW, kRoutingCardH);
        const bool on = v == current_, hov = v == hover_;
        paintModalCard(g, cell, t, on, hov);
        const auto well = juce::Rectangle<float>(cell.getX() + 10.0f, cell.getY() + 10.0f,
                                                 cell.getWidth() - 20.0f, 84.0f);
        g.setColour(LF::colour(t.well));
        g.fillRoundedRectangle(well, 2.0f);
        g.setColour(LF::colour(t.wellBorder));
        g.drawRoundedRectangle(well.reduced(0.5f), 2.0f, 1.0f);
        paintRoutingDiagram(g, well.reduced(8.0f, 5.0f), v, true);

        g.setColour(LF::colour(on || hov ? palette().title : palette().label));
        g.setFont(LF::font(10.5f, LF::bold, 0.03f));
        g.drawText(kRoutingNames[v],
                   juce::Rectangle<float>(cell.getX() + 10.0f, cell.getY() + 99.0f,
                                          cell.getWidth() - 20.0f, 13.0f),
                   juce::Justification::centredLeft, false);
        g.setColour(LF::colour(palette().hint));
        g.setFont(LF::font(9.0f, LF::medium, 0.0f));
        g.drawFittedText(kRoutingDescs[v],
                         juce::Rectangle<int>(juce::roundToInt(cell.getX() + 10.0f),
                                              juce::roundToInt(cell.getY() + 114.0f),
                                              juce::roundToInt(cell.getWidth() - 20.0f), 29),
                         juce::Justification::topLeft, 2, 0.85f);
    }
}

void RoutingPickerOverlay::mouseDown(const juce::MouseEvent& e)
{
    const auto closeRect = juce::Rectangle<int>(panel_.getRight() - 34, panel_.getY() + 9, 20, 18);
    if (closeRect.contains(e.getPosition()) || !panel_.contains(e.getPosition())) {
        if (onClose_) onClose_();
        return;
    }
    const int v = cardAt(e.position);
    if (v >= 0 && onPick_) onPick_(v);
}

void RoutingPickerOverlay::mouseMove(const juce::MouseEvent& e)
{
    const int found = cardAt(e.position);
    if (found != hover_) { hover_ = found; repaint(); }
}

void RoutingPickerOverlay::mouseExit(const juce::MouseEvent&)
{
    if (hover_ >= 0) { hover_ = -1; repaint(); }
}

bool RoutingPickerOverlay::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey) { if (onClose_) onClose_(); return true; }
    return false;
}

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
    if (juce::String(spec_.id) == "p170" || juce::String(spec_.id) == "p171"
        || juce::String(spec_.id) == "p172") {
        if (auto* p = context_.state.getParameter("p169")) {
            osc3ModeAttachment_ = std::make_unique<juce::ParameterAttachment>(
                *p, [this](float) { refresh(); });
        }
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

juce::String ParamControl::valueText() const
{
    return formatValue(spec_.id, value_, reverb());
}

void ParamControl::touched()
{
    if (context_.showParam)
        context_.showParam(name(), valueText());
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
    if (id == "p170" || id == "p171" || id == "p172") {
        if (auto* p = context_.state.getParameter("p169")) {
            const int mode = static_cast<int>(std::lround(
                p->convertFrom0to1(p->getValue())));
            if (mode == 0)
                muted = true;
        }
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
    if (spec_.type == ui::Ctl::knobv) {
        const bool lit = hot_ || dragging_;
        g.setColour(LF::colour(lit ? palette().labelHot : palette().label));
        g.setFont(LF::font(small_ ? m::fSmallLabel : m::fLabel, LF::bold, 0.02f));
        g.drawText(lit ? formatValue(spec_.id, value_, reverb()) : label(),
                   juce::Rectangle<int>(4, small_ ? 34 : 48, m::knob, 15),
                   juce::Justification::centred, false);
        g.setColour(LF::colour(palette().value));
        g.setFont(LF::font(9.0f, LF::bold));
        g.drawText(formatValue(spec_.id, value_, reverb()),
                   juce::Rectangle<int>(55, 18, getWidth() - 55, 13),
                   juce::Justification::centred, false);
        return;
    }
    ParamControl::paint(g);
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
    const juce::String id(spec.id);
    if (id == "p130")
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    else
        setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
    steppable_ = id == "p097" || id == "maxVoices" || id == "p130"
              || id == "p131" || id == "p144";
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
    if (juce::String(spec_.id) == "p130") {
        if (context_.showPatternPicker)
            context_.showPatternPicker(spec_.id, this);
        return;
    }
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
            /* tactile buttons: sharp charcoal key; selected = pressed charcoal
             * cap with an accent wireframe (no tinted rectangular fill) */
            if (on) {
                g.setColour(juce::Colour(0xff2c2c2cu));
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
                g.setColour(LF::colour(selectionRingColour()));
                g.drawRect(cell, 1);
                g.setColour(juce::Colours::white);
            } else {
                g.setColour(juce::Colour(0xff292929u));
                g.fillRect(cell);
                g.setColour(juce::Colours::white.withAlpha(0.05f));
                g.fillRect(cell.getX() + 1, cell.getY() + 1,
                           cell.getWidth() - 2, 1);
                g.setColour(LF::colour(palette().buttonLine));
                g.drawRect(cell, 1);
                g.setColour(juce::Colour(0xffbcbcbcu));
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
        g.fillRoundedRectangle(r, 0.0f);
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

WaveDisplayControl::WaveDisplayControl(ControlContext& context, const ui::Control& spec)
    : ParamControl(context, spec, false),
      prev_("Previous", false),
      next_("Next", true)
{
    if (auto* raw = context_.state.getRawParameterValue("p169"))
        mode_ = static_cast<int>(std::lround(raw->load()));
    for (int v = 0; v <= 68; ++v)
        combo_.addItem(wavePickerLabel(v, true), v + 1);
    combo_.setSelectedId(mode_ + 1, juce::dontSendNotification);
    combo_.onChange = [this] {
        if (modeAttachment_)
            modeAttachment_->setValueAsCompleteGesture(static_cast<float>(combo_.getSelectedId() - 1));
    };
    addAndMakeVisible(combo_);
    combo_.setVisible(false);
    prev_.onClick = [this] { stepOsc3(-1); };
    next_.onClick = [this] { stepOsc3(1); };
    addAndMakeVisible(prev_);
    addAndMakeVisible(next_);
    if (auto* p = context_.state.getParameter("p169")) {
        modeAttachment_ = std::make_unique<juce::ParameterAttachment>(
            *p, [this](float v) {
                mode_ = juce::jlimit(0, 68, static_cast<int>(std::lround(v)));
                combo_.setSelectedId(mode_ + 1, juce::dontSendNotification);
                repaint();
            });
    }
    for (const char* id : {"p022", "p023", "p024"}) {
        if (auto* p = context_.state.getParameter(id)) {
            mirrorAttachments_.push_back(std::make_unique<juce::ParameterAttachment>(
                *p, [this](float) { repaint(); }));
        }
    }
}

void WaveDisplayControl::stepOsc3(int delta)
{
    const int next = (mode_ + delta + 69) % 69;
    if (modeAttachment_)
        modeAttachment_->setValueAsCompleteGesture(static_cast<float>(next));
}

void WaveDisplayControl::resized()
{
    combo_.setBounds(2, 4, getWidth() - 4, juce::jmax(10, getHeight() - 10));
}

void WaveDisplayControl::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown() || isStepButtonEvent(e, prev_, next_))
        return;
    if (context_.showWavePicker)
        context_.showWavePicker("p169", this);
}

void WaveDisplayControl::refresh()
{
    ParamControl::refresh();
    repaint();
}

void WaveDisplayControl::drawGraph(juce::Graphics& g)
{
    auto area = juce::Rectangle<float>(2.0f, 2.0f, static_cast<float>(getWidth() - 4), 40.0f);
    if (area.getWidth() < 4.0f || area.getHeight() < 4.0f)
        return;
    g.setColour(LF::colour(palette().well));
    g.fillRoundedRectangle(area, 3.0f);
    g.setColour(LF::colour(palette().wellLine));
    g.drawRoundedRectangle(area.reduced(0.5f), 3.0f, 1.0f);
    if (mode_ == 0) {
        paintOsc3Symbol(g, area.reduced(3.0f), 0, LF::colour(palette().accent));
        return;
    }

    auto sample = wavePickerSamples(mode_, true);
    if (mode_ == 1) {
        int wave = 0, shRaw = 64, pw = 64;
        if (auto* r = context_.state.getRawParameterValue("p024")) wave = static_cast<int>(std::lround(r->load()));
        if (auto* r = context_.state.getRawParameterValue("p022")) shRaw = static_cast<int>(std::lround(r->load()));
        if (auto* r = context_.state.getRawParameterValue("p023")) pw = static_cast<int>(std::lround(r->load()));
        const auto base = wavePickerSamples(wave, false, false);
        const float sh = static_cast<float>(juce::jlimit(0, 127, shRaw));
        const float u = juce::jlimit(0.0f, 1.0f, (sh - 63.5f) / 63.5f);
        const float c = sh >= 64.0f ? 0.75f * u / (1.0f - 0.25f * u) : 0.0f;
        const float a = sh < 64.0f ? sh / 64.0f : 1.0f;
        const float duty = juce::jlimit(0.03f, 0.97f, 0.5f + (static_cast<float>(pw) - 64.0f) / 254.0f);
        auto saw = [](float t) { t = t - std::floor(t); return 1.0f - 2.0f * t; };
        const int n = static_cast<int>(sample.size());
        for (int i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            sample[static_cast<std::size_t>(i)] = sh < 64.0f
                ? (1.0f - a) * base[static_cast<std::size_t>(i)] + a * saw(t)
                : saw(t) - c * saw(t + duty);
        }
    }
    const int n = static_cast<int>(sample.size());
    if (n < 2) return;
    float lo = sample[0], hi = sample[0];
    for (float v : sample) { lo = juce::jmin(lo, v); hi = juce::jmax(hi, v); }
    const float span = juce::jmax(1.0e-4f, hi - lo);
    const float padX = 2.0f, padY = area.getHeight() * 0.18f;
    const float plotH = area.getHeight() - 2.0f * padY;
    auto point = [&](int i) {
        const float x = area.getX() + padX + (area.getWidth() - 2.0f * padX)
                      * static_cast<float>(i) / static_cast<float>(n - 1);
        const float y = area.getY() + padY
                      + plotH * (1.0f - (sample[static_cast<std::size_t>(i)] - lo) / span);
        return juce::Point<float>(x, y);
    };
    juce::Path stroke, fill;
    const float baseY = area.getBottom() - padY * 0.35f;
    stroke.startNewSubPath(point(0));
    fill.startNewSubPath(point(0).x, baseY);
    fill.lineTo(point(0));
    for (int i = 1; i < n; ++i) {
        const auto p = point(i);
        stroke.lineTo(p);
        fill.lineTo(p);
    }
    const auto last = point(n - 1);
    const auto first = point(0);
    stroke.lineTo(last.x, first.y);
    fill.lineTo(last.x, first.y);
    fill.lineTo(last.x, baseY);
    fill.closeSubPath();
    const auto accent = LF::colour(palette().accent);
    g.setGradientFill(juce::ColourGradient(
        accent.withAlpha(0.20f), area.getX(), area.getY(),
        accent.withAlpha(0.0f), area.getX(), area.getBottom(), false));
    g.fillPath(fill);
    g.setColour(accent);
    g.strokePath(stroke, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
}

void WaveDisplayControl::paint(juce::Graphics& g)
{
    drawGraph(g);
    g.setColour(LF::colour(palette().label));
    g.setFont(LF::font(m::fLabel, LF::bold, 0.02f));
    g.drawText("CURVE", juce::Rectangle<int>(0, 48, getWidth(), 15),
               juce::Justification::centred, false);
}

ComboControl::ComboControl(ControlContext& context, const ui::Control& spec, bool bare)
    : ParamControl(context, spec, false),
      bare_(bare),
      waveGraph_(!bare && isWaveDropdownId(spec.id)),
      lfoShape_(!bare && (spec.id == "p068" || spec.id == "p080" || spec.id == "p136"
                          || spec.id == "p110" || spec.id == "p118")),
      distShape_(!bare && (spec.id == "p228" || spec.id == "p049")),
      route_(shimmerRouteOf(patchByteOf(spec.id))),
      prev_("Previous", false),
      next_("Next", true)
{
    if (waveGraph_) {
        const juce::String shapeId = spec.id == "p019" ? "p017" : "p022";
        const juce::String pwId = spec.id == "p019" ? "p018" : "p023";
        if (auto* raw = context_.state.getRawParameterValue(shapeId))
            shape_ = static_cast<int>(std::lround(raw->load()));
        if (auto* raw = context_.state.getRawParameterValue(pwId))
            pw_ = static_cast<int>(std::lround(raw->load()));
        if (auto* p = context_.state.getParameter(shapeId)) {
            shapeAttachment_ = std::make_unique<juce::ParameterAttachment>(
                *p, [this](float v) {
                    shape_ = static_cast<int>(std::lround(v));
                    repaint();
                });
        }
        if (auto* p = context_.state.getParameter(pwId)) {
            pwAttachment_ = std::make_unique<juce::ParameterAttachment>(
                *p, [this](float v) {
                    pw_ = static_cast<int>(std::lround(v));
                    repaint();
                });
        }
    }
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
            routeValue_ = id - 10000;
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
    combo_.setVisible(!waveGraph_);
    const bool osc3Mode = spec.id == "p169";
    if (osc3Mode)
        setMouseCursor(juce::MouseCursor::PointingHandCursor);
    combo_.setInterceptsMouseClicks(!waveGraph_ && !lfoShape_ && !osc3Mode && !distShape_,
                                    !waveGraph_ && !lfoShape_ && !osc3Mode && !distShape_);
    if (bare_)
        combo_.getProperties().set("matrix", true);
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

juce::String ComboControl::valueText() const
{
    if (route_ >= 0 && routeValue_ > 0)
        return routeValue_ == 1 ? juce::String("SHIM AMT") : juce::String("SHIM MOD");
    return ParamControl::valueText();
}

void ComboControl::rebuild()
{
    updating_ = true;
    combo_.clear(juce::dontSendNotification);
    if (spec_.id == "p169") {
        for (int v = 0; v <= 68; ++v)
            combo_.addItem(wavePickerLabel(v, true, false), v + 1);
    } else {
        for (const auto& e : comboEntries(spec_.id, value_, reverb()))
            combo_.addItem(e.text, e.route > 0 ? 10000 + e.route : e.value + 1);
    }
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
    if (waveGraph_) {
        prev_.setBounds(2, 46, 15, 18);
        next_.setBounds(getWidth() - 17, 46, 15, 18);
        combo_.setBounds(2, 4, getWidth() - 4, juce::jmax(10, getHeight() - 26));
        return;
    }
    const bool compact = spec_.id == "p139";
    const int stepW = compact ? 8 : 13;
    if (compact)
        combo_.getProperties().set("compact", true);
    prev_.setBounds(1, 13, stepW, m::comboH);
    next_.setBounds(getWidth() - 1 - stepW, 13, stepW, m::comboH);
    combo_.setBounds(1 + stepW, 13, getWidth() - 2 - 2 * stepW, m::comboH);
}

void ComboControl::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown() || isStepButtonEvent(e, prev_, next_))
        return;
    if (spec_.id == "p169") {
        if (context_.showWavePicker)
            context_.showWavePicker(spec_.id, this);
        return;
    }
    if (distShape_) {
        if (context_.showDistortionPicker)
            context_.showDistortionPicker(spec_.id, this);
        return;
    }
    if (lfoShape_) {
        if (context_.showWavePicker)
            context_.showWavePicker(spec_.id, this);
        return;
    }
    if (waveGraph_) {
        if (context_.showWavePicker)
            context_.showWavePicker(spec_.id, this);
        else
            combo_.showPopup();
    }
}

void ComboControl::drawWaveGraph(juce::Graphics& g)
{
    auto area = juce::Rectangle<float>(2.0f, 2.0f, static_cast<float>(getWidth() - 4), 40.0f);
    if (area.getWidth() < 4.0f || area.getHeight() < 4.0f)
        return;
    g.setColour(LF::colour(palette().well));
    g.fillRoundedRectangle(area, 3.0f);
    g.setColour(LF::colour(palette().wellLine));
    g.drawRoundedRectangle(area.reduced(0.5f), 3.0f, 1.0f);

    const int waveId = value_;
    int shape = shape_;
    int pw = pw_;
    {
        const bool osc1 = spec_.id == "p019";
        if (auto* r = context_.state.getRawParameterValue(osc1 ? "p017" : "p022"))
            shape = static_cast<int>(std::lround(r->load()));
        if (auto* r = context_.state.getRawParameterValue(osc1 ? "p018" : "p023"))
            pw = static_cast<int>(std::lround(r->load()));
    }
    const int n = 64;
    std::array<float, 64> base{};
    if (waveId >= 2 && waveId <= 63) {
        float amp[65], phs[65];
        sy_waves_harm(waveId, amp, phs);
        for (int i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            float v = 0.0f;
            for (int h = 1; h <= 64; ++h)
                v += amp[h] * std::sin(6.283185307179586f * (static_cast<float>(h) * t + phs[h]));
            base[static_cast<std::size_t>(i)] = v;
        }
    } else {
        for (int i = 0; i < n; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(n);
            if (waveId == 0)
                base[static_cast<std::size_t>(i)] = std::sin(6.283185307179586f * t);
            else if (waveId == 1)
                base[static_cast<std::size_t>(i)] = (t < 0.25f ? 4.0f * t : t < 0.75f ? 2.0f - 4.0f * t : 4.0f * t - 4.0f) * 1.23370055f;
            else
                base[static_cast<std::size_t>(i)] = (t < 0.02f ? 1.0f : -1.0f);
        }
    }

    const float sh = static_cast<float>(juce::jlimit(0, 127, shape));
    const float u = juce::jlimit(0.0f, 1.0f, (sh - 63.5f) / 63.5f);
    const float c = sh >= 64.0f ? 0.75f * u / (1.0f - 0.25f * u) : 0.0f;
    const float a = sh < 64.0f ? sh / 64.0f : 1.0f;
    const float duty = juce::jlimit(0.03f, 0.97f, 0.5f + (static_cast<float>(pw) - 64.0f) / 254.0f);
    auto saw = [](float t) {
        t = t - std::floor(t);
        return 1.0f - 2.0f * t;
    };
    std::array<float, 64> sample{};
    for (int i = 0; i < n; ++i) {
        const float t = static_cast<float>(i) / static_cast<float>(n);
        sample[static_cast<std::size_t>(i)] = sh < 64.0f
            ? (1.0f - a) * base[static_cast<std::size_t>(i)] + a * saw(t)
            : saw(t) - c * saw(t + duty);
    }
    float lo = sample[0], hi = sample[0];
    for (float v : sample) {
        lo = juce::jmin(lo, v);
        hi = juce::jmax(hi, v);
    }
    const float span = juce::jmax(1.0e-4f, hi - lo);
    const float padX = 2.0f;
    const float padY = area.getHeight() * 0.18f;
    const float plotH = area.getHeight() - 2.0f * padY;
    auto point = [&](int i) {
        const float x = area.getX() + padX + (area.getWidth() - 2.0f * padX)
                      * static_cast<float>(i) / static_cast<float>(juce::jmax(1, n - 1));
        const float y = area.getY() + padY
                      + plotH * (1.0f - (sample[static_cast<std::size_t>(i)] - lo) / span);
        return juce::Point<float>(x, y);
    };

    juce::Path stroke, fill;
    const float baseY = area.getBottom() - padY * 0.35f;
    stroke.startNewSubPath(point(0));
    fill.startNewSubPath(point(0).x, baseY);
    fill.lineTo(point(0));
    for (int i = 1; i < n; ++i) {
        const auto p = point(i);
        stroke.lineTo(p);
        fill.lineTo(p);
    }
    const auto last = point(n - 1);
    const auto first = point(0);
    stroke.lineTo(last.x, first.y);
    fill.lineTo(last.x, first.y);
    fill.lineTo(last.x, baseY);
    fill.closeSubPath();
    const auto accent = LF::colour(palette().accent);
    g.setGradientFill(juce::ColourGradient(
        accent.withAlpha(0.20f), area.getX(), area.getY(),
        accent.withAlpha(0.0f), area.getX(), area.getBottom(), false));
    g.fillPath(fill);
    g.setColour(accent);
    g.strokePath(stroke, juce::PathStrokeType(1.8f, juce::PathStrokeType::curved,
                                              juce::PathStrokeType::rounded));
}

void ComboControl::paint(juce::Graphics& g)
{
    if (waveGraph_) {
        drawWaveGraph(g);
        auto stepper = juce::Rectangle<float>(2.0f, 46.0f, static_cast<float>(getWidth() - 4), 18.0f);
        g.setColour(LF::colour(palette().well));
        g.fillRoundedRectangle(stepper, 2.0f);
        g.setColour(LF::colour(palette().wellLine));
        g.drawRoundedRectangle(stepper.reduced(0.5f), 2.0f, 1.0f);
        g.setColour(LF::colour(palette().wellText));
        g.setFont(LF::font(8.5f, LF::bold, 0.02f));
        g.drawText(formatValue(spec_.id, value_, false),
                   stepper.withTrimmedLeft(15.0f).withTrimmedRight(15.0f),
                   juce::Justification::centred, false);
        return;
    }
    if (!bare_)
        ParamControl::paint(g);
}

/* ------------------------------------------------------------ FilterSelectorControl */

FilterSelectorControl::FilterSelectorControl(ControlContext& context, const ui::Control& spec)
    : ParamControl(context, spec, false),
      prev_("Previous", false),
      next_("Next", true)
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    prev_.onClick = [this] { step(-1); };
    next_.onClick = [this] { step(1); };
    addAndMakeVisible(prev_);
    addAndMakeVisible(next_);

    auto watch = [this](const char* id) {
        if (auto* p = context_.state.getParameter(id)) {
            watchedAttachments_.push_back(std::make_unique<juce::ParameterAttachment>(
                *p, [this](float) { repaint(); }));
        }
    };
    if (filterIndex() == 1) {
        watch("p040");   /* cutoff 1 */
        watch("p042");   /* resonance 1 */
    } else {
        watch("p041");   /* cutoff 2 */
        watch("p043");   /* resonance 2 */
        watch("p040");   /* cutoff 1 (CUT LINK source) */
        watch("p160");   /* cut link */
        watch("p051");   /* filter 1 mode (analog ladder changes filter 2) */
    }
    start();
}

void FilterSelectorControl::valueChanged()
{
    repaint();
}

void FilterSelectorControl::refresh()
{
    ParamControl::refresh();
    repaint();
}

void FilterSelectorControl::resized()
{
    prev_.setBounds(3, 46, 15, 18);
    next_.setBounds(getWidth() - 3 - 15, 46, 15, 18);
}

void FilterSelectorControl::paint(juce::Graphics& g)
{
    auto rawParam = [this](const char* id, float fallback) {
        if (auto* r = context_.state.getRawParameterValue(id))
            return r->load();
        return fallback;
    };
    FilterResponseParams response;
    if (filterIndex() == 2) {
        response.mode = juce::jlimit(0, 3, value_);
        const float c1 = rawParam("p040", 64.0f);
        const float c2raw = rawParam("p041", 64.0f);
        const bool linked = rawParam("p160", 1.0f) > 0.5f;
        response.cutoff = linked ? c1 + filterLinkOffset(c2raw - 64.0f) : c2raw;
        response.resonance = rawParam("p043", 0.0f);
        const int f1mode = juce::jlimit(0, 7, static_cast<int>(std::lround(rawParam("p051", 0.0f))));
        response.plainSvf = f1mode == 5 || f1mode == 7;
    } else {
        response.mode = juce::jlimit(0, 7, value_);
        response.cutoff = rawParam("p040", 64.0f);
        response.resonance = rawParam("p042", 0.0f);
    }

    const auto scope = juce::Rectangle<float>(3.0f, 2.0f, 90.0f, 40.0f);
    g.setColour(LF::colour(palette().well));
    g.fillRoundedRectangle(scope, 3.0f);
    g.setColour(LF::colour(hot_ ? palette().knobRimHot : palette().wellLine));
    g.drawRoundedRectangle(scope.reduced(0.5f), 3.0f, 1.0f);
    paintFilterResponseCurve(g, scope.reduced(2.5f), response, 1.5f);

    const auto stepRect = juce::Rectangle<float>(3.0f, 46.0f, 90.0f, 18.0f);
    g.setColour(LF::colour(palette().well));
    g.fillRoundedRectangle(stepRect, 2.0f);
    g.setColour(LF::colour(hot_ ? palette().accent : palette().wellLine));
    g.drawRoundedRectangle(stepRect.reduced(0.5f), 2.0f, 1.0f);

    const juce::String dot = juce::String::fromUTF8("\xc2\xb7");
    const juce::String text = "F" + juce::String(filterIndex()) + " " + dot + " "
                            + filterModeLabel(value_);
    const bool compact = text.length() > 9;
    g.setColour(LF::colour(palette().wellText));
    g.setFont(LF::font(compact ? 8.0f : 9.5f, LF::bold, compact ? 0.0f : 0.02f));
    g.drawText(text, juce::Rectangle<float>(18.0f, 46.0f, 60.0f, 18.0f),
               juce::Justification::centred, false);
}

void FilterSelectorControl::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown() || isStepButtonEvent(e, prev_, next_))
        return;
    if (context_.showFilterPicker)
        context_.showFilterPicker(spec_.id, this);
}

void FilterSelectorControl::step(int delta)
{
    const int count = modeCount();
    const int next = (value_ + delta + count) % count;
    if (attachment_)
        attachment_->setValueAsCompleteGesture(static_cast<float>(next));
    touched();
}

/* ------------------------------------------------------------ RoutingFlowControl */

RoutingFlowControl::RoutingFlowControl(ControlContext& context)
    : context_(context)
{
    if (auto* p = context_.state.getParameter("p053")) {
        attachment_ = std::make_unique<juce::ParameterAttachment>(
            *p, [this](float v) {
                routing_ = juce::jlimit(0, 3, static_cast<int>(std::lround(v)));
                repaint();
            });
        attachment_->sendInitialUpdate();
    }
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

RoutingFlowControl::~RoutingFlowControl() = default;

void RoutingFlowControl::paint(juce::Graphics& g)
{
    const auto well = juce::Rectangle<float>(0.0f, 5.0f, static_cast<float>(getWidth()), 39.0f);
    g.setColour(LF::colour(palette().well));
    g.fillRoundedRectangle(well, 3.0f);
    g.setColour(LF::colour(hot_ ? palette().knobRimHot : palette().wellLine));
    g.drawRoundedRectangle(well.reduced(0.5f), 3.0f, 1.0f);
    paintRoutingDiagram(g, well.reduced(4.0f), routing_, false);

    g.setColour(LF::colour(hot_ ? palette().labelHot : palette().label));
    g.setFont(LF::font(m::fLabel, LF::bold, 0.02f));
    g.drawText("FLOW", juce::Rectangle<int>(0, 48, getWidth(), 15),
               juce::Justification::centred, false);
}

void RoutingFlowControl::mouseEnter(const juce::MouseEvent&)
{
    if (!hot_) { hot_ = true; repaint(); }
}

void RoutingFlowControl::mouseExit(const juce::MouseEvent&)
{
    if (hot_) { hot_ = false; repaint(); }
}

void RoutingFlowControl::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isLeftButtonDown() && context_.showRoutingPicker)
        context_.showRoutingPicker();
}

/* ------------------------------------------------------------ EnvelopeCurveControl */

namespace {

struct EnvPt { float x, y; };

const EnvPt kAtkT90[] = {
    {0, 0.f}, {8, 0.45f}, {16, 0.85f}, {32, 5.0f}, {40, 9.8f}, {48, 19.6f}, {56, 39.3f},
    {64, 78.6f}, {72, 157.f}, {80, 314.f}, {88, 629.f}, {96, 1258.f}, {104, 2515.f},
    {112, 5031.f}, {120, 10061.f}, {127, 31800.f}
};
const EnvPt kT60[] = {
    {0, 0.00884f}, {8, 0.037f}, {16, 0.150f}, {24, 0.301f}, {32, 0.524f}, {40, 0.795f},
    {48, 1.20f}, {56, 1.70f}, {64, 2.41f}, {72, 3.41f}, {80, 4.82f}, {88, 6.82f},
    {96, 9.64f}, {104, 14.58f}, {112, 22.08f}, {114, 25.4f}, {116, 29.4f},
    {118, 33.7f}, {120, 38.9f}, {122, 44.5f}, {124, 51.3f}, {126, 58.6f}, {127, 63.0f}
};
const EnvPt kSusDb[] = {
    {8, -29.7f}, {16, -23.4f}, {24, -19.6f}, {32, -16.9f}, {40, -14.6f}, {48, -12.4f},
    {56, -10.9f}, {64, -9.6f}, {72, -8.3f}, {80, -7.1f}, {88, -5.9f}, {96, -4.7f},
    {104, -3.5f}, {112, -2.3f}, {120, -1.1f}, {127, 0.f}
};
const EnvPt kSlopeDn[] = {
    {0, 2000.f}, {8, 169.9f}, {16, 46.4f}, {24, 19.23f}, {32, 8.8f}, {40, 4.06f},
    {48, 1.66f}, {56, 0.51f}
};
const EnvPt kSlopeUp[] = {
    {72, 0.0314f}, {80, 0.0948f}, {88, 0.2324f}, {96, 0.5051f}, {104, 1.109f},
    {112, 2.664f}, {120, 40.f}, {127, 100.f}
};

template <std::size_t N>
float envInterp(const EnvPt (&pts)[N], float x)
{
    x = juce::jlimit(pts[0].x, pts[N - 1].x, x);
    for (std::size_t i = 0; i + 1 < N; ++i) {
        if (x <= pts[i + 1].x) {
            const float t = (x - pts[i].x) / (pts[i + 1].x - pts[i].x);
            return pts[i].y + t * (pts[i + 1].y - pts[i].y);
        }
    }
    return pts[N - 1].y;
}

float envelopeAttackSeconds(bool amp, float raw)
{
    const float a = juce::jlimit(0.0f, 127.0f, raw);
    if (a <= 0.0f)
        return 0.0f;
    if (amp)
        return envInterp(kAtkT90, a) * 0.001f / 0.9f;
    if (a < 16.0f)
        return a / 16.0f * 0.0438f;
    return 0.70f * std::exp2((a - 64.0f) / 16.0f);
}

float envelopeSustainDb(float raw)
{
    const float s = juce::jlimit(0.0f, 127.0f, raw);
    if (s <= 0.0f)
        return -60.0f;
    if (s < 8.0f)
        return -29.7f;
    return envInterp(kSusDb, s);
}

struct EnvelopeGeometry {
    juce::Path stroke, fill;
    float x0 = 0.0f, x1 = 0.0f, xAEnd = 0.0f, xDEnd = 0.0f, xSEnd = 0.0f;
    float topY = 0.0f, baseY = 0.0f;
    float yS = 0.0f, ySEnd = 0.0f;
    float sMidX = 0.0f, sMidY = 0.0f, rMidX = 0.0f, rMidY = 0.0f;
};

EnvelopeGeometry buildEnvelopeGeometry(bool amp, float aRaw, float dRaw, float sRaw,
                                       float slRaw, float rRaw, juce::Rectangle<float> area)
{
    EnvelopeGeometry geom;
    const float aSec = envelopeAttackSeconds(amp, aRaw);
    const float dSec = envInterp(kT60, juce::jlimit(0.0f, 127.0f, dRaw));
    const float rSec = envInterp(kT60, juce::jlimit(0.0f, 127.0f, rRaw));
    const float sDb = envelopeSustainDb(sRaw);
    const float sLev = sDb <= -60.0f ? 0.0f : std::pow(10.0f, sDb / 20.0f);

    auto logW = [](float sec) {
        return juce::jmax(0.22f, std::log10(1.0f + sec / 0.004f));
    };
    const float la = logW(aSec), ld = logW(dSec), lr = logW(rSec);
    const float totalLog = la + ld + lr;
    const float usable = 0.78f;
    const float wA = usable * la / totalLog;
    const float wD = usable * ld / totalLog;
    const float wR = usable * lr / totalLog;
    const float wS = 1.0f - usable;
    const float usableW = area.getWidth();

    const float x0 = area.getX();
    const float xAEnd = x0 + wA * usableW;
    const float xDEnd = xAEnd + wD * usableW;
    const float xSEnd = xDEnd + wS * usableW;
    const float x1 = area.getRight();
    const float bottom = area.getBottom();
    const float top = area.getY();
    const float h = bottom - top;
    auto yOf = [&](float lev) { return bottom - juce::jlimit(0.0f, 1.0f, lev) * h; };

    /* sustain slope law (straight in dB falling, straight in amplitude rising) */
    const float sl = juce::jlimit(0.0f, 127.0f, slRaw);
    const float susDisplaySec = 1.5f;
    bool fall = false, rise = false;
    float sEndLev = sLev;
    if (sl < 63.5f || sl > 64.5f) {
        if (sl < 64.0f) {
            fall = true;
            const float rateDb = sl >= 56.0f ? -0.51f * (64.0f - sl) / 8.0f
                                              : -envInterp(kSlopeDn, sl);
            const float endDb = sDb + rateDb * susDisplaySec;
            sEndLev = endDb <= -60.0f ? 0.0f : std::pow(10.0f, endDb / 20.0f);
        } else {
            rise = true;
            const float rateAmp = sl <= 72.0f ? 0.0314f * (sl - 64.0f) / 8.0f
                                              : envInterp(kSlopeUp, sl);
            sEndLev = juce::jmin(0.992f, sLev + rateAmp * susDisplaySec);
        }
    }

    juce::Path stroke, fill;
    auto addPoint = [&](float x, float y, bool first) {
        if (first) {
            stroke.startNewSubPath(x, y);
            fill.startNewSubPath(x, bottom);
            fill.lineTo(x, y);
        } else {
            stroke.lineTo(x, y);
            fill.lineTo(x, y);
        }
    };
    addPoint(x0, bottom, true);
    if (aSec > 0.0f) {
        for (int i = 1; i <= 10; ++i) {
            const float t = static_cast<float>(i) / 10.0f;
            addPoint(x0 + (xAEnd - x0) * t, bottom + (top - bottom) * t, false);
        }
    } else {
        addPoint(xAEnd, top, false);
    }
    for (int i = 1; i <= 18; ++i) {
        const float t = static_cast<float>(i) / 18.0f;
        const float db = sDb * t;
        addPoint(xAEnd + (xDEnd - xAEnd) * t, yOf(std::pow(10.0f, db / 20.0f)), false);
    }
    for (int i = 1; i <= 10; ++i) {
        const float t = static_cast<float>(i) / 10.0f;
        float lev;
        if (fall) {
            const float rateDb = sl >= 56.0f ? -0.51f * (64.0f - sl) / 8.0f
                                             : -envInterp(kSlopeDn, sl);
            const float db = sDb + rateDb * susDisplaySec * t;
            lev = db <= -60.0f ? 0.0f : std::pow(10.0f, db / 20.0f);
        } else if (rise) {
            const float rateAmp = sl <= 72.0f ? 0.0314f * (sl - 64.0f) / 8.0f
                                              : envInterp(kSlopeUp, sl);
            lev = juce::jmin(0.992f, sLev + rateAmp * susDisplaySec * t);
        } else {
            lev = sLev;
        }
        addPoint(xDEnd + (xSEnd - xDEnd) * t, yOf(lev), false);
    }
    for (int i = 1; i <= 16; ++i) {
        const float t = static_cast<float>(i) / 16.0f;
        const float lev = sEndLev * std::pow(10.0f, -60.0f * t / 20.0f);
        addPoint(xSEnd + (x1 - xSEnd) * t, yOf(lev), false);
    }
    fill.lineTo(x1, bottom);
    fill.closeSubPath();

    geom.stroke = stroke;
    geom.fill = fill;
    geom.x0 = x0; geom.x1 = x1;
    geom.xAEnd = xAEnd; geom.xDEnd = xDEnd; geom.xSEnd = xSEnd;
    geom.topY = top; geom.baseY = bottom;
    geom.yS = yOf(sLev);
    geom.ySEnd = yOf(sEndLev);
    geom.sMidX = xDEnd + (xSEnd - xDEnd) * 0.5f;
    geom.sMidY = yOf((sLev + sEndLev) * 0.5f);
    geom.rMidX = xSEnd + (x1 - xSEnd) * 0.5f;
    geom.rMidY = yOf(sEndLev * std::pow(10.0f, -30.0f / 20.0f));
    return geom;
}

void paintEnvelopeGeometry(juce::Graphics& g, juce::Rectangle<float> area,
                           const EnvelopeGeometry& geom)
{
    const auto accent = LF::colour(palette().accent);
    g.setGradientFill(juce::ColourGradient(accent.withAlpha(0.22f), area.getX(), area.getY(),
                                           accent.withAlpha(0.02f), area.getX(), area.getBottom(), false));
    g.fillPath(geom.fill);
    g.setColour(accent);
    g.strokePath(geom.stroke, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved,
                                                   juce::PathStrokeType::rounded));
}

void paintEnvelopeCurve(juce::Graphics& g, juce::Rectangle<float> area, bool amp,
                        float aRaw, float dRaw, float sRaw, float slRaw, float rRaw)
{
    if (area.getWidth() < 8.0f || area.getHeight() < 6.0f)
        return;
    paintEnvelopeGeometry(g, area, buildEnvelopeGeometry(amp, aRaw, dRaw, sRaw, slRaw, rRaw, area));
}

juce::String formatEnvelopeValue(int which, int param, int value)
{
    const bool amp = which == 2;
    auto fmtSeconds = [](float sec) {
        if (sec < 0.01f)
            return juce::String(sec * 1000.0f, 1) + " ms";
        if (sec < 1.0f)
            return juce::String(juce::roundToInt(sec * 1000.0f)) + " ms";
        return juce::String(sec, 2) + " s";
    };
    switch (param) {
    case 0: return fmtSeconds(envelopeAttackSeconds(amp, static_cast<float>(value)));
    case 1: return fmtSeconds(envInterp(kT60, static_cast<float>(value)));
    case 2:
        if (value <= 0) return "SILENT";
        return juce::String(envelopeSustainDb(static_cast<float>(value)), 1) + " dB";
    case 3: {
        const int d = value - 64;
        return (d > 0 ? "+" : "") + juce::String(d);
    }
    default: return fmtSeconds(envInterp(kT60, static_cast<float>(value)));
    }
}

} // namespace

EnvelopeCurveControl::EnvelopeCurveControl(ControlContext& context, int attackByte)
    : context_(context), attackByte_(attackByte)
{
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    for (int i = 0; i < 5; ++i) {
        const juce::String id = "p" + juce::String(attackByte_ + i).paddedLeft('0', 3);
        if (auto* p = context_.state.getParameter(id)) {
            watchedAttachments_.push_back(std::make_unique<juce::ParameterAttachment>(
                *p, [this](float) { repaint(); }));
        }
    }
}

EnvelopeCurveControl::~EnvelopeCurveControl() = default;

void EnvelopeCurveControl::paint(juce::Graphics& g)
{
    auto raw = [this](int offset, float fallback) {
        const juce::String id = "p" + juce::String(attackByte_ + offset).paddedLeft('0', 3);
        if (auto* r = context_.state.getRawParameterValue(id))
            return r->load();
        return fallback;
    };
    const float a = raw(0, 0.0f), d = raw(1, 46.0f), s = raw(2, 0.0f);
    const float sl = raw(3, 64.0f), r = raw(4, 0.0f);
    const bool amp = attackByte_ == 59;

    const auto well = juce::Rectangle<float>(0.0f, 2.0f, static_cast<float>(getWidth()), 40.0f);
    g.setColour(LF::colour(palette().well));
    g.fillRoundedRectangle(well, 3.0f);
    g.setColour(LF::colour(hot_ ? palette().knobRimHot : palette().wellLine));
    g.drawRoundedRectangle(well.reduced(0.5f), 3.0f, 1.0f);
    paintEnvelopeCurve(g, well.reduced(4.0f, 3.0f), amp, a, d, s, sl, r);

    g.setColour(LF::colour(palette().label));
    g.setFont(LF::font(m::fLabel, LF::bold, 0.02f));
    g.drawText("CURVE", juce::Rectangle<int>(0, 48, getWidth(), 15),
               juce::Justification::centred, false);
}

void EnvelopeCurveControl::mouseEnter(const juce::MouseEvent&)
{
    if (!hot_) { hot_ = true; repaint(); }
}

void EnvelopeCurveControl::mouseExit(const juce::MouseEvent&)
{
    if (hot_) { hot_ = false; repaint(); }
}

void EnvelopeCurveControl::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown())
        return;
    if (context_.showEnvelopeEditor)
        context_.showEnvelopeEditor(attackByte_ == 59 ? 2 : 1, this);
}

/* ------------------------------------------------------------ EnvelopeEditorOverlay */

EnvelopeEditorOverlay::EnvelopeEditorOverlay(int which, std::array<int, 5> values,
                                             std::function<void(int, int, int)> onValue,
                                             std::function<void(int)> onSwitch,
                                             std::function<void()> onClose)
    : which_(which), vals_(values), onValue_(std::move(onValue)),
      onSwitch_(std::move(onSwitch)), onClose_(std::move(onClose))
{
    setWantsKeyboardFocus(true);
    setMouseClickGrabsKeyboardFocus(true);
}

juce::Rectangle<float> EnvelopeEditorOverlay::graphArea() const
{
    return { static_cast<float>(panel_.getX() + 16), static_cast<float>(panel_.getY() + 54),
             static_cast<float>(panel_.getWidth() - 32), 190.0f };
}

juce::Rectangle<int> EnvelopeEditorOverlay::tabRect(int which) const
{
    const int index = which == 2 ? 1 : 0;
    return { panel_.getX() + 170 + index * 116, panel_.getY() + 10, 110, 20 };
}

void EnvelopeEditorOverlay::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.70f));
    panel_ = juce::Rectangle<int>(640, 314)
                 .withCentre(getLocalBounds().getCentre())
                 .constrainedWithin(getLocalBounds().reduced(16));
    const auto t = modalTheme();
    paintModalPanel(g, panel_, t, true);
    paintModalHeading(g, panel_, "ENVELOPE EDITOR", t, 60);

    for (int which = 1; which <= 2; ++which) {
        const auto tab = tabRect(which);
        const bool on = which == which_;
        g.setColour(LF::colour(on ? t.cardTop : t.well));
        g.fillRoundedRectangle(tab.toFloat(), 2.0f);
        g.setColour(LF::colour(on ? selectionRingColour() : t.cardBorder));
        g.drawRoundedRectangle(tab.toFloat().reduced(0.5f), 2.0f, 1.0f);
        g.setColour(LF::colour(on ? palette().title : palette().label));
        g.setFont(LF::font(9.5f, LF::bold, 0.02f));
        g.drawText(which == 1 ? "FILTER ENVELOPE" : "AMP ENVELOPE", tab,
                   juce::Justification::centred, false);
    }

    const auto closeRect = juce::Rectangle<float>(static_cast<float>(panel_.getRight() - 34),
                                                  static_cast<float>(panel_.getY() + 9), 20.0f, 18.0f);
    g.setColour(t.cardTop);
    g.fillRect(closeRect);
    g.setColour(t.cardBorder);
    g.drawRect(closeRect, 1.0f);
    g.setColour(LF::colour(palette().title));
    const auto cc = closeRect.getCentre();
    g.drawLine(cc.x - 3.5f, cc.y - 3.5f, cc.x + 3.5f, cc.y + 3.5f, 1.5f);
    g.drawLine(cc.x - 3.5f, cc.y + 3.5f, cc.x + 3.5f, cc.y - 3.5f, 1.5f);

    const auto graph = graphArea();
    g.setColour(LF::colour(t.well));
    g.fillRoundedRectangle(graph, 2.0f);
    g.setColour(LF::colour(t.wellBorder));
    g.drawRoundedRectangle(graph.reduced(0.5f), 2.0f, 1.0f);

    const auto plot = graph.reduced(2.0f);
    const bool amp = which_ == 2;
    const auto geom = buildEnvelopeGeometry(amp, static_cast<float>(vals_[0]),
                                            static_cast<float>(vals_[1]),
                                            static_cast<float>(vals_[2]),
                                            static_cast<float>(vals_[3]),
                                            static_cast<float>(vals_[4]), plot);
    paintEnvelopeGeometry(g, plot, geom);

    const juce::Point<float> handles[5] = {
        { geom.xAEnd, geom.topY }, { geom.xDEnd, geom.yS }, { geom.sMidX, geom.sMidY },
        { geom.xSEnd, geom.ySEnd }, { geom.rMidX, geom.rMidY }
    };
    const char* labels[5] = { "A", "D", "S", "SL", "R" };
    for (int i = 0; i < 5; ++i) {
        g.setColour(LF::colour(t.well));
        g.fillEllipse(handles[i].x - 5.0f, handles[i].y - 5.0f, 10.0f, 10.0f);
        g.setColour(LF::colour(i == activeHandle_ ? palette().title : palette().accent));
        g.drawEllipse(handles[i].x - 5.0f, handles[i].y - 5.0f, 10.0f, 10.0f, 2.0f);
        g.setFont(LF::font(8.0f, LF::bold, 0.02f));
        g.setColour(LF::colour(palette().hint));
        g.drawText(labels[i], juce::Rectangle<float>(handles[i].x + 6.0f, handles[i].y - 8.0f, 16.0f, 10.0f),
                   juce::Justification::centredLeft, false);
    }

    const int chipY = juce::roundToInt(graph.getBottom() + 10.0f);
    const int chipW = (608 - 4 * 7) / 5;
    const char* names[5] = { "ATTACK", "DECAY", "SUSTAIN", "SLOPE", "RELEASE" };
    for (int p = 0; p < 5; ++p) {
        const juce::Rectangle<int> chip(panel_.getX() + 16 + p * (chipW + 7), chipY, chipW, 40);
        g.setColour(LF::colour(t.cardTop));
        g.fillRoundedRectangle(chip.toFloat(), 2.0f);
        g.setColour(LF::colour(t.cardBorder));
        g.drawRoundedRectangle(chip.toFloat().reduced(0.5f), 2.0f, 1.0f);
        g.setColour(LF::colour(palette().hint));
        g.setFont(LF::font(8.0f, LF::bold, 0.06f));
        g.drawText(names[p], juce::Rectangle<int>(chip.getX() + 8, chip.getY() + 5, chip.getWidth() - 16, 11),
                   juce::Justification::centredLeft, false);
        g.setColour(LF::colour(palette().title));
        g.setFont(LF::font(10.5f, LF::bold, 0.01f));
        g.drawText(formatEnvelopeValue(which_, p, vals_[p]),
                   juce::Rectangle<int>(chip.getX() + 8, chip.getY() + 18, chip.getWidth() - 16, 14),
                   juce::Justification::centredLeft, false);
    }
}

void EnvelopeEditorOverlay::mouseDown(const juce::MouseEvent& e)
{
    if (!e.mods.isLeftButtonDown())
        return;
    const auto pos = e.position;
    const auto closeRect = juce::Rectangle<int>(panel_.getRight() - 34, panel_.getY() + 9, 20, 18);
    if (closeRect.contains(e.getPosition()) || !panel_.contains(e.getPosition())) {
        if (onClose_) onClose_();
        return;
    }
    for (int which = 1; which <= 2; ++which) {
        if (tabRect(which).contains(e.getPosition())) {
            if (which != which_ && onSwitch_) onSwitch_(which);
            return;
        }
    }
    if (!graphArea().contains(pos))
        return;
    const auto plot = graphArea().reduced(2.0f);
    const auto geom = buildEnvelopeGeometry(which_ == 2, static_cast<float>(vals_[0]),
                                            static_cast<float>(vals_[1]),
                                            static_cast<float>(vals_[2]),
                                            static_cast<float>(vals_[3]),
                                            static_cast<float>(vals_[4]), plot);
    const juce::Point<float> handles[5] = {
        { geom.xAEnd, geom.topY }, { geom.xDEnd, geom.yS }, { geom.sMidX, geom.sMidY },
        { geom.xSEnd, geom.ySEnd }, { geom.rMidX, geom.rMidY }
    };
    int best = -1;
    float bestDist = 14.0f;
    for (int i = 0; i < 5; ++i) {
        const float d = handles[i].getDistanceFrom(pos);
        if (d < bestDist) { bestDist = d; best = i; }
    }
    if (best >= 0) {
        activeHandle_ = best;
        updateHandle(pos);
        repaint();
    }
}

void EnvelopeEditorOverlay::updateHandle(juce::Point<float> pos)
{
    if (activeHandle_ < 0)
        return;
    const auto plot = graphArea().reduced(2.0f);
    int best = vals_[static_cast<std::size_t>(activeHandle_)];
    float bestDist = 1.0e9f;
    for (int v = 0; v <= 127; ++v) {
        auto trial = vals_;
        trial[static_cast<std::size_t>(activeHandle_)] = v;
        const auto geom = buildEnvelopeGeometry(which_ == 2, static_cast<float>(trial[0]),
                                                static_cast<float>(trial[1]),
                                                static_cast<float>(trial[2]),
                                                static_cast<float>(trial[3]),
                                                static_cast<float>(trial[4]), plot);
        juce::Point<float> p;
        switch (activeHandle_) {
        case 0: p = { geom.xAEnd, geom.topY }; break;
        case 1: p = { geom.xDEnd, geom.yS }; break;
        case 2: p = { geom.sMidX, geom.sMidY }; break;
        case 3: p = { geom.xSEnd, geom.ySEnd }; break;
        default: p = { geom.rMidX, geom.rMidY }; break;
        }
        const float d = (activeHandle_ == 2 || activeHandle_ == 3) ? std::abs(p.y - pos.y)
                                                                   : std::abs(p.x - pos.x);
        if (d < bestDist) { bestDist = d; best = v; }
    }
    if (vals_[static_cast<std::size_t>(activeHandle_)] != best) {
        vals_[static_cast<std::size_t>(activeHandle_)] = best;
        if (onValue_)
            onValue_(which_, activeHandle_, best);
        repaint();
    }
}

void EnvelopeEditorOverlay::mouseDrag(const juce::MouseEvent& e)
{
    if (activeHandle_ >= 0)
        updateHandle(e.position);
}

void EnvelopeEditorOverlay::mouseUp(const juce::MouseEvent&)
{
    activeHandle_ = -1;
    repaint();
}

bool EnvelopeEditorOverlay::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey) {
        if (onClose_) onClose_();
        return true;
    }
    return false;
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

    delay_ = std::make_unique<LfoShapeControl>(context, delaySpec_);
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
    const int baseW = juce::jmax(0, getWidth() - valueWidth_ - 6);
    const int extra = juce::roundToInt(baseW * 0.25);
    const int maxW = juce::jmax(0, getWidth() - valueWidth_ - 2);
    const int w = juce::jmin(maxW, baseW + extra);
    const int delta = juce::roundToInt(w * 0.05);
    slider_.setPaintingIsUnclipped(true);
    slider_.setBounds(-delta, 0, w + 2 * delta, getHeight());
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
    if (id == "p051" || id == "p052")
        return std::make_unique<FilterSelectorControl>(context, spec);
    if (id == "osc3wave")
        return std::make_unique<WaveDisplayControl>(context, spec);
    if (id == "p068" || id == "p080" || id == "p136" || id == "p110" || id == "p118")
        return std::make_unique<LfoShapeControl>(context, spec);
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
