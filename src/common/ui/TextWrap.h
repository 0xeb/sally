// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>
#include <vector>

inline std::vector<std::wstring> WrapTextLines(const std::wstring& text, int width,
                                               const std::function<int(const std::wstring&)>& widthOf)
{
    std::vector<std::wstring> lines;
    std::vector<std::wstring> paragraphs(1);
    for (size_t i = 0; i < text.size(); i++)
    {
        if (text[i] == L'\r' || text[i] == L'\n')
        {
            if (text[i] == L'\r' && i + 1 < text.size() && text[i + 1] == L'\n')
                i++;
            if (i + 1 < text.size())
                paragraphs.emplace_back();
            continue;
        }
        paragraphs.back() += text[i];
    }
    for (const std::wstring& paragraph : paragraphs)
    {
        std::wstring rest = paragraph;
        for (;;)
        {
            if (rest.empty() || widthOf(rest) <= width)
            {
                lines.push_back(rest);
                break;
            }
            size_t fit = 0;
            while (fit < rest.size() && widthOf(rest.substr(0, fit + 1)) <= width)
                fit++;
            size_t end;
            if (fit > 0 && fit < rest.size() && rest[fit] == L' ')
                end = fit;
            else
            {
                size_t space = fit;
                while (space > 0 && rest[space - 1] != L' ')
                    space--;
                if (space > 0)
                    end = space;
                else
                {
                    end = rest.find(L' ', fit);
                    if (end == std::wstring::npos)
                    {
                        lines.push_back(rest);
                        break;
                    }
                    end++;
                }
            }
            lines.push_back(rest.substr(0, end));
            rest = rest.substr(end);
            if (!rest.empty() && rest[0] == L' ' && end > 0 && lines.back().back() != L' ')
                rest = rest.substr(1);
            if (rest.empty())
                break;
        }
    }
    return lines;
}
