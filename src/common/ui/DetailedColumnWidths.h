// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Detailed view's column widths (RefreshListBox and the files box's resize), toolkit-neutral:
// each automatic column as wide as its widest measured text, never narrower than its header's
// minimum; in Smart Mode the Name column gives up what the panel lacks, down to the width that
// shows most names (the 85th percentile's, 20 % more) or three quarters of the panel, never
// below its minimum; on a resize it takes back what the panel can give, up to its full width.
// Native's panel and the Qt panes size their columns alike; each measures its own text.

#include <algorithm>
#include <cstdint>
#include <vector>

struct DetailedColumn
{
    int width = 0;    // measured (an automatic column) or the user's (a fixed one)
    int minWidth = 0; // the header's minimum (CHeaderLine::SetMinWidths)
    bool fixed = false;
};

struct DetailedColumnWidthsResult
{
    std::vector<int> widths;
    int total = 0;
    bool nameNarrowed = false; // NarrowedNameColumn: Smart Mode took width from Name
};

// WidthOfMostOfNames: the 85th percentile of the rows' Name widths, 20 % more; the full width
// when 44 % more would show every name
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

// The narrowest Smart Mode leaves Name: most names' width, at most three quarters of the panel's
// file area, at least the column's minimum
inline int NameColumnFloor(int mostNamesWidth, int nameMinWidth, int filesWidth)
{
    std::uint32_t floor = static_cast<std::uint32_t>(mostNamesWidth);
    if (floor > static_cast<std::uint32_t>(0.75 * filesWidth))
        floor = static_cast<std::uint32_t>(0.75 * filesWidth);
    if (floor < static_cast<std::uint32_t>(nameMinWidth))
        floor = static_cast<std::uint32_t>(nameMinWidth);
    return static_cast<int>(floor);
}

// RefreshListBox: the columns (Name first) clamped to their minimums, then Smart Mode's narrowing
// when the files box knows its width ('filesWidth' > 0)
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

// GetResidualColumnWidth: what the file area leaves Name beside the other columns, 0 .. its full
// width ('fullName' 0: the current width)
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

// The header's menu, "Automatic Column Width" on a column: it gets its own width or gives it up.
// Name taking its own width keeps what the panel leaves it (NameColumnResidual); Name giving it
// up turns Smart Mode off; another column keeps its current width either way.
struct ColumnWidthToggle
{
    bool fixed = false;       // the column's own width now
    bool setWidth = false;    // the column's width set to 'width'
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

// Smart Mode as the header's menu shows it: on only while Name has no width of its own
inline bool SmartModeChecked(bool nameFixed, bool smartMode)
{
    return !nameFixed && smartMode;
}

// ToggleSmartColumnMode: the menu's check flipped; turning it on gives Name back its automatic
// width (Smart Mode works only for it)
struct SmartModeToggle
{
    bool smartMode = false;
    bool nameAutomatic = false; // Name's own width given up
};

inline SmartModeToggle SmartModeToggled(bool nameFixed, bool smartMode)
{
    SmartModeToggle t;
    t.smartMode = !SmartModeChecked(nameFixed, smartMode);
    t.nameAutomatic = t.smartMode && nameFixed;
    return t;
}

// The files box's resize in Smart Mode: Name the residual, never below the floor
inline int SmartNameColumnWidth(int residual, int mostNamesWidth, int nameMinWidth, int filesWidth)
{
    const std::uint32_t floor = static_cast<std::uint32_t>(NameColumnFloor(mostNamesWidth, nameMinWidth, filesWidth));
    return static_cast<int>((std::max)(static_cast<std::uint32_t>(residual), floor));
}
