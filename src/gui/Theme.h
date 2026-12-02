/* SPDX-License-Identifier: AGPL-3.0-only */
/* The editor's built-in appearance: two colourways and three section chromes.
 * The setting IDs are stable; the tables live here in C++ (no theme files). */
#pragma once

#include <juce_graphics/juce_graphics.h>

namespace infekt::gui {

struct Palette {
    juce::Colour bg, header, headerLine, tab, tabLine, tabText, tabOn,
        tabOnLine, tabOnText, footer, footerLine, footerText, footerValue,
        panel, panelLine, panelHead, title, hint, sep, label, labelHot, value,
        accent, track, knob, knobRim, knobRimHot, pointer, well, wellLine,
        wellText, arrow, led, ledOff, ledOn, button, buttonLine, buttonText,
        buttonHot, lcd, lcdLine, lcdName, lcdSource, lcdParam, lcdValue,
        edited, dim, osc, flt, env, lfo, mtx, fx, arp, sys;
};

struct SectionChrome {
    bool fill = true;           // draw section body fill
    bool border = false;        // draw section outer border
    bool headerFill = false;    // draw header band
    bool headerRule = true;     // draw 1px rule under header/title
    bool rowSeparators = false; // draw generic row separators
};

struct Appearance {
    Palette palette;
    SectionChrome chrome;
};

const Palette& cobaltPalette();
const Palette& virusRedPalette();
const SectionChrome& quietFramesChrome();
const SectionChrome& framelessCardsChrome();
const SectionChrome& hairlinesChrome();

/* Unknown IDs fall back to frameless-cards / cobalt. */
Appearance resolveAppearance(const juce::String& chromeId,
                             const juce::String& colorwayId);

/* The setting is global, so all editors share one active appearance. */
const Appearance& activeAppearance();
void setActiveAppearance(const Appearance& appearance);

inline const Palette& palette() { return activeAppearance().palette; }
inline const SectionChrome& chrome() { return activeAppearance().chrome; }

} // namespace infekt::gui
