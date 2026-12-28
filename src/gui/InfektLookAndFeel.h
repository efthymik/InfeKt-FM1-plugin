/* SPDX-License-Identifier: AGPL-3.0-only */
/* The editor's look: flat fills, 1 px outlines, arcs and Manrope, using the
 * active built-in palette (Theme.h). */
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <BinaryData.h>

#include <cmath>

#include "Theme.h"
#include "ui_layout.h"

namespace infekt::gui {

class InfektLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    enum Weight { regular, medium, bold };

    /* pointHeight is the em size (CSS px at 100 %); tracking is extra space
     * between letters, in em */
    static juce::Font font(float pointHeight, Weight weight = bold, float tracking = 0.0f)
    {
        static const auto regularFace = juce::Typeface::createSystemTypefaceFor(
            BinaryData::Manrope400Regular_ttf, BinaryData::Manrope400Regular_ttfSize);
        static const auto mediumFace = juce::Typeface::createSystemTypefaceFor(
            BinaryData::Manrope500Medium_ttf, BinaryData::Manrope500Medium_ttfSize);
        static const auto boldFace = juce::Typeface::createSystemTypefaceFor(
            BinaryData::Manrope700Bold_ttf, BinaryData::Manrope700Bold_ttfSize);
        const auto& face = weight == bold ? boldFace : weight == medium ? mediumFace : regularFace;
        /* (JUCE's kerning factor is a share of the font height: ascent +
         * descent, 1.366 em for Manrope) */
        return juce::Font(juce::FontOptions(face)
                              .withPointHeight(pointHeight)
                              .withKerningFactor(tracking / 1.366f));
    }

    /* (kept for the patch browser: a JUCE height) */
    static juce::Font typefaceFont(float height, bool isBold = false)
    {
        return font(height / 1.366f, isBold ? bold : medium);
    }

    static juce::Colour colour(juce::uint32 argb) { return juce::Colour(argb); }
    static juce::Colour colour(const juce::Colour& value) { return value; }

    explicit InfektLookAndFeel(const Appearance& appearance = activeAppearance())
        : appearance_(appearance)
    {
        applyAppearance();
    }

    const Appearance& appearance() const { return appearance_; }

    void setAppearance(const Appearance& appearance)
    {
        appearance_ = appearance;
        applyAppearance();
    }

private:
    void applyAppearance()
    {
        const auto& p = appearance_.palette;
        setColour(juce::ResizableWindow::backgroundColourId, p.bg);
        setColour(juce::DocumentWindow::backgroundColourId, p.bg);
        setColour(juce::Label::textColourId, p.title);
        setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::TextButton::buttonColourId, p.button);
        setColour(juce::TextButton::buttonOnColourId, p.accent);
        setColour(juce::TextButton::textColourOffId, p.buttonText);
        setColour(juce::TextButton::textColourOnId, p.tabOnText);
        setColour(juce::ComboBox::backgroundColourId, p.well);
        setColour(juce::ComboBox::textColourId, p.wellText);
        setColour(juce::ComboBox::outlineColourId, p.wellLine);
        setColour(juce::ComboBox::arrowColourId, p.arrow);
        setColour(juce::PopupMenu::backgroundColourId, p.panelHead);
        setColour(juce::PopupMenu::textColourId, p.title);
        setColour(juce::PopupMenu::headerTextColourId, p.hint);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, p.accent);
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour(juce::TextEditor::backgroundColourId, p.well);
        setColour(juce::TextEditor::textColourId, p.wellText);
        setColour(juce::TextEditor::outlineColourId, p.wellLine);
        setColour(juce::TextEditor::focusedOutlineColourId, p.accent);
        setColour(juce::TextEditor::highlightColourId, p.accent.withAlpha(0.35f));
        setColour(juce::CaretComponent::caretColourId, p.title);
        setColour(juce::Slider::thumbColourId, p.pointer);
        setColour(juce::Slider::rotarySliderFillColourId, p.accent);
        setColour(juce::Slider::rotarySliderOutlineColourId, p.track);
        setColour(juce::ScrollBar::thumbColourId, p.wellLine);
        setColour(juce::ScrollBar::trackColourId, p.well);
        setColour(juce::ListBox::backgroundColourId, p.panel);
        setColour(juce::ListBox::outlineColourId, p.panelLine);
        setColour(juce::ListBox::textColourId, p.title);
        setColour(juce::TooltipWindow::backgroundColourId, p.panelHead);
        setColour(juce::TooltipWindow::textColourId, p.title);
        setColour(juce::TooltipWindow::outlineColourId, p.panelLine);
        setColour(juce::AlertWindow::backgroundColourId, p.panel);
        setColour(juce::AlertWindow::textColourId, p.title);
        setColour(juce::AlertWindow::outlineColourId, p.panelLine);
    }

