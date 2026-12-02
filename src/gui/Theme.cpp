/* SPDX-License-Identifier: AGPL-3.0-only */
#include "Theme.h"

namespace infekt::gui {

namespace {

juce::Colour c(juce::uint32 argb)
{
    return juce::Colour(argb);
}

} // namespace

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
        v.panelLine   = c(0xff2f3946u);
        v.panelHead   = c(0xff222a34u);
        v.title       = c(0xffeef2f7u);
        v.hint        = c(0xff9ca7b6u);
        v.sep         = c(0xff242c36u);
        v.label       = c(0xffcdd4deu);
        v.labelHot    = c(0xffa5d8fcu);
        v.value       = c(0xff8fcdfbu);
        v.accent      = c(0xff4aa8f0u);
        v.track       = c(0xff0b0e13u);
        v.knob        = c(0xff3a4552u);
        v.knobRim     = c(0xff718096u);
        v.knobRimHot  = c(0xffb2bdccu);
        v.pointer     = c(0xffffffffu);
        v.well        = c(0xff0c1117u);
        v.wellLine    = c(0xff55647au);
        v.wellText    = c(0xff8fcdfbu);
        v.arrow       = c(0xffa3b0c2u);
        v.led         = c(0xff29313du);
        v.ledOff      = c(0xff46505fu);
        v.ledOn       = c(0xff4aa8f0u);
        v.button      = c(0xff222a35u);
        v.buttonLine  = c(0xff55647au);
        v.buttonText  = c(0xffd6dce5u);
        v.buttonHot   = c(0xff8a99b0u);
        v.lcd         = c(0xff0a0e13u);
        v.lcdLine     = c(0xff3f4b5cu);
        v.lcdName     = c(0xffb0e0ffu);
        v.lcdSource   = c(0xff4aa8f0u);
        v.lcdParam    = c(0xff7eabc8u);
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
        v.panelLine   = c(0xff7a1d2au);
        v.panelHead   = c(0xff4d0d18u);
        v.title       = c(0xffffeadeu);
        v.hint        = c(0xffc29a9eu);
        v.sep         = c(0xff5a1520u);
        v.label       = c(0xfff0d6d2u);
        v.labelHot    = c(0xffff9a9au);
        v.value       = c(0xffffd166u);
        v.accent      = c(0xffff3b30u);
        v.track       = c(0xff4a1018u);
        v.knob        = c(0xff2e0a10u);
        v.knobRim     = c(0xffc05a6au);
        v.knobRimHot  = c(0xffff9a9au);
        v.pointer     = c(0xffffe8dcu);
        v.well        = c(0xff16060bu);
        v.wellLine    = c(0xffa33a4au);
        v.wellText    = c(0xffffd6d2u);
        v.arrow       = c(0xffe0a0a6u);
        v.led         = c(0xff3a0b12u);
        v.ledOff      = c(0xff6a2a32u);
        v.ledOn       = c(0xff8fe36bu);
        v.button      = c(0xff3d0c14u);
        v.buttonLine  = c(0xffb03a4au);
        v.buttonText  = c(0xffffe8dcu);
        v.buttonHot   = c(0xffff6a6au);
        v.lcd         = c(0xff071009u);
        v.lcdLine     = c(0xff2a4a2au);
        v.lcdName     = c(0xffb9f57au);
        v.lcdSource   = c(0xff8fe36bu);
        v.lcdParam    = c(0xff86a578u);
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

Appearance resolveAppearance(const juce::String& chromeId,
                             const juce::String& colorwayId)
{
    Appearance appearance;
    if (colorwayId == "virus-red")
        appearance.palette = virusRedPalette();
    else
        appearance.palette = cobaltPalette();

    if (chromeId == "quiet-frames")
        appearance.chrome = quietFramesChrome();
    else if (chromeId == "hairlines")
        appearance.chrome = hairlinesChrome();
    else
        appearance.chrome = framelessCardsChrome();
    return appearance;
}

namespace {

Appearance& activeStorage()
{
    static Appearance appearance = resolveAppearance("frameless-cards", "cobalt");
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

} // namespace infekt::gui
