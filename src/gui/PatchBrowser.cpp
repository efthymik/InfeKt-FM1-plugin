/* SPDX-License-Identifier: AGPL-3.0-only */
#include "PatchBrowser.h"

#include "AppSettings.h"
#include "InfektLookAndFeel.h"
#include "Theme.h"
#include "patch/patch.h"

#include <algorithm>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace infekt::gui {

namespace {

juce::Colour browserListBackground()
{
    const auto t = modalTheme();
    return t.panelGradient ? t.panelBottom : t.cardTop;
}

void paintBrowserPanel(juce::Graphics& g, juce::Rectangle<int> panel, const ModalTheme& t)
{
    const auto r = panel.toFloat();
    if (t.cardShadow) {
        g.setColour(juce::Colours::black.withAlpha(0.38f));
        g.fillRoundedRectangle(r.reduced(2.0f).translated(0.0f, 4.0f), t.panelRadius + 1.0f);
    }
    if (t.panelGradient) {
        g.setGradientFill(juce::ColourGradient(t.panelTop, r.getX(), r.getY(),
                                               t.panelBottom, r.getX(), r.getBottom(), false));
        g.fillRoundedRectangle(r, t.panelRadius);
    } else {
        g.setColour(t.panelTop);
        g.fillRoundedRectangle(r, t.panelRadius);
    }
    g.setColour(t.panelBorder);
    g.drawRoundedRectangle(r.reduced(0.5f), t.panelRadius, 1.0f);
    if (t.panelGradient) {
        g.setColour(juce::Colours::white.withAlpha(0.045f));
        g.drawHorizontalLine(juce::roundToInt(r.getY() + 1.0f),
                             r.getX() + t.panelRadius + 1.0f,
                             r.getRight() - t.panelRadius - 1.0f);
    }
}

} // namespace

PatchBrowser::PatchBrowser(InfektJuceProcessor& processor)
    : processor_(processor), currentUserFolder_(paths::patchesDir())
{
    setComponentID("patchBrowser");
    setInterceptsMouseClicks(true, true);
    setVisible(false);

    title_.setText("PATCHES", juce::dontSendNotification);
    title_.setFont(InfektLookAndFeel::font(15.0f, InfektLookAndFeel::bold, 0.08f));
    title_.setColour(juce::Label::textColourId, palette().title);
    addAndMakeVisible(title_);

    crumb_.setFont(InfektLookAndFeel::font(11.5f, InfektLookAndFeel::medium, 0.04f));
    crumb_.setColour(juce::Label::textColourId, palette().hint);
    addAndMakeVisible(crumb_);

    auto setupTab = [this](juce::TextButton& button, const juce::String& text,
                           int bank) {
        button.setButtonText(text);
        button.getProperties().set("wireTab", true);
        button.onClick = [this, bank] { setBank(bank); };
        addAndMakeVisible(button);
    };
    setupTab(initTab_, "INIT", 2);
    setupTab(aTab_, "FACTORY A", 0);
    setupTab(bTab_, "FACTORY B", 1);
    setupTab(userTab_, "USER", 3);

    close_.setButtonText({});
    close_.getProperties().set("closeX", true);
    close_.onClick = [this] { hide(); };
    addAndMakeVisible(close_);

    search_.setTextToShowWhenEmpty("search patch", palette().hint);
    search_.setFont(InfektLookAndFeel::font(12.5f, InfektLookAndFeel::medium));
    search_.onTextChange = [this] { rebuildFilter(); };
    addAndMakeVisible(search_);

    list_.setModel(this);
    list_.setRowHeight(34);
    list_.setMultipleSelectionEnabled(false);
    list_.setOutlineThickness(0);
    list_.setRowSelectedOnMouseDown(false);
    list_.setColour(juce::ListBox::backgroundColourId, browserListBackground());
    addAndMakeVisible(list_);

    const auto& factory = processor_.factoryBank();
    for (int bank = 0; bank < 2; ++bank)
        for (int slot = 0; slot < 128; ++slot)
            if (factory.bank(bank).present[static_cast<std::size_t>(slot)]) {
                const auto& patch = factory.bank(bank).slots[static_cast<std::size_t>(slot)];
                Entry entry;
                entry.kind = RowKind::patch;
                entry.bank = bank;
                entry.slot = slot;
                entry.name = patch.name();
                entry.patch = patch;
                entries_.push_back(std::move(entry));
            }
    Entry init;
    init.kind = RowKind::patch;
    init.bank = 2;
    init.name = "Init Saw";
    entries_.push_back(std::move(init));

    setBank(0);
}

void PatchBrowser::show()
{
    refresh();
    setVisible(true);
    toFront(true);
}

void PatchBrowser::hide()
{
    setVisible(false);
}

