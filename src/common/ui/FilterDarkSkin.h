// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/MainFramePalette.h"

#include <algorithm>

constexpr SalRgb FilterDarkLine{55, 55, 58};
constexpr SalRgb FilterDarkFrame{62, 62, 66};
constexpr SalRgb FilterDarkButton{52, 52, 56};
constexpr SalRgb FilterDarkSectionLine{82, 82, 86};

struct FilterDarkRect
{
    int left = 0, top = 0, right = 0, bottom = 0;
};

struct FilterDarkPoint
{
    int x = 0, y = 0;
};

inline int FilterDarkLineY(const FilterDarkRect& r)
{
    return (std::max)(r.top, (std::min)(r.bottom - 1, (r.top + r.bottom) / 2));
}

inline FilterDarkRect FilterDarkButtonRect(const FilterDarkRect& client, int scrollWidth)
{
    const int width = (std::max)(scrollWidth, client.bottom - client.top);
    return {(std::max)(client.left + 1, client.right - width - 1), client.top + 1, client.right - 1, client.bottom - 1};
}

inline FilterDarkRect FilterDarkTextRect(const FilterDarkRect& client, const FilterDarkRect& button)
{
    FilterDarkRect text = client;
    text.left += 4;
    text.right = (std::max)(text.left, button.left - 3);
    return text;
}

inline FilterDarkRect FilterDarkCheckRect(const FilterDarkRect& client)
{
    const int size = (std::max)(9, (std::min)(13, client.bottom - client.top - 4));
    const int top = client.top + (std::max)(1, (client.bottom - client.top - size) / 2);
    return {client.left + 4, top, client.left + 4 + size, top + size};
}

inline void FilterDarkDownArrow(const FilterDarkRect& r, FilterDarkPoint out[3])
{
    const int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
    out[0] = {cx - 3, cy - 1};
    out[1] = {cx + 4, cy - 1};
    out[2] = {cx, cy + 3};
}

inline void FilterDarkUpArrow(const FilterDarkRect& r, FilterDarkPoint out[3])
{
    const int cx = (r.left + r.right) / 2, cy = (r.top + r.bottom) / 2;
    out[0] = {cx - 3, cy + 2};
    out[1] = {cx + 4, cy + 2};
    out[2] = {cx, cy - 2};
}

inline void FilterDarkCheckMark(const FilterDarkRect& r, FilterDarkPoint out[3])
{
    const int left = r.left + (std::max)(2, (r.right - r.left) / 4);
    const int midY = (r.top + r.bottom) / 2;
    out[0] = {left, midY};
    out[1] = {left + 3, midY + 3};
    out[2] = {r.right - 2, r.top + 3};
}
