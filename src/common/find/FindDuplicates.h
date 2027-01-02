// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "FindSort.h"

#include <cstdint>
#include <cstring>

namespace sally::find
{
enum FindDuplicatesFlags : unsigned
{
    FindDuplicatesName = 0x00000001,
    FindDuplicatesSize = 0x00000002,
    FindDuplicatesContent = 0x00000004,
};

constexpr int FindDigestSize = 16;

inline int FindItemDifferent(const FindFoundItem& item) { return item.different; }
inline void FindSetDifferent(FindFoundItem& item, int different) { item.different = different; }
inline std::uint64_t FindItemGroup(const FindFoundItem& item) { return item.group; }
inline void FindSetGroup(FindFoundItem& item, std::uint64_t group) { item.group = group; }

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
        res = compareText(FindItemName(f1), FindItemName(f2));
    }
    if (byPath && res == 0)
        res = compareText(FindItemPath(f1), FindItemPath(f2));
    return res;
}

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
            if (j - left < right - i)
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
                erase(lastDataIndex);
            lastDataIndex = i;
            lastIsSingle = true;
        }
    }
    if (lastIsSingle)
        erase(lastDataIndex);
}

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

template <class Item, class CompareText>
int FindDuplicateListCompare(const Item& f1, const Item& f2, bool byName, const CompareText& compareText)
{
    int res;
    if (byName)
    {
        res = compareText(FindItemName(f1), FindItemName(f2));
        if (res == 0)
        {
            if (FindItemSize(f1) < FindItemSize(f2))
                res = -1;
            else
            {
                if (FindItemSize(f1) == FindItemSize(f2))
                {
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
        if (FindItemSize(f1) < FindItemSize(f2))
            res = -1;
        else
        {
            if (FindItemSize(f1) == FindItemSize(f2))
            {
                res = compareText(FindItemName(f1), FindItemName(f2));
                if (res == 0)
                {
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
}
