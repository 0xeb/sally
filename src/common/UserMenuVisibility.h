// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "UserMenuConditions.h"
#include "UserMenuItems.h"

#include <algorithm>
#include <cstddef>
#include <vector>

inline Sally::UserMenuConditions::Rule UserMenuRule(const UserMenuItemValue& item)
{
    return {item.showWhenEnabled, item.showWhenFile, item.showWhenFolder};
}

inline std::vector<Sally::UserMenuConditions::Entry> UserMenuConditionEntries(const std::vector<UserMenuItemValue>& items, std::size_t count,
                                                                              const Sally::UserMenuConditions::Context& context)
{
    using namespace Sally::UserMenuConditions;
    std::vector<Entry> entries;
    for (std::size_t i = 0; i < count && i < items.size(); i++)
    {
        const UserMenuItemValue& item = items[i];
        Entry entry;
        entry.Kind = item.type == UserMenuItemType::SubmenuBegin ? EntryKind::SubmenuBegin
                     : item.type == UserMenuItemType::SubmenuEnd ? EntryKind::SubmenuEnd
                     : item.type == UserMenuItemType::Separator  ? EntryKind::Separator
                                                                 : EntryKind::Command;
        entry.OnToolbar = item.showInToolbar;
        if (context.Panel != PanelKind::Unknown && item.showWhenEnabled &&
            (entry.Kind == EntryKind::Command || entry.Kind == EntryKind::SubmenuBegin))
        {
            PreparedRule rule;
            rule.Prepare(UserMenuRule(item));
            entry.RuleHides = !rule.IsVisible(context);
        }
        entries.push_back(entry);
    }
    return entries;
}

inline std::vector<bool> UserMenuItemsShown(const std::vector<UserMenuItemValue>& items, const Sally::UserMenuConditions::Context& context)
{
    const std::size_t count = std::min<std::size_t>(items.size(), CM_USERMENU_MAX - CM_USERMENU_MIN);
    return Sally::UserMenuConditions::MenuEntriesShown(UserMenuConditionEntries(items, count, context));
}

inline std::vector<std::size_t> UserMenuBarItems(const std::vector<UserMenuItemValue>& items, const Sally::UserMenuConditions::Context& context)
{
    return Sally::UserMenuConditions::ToolbarEntries(UserMenuConditionEntries(items, items.size(), context));
}
