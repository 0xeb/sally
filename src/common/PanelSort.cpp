// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "PanelSort.h"

#include "FilesArray.h"
#include "SalLocale.h"
#include "SalText.h"
#include "SalTimeConvert.h"
#include "text/WideCollation.h"
#include "PaneSort.h"

#include <cstdint>
#include <cwchar>

static CPanelSortOptionsProvider PanelSortOptionsProvider = nullptr;

void SetPanelSortOptionsProvider(CPanelSortOptionsProvider provider) { PanelSortOptionsProvider = provider; }

CPanelSortOptions CurrentPanelSortOptions()
{
    return PanelSortOptionsProvider != nullptr ? PanelSortOptionsProvider() : CPanelSortOptions();
}

// The collation core takes its switches as parameters; this is the
// one place that reads them out of the panel sort options.
static CWideCollationOptions CurrentCollationOptions()
{
    const CPanelSortOptions options = CurrentPanelSortOptions();
    CWideCollationOptions o;
    o.UsesLocale = options.SortUsesLocale;
    o.DetectNumbers = options.SortDetectNumbers;
    o.BreakOnDots = options.BreakOnDots;
    return o;
}

//
//*****************************************************************************

// The comparisons plugins reach (through CSalamanderGeneral) and the panel's sort, over the
// shared pane sort (common/PaneSort.h) with the user's switches read once per call.

static PaneSortOptions CurrentPaneSortOptions(CSortType type = stName, BOOL reverse = FALSE)
{
    const CPanelSortOptions options = CurrentPanelSortOptions();
    PaneSortOptions o;
    o.type = type;
    o.reverse = reverse != FALSE;
    o.newerOnTop = options.SortNewerOnTop != FALSE;
    o.collation = CurrentCollationOptions();
    return o;
}

// a CFileData as the sort sees it: its name (the record's own buffer, so a record compared with
// its copy is the same record), the extension's offset, the size, the time, the attributes
static PaneSortKey FileDataKey(const CFileData& f)
{
    PaneSortKey k;
    k.name = f.Name;
    k.nameLen = f.NameLen;
    k.extOffset = (int)(f.Ext - f.Name);
    k.size = f.Size.Value;
    k.lastWrite = ((std::uint64_t)f.LastWrite.dwHighDateTime << 32) | f.LastWrite.dwLowDateTime;
    k.attributes = f.Attr;
    return k;
}

// l1/l2 accept -1 = wcslen, so a caller that converted a narrow
// string with ToWideArg(s, len) can pass the temporary without measuring it.
static void MeasureLengths(const wchar_t* s1, int& l1, const wchar_t* s2, int& l2)
{
    if (l1 < 0)
        l1 = s1 != NULL ? (int)wcslen(s1) : 0;
    if (l2 < 0)
        l2 = s2 != NULL ? (int)wcslen(s2) : 0;
}

int RegSetStrICmpW(const wchar_t* s1, const wchar_t* s2)
{
    return PaneCompareText(s1, (int)wcslen(s1), s2, (int)wcslen(s2), true, NULL, CurrentCollationOptions());
}

int RegSetStrICmpExW(const wchar_t* s1, int l1, const wchar_t* s2, int l2, BOOL* numericalyEqual)
{
    MeasureLengths(s1, l1, s2, l2);
    return PaneCompareText(s1, l1, s2, l2, true, numericalyEqual, CurrentCollationOptions());
}

int RegSetStrCmpW(const wchar_t* s1, const wchar_t* s2)
{
    return PaneCompareText(s1, (int)wcslen(s1), s2, (int)wcslen(s2), false, NULL, CurrentCollationOptions());
}

int RegSetStrCmpExW(const wchar_t* s1, int l1, const wchar_t* s2, int l2, BOOL* numericalyEqual)
{
    MeasureLengths(s1, l1, s2, l2);
    return PaneCompareText(s1, l1, s2, l2, false, numericalyEqual, CurrentCollationOptions());
}

int CmpNameExtIgnCase(const CFileData& f1, const CFileData& f2)
{
    return PaneCompareNameExtIgnCase(FileDataKey(f1), FileDataKey(f2), CurrentCollationOptions());
}

