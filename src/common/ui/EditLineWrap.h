// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>
#include <vector>

struct EditWrappedLine
{
    size_t start = 0;
    size_t length = 0;
};

inline bool EditSoftBreakBefore(const std::wstring& text, size_t i)
{
    if (i == 0 || i >= text.size())
        return false;
    const wchar_t before = text[i - 1], at = text[i];
    const auto space = [](wchar_t c) { return c == L' ' || c == L'\t' || c == 0x3000; };
    if (space(before) && !space(at))
        return true;
    return before == L'-' && !space(at) && at != L'-' && !(at >= L'0' && at <= L'9');
}

inline std::vector<EditWrappedLine> WrapEditLines(const std::wstring& text, int formatWidth, int charWidth,
                                                  const std::function<int(const std::wstring&)>& measure)
{
    std::vector<EditWrappedLine> lines;
    size_t position = 0;
    for (;;)
    {
        size_t end = position;
        while (end < text.size() && text[end] != L'\n' && !(text[end] == L'\r' && end + 1 < text.size() && text[end + 1] == L'\n'))
            end++;
        size_t ending = 0;
        size_t net = end - position;
        if (end < text.size())
        {
            if (net > 0 && text[end - 1] == L'\r')
            {
                net--;
                ending = text[end] == L'\n' ? 2 : 3;
            }
            else
                ending = text[end] == L'\n' ? 1 : 2;
        }
        int width = net > 0 ? measure(text.substr(position, net)) : 0;
        if (width > formatWidth && formatWidth > charWidth)
        {
            int prev = static_cast<int>(net) - 1;
            float d = static_cast<float>(width) / static_cast<float>(formatWidth);
            if (d > 1.2f)
                d -= 0.2f;
            int next = static_cast<int>(prev / d);
            if (next >= prev)
                next = prev - 1;
            do
            {
                int index = next;
                if (index > 0)
                    index--;
                while (index > 0 && !EditSoftBreakBefore(text, position + static_cast<size_t>(index)))
                    index--;
                prev = index;
                width = prev > 0 ? measure(text.substr(position, static_cast<size_t>(prev))) : 0;
                next = prev - 1;
            } while (prev > 0 && width > formatWidth);
            if (prev == 0)
            {
                std::vector<int> ends(net);
                for (size_t i = 0; i < net; i++)
                    ends[i] = measure(text.substr(position, i + 1));
                prev = static_cast<int>(net) - 1;
                do
                    prev--;
                while (prev > 0 && ends[static_cast<size_t>(prev)] > formatWidth);
                if (prev <= 0)
                    prev = 1;
            }
            lines.push_back({position, static_cast<size_t>(prev)});
            position += static_cast<size_t>(prev);
            continue;
        }
        lines.push_back({position, net});
        if (end >= text.size())
            break;
        position = end + ending;
    }
    return lines;
}
