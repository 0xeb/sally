// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/UserMenuItems.h"
#include "common/UserMenuVisibility.h"
#include "common/ui/IconPixels.h"
#include "common/ui/ToolBarCustomize.h"

#include <string>
#include <memory>
#include <vector>

namespace sally::qt
{
struct QtTopToolBarSpec
{
    bool visible = true;
    bool vertical = false;
    MainToolBarKind kind = MainToolBarKind::Top;
    std::wstring buttons;
    std::vector<std::wstring> tooltips;
    std::wstring accessibleName;
    std::wstring press;
    std::vector<std::wstring> unavailable;
};

struct QtDropDownSpec
{
    struct HotPath
    {
        int index = 0;
        std::wstring name, path;
        bool visible = true;
    };
    std::vector<HotPath> hotPaths;
    std::wstring ctrl, shift;
    std::wstring emptyHotPaths;
    std::wstring customize;
};

struct QtDriveBarSpec
{
    bool visible = true;
    struct Item
    {
        bool separator = false;
        std::wstring text;
        std::wstring name;
        std::wstring description;
        bool checked = false;
        int driveType = 0;
        bool holdsWindows = false;
        std::string png;
        int index = 0;
        std::string stock;
        std::wstring menuText;
        bool unavailable = false;
        enum class Place
        {
            None,
            Documents,
            Network,
            OtherPanel,
            HotPath,
            PluginFs,
            PluginFsOther,
            PluginCommand,
        };
        std::wstring root;
        Place place = Place::None;
        int hotPath = -1;
        size_t plugin = 0;
        std::shared_ptr<const int> pluginOwner;
        std::uintptr_t pluginFs = 0;
        SalIconPixels pixels;
    };
    std::vector<Item> items;
    std::wstring accessibleName;
    std::wstring press;
};

struct QtPluginBarSpec
{
    bool visible = false;
    struct Item
    {
        std::wstring name;
        std::string png;
        int index = 0;
        bool defaultIcon = false;
        SalIconPixels pixels;
        std::shared_ptr<const int> pluginOwner;
    };
    std::vector<Item> items;
    std::wstring accessibleName;
    std::wstring press;
};

struct QtIconTextBarSpec
{
    enum class Kind
    {
        UserMenu,
        HotPaths,
    };
    Kind kind = Kind::UserMenu;
    bool visible = false;
    bool labels = true;
    struct Item
    {
        bool separator = false;
        bool submenu = false;
        unsigned id = 0;
        std::wstring name;
        std::wstring command;
        std::string iconFile;
        std::wstring ownIcon;
        std::string stock;
        std::wstring text;
        std::vector<Item> children;
    };
    std::vector<Item> userMenu;
    std::vector<UserMenuItemValue> userMenuItems;
    std::vector<Item> items;
    std::wstring accessibleName;
    std::wstring press;
    std::wstring emptyText;
};
}
