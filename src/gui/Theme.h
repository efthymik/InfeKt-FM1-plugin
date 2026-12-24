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

/* The tactile skin has its own fixed section chrome; the chrome setting is a
 * flat-skin-only choice and is ignored while this is tactile. */
enum class Skin { flat, tactile };

struct Appearance {
    Skin skin = Skin::flat;
    Palette palette;
    SectionChrome chrome;
};

const Palette& cobaltPalette();
const Palette& virusRedPalette();

/* Fixed semantic output-meter colours: the same in every skin/colorway. */
juce::Colour meterTrack();
juce::Colour meterBorder();
juce::Colour meterGreen();
juce::Colour meterYellow();
juce::Colour meterAmber();
juce::Colour meterRed();
juce::Colour meterHold();
/* continuous green -> yellow -> amber -> red mapping by linear level */
juce::Colour meterColour(float linear);
const SectionChrome& quietFramesChrome();
const SectionChrome& framelessCardsChrome();
const SectionChrome& hairlinesChrome();

/* Unknown IDs fall back to tactile / frameless-cards / cobalt (the settings
 * defaults); the two-argument form below is the original flat-only call. */
Appearance resolveAppearance(const juce::String& guiId,
                             const juce::String& chromeId,
                             const juce::String& colorwayId);

/* The two-argument form keeps the original flat-only behaviour. */
Appearance resolveAppearance(const juce::String& chromeId,
                             const juce::String& colorwayId);

/* The setting is global, so all editors share one active appearance. */
const Appearance& activeAppearance();
void setActiveAppearance(const Appearance& appearance);

enum class ModalStyle { tactilePlates, recessedCharcoal, bezelGrid, blueprintRail };

struct ModalTheme {
    juce::Colour panelTop, panelBottom, panelBorder;
    juce::Colour cardTop, cardBottom, cardBorder;
    juce::Colour well, wellBorder;
    float panelRadius = 4.0f;
    float cardRadius = 3.0f;
    bool panelGradient = false;
    bool cardGradient = false;
    bool cardShadow = false;
    bool headerRule = true;
    bool titleAccentBar = false;
    bool titleSlash = false;
    bool offsetSelectionRing = false;
};

inline const Palette& palette() { return activeAppearance().palette; }
inline const SectionChrome& chrome() { return activeAppearance().chrome; }
inline bool isTactileSkin() { return activeAppearance().skin == Skin::tactile; }
/* Flat colorways are saturated enough that full-strength accent outlines read
 * as too loud; the tactile skin dims its wireframe ring a little too. Keep the
 * ring visible but quieter in both skins. */
inline juce::Colour selectionRingColour()
{
    return palette().accent.withAlpha(isTactileSkin() ? 0.60f : 0.50f);
}
ModalStyle modalStyle();
ModalTheme modalTheme();

} // namespace infekt::gui
