// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// The marked parts of an information line's text (LookForSubTexts): "<...>" is a part, "\\<", "\\>" and "\\\\" the characters.

#include "WideTextRange.h"

#include <cstddef>
#include <string>
#include <vector>

namespace sally::unicode
{

// the markers taken out of 'text' and their parts put into 'parts'; false, with both unchanged: a marker without its pair
inline bool TakeTextMarkers(std::wstring& text, std::vector<WideTextRange>& parts)
{
    std::wstring parsed;
    parsed.reserve(text.size());
    std::vector<WideTextRange> found;
    std::size_t start = std::wstring::npos;
    for (std::size_t at = 0; at < text.size(); ++at)
    {
        wchar_t character = text[at];
        if (character == L'\\' && at + 1 < text.size() && (text[at + 1] == L'<' || text[at + 1] == L'>' || text[at + 1] == L'\\'))
            character = text[++at];
        else if (character == L'<')
        {
            if (start != std::wstring::npos)
                return false;
            start = parsed.size();
            continue;
        }
        else if (character == L'>')
        {
            if (start == std::wstring::npos)
                return false;
            found.push_back({start, parsed.size() - start});
            start = std::wstring::npos;
            continue;
        }
        parsed.push_back(character);
    }
    if (start != std::wstring::npos)
        return false;
    text.swap(parsed);
    parts.swap(found);
    return true;
}

} // namespace sally::unicode
