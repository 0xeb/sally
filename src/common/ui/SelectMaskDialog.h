// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Select and Unselect dialogs' rules, toolkit-neutral (CSelectDialog): the mask typed is
// checked as a mask group, and a wrong one keeps the dialog open with the character at the error
// selected; on OK the mask goes to the front of the history the two dialogs share.

#include "../HistoryList.h"
#include "../text/MaskGroup.h"

#include <string>
#include <vector>

constexpr int SelectMaskHistorySize = 20; // SELECT_HISTORY_SIZE

struct SelectMaskCheck
{
    bool valid = true;
    int errorPos = 0; // where the syntax is wrong: the edit selects [errorPos, errorPos + 1)
};

// Validate: the mask group as the selection prepares it (not the extended mode)
inline SelectMaskCheck SelectMaskValidate(const std::wstring& masks)
{
    SelectMaskCheck check;
    MaskGroup group;
    check.valid = group.Prepare(masks, false, check.errorPos);
    if (check.valid)
        check.errorPos = 0;
    return check;
}

// Transfer on OK: the mask moves to the history's front ('equalNoCase': the platform's comparison
// without case)
template <class EqualNoCase>
void SelectMaskRemember(std::vector<std::wstring>& history, const std::wstring& mask, EqualNoCase equalNoCase)
{
    HistoryAddToFront(history, SelectMaskHistorySize, mask, equalNoCase);
}

// The combo's list: the history's entries, the empty ones left out (LoadComboFromStdHistoryValues)
inline std::vector<std::wstring> SelectMaskListRows(const std::vector<std::wstring>& history)
{
    std::vector<std::wstring> rows;
    for (const std::wstring& entry : history)
        if (!entry.empty())
            rows.push_back(entry);
    return rows;
}
