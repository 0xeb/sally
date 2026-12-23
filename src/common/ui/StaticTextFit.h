// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A text cut to a width with "..." (CStaticText::PrepareForPaint, toolkit-neutral): a path keeps
// its last component and loses its middle ("C:\...\name.txt"), a plain text its end. 'widths' are
// the extents through each character (GetTextExtentExPoint's), 'total' the whole text's. Native's
// static texts and the Qt dialogs' cut alike.

#include <string>
#include <vector>

struct StaticTextFit
{
    std::wstring text; // what is drawn
    int width = 0;     // its width
    bool cut = false;  // Text2Draw: 'text' is not the whole text
};

// STF_PATH_ELLIPSIS: the text before the last separator shortened from its end and "..." put in
// its place; when even the last component does not fit, "..." and its tail
inline StaticTextFit StaticTextPathEllipsis(const std::wstring& text, const std::vector<int>& widths, int total, int width,
                                            int ellipsisWidth, wchar_t separator)
{
    StaticTextFit out;
    const int textLen = static_cast<int>(text.size());
    if (textLen == 0 || static_cast<int>(widths.size()) < textLen || total <= width)
    {
        out.text = text;
        out.width = total;
        return out;
    }
    int p = textLen - 1;
    while (text[static_cast<size_t>(p)] != separator && p > 0)
        p--;
    const int p2 = p;
    if (p > 0)
        p--;
    int pIndex = p;
    if (ellipsisWidth + total - widths[static_cast<size_t>(pIndex)] > width)
    {
        while (pIndex < textLen && (ellipsisWidth + total - widths[static_cast<size_t>(pIndex)] > width))
            pIndex++;
        pIndex++;
        out.text = L"...";
        out.width = ellipsisWidth;
        if (pIndex < textLen)
        {
            out.text.append(text, static_cast<size_t>(pIndex), std::wstring::npos);
            out.width += total - widths[static_cast<size_t>(pIndex - 1)];
        }
    }
    else
    {
        const int rightPartWidth = total - widths[static_cast<size_t>(pIndex)];
        while (pIndex >= 0 && (widths[static_cast<size_t>(pIndex)] + ellipsisWidth + rightPartWidth) > width)
            pIndex--;
        if (pIndex >= 0)
        {
            out.text.assign(text, 0, static_cast<size_t>(pIndex + 1));
            out.width += widths[static_cast<size_t>(pIndex)];
        }
        out.text += L"...";
        out.width += ellipsisWidth;
        out.text.append(text, static_cast<size_t>(p2), std::wstring::npos);
        out.width += rightPartWidth;
    }
    out.cut = true;
    return out;
}

// STF_END_ELLIPSIS: the characters that fit with "..." after them; 'fitChars' how many fit in
// 'width' (GetTextExtentExPoint's count; StaticTextFitCount from the extents)
inline StaticTextFit StaticTextEndEllipsis(const std::wstring& text, const std::vector<int>& widths, int total, int fitChars,
                                           int width, int ellipsisWidth)
{
    StaticTextFit out;
    const int textLen = static_cast<int>(text.size());
    if (fitChars >= textLen)
    {
        out.text = text;
        out.width = total;
        return out;
    }
    while (fitChars > 0 && widths[static_cast<size_t>(fitChars - 1)] + ellipsisWidth > width)
        fitChars--;
    if (fitChars > 0)
    {
        out.text.assign(text, 0, static_cast<size_t>(fitChars));
        out.width = widths[static_cast<size_t>(fitChars - 1)];
    }
    out.text += L"...";
    out.width += ellipsisWidth;
    out.cut = true;
    return out;
}

// GetTextExtentExPoint's fit: the characters whose extent is within 'width'
inline int StaticTextFitCount(const std::vector<int>& widths, int width)
{
    int fit = 0;
    while (fit < static_cast<int>(widths.size()) && widths[static_cast<size_t>(fit)] <= width)
        fit++;
    return fit;
}

// CTruncatedString::TruncateText: only the inserted filename loses its end; keep the
// localized prefix and suffix. The measuring adapter supplies cumulative glyph advances.
inline std::wstring StaticTextInsertionEllipsis(const std::wstring& text, int insertion, int count,
                                                const int* widths, int total, int available, int ellipsisWidth)
{
    if (total <= available)
        return text;
    int keepEnd = insertion + count;
    available -= ellipsisWidth;
    while (total > available && keepEnd > insertion)
    {
        const int index = keepEnd - 1;
        total -= widths[index] - (index > 0 ? widths[index - 1] : 0);
        --keepEnd;
    }
    return text.substr(0, static_cast<size_t>(keepEnd)) + L"..." + text.substr(static_cast<size_t>(insertion + count));
}

// CTruncatedString::GetForPrefixControl: 'fitted' for a control that takes '&' as an access key - the ones of the
// inserted filename doubled, the translation's own left; 'around': the length of the text without the filename
inline std::wstring StaticTextEscapeInsertion(std::wstring fitted, size_t insertion, size_t around)
{
    const size_t suffix = around - insertion;
    for (size_t i = insertion; i + suffix < fitted.size(); i++)
        if (fitted[i] == L'&')
            fitted.insert(i++, 1, L'&');
    return fitted;
}
