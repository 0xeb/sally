// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <algorithm>
#include <functional>
#include <string>
#include <vector>

struct PathTextPiece
{
    bool ellipsis = false;
    int x = 0;
    int from = 0;
    int count = 0;
    bool hot = false;
};

constexpr bool PathTextSeparator(wchar_t c)
{
    return c == L'/' || c == L'\\';
}

inline bool PathTextHasRightToLeft(const std::wstring& text)
{
    for (wchar_t c : text)
        if ((c >= 0x0590 && c <= 0x08FF) || (c >= 0xFB1D && c <= 0xFDFF) || (c >= 0xFE70 && c <= 0xFEFF))
            return true;
    return false;
}

inline std::vector<PathTextPiece> PathTextSplit(const std::vector<PathTextPiece>& pieces, const std::wstring& text,
                                                const std::function<int(int chars)>& widthBefore)
{
    std::vector<PathTextPiece> runs;
    for (const PathTextPiece& piece : pieces)
    {
        if (piece.ellipsis)
        {
            runs.push_back(piece);
            continue;
        }
        const int end = (std::min)(piece.from + piece.count, static_cast<int>(text.size()));
        int start = piece.from;
        while (start < end)
        {
            int stop = start + 1;
            if (!PathTextSeparator(text[static_cast<size_t>(start)]))
                while (stop < end && !PathTextSeparator(text[static_cast<size_t>(stop)]))
                    stop++;
            PathTextPiece run = piece;
            run.x = piece.x + widthBefore(start) - widthBefore(piece.from);
            run.from = start;
            run.count = stop - start;
            runs.push_back(run);
            start = stop;
        }
    }
    return runs;
}

inline std::vector<PathTextPiece> PathTextRuns(const std::vector<PathTextPiece>& pieces, const std::wstring& text,
                                               const std::function<int(int chars)>& widthBefore)
{
    return PathTextHasRightToLeft(text) ? PathTextSplit(pieces, text, widthBefore) : pieces;
}

inline std::vector<PathTextPiece> PathTextRuns(const std::wstring& text, const std::function<int(int chars)>& widthBefore)
{
    PathTextPiece whole;
    whole.count = static_cast<int>(text.size());
    return PathTextRuns(std::vector<PathTextPiece>{whole}, text, widthBefore);
}

struct PathTextSpan
{
    int from = 0;
    int count = 0;
    int left = 0;
    int right = 0;
};

inline std::vector<PathTextSpan> PathTextNameSpans(const std::wstring& text, const std::function<int(int chars)>& widthBefore)
{
    PathTextPiece whole;
    whole.count = static_cast<int>(text.size());
    std::vector<PathTextSpan> spans;
    for (const PathTextPiece& run : PathTextSplit(std::vector<PathTextPiece>{whole}, text, widthBefore))
        if (!run.ellipsis && !PathTextSeparator(text[static_cast<size_t>(run.from)]))
            spans.push_back({run.from, run.count, run.x, run.x + widthBefore(run.from + run.count) - widthBefore(run.from)});
    return spans;
}
