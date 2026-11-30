/* SPDX-License-Identifier: AGPL-3.0-only */
#include "PatchBrowser.h"

#include "AppSettings.h"
#include "InfektLookAndFeel.h"
#include "patch/patch.h"

#include <algorithm>

namespace infekt::gui {

PatchBrowser::PatchBrowser(InfektJuceProcessor& processor)
    : processor_(processor)
{
    setInterceptsMouseClicks(true, true);
    setVisible(false);

    title_.setText("PATCHES", juce::dontSendNotification);
    title_.setFont(InfektLookAndFeel::font(15.0f, InfektLookAndFeel::bold, 0.08f));
    title_.setColour(juce::Label::textColourId, juce::Colour(InfektLookAndFeel::text));
    addAndMakeVisible(title_);

    auto setupTab = [this](juce::TextButton& button, const juce::String& text,
                           int bank) {
        button.setButtonText(text);
        button.setColour(juce::TextButton::buttonOnColourId,
                         juce::Colour(InfektLookAndFeel::accent));
        button.onClick = [this, bank] { setBank(bank); };
        addAndMakeVisible(button);
    };
    setupTab(initTab_, "INIT", 2);
    setupTab(aTab_, "FACTORY A", 0);
    setupTab(bTab_, "FACTORY B", 1);
    setupTab(userTab_, "USER", 3);

    close_.setButtonText("CLOSE");
    close_.onClick = [this] { hide(); };
    addAndMakeVisible(close_);

    search_.setTextToShowWhenEmpty("search patch", juce::Colour(InfektLookAndFeel::text3));
    search_.setFont(InfektLookAndFeel::font(12.5f, InfektLookAndFeel::medium));
    search_.onTextChange = [this] { rebuildFilter(); };
    addAndMakeVisible(search_);

    list_.setModel(this);
    list_.setRowHeight(24);
    list_.setMultipleSelectionEnabled(false);
    list_.setOutlineThickness(0);
    list_.setColour(juce::ListBox::backgroundColourId,
                    juce::Colour(InfektLookAndFeel::card));
    addAndMakeVisible(list_);

    const auto& factory = processor_.factoryBank();
    for (int bank = 0; bank < 2; ++bank)
        for (int slot = 0; slot < 128; ++slot)
            if (factory.bank(bank).present[static_cast<std::size_t>(slot)]) {
                const auto& patch = factory.bank(bank).slots[static_cast<std::size_t>(slot)];
                entries_.push_back({bank, slot, patch.name(), patch, {}});
            }
    entries_.push_back({2, 0, "Init Saw", {}, {}});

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
}

void PatchBrowser::scanUserEntries()
{
    entries_.erase(std::remove_if(entries_.begin(), entries_.end(),
                                  [](const Entry& entry) { return entry.bank == 3; }),
                   entries_.end());

    const auto files = paths::patchesDir().findChildFiles(
        juce::File::findFiles, false, "*.syx");
    for (const auto& file : files) {
        juce::MemoryBlock data;
        if (!file.loadFileAsData(data))
            continue;
        const auto parsed = PatchFile::parse(
            static_cast<const uint8_t*>(data.getData()),
            static_cast<std::size_t>(data.getSize()),
            file.getFileName().toStdString());
        if (!parsed.patches.empty())
            entries_.push_back({3, static_cast<int>(entries_.size()),
                                parsed.patches.front().patch.name(),
                                parsed.patches.front().patch, file});
    }
}

void PatchBrowser::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colours::black.withAlpha(0.62f));

    g.setColour(juce::Colour(InfektLookAndFeel::card));
    g.fillRoundedRectangle(panel_.toFloat(), 10.0f);
    g.setColour(juce::Colour(InfektLookAndFeel::line));
    g.drawRoundedRectangle(panel_.toFloat().reduced(0.5f), 10.0f, 1.0f);

    g.setColour(juce::Colour(InfektLookAndFeel::accent).withAlpha(0.8f));
    g.fillRect(panel_.getX() + 16, panel_.getY() + 44,
               panel_.getWidth() - 32, 1);
}

void PatchBrowser::resized()
{
    panel_ = juce::Rectangle<int>(0, 0,
                                  juce::jmin(900, getWidth() - 40),
                                  juce::jmin(520, getHeight() - 40))
                 .withCentre(getLocalBounds().getCentre());

    auto area = panel_.reduced(16);
    auto header = area.removeFromTop(28);
    title_.setBounds(header.removeFromLeft(180));
    close_.setBounds(header.removeFromRight(76).withSizeKeepingCentre(76, 24));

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

void PatchBrowser::setBank(int bank)
{
    bank_ = bank;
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
        auto label = entry.name;
        if (entry.bank == 2)
            label = "INIT SAW";
        else if (entry.bank == 3)
            label = "USER  " + label;
        else
            label = (entry.bank == 0 ? "A" : "B")
                  + juce::String(entry.slot + 1).paddedLeft('0', 3)
                  + "  " + label;
        if (search.isNotEmpty()
            && !label.toLowerCase().contains(search)
            && !entry.name.toLowerCase().contains(search))
            continue;
        filtered_.push_back(i);
    }

    selected_ = -1;
    list_.updateContent();
    list_.deselectAllRows();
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

    const auto& entry = entries_[static_cast<std::size_t>(filtered_[static_cast<std::size_t>(row)])];
    if (selected || row == selected_) {
        g.setColour(juce::Colour(InfektLookAndFeel::accent).withAlpha(0.18f));
        g.fillRect(0, 0, width, height);
    }

    if (isCurrent(entry)) {
        g.setColour(juce::Colour(InfektLookAndFeel::accent));
        g.fillEllipse(8.0f, (height - 6.0f) * 0.5f, 6.0f, 6.0f);
    }

    juce::String label;
    if (entry.bank == 2) {
        label = "INIT SAW";
    } else if (entry.bank == 3) {
        label = "USER  " + entry.name;
    } else {
        label = (entry.bank == 0 ? "A" : "B")
              + juce::String(entry.slot + 1).paddedLeft('0', 3)
              + "  " + entry.name;
    }

    g.setColour(juce::Colour(selected ? InfektLookAndFeel::text
                                      : InfektLookAndFeel::text2));
    g.setFont(InfektLookAndFeel::font(12.5f, InfektLookAndFeel::medium));
    g.drawText(label, 22, 0, width - 28, height,
               juce::Justification::centredLeft, true);
}

void PatchBrowser::listBoxItemDoubleClicked(int row, const juce::MouseEvent&)
{
    loadRow(row);
}

void PatchBrowser::returnKeyPressed(int row)
{
    loadRow(row);
}

void PatchBrowser::loadRow(int row)
{
    if (row < 0 || row >= static_cast<int>(filtered_.size()))
        return;

    const auto& entry = entries_[static_cast<std::size_t>(filtered_[static_cast<std::size_t>(row)])];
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
    selected_ = row;
    list_.selectRow(row, true, true);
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

} // namespace infekt::gui
