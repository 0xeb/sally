// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Compare Directories, toolkit-neutral: native's CMainWindow::CompareDirectories and CompareDirsAux
// (main_window_compare_associations.cpp) over two panels' listings. The panels' own folders are
// paired by name without case (the copies sorted by name, the panels untouched); the subfolders a
// comparison enters, and the files' content, are read through the caller's hooks (which also ask
// their errors). The result is the names to select in each panel, nothing else.

#include "SalTimeConvert.h"
#include "text/MaskGroup.h"
#include "text/WideCollation.h"
#include "PaneSort.h"
#include "CompareSubtreeOutcome.h"

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// COMPARE_DIRECTORIES_* (mainwnd.h)
enum PaneCompareDirsFlags : unsigned
{
    PaneCompareByTime = 0x01,
    PaneCompareBySize = 0x02,
    PaneCompareByContent = 0x04,
    PaneCompareByAttr = 0x08,
    PaneCompareSubdirs = 0x10,
    PaneCompareSubdirsAttr = 0x20,
    PaneCompareOnePanelDirs = 0x40,
    PaneCompareIgnoreFileNames = 0x80,
    PaneCompareIgnoreDirNames = 0x100,
};

// DISPLAYED_ATTRIBUTES (consts.h): R, H, S, A, T, C, E, O
constexpr std::uint32_t PaneCompareDisplayedAttributes = 0x0001 | 0x0002 | 0x0004 | 0x0020 | 0x0100 | 0x0800 | 0x4000 | 0x1000;

// Configuration's Compare Directories options (CompareByTime ... CompareIgnoreDirsMasks; the defaults
// dialogs_highlight_registry.cpp gives them)
struct PaneCompareDirsOptions
{
    bool byTime = true, bySize = true, byContent = false, byAttr = false;
    bool subdirs = false, subdirsAttr = false, onePanelDirs = false;
    bool moreOptions = false, ignoreFiles = false, ignoreDirs = false;
    std::wstring ignoreFilesMasks, ignoreDirsMasks;
};

// The dialog without its More part (CCompareDirsDialog::Transfer, both ways): an option the user cannot see is off,
// also one this panel does not support; the masks' texts stay
inline void PaneCompareDirsHideMore(PaneCompareDirsOptions& options)
{
    if (!options.moreOptions)
        options.subdirsAttr = options.onePanelDirs = options.ignoreFiles = options.ignoreDirs = false;
}

// One listed item (a CFileData as the comparison reads it)
struct PaneCompareEntry
{
    std::wstring name;
    std::uint64_t size = 0;
    bool sizeValid = true;
    std::uint64_t lastWrite = 0; // FILETIME ticks
    bool dateValid = true, timeValid = true;
    std::uint32_t attributes = 0;
};

// What the comparison reads from Configuration
struct PaneCompareDirsSettings
{
    unsigned flags = PaneCompareByTime | PaneCompareBySize;
    bool useTimeResolution = true; // Configuration.UseTimeResolution
    int timeResolution = 2;        // Configuration.TimeResolution (s)
    bool ignoreDstShifts = false;  // Configuration.IgnoreDSTShifts
    bool leftFat = false, rightFat = false; // the panel's volume keeps DOS times (2 s)
    bool attributesValid = true;            // both panels have attributes (VALID_DATA_ATTRIBUTES)
    MaskGroup ignoreFiles, ignoreDirs;      // Configuration.CompareIgnoreFilesMasks, CompareIgnoreDirsMasks (prepared)
    MaskFolds folds;
    CWideCollationOptions collation; // CmpNameExtIgnCase's
};

// A hook's answer to an error (gPrompter->ConfirmError's OK or Cancel)
enum class PaneCompareStep
{
    Ok,        // read, compared
    Different, // content: the files differ
    Failed,    // an error was shown and OK pressed: the pair taken as different
    Cancel,    // an error was answered Cancel: the whole comparison ends
};

