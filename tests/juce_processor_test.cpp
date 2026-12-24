/* SPDX-License-Identifier: AGPL-3.0-only */
/* JUCE processor tests: settings/appearance, resampling, zoom, the patch
 * browser, bank import and the raw-bytes gate, plus render parity and the
 * editor snapshots. */
#include "juce/PluginProcessor.h"

#include "engine_host.h"
#include "gui/AppSettings.h"
#include "gui/BankImport.h"
#include "gui/Controls.h"
#include "gui/InfektEditor.h"
#include "gui/PatchBrowser.h"
#include "gui/ParamFormat.h"
#include "gui/Theme.h"
#include "init_patch.h"
#include "patch/patch.h"

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <vector>

namespace {

int failures = 0;

void check(bool ok, const char* what)
{
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

juce::File makeTestRoot()
{
    auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                    .getChildFile("infekt-juce-test-"
                                  + juce::String(juce::Time::currentTimeMillis()));
    root.deleteRecursively();
    root.createDirectory();
    return root;
}

void resetSettings()
{
    infekt::gui::paths::writeSettings({
        {"uiScale", "auto"},
        {"gui", "tactile"},
        {"chrome", "frameless-cards"},
        {"colorway", "cobalt"},
        {"showRawPatchBytes", false},
        {"resamplerDefault", 3},
        {"reverbFullDefault", true},
        {"oscCleanDefault", true},
        {"filterSmoothDefault", true},
        {"limiterDefault", false},
    });
}

juce::var readJson(const juce::File& file)
{
    return juce::JSON::parse(file);
}

bool jsonBool(const juce::var& root, const juce::String& key, bool fallback)
{
    if (auto* object = root.getDynamicObject()) {
        const auto value = object->getProperty(key);
        if (value.isBool())
            return static_cast<bool>(value);
    }
    return fallback;
}

juce::String jsonString(const juce::var& root, const juce::String& key)
{
    if (auto* object = root.getDynamicObject())
        return object->getProperty(key).toString();
    return {};
}

int jsonInt(const juce::var& root, const juce::String& key, int fallback)
{
    if (auto* object = root.getDynamicObject()) {
        const auto value = object->getProperty(key);
        if (value.isInt() || value.isDouble())
            return static_cast<int>(value);
    }
    return fallback;
}

void setChoice(infekt::InfektJuceProcessor& processor, const juce::String& id, int index)
{
    if (auto* p = processor.parameters().getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(static_cast<float>(index)));
}

int choiceIndex(infekt::InfektJuceProcessor& processor, const juce::String& id)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*>(
            processor.parameters().getParameter(id)))
        return p->getIndex();
    return -1;
}

void clickComponentAt(juce::Component& component, juce::Point<float> position)
{
    const auto now = juce::Time::getCurrentTime();
    juce::MouseEvent event(juce::Desktop::getInstance().getMainMouseSource(),
                           position,
                           juce::ModifierKeys::leftButtonModifier,
                           1.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                           &component, &component,
                           now, position, now, 1, false);
    component.mouseDown(event);
}

juce::Button* findButton(juce::Component& root, const juce::String& text)
{
    for (int i = 0; i < root.getNumChildComponents(); ++i) {
        auto* child = root.getChildComponent(i);
        if (auto* button = dynamic_cast<juce::Button*>(child)) {
            if (button->getButtonText() == text)
                return button;
        }
        if (auto* found = findButton(*child, text))
            return found;
    }
    return nullptr;
}

juce::Component* findComponentWithID(juce::Component& root, const juce::String& id)
{
    if (root.getComponentID() == id)
        return &root;
    for (int i = 0; i < root.getNumChildComponents(); ++i)
        if (auto* found = findComponentWithID(*root.getChildComponent(i), id))
            return found;
    return nullptr;
}

infekt::gui::ParamControl* findParamControl(juce::Component& root, const juce::String& id)
{
    if (auto* control = dynamic_cast<infekt::gui::ParamControl*>(&root))
        if (juce::String(control->spec().id) == id)
            return control;
    for (int i = 0; i < root.getNumChildComponents(); ++i)
        if (auto* found = findParamControl(*root.getChildComponent(i), id))
            return found;
    return nullptr;
}

bool writePatchFile(const juce::File& file, const infekt::Patch& patch,
                    uint8_t bank = 1, uint8_t program = 0)
{
    infekt::ParsedPatch parsed;
    parsed.patch = patch;
    parsed.bank = bank;
    parsed.program = program;
    parsed.checksumOk = true;
    parsed.source = "test";
    const auto bytes = infekt::PatchFile::writeSingle(parsed, true);
    return infekt::gui::paths::writeFileAtomically(file, bytes.data(), bytes.size());
}

infekt::Patch loudPatch()
{
    infekt::Patch patch;
    std::copy(INIT_PATCH, INIT_PATCH + 256, patch.bytes.begin());
    patch.bytes[17] = 127; patch.bytes[18] = 0; patch.bytes[19] = 0;
    patch.bytes[22] = 127; patch.bytes[23] = 0; patch.bytes[24] = 0;
    patch.bytes[25] = 64; patch.bytes[26] = 80;
    patch.bytes[33] = 64; patch.bytes[34] = 0; patch.bytes[35] = 0; patch.bytes[36] = 127;
    patch.bytes[37] = 0; patch.bytes[38] = 0;
    patch.bytes[91] = 127; patch.bytes[10] = 64;
    patch.bytes[112] = 0; patch.bytes[113] = 0;
    patch.bytes[59] = 0; patch.bytes[60] = 64; patch.bytes[61] = 127; patch.bytes[63] = 0;
    patch.bytes[97] = 7; patch.bytes[98] = 48; patch.bytes[99] = 127;
    for (int i = 0; i < 8; ++i)
        patch.shim[static_cast<std::size_t>(i)] = infekt::kShimDefaults[i];
    patch.routes = {};
    patch.wGlide = infekt::kShimDefaultWGlide;
    patch.hasExtension = false;
    return patch;
}

void testFirstEditorOpenCreatesSettings()
{
    const auto file = infekt::gui::paths::settingsFile();
    file.deleteFile();
    infekt::InfektJuceProcessor processor;
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        check(editor != nullptr, "first-open editor created");
        check(file.existsAsFile(), "first editor open creates settings.json");
    }
    const auto defaults = infekt::gui::paths::loadAppSettings();
    check(defaults.gui == "tactile" && defaults.chrome == "frameless-cards"
              && defaults.colorway == "cobalt" && defaults.uiScale == "auto"
              && defaults.resamplerDefault == 3 && !defaults.showRawPatchBytes
              && defaults.reverbFullDefault && defaults.oscCleanDefault
              && defaults.filterSmoothDefault && !defaults.limiterDefault,
          "first editor open writes the defaults");
}

