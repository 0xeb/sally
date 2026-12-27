// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "SmbLocation.h"

inline std::wstring ConnectionPathWithoutPassword(const std::wstring& text)
{
    const size_t start = smb_detail::Start(text);
    const size_t scheme = text.find(L':', start);
    if (scheme == std::wstring::npos)
        return text;
    const std::wstring name = text.substr(start, scheme - start);
    if (!smb_detail::EqualNoCase(name, L"sftp") && !smb_detail::EqualNoCase(name, L"scp"))
        return SmbWithoutPassword(text);
    size_t authority = scheme + 1;
    while (authority < text.size() && (text[authority] == L'/' || text[authority] == L'\\'))
        ++authority;
    const size_t end = text.find_first_of(L"/\\", authority);
    const size_t limit = end == std::wstring::npos ? text.size() : end;
    const size_t at = text.rfind(L'@', limit ? limit - 1 : 0);
    if (at == std::wstring::npos || at < authority)
        return text;
    const size_t password = text.find(L':', authority);
    if (password == std::wstring::npos || password > at)
        return text;
    return text.substr(0, password) + text.substr(at);
}
