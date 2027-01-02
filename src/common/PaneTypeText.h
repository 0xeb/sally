// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneRow.h"

#include <cwctype>
#include <string>

struct PaneTypeNames
{
    std::wstring folder;
    std::wstring upDir;
    std::wstring common;
    std::wstring common2;
};

inline std::wstring PaneCommonFileTypeText(const std::wstring& ext, const PaneTypeNames& names)
{
    if (ext.empty() || ext.find(L' ') != std::wstring::npos)
        return names.common;
    std::wstring upper = ext;
    for (wchar_t& c : upper)
        c = static_cast<wchar_t>(std::towupper(static_cast<wint_t>(c)));
    std::wstring text = names.common2;
    const size_t at = text.find(L"%s");
    if (at == std::wstring::npos)
        return text;
    return text.replace(at, 2, upper);
}

inline std::wstring PaneTypeCellText(PaneRowKind kind, const std::wstring& ext, const std::wstring& associationType,
                                     const PaneTypeNames& names)
{
    if (kind == PaneRowKind::UpDir)
        return names.upDir;
    if (kind == PaneRowKind::Dir)
        return names.folder;
    return associationType.empty() ? PaneCommonFileTypeText(ext, names) : associationType;
}
