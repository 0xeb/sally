// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/text/MaskGroup.h"

#include <string>

struct ConfigRecycleValues
{
    int useRecycleBin = 1;
    std::wstring masks = L"*.txt;*.doc";
};

inline bool ConfigRecycleMasksValid(const ConfigRecycleValues& values, int& errorPos)
{
    errorPos = 0;
    if (values.useRecycleBin != 2)
        return true;
    MaskGroup group;
    return group.Prepare(values.masks, false, errorPos);
}

inline bool ConfigRecycleFile(const MaskGroup& masks, const std::wstring& leafName, const MaskFolds& folds)
{
    return masks.Agree(leafName.c_str(), nullptr, folds);
}
