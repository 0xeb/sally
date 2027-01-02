// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../text/CaseFolding.h"

#include <string>
#include <vector>

namespace sally::find
{
struct FindIgnoreEntry
{
    bool enabled = true;
    std::wstring path;
};

enum class FindIgnoreType
{
    Full,
    Rooted,
    Relative,
};

struct FindIgnorePrepared
{
    FindIgnoreType type = FindIgnoreType::Relative;
    std::wstring path;
};

inline std::vector<FindIgnoreEntry> FindIgnoreDefaults()
{
    return {{true, L"\\System Volume Information"}, {false, L"Local Settings\\Temporary Internet Files"}};
}

inline std::vector<FindIgnorePrepared> FindIgnorePrepare(const std::vector<FindIgnoreEntry>& items, wchar_t separator)
{
    std::vector<FindIgnorePrepared> prepared;
    for (const FindIgnoreEntry& item : items)
    {
        if (!item.enabled)
            continue;
        std::wstring path = item.path.substr(item.path.find_first_not_of(L' ') == std::wstring::npos
                                                 ? item.path.length()
                                                 : item.path.find_first_not_of(L' '));
        if (separator != L'\\')
            for (wchar_t& c : path)
                if (c == L'\\')
                    c = separator;
        const wchar_t c0 = path.empty() ? 0 : path[0], c1 = path.length() < 2 ? 0 : path[1];
        FindIgnoreType type = FindIgnoreType::Relative;
        if (c0 == separator && c1 != separator)
            type = FindIgnoreType::Rooted;
        else if ((c0 == separator && c1 == separator) || (((c0 >= L'a' && c0 <= L'z') || (c0 >= L'A' && c0 <= L'Z')) && c1 == L':'))
            type = FindIgnoreType::Full;
        FindIgnorePrepared p;
        p.type = type;
        if (type != FindIgnoreType::Full && c0 != separator)
            p.path.push_back(separator);
        p.path += path;
        if (p.path.back() != separator)
            p.path.push_back(separator);
        prepared.push_back(std::move(p));
    }
    return prepared;
}

inline bool FindIgnoreMatchesAt(const std::wstring& text, size_t at, const std::wstring& pattern, size_t n)
{
    return sally::text::CompareFolded(text.substr(at, n), pattern.substr(0, n)) == 0;
}

inline bool FindIgnoreContains(const std::vector<FindIgnorePrepared>& items, const std::wstring& path, int startPathLen,
                               size_t rootLength)
{
    for (const FindIgnorePrepared& item : items)
    {
        const int len = static_cast<int>(item.path.length());
        switch (item.type)
        {
        case FindIgnoreType::Full:
            if (len > startPathLen && FindIgnoreMatchesAt(path, 0, item.path, static_cast<size_t>(len)))
                return true;
            break;
        case FindIgnoreType::Rooted:
            if (static_cast<int>(rootLength) + len > startPathLen &&
                FindIgnoreMatchesAt(path, rootLength, item.path, static_cast<size_t>(len)))
                return true;
            break;
        case FindIgnoreType::Relative:
            for (size_t at = 0; at + static_cast<size_t>(len) <= path.length(); at++)
                if (FindIgnoreMatchesAt(path, at, item.path, static_cast<size_t>(len)) && static_cast<int>(at) + len > startPathLen)
                    return true;
            break;
        }
    }
    return false;
}
inline bool FindIgnorePathValid(const std::wstring& path, wchar_t separator = L'\\')
{
    bool found = false;
    for (wchar_t c : path)
    {
        if (c == L'?' || c == L'*')
            return false;
        const wchar_t folded = (c >= L'A' && c <= L'Z') ? static_cast<wchar_t>(c - L'A' + L'a') : c;
        if (c == L'\\' || c == separator || (folded >= L'a' && folded <= L'z'))
            found = true;
    }
    return found;
}

}