void PatchBrowser::refresh()
{
    processor_.getCurrentPatch(current_);
    scanUserEntries();
    rebuildFilter();
    list_.repaint();
}

int PatchBrowser::visibleRowCount() const
{
    return static_cast<int>(filtered_.size());
}

PatchBrowser::RowInfo PatchBrowser::rowInfo(int row) const
{
    RowInfo info;
    if (row < 0 || row >= static_cast<int>(filtered_.size()))
        return info;
    const auto& entry = entries_[static_cast<std::size_t>(
        filtered_[static_cast<std::size_t>(row)])];
    info.kind = entry.kind;
    info.label = entryLabel(entry);
    info.detail = entry.detail;
    info.current = entry.kind == RowKind::patch && isCurrent(entry);
    return info;
}

void PatchBrowser::activateRow(int row)
{
    if (row < 0 || row >= static_cast<int>(filtered_.size()))
        return;
    const Entry entry = entries_[static_cast<std::size_t>(
        filtered_[static_cast<std::size_t>(row)])];

    if (entry.kind == RowKind::bank) {
        if (onBankFileImport)
            onBankFileImport(entry.file);
        return;
    }
    if (entry.kind == RowKind::folder) {
        currentUserFolder_ = entry.folder;
        scanUserEntries();
        rebuildFilter();
        list_.repaint();
        return;
    }
    if (entry.kind == RowKind::back) {
        goBack();
        return;
    }
    loadRow(row);
}

void PatchBrowser::rowClicked(int row, bool rightClick, int clickCount)
{
    if (rightClick || clickCount > 1)
        return;
    activateRow(row);
}

void PatchBrowser::dismissIfClickOutside(juce::Point<int> position)
{
    if (!panel_.contains(position))
        hide();
}

bool PatchBrowser::insideUserFolder() const
{
    return bank_ == 3 && currentUserFolder_ != paths::patchesDir();
}

juce::String PatchBrowser::breadcrumb() const
{
    if (bank_ != 3)
        return {};
    if (currentUserFolder_ == paths::patchesDir())
        return "USER";
    auto relative = currentUserFolder_.getRelativePathFrom(paths::patchesDir());
    relative = relative.replaceCharacter('\\', '/');
    return "USER / " + relative.toUpperCase();
}

juce::String PatchBrowser::userFolderPath() const
{
    return currentUserFolder_.getFullPathName();
}

void PatchBrowser::scanUserEntries()
{
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [](const Entry& entry) { return entry.bank == 3; }),
                   entries_.end());

    const auto root = paths::patchesDir();
    if (currentUserFolder_ != root && !currentUserFolder_.isDirectory())
        currentUserFolder_ = root;

    if (currentUserFolder_ != root) {
        Entry back;
        back.kind = RowKind::back;
        back.bank = 3;
        back.name = "BACK";
        back.folder = currentUserFolder_.getParentDirectory();
        entries_.push_back(std::move(back));
    }

    std::vector<juce::File> folders;
    for (const auto& folder : currentUserFolder_.findChildFiles(
             juce::File::findDirectories, false, "*"))
        folders.push_back(folder);
    std::sort(folders.begin(), folders.end(), [](const juce::File& a, const juce::File& b) {
        return a.getFileName().compareIgnoreCase(b.getFileName()) < 0;
    });
    for (const auto& folder : folders) {
        Entry entry;
        entry.kind = RowKind::folder;
        entry.bank = 3;
        entry.name = folder.getFileName();
        entry.folder = folder;
        const int count = folder.findChildFiles(juce::File::findFiles, false, "*.syx").size();
        entry.detail = juce::String(count) + (count == 1 ? " PATCH" : " PATCHES");
        entries_.push_back(std::move(entry));
    }

    std::vector<juce::File> files;
    for (const auto& file : currentUserFolder_.findChildFiles(
             juce::File::findFiles, false, "*.syx"))
        files.push_back(file);
    std::sort(files.begin(), files.end(), [](const juce::File& a, const juce::File& b) {
        return a.getFileName().compareIgnoreCase(b.getFileName()) < 0;
    });

    std::set<std::string> seen;
    for (const auto& file : files) {
        const auto key = file.getFullPathName().toStdString();
        seen.insert(key);

        const juce::int64 modified = file.getLastModificationTime().toMilliseconds();
        const juce::int64 size = file.getSize();
        auto cached = fileCache_.find(key);
        if (cached == fileCache_.end()
            || cached->second.modified != modified
            || cached->second.size != size) {
            juce::MemoryBlock data;
            if (!file.loadFileAsData(data)) {
                fileCache_.erase(key);
                continue;
            }
            auto parsed = PatchFile::parse(
                static_cast<const uint8_t*>(data.getData()),
                static_cast<std::size_t>(data.getSize()),
                file.getFileName().toStdString());

            CachedFile entry;
            entry.modified = modified;
            entry.size = size;
            entry.patches = std::move(parsed.patches);
            cached = fileCache_.insert_or_assign(key, std::move(entry)).first;
        }

        const auto& patches = cached->second.patches;
        if (patches.empty())
            continue;

        Entry entry;
        entry.bank = 3;
        entry.file = file;
        if (patches.size() > 1) {
            /* A bank is imported into its own folder; loading it as one patch
             * and saving would destroy the other patches. */
            entry.kind = RowKind::bank;
            entry.name = file.getFileNameWithoutExtension();
            entry.detail = juce::String(patches.size())
                         + " PATCHES - CLICK TO IMPORT";
        } else {
            entry.kind = RowKind::patch;
            entry.patch = patches.front().patch;
            entry.name = currentUserFolder_ == root
                ? juce::String(entry.patch.name()).trim()
                : file.getFileNameWithoutExtension();
            if (entry.name.isEmpty())
                entry.name = file.getFileNameWithoutExtension();
        }
        entries_.push_back(std::move(entry));
    }

    /* Drop cache entries for files that are no longer in this folder. */
    for (auto it = fileCache_.begin(); it != fileCache_.end();) {
        if (seen.find(it->first) == seen.end())
            it = fileCache_.erase(it);
        else
            ++it;
    }
}

