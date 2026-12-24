/* SPDX-License-Identifier: AGPL-3.0-only */
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

#include "InfektLookAndFeel.h"
#include "ui_layout.h"

namespace infekt {
class InfektJuceProcessor;
}

namespace infekt::gui {

/* The editor: a fixed 1120 x 620 canvas (the header with the patch display and
 * status line, five pages of sections), scaled as a whole.  The pages come
 * from resources/ui/layout.json (ui_layout.h)
 * renders the same tables. */
class InfektEditor final : public juce::AudioProcessorEditor {
public:
    explicit InfektEditor(InfektJuceProcessor& processor);
    ~InfektEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    void applyScale(const juce::String& mode);
    void applyAppearance(const juce::String& gui, const juce::String& chrome,
                         const juce::String& colorway);
    void showPatchBrowser();
    void hidePatchBrowser();
    void showPage(int page);
    juce::String scaleMode() const { return scaleMode_; }

    int currentPage() const;
    bool rawBytesTabVisible() const;
    void requestShowRawBytes();
    void confirmShowRawBytes();
    void cancelShowRawBytes();
    void setShowRawBytes(bool enabled);

    static constexpr int canvasWidth = ui::metrics::canvasW;
    static constexpr int canvasHeight = ui::metrics::canvasH;

private:
    class Content;

    InfektJuceProcessor& processor_;
    InfektLookAndFeel lookAndFeel_;
    std::unique_ptr<Content> content_;
    juce::TooltipWindow tooltip_{this, 700};
    juce::String scaleMode_ = "auto";
    bool applyingScale_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(InfektEditor)
};

} // namespace infekt::gui
