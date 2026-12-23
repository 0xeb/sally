// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// A pane's sort, toolkit-neutral: the five orders native sorts a panel by, its name comparison
// and its quicksort, over a view of each row (PaneSortKey) built from native's CFileData or a
// listing's PaneRowValue. The options are captured by value for a whole sort: nothing here reads
// Configuration. The quicksort is native's, exactly - it is not stable, so rows that compare equal
// (the same name twice, in an archive or a plugin file system) keep the order native gives them only
// through the same algorithm.

#include "PaneListing.h"
#include "PanelSort.h" // CSortType
#include "text/WideCollation.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <numeric>
#include <utility>
#include <vector>

struct PaneSortOptions
{
    CSortType type = stName;
    bool reverse = false;
    bool dirsByName = false; // Configuration.SortDirsByName: the time sort orders directories by name
    bool newerOnTop = false; // Configuration.SortNewerOnTop: the time order flipped (its tie-break not)
    // UsesLocale (Configuration.SortUsesLocale), DetectNumbers (SortDetectNumbers), BreakOnDots, the
    // locale comparison
    CWideCollationOptions collation;
};

// CFilesWindow::ChangeSortType's order: another type sorts ascending; the same type again with
// 'reverse' (a header click, the sort commands and keys) flips the direction. False when nothing
// changes ('force': sorted again all the same).
inline bool PaneChangeSort(PaneSortOptions& options, CSortType type, bool reverse, bool force = false)
{
    if (!force && options.type == type && !reverse)
        return false;
    if (options.type != type)
    {
        options.type = type;
        options.reverse = false;
    }
    else if (reverse)
        options.reverse = !options.reverse;
    return true;
}

// One row as the sort sees it
struct PaneSortKey
{
    const wchar_t* name = nullptr;
    int nameLen = 0;
    int extOffset = 0;          // where the extension starts (after its dot); nameLen when there is none
    std::uint64_t size = 0;
    std::uint64_t lastWrite = 0; // FILETIME ticks
    std::uint32_t attributes = 0;
};

// Native's RegSetStrICmpExW / RegSetStrCmpExW with explicit options: the logical comparison when
// numbers are detected, else the locale's, else code units (folded when 'ignoreCase')
inline int PaneCompareText(const wchar_t* s1, int l1, const wchar_t* s2, int l2, bool ignoreCase,
                           BOOL* numericalyEqual, const CWideCollationOptions& o)
{
    if (o.DetectNumbers)
        return StrCmpLogicalExW(s1, l1, s2, l2, numericalyEqual, ignoreCase ? TRUE : FALSE, o);
    const int ret = o.UsesLocale ? WideLocaleCompare(s1, l1, s2, l2, ignoreCase ? TRUE : FALSE, o)
                    : ignoreCase  ? WideICmpEx(s1, l1, s2, l2)
                                  : WideCmpEx(s1, l1, s2, l2);
    if (numericalyEqual != nullptr)
        *numericalyEqual = ret == 0;
    return ret;
}

// CmpNameExtIgnCase: the whole name, extension included (as Explorer compares)
inline int PaneCompareNameExtIgnCase(const PaneSortKey& a, const PaneSortKey& b, const CWideCollationOptions& o)
{
    return PaneCompareText(a.name, a.nameLen, b.name, b.nameLen, true, nullptr, o);
}

// CmpNameExt: case-insensitive, then - for names equal so (an archive's or a plugin file system's)
// - case-sensitive; the same record is equal to itself
inline int PaneCompareNameExt(const PaneSortKey& a, const PaneSortKey& b, const CWideCollationOptions& o)
{
    const int res = PaneCompareNameExtIgnCase(a, b, o);
    if (res != 0 || a.name == b.name)
        return res;
    return PaneCompareText(a.name, a.nameLen, b.name, b.nameLen, false, nullptr, o);
}

