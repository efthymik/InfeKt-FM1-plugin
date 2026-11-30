/* SPDX-License-Identifier: AGPL-3.0-only */
#include "AppSettings.h"

namespace infekt::gui::paths {

namespace {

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

} // namespace

juce::File configDir()
{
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

juce::String loadScaleMode()
{
    const auto file = settingsFile();
    if (!file.existsAsFile())
        return "auto";

    const auto parsed = juce::JSON::parse(file);
    if (auto* object = parsed.getDynamicObject())
        return object->getProperty("uiScale").toString().isEmpty()
            ? "auto" : object->getProperty("uiScale").toString();
    return "auto";
}

void saveScaleMode(const juce::String& mode)
{
    const auto dir = configDir();
    if (!dir.createDirectory())
        return;

    juce::DynamicObject::Ptr object = new juce::DynamicObject();
    object->setProperty("uiScale", mode);
    const auto json = juce::JSON::toString(juce::var(object.get()));

    /* (TemporaryFile writes a fresh file next to the target and renames it
     * over the target: a leftover from a crash is never appended to) */
    juce::TemporaryFile temp(settingsFile());
    {
        juce::FileOutputStream out(temp.getFile());
        if (!out.openedOk())
            return;
        out.writeText(json, false, false, "\n");
        out.flush();
        if (out.getStatus().failed())
            return;
    }
    temp.overwriteTargetFileWithTemporary();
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

} // namespace infekt::gui::paths
