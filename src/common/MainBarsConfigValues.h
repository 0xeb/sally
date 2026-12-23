// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MainConfigValues.h"
#include "ui/MainWindowBars.h"

inline void SalReadMainBars(IRegistry& registry, HKEY root, MainBars& bars)
{
    HKEY key = SalOpenConfiguration(registry, root, false);
    if (key == NULL)
        return;
    auto flag = [&](const wchar_t* name, bool& value) {
        if (const std::optional<DWORD> read = sal_config_detail::ReadDWord(registry, key, name))
            value = *read != 0;
    };
    auto place = [&](const wchar_t* index, const wchar_t* lineBreak, const wchar_t* width, MainBandPlace& out) {
        if (const std::optional<DWORD> read = sal_config_detail::ReadDWord(registry, key, index))
            out.index = static_cast<int>(*read);
        flag(lineBreak, out.lineBreak);
        if (const std::optional<DWORD> read = sal_config_detail::ReadDWord(registry, key, width))
            out.width = static_cast<int>(*read);
    };
    place(L"Menu Index", L"Menu Break", L"Menu Width", bars.menu);
    place(L"ToolBar Index", L"ToolBar Break", L"ToolBar Width", bars.top);
    place(L"PluginsBar Index", L"PluginsBar Break", L"PluginsBar Width", bars.plugins);
    place(L"User Menu Index", L"User Menu Break", L"User Menu Width", bars.userMenu);
    flag(L"User Menu Labels", bars.userMenuLabels);
    place(L"Hot Paths Index", L"Hot Paths Break", L"Hot Paths Width", bars.hotPaths);
    place(L"Drive Bar Index", L"Drive Bar Break", L"Drive Bar Width", bars.drive);
    flag(L"Grips Visible", bars.gripsVisible);
    flag(L"Show Top ToolBar", bars.topToolBar);
    flag(L"Show Plugins Bar", bars.pluginsBar);
    flag(L"Show Middle ToolBar", bars.middleToolBar);
    flag(L"Show User Menu ToolBar", bars.userMenuBar);
    flag(L"Hot Paths Bar", bars.hotPathsBar);
    flag(L"Show Drive Bar", bars.driveBar);
    flag(L"Show Drive Bar2", bars.driveBar2);
    flag(L"Show Bottom ToolBar", bars.bottomToolBar);
    flag(L"Command Line", bars.commandLine);
    registry.CloseKey(key);
}

inline void SalWriteMainBars(IRegistry& registry, HKEY root, const MainBars& bars)
{
    HKEY key = SalOpenConfiguration(registry, root, true);
    if (key == NULL)
        return;
    auto dword = [&](const wchar_t* name, DWORD value) { registry.SetDWord(key, name, value); };
    auto place = [&](const wchar_t* index, const wchar_t* lineBreak, const wchar_t* width, const MainBandPlace& in) {
        dword(index, static_cast<DWORD>(in.index));
        dword(lineBreak, in.lineBreak ? 1 : 0);
        dword(width, static_cast<DWORD>(in.width));
    };
    place(L"Menu Index", L"Menu Break", L"Menu Width", bars.menu);
    place(L"ToolBar Index", L"ToolBar Break", L"ToolBar Width", bars.top);
    place(L"PluginsBar Index", L"PluginsBar Break", L"PluginsBar Width", bars.plugins);
    place(L"User Menu Index", L"User Menu Break", L"User Menu Width", bars.userMenu);
    dword(L"User Menu Labels", bars.userMenuLabels ? 1 : 0);
    place(L"Hot Paths Index", L"Hot Paths Break", L"Hot Paths Width", bars.hotPaths);
    place(L"Drive Bar Index", L"Drive Bar Break", L"Drive Bar Width", bars.drive);
    dword(L"Grips Visible", bars.gripsVisible ? 1 : 0);
    dword(L"Show Top ToolBar", bars.topToolBar ? 1 : 0);
    dword(L"Show Plugins Bar", bars.pluginsBar ? 1 : 0);
    dword(L"Show Middle ToolBar", bars.middleToolBar ? 1 : 0);
    dword(L"Show User Menu ToolBar", bars.userMenuBar ? 1 : 0);
    dword(L"Hot Paths Bar", bars.hotPathsBar ? 1 : 0);
    dword(L"Show Drive Bar", bars.driveBar ? 1 : 0);
    dword(L"Show Drive Bar2", bars.driveBar2 ? 1 : 0);
    dword(L"Show Bottom ToolBar", bars.bottomToolBar ? 1 : 0);
    dword(L"Command Line", bars.commandLine ? 1 : 0);
    registry.CloseKey(key);
}