namespace pane_sort_detail
{
inline bool Ordered(int res, bool reverse) { return reverse ? res > 0 : res < 0; }

// the name without its extension and its dot (the whole name when it has no extension)
inline int StemLength(const PaneSortKey& k) { return k.extOffset < k.nameLen ? k.extOffset - 1 : k.nameLen; }

// LessExtName: the extension, then the name; numerically equal parts defer to the other part
inline bool LessExtName(const PaneSortKey& a, const PaneSortKey& b, bool reverse, const CWideCollationOptions& o)
{
    const wchar_t* ea = a.name + a.extOffset;
    const wchar_t* eb = b.name + b.extOffset;
    const int la = a.nameLen - a.extOffset, lb = b.nameLen - b.extOffset;
    BOOL numericalyEqual1;
    int res1 = PaneCompareText(ea, la, eb, lb, true, &numericalyEqual1, o);
    if (!numericalyEqual1)
        return Ordered(res1, reverse);
    BOOL numericalyEqual2;
    int res2 = PaneCompareText(a.name, StemLength(a), b.name, StemLength(b), true, &numericalyEqual2, o);
    if (numericalyEqual2 && res1 != 0)
        return Ordered(res1, reverse);
    if (res2 == 0 && a.name != b.name) // equal names: letter case decides
    {
        res1 = PaneCompareText(ea, la, eb, lb, false, &numericalyEqual1, o);
        if (!numericalyEqual1)
            return Ordered(res1, reverse);
        res2 = PaneCompareText(a.name, StemLength(a), b.name, StemLength(b), false, &numericalyEqual2, o);
        if (numericalyEqual2 && res1 != 0)
            return Ordered(res1, reverse);
    }
    return Ordered(res2, reverse);
}

// LessAttrNameExt's key: the shown attributes in alphabetical order (A, C, E, H, R, S, T), as
// Explorer sorts them; the offline bit is not part of it
inline std::uint32_t AttrKey(std::uint32_t attr)
{
    std::uint32_t k = 0;
    if (attr & 0x00000020) // FILE_ATTRIBUTE_ARCHIVE
        k |= 0x01;
    if (attr & 0x00000800) // FILE_ATTRIBUTE_COMPRESSED
        k |= 0x02;
    if (attr & 0x00004000) // FILE_ATTRIBUTE_ENCRYPTED
        k |= 0x04;
    if (attr & 0x00000002) // FILE_ATTRIBUTE_HIDDEN
        k |= 0x08;
    if (attr & 0x00000001) // FILE_ATTRIBUTE_READONLY
        k |= 0x10;
    if (attr & 0x00000004) // FILE_ATTRIBUTE_SYSTEM
        k |= 0x20;
    if (attr & 0x00000100) // FILE_ATTRIBUTE_TEMPORARY
        k |= 0x40;
    return k;
}
} // namespace pane_sort_detail

// a before b in the order 'type' ('reverse' flips it); the time order's direction also flips with
// newerOnTop. Each order breaks ties by CmpNameExt.
inline bool PaneLess(CSortType type, const PaneSortKey& a, const PaneSortKey& b, bool reverse, const PaneSortOptions& o)
{
    using namespace pane_sort_detail;
    switch (type)
    {
    case stExtension:
        return LessExtName(a, b, reverse, o.collation);
    case stTime:
        if (a.lastWrite != b.lastWrite)
            return (reverse != o.newerOnTop) ? a.lastWrite > b.lastWrite : a.lastWrite < b.lastWrite;
        break;
    case stSize:
        if (a.size != b.size)
            return reverse ? a.size > b.size : a.size < b.size; // smallest first
        break;
    case stAttr:
    {
        const std::uint32_t ka = AttrKey(a.attributes), kb = AttrKey(b.attributes);
        if (ka != kb)
            return reverse ? ka > kb : ka < kb;
        break;
    }
    case stName:
        break;
    }
    return Ordered(PaneCompareNameExt(a, b, o.collation), reverse);
}

// The order and direction the directories are sorted by: the time sort with dirsByName sorts them
// by name, ascending
inline CSortType PaneDirectorySortType(const PaneSortOptions& o)
{
    return o.type == stTime && o.dirsByName ? stName : o.type;
}
inline bool PaneDirectorySortReverse(const PaneSortOptions& o)
{
    return o.type == stTime && o.dirsByName ? false : o.reverse;
}

// Native's quicksort of rows [left, right] (inclusive): the pivot a copy of the middle row, the
// smaller part recursed and the larger looped, so the recursion stays log(n) deep. 'rows' is
// indexable (rows[i]: a row, copied and swapped as a value); 'keyOf' gives a row's PaneSortKey.
template <class Rows, class KeyOf>
void PaneQuickSort(Rows& rows, int left, int right, CSortType type, bool reverse, const PaneSortOptions& o,
                   const KeyOf& keyOf)
{
    for (;;)
    {
        int i = left, j = right;
        const auto pivot = rows[(i + j) / 2];
        const PaneSortKey pivotKey = keyOf(pivot);
        do
        {
            while (PaneLess(type, keyOf(rows[i]), pivotKey, reverse, o) && i < right)
                i++;
            while (PaneLess(type, pivotKey, keyOf(rows[j]), reverse, o) && j > left)
                j--;
            if (i <= j)
            {
                auto swap = rows[i];
                rows[i] = rows[j];
                rows[j] = swap;
                i++;
                j--;
            }
        } while (i <= j);

        if (left < j)
        {
            if (i < right)
            {
                if (j - left < right - i)
                {
                    PaneQuickSort(rows, left, j, type, reverse, o, keyOf);
                    left = i;
                }
                else
                {
                    PaneQuickSort(rows, i, right, type, reverse, o, keyOf);
                    right = j;
                }
            }
            else
                right = j;
        }
        else if (i < right)
            left = i;
        else
            return;
    }
}

