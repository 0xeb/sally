// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "UserMenuActions.h"
#include <optional>

namespace sally::commands
{
struct UserMenuComparisonPanel
{
    std::vector<UserMenuFile> Selected;
    std::optional<UserMenuFile> Focused, Matching;
};
struct UserMenuComparison
{
    std::wstring First, Second;
    bool Directories = false, Reversed = false;
};
inline UserMenuComparison ResolveUserMenuComparison(const UserMenuComparisonPanel& source,
    const UserMenuComparisonPanel& target, bool sourceRight)
{
    UserMenuComparison result;
    std::optional<UserMenuFile> first, second;
    bool opposite = false;
    if (source.Selected.size() == 2)
    {
        if (source.Selected[0].IsDirectory != source.Selected[1].IsDirectory) return result;
        first = source.Selected[0]; second = source.Selected[1];
    }
    else if (source.Selected.size() == 1)
    {
        first = source.Selected[0];
        if (target.Selected.size() != 1 && source.Focused && source.Focused->Path != first->Path &&
            source.Focused->IsDirectory == first->IsDirectory)
            second = source.Focused;
    }
    else if (source.Selected.empty()) first = source.Focused;
    if (!first) return result;
    if (!second)
    {
        if (target.Selected.size() == 1 && target.Selected[0].IsDirectory == first->IsDirectory)
            second = target.Selected[0];
        else if (target.Matching && target.Matching->IsDirectory == first->IsDirectory)
            second = target.Matching;
        opposite = second.has_value();
    }
    result.First = first->Path;
    if (second) result.Second = second->Path;
    result.Directories = first->IsDirectory;
    result.Reversed = sourceRight && (opposite || !second);
    return result;
}
}
