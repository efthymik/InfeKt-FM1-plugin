/* SPDX-License-Identifier: AGPL-3.0-only */
/* The editor's look: flat fills, 1 px outlines, arcs and Manrope, in the
 * palette of ui_layout.h (generated with the HTML mockup's). */
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <BinaryData.h>

#include <cmath>

#include "ui_layout.h"

namespace infekt::gui {

namespace th = ui::theme;

class InfektLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    /* the older names the patch browser uses */
    static constexpr juce::uint32 page     = th::bg;
    static constexpr juce::uint32 well     = th::well;
    static constexpr juce::uint32 card     = th::panel;
    static constexpr juce::uint32 raised   = th::button;
    static constexpr juce::uint32 line     = th::panelLine;
    static constexpr juce::uint32 hairline = th::sep;
    static constexpr juce::uint32 track    = th::track;
    static constexpr juce::uint32 text     = th::title;
    static constexpr juce::uint32 text2    = th::label;
    static constexpr juce::uint32 text3    = th::hint;
    static constexpr juce::uint32 accent   = th::accent;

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

    InfektLookAndFeel()
    {
        setColour(juce::ResizableWindow::backgroundColourId, colour(th::bg));
        setColour(juce::DocumentWindow::backgroundColourId, colour(th::bg));
        setColour(juce::Label::textColourId, colour(th::title));
        setColour(juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        setColour(juce::TextButton::buttonColourId, colour(th::button));
        setColour(juce::TextButton::buttonOnColourId, colour(th::accent));
        setColour(juce::TextButton::textColourOffId, colour(th::buttonText));
        setColour(juce::TextButton::textColourOnId, colour(th::tabOnText));
        setColour(juce::ComboBox::backgroundColourId, colour(th::well));
        setColour(juce::ComboBox::textColourId, colour(th::wellText));
        setColour(juce::ComboBox::outlineColourId, colour(th::wellLine));
        setColour(juce::ComboBox::arrowColourId, colour(th::arrow));
        setColour(juce::PopupMenu::backgroundColourId, colour(th::panelHead));
        setColour(juce::PopupMenu::textColourId, colour(th::title));
        setColour(juce::PopupMenu::headerTextColourId, colour(th::hint));
        setColour(juce::PopupMenu::highlightedBackgroundColourId, colour(th::accent));
        setColour(juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
        setColour(juce::TextEditor::backgroundColourId, colour(th::well));
        setColour(juce::TextEditor::textColourId, colour(th::wellText));
        setColour(juce::TextEditor::outlineColourId, colour(th::wellLine));
        setColour(juce::TextEditor::focusedOutlineColourId, colour(th::accent));
        setColour(juce::TextEditor::highlightColourId, colour(th::accent).withAlpha(0.35f));
        setColour(juce::CaretComponent::caretColourId, colour(th::title));
        setColour(juce::Slider::thumbColourId, colour(th::pointer));
        setColour(juce::Slider::rotarySliderFillColourId, colour(th::accent));
        setColour(juce::Slider::rotarySliderOutlineColourId, colour(th::track));
        setColour(juce::ScrollBar::thumbColourId, colour(th::wellLine));
        setColour(juce::ScrollBar::trackColourId, colour(th::well));
        setColour(juce::ListBox::backgroundColourId, colour(th::panel));
        setColour(juce::ListBox::outlineColourId, colour(th::panelLine));
        setColour(juce::ListBox::textColourId, colour(th::title));
        setColour(juce::TooltipWindow::backgroundColourId, colour(th::panelHead));
        setColour(juce::TooltipWindow::textColourId, colour(th::title));
        setColour(juce::TooltipWindow::outlineColourId, colour(th::panelLine));
        setColour(juce::AlertWindow::backgroundColourId, colour(th::panel));
        setColour(juce::AlertWindow::textColourId, colour(th::title));
        setColour(juce::AlertWindow::outlineColourId, colour(th::panelLine));
    }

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
        const float r = size * 0.425f, stroke = size * 0.0875f;
        const juce::PathStrokeType arcStroke(stroke, juce::PathStrokeType::curved,
                                             juce::PathStrokeType::rounded);

        juce::Path trackPath;
        trackPath.addCentredArc(c.x, c.y, r, r, 0.0f, startAngle, endAngle, true);
        g.setColour(colour(th::track));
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
            g.setColour(colour(th::accent));
            g.strokePath(valuePath, arcStroke);
        }

        const float body = size * 0.3f;
        g.setColour(colour(th::knob));
        g.fillEllipse(c.x - body, c.y - body, body * 2.0f, body * 2.0f);
        const bool hot = slider.isMouseOverOrDragging()
                      || static_cast<bool>(slider.getProperties()["hot"]);
        g.setColour(colour(hot ? th::knobRimHot : th::knobRim));
        g.drawEllipse(c.x - body, c.y - body, body * 2.0f, body * 2.0f, 1.0f);

        const float r0 = size * 0.09f, r1 = size * 0.26f;
        g.setColour(colour(th::pointer));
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
        g.setColour(colour(th::track));
        g.fillRoundedRectangle(trackRect, 2.0f);
        g.setColour(colour(th::wellLine));
        g.drawRoundedRectangle(trackRect.reduced(0.5f), 2.0f, 1.0f);

        const double lo = slider.getMinimum(), hi = slider.getMaximum();
        const float zero = bounds.getX() + bounds.getWidth()
                         * static_cast<float>(hi > lo ? (64.0 - lo) / (hi - lo) : 0.5);
        g.setColour(colour(th::accent));
        g.fillRect(juce::Rectangle<float>(juce::jmin(zero, sliderPos), cy - 2.0f,
                                          std::abs(sliderPos - zero), 4.0f));
        g.setColour(colour(th::knobRim));
        g.fillRect(juce::Rectangle<float>(zero, cy - 6.0f, 1.0f, 12.0f));

        const auto handle = juce::Rectangle<float>(10.0f, 12.0f).withCentre({sliderPos, cy});
        g.setColour(juce::Colour(0xffdfe6efu));
        g.fillRoundedRectangle(handle, 2.0f);
        g.setColour(colour(slider.isMouseOverOrDragging() ? th::knobRimHot : th::knobRim));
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
            g.setColour(colour(on ? th::tabOn : th::tab));
            g.fillPath(shape);
            g.setColour(colour(on ? th::tabOnLine : th::tabLine));
            g.strokePath(shape, juce::PathStrokeType(1.0f));
            if (on) {
                g.setColour(colour(th::accent));
                g.fillRoundedRectangle(r.getX() + 10.0f, r.getY(), r.getWidth() - 20.0f, 3.0f, 1.5f);
            }
            return;
        }
        r = r.reduced(0.5f);
        const bool toggled = b.getToggleState();
        g.setColour(colour(toggled ? th::tabOn : th::button).brighter(down ? 0.15f : highlighted ? 0.07f : 0.0f));
        g.fillRoundedRectangle(r, 3.0f);
        const bool primary = static_cast<bool>(b.getProperties()["primary"]);
        g.setColour(colour(highlighted || down ? th::buttonHot
                           : primary || toggled ? th::accent : th::buttonLine));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool highlighted, bool) override
    {
        const bool tabButton = static_cast<bool>(b.getProperties()["tab"]);
        const bool on = b.getToggleState();
        g.setColour(colour(tabButton ? (on ? th::tabOnText : highlighted ? th::title : th::tabText)
                                     : (highlighted ? 0xffffffffu : th::buttonText)));
        g.setFont(getTextButtonFont(b, b.getHeight()));
        g.drawText(b.getButtonText(), b.getLocalBounds().reduced(2, 0),
                   juce::Justification::centred, false);
    }

    /* The LED toggle: a small button with a bar, lit when on. */
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b,
                          bool highlighted, bool) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        g.setColour(colour(th::led));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(colour(highlighted ? th::knobRimHot : th::wellLine));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);
        g.setColour(colour(b.getToggleState() ? th::accent : th::ledOff));
        g.fillRoundedRectangle(juce::Rectangle<float>(20.0f, 6.0f).withCentre(r.getCentre()), 2.0f);
    }

    void drawComboBox(juce::Graphics& g, int width, int height, bool, int, int, int, int,
                      juce::ComboBox& box) override
    {
        const auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width),
                                              static_cast<float>(height)).reduced(0.5f);
        g.setColour(colour(th::well));
        g.fillRoundedRectangle(r, 3.0f);
        g.setColour(colour(box.isMouseOver(true) ? th::knobRimHot : th::wellLine));
        g.drawRoundedRectangle(r, 3.0f, 1.0f);

        juce::Path arrowPath;
        const float ax = static_cast<float>(width) - 9.0f, ay = static_cast<float>(height) * 0.5f;
        arrowPath.startNewSubPath(ax - 3.5f, ay - 1.75f);
        arrowPath.lineTo(ax, ay + 1.75f);
        arrowPath.lineTo(ax + 3.5f, ay - 1.75f);
        g.setColour(colour(th::arrow));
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
        g.setColour(colour(th::well));
        g.fillRect(x, y, width, height);
        const auto thumb = isVertical
            ? juce::Rectangle<int>(x + 3, y + thumbStart, width - 6, thumbSize)
            : juce::Rectangle<int>(x + thumbStart, y + 3, thumbSize, height - 6);
        g.setColour(colour(th::wellLine));
        g.fillRoundedRectangle(thumb.toFloat(), 3.0f);
    }
};

} // namespace infekt::gui