// Both halves of a listing, as SortFilesAndDirectories: the directories (a leading ".." stays first
// and is never sorted; the time sort may order them by name), then the files - directories come
// before files in either direction because they are sorted apart
template <class Rows, class KeyOf>
void PaneSortListing(Rows& dirs, int dirCount, Rows& files, int fileCount, const PaneSortOptions& o, const KeyOf& keyOf)
{
    if (dirCount > 0)
    {
        const PaneSortKey first = keyOf(dirs[0]);
        const int firstIndex = first.nameLen == 2 && first.name[0] == L'.' && first.name[1] == L'.' ? 1 : 0;
        if (dirCount - firstIndex > 1)
            PaneQuickSort(dirs, firstIndex, dirCount - 1, PaneDirectorySortType(o), PaneDirectorySortReverse(o), o, keyOf);
    }
    if (fileCount > 1)
        PaneQuickSort(files, 0, fileCount - 1, o.type, o.reverse, o, keyOf);
}

// A listing's row as the sort sees it
inline PaneSortKey PaneRowKey(const PaneRowValue& r)
{
    PaneSortKey k;
    k.name = r.name.c_str();
    k.nameLen = static_cast<int>(r.name.size());
    k.extOffset = static_cast<int>(r.extOffset);
    k.size = r.size;
    k.lastWrite = r.lastWrite;
    k.attributes = r.attributes;
    return k;
}

// The indices [from, to) in a stable sort's order by 'less' (a refresh's transfer orders both listings by name).
// A range already in that order - a panel sorted by name - is returned as it is after one pass: a stable sort of
// a sorted range leaves it unchanged, so the result is the same and the n log n comparisons are saved.
template <class Less>
std::vector<int> PaneNameOrder(int from, int to, Less less)
{
    std::vector<int> order(static_cast<size_t>(to > from ? to - from : 0));
    std::iota(order.begin(), order.end(), from);
    if (!std::is_sorted(order.begin(), order.end(), less))
        std::stable_sort(order.begin(), order.end(), less);
    return order;
}

// True when rows sorted with 'recorded' are already in the name order a refresh's merge builds with 'current': both
// by name, ascending, with the same comparison options. Anything else (a sort by size or date, a reversed one, a sort
// changed since the rows were sorted) is false, and the merge checks the order itself.
inline bool PaneSortedByNameFor(const PaneSortOptions& recorded, const PaneSortOptions& current)
{
    const CWideCollationOptions& a = recorded.collation;
    const CWideCollationOptions& b = current.collation;
    return recorded.type == stName && !recorded.reverse && current.type == stName && !current.reverse &&
           a.UsesLocale == b.UsesLocale && a.DetectNumbers == b.DetectNumbers && a.BreakOnDots == b.BreakOnDots &&
           a.LocaleCompare == b.LocaleCompare;
}

// PaneNameOrder, its one-pass check skipped when the range is known to be in that order already ('inNameOrder':
// PaneSortedByNameFor) - the same result, since a stable sort of a sorted range leaves it unchanged.
template <class Less>
std::vector<int> PaneNameOrderKnown(int from, int to, Less less, bool inNameOrder)
{
    if (!inNameOrder)
        return PaneNameOrder(from, to, less);
    std::vector<int> order(static_cast<size_t>(to > from ? to - from : 0));
    std::iota(order.begin(), order.end(), from);
    return order;
}

// A listing's rows sorted in place (rows [0, dirCount) the ".." and the directories, then the
// files); returns the order: the row now at i was at order[i] (to carry along what goes with each
// row). The rows are sorted through their indices, so the quicksort compares the same records
// native's would.
inline std::vector<std::size_t> PaneSortRows(PaneRows& rows, const PaneSortOptions& o)
{
    const int dirCount = static_cast<int>(rows.dirCount);
    const int fileCount = static_cast<int>(rows.rows.size()) - dirCount;
    std::vector<std::size_t> dirs(static_cast<std::size_t>(dirCount)), files(static_cast<std::size_t>(fileCount));
    for (std::size_t i = 0; i < dirs.size(); i++)
        dirs[i] = i;
    for (std::size_t i = 0; i < files.size(); i++)
        files[i] = dirs.size() + i;
    const auto key = [&rows](std::size_t index) { return PaneRowKey(rows.rows[index]); };
    PaneSortListing(dirs, dirCount, files, fileCount, o, key);
    std::vector<std::size_t> order(dirs);
    order.insert(order.end(), files.begin(), files.end());
    std::vector<PaneRowValue> sorted;
    sorted.reserve(order.size());
    for (std::size_t index : order)
        sorted.push_back(std::move(rows.rows[index]));
    rows.rows = std::move(sorted);
    return order;
}
