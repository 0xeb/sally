// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneListing.h"
#include "PanelSort.h"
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
    bool dirsByName = false;
    bool newerOnTop = false;
    CWideCollationOptions collation;
};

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

struct PaneSortKey
{
    const wchar_t* name = nullptr;
    int nameLen = 0;
    int extOffset = 0;
    std::uint64_t size = 0;
    std::uint64_t lastWrite = 0;
    std::uint32_t attributes = 0;
};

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

inline int PaneCompareNameExtIgnCase(const PaneSortKey& a, const PaneSortKey& b, const CWideCollationOptions& o)
{
    return PaneCompareText(a.name, a.nameLen, b.name, b.nameLen, true, nullptr, o);
}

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

inline int StemLength(const PaneSortKey& k) { return k.extOffset < k.nameLen ? k.extOffset - 1 : k.nameLen; }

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
    if (res2 == 0 && a.name != b.name)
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

inline std::uint32_t AttrKey(std::uint32_t attr)
{
    std::uint32_t k = 0;
    if (attr & 0x00000020)
        k |= 0x01;
    if (attr & 0x00000800)
        k |= 0x02;
    if (attr & 0x00004000)
        k |= 0x04;
    if (attr & 0x00000002)
        k |= 0x08;
    if (attr & 0x00000001)
        k |= 0x10;
    if (attr & 0x00000004)
        k |= 0x20;
    if (attr & 0x00000100)
        k |= 0x40;
    return k;
}
}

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
            return reverse ? a.size > b.size : a.size < b.size;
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

inline CSortType PaneDirectorySortType(const PaneSortOptions& o)
{
    return o.type == stTime && o.dirsByName ? stName : o.type;
}
inline bool PaneDirectorySortReverse(const PaneSortOptions& o)
{
    return o.type == stTime && o.dirsByName ? false : o.reverse;
}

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

template <class Less>
std::vector<int> PaneNameOrder(int from, int to, Less less)
{
    std::vector<int> order(static_cast<size_t>(to > from ? to - from : 0));
    std::iota(order.begin(), order.end(), from);
    if (!std::is_sorted(order.begin(), order.end(), less))
        std::stable_sort(order.begin(), order.end(), less);
    return order;
}

inline bool PaneSortedByNameFor(const PaneSortOptions& recorded, const PaneSortOptions& current)
{
    const CWideCollationOptions& a = recorded.collation;
    const CWideCollationOptions& b = current.collation;
    return recorded.type == stName && !recorded.reverse && current.type == stName && !current.reverse &&
           a.UsesLocale == b.UsesLocale && a.DetectNumbers == b.DetectNumbers && a.BreakOnDots == b.BreakOnDots &&
           a.LocaleCompare == b.LocaleCompare;
}

template <class Less>
std::vector<int> PaneNameOrderKnown(int from, int to, Less less, bool inNameOrder)
{
    if (!inNameOrder)
        return PaneNameOrder(from, to, less);
    std::vector<int> order(static_cast<size_t>(to > from ? to - from : 0));
    std::iota(order.begin(), order.end(), from);
    return order;
}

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
