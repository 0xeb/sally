// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

namespace sally::archives
{
struct UnpackDestination
{
    std::wstring Parent;
    std::wstring AlternateParent;
    std::wstring SourceFolder;
    std::wstring ArchiveStem;
    bool CreateSubfolder = false;
    wchar_t Separator = L'\\';

    std::wstring Target() const
    {
        std::wstring result = Parent.empty() ? SourceFolder : Parent;
        if (CreateSubfolder && !ArchiveStem.empty())
        {
            if (!result.empty() && result.back() != L'\\' && result.back() != L'/')
                result += Separator;
            result += ArchiveStem;
        }
        return result;
    }
};
}
