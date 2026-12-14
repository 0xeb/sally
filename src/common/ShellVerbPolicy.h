// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string_view>

// Context-menu command IDs are assigned by each shell provider. Only the
// canonical verb identifies the asynchronous Format operation.
inline bool ShellVerbRequiresPermanentPanelRelease(std::wstring_view verb)
{
    constexpr std::wstring_view format = L"format";
    if (verb.size() != format.size())
        return false;
    for (size_t i = 0; i < verb.size(); ++i)
    {
        wchar_t letter = verb[i];
        if (letter >= L'A' && letter <= L'Z')
            letter += L'a' - L'A';
        if (letter != format[i])
            return false;
    }
    return true;
}