void testSettingsAndAppearance()
{
    const auto file = infekt::gui::paths::settingsFile();
    file.deleteFile();

    const auto missing = infekt::gui::paths::loadAppSettings();
    check(missing.uiScale == "auto", "missing settings use AUTO");
    check(missing.gui == "tactile", "missing settings use tactile");
    check(missing.chrome == "frameless-cards", "missing settings use frameless-cards");
    check(missing.colorway == "cobalt", "missing settings use cobalt");
    check(!missing.showRawPatchBytes, "missing settings hide the raw page");
    check(missing.resamplerDefault == 3, "missing settings use High resampling");
    check(missing.reverbFullDefault, "missing settings use full-rate reverb");
    check(missing.oscCleanDefault, "missing settings use clean oscillators");
    check(missing.filterSmoothDefault, "missing settings use smooth filter knobs");
    check(!missing.limiterDefault, "missing settings keep the limiter off");

    check(infekt::gui::paths::ensureSettingsFile(), "first open creates settings.json");
    check(file.existsAsFile(), "settings.json exists after the first open");
    check(file.loadFileAsString().contains("\n"), "settings.json is written formatted");
    const auto created = readJson(file);
    check(jsonString(created, "gui") == "tactile", "created gui key");
    check(jsonString(created, "chrome") == "frameless-cards", "created chrome key");
    check(jsonString(created, "colorway") == "cobalt", "created colorway key");
    check(!jsonBool(created, "showRawPatchBytes", true), "created raw flag");
    check(jsonString(created, "uiScale") == "auto", "created ui key");
    check(jsonBool(created, "reverbFullDefault", false), "created full-rate reverb default");
    check(jsonBool(created, "oscCleanDefault", false), "created clean oscillator default");
    check(jsonBool(created, "filterSmoothDefault", false), "created smooth filter default");
    check(!jsonBool(created, "limiterDefault", true), "created limiter default is off");

    file.replaceWithText(
        "{\"uiScale\":\"125\",\"gui\":\"flat\",\"chrome\":\"hairlines\","
        "\"colorway\":\"virus-red\",\"showRawPatchBytes\":true,"
        "\"resamplerDefault\":1,\"custom\":\"keep\"}");
    check(infekt::gui::paths::writeSettings({{"resamplerDefault", 3}}),
          "settings read-modify-write");
    const auto updated = readJson(file);
    check(jsonString(updated, "custom") == "keep", "unknown settings keys preserved");
    check(jsonString(updated, "gui") == "flat", "gui preserved");
    check(jsonString(updated, "chrome") == "hairlines", "other settings keys preserved");
    check(jsonString(updated, "uiScale") == "125", "uiScale preserved");
    const auto changed = infekt::gui::paths::loadAppSettings();
    check(changed.gui == "flat", "flat gui loads");
    check(changed.resamplerDefault == 3, "changed resampler default");

    file.replaceWithText(
        "{\"uiScale\":\"huge\",\"gui\":\"bogus\",\"chrome\":\"bogus\","
        "\"colorway\":\"nope\",\"showRawPatchBytes\":\"yes\","
        "\"resamplerDefault\":9,\"reverbFullDefault\":\"yes\","
        "\"oscCleanDefault\":0,\"filterSmoothDefault\":null,"
        "\"limiterDefault\":\"yes\"}");
    const auto invalid = infekt::gui::paths::loadAppSettings();
    check(invalid.uiScale == "auto", "invalid uiScale falls back");
    check(invalid.gui == "tactile", "invalid gui falls back");
    check(invalid.chrome == "frameless-cards", "invalid chrome falls back");
    check(invalid.colorway == "cobalt", "invalid colorway falls back");
    check(!invalid.showRawPatchBytes, "invalid raw flag falls back");
    check(invalid.resamplerDefault == 3, "invalid resampler falls back");
    check(invalid.reverbFullDefault, "invalid reverb full default falls back");
    check(invalid.oscCleanDefault, "invalid osc clean default falls back");
    check(invalid.filterSmoothDefault, "invalid filter smooth default falls back");
    check(!invalid.limiterDefault, "invalid limiter default falls back");
    check(file.existsAsFile(), "invalid settings are not overwritten by a read");

    const auto invalidText = file.loadFileAsString();
    check(infekt::gui::paths::ensureSettingsFile(),
          "invalid values do not block settings check");
    check(file.loadFileAsString() == invalidText,
          "settings migration does not rewrite present invalid values");

    file.replaceWithText("{\"uiScale\":\"125\",\"custom\":\"keep\"}");
    check(infekt::gui::paths::ensureSettingsFile(),
          "partial settings file is migrated");
    const auto migrated = readJson(file);
    check(jsonString(migrated, "uiScale") == "125",
          "settings migration keeps existing uiScale");
    check(jsonString(migrated, "custom") == "keep",
          "settings migration keeps unknown keys");
    check(jsonString(migrated, "gui") == "tactile",
          "settings migration adds tactile gui");
    check(jsonString(migrated, "chrome") == "frameless-cards",
          "settings migration adds frameless-cards chrome");
    check(jsonString(migrated, "colorway") == "cobalt",
          "settings migration adds cobalt colorway");
    check(!jsonBool(migrated, "showRawPatchBytes", true),
          "settings migration adds raw flag off");
    check(jsonInt(migrated, "resamplerDefault", -1) == 3,
          "settings migration adds High resampling default");
    check(jsonBool(migrated, "reverbFullDefault", false),
          "settings migration adds full-rate reverb default");
    check(jsonBool(migrated, "oscCleanDefault", false),
          "settings migration adds clean oscillator default");
    check(jsonBool(migrated, "filterSmoothDefault", false),
          "settings migration adds smooth filter default");
    check(!jsonBool(migrated, "limiterDefault", true),
          "settings migration adds limiter default off");

    file.replaceWithText("{\"gui\":\"flat\",\"colorway\":\"virus-red\"}");
    check(infekt::gui::paths::ensureSettingsFile(),
          "partial themed settings file is migrated");
    const auto themed = readJson(file);
    check(jsonString(themed, "gui") == "flat",
          "settings migration preserves flat gui");
    check(jsonString(themed, "colorway") == "virus-red",
          "settings migration preserves virus-red colorway");
    check(jsonString(themed, "chrome") == "frameless-cards",
          "settings migration adds missing chrome for flat");

    const juce::String corrupt = "{\"broken\":";
    file.replaceWithText(corrupt);
    check(!infekt::gui::paths::ensureSettingsFile(),
          "corrupt settings are not reported as migrated");
    check(file.loadFileAsString() == corrupt,
          "corrupt settings file is left untouched by migration");
    check(!infekt::gui::paths::writeSettings({{"resamplerDefault", 3}}),
          "settings write refuses a corrupt file");
    check(file.loadFileAsString() == corrupt,
          "corrupt settings file is left untouched by write");
    const auto corruptLoaded = infekt::gui::paths::loadAppSettings();
    check(corruptLoaded.gui == "tactile"
              && corruptLoaded.colorway == "cobalt"
              && corruptLoaded.resamplerDefault == 3
              && corruptLoaded.reverbFullDefault && corruptLoaded.oscCleanDefault
              && corruptLoaded.filterSmoothDefault && !corruptLoaded.limiterDefault,
          "corrupt settings fall back to defaults in memory");
    file.deleteFile();

    using namespace infekt::gui;
    const auto quiet = resolveAppearance("quiet-frames", "cobalt");
    check(quiet.skin == Skin::flat, "two-argument appearance is flat");
    check(quiet.chrome.fill && quiet.chrome.border && quiet.chrome.headerFill
              && quiet.chrome.headerRule && quiet.chrome.rowSeparators,
          "quiet-frames chrome flags");
    const auto cards = resolveAppearance("frameless-cards", "virus-red");
    check(cards.chrome.fill && !cards.chrome.border && !cards.chrome.headerFill
              && cards.chrome.headerRule && !cards.chrome.rowSeparators,
          "frameless-cards chrome flags");
    check(cards.palette.accent == virusRedPalette().accent, "virus-red palette");
    check(cards.palette.ledOn == virusRedPalette().ledOn, "virus-red LED role");
    const auto lines = resolveAppearance("hairlines", "cobalt");
    check(!lines.chrome.fill && !lines.chrome.border && !lines.chrome.headerFill
              && lines.chrome.headerRule && !lines.chrome.rowSeparators,
          "hairlines chrome flags");
    const auto fallback = resolveAppearance("unknown", "unknown");
    check(fallback.chrome.fill && !fallback.chrome.border
              && !fallback.chrome.headerFill,
          "unknown chrome falls back to cards");
    check(fallback.palette.accent == cobaltPalette().accent,
          "unknown colorway falls back to cobalt");

    const auto tactileCobalt = resolveAppearance("tactile", "quiet-frames", "cobalt");
    check(tactileCobalt.skin == Skin::tactile, "tactile skin selected");
    check(tactileCobalt.palette.accent == cobaltPalette().accent,
          "tactile cobalt accent");
    check(tactileCobalt.palette.panel == juce::Colour(0xff242424u),
          "tactile neutral panel");
    check(tactileCobalt.palette.buttonLine == juce::Colour(0xff0d0d0du),
          "tactile button outline");

    const auto tactileRed = resolveAppearance("tactile", "frameless-cards", "virus-red");
    check(tactileRed.skin == Skin::tactile, "tactile red skin selected");
    check(tactileRed.palette.accent == juce::Colour(0xffff3b30u),
          "tactile red accent");
    check(tactileRed.palette.ledOn == tactileRed.palette.accent,
          "tactile red LED uses the accent");
    check(tactileRed.palette.panel == tactileCobalt.palette.panel,
          "tactile colorway leaves the panel neutral");
    check(tactileRed.palette.button == tactileCobalt.palette.button,
          "tactile colorway leaves button faces neutral");
    check(tactileRed.palette.wellText == juce::Colour(0xfff2f2f2u),
          "tactile red control text is white");
    check(tactileRed.palette.value == juce::Colour(0xfff2f2f2u),
          "tactile red knob values are white");
    check(tactileRed.palette.lcdSource == juce::Colour(0xfff2f2f2u),
          "tactile red LCD source is white");
    check(tactileRed.palette.edited == juce::Colour(0xffffb454u),
          "tactile red edited indicator");

    resetSettings();
}

