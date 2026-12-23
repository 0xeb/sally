// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Copy and Move dialog's options (native's CCriteriaData for atCopy and atMove), toolkit-neutral:
// what the dialog sets, what the plan (PaneCopyPlan, PaneMoveTreePlan) and each file's copy
// (PaneFileCopy) take. Reset and IsDirty are CCriteriaData's; the file filter is
// CCriteriaData::AgreeMasksAndAdvanced; the time rule is DoCopyFile's and DoMoveFile's.

#include "FilterCriteria.h"
#include "SalFileTime.h"
#include "SalWinTypes.h"
#include "text/MaskGroup.h"

#include <cstdint>
#include <functional>
#include <string>

struct PaneCopyOptions
{
    bool overwriteOlder = false;  // an existing target overwritten when the source is newer, else skipped, without asking
    bool startOnIdle = false;     // started paused while another operation runs (the operations' queue)
    bool copySecurity = false;    // the source's permissions given to what is copied
    bool copyAttrs = false;       // the source's attributes kept as they are (the archive bit not set)
    bool preserveDirTime = false; // a folder the operation created gets its source's last write time
    bool ignoreADS = false;       // alternate data streams left out
    bool skipEmptyDirs = false;   // a folder that would hold no file is not created
    bool useMasks = false;        // only the files 'masks' accepts
    std::wstring masks = L"*.*";
    bool useAdvanced = false;   // only the files the Advanced Options accept
    SalFilterCriteria criteria; // the Advanced Options (CCriteriaData::Advanced)
    // a check of its own instead of 'criteria'
    std::function<bool(DWORD attributes, std::uint64_t size, std::uint64_t lastWrite)> advanced; // lastWrite: SalFileTimeValue
    bool useSpeedLimit = false;
    DWORD speedLimit = 1; // bytes per second

    // CCriteriaData::Reset
    void Reset() { *this = PaneCopyOptions(); }

    // CCriteriaData::IsDirty: any option on (the dialog opens expanded, the operation takes them)
    bool IsDirty() const
    {
        return overwriteOlder || startOnIdle || copySecurity || copyAttrs || preserveDirTime || ignoreADS || skipEmptyDirs ||
               useMasks || useAdvanced || useSpeedLimit;
    }

    // a filter on the files (BuildScript's EnableFilters): a folder is then never moved whole
    bool Filters() const { return useMasks || useAdvanced; }

    // BuildScript's fast directory move (ocMoveDir) allowed with these options: not with the
    // permissions copied, a filter or the empty folders left out
    bool AllowFolderRename() const { return !copySecurity && !Filters() && !skipEmptyDirs; }
};

// CCriteriaData::AgreeMasksAndAdvanced over a planned file: its name accepted by the masks (when
// they are on), then the advanced check (when it is on)
class PaneCopyFilter
{
public:
    PaneCopyFilter() = default;

    // the masks prepared as the dialog's Validate and TransferCriteriaControls prepare them; false:
    // their syntax is wrong at 'errorPos' (native then drops UseMasks)
    bool Prepare(const PaneCopyOptions& options, const MaskFolds& folds, int& errorPos)
    {
        folds_ = folds;
        useMasks_ = options.useMasks;
        advanced_ = nullptr;
        if (options.useAdvanced && options.advanced)
            advanced_ = options.advanced;
        else if (options.useAdvanced) // Advanced.PrepareForTest, then its Test
        {
            SalFilterCriteria criteria = options.criteria;
            criteria.PrepareForTest();
            advanced_ = [criteria](DWORD attributes, std::uint64_t size, std::uint64_t lastWrite) {
                CQuadWord q;
                q.SetUI64(size);
                const FILETIME time = SalToFileTime(lastWrite); // the criteria's own Win32 test
                return criteria.Test(attributes, &q, &time) != FALSE;
            };
        }
        errorPos = 0;
        if (useMasks_ && !masks_.Prepare(options.masks, false, errorPos))
        {
            useMasks_ = false;
            return false;
        }
        return true;
    }

    bool Active() const { return useMasks_ || advanced_ != nullptr; }

    bool Accepts(const std::wstring& name, DWORD attributes, std::uint64_t size, std::uint64_t lastWrite) const
    {
        if (useMasks_ && !masks_.Agree(name.c_str(), nullptr, folds_))
            return false;
        if (advanced_ && !advanced_(attributes, size, lastWrite))
            return false;
        return true;
    }

private:
    MaskGroup masks_;
    MaskFolds folds_{};
    bool useMasks_ = false;
    std::function<bool(DWORD, std::uint64_t, std::uint64_t)> advanced_;
};

// DoCopyFile's and DoMoveFile's "Overwrite Older": the last write times cut to whole seconds (file
// systems keep them at different precisions, so "identical" times differed), the source newer than
// the target
inline bool PaneSourceIsNewer(std::uint64_t source, std::uint64_t target) // SalFileTimeValue times
{
    auto seconds = [](std::uint64_t v) { return v - v % 10000000; };
    return seconds(source) > seconds(target);
}
// native's callers hold Win32 times (WIN32_FIND_DATA, GetFileTime)
inline bool PaneSourceIsNewer(const FILETIME& source, const FILETIME& target)
{
    return PaneSourceIsNewer(SalFileTimeValue(source), SalFileTimeValue(target));
}
