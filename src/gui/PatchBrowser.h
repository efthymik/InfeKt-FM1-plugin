/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "PluginProcessor.h"

namespace infekt::gui {

class PatchBrowser final : public juce::Component,
                           private juce::ListBoxModel {
public:
    enum class RowKind { patch, folder, back, bank };

    struct RowInfo {
        RowKind kind = RowKind::patch;
        juce::String label;
        juce::String detail;
        bool current = false;
    };

    explicit PatchBrowser(InfektJuceProcessor& processor);

    void show();
    void hide();
    void refresh();

    /* The visible list, for keyboard/test access and the row snapshots. */
    int visibleRowCount() const;
    RowInfo rowInfo(int row) const;
    void activateRow(int row);
    void rowClicked(int row, bool rightClick, int clickCount);
    void dismissIfClickOutside(juce::Point<int> position);
    bool insideUserFolder() const;
    juce::String breadcrumb() const;
    juce::String userFolderPath() const;

    std::function<void()> onPatchLoaded;
    std::function<void(const juce::File&)> onUserPatchLoaded;
    /* A loose multi-patch .syx is imported into a folder, never loaded as a
     * single user patch (saving would overwrite the rest of the bank). */
    std::function<void(const juce::File&)> onBankFileImport;

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;
    void mouseDown(const juce::MouseEvent&) override;

private:
    struct Entry {
        RowKind kind = RowKind::patch;
        int bank = 0; // 0 A, 1 B, 2 Init, 3 user
        int slot = 0;
        juce::String name;
        juce::String detail;
        Patch patch;
        juce::File file;
        juce::File folder;
    };

    /* Parsed once per (path, mtime, size): refresh() no longer re-reads every
     * .syx file on the message thread. */
    struct CachedFile {
        juce::int64 modified = 0;
        juce::int64 size = -1;
        std::vector<ParsedPatch> patches;
    };

    int getNumRows() override;
    void paintListBoxItem(int row, juce::Graphics&, int width, int height,
                          bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override;
    void returnKeyPressed(int row) override;

    void setBank(int bank);
    void scanUserEntries();
    void rebuildFilter();
    void goBack();
    void loadRow(int row);
    bool isCurrent(const Entry&) const;
    juce::String entryLabel(const Entry&) const;
    void updateBreadcrumb();

    InfektJuceProcessor& processor_;
    std::map<std::string, CachedFile> fileCache_;
    juce::Rectangle<int> panel_;
    juce::Label title_, crumb_;
    juce::TextButton initTab_, aTab_, bTab_, userTab_, close_;
    juce::TextEditor search_;
    std::vector<Entry> entries_;
    std::vector<int> filtered_;
    juce::ListBox list_;
    Patch current_;
    int bank_ = 0;
    juce::File currentUserFolder_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PatchBrowser)
};

} // namespace infekt::gui
