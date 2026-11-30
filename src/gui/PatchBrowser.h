/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <vector>

#include "PluginProcessor.h"

namespace infekt::gui {

class PatchBrowser final : public juce::Component,
                           private juce::ListBoxModel {
public:
    explicit PatchBrowser(InfektJuceProcessor& processor);

    void show();
    void hide();
    void refresh();

    std::function<void()> onPatchLoaded;
    std::function<void(const juce::File&)> onUserPatchLoaded;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    struct Entry {
        int bank = 0; // 0 A, 1 B, 2 Init, 3 user file
        int slot = 0;
        juce::String name;
        Patch patch;
        juce::File file;
    };

    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics&, int width, int height,
                          bool selected) override;
    void listBoxItemDoubleClicked(int row, const juce::MouseEvent&) override;
    void returnKeyPressed(int row) override;

    void setBank(int bank);
    void scanUserEntries();
    void rebuildFilter();
    void loadRow(int row);
    bool isCurrent(const Entry&) const;

    InfektJuceProcessor& processor_;
    juce::Rectangle<int> panel_;
    juce::Label title_;
    juce::TextButton initTab_, aTab_, bTab_, userTab_, close_;
    juce::TextEditor search_;
    std::vector<Entry> entries_;
    std::vector<int> filtered_;
    juce::ListBox list_;
    Patch current_;
    int bank_ = 0;
    int selected_ = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PatchBrowser)
};

} // namespace infekt::gui
