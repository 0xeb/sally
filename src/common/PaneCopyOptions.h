// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "FilterCriteria.h"
#include "SalFileTime.h"
#include "SalWinTypes.h"
#include "text/MaskGroup.h"

#include <cstdint>
#include <functional>
#include <string>

struct PaneCopyOptions
{
    bool overwriteOlder = false;
    bool startOnIdle = false;
    bool copySecurity = false;
    bool copyAttrs = false;
    bool preserveDirTime = false;
    bool ignoreADS = false;
    bool skipEmptyDirs = false;
    bool useMasks = false;
    std::wstring masks = L"*.*";
    bool useAdvanced = false;
    SalFilterCriteria criteria;
    std::function<bool(DWORD attributes, std::uint64_t size, std::uint64_t lastWrite)> advanced;
    bool useSpeedLimit = false;
    DWORD speedLimit = 1;

    void Reset() { *this = PaneCopyOptions(); }

    bool IsDirty() const
    {
        return overwriteOlder || startOnIdle || copySecurity || copyAttrs || preserveDirTime || ignoreADS || skipEmptyDirs ||
               useMasks || useAdvanced || useSpeedLimit;
    }

    bool Filters() const { return useMasks || useAdvanced; }

    bool AllowFolderRename() const { return !copySecurity && !Filters() && !skipEmptyDirs; }
};

class PaneCopyFilter
{
public:
    PaneCopyFilter() = default;

    bool Prepare(const PaneCopyOptions& options, const MaskFolds& folds, int& errorPos)
    {
        folds_ = folds;
        useMasks_ = options.useMasks;
        advanced_ = nullptr;
        if (options.useAdvanced && options.advanced)
            advanced_ = options.advanced;
        else if (options.useAdvanced)
        {
            SalFilterCriteria criteria = options.criteria;
            criteria.PrepareForTest();
            advanced_ = [criteria](DWORD attributes, std::uint64_t size, std::uint64_t lastWrite) {
                CQuadWord q;
                q.SetUI64(size);
                const FILETIME time = SalToFileTime(lastWrite);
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

inline bool PaneSourceIsNewer(std::uint64_t source, std::uint64_t target)
{
    auto seconds = [](std::uint64_t v) { return v - v % 10000000; };
    return seconds(source) > seconds(target);
}
inline bool PaneSourceIsNewer(const FILETIME& source, const FILETIME& target)
{
    return PaneSourceIsNewer(SalFileTimeValue(source), SalFileTimeValue(target));
}
