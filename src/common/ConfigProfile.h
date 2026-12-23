// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <algorithm>
#include <wchar.h>

namespace sally::profile
{
inline wchar_t ProfileUpper(wchar_t c) { return c >= L'a' && c <= L'z' ? c - (L'a' - L'A') : c; }

inline bool SameProfile(const std::wstring& left, const std::wstring& right)
{
    return std::equal(left.begin(), left.end(), right.begin(), right.end(),
                      [](wchar_t a, wchar_t b) { return ProfileUpper(a) == ProfileUpper(b); });
}

inline std::wstring ProfileUsageName(const std::wstring& prefix, const std::wstring& name)
{
    std::wstring result = prefix + L".Usage.";
    for (wchar_t c : name) result += ProfileUpper(c);
    return result;
}

inline std::wstring ProfileObjectPrefix(const std::wstring& sid, const std::wstring& root)
{
    std::wstring prefix = L"Global\\Sally.Profiles." + sid + L".";
    for (wchar_t c : root)
        for (int shift = 12; shift >= 0; shift -= 4)
            prefix += L"0123456789ABCDEF"[(ProfileUpper(c) >> shift) & 15];
    return prefix;
}

inline bool IsValidProfileName(const std::wstring& name)
{
    if (name.empty() || name.size() > 64 || name == L"." || name == L"..")
        return false;
    for (wchar_t ch : name)
    {
        const bool ok = (ch >= L'a' && ch <= L'z') || (ch >= L'A' && ch <= L'Z') || (ch >= L'0' && ch <= L'9') ||
                        ch == L'.' || ch == L'_' || ch == L'-';
        if (!ok)
            return false;
    }
    return true;
}

inline std::wstring ProfileRegistryRoot(const std::wstring& currentRoot, const std::wstring& name)
{
    const size_t slash = currentRoot.find_last_of(L'\\');
    if (slash == std::wstring::npos)
        return L"Profiles\\" + name + L"\\" + currentRoot;
    return currentRoot.substr(0, slash) + L"\\Profiles\\" + name + L"\\" + currentRoot.substr(slash + 1);
}

}
