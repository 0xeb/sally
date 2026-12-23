// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Find Duplicate Files (CDuplicateCandidates, and the found items' order after it), toolkit-neutral:
// the candidates (files only) sorted by name and/or size, the singles dropped; with content the MD5
// sums decide (empty files all alike); each group alternately marked "different" (the list shades
// every other group) and numbered. An item is read through FindItemName, FindItemPath, FindItemSize
// (common/find/FindSort.h), FindItemDigest (its 16-byte MD5 sum), FindItemDifferent, FindItemGroup
// and written through FindSetDifferent and FindSetGroup, found by argument-dependent lookup; names are
// compared by the caller's comparison (native's RegSetStrICmpW for the candidates, CompareFindTextW for
// the list). Native's Find thread and the Qt frontend group alike; the sums are each one's to read.

#include "FindSort.h"

#include <cstdint>
#include <cstring>

namespace sally::find
{
// what makes files the same (FIND_DUPLICATES_*): at least a name or a size; content only with the size
enum FindDuplicatesFlags : unsigned
{
    FindDuplicatesName = 0x00000001,
    FindDuplicatesSize = 0x00000002,
    FindDuplicatesContent = 0x00000004,
};

constexpr int FindDigestSize = 16; // MD5_DIGEST_SIZE

inline int FindItemDifferent(const FindFoundItem& item) { return item.different; }
inline void FindSetDifferent(FindFoundItem& item, int different) { item.different = different; }
inline std::uint64_t FindItemGroup(const FindFoundItem& item) { return item.group; }
inline void FindSetGroup(FindFoundItem& item, std::uint64_t group) { item.group = group; }

// CDuplicateCandidates::CompareFunc: by name, by size and the MD5 sum (empty files alike), by path last
// (only for a clearer order)
template <class Item, class CompareText>
int FindDuplicateCompare(const Item& f1, const Item& f2, bool byName, bool bySize, bool byMD5, bool byPath,
                         const CompareText& compareText)
{
    int res;
    if (bySize)
    {
        if (byName)
            res = compareText(FindItemName(f1), FindItemName(f2));
        else
            res = 0;
        if (res == 0)
        {
            if (FindItemSize(f1) < FindItemSize(f2))
                res = -1;
            else
            {
                if (FindItemSize(f1) == FindItemSize(f2))
                {
                    if (!byMD5 || FindItemSize(f1) == 0)
                        res = 0;
                    else
                        res = std::memcmp(FindItemDigest(f1), FindItemDigest(f2), FindDigestSize);
                }
                else
                    res = 1;
            }
        }
    }
    else
    {
        // byName && !bySize
        res = compareText(FindItemName(f1), FindItemName(f2));
    }
    if (byPath && res == 0)
        res = compareText(FindItemPath(f1), FindItemPath(f2));
    return res;
}

// CDuplicateCandidates::QuickSort (with the path for a clearer order): the recursion on the smaller half
template <class Array, class CompareText>
void FindDuplicateQuickSort(Array& data, int left, int right, bool byName, bool bySize, bool byMD5,
                            const CompareText& compareText)
{

LABEL_QuickSort:

    int i = left, j = right;
    auto pivot = data[(i + j) / 2];

    do
    {
        while (FindDuplicateCompare(data[i], pivot, byName, bySize, byMD5, true, compareText) < 0 && i < right)
            i++;
        while (FindDuplicateCompare(pivot, data[j], byName, bySize, byMD5, true, compareText) < 0 && j > left)
            j--;

        if (i <= j)
        {
            auto swap = data[i];
            data[i] = data[j];
            data[j] = swap;
            i++;
            j--;
        }
    } while (i <= j);

    if (left < j)
    {
        if (i < right)
        {
            if (j - left < right - i) // both halves must be sorted: the smaller to the recursion, the other via "goto"
            {
                FindDuplicateQuickSort(data, left, j, byName, bySize, byMD5, compareText);
                left = i;
                goto LABEL_QuickSort;
            }
            else
            {
                FindDuplicateQuickSort(data, i, right, byName, bySize, byMD5, compareText);
                right = j;
                goto LABEL_QuickSort;
            }
        }
        else
        {
            right = j;
            goto LABEL_QuickSort;
        }
    }
    else
    {
        if (i < right)
        {
            left = i;
            goto LABEL_QuickSort;
        }
    }
}

// RemoveSingleFiles: of 'count' sorted candidates, each one that has no equal is removed ('erase(i)':
// the array shrinks behind it)
template <class Array, class Erase, class CompareText>
void FindDuplicateRemoveSingles(Array& data, int count, const Erase& erase, bool byName, bool bySize, bool byMD5,
                                const CompareText& compareText)
{
    if (count == 0)
        return;

    int lastDataIndex = count - 1;
    bool lastIsSingle = true;
    int i;
    for (i = count - 2; i >= 0; i--)
    {
        if (FindDuplicateCompare(data[i], data[lastDataIndex], byName, bySize, byMD5, false, compareText) == 0)
        {
            lastIsSingle = false;
        }
        else
        {
            if (lastIsSingle)
                erase(lastDataIndex); // occurs only once
            lastDataIndex = i;
            lastIsSingle = true;
        }
    }
    if (lastIsSingle)
        erase(lastDataIndex); // occurs only once
}

// SetDifferentFlag: the groups of equal candidates alternately 0 and 1
template <class Array, class CompareText>
void FindDuplicateSetDifferent(Array& data, int count, bool byName, bool bySize, bool byMD5, const CompareText& compareText)
{
    if (count == 0)
        return;

    int lastIndex = 0;
    int different = 0;
    FindSetDifferent(data[0], different);
    int i;
    for (i = 1; i < count; i++)
    {
        if (FindDuplicateCompare(data[i], data[lastIndex], byName, bySize, byMD5, false, compareText) == 0)
        {
            FindSetDifferent(data[i], different);
        }
        else
        {
            different++;
            if (different > 1)
                different = 0;
            lastIndex = i;
            FindSetDifferent(data[i], different);
        }
    }
}

// SetGroupByDifferentFlag: the groups numbered 0, 1, 2, ... (a group: a run of the same mark)
template <class Array>
void FindDuplicateSetGroups(Array& data, int count)
{
    if (count == 0)
        return;

    int lastIndex = 0;
    std::uint64_t custom = 0;
    FindSetGroup(data[0], custom);
    int i;
    for (i = 1; i < count; i++)
    {
        if (FindItemDifferent(data[i]) == FindItemDifferent(data[lastIndex]))
        {
            FindSetGroup(data[i], custom);
        }
        else
        {
            custom++;
            lastIndex = i;
            FindSetGroup(data[i], custom);
        }
    }
}

// CFoundFilesListView::CompareDuplicatesFunc: the duplicates listed by name (or by size), then size (or
// name), then group, then path
template <class Item, class CompareText>
int FindDuplicateListCompare(const Item& f1, const Item& f2, bool byName, const CompareText& compareText)
{
    int res;
    if (byName)
    {
        // by name
        res = compareText(FindItemName(f1), FindItemName(f2));
        if (res == 0)
        {
            // by size
            if (FindItemSize(f1) < FindItemSize(f2))
                res = -1;
            else
            {
                if (FindItemSize(f1) == FindItemSize(f2))
                {
                    // by group
                    if (FindItemGroup(f1) < FindItemGroup(f2))
                        res = -1;
                    else
                    {
                        if (FindItemGroup(f1) == FindItemGroup(f2))
                            res = 0;
                        else
                            res = 1;
                    }
                }
                else
                    res = 1;
            }
        }
    }
    else
    {
        // by size
        if (FindItemSize(f1) < FindItemSize(f2))
            res = -1;
        else
        {
            if (FindItemSize(f1) == FindItemSize(f2))
            {
                // by name
                res = compareText(FindItemName(f1), FindItemName(f2));
                if (res == 0)
                {
                    // by group
                    if (FindItemGroup(f1) < FindItemGroup(f2))
                        res = -1;
                    else
                    {
                        if (FindItemGroup(f1) == FindItemGroup(f2))
                            res = 0;
                        else
                            res = 1;
                    }
                }
            }
            else
                res = 1;
        }
    }
    if (res == 0)
        res = compareText(FindItemPath(f1), FindItemPath(f2));
    return res;
}

// QuickSortDuplicates
template <class Array, class CompareText>
void FindDuplicateListQuickSort(Array& data, int left, int right, bool byName, const CompareText& compareText)
{

LABEL_QuickSortDuplicates:

    int i = left, j = right;
    auto pivot = data[(i + j) / 2];

    do
    {
        while (FindDuplicateListCompare(data[i], pivot, byName, compareText) < 0 && i < right)
            i++;
        while (FindDuplicateListCompare(pivot, data[j], byName, compareText) < 0 && j > left)
            j--;

        if (i <= j)
        {
            auto swap = data[i];
            data[i] = data[j];
            data[j] = swap;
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
                FindDuplicateListQuickSort(data, left, j, byName, compareText);
                left = i;
                goto LABEL_QuickSortDuplicates;
            }
            else
            {
                FindDuplicateListQuickSort(data, i, right, byName, compareText);
                right = j;
                goto LABEL_QuickSortDuplicates;
            }
        }
        else
        {
            right = j;
            goto LABEL_QuickSortDuplicates;
        }
    }
    else
    {
        if (i < right)
        {
            left = i;
            goto LABEL_QuickSortDuplicates;
        }
    }
}