struct PaneCompareDirsHooks
{
    // ReadDirsAndFilesAux: the side's (0 left, 1 right) subfolder 'sub' (relative to the panel's folder),
    // every entry but "." and ".." (dirs and files apart); Failed or Cancel when it could not be read (its
    // error shown)
    std::function<PaneCompareStep(int side, const std::wstring& sub, std::vector<PaneCompareEntry>& dirs,
                                  std::vector<PaneCompareEntry>& files)>
        readDirectory;
    // CompareFilesByContent: two files of the same, non-zero size (paths relative to the panels' folders)
    std::function<PaneCompareStep(const std::wstring& left, const std::wstring& right, std::uint64_t size)> compareContent;
};

struct PaneCompareDirsResult
{
    std::vector<std::wstring> selected[2]; // the names to select in the left and the right panel
    bool identical = true;
    bool canceled = false;
    int dstShifts = 0; // foundDSTShifts
};

namespace pane_compare_detail
{
inline std::wstring Join(const std::wstring& a, const std::wstring& b, wchar_t separator)
{
    if (a.empty())
        return b;
    return a + separator + b;
}

inline PaneSortKey Key(const PaneCompareEntry& e)
{
    PaneSortKey k;
    k.name = e.name.c_str();
    k.nameLen = static_cast<int>(e.name.size());
    k.extOffset = k.nameLen;
    return k;
}

inline int CmpNameIgnCase(const PaneCompareEntry& a, const PaneCompareEntry& b, const CWideCollationOptions& o)
{
    const int r = PaneCompareNameExtIgnCase(Key(a), Key(b), o);
    return r < 0 ? -1 : r > 0 ? 1 : 0;
}

inline void SortByName(std::vector<PaneCompareEntry>& v, const CWideCollationOptions& o)
{
    std::stable_sort(v.begin(), v.end(), [&o](const PaneCompareEntry& a, const PaneCompareEntry& b) {
        return PaneCompareNameExt(Key(a), Key(b), o) < 0;
    });
}

// CompareFilesBySize: an unknown size is smaller than any known one
inline int BySize(const PaneCompareEntry& l, const PaneCompareEntry& r)
{
    if (l.sizeValid && r.sizeValid)
        return l.size == r.size ? 0 : l.size > r.size ? 1 : -1;
    if (l.sizeValid)
        return 1;
    if (r.sizeValid)
        return -1;
    return 0;
}

// MyCompareFileTime: exactly one or two hours apart counts a DST shift (equal when they are ignored)
inline int ExactTime(std::uint64_t lt, std::uint64_t rt, const PaneCompareDirsSettings& s, int& shifts, int& noIgnore)
{
    int res = noIgnore = lt < rt ? -1 : lt > rt ? 1 : 0;
    if (res != 0)
    {
        const std::uint64_t diff = rt > lt ? rt - lt : lt - rt;
        constexpr std::uint64_t hour = std::uint64_t{3600} * 10000000;
        if (diff == hour || diff == 2 * hour)
        {
            shifts++;
            if (s.ignoreDstShifts)
                res = 0;
        }
    }
    return res;
}

inline std::uint64_t ToDosTicks(std::uint64_t t)
{
    FILETIME ft{static_cast<DWORD>(t), static_cast<DWORD>(t >> 32)};
    WORD date = 0, time = 0;
    FILETIME back{};
    if (!SalFileTimeToDosDateTime(&ft, &date, &time) || !SalDosDateTimeToFileTime(date, time, &back))
        return t;
    return (std::uint64_t{back.dwHighDateTime} << 32) | back.dwLowDateTime;
}

// CompareFilesByTime: 1 the left is newer, -1 the right; 'noIgnore' the result without the DST rule
inline int ByTime(const PaneCompareEntry& l, const PaneCompareEntry& r, const PaneCompareDirsSettings& s, int& shifts, int& noIgnore)
{
    int res = noIgnore = 0;
    if ((l.dateValid && r.dateValid) || (!l.dateValid && !r.dateValid && l.timeValid && r.timeValid))
    {
        if (s.useTimeResolution)
        {
            // whole seconds; up to the resolution equal; a shift of one or two hours within it counted
            const std::uint64_t ld = l.lastWrite / 10000000, rd = r.lastWrite / 10000000;
            const std::uint64_t diff = rd > ld ? rd - ld : ld - rd;
            noIgnore = res = l.lastWrite / 10000000 < r.lastWrite / 10000000 ? -1 : 1;
            if (diff < 100000)
            {
                const int d = static_cast<int>(diff);
                if (d <= s.timeResolution)
                    noIgnore = res = 0;
                else
                {
                    const int oneHour = d < 3600 ? 3600 - d : d - 3600;
                    const int twoHours = d < 7200 ? 7200 - d : d - 7200;
                    if (oneHour <= s.timeResolution || twoHours <= s.timeResolution)
                    {
                        shifts++;
                        if (s.ignoreDstShifts)
                            res = 0;
                    }
                }
            }
        }
        else if (s.leftFat == s.rightFat)
            res = ExactTime(l.lastWrite, r.lastWrite, s, shifts, noIgnore);
        else if (s.leftFat) // FAT against another file system: the other's time in DOS time (2 s)
            res = ExactTime(l.lastWrite, ToDosTicks(r.lastWrite), s, shifts, noIgnore);
        else
            res = ExactTime(ToDosTicks(l.lastWrite), r.lastWrite, s, shifts, noIgnore);
        return res;
    }
    if (l.dateValid)
        res = 1;
    else if (r.dateValid)
        res = -1;
    else if (l.timeValid)
        res = 1;
    else if (r.timeValid)
        res = -1;
    noIgnore = res;
    return res;
}

inline bool AttrsDiffer(const PaneCompareEntry& l, const PaneCompareEntry& r)
{
    return (l.attributes & PaneCompareDisplayedAttributes) != (r.attributes & PaneCompareDisplayedAttributes);
}

inline bool Ignored(const MaskGroup& masks, const PaneCompareEntry& e, const MaskFolds& folds)
{
    return masks.Agree(e.name.c_str(), nullptr, folds);
}

// CompareDirsAux: whether the subtrees 'leftSub' and 'rightSub' differ; false when it ended (canceled
// or an error answered OK: 'canceled' tells)
inline bool CompareTrees(const PaneCompareDirsSettings& s, const PaneCompareDirsHooks& hooks, const std::wstring& leftSub,
                         const std::wstring& rightSub, wchar_t separator, bool& different, bool& canceled, int& shifts)
{
    std::vector<PaneCompareEntry> leftDirs, rightDirs;
    int shiftsHere = 0;
    {
        std::vector<PaneCompareEntry> leftFiles, rightFiles;
        auto read = [&](int side, const std::wstring& sub, std::vector<PaneCompareEntry>& dirs, std::vector<PaneCompareEntry>& files) {
            std::vector<PaneCompareEntry> d, f;
            const PaneCompareStep step = hooks.readDirectory ? hooks.readDirectory(side, sub, d, f) : PaneCompareStep::Ok;
            if (step != PaneCompareStep::Ok)
            {
                canceled = step == PaneCompareStep::Cancel;
                return false;
            }
            for (PaneCompareEntry& e : d)
                if ((s.flags & PaneCompareIgnoreDirNames) == 0 || !Ignored(s.ignoreDirs, e, s.folds))
                    dirs.push_back(std::move(e));
            for (PaneCompareEntry& e : f)
                if ((s.flags & PaneCompareIgnoreFileNames) == 0 || !Ignored(s.ignoreFiles, e, s.folds))
                    files.push_back(std::move(e));
            return true;
        };
        if (!read(0, leftSub, leftDirs, leftFiles) || !read(1, rightSub, rightDirs, rightFiles))
            return false;
        if (leftDirs.size() != rightDirs.size() || leftFiles.size() != rightFiles.size())
        {
            different = true;
            return true;
        }
        SortByName(leftDirs, s.collation);
        SortByName(leftFiles, s.collation);
        SortByName(rightDirs, s.collation);
        SortByName(rightFiles, s.collation);
        bool dstOnly = false; // timeDiffWithDSTShiftExists
        for (size_t i = 0; i < leftFiles.size(); i++)
        {
            const PaneCompareEntry &l = leftFiles[i], &r = rightFiles[i];
            if (CmpNameIgnCase(l, r, s.collation) != 0 || ((s.flags & PaneCompareBySize) && BySize(l, r) != 0) ||
                ((s.flags & PaneCompareByAttr) && s.attributesValid && AttrsDiffer(l, r)) ||
                ((s.flags & PaneCompareByContent) && l.size != r.size))
            {
                different = true;
                return true;
            }
            if (s.flags & PaneCompareByTime)
            {
                int isShift = 0, noIgnore = 0;
                if (ByTime(l, r, s, isShift, noIgnore) != 0)
                {
                    if (isShift == 0)
                    {
                        different = true;
                        return true;
                    }
                    dstOnly = true;
                }
                else
                    shiftsHere += isShift;
            }
        }
        for (size_t i = 0; i < leftDirs.size(); i++)
            if (CmpNameIgnCase(leftDirs[i], rightDirs[i], s.collation) != 0 ||
                ((s.flags & PaneCompareSubdirsAttr) && s.attributesValid && AttrsDiffer(leftDirs[i], rightDirs[i])))
            {
                different = true;
                return true;
            }
        if (dstOnly)
        {
            shifts++;
            different = true;
            return true;
        }
        if (s.flags & PaneCompareByContent)
            for (size_t i = 0; i < leftFiles.size(); i++)
                if (leftFiles[i].size != 0)
                {
                    const PaneCompareStep step =
                        hooks.compareContent ? hooks.compareContent(Join(leftSub, leftFiles[i].name, separator),
                                                                    Join(rightSub, rightFiles[i].name, separator), leftFiles[i].size)
                                             : PaneCompareStep::Ok;
                    if (step == PaneCompareStep::Cancel || step == PaneCompareStep::Failed)
                    {
                        canceled = step == PaneCompareStep::Cancel;
                        return false;
                    }
                    if (step == PaneCompareStep::Different)
                    {
                        different = true;
                        return true;
                    }
                }
    }
    for (size_t i = 0; i < leftDirs.size(); i++)
    {
        int shiftsBelow = 0;
        if (!CompareTrees(s, hooks, Join(leftSub, leftDirs[i].name, separator), Join(rightSub, rightDirs[i].name, separator), separator,
                          different, canceled, shiftsBelow))
            return false;
        if (different)
        {
            shifts += shiftsBelow;
            return true;
        }
        shiftsHere += shiftsBelow;
    }
    different = false;
    shifts += shiftsHere;
    return true;
}
}

