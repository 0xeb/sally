// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>

inline size_t DrawTextFitBeforeEllipsis(const std::wstring& plain, int width, const std::function<int(const std::wstring&)>& measure)
{
    size_t lo = 0, hi = plain.size();
    while (lo < hi)
    {
        const size_t mid = lo + (hi - lo + 1) / 2;
        if (measure(plain.substr(0, mid) + L"...") > width)
            hi = mid - 1;
        else
            lo = mid;
    }
    if (lo > 0 && lo < plain.size() && plain[lo - 1] >= 0xd800 && plain[lo - 1] <= 0xdbff)
        --lo;
    return lo;
}

inline std::wstring DrawTextEndEllipsis(const std::wstring& prefixed, int width, const std::function<int(const std::wstring&)>& measure)
{
    std::wstring plain;
    int mnemonic = -1;
    for (size_t i = 0; i < prefixed.size(); i++)
    {
        if (prefixed[i] == L'&' && i + 1 < prefixed.size())
        {
            i++;
            if (prefixed[i] != L'&')
                mnemonic = static_cast<int>(plain.size());
        }
        plain += prefixed[i];
    }
    if (measure(plain) <= width)
        return prefixed;
    const int lo = static_cast<int>(DrawTextFitBeforeEllipsis(plain, width, measure));
    std::wstring out;
    for (int i = 0; i < lo; i++)
    {
        if (i == mnemonic)
            out += L'&';
        if (plain[static_cast<size_t>(i)] == L'&')
            out += L'&';
        out += plain[static_cast<size_t>(i)];
    }
    return out + L"...";
}