void PatchBrowser::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.66f));
    const auto t = modalTheme();
    paintBrowserPanel(g, panel_, t);
    if (t.titleAccentBar) {
        g.setColour(palette().accent);
        g.fillRect(panel_.getX() + 16, panel_.getY() + 17, 3, 18);
    }
}

void PatchBrowser::resized()
{
    panel_ = juce::Rectangle<int>(0, 0,
                                  juce::jmin(900, getWidth() - 40),
                                  juce::jmin(520, getHeight() - 40))
                 .withCentre(getLocalBounds().getCentre());

    auto area = panel_.reduced(16);
    auto header = area.removeFromTop(28);
    auto titleArea = header.removeFromLeft(100);
    if (modalTheme().titleAccentBar)
        titleArea.removeFromLeft(10);
    title_.setBounds(titleArea);
    crumb_.setBounds(header.removeFromLeft(400).withTrimmedTop(3));
    close_.setBounds(header.removeFromRight(22).withSizeKeepingCentre(20, 18));

    area.removeFromTop(12);
    auto tabs = area.removeFromTop(28);
    initTab_.setBounds(tabs.removeFromLeft(74));
    tabs.removeFromLeft(6);
    aTab_.setBounds(tabs.removeFromLeft(112));
    tabs.removeFromLeft(6);
    bTab_.setBounds(tabs.removeFromLeft(112));
    tabs.removeFromLeft(6);
    userTab_.setBounds(tabs.removeFromLeft(96));
    tabs.removeFromLeft(12);
    search_.setBounds(tabs.removeFromLeft(juce::jmin(220, tabs.getWidth())));

    area.removeFromTop(10);
    list_.setBounds(area);
}

bool PatchBrowser::keyPressed(const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey) {
        hide();
        return true;
    }
    return false;
}

void PatchBrowser::mouseDown(const juce::MouseEvent& e)
{
    dismissIfClickOutside(e.getPosition());
}

void PatchBrowser::setBank(int bank)
{
    bank_ = bank;
    if (bank == 3)
        currentUserFolder_ = paths::patchesDir();
    initTab_.setToggleState(bank == 2, juce::dontSendNotification);
    aTab_.setToggleState(bank == 0, juce::dontSendNotification);
    bTab_.setToggleState(bank == 1, juce::dontSendNotification);
    userTab_.setToggleState(bank == 3, juce::dontSendNotification);
    rebuildFilter();
}

void PatchBrowser::rebuildFilter()
{
    filtered_.clear();
    const auto search = search_.getText().trim().toLowerCase();

    for (int i = 0; i < static_cast<int>(entries_.size()); ++i) {
        const auto& entry = entries_[static_cast<std::size_t>(i)];
        if (entry.bank != bank_)
            continue;
        const auto label = entryLabel(entry);
        if (search.isNotEmpty()
            && !label.toLowerCase().contains(search)
            && !entry.name.toLowerCase().contains(search))
            continue;
        filtered_.push_back(i);
    }

    list_.updateContent();
    list_.deselectAllRows();
    updateBreadcrumb();
    list_.repaint();
}

int PatchBrowser::getNumRows()
{
    return static_cast<int>(filtered_.size());
}

