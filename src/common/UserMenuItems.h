// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IRegistry.h"
#include "MainConfigValues.h"
#include "resource.rh2"

#include <cwchar>
#include <cwctype>
#include <string>
#include <vector>

constexpr const wchar_t* SalConfigUserMenuKey = L"User Menu";

enum class UserMenuItemType
{
    Item = 0,
    SubmenuBegin = 1,
    SubmenuEnd = 2,
    Separator = 3,
    Unknown = 4,
};

struct UserMenuItemValue
{
    std::wstring name;
    std::wstring command;
    std::wstring arguments;
    std::wstring initDir;
    std::wstring icon;
    bool throughShell = false;
    bool closeShell = true;
    bool useWindow = true;
    bool showInToolbar = true;
    UserMenuItemType type = UserMenuItemType::Item;
    bool showWhenEnabled = false;
    std::wstring showWhenFile;
    std::wstring showWhenFolder;
};

inline bool SplitUserMenuIcon(const std::wstring& icon, std::wstring& file, int& index)
{
    const size_t comma = icon.rfind(L',');
    if (comma == std::wstring::npos || comma == 0)
        return false;
    file = icon.substr(0, comma);
    index = static_cast<int>(std::wcstol(icon.c_str() + comma + 1, nullptr, 10));
    return true;
}

namespace user_menu_items_detail
{
inline void ConvertOldCommand(std::wstring& command, std::wstring& arguments)
{
    size_t variable = std::wstring::npos;
    for (size_t pos = 0; pos < command.length(); ++pos)
    {
        if (command[pos] != L'%')
            continue;
        if (pos + 1 < command.length() && command[pos + 1] == L'%')
            ++pos;
        else
        {
            variable = pos;
            break;
        }
    }
    arguments.clear();
    if (variable == std::wstring::npos)
        return;
    const size_t separatorPos = command.rfind(L' ', variable);
    if (separatorPos == std::wstring::npos)
        return;
    const std::wstring old = command.substr(separatorPos + 1);
    command.resize(separatorPos);
    for (size_t pos = 0; pos < old.length(); ++pos)
    {
        if (old[pos] == L'%' && pos + 1 < old.length())
        {
            const wchar_t* add = L"";
            switch (std::towlower(old[++pos]))
            {
            case L'%': add = L"%"; break;
            case L'd': add = L"$(Drive)"; break;
            case L'p': add = L"$(Path)"; break;
            case L'h': add = L"$(DOSPath)"; break;
            case L'f': add = L"$(Name)"; break;
            case L's': add = L"$(DOSName)"; break;
            }
            arguments.append(add);
        }
        else
            arguments.push_back(old[pos]);
    }
}
}

inline std::vector<UserMenuItemValue> SalReadUserMenu(IRegistry& registry, HKEY key, DWORD configVersion)
{
    using sal_config_detail::ReadDWord;
    std::vector<UserMenuItemValue> items;
    for (int i = 1;; i++)
    {
        HKEY sub = NULL;
        if (!registry.OpenKeyReadWrite(key, std::to_wstring(i).c_str(), sub).success)
            break;
        UserMenuItemValue item;
        DWORD throughShell = 0, closeShell = 0;
        const bool good = registry.GetString(sub, L"Item Name", item.name).success &&
                          registry.GetString(sub, L"Command", item.command).success &&
                          ReadDWord(registry, sub, L"Execute Through Shell", throughShell) &&
                          ReadDWord(registry, sub, L"Close Shell Window", closeShell);
        if (!good)
        {
            registry.CloseKey(sub);
            break;
        }
        const bool old = configVersion == 1;
        if (old || !registry.GetString(sub, L"Arguments", item.arguments).success)
            user_menu_items_detail::ConvertOldCommand(item.command, item.arguments);
        if (old || !registry.GetString(sub, L"Initial Directory", item.initDir).success)
            item.initDir = L"$(Drive)$(Path)";
        DWORD useWindow = TRUE;
        if (old || !ReadDWord(registry, sub, L"Open Shell Window", useWindow))
            useWindow = TRUE;
        if (old || !registry.GetString(sub, L"Icon", item.icon).success)
            item.icon.clear();
        DWORD separator = FALSE;
        if (old || !ReadDWord(registry, sub, L"Separator", separator))
            separator = FALSE;
        DWORD type = 0;
        if (!ReadDWord(registry, sub, L"Type", type))
            type = separator ? static_cast<DWORD>(UserMenuItemType::Separator) : static_cast<DWORD>(UserMenuItemType::Item);
        DWORD showInToolbar = TRUE;
        if (old || !ReadDWord(registry, sub, L"Show In Toolbar", showInToolbar))
            showInToolbar = TRUE;
        item.throughShell = throughShell != 0;
        item.closeShell = closeShell != 0;
        item.useWindow = useWindow != 0;
        item.showInToolbar = showInToolbar != 0;
        item.type = type <= 3 ? static_cast<UserMenuItemType>(type) : UserMenuItemType::Unknown;
        DWORD showWhen = 0;
        item.showWhenEnabled = ReadDWord(registry, sub, L"Show When Enabled", showWhen) && showWhen != 0;
        if (!registry.GetString(sub, L"Show When File", item.showWhenFile).success)
            item.showWhenFile.clear();
        if (!registry.GetString(sub, L"Show When Folder", item.showWhenFolder).success)
            item.showWhenFolder.clear();
        items.push_back(std::move(item));
        registry.CloseKey(sub);
    }
    return items;
}

