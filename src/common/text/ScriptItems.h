// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

namespace ScriptItemsDetail
{
enum Class : int
{
    Space = -1,
    Undefined = 0,
    Latin,
    Numeric,
    Numeric2,
    Punctuation,
    Punctuation2,
    Control,
    Diacritical,
    Greek,
    Cyrillic,
    Block = 0x10000,
};

inline bool Latin1Punct(wchar_t c)
{
    return (c >= 0xA1 && c <= 0xA9) || (c >= 0xAB && c <= 0xB1) || c == 0xB4 || (c >= 0xB6 && c <= 0xB8) ||
           (c >= 0xBB && c <= 0xBF) || c == 0xD7 || c == 0xF7;
}

inline bool ModifierSymbol(wchar_t c)
{
    return (c >= 0x2C2 && c <= 0x2C5) || (c >= 0x2D2 && c <= 0x2DF) || (c >= 0x2E5 && c <= 0x2EB) || c == 0x2ED ||
           (c >= 0x2EF && c <= 0x2FF);
}

inline int ClassOf(wchar_t c)
{
    if (c == 0x0C || c == 0x20 || c == 0x202F)
        return Space;
    for (const wchar_t* p = L"#$&',;<>?@\\^_`{|}~\x00a0"; *p != 0; p++)
        if (c == *p)
            return Punctuation2;
    if (c == 0x2212 || c == 0x2044)
        return Punctuation;
    if (c < 0x20 || (c >= 0x7F && c <= 0x9F))
        return Control;
    if (c <= 0x7A)
    {
        if (c >= L'0' && c <= L'9')
            return Numeric;
        if ((c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z'))
            return Latin;
        return Punctuation;
    }
    if (c <= 0x2FF)
    {
        if (c == 0xB2 || c == 0xB3 || c == 0xB9)
            return Numeric2;
        if (Latin1Punct(c) || ModifierSymbol(c))
            return Punctuation;
        return Latin;
    }
    if ((c >= 0x300 && c <= 0x36F) || (c >= 0x1DC0 && c <= 0x1DFF))
        return Diacritical;
    if ((c >= 0x370 && c <= 0x3FF) || (c >= 0x1F00 && c <= 0x1FFF))
        return Greek;
    if ((c >= 0x400 && c <= 0x52F) || (c >= 0x2DE0 && c <= 0x2DFF))
        return Cyrillic;
    if (c == 0x2070 || (c >= 0x2074 && c <= 0x2079) || (c >= 0x2080 && c <= 0x2089))
        return Numeric2;
    if ((c >= 0x1D00 && c <= 0x1DBF) || (c >= 0x1E00 && c <= 0x1EFF) || (c >= 0x2000 && c <= 0x20CF) ||
        (c >= 0x2100 && c <= 0x27FF) || (c >= 0x2900 && c <= 0x2BFF) || (c >= 0x2C60 && c <= 0x2C7F))
        return Latin;
    return Block + static_cast<int>(c / 128);
}

inline bool Bidi(wchar_t c)
{
    return (c >= 0x590 && c <= 0x8FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF) ||
           (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2066 && c <= 0x2069);
}
}

inline std::vector<size_t> ScriptItemStarts(const std::wstring& text)
{
    using namespace ScriptItemsDetail;
    std::vector<size_t> starts;
    if (text.empty())
        return starts;
    starts.push_back(0);
    for (wchar_t c : text)
        if (Bidi(c))
            return starts;
    std::vector<int> classes(text.size());
    for (size_t i = 0; i < text.size(); i++)
    {
        classes[i] = ClassOf(text[i]);
        if (classes[i] == Diacritical && i > 0)
        {
            const int first = classes[i - 1];
            for (size_t j = i; j-- > 0 && classes[j] == first && text[j] != L' ';)
            {
                classes[j] = Diacritical;
                if (first == Punctuation2)
                    break;
            }
        }
    }
    size_t first = 0;
    while (first < text.size() && classes[first] == Space)
        first++;
    int current = first < text.size() ? classes[first] : Space;
    for (size_t i = 1; i < text.size(); i++)
    {
        if (classes[i] == Space)
            continue;
        if (classes[i] != current || classes[i] == Control)
        {
            starts.push_back(i);
            current = classes[i];
        }
    }
    return starts;
}