void testResamplingDefaultsAndState()
{
    infekt::gui::paths::writeSettings({{"resamplerDefault", 0}});
    {
        infekt::InfektJuceProcessor seeded;
        check(choiceIndex(seeded, "resampler") == 0,
              "new processor seeds resampling from settings");
    }
    resetSettings();

    infekt::gui::paths::writeSettings({
        {"reverbFullDefault", false},
        {"oscCleanDefault", false},
        {"filterSmoothDefault", false},
    });
    {
        infekt::InfektJuceProcessor seeded;
        check(seeded.parameters().getRawParameterValue("reverbFull")->load() < 0.5f,
              "new processor seeds Reverb Full from settings");
        check(seeded.parameters().getRawParameterValue("oscClean")->load() < 0.5f,
              "new processor seeds Osc Clean from settings");
        check(seeded.parameters().getRawParameterValue("filterSmooth")->load() < 0.5f,
              "new processor seeds Filter Smooth from settings");
    }
    resetSettings();

    {
        infekt::InfektJuceProcessor probe;
        auto* p = probe.parameters().getParameter("limiter");
        check(p != nullptr, "limiter parameter exists");
        check(dynamic_cast<juce::AudioParameterBool*>(p) != nullptr,
              "limiter is a boolean parameter");
        check(p != nullptr && !p->isAutomatable(),
              "limiter parameter is not automatable (own GUI toggle)");

        probe.prepareToPlay(48000.0, 128);
        const int offLatency = probe.getLatencySamples();
        const int lookahead = infekt::EngineHost::lookaheadFrames(48000.0);
        if (auto* limiter = probe.parameters().getParameter("limiter"))
            limiter->setValueNotifyingHost(1.0f);
        check(probe.getLatencySamples() == offLatency + lookahead,
              "limiter on reports the added look-ahead latency");
        if (auto* limiter = probe.parameters().getParameter("limiter"))
            limiter->setValueNotifyingHost(0.0f);
        check(probe.getLatencySamples() == offLatency,
              "limiter off returns to the base latency");
    }
    infekt::gui::paths::writeSettings({{"limiterDefault", true}});
    {
        infekt::InfektJuceProcessor seeded;
        check(seeded.parameters().getRawParameterValue("limiter")->load() >= 0.5f,
              "new processor seeds Limiter on from settings");
    }
    infekt::gui::paths::writeSettings({{"limiterDefault", false}});
    {
        infekt::InfektJuceProcessor seeded;
        check(seeded.parameters().getRawParameterValue("limiter")->load() < 0.5f,
              "new processor seeds Limiter off from settings");
    }
    resetSettings();

    juce::MemoryBlock offState;
    {
        infekt::InfektJuceProcessor source;
        source.prepareToPlay(48000.0, 128);
        setChoice(source, "resampler", 0);
        source.getStateInformation(offState);
    }
    {
        infekt::InfektJuceProcessor restored;
        restored.setStateInformation(offState.getData(), static_cast<int>(offState.getSize()));
        check(choiceIndex(restored, "resampler") == 0, "state restores Off");
        restored.prepareToPlay(48000.0, 128);
        check(restored.engineSampleRate() == 48000.0, "Off runs at the host rate");
        check(restored.getLatencySamples()
                  == infekt::EngineHost::latencyFor(48000.0, 0),
              "Off latency after state restore");
    }

    juce::MemoryBlock lowState;
    {
        infekt::InfektJuceProcessor source;
        source.prepareToPlay(48000.0, 128);
        setChoice(source, "resampler", 1);
        source.getStateInformation(lowState);
    }
    {
        infekt::InfektJuceProcessor restored;
        restored.setStateInformation(lowState.getData(), static_cast<int>(lowState.getSize()));
        check(choiceIndex(restored, "resampler") == 1, "state restores Low");
        restored.prepareToPlay(48000.0, 128);
        check(restored.engineSampleRate() == 44100.0, "Low runs at 44.1 kHz");
        check(restored.getLatencySamples()
                  == infekt::EngineHost::latencyFor(48000.0, 1),
              "Low latency after state restore");
    }
    resetSettings();
}

void testZoomAndDefaults()
{
    juce::File settings = infekt::gui::paths::settingsFile();
    settings.deleteFile();
    resetSettings();
    infekt::gui::paths::writeSettings({{"uiScale", "110"}});

    infekt::InfektJuceProcessor processor;
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        check(editor != nullptr, "editor created for zoom test");
        check(editor->getWidth() == 1232 && editor->getHeight() == 682,
              "fresh editor uses saved 110% default");
        if (auto* infektEditor = dynamic_cast<infekt::gui::InfektEditor*>(editor.get())) {
            infektEditor->applyScale("125");
            check(editor->getWidth() == 1400 && editor->getHeight() == 775,
                  "applyScale applies 125%");
        }
    }
    {
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        check(editor->getWidth() == 1400 && editor->getHeight() == 775,
              "reopened editor keeps the session zoom");
        setChoice(processor, "resampler", 2);
        if (auto* p = processor.parameters().getParameter("reverbFull"))
            p->setValueNotifyingHost(0.0f);
        if (auto* p = processor.parameters().getParameter("oscClean"))
            p->setValueNotifyingHost(0.0f);
        if (auto* p = processor.parameters().getParameter("filterSmooth"))
            p->setValueNotifyingHost(1.0f);
        if (auto* p = processor.parameters().getParameter("limiter"))
            p->setValueNotifyingHost(1.0f);
        if (auto* save = findButton(*editor, "SAVE DEFAULTS"))
            save->onClick();
        else
            check(false, "SAVE DEFAULTS button found");
    }

    const auto saved = infekt::gui::paths::loadAppSettings();
    check(saved.uiScale == "125", "SAVE DEFAULTS writes the zoom");
    check(saved.resamplerDefault == 2, "SAVE DEFAULTS writes the resampler");
    check(!saved.reverbFullDefault, "SAVE DEFAULTS writes Reverb Full default");
    check(!saved.oscCleanDefault, "SAVE DEFAULTS writes Osc Clean default");
    check(saved.filterSmoothDefault, "SAVE DEFAULTS writes Filter Smooth default");
    check(saved.limiterDefault, "SAVE DEFAULTS writes Limiter default");

    {
        infekt::InfektJuceProcessor fresh;
        check(fresh.parameters().getRawParameterValue("reverbFull")->load() < 0.5f,
              "new instance starts from saved Reverb Full default");
        check(fresh.parameters().getRawParameterValue("oscClean")->load() < 0.5f,
              "new instance starts from saved Osc Clean default");
        check(fresh.parameters().getRawParameterValue("filterSmooth")->load() >= 0.5f,
              "new instance starts from saved Filter Smooth default");
        check(fresh.parameters().getRawParameterValue("limiter")->load() >= 0.5f,
              "new instance starts from saved Limiter default");
        std::unique_ptr<juce::AudioProcessorEditor> editor(fresh.createEditor());
        check(editor->getWidth() == 1400 && editor->getHeight() == 775,
              "new instance starts from the saved zoom default");
    }
    resetSettings();
}

