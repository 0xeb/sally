// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

struct DetailedColumn
{
    int width = 0;
    int minWidth = 0;
    bool fixed = false;
};

struct DetailedColumnWidthsResult
{
    std::vector<int> widths;
    int total = 0;
    bool nameNarrowed = false;
};

inline int NameColumnMostWidth(std::vector<int> rowWidths, int fullWidth)
{
    if (rowWidths.empty())
        return fullWidth;
    std::sort(rowWidths.begin(), rowWidths.end());
    std::uint32_t most = static_cast<std::uint32_t>(
        1.2 * rowWidths[static_cast<std::size_t>(static_cast<std::uint32_t>(rowWidths.size() * 0.85))]);
    if (most * 1.2 >= fullWidth)
        most = static_cast<std::uint32_t>(fullWidth);
    return static_cast<int>(most);
}

inline int NameColumnFloor(int mostNamesWidth, int nameMinWidth, int filesWidth)
{
    std::uint32_t floor = static_cast<std::uint32_t>(mostNamesWidth);
    if (floor > static_cast<std::uint32_t>(0.75 * filesWidth))
        floor = static_cast<std::uint32_t>(0.75 * filesWidth);
    if (floor < static_cast<std::uint32_t>(nameMinWidth))
        floor = static_cast<std::uint32_t>(nameMinWidth);
    return static_cast<int>(floor);
}

inline DetailedColumnWidthsResult DetailedColumnWidths(const std::vector<DetailedColumn>& columns, int mostNamesWidth,
                                                       bool smartMode, int filesWidth)
{
    DetailedColumnWidthsResult r;
    for (const DetailedColumn& c : columns)
    {
        const int width = (std::max)(c.width, c.minWidth);
        r.widths.push_back(width);
        r.total += width;
    }
    if (!columns.empty() && !columns[0].fixed && smartMode && filesWidth > 0)
    {
        const int narrow = r.total - filesWidth;
        if (narrow > 0)
        {
            const int floor = NameColumnFloor(mostNamesWidth, columns[0].minWidth, filesWidth);
            const int newWidth = (std::max)(r.widths[0] - narrow, floor);
            r.nameNarrowed = r.widths[0] > newWidth;
            r.total -= r.widths[0] - newWidth;
            r.widths[0] = newWidth;
        }
    }
    return r;
}

inline int NameColumnResidual(int filesWidth, int othersWidth, int fullName, int currentName)
{
    const int limit = fullName != 0 ? fullName : currentName;
    int residual = filesWidth - othersWidth;
    if (residual < 0)
        residual = 0;
    if (residual > limit)
        residual = limit;
    return residual;
}

struct ColumnWidthToggle
{
    bool fixed = false;
    bool setWidth = false;
    int width = 0;
    bool smartModeOff = false;
};

inline ColumnWidthToggle AutomaticColumnWidthToggled(bool name, bool wasFixed, int currentWidth, int residualName)
{
    ColumnWidthToggle t;
    t.fixed = !wasFixed;
    if (name)
    {
        if (t.fixed)
        {
            t.setWidth = true;
            t.width = residualName;
        }
        else
            t.smartModeOff = true;
    }
    else
    {
        t.setWidth = true;
        t.width = currentWidth;
    }
    return t;
}

inline bool SmartModeChecked(bool nameFixed, bool smartMode)
{
    return !nameFixed && smartMode;
}

struct SmartModeToggle
{
    bool smartMode = false;
    bool nameAutomatic = false;
};

inline SmartModeToggle SmartModeToggled(bool nameFixed, bool smartMode)
{
    SmartModeToggle t;
    t.smartMode = !SmartModeChecked(nameFixed, smartMode);
    t.nameAutomatic = t.smartMode && nameFixed;
    return t;
}

inline int SmartNameColumnWidth(int residual, int mostNamesWidth, int nameMinWidth, int filesWidth)
{
    const std::uint32_t floor = static_cast<std::uint32_t>(NameColumnFloor(mostNamesWidth, nameMinWidth, filesWidth));
    return static_cast<int>((std::max)(static_cast<std::uint32_t>(residual), floor));
}
