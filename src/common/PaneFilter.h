// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "text/MaskGroup.h"

#include <cstdint>
#include <functional>
#include <memory>

enum PaneHiddenReason : std::uint32_t
{
    PaneHiddenByAttribute = 0x1,
    PaneHiddenByFilter = 0x2,
    PaneHiddenByName = 0x4,
};

struct PaneFilterOptions
{
    bool hideHiddenAndSystem = false;
    std::shared_ptr<const MaskGroup> mask;
    MaskFolds maskFolds{};
    std::function<bool(bool isDir, const wchar_t* name)> hiddenName;
};

struct PaneHiddenCounts
{
    int files = 0;
    int dirs = 0;
    std::uint32_t reasons = 0;

    void Count(bool isDir, std::uint32_t reason)
    {
        (isDir ? dirs : files)++;
        reasons |= reason;
    }
    bool Any() const { return files != 0 || dirs != 0; }
};

inline std::uint32_t PaneDiskFilterReason(const wchar_t* name, int nameLen, std::uint32_t attributes, bool placeholder,
                                          const PaneFilterOptions& o)
{
    const bool isDir = (attributes & 0x10) != 0;
    const bool upDir = nameLen == 2 && name[0] == L'.' && name[1] == L'.';
    if (o.hideHiddenAndSystem && !placeholder && (attributes & (0x2 | 0x4)) != 0 && !upDir)
        return PaneHiddenByAttribute;
    if (o.mask && !isDir && !o.mask->Agree(name, nullptr, o.maskFolds))
        return PaneHiddenByFilter;
    if (o.hiddenName && o.hiddenName(isDir, name))
        return PaneHiddenByName;
    return 0;
}
