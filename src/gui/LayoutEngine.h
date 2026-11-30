/* SPDX-License-Identifier: AGPL-3.0-only */
/* The editor's layout: the tables of ui_layout.h turned into rectangles.  The
 * HTML mockup (mockup/app.js) runs the same arithmetic, so both show the same
 * geometry; positions round as JavaScript's Math.round does (floor(x + 0.5)). */
#pragma once

#include <juce_graphics/juce_graphics.h>

#include <vector>

#include "ui_layout.h"

namespace infekt::gui::layout {

int round(double x);

/* the pages' area on the 1120 x 620 canvas */
juce::Rectangle<int> contentArea();

struct Placed {
    int index = 0;                    /* a section (kSections) or a control (kControls) */
    juce::Rectangle<int> bounds;
};

/* every section of a page, in canvas coordinates */
std::vector<Placed> layoutPage(int page, juce::Rectangle<int> area);

/* a section's body (below its header strip) */
juce::Rectangle<int> bodyOf(juce::Rectangle<int> section);

/* a rows section's controls; the separators' y between its rows */
void layoutRows(const ui::Section& section, juce::Rectangle<int> body,
                std::vector<Placed>& controls, std::vector<int>& separators);

/* a grid section's controls */
void layoutGrid(const ui::Section& section, juce::Rectangle<int> body,
                std::vector<Placed>& controls);

/* the matrix: x of slot, source, arrow, destination, amount, value */
struct MatrixColumns {
    int x[6] = {};
    int sourceWidth = 0;
    int destWidth = 0;
};
inline constexpr int kMatrixSlotW = 30, kMatrixArrowW = 14, kMatrixAmountW = 110,
                     kMatrixValueW = 38, kMatrixGap = 6, kMatrixHeadH = 18;
MatrixColumns matrixColumns(juce::Rectangle<int> body);
/* matrix row i (0..8) */
juce::Rectangle<int> matrixRow(juce::Rectangle<int> body, int row);

/* the signal flow's boxes (kChain order) */
inline constexpr int kChainNodeH = 22, kChainArrowW = 20;
std::vector<juce::Rectangle<int>> layoutChain(juce::Rectangle<int> body);

} // namespace infekt::gui::layout
