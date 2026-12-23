// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "PaneIcon.h"
#include "ui/StockIconNames.h"

// CAssociations::GetIconFromAssocAux classifies the original registry text, before
// expansion: paired %VARIABLE% is static; an unpaired placeholder such as %1 is dynamic.
inline bool PaneAssociationDynamicIcon(const std::wstring& text)
{
    for (size_t i = 0; i < text.size() && text[i] != L'\0'; ++i)
    {
        if (text[i] != L'%')
            continue;
        if (++i == text.size())
            return true;
        if (text[i] != L'%')
        {
            while (i < text.size() && text[i] != L'\0' && text[i] != L' ' && text[i] != L'%')
                ++i;
            if (i == text.size() || text[i] != L'%')
                return true;
        }
    }
    return false;
}

// Strip the quoted filename only for native's exact integer-index suffix grammar.
inline std::wstring PaneAssociationIconLocation(std::wstring location)
{
    const size_t comma = location.rfind(L',');
    if (comma == std::wstring::npos)
        return location;
    size_t number = comma + 1;
    while (number < location.size() && location[number] == L' ')
        ++number;
    if (number < location.size() && location[number] == L'-')
        ++number;
    if (number < location.size() && location[number] == L'+')
        ++number;
    const size_t digits = number;
    while (number < location.size() && location[number] >= L'0' && location[number] <= L'9')
        ++number;
    if (digits < number && number == location.size() && location.front() == L'"' &&
        comma > 1 && location[comma - 1] == L'"')
    {
        location.erase(comma - 1, 1);
        location.erase(0, 1);
    }
    return location;
}

inline bool PaneAssociationFileIconException(const std::wstring& ext)
{
    std::wstring folded;
    for (wchar_t c : ext)
        folded.push_back(static_cast<wchar_t>(std::towlower(c)));
    return folded == L"scr" || folded == L"pif" || folded == L"lnk";
}

// DrawIcon: a file shows its own icon, read from the file, when its extension is one of the
// per-file exceptions or its association's icon is dynamic (%1); every other file of the
// extension shares the association's icon, read once.
inline bool PaneAssociationPerFileIcon(const std::wstring& ext, bool dynamic)
{
    return dynamic || PaneAssociationFileIconException(ext);
}

// DrawIcon's fixed association cache slots; presence and openability are independent.
// An unknown executable uses NoAssociation unless it is one of the per-file exceptions.
inline int PaneAssociationFallbackIcon(const std::wstring& ext, bool present, bool openable)
{
    const bool exception = PaneAssociationFileIconException(ext);
    if (!present && !exception)
        return 0;
    if (PaneIsExecutableExtension(ext))
        return 2;
    return exception || openable ? 1 : 0;
}

inline StockIcon PaneAssociationStockIcon(int cacheSlot)
{
    return cacheSlot == 1 ? StockIcon::Document
         : cacheSlot == 2 ? StockIcon::Executable
         : cacheSlot == 3 ? StockIcon::Folder
                          : StockIcon::File;
}
