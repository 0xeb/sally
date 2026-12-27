// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <wchar.h>
#include <wctype.h>

namespace sally::plugins_ver
{

inline int NumberForVersion(int major, int minorA, int minorB)
{
    return (major * 10000 + minorA * 100 + minorB) * 100 + 1;
}

inline bool EqualsIgnoreCase(const wchar_t* a, size_t aLen, const std::wstring& b)
{
    if (aLen != b.size())
        return false;
    for (size_t i = 0; i < aLen; i++)
        if (towlower(a[i]) != towlower(b[i]))
            return false;
    return true;
}

inline bool ListContains(const std::wstring& list, const std::wstring& name)
{
    if (name.empty())
        return false;
    size_t start = 0;
    while (start <= list.size())
    {
        size_t end = list.find(L';', start);
        if (end == std::wstring::npos)
            end = list.size();
        if (EqualsIgnoreCase(list.c_str() + start, end - start, name))
            return true;
        start = end + 1;
    }
    return false;
}

inline std::wstring ListWith(const std::wstring& list, const std::wstring& name)
{
    if (name.empty() || name.find(L';') != std::wstring::npos || ListContains(list, name))
        return list;
    return list.empty() ? name : list + L";" + name;
}

inline std::wstring ListWithout(const std::wstring& list, const std::wstring& name)
{
    std::wstring kept;
    size_t start = 0;
    while (start <= list.size())
    {
        size_t end = list.find(L';', start);
        if (end == std::wstring::npos)
            end = list.size();
        const std::wstring item = list.substr(start, end - start);
        if (!item.empty() && !EqualsIgnoreCase(item.c_str(), item.size(), name))
            kept = kept.empty() ? item : kept + L";" + item;
        start = end + 1;
    }
    return kept;
}

inline bool IsRetiredPluginDll(const std::wstring& name)
{
    std::wstring relative = name;
    for (wchar_t& ch : relative)
        ch = ch == L'/' ? L'\\' : static_cast<wchar_t>(towlower(ch));
    const size_t plugins = relative.rfind(L"\\plugins\\");
    if (plugins != std::wstring::npos)
        relative = relative.substr(plugins + 9);
    return relative == L"checkver\\checkver.dll";
}

inline bool ShouldOffer(int lineNumber, int lastProcessedNumber, const std::wstring& name,
                        const std::wstring& removedList)
{
    return lineNumber > lastProcessedNumber && !name.empty() && !ListContains(removedList, name);
}

}
