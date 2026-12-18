/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <juce_core/juce_core.h>

#include <initializer_list>
#include <utility>

namespace infekt::gui::paths {

struct AppSettings {
    juce::String uiScale = "auto";
    juce::String gui = "tactile";
    juce::String chrome = "frameless-cards";
    juce::String colorway = "cobalt";
    bool showRawPatchBytes = false;
    int resamplerDefault = 3;
    bool reverbFullDefault = true;
    bool oscCleanDefault = true;
    bool filterSmoothDefault = true;
    bool limiterDefault = false;
};

juce::File configDir();
juce::File dataDir();
juce::File patchesDir();
juce::File settingsFile();

/* Reads the file, falling back to the documented defaults for missing or
 * invalid values.  Never creates or rewrites a file. */
AppSettings loadAppSettings();

/* Read-modify-write helpers: known keys are replaced, unknown keys and every
 * other existing value are preserved.  The write is atomic. */
bool writeSettings(std::initializer_list<std::pair<juce::String, juce::var>> values);
bool saveAppSettings(const AppSettings& settings);

/* Creates settings.json with the defaults when it does not exist.  Called on
 * the first editor open, never from the processor or plugin scanning. */
bool ensureSettingsFile();

/* Writes a temporary file beside target and renames it over target. */
bool writeFileAtomically(const juce::File& target, const void* data, std::size_t size);

juce::String safeFileName(const juce::String& name);

/* Test support: route the config/data directories into an isolated tree. */
void setPathsForTesting(const juce::File& config, const juce::File& data);
void clearPathsForTesting();

} // namespace infekt::gui::paths
