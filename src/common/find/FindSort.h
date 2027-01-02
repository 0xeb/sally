// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "FindFoundItem.h"

#include <cstdint>
#include <string>

namespace sally::find
{
enum FindSortColumn
{
    FindSortName = 0,
    FindSortPath = 1,
    FindSortSize = 2,
    FindSortDate = 3,
    FindSortTime = 4,
    FindSortAttr = 5,
};

inline bool FindItemIsDir(const FindFoundItem& item) { return item.isDir; }
inline const std::wstring& FindItemName(const FindFoundItem& item) { return item.name; }
inline const std::wstring& FindItemPath(const FindFoundItem& item) { return item.path; }
inline std::uint64_t FindItemSize(const FindFoundItem& item) { return item.size; }
inline std::uint64_t FindItemTime(const FindFoundItem& item) { return item.lastWrite; }

template <class Item, class CompareText>
bool FindSameResult(const Item& left, const Item& right, const CompareText& compareText)
{
    return FindItemIsDir(left) == FindItemIsDir(right) &&
           compareText(FindItemPath(left), FindItemPath(right)) == 0 &&
           compareText(FindItemName(left), FindItemName(right)) == 0;
}

struct FindHideResult
{
    int remaining;
    int focus;
};

template <class ShouldHide, class Remove>
FindHideResult FindHideRows(int count, bool duplicates, const ShouldHide& hide, const Remove& remove)
{
    int remaining = count;
    int focus = 0;
    for (int i = count - 1; i >= 0; --i)
        if (hide(i))
        {
            remove(i);
            --remaining;
            if (!duplicates)
                focus = i;
        }
    return {remaining, focus < remaining ? focus : remaining - 1};
}

template <class Item, class CompareText>
int FindCompareItems(const Item& f1, const Item& f2, int sortBy, const CompareText& compareText)
{
    int res;
    int next = sortBy;
    do
    {
        if (FindItemIsDir(f1) == FindItemIsDir(f2))
        {
            switch (next)
            {
            case 0:
            {
                res = compareText(FindItemName(f1), FindItemName(f2));
                break;
            }

            case 1:
            {
                res = compareText(FindItemPath(f1), FindItemPath(f2));
                break;
            }

            case 2:
            {
                if (FindItemSize(f1) < FindItemSize(f2))
                    res = -1;
                else
                {
                    if (FindItemSize(f1) == FindItemSize(f2))
                        res = 0;
                    else
                        res = 1;
                }
                break;
            }

            default:
            {
                res = FindItemTime(f1) < FindItemTime(f2) ? -1 : FindItemTime(f1) > FindItemTime(f2) ? 1 : 0;
                break;
            }
            }
        }
        else
            res = FindItemIsDir(f1) ? -1 : 1;

        if (next == sortBy)
        {
            if (sortBy != 0)
                next = 0;
            else
                next = 1;
        }
        else if (next + 1 != sortBy)
            next++;
        else
            next += 2;
    } while (res == 0 && next <= 3);

    return res;
}

template <class Array, class CompareText>
void FindQuickSort(Array& data, int left, int right, int sortBy, const CompareText& compareText)
{

LABEL_QuickSort2:

    int i = left, j = right;
    auto pivot = data[(i + j) / 2];

    do
    {
        while (FindCompareItems(data[i], pivot, sortBy, compareText) < 0 && i < right)
            i++;
        while (FindCompareItems(pivot, data[j], sortBy, compareText) < 0 && j > left)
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
                FindQuickSort(data, left, j, sortBy, compareText);
                left = i;
                goto LABEL_QuickSort2;
            }
            else
            {
                FindQuickSort(data, i, right, sortBy, compareText);
                right = j;
                goto LABEL_QuickSort2;
            }
        }
        else
        {
            right = j;
            goto LABEL_QuickSort2;
        }
    }
    else
    {
        if (i < right)
        {
            left = i;
            goto LABEL_QuickSort2;
        }
    }
}

template <class Array, class CompareText>
bool FindSortItems(Array& data, int count, int sortBy, const CompareText& compareText)
{
    if (sortBy < FindSortName || sortBy > FindSortTime)
        return false;
    if (count > 0)
        FindQuickSort(data, 0, count - 1, sortBy, compareText);
    return true;
}
}