void testPatchBrowser()
{
    using namespace infekt::gui;
    const auto root = paths::patchesDir();
    root.deleteRecursively();
    root.createDirectory();

    const auto bass = root.getChildFile("Bass Station");
    check(bass.createDirectory(), "browser test folder created");
    const auto vintage = root.getChildFile("Vintage Leads");
    check(vintage.createDirectory(), "browser test folder created");

    infekt::InfektJuceProcessor processor;
    for (int i = 0; i < 3; ++i)
        check(writePatchFile(vintage.getChildFile(juce::String(i + 1).paddedLeft('0', 3)
                                                  + " Patch.syx"),
                             processor.factoryBank().bank(0).slots[static_cast<std::size_t>(i)]),
              "browser test patch written");
    check(writePatchFile(root.getChildFile("Loose.syx"),
                         processor.factoryBank().bank(1).slots[0]),
          "loose browser patch written");

    PatchBrowser browser(processor);
    int loads = 0;
    browser.onPatchLoaded = [&loads] { ++loads; };
    browser.show();
    check(browser.isVisible(), "browser shows");
    if (auto* user = findButton(browser, "USER"))
        user->onClick();
    else
        check(false, "browser USER tab found");

    check(browser.visibleRowCount() == 3, "USER root has two folders and a loose patch");
    if (browser.visibleRowCount() == 3) {
        check(browser.rowInfo(0).kind == PatchBrowser::RowKind::folder
                  && browser.rowInfo(0).label == "Bass Station",
              "folders sort first");
        check(browser.rowInfo(1).label == "Vintage Leads"
                  && browser.rowInfo(1).detail == "3 PATCHES",
              "folder patch count");
        check(browser.rowInfo(2).kind == PatchBrowser::RowKind::patch,
              "loose patch follows the folders");
    }

    browser.activateRow(1);
    check(browser.insideUserFolder(), "folder entered");
    check(browser.breadcrumb() == "USER / VINTAGE LEADS", "folder breadcrumb");
    check(browser.visibleRowCount() == 4
              && browser.rowInfo(0).kind == PatchBrowser::RowKind::back,
          "BACK row inside a folder");
    browser.activateRow(0);
    check(!browser.insideUserFolder(), "BACK returns to the USER root");

    browser.rowClicked(2, false, 1);
    check(loads == 1, "single click loads a patch");
    check(browser.rowInfo(2).current, "loaded patch row is current");
    browser.rowClicked(2, false, 2);
    check(loads == 1, "second click of a double-click does not reload");

    browser.dismissIfClickOutside({0, 0});
    check(!browser.isVisible(), "outside click hides the browser");

    browser.show();
    if (auto* user = findButton(browser, "USER"))
        user->onClick();
    browser.activateRow(1);
    check(browser.insideUserFolder(), "folder re-entered for deletion test");
    vintage.deleteRecursively();
    browser.refresh();
    check(!browser.insideUserFolder(), "missing folder resets to the USER root");
    check(browser.breadcrumb() == "USER", "reset breadcrumb");

    /* A loose multi-patch bank is a bank row, never a single loadable patch:
     * loading it as one patch and saving would destroy the rest of the bank. */
    {
        std::vector<infekt::ParsedPatch> items;
        for (int i = 0; i < 2; ++i) {
            infekt::ParsedPatch parsed;
            parsed.patch = processor.factoryBank().bank(0).slots[static_cast<std::size_t>(i)];
            parsed.bank = 1;
            parsed.program = static_cast<uint8_t>(i);
            parsed.checksumOk = true;
            parsed.source = "test";
            items.push_back(std::move(parsed));
        }
        const auto bytes = infekt::PatchFile::writeBank(items);
        check(paths::writeFileAtomically(root.getChildFile("Loose Bank.syx"),
                                         bytes.data(), bytes.size()),
              "loose multi-patch bank written");
        browser.refresh();

        int bankRow = -1;
        for (int row = 0; row < browser.visibleRowCount(); ++row)
            if (browser.rowInfo(row).kind == PatchBrowser::RowKind::bank) {
                bankRow = row;
                break;
            }
        check(bankRow >= 0, "loose bank is a bank row, not a patch");

        int imports = 0;
        browser.onBankFileImport = [&imports](const juce::File&) { ++imports; };
        if (bankRow >= 0)
            browser.activateRow(bankRow);
        check(imports == 1, "bank row activates import");
    }

    browser.hide();
}

void testUserPatchStepping()
{
    using namespace infekt::gui;
    const auto root = paths::patchesDir();
    root.deleteRecursively();
    root.createDirectory();
    const auto bank = root.getChildFile("Selected Bank");
    check(bank.createDirectory(), "user stepping bank folder created");

    infekt::InfektJuceProcessor processor;
    const auto& patches = processor.factoryBank().bank(0).slots;
    check(writePatchFile(bank.getChildFile("001 First.syx"), patches[0]),
          "user stepping patch 1 written");
    check(writePatchFile(bank.getChildFile("002 Second.syx"), patches[1]),
          "user stepping patch 2 written");
    check(writePatchFile(bank.getChildFile("003 Third.syx"), patches[2]),
          "user stepping patch 3 written");

    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    auto* infektEditor = dynamic_cast<InfektEditor*>(editor.get());
    check(infektEditor != nullptr, "editor created for user stepping");
    if (!infektEditor)
        return;

    infektEditor->showPatchBrowser();
    auto* browser = dynamic_cast<PatchBrowser*>(
        findComponentWithID(*editor, "patchBrowser"));
    check(browser != nullptr, "browser found for user stepping");
    if (!browser)
        return;

    if (auto* user = findButton(*browser, "USER"))
        user->onClick();
    else
        check(false, "USER tab found for user stepping");
    check(browser->visibleRowCount() == 1, "user stepping root has one bank");
    browser->activateRow(0);
    check(browser->insideUserFolder(), "user stepping bank entered");
    check(browser->visibleRowCount() == 4, "user stepping bank has BACK and three patches");
    browser->activateRow(2);   // 002 Second

    infekt::Patch selected;
    processor.getCurrentPatch(selected);
    check(selected == patches[1], "selected the middle user patch");
    check(processor.getSourceBank() == infekt::InfektJuceProcessor::kSourceUser,
          "selected patch has the USER source");

    infektEditor->hidePatchBrowser();
    auto* patchDisplay = findComponentWithID(*editor, "patchDisplay");
    check(patchDisplay != nullptr, "patch display found");
    if (!patchDisplay)
        return;
    const float cy = static_cast<float>(patchDisplay->getHeight()) * 0.5f;
    const auto clickNext = [&] { clickComponentAt(*patchDisplay, { patchDisplay->getWidth() - 17.0f, cy }); };
    const auto clickPrev = [&] { clickComponentAt(*patchDisplay, { patchDisplay->getWidth() - 35.0f, cy }); };

    clickNext();
    infekt::Patch afterNext;
    processor.getCurrentPatch(afterNext);
    check(afterNext == patches[2], "next walks to the next user patch, not the factory bank");

    clickPrev();
    infekt::Patch afterPrev;
    processor.getCurrentPatch(afterPrev);
    check(afterPrev == patches[1], "previous walks back within the user bank");

    clickPrev();
    infekt::Patch afterWrap;
    processor.getCurrentPatch(afterWrap);
    check(afterWrap == patches[0], "previous wraps inside the user bank");

    /* Closing and reopening the editor must not lose the user bank's file:
     * the processor keeps it, not the editor. */
    editor.reset();
    editor.reset(processor.createEditor());
    infektEditor = dynamic_cast<InfektEditor*>(editor.get());
    check(infektEditor != nullptr, "editor recreated for user stepping");
    if (!infektEditor)
        return;
    patchDisplay = findComponentWithID(*editor, "patchDisplay");
    check(patchDisplay != nullptr, "patch display found after editor reopen");
    if (!patchDisplay)
        return;
    clickComponentAt(*patchDisplay, { patchDisplay->getWidth() - 17.0f,
                                      static_cast<float>(patchDisplay->getHeight()) * 0.5f });
    infekt::Patch afterReopen;
    processor.getCurrentPatch(afterReopen);
    check(afterReopen == patches[1],
          "next after editor reopen stays in the user bank");
}

void testBankImport()
{
    using namespace infekt::gui;
    const auto root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                          .getChildFile("infekt-bank-test-"
                                        + juce::String(juce::Time::currentTimeMillis()));
    root.deleteRecursively();
    root.createDirectory();

    const auto factoryFile = juce::File(INFEKT_FACTORY_DIR)
                                 .getChildFile("factory_InfeKt_A_001-128.syx");
    juce::MemoryBlock data;
    check(factoryFile.loadFileAsData(data), "factory bank readable for import test");
    const auto parsed = infekt::PatchFile::parse(
        static_cast<const uint8_t*>(data.getData()),
        static_cast<std::size_t>(data.getSize()), "factory");
    check(parsed.patches.size() == 128, "factory bank parses for import");

    const auto written = writeBankFolder(parsed.patches, root, "Vintage Leads");
    check(written.ok(), "bank folder written");
    check(written.folder.getFileName() == "Vintage Leads", "bank folder name");
    check(written.files.size() == 128, "bank folder file count");
    check(written.files.front().getFileName() == "001 j0kr waves.syx",
          "bank file naming");

    bool allMatch = true;
    bool extensionKept = false;
    for (std::size_t i = 0; i < written.files.size() && i < parsed.patches.size(); ++i) {
        juce::MemoryBlock bytes;
        if (!written.files[i].loadFileAsData(bytes)) {
            allMatch = false;
            continue;
        }
        const auto reloaded = infekt::PatchFile::parse(
            static_cast<const uint8_t*>(bytes.getData()),
            static_cast<std::size_t>(bytes.getSize()), "reload");
        if (reloaded.patches.size() != 1
            || !(reloaded.patches.front().patch == parsed.patches[i].patch))
            allMatch = false;
        if (i == 0 && reloaded.patches.front().patch.hasExtension)
            extensionKept = true;
    }
    check(allMatch, "split bank reloads with identical patches");
    check(extensionKept, "split bank keeps a non-default extension");

    const auto collision = writeBankFolder(parsed.patches, root, "Vintage Leads");
    check(collision.ok() && collision.folder.getFileName() == "Vintage Leads (2)",
          "bank folder collision uses a suffix");
    check(parsed.extensionFrames > 0, "factory bank has extension frames");

    const auto singleFile = root.getChildFile("Single.syx");
    check(writePatchFile(singleFile, parsed.patches.front().patch), "single patch file");
    const int beforeSingle = root.findChildFiles(juce::File::findDirectories, false, "*").size();
    const auto single = importPatchFile(singleFile, root);
    check(single.status == ImportResult::Status::single, "single import stays load-only");
    check(root.findChildFiles(juce::File::findDirectories, false, "*").size() == beforeSingle,
          "single import creates no folder");

    std::vector<uint8_t> multi = {0xf0, 0x00, 0x20, 0x33, 0x01, 0x00, 0x11, 0x00, 0x00, 0xf7};
    const auto multiFile = root.getChildFile("Multi.syx");
    check(infekt::gui::paths::writeFileAtomically(multiFile, multi.data(), multi.size()),
          "multi dump file written");
    const int beforeMulti = root.findChildFiles(juce::File::findDirectories, false, "*").size();
    const auto multiResult = importPatchFile(multiFile, root);
    check(multiResult.status == ImportResult::Status::unsupportedMulti,
          "0x11 multi dump is reported unsupported");
    check(root.findChildFiles(juce::File::findDirectories, false, "*").size() == beforeMulti,
          "unsupported multi creates no folder");

    /* A failed write must not leave a partial bank behind. */
    {
        int writes = 0;
        const auto failed = writeBankFolder(
            parsed.patches, root, "Broken Bank",
            [&writes](const juce::File& file, const uint8_t* bytes, std::size_t size) {
                if (++writes == 2)
                    return false;
                return infekt::gui::paths::writeFileAtomically(file, bytes, size);
            });
        check(!failed.ok(), "failed bank write reports an error");
        check(!root.getChildFile("Broken Bank").exists(),
              "failed bank leaves no final folder");
        bool tempLeft = false;
        for (const auto& dir : root.findChildFiles(juce::File::findDirectories, false, "*"))
            if (dir.getFileName().startsWith("Broken Bank.tmp"))
                tempLeft = true;
        check(!tempLeft, "failed bank leaves no temporary folder");
    }

    root.deleteRecursively();
}

