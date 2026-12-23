// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// ::PrintDiskSize's whole text (sally_viewer_enumeration.cpp), toolkit-neutral: native's PrintDiskSize and the Qt
// plugin host's SalamanderGeneral->PrintDiskSize both call it with the language's strings and the locale's
// separators. Its units part alone is PaneDiskSizeText (common/PaneColumnText.h).

#include "PaneColumnText.h"

#include <cstdint>
#include <functional>
#include <string>

// The language's strings and the locale's separators ::PrintDiskSize uses
struct PaneDiskSizeStrings
{
    PaneSizeUnits units = {L"B", L"KB", L"MB", L"GB", L"TB", L"PB", L"EB"}; // IDS_SIZE_B..IDS_SIZE_EB
    std::wstring decimal = L".";                                           // DecimalSeparator
    std::wstring thousands;                                                // ThousandsSeparator (NumberToStr)
    std::wstring kilobytes = L"KB";                                        // IDS_SIZE_KB (mode 3)
    // modes 1 and 2: IDS_PLURAL_X_BYTES expanded for the size (ExpandPluralStringOwnedW), its %s left for the number:
    // "%s bytes" - each build its own plural expansion
    std::function<std::wstring(std::uint64_t size)> bytes;
};

// ::PrintDiskSize(size, mode): mode 0 "1.18 MB"; 1 "1,234,567 bytes (1.18 MB)" (the bytes, then the units part in
// parentheses, which names nothing below a kilobyte: "332 bytes"; native's own comment "1 230 000 bytes, 1.23 MB" was
// not what it printed); 2 the bytes only; 3 whole kilobytes rounded up ("1,206 KB"); 4 three significant digits
// always ("2.00 MB"). Without a 'bytes' callback modes 1 and 2 have no bytes part.
inline std::wstring PaneDiskSizeFullText(std::uint64_t size, int mode, const PaneDiskSizeStrings& s)
{
    std::wstring result;
    if ((mode == 1 || mode == 2) && s.bytes)
    {
        // the plural expanded for the size, then FormatStrW's %s: the grouped number (every Sally catalog's
        // IDS_PLURAL_X_BYTES has exactly one %, a %s)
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