void PatchBrowser::paintListBoxItem(int row, juce::Graphics& g, int width,
                                    int height, bool selected)
{
    if (row < 0 || row >= static_cast<int>(filtered_.size()))
        return;

    const auto& entry = entries_[static_cast<std::size_t>(
        filtered_[static_cast<std::size_t>(row)])];

    /* Clear the row first: an old highlight must never survive a rebuild. */
    g.setColour(browserListBackground());
    g.fillRect(0, 0, width, height);
    if (selected) {
        g.setColour(selectionRingColour());
        g.drawRect(1.0f, 1.0f, static_cast<float>(width - 2),
                   static_cast<float>(height - 2), 1.0f);
    }

    int textX = 12;
    if (entry.kind == RowKind::folder) {
        g.setColour(palette().accent);
        g.setFont(InfektLookAndFeel::font(12.0f, InfektLookAndFeel::bold));
        g.drawText(juce::String::charToString(0x25b8), 8, 4, 12, 16,
                   juce::Justification::centred, false);
        textX = 24;
    } else if (entry.kind == RowKind::back) {
        g.setColour(palette().hint);
        g.setFont(InfektLookAndFeel::font(12.0f, InfektLookAndFeel::bold));
        g.drawText(juce::String::charToString(0x2039), 8, 4, 12, 16,
                   juce::Justification::centred, false);
        textX = 24;
    }

    if (entry.kind == RowKind::patch && isCurrent(entry)) {
        g.setColour(palette().accent);
        g.fillEllipse(8.0f, (height - 6.0f) * 0.5f, 6.0f, 6.0f);
        textX = 22;
    }

    if (entry.detail.isNotEmpty()) {
        g.setColour(palette().hint);
        g.setFont(InfektLookAndFeel::font(10.0f, InfektLookAndFeel::bold, 0.06f));
        g.drawText(entry.detail, width - 120, 4, 108, 16,
                   juce::Justification::centredRight, false);
    }

    const bool strong = entry.kind == RowKind::folder;
    const auto textColour = entry.kind == RowKind::back
        ? palette().hint
        : (selected || strong ? palette().title : palette().label);
    g.setColour(textColour);
    g.setFont(InfektLookAndFeel::font(12.5f,
                                      strong ? InfektLookAndFeel::bold
                                             : InfektLookAndFeel::medium));
    g.drawText(entryLabel(entry), textX, 0, width - textX - 128, height,
               juce::Justification::centredLeft, true);
}

void PatchBrowser::listBoxItemClicked(int row, const juce::MouseEvent& e)
{
    rowClicked(row, e.mods.isPopupMenu(), e.getNumberOfClicks());
}

void PatchBrowser::returnKeyPressed(int row)
{
    activateRow(row);
}

void PatchBrowser::goBack()
{
    const auto root = paths::patchesDir();
    if (currentUserFolder_ == root)
        return;
    currentUserFolder_ = currentUserFolder_.getParentDirectory();
    if (currentUserFolder_ == juce::File())
        currentUserFolder_ = root;
    scanUserEntries();
    rebuildFilter();
    list_.repaint();
}

void PatchBrowser::loadRow(int row)
{
    if (row < 0 || row >= static_cast<int>(filtered_.size()))
        return;

    const auto& entry = entries_[static_cast<std::size_t>(
        filtered_[static_cast<std::size_t>(row)])];
    if (entry.bank == 2) {
        processor_.loadInitPatch();
    } else if (entry.bank == 3) {
        processor_.loadPatch(entry.patch, InfektJuceProcessor::kSourceUser, -1);
        if (onUserPatchLoaded)
            onUserPatchLoaded(entry.file);
    } else {
        processor_.loadFactoryPatch(entry.bank, entry.slot);
    }
    processor_.getCurrentPatch(current_);
    list_.selectRow(row, true, true);
    list_.repaint();
    if (onPatchLoaded)
        onPatchLoaded();
}

bool PatchBrowser::isCurrent(const Entry& entry) const
{
    if (entry.bank == 2)
        return current_.name() == "Init Saw" && current_.isDefaultExtension();
    if (entry.bank == 3)
        return current_ == entry.patch;
    const auto& patch = processor_.factoryBank().bank(entry.bank)
                            .slots[static_cast<std::size_t>(entry.slot)];
    return current_ == patch;
}

juce::String PatchBrowser::entryLabel(const Entry& entry) const
{
    if (entry.kind == RowKind::back)
        return "BACK";
    if (entry.kind == RowKind::folder)
        return entry.name;
    if (entry.kind == RowKind::bank)
        return entry.name + "  [BANK]";
    if (entry.bank == 2)
        return "INIT SAW";
    if (entry.bank == 3)
        return entry.name;
    return (entry.bank == 0 ? "A" : "B")
         + juce::String(entry.slot + 1).paddedLeft('0', 3)
         + "  " + entry.name;
}

void PatchBrowser::updateBreadcrumb()
{
    crumb_.setText(breadcrumb(), juce::dontSendNotification);
}

} // namespace infekt::gui