void testProcessorRobustness()
{
    infekt::InfektJuceProcessor processor;
    processor.prepareToPlay(44100.0, 128);
    check(processor.loadInitPatch(), "robustness init patch loads");

    /* Decay 127 / FREE shimmer must report an unbounded tail. */
    if (auto* decay = processor.parameters().getParameter("p116")) {
        decay->setValueNotifyingHost(1.0f);
        check(processor.getTailLengthSeconds()
                  == std::numeric_limits<double>::max(),
              "held reverb decay reports an unbounded tail");
        decay->setValueNotifyingHost(0.0f);
    }
    if (auto* tail = processor.parameters().getParameter("s6")) {
        tail->setValueNotifyingHost(tail->convertTo0to1(1.0f));
        check(processor.getTailLengthSeconds()
                  == std::numeric_limits<double>::max(),
              "FREE shimmer reports an unbounded tail");
        tail->setValueNotifyingHost(tail->convertTo0to1(0.0f));
    }

    /* A note held across a bypass must not come back after unbypass. */
    juce::AudioBuffer<float> buffer(2, 128);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 100.0f / 127.0f), 0);
    auto render = [&](int blocks) {
        double energy = 0.0;
        for (int b = 0; b < blocks; ++b) {
            buffer.clear();
            processor.processBlock(buffer, midi);
            midi.clear();
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                energy += static_cast<double>(buffer.getSample(0, i)) * buffer.getSample(0, i)
                        + static_cast<double>(buffer.getSample(1, i)) * buffer.getSample(1, i);
        }
        return energy;
    };
    /* Energy once the release has had time to finish: a stuck voice stays. */
    auto renderTail = [&](int blocks) {
        double last = 0.0;
        for (int b = 0; b < blocks; ++b) {
            buffer.clear();
            processor.processBlock(buffer, midi);
            midi.clear();
            last = 0.0;
            for (int i = 0; i < buffer.getNumSamples(); ++i)
                last += static_cast<double>(buffer.getSample(0, i)) * buffer.getSample(0, i)
                      + static_cast<double>(buffer.getSample(1, i)) * buffer.getSample(1, i);
        }
        return last;
    };

    check(render(4) > 0.0, "note sounds before bypass");
    if (auto* bypass = processor.parameters().getParameter("bypass")) {
        bypass->setValueNotifyingHost(1.0f);
        check(render(1) == 0.0, "bypassed output is silent");
        bypass->setValueNotifyingHost(0.0f);
        check(renderTail(32) < 1e-9, "held note is cleared when bypass ends");
    }

    midi.addEvent(juce::MidiMessage::noteOn(1, 62, 100.0f / 127.0f), 0);
    check(render(4) > 0.0, "note sounds before host bypass");
    buffer.clear();
    juce::MidiBuffer ignored;
    processor.processBlockBypassed(buffer, ignored);
    check(renderTail(32) < 1e-9, "held note is cleared when host bypass ends");
}

void testLoudChordAndMeters()
{
    infekt::InfektJuceProcessor processor;
    processor.prepareToPlay(44100.0, 128);
    check(processor.loadPatch(loudPatch(), infekt::InfektJuceProcessor::kSourceUser, -1),
          "loud chord patch loads");

    juce::AudioBuffer<float> buffer(2, 128);
    juce::MidiBuffer midi;
    for (int note : {36, 48, 55, 60, 64})
        midi.addEvent(juce::MidiMessage::noteOn(1, note, 1.0f), 0);

    float overall = 0.0f;
    bool lastMeterOk = false;
    for (int block = 0; block < 64; ++block) {
        buffer.clear();
        processor.processBlock(buffer, midi);
        midi.clear();
        float peakL = 0.0f, peakR = 0.0f;
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            peakL = juce::jmax(peakL, std::fabs(buffer.getSample(0, i)));
            peakR = juce::jmax(peakR, std::fabs(buffer.getSample(1, i)));
        }
        overall = juce::jmax(overall, juce::jmax(peakL, peakR));
        const auto meter = processor.outputMeter();
        lastMeterOk = meter.peakL == peakL && meter.peakR == peakR;
    }
    check(overall > 1.0f, "loud chord exceeds 1.0 without internal clipping");
    const auto meter = processor.outputMeter();
    check(lastMeterOk, "processor meter matches the host-rate block peak");
    check(meter.holdL > 1.0f && meter.holdR > 1.0f, "meter peak hold reports above 0 dBFS");
    check(meter.clipL && meter.clipR, "meter clip state latches above 0 dBFS");

    /* Bypass is silent and resets the meter. */
    if (auto* bypass = processor.parameters().getParameter("bypass"))
        bypass->setValueNotifyingHost(1.0f);
    buffer.clear();
    juce::MidiBuffer ignored;
    processor.processBlock(buffer, ignored);
    const auto bypassed = processor.outputMeter();
    check(bypassed.peakL == 0.0f && bypassed.peakR == 0.0f && !bypassed.clipL,
          "bypass clears the output meter");
}

void testLimiterThroughProcessor()
{
    constexpr double ceiling = 0.9660508789898133;   /* 10^(-0.3/20) */
    infekt::InfektJuceProcessor processor;
    if (auto* limiter = processor.parameters().getParameter("limiter"))
        limiter->setValueNotifyingHost(1.0f);
    else
        check(false, "limiter parameter found for processor test");
    processor.prepareToPlay(44100.0, 128);
    check(processor.loadPatch(loudPatch(), infekt::InfektJuceProcessor::kSourceUser, -1),
          "loud chord patch loads for limiter test");
    check(processor.parameters().getRawParameterValue("limiter")->load() >= 0.5f,
          "loading a patch leaves the limiter on");

    juce::AudioBuffer<float> buffer(2, 128);
    juce::MidiBuffer midi;
    for (int note : {36, 48, 55, 60, 64})
        midi.addEvent(juce::MidiMessage::noteOn(1, note, 1.0f), 0);

    float overall = 0.0f;
    bool meterOk = true;
    bool finite = true;
    bool overCeiling = false;
    for (int block = 0; block < 64; ++block) {
        buffer.clear();
        processor.processBlock(buffer, midi);
        midi.clear();
        float peakL = 0.0f, peakR = 0.0f;
        for (int i = 0; i < buffer.getNumSamples(); ++i) {
            const float l = buffer.getSample(0, i);
            const float r = buffer.getSample(1, i);
            if (!std::isfinite(l) || !std::isfinite(r))
                finite = false;
            peakL = juce::jmax(peakL, std::fabs(l));
            peakR = juce::jmax(peakR, std::fabs(r));
        }
        overall = juce::jmax(overall, juce::jmax(peakL, peakR));
        if (peakL > ceiling || peakR > ceiling)
            overCeiling = true;
        const auto meter = processor.outputMeter();
        if (meter.peakL != peakL || meter.peakR != peakR)
            meterOk = false;
    }
    check(overall > 0.5f && !overCeiling && finite && meterOk,
          "processor limiter bounds a loud chord and meters the post-limiter peak");
    const auto meter = processor.outputMeter();
    check(!meter.clipL && !meter.clipR && meter.holdL <= ceiling && meter.holdR <= ceiling,
          "limiter keeps the meter below 0 dBFS");

    /* Disabling it returns to the unclipped path. */
    if (auto* limiter = processor.parameters().getParameter("limiter"))
        limiter->setValueNotifyingHost(0.0f);
    processor.prepareToPlay(44100.0, 128);
    check(processor.loadPatch(loudPatch(), infekt::InfektJuceProcessor::kSourceUser, -1),
          "loud chord patch reloads with limiter off");
    check(processor.parameters().getRawParameterValue("limiter")->load() < 0.5f,
          "loading a patch leaves the limiter off");
    midi.clear();
    for (int note : {36, 48, 55, 60, 64})
        midi.addEvent(juce::MidiMessage::noteOn(1, note, 1.0f), 0);
    float unclipped = 0.0f;
    for (int block = 0; block < 64; ++block) {
        buffer.clear();
        processor.processBlock(buffer, midi);
        midi.clear();
        for (int i = 0; i < buffer.getNumSamples(); ++i)
            unclipped = juce::jmax(unclipped,
                                   juce::jmax(std::fabs(buffer.getSample(0, i)),
                                              std::fabs(buffer.getSample(1, i))));
    }
    check(unclipped > 1.0f, "limiter off remains the unclipped path");
}