public:
    juce::Font getLabelFont(juce::Label&) override { return font(ui::metrics::fInfo, medium); }
    juce::Font getComboBoxFont(juce::ComboBox& box) override
    {
        return static_cast<bool>(box.getProperties()["compact"])
            ? font(8.0f, bold) : font(ui::metrics::fCombo);
    }
    juce::Font getPopupMenuFont() override { return font(12.5f, medium); }

    /* Quiet popup surface: slightly darker than the surrounding chrome, with a
     * faint wireframe outline instead of the stock white border. */
    void drawPopupMenuBackground(juce::Graphics& g, int width, int height) override
    {
        const bool tactile = isTactileSkin();
        const auto bg = palette().panelHead.darker(tactile ? 0.10f : 0.14f);
        g.fillAll(colour(bg));
        g.setColour(colour(palette().wellLine.withAlpha(tactile ? 0.55f : 0.35f)));
        g.drawRect(0, 0, width, height, 1);
    }

    /* Compact list rows in a single column, so long lists such as the
     * waveform selectors stay a scrollable selector instead of covering the
     * editor with multiple columns. */
    juce::PopupMenu::Options getOptionsForComboBoxPopupMenu(juce::ComboBox& box,
                                                            juce::Label&) override
    {
        const int items = box.getNumItems();
        return juce::PopupMenu::Options()
            .withTargetComponent(&box)
            .withItemThatMustBeVisible(box.getSelectedId())
            .withInitiallySelectedItem(box.getSelectedId())
            .withMinimumWidth(box.getWidth())
            .withMaximumNumColumns(items > 80 ? 5 : items > 30 ? 4 : 3)
            .withStandardItemHeight(items > 80 ? 18 : 20);
    }
    juce::Font getTextButtonFont(juce::TextButton& b, int) override
    {
        if (b.getProperties()["tab"])
            return font(ui::metrics::fTab, bold, 0.08f);
        return font(ui::metrics::fButton, bold, 0.04f);
    }

    /* A knob in the slider's square: the dark track arc, the value arc (from
     * the centre when the slider's "bipolar" property is set), the body, its
     * rim (lighter under the mouse, or with the "hot" property) and the
     * pointer. */
    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float pos, float startAngle, float endAngle,
                          juce::Slider& slider) override
    {
        if (tactile()) {
            drawTactileRotary(g, x, y, width, height, pos, startAngle, endAngle, slider);
            return;
        }
        const float size = static_cast<float>(juce::jmin(width, height));
        const juce::Point<float> c(static_cast<float>(x) + static_cast<float>(width) * 0.5f,
                                   static_cast<float>(y) + static_cast<float>(height) * 0.5f);
        const float r = size * 0.425f, stroke = size * 0.07f;
        const juce::PathStrokeType arcStroke(stroke, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded);

        juce::Path trackPath;
        trackPath.addCentredArc(c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
        g.setColour(colour(palette().track));
        g.strokePath(trackPath, arcStroke);

        const float angle = startAngle + pos * (endAngle - startAngle);
        float from = startAngle;
        if (static_cast<bool>(slider.getProperties()["bipolar"])) {
            const double lo = slider.getMinimum(), hi = slider.getMaximum();
            const float mid = hi > lo ? static_cast<float>((64.0 - lo) / (hi - lo)) : 0.5f;
            from = startAngle + mid * (endAngle - startAngle);
        }
        if (std::abs(angle - from) > 0.01f) {
            juce::Path valuePath;
            valuePath.addCentredArc(c.x, c.y, r, r, 0.0f, juce::jmin(from, angle),
                                    juce::jmax(from, angle), true);
            g.setColour(colour(palette().accent));
            g.strokePath(valuePath, arcStroke);
        }

        if (static_cast<bool>(slider.getProperties()["bipolar"])) {
            /* a quiet centre detent */
            g.setColour(colour(palette().knobRim));
            g.drawLine(c.x, c.y - size * 0.365f, c.x, c.y - size * 0.305f, 1.5f);
        }

        const float body = size * 0.3f;
        g.setColour(colour(palette().knob));
        g.fillEllipse(c.x - body, c.y - body, body * 2.0f, body * 2.0f);
        const bool hot = slider.isMouseOverOrDragging()
                      || static_cast<bool>(slider.getProperties()["hot"]);
        g.setColour(colour(hot ? palette().knobRimHot : palette().knobRim));
        g.drawEllipse(c.x - body, c.y - body, body * 2.0f, body * 2.0f, 1.0f);

        const float r0 = size * 0.09f, r1 = size * 0.26f;
        g.setColour(colour(palette().pointer));
        g.drawLine(c.x + std::sin(angle) * r0, c.y - std::cos(angle) * r0,
                   c.x + std::sin(angle) * r1, c.y - std::cos(angle) * r1,
                   juce::jmax(1.6f, size * 0.055f));
    }

    /* The matrix amount: a track, the fill from the centre (64), the centre
     * tick and a small handle. */
    void drawLinearSlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float, float, juce::Slider::SliderStyle,
                          juce::Slider& slider) override
    {
        if (tactile()) {
            drawTactileLinear(g, x, y, width, height, sliderPos, slider);
            return;
        }
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height));
        const float cy = bounds.getCentreY();
        const auto trackRect = juce::Rectangle<float>(bounds.getX(), cy - 2.0f, bounds.getWidth(), 4.0f);
        g.setColour(colour(palette().track));
        g.fillRoundedRectangle(trackRect, 2.0f);
        g.setColour(colour(palette().wellLine));
        g.drawRoundedRectangle(trackRect.reduced(0.5f), 2.0f, 1.0f);

        const double lo = slider.getMinimum(), hi = slider.getMaximum();
        const float zero = bounds.getX() + bounds.getWidth()
                         * static_cast<float>(hi > lo ? (64.0 - lo) / (hi - lo) : 0.5);
        g.setColour(colour(palette().accent));
        g.fillRect(juce::Rectangle<float>(juce::jmin(zero, sliderPos), cy - 2.0f,
                                          std::abs(sliderPos - zero), 4.0f));
        g.setColour(colour(palette().knobRim));
        g.fillRect(juce::Rectangle<float>(zero, cy - 6.0f, 1.0f, 12.0f));

        const auto handle = juce::Rectangle<float>(10.0f, 12.0f).withCentre({sliderPos, cy});
        g.setColour(juce::Colour(0xffe5e5e5u));
        g.fillRoundedRectangle(handle, 2.0f);
        g.setColour(colour(slider.isMouseOverOrDragging() ? palette().knobRimHot : palette().knobRim));
        g.drawRoundedRectangle(handle.reduced(0.5f), 2.0f, 1.0f);
    }

    /* Buttons: header buttons ("primary": an accent outline), the page tabs
     * (flat segments on the chrome plate) and the LCD's arrows. */
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&,
                              bool highlighted, bool down) override
    {
        if (static_cast<bool>(b.getProperties()["closeX"])) {
            auto r = b.getLocalBounds().toFloat().reduced(0.5f);
            g.setColour(colour(highlighted ? palette().buttonHot : palette().button));
            g.fillRect(r);
            g.setColour(colour(palette().wellLine));
            g.drawRect(r, 1.0f);
            const auto c = r.getCentre();
            g.setColour(colour(palette().title));
            g.drawLine(c.x - 4.5f, c.y - 4.5f, c.x + 4.5f, c.y + 4.5f, 1.6f);
            g.drawLine(c.x - 4.5f, c.y + 4.5f, c.x + 4.5f, c.y - 4.5f, 1.6f);
            return;
        }
        if (static_cast<bool>(b.getProperties()["wireTab"])) {
            auto r = b.getLocalBounds().toFloat().reduced(0.5f);
            g.setColour(colour(b.getToggleState() ? selectionRingColour() : palette().panelLine));
            g.drawRect(r, 1.0f);
            return;
        }
        if (static_cast<bool>(b.getProperties()["nav"])) {
            if (highlighted || down) {
                auto r = b.getLocalBounds().toFloat().reduced(2.0f);
                g.setColour(juce::Colours::white.withAlpha(down ? 0.08f : 0.05f));
                g.fillRoundedRectangle(r, 0.0f);
            }
            return;
        }
        if (static_cast<bool>(b.getProperties()["flat"])) {
            auto r = b.getLocalBounds().toFloat().reduced(0.5f);
            const bool toggled = b.getToggleState();
            g.setColour(colour(toggled ? palette().tabOn : palette().button)
                            .brighter(down ? 0.15f : highlighted ? 0.07f : 0.0f));
            g.fillRoundedRectangle(r, 0.0f);
            g.setColour(colour(highlighted || down ? palette().buttonHot
                                               : palette().buttonLine.withAlpha(0.5f)));
            g.drawRoundedRectangle(r, 0.0f, 1.0f);
            return;
        }
        if (tactile()) {
            drawTactileButton(g, b, highlighted, down);
            return;
        }
        auto r = b.getLocalBounds().toFloat();
        if (static_cast<bool>(b.getProperties()["tab"])) {
            const bool on = b.getToggleState();
            if (on || highlighted) {
                auto fill = colour(on ? palette().tabOn
                                      : palette().tabOn.withAlpha(0.70f));
                if (down)
                    fill = fill.brighter(0.04f);
                g.setColour(fill);
                g.fillRoundedRectangle(r, 0.0f);
            }
            return;
        }
        r = r.reduced(0.5f);
        const bool toggled = b.getToggleState();
        g.setColour(colour(toggled ? palette().tabOn : palette().button).brighter(down ? 0.15f : highlighted ? 0.07f : 0.0f));
        g.fillRoundedRectangle(r, 0.0f);
        const bool primary = static_cast<bool>(b.getProperties()["primary"]);
        g.setColour(colour(highlighted || down ? palette().buttonHot
                           : primary || toggled ? palette().accent
                                                : palette().buttonLine.withAlpha(0.5f)));
        g.drawRoundedRectangle(r, 0.0f, 1.0f);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool highlighted, bool) override
    {
        if (static_cast<bool>(b.getProperties()["closeX"]))
            return;
        const bool nav = static_cast<bool>(b.getProperties()["nav"]);
        const bool tabButton = static_cast<bool>(b.getProperties()["tab"]);
        const bool on = b.getToggleState();
        if (static_cast<bool>(b.getProperties()["wireTab"])) {
            g.setColour(colour(on ? palette().title : palette().tabText));
            g.setFont(font(9.0f, bold, 0.06f));
            g.drawText(b.getButtonText(), b.getLocalBounds().reduced(2, 0),
                       juce::Justification::centred, false);
            return;
        }
        const auto textColour = nav
            ? (highlighted ? palette().title : palette().tabText)
            : tabButton
                ? (on ? palette().tabOnText : highlighted ? palette().title : palette().tabText)
                : (highlighted ? juce::Colours::white : palette().buttonText);
        g.setColour(colour(textColour));
        if (nav)
            g.setFont(font(16.0f, bold));
        else
            g.setFont(getTextButtonFont(b, b.getHeight()));
        g.drawText(b.getButtonText(), b.getLocalBounds().reduced(2, 0),
                   juce::Justification::centred, false);
    }

    /* The LED toggle: a small button with a bar, lit when on. */
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b,
                          bool highlighted, bool) override
    {
        if (tactile()) {
            drawTactileToggle(g, b, highlighted);
            return;
        }
        const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(colour(palette().button).brighter(highlighted ? 0.07f : 0.0f));
        g.fillRect(r);
        g.setColour(colour(palette().buttonLine.withAlpha(0.5f)));
        g.drawRect(r, 1.0f);
        const auto bar = juce::Rectangle<float>(24.0f, 3.0f).withCentre(r.getCentre());
        g.setColour(colour(b.getToggleState() ? palette().ledOn : palette().ledOff).withAlpha(b.getToggleState() ? 1.0f : 0.7f));
        g.fillRect(bar);
        if (b.getToggleState()) {
            g.setColour(juce::Colours::white.withAlpha(0.35f));
            g.fillRect(bar.getX() + 2.0f, bar.getY() + 1.0f, bar.getWidth() - 4.0f, 1.0f);
        }
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int,
                      juce::ComboBox& box) override
    {
        if (tactile()) {
            drawTactileCombo(g, width, height, box);
            return;
        }
        const auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width),
                                              static_cast<float>(height)).reduced(0.5f);
        g.setColour(colour(palette().well));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(colour(palette().wellLine));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);
        /* no dropdown arrow: clean well */
    }

    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override
    {
        const bool stepper = static_cast<bool>(box.getProperties()["stepper"]);
        label.setBounds(1, 1, juce::jmax(0, box.getWidth() - 2), box.getHeight() - 2);
        label.setFont(getComboBoxFont(box));
        label.setBorderSize(stepper ? juce::BorderSize<int>(0, 3, 0, 2)
                                    : juce::BorderSize<int>(0, 8, 0, 4));
        label.setJustificationType(juce::Justification::centred);
        label.setColour(juce::Label::textColourId, box.findColour(juce::ComboBox::textColourId));
    }

    void drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height,
                       bool isVertical, int thumbStart, int thumbSize, bool, bool) override
    {
        g.setColour(colour(palette().well));
        g.fillRect(x, y, width, height);
        const auto thumb = isVertical
            ? juce::Rectangle<int>(x + 3, y + thumbStart, width - 6, thumbSize)
            : juce::Rectangle<int>(x + thumbStart, y + 3, thumbSize, height - 6);
        g.setColour(colour(palette().wellLine));
        g.fillRoundedRectangle(thumb.toFloat(), tactile() ? 2.0f : 3.0f);
    }

    void fillTextEditorBackground(juce::Graphics& g, int width, int height,
                                  juce::TextEditor& editor) override
    {
        if (!tactile()) {
            juce::LookAndFeel_V4::fillTextEditorBackground(g, width, height, editor);
            return;
        }
        auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width),
                                        static_cast<float>(height)).reduced(0.5f);
        g.setColour(colour(palette().well));
        g.fillRoundedRectangle(r, 2.0f);
        juce::ColourGradient shade(juce::Colours::black.withAlpha(0.45f), 0.0f, r.getY(),
                                   juce::Colours::transparentBlack, 0.0f, r.getY() + 4.0f, false);
        g.setGradientFill(shade);
        g.fillRoundedRectangle(r, 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.03f));
        g.fillRect(r.getX() + 1.0f, r.getBottom() - 1.0f, r.getWidth() - 2.0f, 1.0f);
    }

    void drawTextEditorOutline(juce::Graphics& g, int width, int height,
                               juce::TextEditor& editor) override
    {
        if (!tactile()) {
            juce::LookAndFeel_V4::drawTextEditorOutline(g, width, height, editor);
            return;
        }
        auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width),
                                        static_cast<float>(height)).reduced(0.5f);
        g.setColour(colour(editor.hasKeyboardFocus(true) ? palette().accent : palette().wellLine));
        g.drawRoundedRectangle(r, 2.0f, 1.0f);
    }

