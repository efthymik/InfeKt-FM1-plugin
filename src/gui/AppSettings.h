/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <juce_core/juce_core.h>

namespace infekt::gui::paths {

juce::File configDir();
juce::File dataDir();
juce::File patchesDir();
juce::File settingsFile();

juce::String loadScaleMode();
void saveScaleMode(const juce::String& mode);

/* Writes a temporary file beside target and renames it over target. */
bool writeFileAtomically(const juce::File& target, const void* data, std::size_t size);

juce::String safeFileName(const juce::String& name);

} // namespace infekt::gui::paths
