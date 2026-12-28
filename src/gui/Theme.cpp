/* SPDX-License-Identifier: AGPL-3.0-only */
#include "Theme.h"

#include "ui_layout.h"

#include <algorithm>
#include <cmath>

namespace infekt::gui {

namespace {

juce::Colour c(juce::uint32 argb)
{
    return juce::Colour(argb);
}

} // namespace

juce::Colour meterTrack() { return juce::Colour(ui::theme::meterTrack); }
juce::Colour meterBorder() { return juce::Colour(ui::theme::meterBorder); }
juce::Colour meterGreen() { return juce::Colour(ui::theme::meterGreen); }
juce::Colour meterYellow() { return juce::Colour(ui::theme::meterYellow); }
juce::Colour meterAmber() { return juce::Colour(ui::theme::meterAmber); }
juce::Colour meterRed() { return juce::Colour(ui::theme::meterRed); }
juce::Colour meterHold() { return juce::Colour(ui::theme::meterHold); }

juce::Colour meterColour(float linear)
{
    if (!(linear > 0.0f) || !std::isfinite(linear))
        return meterGreen();
    const float db = 20.0f * std::log10(linear);
    if (db <= -24.0f)
        return meterGreen();
    if (db >= 0.0f)
        return meterRed();
    if (db < -12.0f) {
        const float t = (db + 24.0f) / 12.0f;
        return meterGreen().interpolatedWith(meterYellow(), std::clamp(t, 0.0f, 1.0f));
    }
    if (db < -6.0f) {
        const float t = (db + 12.0f) / 6.0f;
        return meterYellow().interpolatedWith(meterAmber(), std::clamp(t, 0.0f, 1.0f));
    }
    const float t = (db + 6.0f) / 6.0f;
    return meterAmber().interpolatedWith(meterRed(), std::clamp(t, 0.0f, 1.0f));
}

const Palette& cobaltPalette()
{
    static const Palette p = [] {
        Palette v;
        v.bg          = c(0xff0b0f14u);
        v.header      = c(0xff161b23u);
        v.headerLine  = c(0xff2a323du);
        v.tab         = c(0xff171d25u);
        v.tabLine     = c(0xff2b3440u);
        v.tabText     = c(0xffa0abbau);
        v.tabOn       = c(0xff202833u);
        v.tabOnLine   = c(0xff5a6a80u);
        v.tabOnText   = c(0xffffffffu);
        v.footer      = c(0xff080b0fu);
        v.footerLine  = c(0xff202832u);
        v.footerText  = c(0xff929dacu);
        v.footerValue = c(0xffd0d7e1u);
        v.panel       = c(0xff171d25u);
        v.panelLine   = c(0xff242c36u);
        v.panelHead   = c(0xff1f2630u);
        v.title       = c(0xffeef2f7u);
        v.hint        = c(0xff909baau);
        v.sep         = c(0xff212832u);
        v.label       = c(0xffc3cbd5u);
        v.labelHot    = c(0xffeef2f7u);
        v.value       = c(0xffeef2f7u);
        v.accent      = c(0xff4aa8f0u);
        v.track       = c(0xff0b0e13u);
        v.knob        = c(0xff35404cu);
        v.knobRim     = c(0xff5d6a7du);
        v.knobRimHot  = c(0xffb2bdccu);
        v.pointer     = c(0xffffffffu);
        v.well        = c(0xff0c1117u);
        v.wellLine    = c(0xff3f4b5bu);
        v.wellText    = c(0xffeef2f7u);
        v.arrow       = c(0xffa3b0c2u);
        v.led         = c(0xff29313du);
        v.ledOff      = c(0xff46505fu);
        v.ledOn       = c(0xff4aa8f0u);
        v.button      = c(0xff202732u);
        v.buttonLine  = c(0xff3f4b5bu);
        v.buttonText  = c(0xffd6dce5u);
        v.buttonHot   = c(0xff8a99b0u);
        v.lcd         = c(0xff0a0e13u);
        v.lcdLine     = c(0xff3f4b5cu);
        v.lcdName     = c(0xffeef2f7u);
        v.lcdSource   = c(0xffeef2f7u);
        v.lcdParam    = c(0xff9ca7b6u);
        v.lcdValue    = c(0xfff0f8ffu);
        v.edited      = c(0xffff7b72u);
        v.dim         = c(0xff5b6574u);
        v.osc         = c(0xffe0a046u);
        v.flt         = c(0xffa98bf0u);
        v.env         = c(0xffea6a6au);
        v.lfo         = c(0xffe07ac4u);
        v.mtx         = c(0xff3fc2b0u);
        v.fx          = c(0xff45b0e5u);
        v.arp         = c(0xffee8a4au);
        v.sys         = c(0xffa3afc0u);
        return v;
    }();
    return p;
}

const Palette& virusRedPalette()
{
    static const Palette p = [] {
        Palette v;
        v.bg          = c(0xff140407u);
        v.header      = c(0xff2a060du);
        v.headerLine  = c(0xff6a1622u);
        v.tab         = c(0xff320810u);
        v.tabLine     = c(0xff7a1a28u);
        v.tabText     = c(0xffd9b8b8u);
        v.tabOn       = c(0xff4a0c18u);
        v.tabOnLine   = c(0xffb03a4au);
        v.tabOnText   = c(0xffffeadeu);
        v.footer      = c(0xff0a0204u);
        v.footerLine  = c(0xff4a1018u);
        v.footerText  = c(0xffc49a9au);
        v.footerValue = c(0xffffe8dcu);
        v.panel       = c(0xff3a0a12u);
        v.panelLine   = c(0xff631b26u);
        v.panelHead   = c(0xff450e17u);
        v.title       = c(0xffffeadeu);
        v.hint        = c(0xffb18f93u);
        v.sep         = c(0xff4c131cu);
        v.label       = c(0xffe6cfcbu);
        v.labelHot    = c(0xffffeadeu);
        v.value       = c(0xffffeadeu);
        v.accent      = c(0xffff3b30u);
        v.track       = c(0xff4a1018u);
        v.knob        = c(0xff2b0a10u);
        v.knobRim     = c(0xff9b4f5cu);
        v.knobRimHot  = c(0xffff9a9au);
        v.pointer     = c(0xffffe8dcu);
        v.well        = c(0xff16060bu);
        v.wellLine    = c(0xff7f3341u);
        v.wellText    = c(0xffffeadeu);
        v.arrow       = c(0xffe0a0a6u);
        v.led         = c(0xff3a0b12u);
        v.ledOff      = c(0xff6a2a32u);
        v.ledOn       = c(0xff8fe36bu);
        v.button      = c(0xff380b13u);
        v.buttonLine  = c(0xff8a3441u);
        v.buttonText  = c(0xffffe8dcu);
        v.buttonHot   = c(0xffff6a6au);
        v.lcd         = c(0xff071009u);
        v.lcdLine     = c(0xff2a4a2au);
        v.lcdName     = c(0xffffeadeu);
        v.lcdSource   = c(0xffffeadeu);
        v.lcdParam    = c(0xffc29a9eu);
        v.lcdValue    = c(0xfff3f0e4u);
        v.edited      = c(0xffff4a4au);
        v.dim         = c(0xff8a5a5eu);
        v.osc         = c(0xffff8a4au);
        v.flt         = c(0xffff4a5au);
        v.env         = c(0xffff6a6au);
        v.lfo         = c(0xffff7aa0u);
        v.mtx         = c(0xffffc24au);
        v.fx          = c(0xffff3a2au);
        v.arp         = c(0xffff7a3au);
        v.sys         = c(0xffd0b0b0u);
        return v;
    }();
    return p;
}

/* The tactile skin keeps the neutral charcoal material fixed and applies the
 * chosen colorway only to the accent family. Starting from the cobalt palette
 * gives the neutral slots the same base values. */
Palette tactilePalette(const juce::String& colorwayId)
{
    Palette p = cobaltPalette();
    /* neutral deep-charcoal ramp: surfaces are true grayscale, color is left
     * for the accent family, plots, LED and selection lines */
    p.bg          = c(0xff373737u);
    p.header      = c(0xff2b2b2bu);
    p.headerLine  = c(0xff0c0c0cu);
    p.tab         = c(0xff292929u);
    p.tabLine     = c(0xff0d0d0du);
    p.tabText     = c(0xffafafafu);
    p.tabOn       = c(0xff343434u);
    p.tabOnLine   = c(0xff0d0d0du);
    p.tabOnText   = c(0xffffffffu);
    p.footer      = c(0xff0b0b0bu);
    p.footerLine  = c(0xff272727u);
    p.footerText  = c(0xff9c9c9cu);
    p.footerValue = c(0xffd6d6d6u);
    p.panel       = c(0xff242424u);
    p.panelLine   = c(0xff0d0d0du);
    p.panelHead   = c(0xff1d1d1du);
    p.title       = c(0xfff2f2f2u);
    p.hint        = c(0xffa7a7a7u);
    p.sep         = c(0xff2b2b2bu);
    p.label       = c(0xffd3d3d3u);
    p.labelHot    = c(0xfff2f2f2u);
    p.value       = c(0xfff2f2f2u);
    p.knob        = c(0xff323232u);
    p.knobRim     = c(0xff5c5c5cu);
    p.knobRimHot  = c(0xffcececeu);
    p.pointer     = c(0xffebebebu);
    p.track       = c(0xff171717u);
    p.well        = c(0xff0f0f0fu);
    p.wellLine    = c(0xff404040u);
    p.wellText    = c(0xfff2f2f2u);
    p.arrow       = c(0xffafafafu);
    p.led         = c(0xff2a2a2au);
    p.ledOff      = c(0xff464646u);
    p.button      = c(0xff2b2b2bu);
    p.buttonLine  = c(0xff0d0d0du);
    p.buttonText  = c(0xffd3d3d3u);
    p.buttonHot   = c(0xffa3a3a3u);
    p.lcd         = c(0xff0e0e0eu);
    p.lcdLine     = c(0xff070707u);
    p.lcdName     = c(0xfff2f2f2u);
    p.lcdSource   = c(0xfff2f2f2u);
    p.lcdParam    = c(0xffa6a6a6u);
    p.lcdValue    = c(0xfff7f7f7u);
    p.dim         = c(0xff646464u);

    if (colorwayId == "virus-red") {
        p.accent     = c(0xffff3b30u);
        p.ledOn      = c(0xffff3b30u);
        p.edited     = c(0xffffb454u);
    } else {
        p.accent     = c(0xff4aa8f0u);
        p.ledOn      = c(0xff4aa8f0u);
        p.edited     = c(0xffff7b72u);
    }
    /* the old per-section category colours are currently unused, but keep
     * them on the colorway accent rather than inheriting cobalt hues */
    p.osc = p.flt = p.env = p.lfo = p.mtx = p.fx = p.arp = p.sys = p.accent;
    return p;
}

const SectionChrome& quietFramesChrome()
{
    static const SectionChrome chrome = {true, true, true, true, true};
    return chrome;
}

const SectionChrome& framelessCardsChrome()
{
    static const SectionChrome chrome = {true, false, false, true, false};
    return chrome;
}

const SectionChrome& hairlinesChrome()
{
    static const SectionChrome chrome = {false, false, false, true, false};
    return chrome;
}

Appearance resolveAppearance(const juce::String& guiId,
                             const juce::String& chromeId,
                             const juce::String& colorwayId)
{
    Appearance appearance;
    if (guiId != "flat") {
        /* (the settings default is tactile; an unknown id falls back here) */
        appearance.skin = Skin::tactile;
        appearance.palette = tactilePalette(colorwayId);
    } else {
        appearance.skin = Skin::flat;
        if (colorwayId == "virus-red")
            appearance.palette = virusRedPalette();
        else
            appearance.palette = cobaltPalette();
    }

    /* (the tactile skin ignores these flags and uses its fixed section
     * treatment; they are kept for the flat skin and for switching back) */
    if (chromeId == "quiet-frames")
        appearance.chrome = quietFramesChrome();
    else if (chromeId == "hairlines")
        appearance.chrome = hairlinesChrome();
    else
        appearance.chrome = framelessCardsChrome();
    return appearance;
}

Appearance resolveAppearance(const juce::String& chromeId,
                             const juce::String& colorwayId)
{
    return resolveAppearance("flat", chromeId, colorwayId);
}

namespace {

Appearance& activeStorage()
{
    static Appearance appearance = resolveAppearance("tactile", "frameless-cards", "cobalt");
    return appearance;
}

} // namespace

const Appearance& activeAppearance()
{
    return activeStorage();
}

void setActiveAppearance(const Appearance& appearance)
{
    activeStorage() = appearance;
}

ModalStyle modalStyle()
{
    if (isTactileSkin())
        return ModalStyle::tactilePlates;
    const auto& c = chrome();
    if (c.border && c.headerFill)
        return ModalStyle::bezelGrid;
    if (!c.fill)
        return ModalStyle::blueprintRail;
    return ModalStyle::recessedCharcoal;
}

ModalTheme modalTheme()
{
    ModalTheme t;
    switch (modalStyle()) {
    case ModalStyle::tactilePlates:
        /* neutral deep-charcoal tactile: darker tray/cards, with a near-black
         * well behind each curve so the trace reads cleanly */
        t.panelTop = t.panelBottom = c(0xff161616u);
        t.panelBorder = c(0xff3f3f3fu);
        t.cardTop = t.cardBottom = c(0xff1e1e1eu);
        t.cardBorder = c(0xff353535u);
        t.well = c(0xff0a0a0au);
        t.wellBorder = c(0xff353535u);
        t.panelRadius = 8.0f;
        t.cardRadius = 6.0f;
        t.panelGradient = false;
        t.cardGradient = false;
        t.cardShadow = true;
        t.headerRule = true;
        break;
    case ModalStyle::recessedCharcoal: {
        const auto& p = palette();
        t.panelTop = t.panelBottom = p.panel.interpolatedWith(p.panelHead, 0.25f);
        t.panelBorder = p.bg.darker(0.10f);
        t.cardTop = t.cardBottom = p.panel.interpolatedWith(p.bg, 0.25f);
        t.cardBorder = p.bg.darker(0.10f);
        t.well = p.well;
        t.wellBorder = p.panelLine.darker(0.10f);
        t.panelRadius = 4.0f;
        t.cardRadius = 3.0f;
        t.headerRule = true;
        break;
    }
    case ModalStyle::bezelGrid: {
        const auto& p = palette();
        t.panelTop = t.panelBottom = p.panel.interpolatedWith(p.bg, 0.30f);
        t.panelBorder = p.bg.darker(0.25f);
        t.cardTop = t.cardBottom = p.panel.interpolatedWith(p.bg, 0.60f);
        t.cardBorder = p.panelLine;
        t.well = p.well.darker(0.08f);
        t.wellBorder = p.panelLine.darker(0.25f);
        t.panelRadius = 3.0f;
        t.cardRadius = 2.0f;
        t.headerRule = true;
        t.titleAccentBar = true;
        t.offsetSelectionRing = true;
        break;
    }
    case ModalStyle::blueprintRail: {
        const auto& p = palette();
        t.panelTop = t.panelBottom = p.panel.interpolatedWith(p.bg, 0.55f);
        t.panelBorder = p.headerLine;
        t.cardTop = t.cardBottom = p.panel.interpolatedWith(p.bg, 0.45f);
        t.cardBorder = p.panelLine.interpolatedWith(p.wellLine, 0.55f);
        t.well = p.well.darker(0.08f);
        t.wellBorder = p.panelLine.interpolatedWith(p.wellLine, 0.20f);
        t.panelRadius = 2.0f;
        t.cardRadius = 1.0f;
        t.headerRule = true;
        t.titleSlash = true;
        break;
    }
    }
    return t;
}

} // namespace infekt::gui
