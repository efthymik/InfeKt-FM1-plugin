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
    juce::Font getComboBoxFont(juce::ComboBox&) override { return font(ui::metrics::fCombo); }
    juce::Font getPopupMenuFont() override { return font(12.5f, medium); }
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
        g.setColour(juce::Colour(0xffdfe6efu));
        g.fillRoundedRectangle(handle, 2.0f);
        g.setColour(colour(slider.isMouseOverOrDragging() ? palette().knobRimHot : palette().knobRim));
        g.drawRoundedRectangle(handle.reduced(0.5f), 2.0f, 1.0f);
    }

    /* Buttons: header buttons ("primary": an accent outline), the page tabs
     * ("tab": open at the bottom, an accent bar when on) and the LCD's
     * arrows. */
    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&,
                              bool highlighted, bool down) override
    {
        auto r = b.getLocalBounds().toFloat();
        if (static_cast<bool>(b.getProperties()["tab"])) {
            const bool on = b.getToggleState();
            juce::Path shape;
            shape.addRoundedRectangle(r.getX() + 0.5f, r.getY() + 0.5f, r.getWidth() - 1.0f,
                                      r.getHeight(), 4.0f, 4.0f, true, true, false, false);
            g.setColour(colour(on ? palette().tabOn : palette().tab));
            g.fillPath(shape);
            g.setColour(colour(on ? palette().tabOnLine : palette().tabLine));
            g.strokePath(shape, juce::PathStrokeType(1.0f));
            if (on) {
                g.setColour(colour(palette().accent));
                g.fillRoundedRectangle(r.getX() + 10.0f, r.getY(), r.getWidth() - 20.0f, 2.0f, 1.0f);
            }
            return;
        }
        r = r.reduced(0.5f);
        const bool toggled = b.getToggleState();
        g.setColour(colour(toggled ? palette().tabOn : palette().button).brighter(down ? 0.15f : highlighted ? 0.07f : 0.0f));
        g.fillRoundedRectangle(r, 3.0f);
        const bool primary = static_cast<bool>(b.getProperties()["primary"]);
        g.setColour(colour(highlighted || down ? palette().buttonHot
                           : primary || toggled ? palette().accent
                                                : palette().buttonLine.withAlpha(0.5f)));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool highlighted, bool) override
    {
        const bool tabButton = static_cast<bool>(b.getProperties()["tab"]);
        const bool on = b.getToggleState();
        const auto textColour = tabButton
            ? (on ? palette().tabOnText : highlighted ? palette().title : palette().tabText)
            : (highlighted ? juce::Colours::white : palette().buttonText);
        g.setColour(colour(textColour));
        g.setFont(getTextButtonFont(b, b.getHeight()));
        g.drawText(b.getButtonText(), b.getLocalBounds().reduced(2, 0),
                   juce::Justification::centred, false);
    }

    /* The LED toggle: a small button with a bar, lit when on. */
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b,
                          bool highlighted, bool) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(colour(palette().led));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(colour(highlighted ? palette().knobRimHot : palette().wellLine));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);
        g.setColour(colour(b.getToggleState() ? palette().ledOn : palette().ledOff));
        g.fillRoundedRectangle(juce::Rectangle<float>(20.0f, 6.0f).withCentre(r.getCentre()), 2.0f);
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int,
                      juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width),
                                              static_cast<float>(height)).reduced(0.5f);
        g.setColour(colour(palette().well));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(colour(box.isMouseOver(true) ? palette().knobRimHot : palette().wellLine));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);

        juce::Path arrowPath;
        const float ax = static_cast<float>(width) - 9.0f, ay = static_cast<float>(height) * 0.5f;
        arrowPath.startNewSubPath(ax - 3.5f, ay - 1.75f);
        arrowPath.lineTo(ax, ay + 1.75f);
        arrowPath.lineTo(ax + 3.5f, ay - 1.75f);
        g.setColour(colour(palette().arrow));
        g.strokePath(arrowPath, juce::PathStrokeType(1.4f));
    }

    void positionComboBoxText(juce::ComboBox& box, juce::Label& label) override
    {
        label.setBounds(1, 1, juce::jmax(0, box.getWidth() - 16), box.getHeight() - 2);
        label.setFont(getComboBoxFont(box));
        label.setBorderSize(juce::BorderSize<int>(0, 5, 0, 0));
        label.setJustificationType(juce::Justification::centredLeft);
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
        g.fillRoundedRectangle(thumb.toFloat(), 3.0f);
    }

private:
    Appearance appearance_;
};

} // namespace infekt::gui
