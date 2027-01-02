// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../HistoryList.h"
#include "../text/MaskGroup.h"

#include <string>
#include <vector>

constexpr int SelectMaskHistorySize = 20;

struct SelectMaskCheck
{
    bool valid = true;
    int errorPos = 0;
};

inline SelectMaskCheck SelectMaskValidate(const std::wstring& masks)
{
    SelectMaskCheck check;
    MaskGroup group;
    check.valid = group.Prepare(masks, false, check.errorPos);
    if (check.valid)
        check.errorPos = 0;
    return check;
}

template <class EqualNoCase>
void SelectMaskRemember(std::vector<std::wstring>& history, const std::wstring& mask, EqualNoCase equalNoCase)
{
    HistoryAddToFront(history, SelectMaskHistorySize, mask, equalNoCase);
}

inline std::vector<std::wstring> SelectMaskListRows(const std::vector<std::wstring>& history)
{
    std::vector<std::wstring> rows;
    for (const std::wstring& entry : history)
        if (!entry.empty())
            rows.push_back(entry);
    return rows;
}
