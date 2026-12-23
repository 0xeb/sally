// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Recycle Bin page of the configuration (CCfgPageSystem, IDD_CFGPAGE_SYSTEM), toolkit-neutral: how a
// delete uses the Recycle Bin (Configuration.UseRecycleBin: 0 never, 1 always, 2 for the files the masks
// accept), the masks with native's default and the profile's names, the page's check and the worker's
// choice for a file (DoDeleteFile's UseRecycleBin 2).

#include "common/text/MaskGroup.h"

#include <string>

struct ConfigRecycleValues
{
    int useRecycleBin = 1;               // UseRecycleBin, "Use Recycle Bin"
    std::wstring masks = L"*.txt;*.doc"; // RecycleMasks, "Use Recycle Bin For"
};

// CCfgPageSystem::Validate: with the masks chosen, they must prepare (else "Incorrect syntax" at
// 'errorPos'); the other choices do not look at them
inline bool ConfigRecycleMasksValid(const ConfigRecycleValues& values, int& errorPos)
{
    errorPos = 0;
    if (values.useRecycleBin != 2)
        return true;
    MaskGroup group;
    return group.Prepare(values.masks, false, errorPos);
}

// DoDeleteFile with UseRecycleBin 2: a file whose name the masks accept goes to the Recycle Bin
inline bool ConfigRecycleFile(const MaskGroup& masks, const std::wstring& leafName, const MaskFolds& folds)
{
    return masks.Agree(leafName.c_str(), nullptr, folds);
}