int CmpNameExt(const CFileData& f1, const CFileData& f2)
{
    // wide, over the real UTF-16 names: two names that differ only outside the code page are not
    // equal (they once compared equal through '?' mirrors and sorted nondeterministically)
    return PaneCompareNameExt(FileDataKey(f1), FileDataKey(f2), CurrentCollationOptions());
}

static BOOL Less(CSortType type, const CFileData& f1, const CFileData& f2, BOOL reverse)
{
    return PaneLess(type, FileDataKey(f1), FileDataKey(f2), reverse != FALSE, CurrentPaneSortOptions()) ? TRUE : FALSE;
}

BOOL LessNameExt(const CFileData& f1, const CFileData& f2, BOOL reverse) { return Less(stName, f1, f2, reverse); }

BOOL LessNameExtIgnCase(const CFileData& f1, const CFileData& f2, BOOL reverse)
{
    const int res = CmpNameExtIgnCase(f1, f2);
    return reverse ? res > 0 : res < 0;
}

BOOL LessExtName(const CFileData& f1, const CFileData& f2, BOOL reverse) { return Less(stExtension, f1, f2, reverse); }
BOOL LessTimeNameExt(const CFileData& f1, const CFileData& f2, BOOL reverse) { return Less(stTime, f1, f2, reverse); }
BOOL LessSizeNameExt(const CFileData& f1, const CFileData& f2, BOOL reverse) { return Less(stSize, f1, f2, reverse); }
BOOL LessAttrNameExt(const CFileData& f1, const CFileData& f2, BOOL reverse) { return Less(stAttr, f1, f2, reverse); }

static void Sort(CSortType type, CFilesArray& files, int left, int right, BOOL reverse)
{
    PaneQuickSort(files, left, right, type, reverse != FALSE, CurrentPaneSortOptions(type, reverse), FileDataKey);
}

void SortNameExt(CFilesArray& files, int left, int right, BOOL reverse) { Sort(stName, files, left, right, reverse); }
void SortExtName(CFilesArray& files, int left, int right, BOOL reverse) { Sort(stExtension, files, left, right, reverse); }
void SortTimeNameExt(CFilesArray& files, int left, int right, BOOL reverse) { Sort(stTime, files, left, right, reverse); }
void SortSizeNameExt(CFilesArray& files, int left, int right, BOOL reverse) { Sort(stSize, files, left, right, reverse); }
void SortAttrNameExt(CFilesArray& files, int left, int right, BOOL reverse) { Sort(stAttr, files, left, right, reverse); }

//
//*****************************************************************************
// QuickSort for integer
//

void IntSort(int array[], int left, int right)
{

LABEL_IntSort:

    int i = left, j = right;
    int pivot = array[(i + j) / 2];

    do
    {
        while (array[i] < pivot && i < right)
            i++;
        while (pivot < array[j] && j > left)
            j--;

        if (i <= j)
        {
            int swap = array[i];
            array[i] = array[j];
            array[j] = swap;
            i++;
            j--;
        }
    } while (i <= j);

    // the following "nice" code was replaced by code significantly saving stack (max. log(N) recursion depth)
    //  if (left < j) IntSort(array, left, j);
    //  if (i < right) IntSort(array, i, right);

    if (left < j)
    {
        if (i < right)
        {
            if (j - left < right - i) // need to sort both "halves", so we send the smaller one to recursion, process the other via "goto"
            {
                IntSort(array, left, j);
                left = i;
                goto LABEL_IntSort;
            }
            else
            {
                IntSort(array, i, right);
                right = j;
                goto LABEL_IntSort;
            }
        }
        else
        {
            right = j;
            goto LABEL_IntSort;
        }
    }
    else
    {
        if (i < right)
        {
            left = i;
            goto LABEL_IntSort;
        }
    }
}

// sorts the arrays Dirs and Files (the shared pane sort's listing order)
void SortFilesAndDirectories(CFilesArray* files, CFilesArray* dirs, CSortType sortType, BOOL reverseSort, BOOL sortDirsByName)
{
    // CAUTION: must correspond to the sort in RefreshDirectory, ChangeSortType and CompareDirectories
    PaneSortOptions o = CurrentPaneSortOptions(sortType, reverseSort);
    o.dirsByName = sortDirsByName != FALSE;
    PaneSortListing(*dirs, dirs->Count, *files, files->Count, o, FileDataKey);
}
