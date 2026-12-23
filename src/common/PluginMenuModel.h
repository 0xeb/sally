// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace sally::plugins
{
constexpr std::uint32_t MenuEventTrue = 0x0001;
constexpr std::uint32_t MenuEventDisk = 0x0002;
constexpr std::uint32_t MenuEventThisPluginArch = 0x0004;
constexpr std::uint32_t MenuEventThisPluginFs = 0x0008;
constexpr std::uint32_t MenuEventFileFocused = 0x0010;
constexpr std::uint32_t MenuEventDirFocused = 0x0020;
constexpr std::uint32_t MenuEventUpDirFocused = 0x0040;
constexpr std::uint32_t MenuEventFilesSelected = 0x0080;
constexpr std::uint32_t MenuEventDirsSelected = 0x0100;
constexpr std::uint32_t MenuEventTargetDisk = 0x0200;
constexpr std::uint32_t MenuEventTargetThisPluginArch = 0x0400;
constexpr std::uint32_t MenuEventTargetThisPluginFs = 0x0800;
constexpr std::uint32_t MenuEventSubdir = 0x1000;
constexpr std::uint32_t MenuEventArchiveFocused = 0x2000;

inline std::uint32_t PluginProviderEvents(bool target, bool ownsArchive, bool ownsFileSystem)
{
    if (ownsArchive)
        return target ? MenuEventTargetThisPluginArch : MenuEventThisPluginArch;
    if (ownsFileSystem)
        return target ? MenuEventTargetThisPluginFs : MenuEventThisPluginFs;
    return 0;
}

constexpr std::uint32_t MenuItemStateEnabled = 0x01;
constexpr std::uint32_t MenuItemStateChecked = 0x02;
constexpr std::uint32_t MenuItemStateRadio = 0x04;
constexpr std::uint32_t MenuItemStateHidden = 0x08;

constexpr std::uint32_t HotKeyMask = 0x0000FFFF;
constexpr std::uint32_t HotKeyDirty = 0x00010000;
constexpr std::uint32_t HotKeyHint = 0x00020000;

enum class PluginMenuItemType
{
    ItemOrSeparator,
    StartSubmenu,
    EndSubmenu,
};

struct PluginMenuItem
{
    PluginMenuItemType type = PluginMenuItemType::ItemOrSeparator;
    int iconIndex = -1;
    std::wstring name;
    std::uint32_t hotKey = 0;
    int id = 0;
    bool callGetState = false;
    std::uint32_t stateOr = 0;
    std::uint32_t stateAnd = 0;
    std::uint32_t skillLevel = 0;
    std::uint16_t declaredHotKey = 0;
    bool defaultsKnown = false;
};

struct PluginMenuFacts
{
    bool activeOnDisk = true;
    bool targetOnDisk = true;
    bool hasUpDir = false;
    bool caretOnUpDir = false;
    bool caretOnDir = false;
    bool caretOnFile = false;
    bool filesSelected = false;
    bool dirsSelected = false;
};

inline std::uint32_t PluginMenuEventMask(const PluginMenuFacts& f)
{
    std::uint32_t mask = MenuEventTrue;
    if (f.activeOnDisk)
        mask |= MenuEventDisk;
    if (f.targetOnDisk)
        mask |= MenuEventTargetDisk;
    if (f.hasUpDir)
        mask |= MenuEventSubdir;
    if (f.caretOnUpDir)
        mask |= MenuEventUpDirFocused;
    else if (f.caretOnDir)
        mask |= MenuEventDirFocused;
    else if (f.caretOnFile)
        mask |= MenuEventFileFocused;
    if (f.dirsSelected)
        mask |= MenuEventDirsSelected;
    if (f.filesSelected)
        mask |= MenuEventFilesSelected;
    return mask;
}

inline bool PluginMenuItemNeedsItems(std::uint32_t stateOr, std::uint32_t stateAnd)
{
    return ((stateOr | stateAnd) & (MenuEventFileFocused | MenuEventDirFocused | MenuEventUpDirFocused | MenuEventFilesSelected | MenuEventDirsSelected)) != 0;
}

inline bool PluginMenuItemEnabledByMasks(std::uint32_t mask, std::uint32_t stateOr, std::uint32_t stateAnd)
{
    return (mask & stateOr) != 0 && (mask & stateAnd) == stateAnd;
}

inline bool PluginMenuItemHotKey(const std::vector<PluginMenuItem>& items, int id, std::uint32_t& hotKey)
{
    for (const PluginMenuItem& item : items)
        if (item.id == id)
        {
            hotKey = item.hotKey & HotKeyMask;
            return true;
        }
    return false;
}

inline void PreserveDirtyPluginHotKeys(const std::vector<PluginMenuItem>& previous, std::vector<PluginMenuItem>& rebuilt)
{
    for (PluginMenuItem& item : rebuilt)
    {
        if (item.type != PluginMenuItemType::ItemOrSeparator || item.name.empty())
            continue;
        for (const PluginMenuItem& old : previous)
            if (old.type == PluginMenuItemType::ItemOrSeparator && old.id == item.id && (old.hotKey & HotKeyDirty) != 0)
            {
                item.hotKey = (item.hotKey & ~HotKeyMask) | HotKeyDirty | (old.hotKey & HotKeyMask);
                break;
            }
    }
}

inline void ApplyPluginMenuHotKeys(std::vector<std::vector<PluginMenuItem>*>& allMenus, size_t targetPlugin,
                                   const std::vector<std::uint32_t>& newHotKeys)
{
    if (targetPlugin >= allMenus.size() || allMenus[targetPlugin] == nullptr)
        return;
    std::vector<PluginMenuItem>& target = *allMenus[targetPlugin];
    const size_t count = (std::min)(target.size(), newHotKeys.size());
    for (size_t i = 0; i < count; i++)
    {
        const std::uint32_t key = newHotKeys[i] & HotKeyMask;
        if (key != 0)
        {
            for (std::vector<PluginMenuItem>* menu : allMenus)
                if (menu != nullptr)
                    for (PluginMenuItem& other : *menu)
                        if ((other.hotKey & HotKeyMask) == key)
                            other.hotKey = (other.hotKey & ~HotKeyMask) | HotKeyDirty;
        }
        target[i].hotKey = newHotKeys[i];
    }
}

inline bool PluginHasVisibleMenuItem(const std::vector<PluginMenuItem>& items, std::uint32_t skill)
{
    for (size_t j = 0; j < items.size(); j++)
    {
        if ((items[j].skillLevel & skill) != 0)
            return true;
        if (items[j].type == PluginMenuItemType::StartSubmenu)
        {
            int level = 1;
            for (j++; j < items.size(); j++)
                if (items[j].type == PluginMenuItemType::StartSubmenu)
                    level++;
                else if (items[j].type == PluginMenuItemType::EndSubmenu && --level == 0)
                    break;
        }
    }
    return false;
}

inline std::wstring EscapeMenuAmpersands(const std::wstring& text)
{
    std::wstring escaped;
    for (const wchar_t ch : text)
    {
        if (ch == L'&')
            escaped.push_back(L'&');
        escaped.push_back(ch);
    }
    return escaped;
}

inline std::wstring RemoveMenuAmpersands(const std::wstring& text)
{
    std::wstring plain;
    for (size_t i = 0; i < text.size(); ++i)
    {
        if (text[i] != L'&')
            plain.push_back(text[i]);
        else if (i + 1 < text.size() && text[i + 1] == L'&')
            plain.push_back(text[i++]);
    }
    return plain;
}

inline std::wstring PluginLastCommandText(std::wstring pluginName, const PluginMenuItem& item,
                                          const std::wstring& defaultText)
{
    const size_t open = pluginName.find(L'(');
    if (open != std::wstring::npos)
    {
        const size_t close = pluginName.find(L')', open + 1);
        if (close != std::wstring::npos)
        {
            const size_t eraseFrom = open > 0 && pluginName[open - 1] == L' ' ? open - 1 : open;
            pluginName.erase(eraseFrom, close + 1 - eraseFrom);
        }
    }
    std::wstring command = item.name;
    if ((item.hotKey & HotKeyHint) != 0)
    {
        const size_t hint = command.find(L'\t');
        if (hint != std::wstring::npos)
            command.erase(hint);
    }
    std::wstring text = EscapeMenuAmpersands(pluginName) + L": " + EscapeMenuAmpersands(RemoveMenuAmpersands(command));
    const size_t key = defaultText.find(L'\t');
    if (key != std::wstring::npos)
        text += defaultText.substr(key);
    return text;
}

struct PluginLastCommand
{
    std::wstring dll;
    int id = 0;
};
}
