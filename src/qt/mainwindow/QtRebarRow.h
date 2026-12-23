// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <vector>

namespace sally::qt
{
struct QtRebarRowBand
{
    int cx = 0;
    int minWidth = 0;
    bool fixedSize = false;
};

constexpr int RebarBandSeparator = 2;
constexpr int RebarPostChild = 4;

inline std::vector<int> LayoutRebarRow(int rowWidth, const std::vector<QtRebarRowBand>& bands,
                                       int separator = RebarBandSeparator)
{
    std::vector<int> widths;
    if (bands.empty())
        return widths;
    int used = 0;
    for (size_t i = 0; i < bands.size(); ++i)
    {
        widths.push_back(std::max(bands[i].minWidth, bands[i].cx));
        used += widths.back() + (i > 0 ? separator : 0);
    }
    int extra = rowWidth - used;
    if (extra < 0)
    {
        int shrink = -extra;
        for (size_t i = bands.size(); i-- > 0 && shrink > 0;)
        {
            const int width = std::max(widths[i] - shrink, bands[i].minWidth);
            shrink -= widths[i] - width;
            widths[i] = width;
        }
    }
    else if (extra > 0)
    {
        const int firstMinimum = bands.front().minWidth;
        size_t grow = bands.size();
        for (size_t i = bands.size(); i-- > 0;)
        {
            if (widths[i] > firstMinimum && !bands[i].fixedSize)
            {
                grow = i;
                break;
            }
        }
        if (grow == bands.size())
        {
            for (size_t i = bands.size(); i-- > 0;)
            {
                if (bands[i].minWidth == firstMinimum)
                {
                    grow = i;
                    break;
                }
            }
        }
        if (grow < bands.size())
            widths[grow] += extra;
    }
    return widths;
}
}
