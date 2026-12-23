// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// What keeps a folder's entry out of a pane, toolkit-neutral: native's three rules in its order -
// the hidden or system attribute (when the user hides such entries), the pane's mask (files only),
// the names the user hid - the reason that hides an entry, and the counts the directory line's
// filter symbol shows. Native's folder read and the Qt panes apply the same function.

#include "text/MaskGroup.h"

#include <cstdint>
#include <functional>
#include <memory>

// why an entry is hidden (native's HIDDEN_REASON_*, the same bits)
enum PaneHiddenReason : std::uint32_t
{
    PaneHiddenByAttribute = 0x1, // hidden or system, and the user hides those
    PaneHiddenByFilter = 0x2,    // the pane's mask does not accept it
    PaneHiddenByName = 0x4,      // Hide Selected/Unselected Names
};

struct PaneFilterOptions
{
    bool hideHiddenAndSystem = false;     // Configuration.NotHiddenSystemFiles
    std::shared_ptr<const MaskGroup> mask; // the pane's prepared mask; none: no filter
    MaskFolds maskFolds{};                 // the platform's folds for the mask
    std::function<bool(bool isDir, const wchar_t* name)> hiddenName; // the pane's hidden names; none: none
};

// how many entries were hidden, and why (the reasons' bits together)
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

// The rules for an entry read from disk, in native's order: 0 keeps it, else the reason that hides
// it. A placeholder (a cloud file not yet local) and ".." are never hidden by their attributes;
// directories are never hidden by the mask.
inline std::uint32_t PaneDiskFilterReason(const wchar_t* name, int nameLen, std::uint32_t attributes, bool placeholder,
                                          const PaneFilterOptions& o)
{
    const bool isDir = (attributes & 0x10) != 0; // FILE_ATTRIBUTE_DIRECTORY
    const bool upDir = nameLen == 2 && name[0] == L'.' && name[1] == L'.';
    if (o.hideHiddenAndSystem && !placeholder && (attributes & (0x2 | 0x4)) != 0 && !upDir) // HIDDEN, SYSTEM
        return PaneHiddenByAttribute;
    if (o.mask && !isDir && !o.mask->Agree(name, nullptr, o.maskFolds))
        return PaneHiddenByFilter;
    if (o.hiddenName && o.hiddenName(isDir, name))
        return PaneHiddenByName;
    return 0;
}
