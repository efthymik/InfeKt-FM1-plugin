/* SPDX-License-Identifier: AGPL-3.0-only */
#include "AppSettings.h"

#include <cmath>
#include <optional>
#include <vector>

namespace infekt::gui::paths {

namespace {

std::optional<juce::File>& configOverride()
{
    static std::optional<juce::File> value;
    return value;
}

std::optional<juce::File>& dataOverride()
{
    static std::optional<juce::File> value;
    return value;
}

juce::File home()
{
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory);
}

juce::File xdgDir(const char* variable, const juce::String& fallback)
{
    const auto value = juce::SystemStats::getEnvironmentVariable(variable, {});
    return value.isNotEmpty() ? juce::File(value)
                              : home().getChildFile(fallback);
}

juce::DynamicObject::Ptr readObject(bool* valid = nullptr)
{
    if (valid)
        *valid = true;
    const auto file = settingsFile();
    if (!file.existsAsFile())
        return new juce::DynamicObject();

    const auto parsed = juce::JSON::parse(file);
    if (auto* object = parsed.getDynamicObject())
        return object;
    if (valid)
        *valid = false;
    return new juce::DynamicObject();
}

bool writeObject(juce::DynamicObject& object)
{
    const auto dir = settingsFile().getParentDirectory();
    if (!dir.createDirectory())
        return false;

    const auto json = juce::JSON::toString(juce::var(&object), false);

    /* (TemporaryFile writes a fresh file next to the target and renames it
     * over the target: a leftover from a crash is never appended to) */
    juce::TemporaryFile temp(settingsFile());
    {
        juce::FileOutputStream out(temp.getFile());
        if (!out.openedOk())
            return false;
        out.writeText(json, false, false, "\n");
        out.flush();
        if (out.getStatus().failed())
            return false;
    }
    return temp.overwriteTargetFileWithTemporary();
}

juce::String validScale(const juce::var& value)
{
    if (!value.isString())
        return "auto";
    const auto text = value.toString().trim();
    if (text.equalsIgnoreCase("auto"))
        return "auto";
    const int percent = text.getIntValue();
    if (percent >= 90 && percent <= 300 && juce::String(percent) == text)
        return juce::String(percent);
    return "auto";
}

juce::String validGui(const juce::var& value)
{
    if (!value.isString())
        return "tactile";
    const auto text = value.toString();
    if (text == "flat" || text == "tactile")
        return text;
    return "tactile";
}

juce::String validChrome(const juce::var& value)
{
    if (!value.isString())
        return "frameless-cards";
    const auto text = value.toString();
    if (text == "quiet-frames" || text == "frameless-cards" || text == "hairlines")
        return text;
    return "frameless-cards";
}

juce::String validColorway(const juce::var& value)
{
    if (!value.isString())
        return "cobalt";
    const auto text = value.toString();
    if (text == "cobalt" || text == "virus-red")
        return text;
    return "cobalt";
}

bool validBool(const juce::var& value, bool fallback)
{
    return value.isBool() ? static_cast<bool>(value) : fallback;
}

int validResampler(const juce::var& value)
{
    if (!value.isInt() && !value.isDouble())
        return 3;
    const int mode = static_cast<int>(std::lround(static_cast<double>(value)));
    return mode >= 0 && mode <= 3 ? mode : 3;
}

void setDefaults(juce::DynamicObject& object)
{
    const AppSettings defaults;
    object.setProperty("uiScale", defaults.uiScale);
    object.setProperty("gui", defaults.gui);
    object.setProperty("chrome", defaults.chrome);
    object.setProperty("colorway", defaults.colorway);
    object.setProperty("showRawPatchBytes", defaults.showRawPatchBytes);
    object.setProperty("resamplerDefault", defaults.resamplerDefault);
    object.setProperty("reverbFullDefault", defaults.reverbFullDefault);
    object.setProperty("oscCleanDefault", defaults.oscCleanDefault);
    object.setProperty("filterSmoothDefault", defaults.filterSmoothDefault);
    object.setProperty("limiterDefault", defaults.limiterDefault);
}

} // namespace

juce::File configDir()
{
    if (configOverride())
        return *configOverride();
#if JUCE_LINUX || JUCE_BSD
    return xdgDir("XDG_CONFIG_HOME", ".config").getChildFile("InfeKt-FM1");
#elif JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support")
        .getChildFile("InfeKt-FM1");
#else
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("InfeKt-FM1");
#endif
}

juce::File dataDir()
{
    if (dataOverride())
        return *dataOverride();
#if JUCE_LINUX || JUCE_BSD
    return xdgDir("XDG_DATA_HOME", ".local/share").getChildFile("InfeKt-FM1");
#elif JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("Application Support")
        .getChildFile("InfeKt-FM1");
#else
    return juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory)
        .getChildFile("InfeKt-FM1");