void testSyxRoundTrip()
{
    using namespace infekt;
    InfektJuceProcessor processor;
    processor.prepareToPlay(44100.0, 128);

    auto currentSyx = [&processor]() {
        Patch current;
        processor.getCurrentPatch(current);
        ParsedPatch parsed;
        parsed.patch = current;
        parsed.bank = 1;
        parsed.program = 0;
        parsed.checksumOk = true;
        parsed.source = "test";
        return PatchFile::writeSingle(parsed, true);
    };
    const auto syxOff = currentSyx();
    if (auto* limiter = processor.parameters().getParameter("limiter"))
        limiter->setValueNotifyingHost(1.0f);
    const auto syxOn = currentSyx();
    check(syxOn == syxOff, "limiter never enters the .syx patch bytes");

    /* A001 has a non-default extension frame; A006 and B001 carry opaque
     * byte 7 values (80 and 0). */
    check(processor.loadFactoryPatch(0, 0), "A001 loads for syx regression");
    Patch a001;
    processor.getCurrentPatch(a001);
    check(a001.hasExtension, "A001 extension is loaded");
    {
        ParsedPatch parsed;
        parsed.patch = a001;
        parsed.bank = 1;
        parsed.program = 0;
        parsed.checksumOk = true;
        parsed.source = "test";
        const auto bytes = PatchFile::writeSingle(parsed, true);
        const auto reread = PatchFile::parse(bytes.data(), bytes.size(), "export");
        check(reread.patches.size() == 1 && reread.extensionFrames == 1,
              "A001 export keeps its extension frame");
        if (reread.patches.size() == 1) {
            check(reread.patches[0].patch == a001, "A001 syx round-trip keeps all fields");
            check(reread.patches[0].patch.bytes == a001.bytes,
                  "A001 syx round-trip keeps all 256 bytes");
        }
    }

    check(processor.loadFactoryPatch(0, 5), "A006 loads for byte 7 regression");
    Patch a006;
    processor.getCurrentPatch(a006);
    check(a006.bytes[7] == 80, "A006 byte 7 survives load into the processor");
    check(a006.name() == "Wicked  MS", "A006 name bytes survive load");
    {
        ParsedPatch parsed;
        parsed.patch = a006;
        parsed.bank = 2;
        parsed.program = 5;
        parsed.checksumOk = true;
        parsed.source = "test";
        const auto bytes = PatchFile::writeSingle(parsed, true);
        const auto reread = PatchFile::parse(bytes.data(), bytes.size(), "export");
        check(reread.patches.size() == 1, "A006 exports as one patch");
        if (reread.patches.size() == 1) {
            check(reread.patches[0].patch.bytes == a006.bytes,
                  "A006 export keeps all 256 bytes including byte 7");
            check(reread.patches[0].patch.bytes[7] == 80,
                  "A006 export keeps byte 7 exactly");
            bool nameOk = true;
            for (int b = 240; b < 250; ++b)
                if (reread.patches[0].patch.bytes[static_cast<std::size_t>(b)]
                    != a006.bytes[static_cast<std::size_t>(b)])
                    nameOk = false;
            check(nameOk, "A006 export keeps all name bytes");
        }
    }

    check(processor.loadFactoryPatch(1, 0), "B001 loads for byte 7 regression");
    Patch b001;
    processor.getCurrentPatch(b001);
    check(b001.bytes[7] == 0, "B001 byte 7 survives load into the processor");
    {
        ParsedPatch parsed;
        parsed.patch = b001;
        parsed.bank = 3;
        parsed.program = 0;
        parsed.checksumOk = true;
        parsed.source = "test";
        const auto bytes = PatchFile::writeSingle(parsed, true);
        const auto reread = PatchFile::parse(bytes.data(), bytes.size(), "export");
        check(reread.patches.size() == 1 && reread.patches[0].patch == b001,
              "B001 syx round-trip keeps all fields");
        check(processor.parameters().getRawParameterValue("limiter")->load() >= 0.5f,
              "loading factory patches leaves the limiter on");
    }
    check(processor.loadInitPatch(), "init patch loads for limiter regression");
    check(processor.parameters().getRawParameterValue("limiter")->load() >= 0.5f,
          "loading the init patch leaves the limiter on");
    if (auto* limiter = processor.parameters().getParameter("limiter"))
        limiter->setValueNotifyingHost(0.0f);
}

void testMeterComponents()
{
    using namespace infekt::gui;
    struct Case { const char* gui; const char* chrome; const char* colorway; };
    const Case cases[] = {
        {"tactile", "frameless-cards", "cobalt"},
        {"tactile", "frameless-cards", "virus-red"},
        {"flat", "frameless-cards", "cobalt"},
        {"flat", "quiet-frames", "cobalt"},
        {"flat", "hairlines", "cobalt"},
        {"flat", "frameless-cards", "virus-red"},
    };
    for (const auto& c : cases) {
        paths::writeSettings({
            {"gui", c.gui},
            {"chrome", c.chrome},
            {"colorway", c.colorway},
            {"showRawPatchBytes", false},
        });
        infekt::InfektJuceProcessor processor;
        processor.prepareToPlay(44100.0, 128);
        check(processor.loadPatch(loudPatch(),
                                  infekt::InfektJuceProcessor::kSourceUser, -1),
              "meter test patch loads");
        {
            juce::AudioBuffer<float> buffer(2, 128);
            juce::MidiBuffer midi;
            midi.addEvent(juce::MidiMessage::noteOn(1, 60, 1.0f), 0);
            for (int b = 0; b < 8; ++b) {
                buffer.clear();
                processor.processBlock(buffer, midi);
                midi.clear();
            }
        }
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        auto* infektEditor = dynamic_cast<InfektEditor*>(editor.get());
        check(infektEditor != nullptr, "meter test editor created");
        if (!infektEditor)
            continue;
        infektEditor->showPage(2);
        auto* header = findComponentWithID(*editor, "headerMeter");
        auto* output = findComponentWithID(*editor, "outputMeter");
        check(header != nullptr && header->isVisible(), "header L/R meter visible");
        check(header != nullptr && header->getWidth() <= 20 && header->getHeight() >= 20
                  && header->getHeight() > header->getWidth(),
              "header meter is the small vertical logo-lockup pair");
        check(output != nullptr && output->isVisible(), "OUTPUT detailed meter visible");
        check(header != nullptr && header->getY() < 58,
              "header meter is in the header, not the tab strip");

        infektEditor->requestShowRawBytes();
        infektEditor->confirmShowRawBytes();
        auto* headerRaw = findComponentWithID(*editor, "headerMeter");
        check(headerRaw != nullptr && headerRaw->isVisible(),
              "header meter stays visible with RAW BYTES");
        infektEditor->setShowRawBytes(false);
    }
    resetSettings();
}

