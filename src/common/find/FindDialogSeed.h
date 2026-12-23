// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/unicode/helpers.h"

#include <algorithm>
#include <string>
#include <vector>
#include "common/SalWinTypes.h"

namespace sally::find
{
struct LookInSeed
{
    std::vector<std::wstring> Paths;
};

inline LookInSeed BuildLookInSeed(const wchar_t* path)
{
    LookInSeed seed;
    if (path != nullptr && *path != 0)
        seed.Paths.emplace_back(path);
    return seed;
}

inline bool HasInitialLookInSeed(const LookInSeed& seed)
{
    return std::any_of(seed.Paths.begin(), seed.Paths.end(), [](const auto& path) { return !path.empty(); });
}

inline std::wstring SerializeLookInSeed(const LookInSeed& seed)
{
    std::wstring text;
    for (const auto& path : seed.Paths)
    {
        if (path.empty())
            continue;
        if (!text.empty())
            text.push_back(L';');
        for (const wchar_t character : path)
        {
            text.push_back(character);
            if (character == L';')
                text.push_back(L';');
        }
    }
    return text;
}

inline int NormalizeFindFileTypeMode(int mode)
{
    return mode >= 0 && mode <= 2 ? mode : 0;
}

inline void TrimLookInPathW(std::wstring& path)
{
    size_t first = 0;
    while (first < path.length() && path[first] <= L' ')
        first++;

    size_t last = path.length();
    while (last > first && path[last - 1] <= L' ')
        last--;

    if (first != 0 || last != path.length())
        path = path.substr(first, last - first);
}

inline void KeepSingleTrailingSeparatorW(std::wstring& path)
{
    if (path.empty())
        return;

    size_t end = path.length();
    while (end > 1 && (path[end - 1] == L'\\' || path[end - 1] == L'/') &&
           (path[end - 2] == L'\\' || path[end - 2] == L'/'))
    {
        end--;
    }
    path.resize(end);
}

inline std::vector<std::wstring> SplitLookInPathsW(const std::wstring& text)
{
    std::vector<std::wstring> paths;
    std::wstring current;

    for (size_t i = 0; i < text.length(); i++)
    {
        if (text[i] == L';')
        {
            if (i + 1 < text.length() && text[i + 1] == L';')
            {
                current.push_back(L';');
                i++;
            }
            else
            {
                TrimLookInPathW(current);
                KeepSingleTrailingSeparatorW(current);
                if (!current.empty())
                    paths.push_back(current);
                current.clear();
            }
        }
        else
            current.push_back(text[i]);
    }

    TrimLookInPathW(current);
    KeepSingleTrailingSeparatorW(current);
    if (!current.empty())
        paths.push_back(current);

    return paths;
}

struct LookInEdit
{
    std::wstring text;
    size_t caret = 0;
};

inline LookInEdit InsertLookInPath(std::wstring text, size_t start, size_t end, const std::wstring& path)
{
    start = start > text.length() ? text.length() : start;
    end = end > text.length() ? text.length() : end;
    if (end < start)
        end = start;

    std::wstring insert;
    for (const wchar_t c : path)
        insert.append(c == L';' ? 2 : 1, c);
    if (start > 0)
    {
        size_t semicolons = 0;
        while (semicolons < start && text[start - 1 - semicolons] == L';')
            semicolons++;
        if ((semicolons & 1) == 0)
            insert.insert(0, L"; ");
    }
    if (end < text.length() && (text[end] != L';' || (end + 1 < text.length() && text[end + 1] == L';')))
        insert.append(L"; ");

    text.replace(start, end - start, insert);
    return {std::move(text), start + insert.length()};
}

template <class TypeOf>
std::wstring LookInDrives(unsigned long drives, TypeOf typeOf, bool network)
{
    constexpr unsigned fixed = 3, remote = 4;
    std::wstring text;
    for (int i = 0; i < 26; i++)
    {
        if ((drives & (1ul << i)) == 0)
            continue;
        const std::wstring root{static_cast<wchar_t>(L'A' + i), L':', L'\\'};
        const unsigned type = typeOf(root.c_str());
        if (type == fixed || (network && type == remote))
            text += (text.empty() ? L"" : L";") + root;
    }
    return text;
}
}
