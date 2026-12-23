// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// The detailed view's cell texts, toolkit-neutral: what native's column callbacks write
// (InternalGetSize, InternalGetDate/Time, InternalGetAttr) as pure functions with every input
// explicit - the locale's separator, the date and time already formatted by the platform, the
// language's "DIR". Native's callbacks and the Qt panes both call them.

#include "PaneRow.h"
#include "SalWinTypes.h" // SYSTEMTIME, FILETIME

#include <array>
#include <charconv>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// NumberToStr: decimal digits grouped by three with the locale's thousands separator (the
// locale's grouping pattern is not used: native groups by three always)
inline std::wstring PaneGroupedNumber(std::uint64_t value, const std::wstring& thousands)
{
    const std::wstring digits = std::to_wstring(value);
    if (thousands.empty() || digits.size() <= 3)
        return digits;
    std::wstring result;
    const size_t separators = (digits.size() - 1) / 3;
    result.reserve(digits.size() + separators * thousands.size());
    const size_t firstGroup = digits.size() - separators * 3;
    result.append(digits, 0, firstGroup);
    for (size_t offset = firstGroup; offset < digits.size(); offset += 3)
    {
        result += thousands;
        result.append(digits, offset, 3);
    }
    return result;
}

// IDS_SIZE_B, _KB, _MB, _GB, _TB, _PB, _EB: the language's units
using PaneSizeUnits = std::array<std::wstring, 7>;

// PrintDiskSize's units part: mode 0 "1.23 MB" (the directory line's free space, the Tiles view's size),
// mode 1 " (1.23 MB)" (after the bytes; nothing below a kilobyte), mode 4 "2.00 MB" (three significant
// digits always). The size reduced by 1024 until below 1023.5 of a unit, printed with three significant
// digits (four from 999.5, so "1000" rather than "1e+03"), the point the locale's decimal separator.
inline std::wstring PaneDiskSizeText(std::uint64_t size, int mode, const PaneSizeUnits& units, const std::wstring& decimal)
{
    int i = 0;
    while (size > 0xFFFFFFFFull) // reduced in integers first, then in double
    {
        size /= 1024;
        i++;
    }
    double value = static_cast<double>(size);
    for (; i < 6; i++)
    {
        if (value >= 1023.5)
            value /= 1024;
        else
            break;
    }
    if (i == 0 && mode != 0 && mode != 4)
        return std::wstring(); // mode 1 names no bytes
    if (value > 0.01)
        value += 1E-7; // only three digits are used: no 0.9999999 rounding glitch
    else
        value = 0;
    if (value >= 999.5 && value < 1000)
        value = 1000; // "%.3g" would not round it up
    char digits[32];
    const auto printed = std::to_chars(digits, digits + sizeof(digits), value, std::chars_format::general, value >= 1000 ? 4 : 3);
    std::wstring n(digits, printed.ptr); // "%.3g" / "%.4g" in the C locale
    if (mode == 4 && value < 1000)
    {
        if (n.size() == 1)
            n += L".00"; // "2" -> "2.00"
        else if (n[1] == L'.')
        {
            if (n.size() == 3)
                n += L'0'; // "2.2" -> "2.20"
        }
        else if (n.size() == 2)
            n += L".0"; // "22" -> "22.0"
    }
    const std::wstring::size_type point = n.find_last_of(L'.');
    if (point != std::wstring::npos)
        n.replace(point, 1, decimal);
    std::wstring text = mode == 1 ? L" (" : L"";
    text += n;
    text += L' ';
    text += units[static_cast<size_t>(i)];
    if (mode == 1)
        text += L')';
    return text;
}

// The Attr column: R H S A T C E O for read-only, hidden, system, archive, temporary, compressed,
// encrypted, offline (the display order; the attribute sort orders by another key)
inline std::wstring PaneAttrText(std::uint32_t attr)
{
    std::wstring text;
    if (attr & 0x00000001) // FILE_ATTRIBUTE_READONLY
        text += L'R';
    if (attr & 0x00000002) // FILE_ATTRIBUTE_HIDDEN
        text += L'H';
    if (attr & 0x00000004) // FILE_ATTRIBUTE_SYSTEM
        text += L'S';
    if (attr & 0x00000020) // FILE_ATTRIBUTE_ARCHIVE
        text += L'A';
    if (attr & 0x00000100) // FILE_ATTRIBUTE_TEMPORARY
        text += L'T';
    if (attr & 0x00000800) // FILE_ATTRIBUTE_COMPRESSED
        text += L'C';
    if (attr & 0x00004000) // FILE_ATTRIBUTE_ENCRYPTED
        text += L'E';
    if (attr & 0x00001000) // FILE_ATTRIBUTE_OFFLINE
        text += L'O';
    return text;
}