#endif
}

juce::File patchesDir()
{
    return dataDir().getChildFile("Patches");
}

juce::File settingsFile()
{
    return configDir().getChildFile("settings.json");
}

AppSettings loadAppSettings()
{
    AppSettings settings;
    const auto object = readObject();
    settings.uiScale = validScale(object->getProperty("uiScale"));
    settings.gui = validGui(object->getProperty("gui"));
    settings.chrome = validChrome(object->getProperty("chrome"));
    settings.colorway = validColorway(object->getProperty("colorway"));
    settings.showRawPatchBytes = validBool(object->getProperty("showRawPatchBytes"), false);
    settings.resamplerDefault = validResampler(object->getProperty("resamplerDefault"));
    settings.reverbFullDefault = validBool(object->getProperty("reverbFullDefault"), true);
    settings.oscCleanDefault = validBool(object->getProperty("oscCleanDefault"), true);
    settings.filterSmoothDefault = validBool(object->getProperty("filterSmoothDefault"), true);
    settings.limiterDefault = validBool(object->getProperty("limiterDefault"), false);
    return settings;
}

bool writeSettings(std::initializer_list<std::pair<juce::String, juce::var>> values)
{
    const auto file = settingsFile();
    const bool exists = file.existsAsFile();
    bool valid = true;
    auto object = readObject(&valid);
    if (!valid)
        return false;
    if (!exists)
        setDefaults(*object);
    for (const auto& [key, value] : values)
        object->setProperty(key, value);
    return writeObject(*object);
}

bool saveAppSettings(const AppSettings& settings)
{
    return writeSettings({
        {"uiScale", settings.uiScale},
        {"gui", settings.gui},
        {"chrome", settings.chrome},
        {"colorway", settings.colorway},
        {"showRawPatchBytes", settings.showRawPatchBytes},
        {"resamplerDefault", settings.resamplerDefault},
        {"reverbFullDefault", settings.reverbFullDefault},
        {"oscCleanDefault", settings.oscCleanDefault},
        {"filterSmoothDefault", settings.filterSmoothDefault},
        {"limiterDefault", settings.limiterDefault},
    });
}

bool ensureSettingsFile()
{
    const auto file = settingsFile();
    if (!file.existsAsFile())
        return saveAppSettings(AppSettings{});

    bool valid = true;
    auto object = readObject(&valid);
    if (!valid)
        return false;

    const AppSettings defaults;
    bool changed = false;
    const auto addIfMissing = [&](const juce::Identifier& key, const juce::var& value) {
        if (!object->hasProperty(key)) {
            object->setProperty(key, value);
            changed = true;
        }
    };
    addIfMissing("uiScale", defaults.uiScale);
    addIfMissing("gui", defaults.gui);
    addIfMissing("chrome", defaults.chrome);
    addIfMissing("colorway", defaults.colorway);
    addIfMissing("showRawPatchBytes", defaults.showRawPatchBytes);
    addIfMissing("resamplerDefault", defaults.resamplerDefault);
    addIfMissing("reverbFullDefault", defaults.reverbFullDefault);
    addIfMissing("oscCleanDefault", defaults.oscCleanDefault);
    addIfMissing("filterSmoothDefault", defaults.filterSmoothDefault);
    addIfMissing("limiterDefault", defaults.limiterDefault);
    return changed ? writeObject(*object) : true;
}

bool writeFileAtomically(const juce::File& target, const void* data, std::size_t size)
{
    if (!target.getParentDirectory().createDirectory())
        return false;
    juce::TemporaryFile temp(target);
    {
        juce::FileOutputStream out(temp.getFile());
        if (!out.openedOk())
            return false;
        if (!out.write(data, size))
            return false;
        out.flush();
        if (out.getStatus().failed())
            return false;
    }
    return temp.overwriteTargetFileWithTemporary();
}

juce::String safeFileName(const juce::String& name)
{
    auto safe = name.trim();
    for (int i = 0; i < safe.length(); ++i) {
        const auto c = safe[i];
        if (c == '/' || c == '\\' || c == ':' || c == '*' || c == '?'
            || c == '"' || c == '<' || c == '>' || c == '|')
            safe = safe.replaceCharacter(c, '_');
    }
    while (safe.endsWithChar('.'))
        safe = safe.dropLastCharacters(1);
    return safe.isEmpty() ? "Untitled" : safe;
}

void setPathsForTesting(const juce::File& config, const juce::File& data)
{
    configOverride() = config;
    dataOverride() = data;
}

void clearPathsForTesting()
{
    configOverride().reset();
    dataOverride().reset();
}

} // namespace infekt::gui::paths
