/* SPDX-License-Identifier: AGPL-3.0-only */
/* What the editor shows for a parameter: its value text, the knob's range, its
 * combo entries.  Patch bytes follow the firmware's UI table (param_meta.h);
 * the delay/reverb bytes read differently in a reverb mode. */
#pragma once

#include <juce_core/juce_core.h>

#include <vector>

namespace infekt::gui {

/* the patch byte of a parameter id ("p017" -> 17), else -1 */
int patchByteOf(const juce::String& id);

/* A delay / reverb MODE byte (112) value 2..4 is a reverb. */
bool isReverbMode(int delayMode);

juce::String formatValue(const juce::String& id, int value, bool reverb);

/* the knob's travel: a byte the firmware edits over 0..3 or 0..15 turns over
 * that, the rest over the whole parameter */
int knobMinimum(const juce::String& id);
int knobMaximum(const juce::String& id, bool reverb);

/* the value arc starts at 64 (a -64..+63 parameter) */
bool isBipolar(const juce::String& id, bool reverb);

/* the shimmer route a patch byte carries (0..11), else -1; the byte's "off"
 * value when the route is set */
int shimmerRouteOf(int byte);
int shimmerRouteOffValue(int route);

struct ComboEntry {
    int value = 0;       /* the parameter value */
    int route = 0;       /* 1 / 2: the shimmer target SHIM AMT / SHIM MOD */
    juce::String text;
};
std::vector<ComboEntry> comboEntries(const juce::String& id, int value, bool reverb);

} // namespace infekt::gui
