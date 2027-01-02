// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneRow.h"
#include "SalWinTypes.h"

#include <array>
#include <charconv>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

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

using PaneSizeUnits = std::array<std::wstring, 7>;

inline std::wstring PaneDiskSizeText(std::uint64_t size, int mode, const PaneSizeUnits& units, const std::wstring& decimal)
{
    int i = 0;
    while (size > 0xFFFFFFFFull)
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
        return std::wstring();
    if (value > 0.01)
        value += 1E-7;
    else
        value = 0;
    if (value >= 999.5 && value < 1000)
        value = 1000;
    char digits[32];
    const auto printed = std::to_chars(digits, digits + sizeof(digits), value, std::chars_format::general, value >= 1000 ? 4 : 3);
    std::wstring n(digits, printed.ptr);
    if (mode == 4 && value < 1000)
    {
        if (n.size() == 1)
            n += L".00";
        else if (n[1] == L'.')
        {
            if (n.size() == 3)
                n += L'0';
        }
        else if (n.size() == 2)
            n += L".0";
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

inline std::wstring PaneAttrText(std::uint32_t attr)
{
    std::wstring text;
    if (attr & 0x00000001)
        text += L'R';
    if (attr & 0x00000002)
        text += L'H';
    if (attr & 0x00000004)
        text += L'S';
    if (attr & 0x00000020)
        text += L'A';
    if (attr & 0x00000100)
        text += L'T';
    if (attr & 0x00000800)
        text += L'C';
    if (attr & 0x00004000)
        text += L'E';
    if (attr & 0x00001000)
        text += L'O';
    return text;
}

inline bool PaneIsBlankUpDirTime(bool upDir, const SYSTEMTIME& local)
{
    return upDir && local.wYear == 1602 && local.wMonth == 1 && local.wDay == 1 && local.wHour == 0 &&
           local.wMinute == 0 && local.wSecond == 0 && local.wMilliseconds == 0;
}

struct PaneCellFormats
{
    std::wstring thousands;
    std::wstring decimal = L".";
    PaneSizeUnits sizeUnits = {L"B", L"KB", L"MB", L"GB", L"TB", L"PB", L"EB"};
    std::wstring dirText;
    std::wstring invalidText;
    std::function<std::wstring(const SYSTEMTIME&)> date;
    std::function<std::wstring(const SYSTEMTIME&)> time;
    std::function<bool(std::uint64_t, SYSTEMTIME&)> toLocal;
};

inline std::wstring PaneSizeCellText(PaneRowKind kind, bool sizeValid, std::uint64_t size, const PaneCellFormats& f)
{
    if (kind != PaneRowKind::File && !sizeValid)
        return f.dirText;
    return PaneGroupedNumber(size, f.thousands);
}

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