// CMainWindow::CompareDirectories over the panels' listings ('dirs' without ".."); the names to select
inline PaneCompareDirsResult PaneCompareDirectories(const PaneCompareDirsSettings& s, const PaneCompareDirsHooks& hooks,
                                                    std::vector<PaneCompareEntry> leftFiles, std::vector<PaneCompareEntry> leftDirs,
                                                    std::vector<PaneCompareEntry> rightFiles, std::vector<PaneCompareEntry> rightDirs,
                                                    wchar_t separator)
{
    using namespace pane_compare_detail;
    PaneCompareDirsResult result;
    SortByName(leftFiles, s.collation);
    SortByName(rightFiles, s.collation);
    SortByName(leftDirs, s.collation);
    SortByName(rightDirs, s.collation);
    auto select = [&result](int side, const PaneCompareEntry& e) {
        result.selected[side].push_back(e.name);
        result.identical = false;
    };
    auto cancel = [&result]() {
        result.canceled = true;
        result.selected[0].clear();
        result.selected[1].clear();
        return result;
    };
    // the files: paired by name; one side only selected; a pair by the criteria
    {
        const bool ignore = (s.flags & PaneCompareIgnoreFileNames) != 0;
        size_t l = 0, r = 0;
        while (true)
        {
            if (ignore) // SkipIgnoredNames
            {
                while (l < leftFiles.size() && Ignored(s.ignoreFiles, leftFiles[l], s.folds))
                    l++;
                while (r < rightFiles.size() && Ignored(s.ignoreFiles, rightFiles[r], s.folds))
                    r++;
            }
            if (l >= leftFiles.size() && r >= rightFiles.size())
                break;
            if (r >= rightFiles.size())
            {
                select(0, leftFiles[l++]);
                continue;
            }
            if (l >= leftFiles.size())
            {
                select(1, rightFiles[r++]);
                continue;
            }
            const PaneCompareEntry &lf = leftFiles[l], &rf = rightFiles[r];
            const int order = CmpNameIgnCase(lf, rf, s.collation);
            if (order < 0)
            {
                select(0, leftFiles[l++]);
                continue;
            }
            if (order > 0)
            {
                select(1, rightFiles[r++]);
                continue;
            }
            bool selectLeft = false, selectRight = false, leftNewer = false, rightNewer = false;
            bool leftNewerNoIgnore = false, rightNewerNoIgnore = false;
            int isShift = 0;
            if (s.flags & PaneCompareBySize)
            {
                const int c = BySize(lf, rf);
                selectLeft = c == 1;
                selectRight = c == -1;
            }
            if (s.flags & PaneCompareByTime)
            {
                int noIgnore = 0;
                const int c = ByTime(lf, rf, s, isShift, noIgnore);
                leftNewer = c == 1;
                rightNewer = c == -1;
                leftNewerNoIgnore = noIgnore == 1;
                rightNewerNoIgnore = noIgnore == -1;
            }
            if ((s.flags & PaneCompareByAttr) && s.attributesValid && AttrsDiffer(lf, rf))
                selectLeft = selectRight = true;
            if (s.flags & PaneCompareByContent)
            {
                if (lf.size != rf.size)
                    selectLeft = selectRight = true;
                else if (((!selectLeft && !leftNewer) || (!selectRight && !rightNewer)) && lf.size != 0)
                {
                    const PaneCompareStep step = hooks.compareContent ? hooks.compareContent(lf.name, rf.name, lf.size) : PaneCompareStep::Ok;
                    if (step == PaneCompareStep::Cancel)
                        return cancel();
                    if (step != PaneCompareStep::Ok) // Different, or an error answered OK: they may differ
                        selectLeft = selectRight = true;
                }
            }
            if ((leftNewerNoIgnore && !selectLeft) || (rightNewerNoIgnore && !selectRight))
                result.dstShifts += isShift;
            if (selectLeft || leftNewer)
                select(0, lf);
            if (selectRight || rightNewer)
                select(1, rf);
            l++;
            r++;
        }
    }
    // the folders: ignored altogether unless subdirectories are compared or one-panel ones selected
    if (s.flags & (PaneCompareSubdirs | PaneCompareOnePanelDirs))
    {
        const bool ignore = (s.flags & PaneCompareIgnoreDirNames) != 0;
        size_t l = 0, r = 0;
        while (true)
        {
            if (ignore)
            {
                while (l < leftDirs.size() && Ignored(s.ignoreDirs, leftDirs[l], s.folds))
                    l++;
                while (r < rightDirs.size() && Ignored(s.ignoreDirs, rightDirs[r], s.folds))
                    r++;
            }
            if (l >= leftDirs.size() && r >= rightDirs.size())
                break;
            if (r >= rightDirs.size())
            {
                select(0, leftDirs[l++]);
                continue;
            }
            if (l >= leftDirs.size())
            {
                select(1, rightDirs[r++]);
                continue;
            }
            const PaneCompareEntry &ld = leftDirs[l], &rd = rightDirs[r];
            const int order = CmpNameIgnCase(ld, rd, s.collation);
            if (order < 0)
            {
                select(0, leftDirs[l++]);
                continue;
            }
            if (order > 0)
            {
                select(1, rightDirs[r++]);
                continue;
            }
            bool both = (s.flags & PaneCompareSubdirsAttr) && s.attributesValid && AttrsDiffer(ld, rd);
            if ((s.flags & PaneCompareSubdirs) && !both)
            {
                bool different = false, canceled = false;
                int shiftsBelow = 0;
                const bool compared = CompareTrees(s, hooks, ld.name, rd.name, separator, different, canceled, shiftsBelow);
                // native's subtree verdict (an error shown and OK pressed: taken as different); one pass, no sizing
                const CompareSubtreeOutcome outcome = ResolveCompareSubtreeOutcome(false, compared, different, canceled);
                if (outcome.Abort)
                    return cancel();
                if (compared)
                    result.dstShifts += shiftsBelow;
                if (outcome.Select)
                    both = true;
            }
            if (both)
            {
                select(0, ld);
                select(1, rd);
            }
            l++;
            r++;
        }
    }
    return result;
}
