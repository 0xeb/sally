// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneColumnText.h"

#include <cstdint>
#include <functional>
#include <string>

struct PaneDiskSizeStrings
{
    PaneSizeUnits units = {L"B", L"KB", L"MB", L"GB", L"TB", L"PB", L"EB"};
    std::wstring decimal = L".";
    std::wstring thousands;
    std::wstring kilobytes = L"KB";
    std::function<std::wstring(std::uint64_t size)> bytes;
};

inline std::wstring PaneDiskSizeFullText(std::uint64_t size, int mode, const PaneDiskSizeStrings& s)
{
    std::wstring result;
    if ((mode == 1 || mode == 2) && s.bytes)
    {
        result = s.bytes(size);
        const size_t at = result.find(L"%s");
        if (at != std::wstring::npos)
            result.replace(at, 2, PaneGroupedNumber(size, s.thousands));
    }
    switch (mode)
    {
    case 0:
    case 1:
    case 4:
        result += PaneDiskSizeText(size, mode, s.units, s.decimal);
        break;
    case 3:
        result = PaneGroupedNumber((size + 1023) / 1024, s.thousands) + L' ' + s.kilobytes;
        break;
    }
    return result;
}
