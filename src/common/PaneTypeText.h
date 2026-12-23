// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Type column's text, toolkit-neutral (InternalGetType, GetCommonFileTypeStr): a folder the
// shell's type name for folders, ".." "Upper Directory", a file its association's type, else
// "<EXT> File" with the extension upper-cased, else "File". The platform gives the names; the
// language gives the rest.

#include "PaneRow.h"

#include <cwctype>
#include <string>

struct PaneTypeNames
{
    std::wstring folder;  // FolderTypeName: the shell's type name of a folder
    std::wstring upDir;   // IDS_UPDIRTYPENAME
    std::wstring common;  // IDS_COMMONFILETYPE: "File"
    std::wstring common2; // IDS_COMMONFILETYPE2: "%s File"
};

// GetCommonFileTypeStr: "<EXT> File" for an extension without spaces, else "File"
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

// InternalGetType: 'ext' the file's extension (without the dot), 'associationType' its
// association's type (empty: none)
inline std::wstring PaneTypeCellText(PaneRowKind kind, const std::wstring& ext, const std::wstring& associationType,
                                     const PaneTypeNames& names)
{
    if (kind == PaneRowKind::UpDir)
        return names.upDir;
    if (kind == PaneRowKind::Dir)
        return names.folder;
    return associationType.empty() ? PaneCommonFileTypeText(ext, names) : associationType;
}
