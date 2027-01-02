// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneViewport.h"

#include <cwctype>
#include <functional>
#include <string>
#include <vector>

struct PaneMergeSequence
{
    int oldCount = 0;
    int newCount = 0;
    int oldStart = 0;
    int newStart = 0;
    std::function<bool(int oldRow)> carries;
    std::function<bool(int newRow, int oldRow)> newLessOldIgnCase;
    std::function<bool(int oldRow, int newRow)> oldLessNewIgnCase;
    std::function<bool(int newRow, int oldRow)> newLessOldExact;
    std::function<bool(int oldRow, int newRow)> oldLessNewExact;
    std::function<bool(int newRow)> focusable;
};

struct PaneMergeResult
{
    std::vector<int> newOfOld;
    int firstNew = -1;
};

inline PaneMergeResult PaneMergeListings(const PaneMergeSequence& s, bool caseSensitive, bool& focusFirstNew)
{
    PaneMergeResult r;
    r.newOfOld.assign(static_cast<size_t>(s.oldCount > 0 ? s.oldCount : 0), -1);
    auto takeNew = [&](int row) {
        if (!s.focusable || s.focusable(row))
            r.firstNew = row;
        focusFirstNew = false;
    };
    int i = s.newStart;
    for (int j = s.oldStart; j < s.oldCount; j++)
    {
        if (!(focusFirstNew || s.carries(j)))
            continue;
        while (i < s.newCount)
        {
            if (!s.newLessOldIgnCase(i, j))
            {
                if (s.oldLessNewIgnCase(j, i))
                    break;
                int ii = i;
                bool exact = false;
                while (ii < s.newCount)
                {
                    if (!s.newLessOldExact(ii, j))
                    {
                        if (!s.oldLessNewExact(j, ii))
                        {
                            exact = true;
                            if (ii > i)
                            {
                                if (focusFirstNew)
                                    takeNew(i);
                                i = ii;
                            }
                        }
                        break;
                    }
                    ii++;
                }
                if (!caseSensitive || exact)
                    r.newOfOld[static_cast<size_t>(j)] = i;
                i++;
                break;
            }
            if (focusFirstNew)
                takeNew(i);
            i++;
        }
        if (i >= s.newCount)
            break;
    }
    if (focusFirstNew && i == s.newCount - 1)
        takeNew(i);
    return r;
}

inline std::wstring PaneTrimFocusName(const std::wstring& name)
{
    size_t begin = 0, end = name.size();
    while (begin < end && name[begin] <= L' ')
        begin++;
    while (end > begin && name[end - 1] <= L' ')
        end--;
    return name.substr(begin, end - begin);
}

inline int PaneFindFocusNameAs(const std::wstring& wanted, int kind, int count, int dirCount,
                               const std::function<std::wstring(int)>& name,
                               const std::function<bool(const std::wstring&, const std::wstring&)>& equalNoCase);

inline int PaneFindFocusName(const std::wstring& asked, int kind, int count, int dirCount,
                             const std::function<std::wstring(int)>& name,
                             const std::function<bool(const std::wstring&, const std::wstring&)>& equalNoCase)
{
    const std::wstring trimmed = PaneTrimFocusName(asked);
    const int found = trimmed == asked ? -1 : PaneFindFocusNameAs(asked, kind, count, dirCount, name, equalNoCase);
    return found >= 0 ? found : PaneFindFocusNameAs(trimmed, kind, count, dirCount, name, equalNoCase);
}

inline int PaneFindFocusNameAs(const std::wstring& wanted, int kind, int count, int dirCount,
                               const std::function<std::wstring(int)>& name,
                               const std::function<bool(const std::wstring&, const std::wstring&)>& equalNoCase)
{
    int found = -1;
    for (int i = 0; i < count; i++)
    {
        const bool isDir = i < dirCount;
        if (kind == 0 && isDir)
            continue;
        if (kind == 1 && !isDir)
            continue;
        const std::wstring n = name(i);
        if (n.size() != wanted.size() || !equalNoCase(n, wanted))
            continue;
        if (n == wanted)
            return i;
        if (found == -1)
            found = i;
    }
    return found;
}

inline int PaneFindOldCaret(const std::wstring& caretName, bool caretIsDir, int count, int dirCount,
                            const std::function<std::wstring(int)>& name,
                            const std::function<bool(const std::wstring&, const std::wstring&)>& equalNoCase,
                            bool caseSensitive)
{
    const int from = caretIsDir ? 0 : dirCount, to = caretIsDir ? dirCount : count;
    for (int i = from; i < to; i++)
    {
        const std::wstring n = name(i);
        if (equalNoCase(n, caretName) && (!caseSensitive || n == caretName))
            return i;
    }
    return -1;
}

inline int PaneNeighbourCaret(bool caretIsDir, int oldIndex, int count, int dirCount, bool upDirFirst,
                              const std::function<bool(int row)> lessThanOldCaret)
{
    int focus = oldIndex;
    int limit;
    if (caretIsDir)
    {
        limit = dirCount;
        for (int i = upDirFirst ? 1 : 0; i < dirCount; i++)
            if (!lessThanOldCaret(i))
            {
                focus = i;
                break;
            }
    }
    else
    {
        limit = count;
        for (int i = dirCount; i < count; i++)
            if (!lessThanOldCaret(i))
            {
                focus = i;
                break;
            }
    }
    if (focus >= limit)
        focus = limit - 1 > 0 ? limit - 1 : 0;
    return focus;
}

inline bool PaneRefreshKeepsTop(int suggestedTop, int focus, bool whole, int itemHeight, int filesHeight)
{
    if (focus < suggestedTop)
        return false;
    int rows = itemHeight > 0 ? (filesHeight + itemHeight - 1) / itemHeight : 1;
    if (rows < 1)
        rows = 1;
    return whole ? !(suggestedTop + rows <= focus + 1) : !(suggestedTop + rows <= focus);
}

inline int PaneRefreshTop(int suggestedTop, int focus, bool ensureVisible, bool whole, int currentTop, int itemHeight,
                          int filesHeight)
{
    const int entire = PaneEntireRows(filesHeight, itemHeight);
    if (focus == -1)
        return ensureVisible || suggestedTop == -1 ? 0 : suggestedTop;
    bool find = true;
    if (suggestedTop != -1)
        find = ensureVisible && !PaneRefreshKeepsTop(suggestedTop, focus, whole, itemHeight, filesHeight);
    if (find)
        suggestedTop = PaneEnsureVisibleTop(currentTop, focus, entire, itemHeight, filesHeight, false);
    return suggestedTop == -1 ? 0 : suggestedTop;
}