void testRawGate()
{
    using namespace infekt::gui;
    resetSettings();
    infekt::gui::paths::writeSettings({{"showRawPatchBytes", false}});

    infekt::InfektJuceProcessor processor;
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    auto* infektEditor = dynamic_cast<InfektEditor*>(editor.get());
    check(infektEditor != nullptr, "editor created for raw gate");
    if (!infektEditor)
        return;

    check(!infektEditor->rawBytesTabVisible(), "raw tab hidden by default");
    infektEditor->showPage(4);
    check(infektEditor->currentPage() == 0, "hidden raw page is unreachable");
    infektEditor->requestShowRawBytes();
    check(findComponentWithID(*editor, "rawWarningDialog") != nullptr,
          "raw warning dialog exists");

    const auto snapshotDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("infekt-gui");
    snapshotDir.createDirectory();
    {
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
        auto stream = snapshotDir.getChildFile("infekt_raw_warning.png").createOutputStream();
        juce::PNGImageFormat png;
        check(stream && png.writeImageToStream(image, *stream), "raw warning snapshot");
    }

    infektEditor->cancelShowRawBytes();
    check(!paths::loadAppSettings().showRawPatchBytes, "cancel leaves the raw setting off");
    check(!infektEditor->rawBytesTabVisible(), "cancel keeps the raw tab hidden");

    infektEditor->requestShowRawBytes();
    infektEditor->confirmShowRawBytes();
    check(paths::loadAppSettings().showRawPatchBytes, "confirm writes the raw setting");
    check(infektEditor->rawBytesTabVisible(), "confirm reveals the raw tab");
    check(infektEditor->currentPage() == 4, "confirm switches to the raw page");
    infektEditor->setShowRawBytes(false);
    check(!paths::loadAppSettings().showRawPatchBytes, "turning the raw page off writes false");
    check(!infektEditor->rawBytesTabVisible(), "turning the raw page off hides the tab");
    check(infektEditor->currentPage() == 3, "turning off leaves the raw page");
}

} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const auto root = makeTestRoot();
    const auto config = root.getChildFile("config");
    const auto data = root.getChildFile("data");
    config.createDirectory();
    data.createDirectory();
    infekt::gui::paths::setPathsForTesting(config, data);

    testFirstEditorOpenCreatesSettings();
    testSettingsAndAppearance();
    testResamplingDefaultsAndState();
    testZoomAndDefaults();
    testPatchBrowser();
    testUserPatchStepping();
    testBankImport();
    testProcessorRobustness();
    testLoudChordAndMeters();
    testLimiterThroughProcessor();
    testSyxRoundTrip();
    testMeterComponents();
    testRawGate();
    resetSettings();

    {
        const auto osc1Waves = infekt::gui::comboEntries("p019", 0, false);
        const auto osc2Waves = infekt::gui::comboEntries("p024", 0, false);
        check(osc1Waves.size() == 65 && osc2Waves.size() == 65,
              "OSC 1 / OSC 2 WAVE dropdowns expose 0..64");
        check(osc1Waves.size() == 65 && osc1Waves.front().text == "SINE"
                  && osc1Waves[64].value == 64,
              "OSC WAVE dropdown starts at SINE and ends at WAVE 64");
    }

    {
        /* p118 is the delay LFO SHAPE combo and the reverb DAMPING knob */
        check(infekt::gui::formatValue("p118", 2, false) == "SAW",
              "delay p118 keeps the LFO shape names");
        check(infekt::gui::formatValue("p118", 100, false) == "RAW 100",
              "delay p118 exposes the raw shape range");
        check(infekt::gui::formatValue("p118", 100, true) == "100",
              "reverb p118 formats the full damping range");
        check(infekt::gui::knobMaximum("p118", true) == 127,
              "reverb p118 damping knob travels 0..127");
        check(infekt::gui::comboEntries("p118", 0, false).size() == 8,
              "delay p118 combo keeps the 0..7 shape list");
    }

    {
        bool limiterToggle = false;
        for (const auto& control : infekt::gui::ui::kControls) {
            if (juce::String(control.id) == "limiter"
                && control.type == infekt::gui::ui::Ctl::toggle)
                limiterToggle = true;
        }
        check(limiterToggle, "ENGINE layout has the LIMITER toggle");
        check(infekt::gui::formatValue("limiter", 0, false) == "OFF"
                  && infekt::gui::formatValue("limiter", 1, false) == "ON",
              "LIMITER formats as OFF / ON");
        bool rawPage60 = false;
        for (const auto& section : infekt::gui::ui::kSections) {
            if (juce::String(section.title) == "RAW PATCH BYTES"
                && section.itemCount == 60)
                rawPage60 = true;
        }
        check(rawPage60, "RAW BYTES page still has the 60 unnamed bytes");
    }

    infekt::InfektJuceProcessor processor;
    processor.prepareToPlay(44100.0, 128);

    if (!processor.loadFactoryPatch(0, 0)) {
        std::fprintf(stderr, "JUCE loadFactoryPatch(A001) failed\n");
        return 1;
    }

    const auto& a001 = processor.factoryBank().bank(0).slots[0];
    infekt::Patch current;
    processor.getCurrentPatch(current);
    check(current == a001 && current.hasExtension,
          "JUCE A001 did not load exactly");

    infekt::EngineHost reference;
    reference.setReverbFull(processor.parameters().getRawParameterValue("reverbFull")->load() > 0.5f);
    reference.setOscClean(processor.parameters().getRawParameterValue("oscClean")->load() > 0.5f);
    reference.setFilterSmooth(processor.parameters().getRawParameterValue("filterSmooth")->load() > 0.5f);
    reference.setLimiter(processor.parameters().getRawParameterValue("limiter")->load() > 0.5f);
    reference.prepare(44100.0);
    reference.setPatch(a001.bytes.data());
    reference.setShimmer(a001.shim.data(), a001.wGlide);
    reference.setShimRoutes(a001.routes.data());
    reference.midi(0x90, 60, 100);

    juce::AudioBuffer<float> buffer(2, 128);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 100.0f / 127.0f), 0);

    bool renderOk = true;
    float referenceLeft[128];
    float referenceRight[128];
    for (int block = 0; block < 64; ++block) {
        buffer.clear();
        processor.processBlock(buffer, midi);
        midi.clear();

        reference.process(nullptr, nullptr, referenceLeft, referenceRight, 128, nullptr, 0);

        for (int i = 0; i < 128; ++i) {
            if (buffer.getSample(0, i) != referenceLeft[i]
                || buffer.getSample(1, i) != referenceRight[i]) {
                if (renderOk)
                    std::fprintf(stderr, "JUCE difference at block %d frame %d\n", block, i);
                renderOk = false;
            }
        }
    }
    check(renderOk, "JUCE render matches the engine reference");

    if (auto* reverb = processor.parameters().getParameter("reverbFull"))
        reverb->setValueNotifyingHost(0.0f);
    if (auto* osc = processor.parameters().getParameter("oscClean"))
        osc->setValueNotifyingHost(0.0f);
    if (auto* smooth = processor.parameters().getParameter("filterSmooth"))
        smooth->setValueNotifyingHost(1.0f);
    if (auto* hostBpm = processor.parameters().getParameter("hostBpm"))
        hostBpm->setValueNotifyingHost(1.0f);
    if (auto* limiter = processor.parameters().getParameter("limiter"))
        limiter->setValueNotifyingHost(1.0f);

    juce::MemoryBlock state;
    processor.getStateInformation(state);
    check(state.getSize() == infekt::PatchStateCodec::size(),
          "JUCE state has the current PatchState size");
    infekt::InfektJuceProcessor restored;
    restored.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
    infekt::Patch restoredPatch;
    restored.getCurrentPatch(restoredPatch);
    check(restoredPatch == a001, "JUCE state did not restore A001");
    check(restored.parameters().getRawParameterValue("reverbFull")->load() < 0.5f,
          "JUCE state did not restore Reverb Full");
    check(restored.parameters().getRawParameterValue("oscClean")->load() < 0.5f,
          "JUCE state did not restore Osc Clean");
    check(restored.parameters().getRawParameterValue("filterSmooth")->load() >= 0.5f,
          "JUCE state did not restore Filter Smooth");
    check(restored.parameters().getRawParameterValue("hostBpm")->load() >= 0.5f,
          "JUCE state did not restore Host BPM Sync");
    check(restored.parameters().getRawParameterValue("limiter")->load() >= 0.5f,
          "JUCE state did not restore Limiter");

    /* An old six-global project state (before the limiter) loads with it off. */
    {
        constexpr std::size_t globalsOffset = 4 + 4 + 256 + 8 + 12 + 1;
        juce::MemoryBlock legacy(state.getData(), state.getSize());
        legacy.removeSection(globalsOffset + 6, 1);
        infekt::InfektJuceProcessor oldRestored;
        oldRestored.setStateInformation(legacy.getData(),
                                        static_cast<int>(legacy.getSize()));
        check(oldRestored.parameters().getRawParameterValue("limiter")->load() < 0.5f,
              "old project state loads with the limiter off");
        check(oldRestored.parameters().getRawParameterValue("hostBpm")->load() >= 0.5f,
              "old project state keeps its Host BPM setting");
    }

    /* The off state round-trips too. */
    {
        infekt::InfektJuceProcessor offSource;
        offSource.prepareToPlay(44100.0, 128);
        if (auto* limiter = offSource.parameters().getParameter("limiter"))
            limiter->setValueNotifyingHost(0.0f);
        juce::MemoryBlock offState;
        offSource.getStateInformation(offState);
        infekt::InfektJuceProcessor offRestored;
        offRestored.setStateInformation(offState.getData(),
                                        static_cast<int>(offState.getSize()));
        check(offRestored.parameters().getRawParameterValue("limiter")->load() < 0.5f,
              "project state round-trips limiter off");
    }

    /* Loading a project never changes the saved limiter default. */
    check(!infekt::gui::paths::loadAppSettings().limiterDefault,
          "restoring a project leaves limiterDefault unchanged");

    infekt::InfektJuceProcessor second;
    second.prepareToPlay(44100.0, 128);
    check(second.loadFactoryPatch(1, 0), "JUCE second instance loads B001");
    infekt::Patch b001;
    second.getCurrentPatch(b001);
    check(b001 == second.factoryBank().bank(1).slots[0] && b001 != a001,
          "JUCE instances share patch state");

    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    if (!editor) {
        std::fprintf(stderr, "JUCE editor was not created\n");
        return 1;
    }
    const auto snapshotDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("infekt-gui");
    snapshotDir.createDirectory();
    auto snapshot = [&editor, &snapshotDir](const char* name, int width, int height) {
        editor->setSize(width, height);
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
        const auto png = snapshotDir.getChildFile(name);
        png.deleteFile();
        auto stream = png.createOutputStream();
        if (!stream)
            return false;
        juce::PNGImageFormat format;
        return format.writeImageToStream(image, *stream);
    };

    check(snapshot("infekt_gui_100.png", 1120, 620), "100% snapshot");
    check(snapshot("infekt_gui_150.png", 1680, 930), "150% snapshot");
    check(snapshot("infekt_gui_090.png", 1008, 558), "90% snapshot");

    if (auto* infektEditor = dynamic_cast<infekt::gui::InfektEditor*>(editor.get())) {
        static const char* const kPages[] = {
            "infekt_page_osc.png", "infekt_page_lfo.png", "infekt_page_fx.png",
            "infekt_page_arp.png"
        };
        for (int page = 0; page < 4; ++page) {
            infektEditor->showPage(page);
            check(infektEditor->currentPage() == page, "page selection");
            check(snapshot(kPages[page], 1120, 620), "page snapshot");
        }

        /* context muting follows the newly selected mode, and controls that
         * still act are not dimmed (SEND in OFF, CLOCK in reverb modes) */
        auto* timeControl = findParamControl(*editor, "p114");
        auto* clockControl = findParamControl(*editor, "p148");
        auto* sendControl = findParamControl(*editor, "p113");
        auto* shimmerControl = findParamControl(*editor, "s0");
        auto* reverbFullControl = findParamControl(*editor, "reverbFull");
        check(timeControl && clockControl && sendControl && shimmerControl && reverbFullControl,
              "found FX controls for muting checks");
        auto alphaIs = [](infekt::gui::ParamControl* c, float expected) {
            return c != nullptr && std::abs(c->getAlpha() - expected) < 0.01f;
        };
        if (auto* p112 = processor.parameters().getParameter("p112"))
            p112->setValueNotifyingHost(0.0f);
        check(alphaIs(timeControl, 0.35f) && alphaIs(clockControl, 0.35f)
                  && alphaIs(sendControl, 1.0f) && alphaIs(shimmerControl, 0.35f)
                  && alphaIs(reverbFullControl, 0.35f),
              "FX OFF mutes the sleeping controls; SEND stays live");
        if (auto* p112 = processor.parameters().getParameter("p112"))
            p112->setValueNotifyingHost(1.0f / 127.0f);
        check(alphaIs(timeControl, 1.0f) && alphaIs(clockControl, 1.0f)
                  && alphaIs(sendControl, 1.0f) && alphaIs(shimmerControl, 0.35f),
              "switching to DELAY unmutes delay controls immediately");
        if (auto* p112 = processor.parameters().getParameter("p112"))
            p112->setValueNotifyingHost(2.0f / 127.0f);
        check(alphaIs(timeControl, 1.0f) && alphaIs(clockControl, 1.0f)
                  && alphaIs(shimmerControl, 1.0f) && alphaIs(reverbFullControl, 1.0f),
              "switching to REVERB unmutes reverb/shimmer controls and the pre-delay clock");
        if (auto* p112 = processor.parameters().getParameter("p112"))
            p112->setValueNotifyingHost(0.0f);

        /* the delay / reverb slot: p118 is the LFO SHAPE combo in a delay
         * mode and the DAMPING knob in a reverb mode */
        if (auto* p112 = processor.parameters().getParameter("p112"))
            p112->setValueNotifyingHost(1.0f / 127.0f);
        if (auto* p118 = processor.parameters().getParameter("p118"))
            p118->setValueNotifyingHost(2.0f / 127.0f);
        infektEditor->showPage(2);
        check(snapshot("infekt_page_fx_delay.png", 1120, 620),
              "delay effects snapshot");

        if (auto* p112 = processor.parameters().getParameter("p112"))
            p112->setValueNotifyingHost(2.0f / 127.0f);
        if (auto* p118 = processor.parameters().getParameter("p118"))
            p118->setValueNotifyingHost(100.0f / 127.0f);
        infektEditor->showPage(2);
        check(snapshot("infekt_page_fx_reverb.png", 1120, 620),
              "reverb effects snapshot");
        if (auto* p112 = processor.parameters().getParameter("p112"))
            p112->setValueNotifyingHost(0.0f);
        if (auto* p118 = processor.parameters().getParameter("p118"))
            p118->setValueNotifyingHost(0.0f);
        infektEditor->showPage(2);
        check(snapshot("infekt_page_fx_off.png", 1120, 620),
              "FX-off muting snapshot");

        infektEditor->requestShowRawBytes();
        infektEditor->confirmShowRawBytes();
        check(snapshot("infekt_page_raw.png", 1120, 620), "raw page snapshot");
        infektEditor->setShowRawBytes(false);
        infektEditor->showPage(0);

        infektEditor->showPatchBrowser();
        check(snapshot("infekt_patches_100.png", 1120, 620), "patch browser snapshot");
        if (auto* browser = dynamic_cast<infekt::gui::PatchBrowser*>(
                findComponentWithID(*editor, "patchBrowser"))) {
            if (auto* user = findButton(*browser, "USER"))
                user->onClick();
            check(snapshot("infekt_patches_user.png", 1120, 620),
                  "USER browser snapshot");
        }
        infektEditor->hidePatchBrowser();
    }
    editor.reset();

    /* the appearance matrix: the flat skin must keep the shared corrections,
     * and tactile Virus Red must keep the neutral tactile chassis */
    auto saveAppearance = [&snapshotDir](const juce::String& gui,
                                         const juce::String& colorway,
                                         const juce::String& prefix) {
        infekt::gui::paths::writeSettings({
            {"gui", gui},
            {"chrome", "frameless-cards"},
            {"colorway", colorway},
        });
        infekt::InfektJuceProcessor processor;
        processor.prepareToPlay(44100.0, 128);
        std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
        auto* infektEditor = dynamic_cast<infekt::gui::InfektEditor*>(editor.get());
        if (!infektEditor) {
            check(false, "appearance editor created");
            return;
        }
        static const char* const kPageNames[] = {"osc", "lfo", "fx", "arp"};
        for (int page = 0; page < 4; ++page) {
            infektEditor->showPage(page);
            editor->setSize(1120, 620);
            const auto image = editor->createComponentSnapshot(editor->getLocalBounds());
            const auto png = snapshotDir.getChildFile(prefix + "_page_"
                                                      + kPageNames[page] + ".png");
            png.deleteFile();
            auto stream = png.createOutputStream();
            const bool saved = stream
                && juce::PNGImageFormat().writeImageToStream(image, *stream);
            check(saved, "appearance page snapshot");
        }
    };
    saveAppearance("flat", "cobalt", "infekt_flat");
    saveAppearance("tactile", "virus-red", "infekt_tactile_red");

    std::printf("snapshots in %s\n", snapshotDir.getFullPathName().toRawUTF8());

    root.deleteRecursively();
    infekt::gui::paths::clearPathsForTesting();

    if (failures == 0)
        std::printf("ok\n");
    else
        std::printf("%d failure(s)\n", failures);
    return failures == 0 ? 0 : 1;
}