inline void SalWriteUserMenu(IRegistry& registry, HKEY key, const std::vector<UserMenuItemValue>& items)
{
    std::vector<std::wstring> old;
    if (registry.EnumSubKeys(key, old).success)
        for (const std::wstring& name : old)
            registry.DeleteKeyRecursive(key, name.c_str());
    std::vector<std::wstring> values;
    if (registry.EnumValues(key, values).success)
        for (const std::wstring& name : values)
            registry.DeleteValue(key, name.c_str());
    for (size_t i = 0; i < items.size(); i++)
    {
        HKEY sub = NULL;
        if (!registry.CreateKey(key, std::to_wstring(i + 1).c_str(), sub).success)
            break;
        const UserMenuItemValue& item = items[i];
        registry.SetString(sub, L"Item Name", item.name.c_str());
        registry.SetString(sub, L"Command", item.command.c_str());
        registry.SetString(sub, L"Arguments", item.arguments.c_str());
        registry.SetString(sub, L"Initial Directory", item.initDir.c_str());
        registry.SetDWord(sub, L"Execute Through Shell", item.throughShell ? 1 : 0);
        registry.SetDWord(sub, L"Close Shell Window", item.closeShell ? 1 : 0);
        registry.SetDWord(sub, L"Open Shell Window", item.useWindow ? 1 : 0);
        registry.SetString(sub, L"Icon", item.icon.c_str());
        registry.SetDWord(sub, L"Type", static_cast<DWORD>(item.type));
        registry.SetDWord(sub, L"Show In Toolbar", item.showInToolbar ? 1 : 0);
        if (item.showWhenEnabled || !item.showWhenFile.empty() || !item.showWhenFolder.empty())
        {
            registry.SetDWord(sub, L"Show When Enabled", item.showWhenEnabled ? 1 : 0);
            registry.SetString(sub, L"Show When File", item.showWhenFile.c_str());
            registry.SetString(sub, L"Show When Folder", item.showWhenFolder.c_str());
        }
        registry.CloseKey(sub);
    }
}

struct UserMenuNode
{
    enum class Kind
    {
        Item,
        Submenu,
        Separator,
        Empty,
    };
    Kind kind = Kind::Item;
    int index = -1;
    std::vector<UserMenuNode> children;
};

