/* SPDX-License-Identifier: AGPL-3.0-only */
#include "LayoutEngine.h"

#include <algorithm>
#include <cmath>

namespace infekt::gui::layout {

namespace m = ui::metrics;

int round(double x)
{
    return static_cast<int>(std::floor(x + 0.5));
}

juce::Rectangle<int> contentArea()
{
    const int y = m::headerH + m::navH + m::padY;
    return {m::padX, y, m::canvasW - 2 * m::padX, m::canvasH - y - m::footerH - m::padY};
}

namespace {

void layoutNode(int index, juce::Rectangle<int> r, std::vector<Placed>& out)
{
    const ui::Node& node = ui::kNodes[index];
    if (node.dir == 0) {
        out.push_back({node.section, r});
        return;
    }
    const bool horizontal = node.dir == 1;
    const double total = (horizontal ? r.getWidth() : r.getHeight())
                       - static_cast<double>(m::gap) * (node.count - 1);
    double fixed = 0.0, weights = 0.0;
    for (int i = 0; i < node.count; ++i) {
        const ui::Node& child = ui::kNodes[node.first + i];
        if (child.px > 0.0)
            fixed += child.px;
        else
            weights += child.weight;
    }
    const double rest = std::max(0.0, total - fixed);
    double pos = horizontal ? r.getX() : r.getY();
    for (int i = 0; i < node.count; ++i) {
        const ui::Node& child = ui::kNodes[node.first + i];
        const double size = child.px > 0.0 ? child.px
                          : (weights > 0.0 ? rest * child.weight / weights : 0.0);
        const int a = round(pos), b = round(pos + size);
        if (horizontal)
            layoutNode(node.first + i, {a, r.getY(), b - a, r.getHeight()}, out);
        else
            layoutNode(node.first + i, {r.getX(), a, r.getWidth(), b - a}, out);
        pos += size + m::gap;
    }
}

} // namespace

std::vector<Placed> layoutPage(int page, juce::Rectangle<int> area)
{
    std::vector<Placed> out;
    layoutNode(ui::kPages[page].root, area, out);
    return out;
}

juce::Rectangle<int> bodyOf(juce::Rectangle<int> s)
{
    return {s.getX() + m::bodyX, s.getY() + m::secHead + m::bodyTop,
            s.getWidth() - 2 * m::bodyX, s.getHeight() - m::secHead - m::bodyTop - m::bodyBottom};
}

void layoutRows(const ui::Section& section, juce::Rectangle<int> body,
                std::vector<Placed>& controls, std::vector<int>& separators)
{
    const int cellH = section.small ? m::smallH : m::cellH;
    const int n = section.rowCount;
    const int firstPlaced = static_cast<int>(controls.size());
    const juce::String title(section.title);
    const bool envelopeSection = title == "FILTER ENVELOPE" || title == "AMP ENVELOPE";
    const double gapY = std::max(0.0, (body.getHeight() - static_cast<double>(n) * cellH) / (n + 1));
    for (int i = 0; i < n; ++i) {
        const ui::Row& row = ui::kRows[section.firstRow + i];
        const double y = body.getY() + gapY + i * (cellH + gapY);
        if (i > 0)
            separators.push_back(round(y - gapY / 2.0));
        double sum = 0.0;
        for (int j = 0; j < row.count; ++j)
            sum += ui::kControls[row.first + j].width;
        if (envelopeSection && row.count == 5) {
            /* the inline envelope CURVE well takes the left 96 px */
            const double graphW = 96.0;
            const double space = std::max(0.0, (body.getWidth() - graphW - sum) / (row.count + 1));
            double x = body.getX() + space / 2.0 + graphW + space;
            for (int j = 0; j < row.count; ++j) {
                const ui::Control& c = ui::kControls[row.first + j];
                controls.push_back({row.first + j, {round(x), round(y), c.width, cellH}});
                x += c.width + space;
            }
            continue;
        }
        const double space = std::max(0.0, (body.getWidth() - sum) / row.count);
        double x = body.getX() + space / 2.0;
        for (int j = 0; j < row.count; ++j) {
            const ui::Control& c = ui::kControls[row.first + j];
            controls.push_back({row.first + j, {round(x), round(y), c.width, cellH}});
            x += c.width + space;
        }
    }

    /* The FILTERS middle row stretches between the outer edges of the two
     * filter rows: ROUTING's segmented box lines up with the left arrow of
     * the FILTER selector, CUT LINK's LED switch with the right edge of the
     * ENV POL widget; BALANCE and KEY BASE sit evenly in between. */
    if (juce::String(section.title) == "FILTERS" && n == 3) {
        auto find = [&](const char* id) -> Placed* {
            for (std::size_t k = static_cast<std::size_t>(firstPlaced); k < controls.size(); ++k)
                if (juce::String(ui::kControls[controls[k].index].id) == id)
                    return &controls[k];
            return nullptr;
        };
        Placed* filter1 = find("p051");
        Placed* envPol = find("p158");
        Placed* routing = find("p053");
        Placed* balance = find("p048");
        Placed* keyBase = find("p161");
        Placed* cutLink = find("p160");
        if (filter1 && envPol && routing && balance && keyBase && cutLink) {
            /* Visual insets inside the controls: the FILTER selector's curve
             * well starts 3 px in; the segmented grids (ROUTING, ENV POL)
             * have a 4 px inset; the centered LED switch is 11 px in from
             * each edge of its 62 px control. A 116 px flow schematic sits
             * right beside ROUTING, then BALANCE and KEY BASE. */
            const int routeX = filter1->bounds.getX() - 1;
            const int ledInset = (cutLink->bounds.getWidth() - m::ledW) / 2;
            const int linkX = envPol->bounds.getRight() - 4
                            - (cutLink->bounds.getWidth() - ledInset);
            routing->bounds.setX(routeX);
            cutLink->bounds.setX(linkX);
            const int innerLeft = routeX + routing->bounds.getWidth();
            const int innerRight = linkX;
            const int balW = balance->bounds.getWidth();
            const int keyW = keyBase->bounds.getWidth();
            const int flowW = 116;
            const double gap = (innerRight - innerLeft - balW - keyW - flowW) / 4.0;
            balance->bounds.setX(round(innerLeft + gap + flowW + gap));
            keyBase->bounds.setX(round(innerLeft + gap + flowW + gap + balW + gap));
        }
    }
}

void layoutGrid(const ui::Section& section, juce::Rectangle<int> body,
                std::vector<Placed>& controls)
{
    const int cellH = section.small ? m::smallH : m::cellH;
    const double colW = static_cast<double>(body.getWidth()) / section.cols;
    struct Spot { int control, col, row; };
    std::vector<Spot> spots;
    int col = 0, row = 0;
    for (int i = 0; i < section.itemCount; ++i) {
        const ui::Control& c = ui::kControls[section.firstItem + i];
        if (col + c.span > section.cols) {
            col = 0;
            ++row;
        }
        spots.push_back({section.firstItem + i, col, row});
        col += c.span;
    }
    const int rows = section.itemCount > 0 ? row + 1 : 0;
    const double gapY = std::max(0.0, (body.getHeight() - static_cast<double>(rows) * cellH) / (rows + 1));
    for (const auto& s : spots) {
        const ui::Control& c = ui::kControls[s.control];
        const int w = c.span > 1 ? round(c.span * colW - 8.0) : c.width;
        const int x = round(body.getX() + s.col * colW + (c.span * colW - w) / 2.0);
        const int y = round(body.getY() + gapY + s.row * (cellH + gapY));
        controls.push_back({s.control, {x, y, w, cellH}});
    }
}

MatrixColumns matrixColumns(juce::Rectangle<int> body)
{
    const double flex = body.getWidth() - (kMatrixSlotW + kMatrixArrowW + kMatrixValueW)
                      - 5.0 * kMatrixGap;
    const double srcW = flex * 0.31, dstW = flex * 0.31, amtW = flex * 0.38;
    double xs[6];
    xs[0] = body.getX();
    xs[1] = xs[0] + kMatrixSlotW + kMatrixGap;
    xs[2] = xs[1] + srcW + kMatrixGap;
    xs[3] = xs[2] + kMatrixArrowW + kMatrixGap;
    xs[4] = xs[3] + dstW + kMatrixGap + 10.0;
    xs[5] = xs[4] + amtW + kMatrixGap;
    MatrixColumns c;
    for (int i = 0; i < 6; ++i)
        c.x[i] = round(xs[i]);
    c.sourceWidth = round(srcW);
    c.destWidth = round(dstW);
    c.amountWidth = round(amtW);
    return c;
}

juce::Rectangle<int> matrixRow(juce::Rectangle<int> body, int row)
{
    const double rowH = (body.getHeight() - kMatrixHeadH) / 9.0;
    const int y0 = round(body.getY() + kMatrixHeadH + row * rowH);
    const int y1 = round(body.getY() + kMatrixHeadH + (row + 1) * rowH);
    return {body.getX(), y0, body.getWidth(), y1 - y0};
}

std::vector<juce::Rectangle<int>> layoutChain(juce::Rectangle<int> body)
{
    std::vector<juce::Rectangle<int>> boxes;
    const int lines = ui::kChainLines;
    const double gapY = std::max(0.0, (body.getHeight() - static_cast<double>(lines) * kChainNodeH) / (lines + 1));
    const int count = static_cast<int>(sizeof ui::kChain / sizeof ui::kChain[0]);
    for (int line = 0; line < lines; ++line) {
        int total = 0, inLine = 0;
        for (int i = 0; i < count; ++i)
            if (ui::kChain[i].line == line) {
                total += ui::kChain[i].width;
                ++inLine;
            }
        total += (inLine - 1) * kChainArrowW;
        int x = round(body.getX() + (body.getWidth() - total) / 2.0);
        const int y = round(body.getY() + gapY + line * (kChainNodeH + gapY));
        bool first = true;
        for (int i = 0; i < count; ++i) {
            if (ui::kChain[i].line != line)
                continue;
            if (!first)
                x += kChainArrowW;
            first = false;
            boxes.push_back({x, y, ui::kChain[i].width, kChainNodeH});
            x += ui::kChain[i].width;
        }
    }
    return boxes;
}

} // namespace infekt::gui::layout