private:
    bool tactile() const { return appearance_.skin == Skin::tactile; }

    void drawTactileRotary(juce::Graphics& g, int x, int y, int width, int height,
                            float pos, float startAngle, float endAngle,
                            juce::Slider& slider)
    {
        const float size = static_cast<float>(juce::jmin(width, height));
        const juce::Point<float> c(static_cast<float>(x) + static_cast<float>(width) * 0.5f,
                                   static_cast<float>(y) + static_cast<float>(height) * 0.5f);
        const float r = size * 0.425f, stroke = size * 0.07f;
        const juce::PathStrokeType arcStroke(stroke, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded);

        /* soft drop shadow under the flat cap */
        const float shadowR = size * 0.36f;
        const float shadowCy = c.y + size * 0.045f;
        juce::ColourGradient shadow(juce::Colours::black.withAlpha(0.38f), c.x, shadowCy,
                                    juce::Colours::transparentBlack, c.x, shadowCy + shadowR, true);
        shadow.addColour(0.62, juce::Colours::black.withAlpha(0.38f));
        g.setGradientFill(shadow);
        g.fillEllipse(c.x - shadowR, shadowCy - shadowR, shadowR * 2.0f, shadowR * 2.0f);

        juce::Path trackPath;
        trackPath.addCentredArc(c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
        g.setColour(juce::Colour(0xffb5b5b5u).withAlpha(0.26f));
        g.strokePath(trackPath, arcStroke);

        const float angle = startAngle + pos * (endAngle - startAngle);
        float from = startAngle;
        if (static_cast<bool>(slider.getProperties()["bipolar"])) {
            const double lo = slider.getMinimum(), hi = slider.getMaximum();
            const float mid = hi > lo ? static_cast<float>((64.0 - lo) / (hi - lo)) : 0.5f;
            from = startAngle + mid * (endAngle - startAngle);
        }
        if (std::abs(angle - from) > 0.01f) {
            juce::Path valuePath;
            valuePath.addCentredArc(c.x, c.y, r, r, 0.0f, juce::jmin(from, angle),
                                    juce::jmax(from, angle), true);
            g.setColour(colour(palette().accent).withAlpha(0.13f));
            g.strokePath(valuePath, juce::PathStrokeType(stroke * 2.2f,
                                                          juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
            g.setColour(colour(palette().accent).withAlpha(0.26f));
            g.strokePath(valuePath, juce::PathStrokeType(stroke * 1.4f,
                                                          juce::PathStrokeType::curved,
                                                          juce::PathStrokeType::rounded));
            g.setColour(colour(palette().accent));
            g.strokePath(valuePath, arcStroke);
        }

        /* 48-tick knurled skirt */
        const int ticks = 48;
        const float kr = size * 0.272f;
        const float halfStep = juce::MathConstants<float>::twoPi / (ticks * 2.0f);
        juce::Path knurl;
        for (int i = 0; i < ticks; ++i) {
            const float a0 = static_cast<float>(i) * juce::MathConstants<float>::twoPi
                           / static_cast<float>(ticks);
            knurl.addCentredArc(c.x, c.y, kr, kr, 0.0f, a0, a0 + halfStep, true);
        }
        g.setColour(juce::Colour(0xff0c0c0cu).withAlpha(0.6f));
        g.strokePath(knurl, juce::PathStrokeType(size * 0.055f,
                                                  juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::butt));

        /* flat cap, dark outline and hairline top bevel */
        const float body = size * 0.3f;
        g.setColour(juce::Colour(0xff303030u));
        g.fillEllipse(c.x - body, c.y - body, body * 2.0f, body * 2.0f);
        g.setColour(juce::Colour(0xff0d0d0du));
        g.drawEllipse(c.x - body, c.y - body, body * 2.0f, body * 2.0f, 1.0f);

        juce::Path bevel;
        bevel.addCentredArc(c.x, c.y, size * 0.288f, size * 0.288f, 0.0f,
                            juce::degreesToRadians(-118.0f), juce::degreesToRadians(-8.0f), true);
        const bool hot = slider.isMouseOverOrDragging()
                      || static_cast<bool>(slider.getProperties()["hot"]);
        g.setColour(juce::Colours::white.withAlpha(hot ? 0.38f : 0.10f));
        g.strokePath(bevel, juce::PathStrokeType(1.2f, juce::PathStrokeType::curved,
                                                  juce::PathStrokeType::rounded));

        if (static_cast<bool>(slider.getProperties()["bipolar"])) {
            g.setColour(juce::Colour(0xffd1d1d1u).withAlpha(0.5f));
            g.drawLine(c.x, c.y - size * 0.365f, c.x, c.y - size * 0.305f, 1.5f);
        }

        const float r0 = size * 0.09f, r1 = size * 0.26f;
        g.setColour(colour(palette().pointer));
        g.drawLine(c.x + std::sin(angle) * r0, c.y - std::cos(angle) * r0,
                   c.x + std::sin(angle) * r1, c.y - std::cos(angle) * r1,
                   juce::jmax(1.6f, size * 0.055f));
    }

    void drawTactileLinear(juce::Graphics& g, int x, int y, int width, int height,
                            float sliderPos, juce::Slider& slider)
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height));
        const float cy = bounds.getCentreY();
        const auto trackRect = juce::Rectangle<float>(bounds.getX(), cy - 2.0f,
                                                      bounds.getWidth(), 4.0f);
        g.setColour(colour(palette().track));
        g.fillRoundedRectangle(trackRect, 2.0f);
        g.setColour(colour(palette().wellLine));
        g.drawRoundedRectangle(trackRect.reduced(0.5f), 2.0f, 1.0f);

        const double lo = slider.getMinimum(), hi = slider.getMaximum();
        const float zero = bounds.getX() + bounds.getWidth()
                         * static_cast<float>(hi > lo ? (64.0 - lo) / (hi - lo) : 0.5);
        g.setColour(colour(palette().accent));
        g.fillRect(juce::Rectangle<float>(juce::jmin(zero, sliderPos), cy - 2.0f,
                                          std::abs(sliderPos - zero), 4.0f));
        g.setColour(juce::Colour(0xff5c5c5cu));
        g.fillRect(juce::Rectangle<float>(zero, cy - 6.0f, 1.0f, 12.0f));

        const auto handle = juce::Rectangle<float>(10.0f, 12.0f).withCentre({sliderPos, cy});
        g.setColour(juce::Colour(0xff323232u));
        g.fillRoundedRectangle(handle, 2.0f);
        g.setColour(juce::Colour(0xff0d0d0du));
        g.drawRoundedRectangle(handle.reduced(0.5f), 2.0f, 1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.fillRect(handle.getX() + 1.0f, handle.getY() + 1.0f, handle.getWidth() - 2.0f, 1.0f);
    }

    void drawTactileButton(juce::Graphics& g, juce::Button& b,
                            bool highlighted, bool down)
    {
        auto r = b.getLocalBounds().toFloat();
        if (static_cast<bool>(b.getProperties()["tab"])) {
            const bool on = b.getToggleState();
            if (on) {
                const auto accent = palette().accent;
                juce::ColourGradient grad(accent.withAlpha(0.18f), r.getX(), r.getY(),
                                          accent.withAlpha(0.0f), r.getX(), r.getBottom(), false);
                g.setGradientFill(grad);
                g.fillRect(r);
                g.setColour(accent.withAlpha(down ? 0.40f : 0.75f));
                g.fillRect(r.getX(), r.getY() + 1.0f,
                           r.getWidth(), 2.0f);
            } else if (highlighted) {
                g.setColour(juce::Colours::white.withAlpha(down ? 0.05f : 0.03f));
                g.fillRoundedRectangle(r, 0.0f);
            }
            return;
        }

        auto rr = r.reduced(0.5f);
        const bool toggled = b.getToggleState();
        const bool primary = static_cast<bool>(b.getProperties()["primary"]);
        auto fill = colour(toggled ? palette().tabOn : palette().button);
        if (down)
            fill = fill.darker(0.08f);
        else if (highlighted)
            fill = fill.brighter(0.08f);
        g.setColour(fill);
        g.fillRoundedRectangle(rr, 0.0f);
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.fillRect(rr.getX() + 1.0f, rr.getY() + 1.0f, rr.getWidth() - 2.0f, 1.0f);
        g.setColour(juce::Colours::black.withAlpha(0.25f));
        g.fillRect(rr.getX() + 1.0f, rr.getBottom() - 2.0f, rr.getWidth() - 2.0f, 1.0f);
        g.setColour(colour(primary ? palette().accent : palette().buttonLine));
        g.drawRoundedRectangle(rr, 0.0f, 1.0f);
    }

    void drawTactileToggle(juce::Graphics& g, juce::ToggleButton& b, bool)
    {
        const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(colour(palette().button));
        g.fillRect(r);
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.fillRect(r.getX() + 1.0f, r.getY() + 1.0f, r.getWidth() - 2.0f, 1.0f);
        g.setColour(juce::Colours::black.withAlpha(0.25f));
        g.fillRect(r.getX() + 1.0f, r.getBottom() - 2.0f, r.getWidth() - 2.0f, 1.0f);
        g.setColour(colour(palette().buttonLine));
        g.drawRect(r, 1.0f);
        const auto bar = juce::Rectangle<float>(24.0f, 3.0f).withCentre(r.getCentre());
        g.setColour(colour(b.getToggleState() ? palette().accent : palette().ledOff).withAlpha(b.getToggleState() ? 1.0f : 0.7f));
        g.fillRect(bar);
        if (b.getToggleState()) {
            g.setColour(colour(palette().accent).withAlpha(0.30f));
            g.fillRect(bar.expanded(1.0f, 1.0f));
            g.setColour(juce::Colours::white.withAlpha(0.35f));
            g.fillRect(bar.getX() + 2.0f, bar.getY() + 1.0f, bar.getWidth() - 4.0f, 1.0f);
        }
    }

    void drawTactileCombo(juce::Graphics& g, int width, int height, juce::ComboBox& box)
    {
        auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width),
                                        static_cast<float>(height)).reduced(0.5f);
        g.setColour(colour(palette().well));
        g.fillRoundedRectangle(r, 2.0f);
        juce::ColourGradient shade(juce::Colours::black.withAlpha(0.45f), 0.0f, r.getY(),
                                   juce::Colours::transparentBlack, 0.0f, r.getY() + 4.0f, false);
        g.setGradientFill(shade);
        g.fillRoundedRectangle(r, 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.03f));
        g.fillRect(r.getX() + 1.0f, r.getBottom() - 1.0f, r.getWidth() - 2.0f, 1.0f);
        g.setColour(colour(palette().wellLine));
        g.drawRoundedRectangle(r, 2.0f, 1.0f);
    }

    Appearance appearance_;
};

} // namespace infekt::gui