namespace user_menu_items_detail
{
inline void FillLevel(const std::vector<UserMenuItemValue>& items, int& iterator, int max, std::vector<UserMenuNode>& rows,
                      bool submenu, const std::vector<bool>* shown)
{
    int added = 0;
    for (; iterator < max; iterator++)
    {
        if (shown != nullptr && static_cast<size_t>(iterator) < shown->size() && !(*shown)[static_cast<size_t>(iterator)])
            continue;
        const UserMenuItemValue& item = items[static_cast<size_t>(iterator)];
        if (item.type == UserMenuItemType::SubmenuEnd && submenu)
            break;
        if (item.type == UserMenuItemType::SubmenuEnd || item.type == UserMenuItemType::Unknown)
            continue;
        UserMenuNode node;
        node.index = iterator;
        if (item.type == UserMenuItemType::Separator)
            node.kind = UserMenuNode::Kind::Separator;
        else if (item.type == UserMenuItemType::Item)
        {
            node.kind = UserMenuNode::Kind::Item;
            added++;
        }
        else
        {
            node.kind = UserMenuNode::Kind::Submenu;
            iterator++;
            FillLevel(items, iterator, max, node.children, true, shown);
            added++;
        }
        rows.push_back(std::move(node));
    }
    if (added == 0)
    {
        UserMenuNode empty;
        empty.kind = UserMenuNode::Kind::Empty;
        rows.push_back(empty);
    }
}
}

inline std::vector<UserMenuNode> UserMenuRowsFrom(const std::vector<UserMenuItemValue>& items, int from, int max, bool submenu = true,
                                                  const std::vector<bool>* shown = nullptr)
{
    std::vector<UserMenuNode> rows;
    int iterator = from;
    user_menu_items_detail::FillLevel(items, iterator, max, rows, submenu, shown);
    return rows;
}

inline std::vector<UserMenuNode> UserMenuRows(const std::vector<UserMenuItemValue>& items, const std::vector<bool>* shown = nullptr)
{
    const int count = static_cast<int>(items.size());
    const int max = count < CM_USERMENU_MAX - CM_USERMENU_MIN ? count : CM_USERMENU_MAX - CM_USERMENU_MIN;
    return UserMenuRowsFrom(items, 0, max, false, shown);
}

inline int UserMenuSubmenuEnd(const std::vector<UserMenuItemValue>& items, int index)
{
    int level = 1;
    for (int i = index + 1; i < static_cast<int>(items.size()); i++)
    {
        if (items[static_cast<size_t>(i)].type == UserMenuItemType::SubmenuBegin)
            level++;
        else if (items[static_cast<size_t>(i)].type == UserMenuItemType::SubmenuEnd && --level == 0)
            return i;
    }
    return -1;
}

inline int UserMenuSubmenuBegin(const std::vector<UserMenuItemValue>& items, int index)
{
    int level = 1;
    for (int i = index - 1; i >= 0; i--)
    {
        if (items[static_cast<size_t>(i)].type == UserMenuItemType::SubmenuEnd)
            level++;
        else if (items[static_cast<size_t>(i)].type == UserMenuItemType::SubmenuBegin && --level == 0)
            return i;
    }
    return -1;
}

struct UserMenuBarButton
{
    bool separator = false;
    bool submenu = false;
    int index = -1;
    bool dropDown = false;
    std::vector<UserMenuNode> rows;
};

inline std::vector<UserMenuBarButton> UserMenuBarButtons(const std::vector<UserMenuItemValue>& items, const std::vector<size_t>& onBar)
{
    std::vector<UserMenuBarButton> buttons;
    for (const size_t i : onBar)
    {
        const UserMenuItemValue& item = items[i];
        if (item.type == UserMenuItemType::Unknown)
            continue;
        UserMenuBarButton button;
        button.index = static_cast<int>(i);
        button.separator = item.type == UserMenuItemType::Separator;
        button.submenu = item.type == UserMenuItemType::SubmenuBegin;
        if (button.submenu)
        {
            const int end = UserMenuSubmenuEnd(items, button.index);
            button.dropDown = end != -1;
            if (button.dropDown)
                button.rows = UserMenuRowsFrom(items, button.index + 1, end);
        }
        buttons.push_back(std::move(button));
    }
    return buttons;
}

inline std::wstring UserMenuButtonText(const std::wstring& name)
{
    std::wstring text;
    for (size_t i = 0; i < name.size(); i++)
    {
        if (name[i] == L'&')
        {
            if (i + 1 < name.size() && name[i + 1] == L'&')
                text.push_back(name[++i]);
            continue;
        }
        text.push_back(name[i]);
    }
    return text;
}