// SetDifferentByGroup: after the duplicates' sort, the groups marked alternately again
template <class Array>
void FindDuplicateListSetDifferent(Array& data, int count)
{
    if (count <= 0)
        return;
    int lastIndex = 0;
    int different = 0;
    FindSetDifferent(data[0], different);
    int i;
    for (i = 1; i < count; i++)
    {
        if (FindItemGroup(data[i]) == FindItemGroup(data[lastIndex]))
        {
            FindSetDifferent(data[i], different);
        }
        else
        {
            different++;
            if (different > 1)
                different = 0;
            lastIndex = i;
            FindSetDifferent(data[i], different);
        }
    }
}

// SortItems after a duplicates search: Name and Size only when both were what made files the same,
// Path and the times never; the duplicates' order then (by name when Name was the column), the groups
// marked again. False: the column does not sort.
template <class Array, class CompareText>
bool FindSortDuplicates(Array& data, int count, int sortBy, unsigned flags, const CompareText& compareText)
{
    const bool enabledNameSize = (flags & FindDuplicatesName) != 0 && (flags & FindDuplicatesSize) != 0;
    if (sortBy == FindSortAttr)
        return false;
    if (!enabledNameSize && (sortBy == FindSortName || sortBy == FindSortSize))
        return false;
    if (sortBy == FindSortPath || sortBy == FindSortDate || sortBy == FindSortTime)
        return false;
    if (count > 0)
    {
        FindQuickSort(data, 0, count - 1, sortBy, compareText);
        FindDuplicateListQuickSort(data, 0, count - 1, sortBy == FindSortName, compareText);
        FindDuplicateListSetDifferent(data, count);
    }
    return true;
}
} // namespace sally::find
