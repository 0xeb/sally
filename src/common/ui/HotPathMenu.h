// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

constexpr int HotPathsCount = 30;
constexpr int HotPathsWithKeys = 10;

inline std::wstring HotPathMenuLabel(const std::wstring& name, int index, bool assign, const std::wstring& ctrl,
                                     const std::wstring& shift)
{
    std::wstring label;
    label.reserve(name.size() + 16);
    for (wchar_t ch : name)
    {
        if (ch == L'&')
            label.push_back(L'&');
        label.push_back(ch);
    }
    if (index < HotPathsWithKeys)
    {
        const std::wstring key = std::to_wstring(index == HotPathsWithKeys - 1 ? 0 : index + 1);
        label += L"\t" + ctrl + L"+" + (assign ? shift + L"+" : std::wstring()) + key;
    }
    return label;
}
