// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "CommandLinePathText.h"
#include "HistoryList.h"
#include "PathModel.h"

#include <algorithm>
#include <climits>
#include <string>
#include <vector>

constexpr int CommandLineHistorySize = 30;

inline void CommandLineHistoryAdd(std::vector<std::wstring>& history, const std::wstring& line)
{
    HistoryAddToFront(history, CommandLineHistorySize, line,
                      [](const std::wstring& a, const std::wstring& b) { return a == b; });
}

struct CommandLineHistoryList
{
    int caret = 0;
    int selected = -1;
    bool skipNextEdit = false;
};

inline void CommandLineHistoryRefilled(CommandLineHistoryList& list)
{
    list.caret = 0;
    list.selected = -1;
}

inline int CommandLineHistoryKey(CommandLineHistoryList& list, int count, bool down)
{
    if (count <= 0)
        return -1;
    int row;
    if (list.selected != list.caret)
        row = list.caret;
    else if (down)
        row = (std::min)(list.caret + 1, count - 1);
    else
        row = list.caret > 0 ? list.caret - 1 : -1;
    if (row < 0 || row >= count)
        return -1;
    list.caret = list.selected = row;
    list.skipNextEdit = true;
    return row;
}

template <class Fold>
void CommandLineHistoryEdited(CommandLineHistoryList& list, const std::vector<std::wstring>& rows, const std::wstring& text,
                              Fold fold)
{
    if (list.skipNextEdit)
    {
        list.skipNextEdit = false;
        return;
    }
    int found = -1;
    if (!text.empty())
        for (size_t i = 0; i < rows.size() && found < 0; i++)
            if (rows[i].size() >= text.size() &&
                std::equal(text.begin(), text.end(), rows[i].begin(), [&](wchar_t a, wchar_t b) { return fold(a) == fold(b); }))
                found = static_cast<int>(i);
    list.selected = -1;
    list.caret = found < 0 ? 0 : found;
}

inline bool CommandLineIsChangeDirAttempt(const std::wstring& line)
{
    size_t i = 0;
    while (i < line.size() && line[i] == L' ')
        i++;
    return line.size() - i >= 3 && (line[i] == L'c' || line[i] == L'C') && (line[i + 1] == L'd' || line[i + 1] == L'D') &&
           line[i + 2] == L' ';
}

constexpr bool CommandLineKeepShellOpen(bool closeShell, bool alt)
{
    return !(closeShell != alt);
}

constexpr int CommandLineWindowsCommandMax = 8191;
constexpr int CommandLineWindowsShellSyntax = 6;
inline int CommandLineWindowsLimit(size_t quotedShellLength)
{
    return CommandLineWindowsCommandMax - static_cast<int>(quotedShellLength) - CommandLineWindowsShellSyntax;
}

inline int CommandLinePosixLimit(long long argMax, long long environmentBytes, long long argStringMax)
{
    long long limit = argMax - environmentBytes;
    if (argStringMax > 0)
        limit = (std::min)(limit, argStringMax - 1);
    return static_cast<int>((std::max)(0LL, (std::min)(limit, static_cast<long long>(INT_MAX))));
}

constexpr bool CommandLineWordDelimiter(wchar_t c)
{
    return c == L' ' || c == L'/' || c == L'\\' || c == L';' || c == L',' || c == L'.';
}

inline int CommandLineWordLeft(const std::wstring& text, int current, int textLength, bool& rightBreak)
{
    if (textLength == 0)
        return 0;
    int at = current;
    bool sawWord = false;
    for (;;)
    {
        if (at > 0)
            at--;
        if (at == 0)
            break;
        if (!CommandLineWordDelimiter(text[static_cast<size_t>(at)]))
        {
            rightBreak = false;
            sawWord = true;
            continue;
        }
        if (rightBreak || sawWord)
            break;
    }
    if (at <= 0)
        return 0;
    if (at >= textLength)
        return at;
    return at + 1;
}

inline int CommandLineWordRight(const std::wstring& text, int current, int textLength, bool& rightBreak)
{
    if (textLength == 0)
        return 0;
    rightBreak = false;
    int at = current;
    if (at == textLength)
        return at;
    bool inWord = !CommandLineWordDelimiter(text[static_cast<size_t>(at)]);
    for (;;)
    {
        at++;
        if (at == textLength)
            return at;
        if (CommandLineWordDelimiter(text[static_cast<size_t>(at)]))
            inWord = false;
        else if (!inWord)
            return at;
    }
}

inline int CommandLineWordBackward(const std::wstring& text, int caret, bool& rightBreak)
{
    if (caret == 0)
        return 0;
    return CommandLineWordLeft(text, caret, static_cast<int>(text.size()), rightBreak);
}

inline int CommandLineWordForward(const std::wstring& text, int caret, bool& rightBreak)
{
    const int length = static_cast<int>(text.size());
    if (caret == length)
        return caret;
    return CommandLineWordRight(text, caret + 1, length, rightBreak);
}

inline void CommandLineWordAt(const std::wstring& text, int caret, int& start, int& end, bool& rightBreak)
{
    const int length = static_cast<int>(text.size());
    start = CommandLineWordLeft(text, caret, length, rightBreak);
    end = CommandLineWordRight(text, caret, length, rightBreak);
}

inline bool CommandLineDeleteWordBefore(std::wstring& text, int start, int end, int& caret, bool& rightBreak)
{
    if (start != end)
        start = end;
    const int from = CommandLineWordLeft(text, start, start + 1, rightBreak);
    text.erase(static_cast<size_t>(from), static_cast<size_t>(end - from));
    caret = from;
    return true;
}

inline std::wstring CommandLineFileArgument(PathFlavor flavor, const std::wstring& name)
{
    return flavor == PathFlavor::Windows ? sally::input::QuoteCommandLinePath(name) : name;
}

inline std::wstring CommandLineInsertedName(PathFlavor flavor, const std::wstring& name)
{
    return CommandLineFileArgument(flavor, name) + L' ';
}

inline std::wstring CommandLineInsertedPath(PathFlavor flavor, std::wstring path)
{
    if (path.empty() || path.back() != PathSeparator(flavor))
        path.push_back(PathSeparator(flavor));
    return path;
}