// On disk, the ".." native synthesizes when a folder lists none is dated 1602-01-01 00:00:00.000
// local time; its Date and Time cells stay empty
inline bool PaneIsBlankUpDirTime(bool upDir, const SYSTEMTIME& local)
{
    return upDir && local.wYear == 1602 && local.wMonth == 1 && local.wDay == 1 && local.wHour == 0 &&
           local.wMinute == 0 && local.wSecond == 0 && local.wMilliseconds == 0;
}

// What the cells of a listed row depend on beyond the row
struct PaneCellFormats
{
    std::wstring thousands;      // the locale's thousands separator
    std::wstring decimal = L"."; // the locale's decimal separator
    PaneSizeUnits sizeUnits = {L"B", L"KB", L"MB", L"GB", L"TB", L"PB", L"EB"}; // IDS_SIZE_B..IDS_SIZE_EB
    std::wstring dirText;        // IDS_DIRCOLUMN: the Size of a directory without a computed size
    std::wstring invalidText;    // IDS_INVALID_DATEORTIME: a time that cannot be converted
    // the platform's short date and long time (with seconds) of a local time
    std::function<std::wstring(const SYSTEMTIME&)> date;
    std::function<std::wstring(const SYSTEMTIME&)> time;
    // UTC FILETIME ticks to local SYSTEMTIME (native: the current bias); false when it cannot
    std::function<bool(std::uint64_t, SYSTEMTIME&)> toLocal;
};

// The Size cell (the bytes format, native's default): a directory or ".." without a computed size
// shows "DIR"; anything else its size grouped
inline std::wstring PaneSizeCellText(PaneRowKind kind, bool sizeValid, std::uint64_t size, const PaneCellFormats& f)
{
    if (kind != PaneRowKind::File && !sizeValid)
        return f.dirText;
    return PaneGroupedNumber(size, f.thousands);
}

// The detailed view's default cells after Name, in its columns' order - Size, Date, Time, Attr - for
// a row listed from disk ('kind', the size, 'lastWrite' in UTC ticks, the attributes; 'sizeValid': a
// folder's counted size)
// The detailed cells of a row listed from disk, one at a time: 0 Size, 1 Date, 2 Time, 3 Attr (the order of
// PaneDetailedDiskCells) - so a view can make only the cells it shows, when it shows them, as native's
// DrawBriefDetailedItem formats only the row it draws; an index past Attr is empty
constexpr int PaneDetailedDiskCellCount = 4;

inline std::wstring PaneDetailedDiskCell(int cell, PaneRowKind kind, std::uint64_t size, std::uint64_t lastWrite,
                                         std::uint32_t attributes, const PaneCellFormats& f, bool sizeValid = false)
{
    if (cell == 0)
        return PaneSizeCellText(kind, sizeValid, size, f);
    if (cell == 3)
        return PaneAttrText(attributes);
    if (cell != 1 && cell != 2)
        return std::wstring();
    SYSTEMTIME local{};
    if (!f.toLocal || !f.toLocal(lastWrite, local))
        return f.invalidText;
    if (PaneIsBlankUpDirTime(kind == PaneRowKind::UpDir, local))
        return std::wstring();
    if (cell == 1)
        return f.date ? f.date(local) : std::wstring();
    return f.time ? f.time(local) : std::wstring();
}

inline std::vector<std::wstring> PaneDetailedDiskCells(PaneRowKind kind, std::uint64_t size, std::uint64_t lastWrite,
                                                       std::uint32_t attributes, const PaneCellFormats& f,
                                                       bool sizeValid = false)
{
    std::vector<std::wstring> cells;
    for (int cell = 0; cell < PaneDetailedDiskCellCount; cell++)
        cells.push_back(PaneDetailedDiskCell(cell, kind, size, lastWrite, attributes, f, sizeValid));
    return cells;
}

// GetTileTexts for a row listed from disk: the name; the size (PrintDiskSize mode 0; nothing for a
// directory without a computed size); the date, a space and the time (the language's "invalid" for each
// when the time cannot be converted; nothing for the ".." native dates 1602-01-01)
struct PaneTilesTexts
{
    std::wstring name, size, dateTime;
};

inline PaneTilesTexts PaneTilesDiskTexts(PaneRowKind kind, const std::wstring& name, bool sizeValid, std::uint64_t size,
                                         std::uint64_t lastWrite, const PaneCellFormats& f)
{
    PaneTilesTexts t;
    t.name = name;
    if (kind == PaneRowKind::File || sizeValid)
        t.size = PaneDiskSizeText(size, 0, f.sizeUnits, f.decimal);
    SYSTEMTIME local{};
    if (!f.toLocal || !f.toLocal(lastWrite, local))
        t.dateTime = f.invalidText + L" " + f.invalidText;
    else if (!PaneIsBlankUpDirTime(kind == PaneRowKind::UpDir, local))
        t.dateTime = (f.date ? f.date(local) : std::wstring()) + L" " + (f.time ? f.time(local) : std::wstring());
    return t;
}
