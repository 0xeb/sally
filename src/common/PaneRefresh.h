// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A folder read again (a refresh), toolkit-neutral: native's RefreshDirectory rules for what
// survives - each old row with something to carry (its selection, a directory's computed size, the
// cut-to-clipboard mark) paired by name with its new row, the first new row found when exactly one
// appeared, where the caret goes (a name asked for, else the old caret's name, else its neighbour in
// the sort), and which row shows first (RefreshListBox). Native's panel and the Qt panes refresh
// alike; each reads, sorts and paints its own way.

#include "PaneViewport.h"

#include <cwctype>
#include <functional>
#include <string>
#include <vector>

// One sequence of a merge (the directories, then the files), both sides in name order
// (LessNameExt), ".." left out of both. The comparisons are native's: LessNameExtIgnCase, then
// LessNameExt for an exact match among names equal but for case.
struct PaneMergeSequence
{
    int oldCount = 0;
    int newCount = 0;
    int oldStart = 0; // past ".." on each side
    int newStart = 0;
    std::function<bool(int oldRow)> carries;              // selected, a computed size, cut, an overlay
    std::function<bool(int newRow, int oldRow)> newLessOldIgnCase;
    std::function<bool(int oldRow, int newRow)> oldLessNewIgnCase;
    std::function<bool(int newRow, int oldRow)> newLessOldExact;
    std::function<bool(int oldRow, int newRow)> oldLessNewExact;
    // a new row the caret may go to as "the first new one" (on disk native skips temporary files,
    // which disappear at once); none: every row
    std::function<bool(int newRow)> focusable;
};

struct PaneMergeResult
{
    std::vector<int> newOfOld; // per old row: its new row, or -1 (not carried, or gone)
    int firstNew = -1;         // the first new row found (FocusFirstNewItem), or -1
};

// RefreshDirectory's transfer loop for one sequence. 'focusFirstNew' (in and out): still looking
// for the first new row - cleared once one is found (or skipped); 'caseSensitive': a pair needs the
// exact name (native's disk listings are not case-sensitive).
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
            if (!s.newLessOldIgnCase(i, j)) // new >= old
            {
                if (s.oldLessNewIgnCase(j, i))
                    break; // new > old: not this one
                // equal but for case: an exact match further on is preferred
                int ii = i;
                bool exact = false;
                while (ii < s.newCount)
                {
                    if (!s.newLessOldExact(ii, j))
                    {
                        if (!s.oldLessNewExact(j, ii))
                        {
                            exact = true;
                            if (ii > i) // rows skipped on the way, smaller than the old one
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
            // new < old: a row the old listing did not have
            if (focusFirstNew)
                takeNew(i);
            i++;
        }
        if (i >= s.newCount)
            break; // no new rows left to pair
    }
    if (focusFirstNew && i == s.newCount - 1) // the last row new
        takeNew(i);
    return r;
}

// The name asked for (NextFocusNameW: a created or pasted item), trimmed of spaces and controls
inline std::wstring PaneTrimFocusName(const std::wstring& name)
{
    size_t begin = 0, end = name.size();
    while (begin < end && name[begin] <= L' ')
        begin++;
    while (end > begin && name[end - 1] <= L' ')
        end--;
    return name.substr(begin, end - begin);
}

// The row of a name asked for: the exact name first, else the first equal but for case; 'kind'
// -1 any, 0 a file, 1 a directory (the first new row's). -1 when none. The name is looked for as asked,
// then trimmed as native trims it (files_window_navigation.cpp): a POSIX name may begin or end with
// spaces, which no Windows name does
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

// The old caret's row in the new listing: the first row of its kind with its name (exact when the
// listing is case-sensitive); -1 when gone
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

// The caret's neighbour when its row is gone: the first row of its kind not less than it in the
// panel's sort (".." skipped); none larger keeps the old index (native's quirk), clamped to the rows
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
    if (focus >= limit) // native compares with the directories' count for a directory caret
        focus = limit - 1 > 0 ? limit - 1 : 0;
    return focus;
}

// RefreshListBox (Detailed): whether the suggested first row stays with the caret that must show -
// the caret neither above it nor below the rows the area reaches ('whole': a partly shown row counts
// as out)
inline bool PaneRefreshKeepsTop(int suggestedTop, int focus, bool whole, int itemHeight, int filesHeight)
{
    if (focus < suggestedTop)
        return false;
    int rows = itemHeight > 0 ? (filesHeight + itemHeight - 1) / itemHeight : 1;
    if (rows < 1)
        rows = 1;
    return whole ? !(suggestedTop + rows <= focus + 1) : !(suggestedTop + rows <= focus);
}

// RefreshListBox (Detailed): the first row shown after the refresh - the old one kept unless the
// caret must show and would not, then the minimal scroll from the current first row
// (PredictTopIndex); 0 without a caret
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
