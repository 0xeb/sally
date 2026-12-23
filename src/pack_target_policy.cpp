// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SALLY_PACK_TARGET_POLICY_STANDALONE
#include "precomp.h"
#endif

#include "pack_target_policy.h"
#include "common/Win32TextCodec.h"

bool ShouldRerouteCopyTargetToArchive(bool isCopyOrMove,
                                      bool targetHadTrailingBackslash,
                                      bool targetExists,
                                      bool targetIsDirectory,
                                      int packIsArchiveFormat,
                                      bool packerUsableForFormat)
{
    return isCopyOrMove &&
           !targetHadTrailingBackslash &&
           targetExists &&
           !targetIsDirectory &&
           packIsArchiveFormat != 0 &&
           packerUsableForFormat;
}

bool BuildArchiveProbeNameFromWidePath(const wchar_t* fullWidePath, std::string& probeName)
{
    probeName.clear();
    if (fullWidePath == NULL || fullWidePath[0] == 0)
        return false;

    const std::wstring full(fullWidePath);

    const std::wstring::size_type sep = full.find_last_of(L"\\/");
    const std::wstring component = (sep == std::wstring::npos) ? full : full.substr(sep + 1);
    if (component.empty())
        return false;

    for (std::wstring::size_type start = 0; start < component.size(); ++start)
    {
        std::string ansi;
        if (Win32EncodeAcpExact(component.substr(start), ansi))
        {
            if (ansi.empty())
                return false;
            probeName = ansi;
            return true;
        }
    }

    return false;
}
