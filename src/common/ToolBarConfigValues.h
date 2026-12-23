// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ConfigVersionConversions.h"

// The toolbars' buttons in the configuration, as CMainWindow::SaveConfig writes them and LoadConfig
// reads them (the Configuration key's "Top ToolBar", "Middle ToolBar", "Left ToolBar", "Right ToolBar":
// the buttons' indices as CMainToolBar::Save writes them, common/ui/ToolBarCustomize.h), on an IRegistry

#include "MainConfigValues.h"
#include "ui/ToolBarCustomize.h"

#include <string>

// Configuration.TopToolBar, MiddleToolBar, LeftToolBar, RightToolBar: CConfiguration's defaults until read
struct SalToolBarConfigValues
{
    std::wstring top = MainToolBarDefaultTop;
    std::wstring middle = MainToolBarDefaultMiddle;
    std::wstring left = MainToolBarDefaultLeft;
    std::wstring right = MainToolBarDefaultRight;

    std::wstring& Of(MainToolBarKind kind)
    {
        return kind == MainToolBarKind::Top ? top : kind == MainToolBarKind::Middle ? middle : kind == MainToolBarKind::Left ? left : right;
    }
    const std::wstring& Of(MainToolBarKind kind) const { return const_cast<SalToolBarConfigValues*>(this)->Of(kind); }
};

// LoadConfig: each value read when stored (a string), the top one only from version 8 (older ones get
// the new toolbar); up to version 3 the right toolbar's old change-drive button (36) becomes the right
// panel's own (51)
inline void SalReadToolBars(IRegistry& registry, HKEY configuration, DWORD version, SalToolBarConfigValues& values)
{
    auto read = [&](const wchar_t* name, std::wstring& value) {
        std::wstring stored;
        if (registry.GetString(configuration, name, stored).success)
            value = stored;
    };
    if (sally::config::versions::ReadsTopToolBar(version))
        read(L"Top ToolBar", values.top);
    read(L"Middle ToolBar", values.middle);
    read(L"Left ToolBar", values.left);
    read(L"Right ToolBar", values.right);
    if (version <= 3 && !values.right.empty())
    {
        // wcstok and _wtoi over the old list: each field's number written back
        const std::wstring old = values.right;
        values.right.clear();
        bool first = true;
        size_t begin = 0;
        while (begin < old.size())
        {
            size_t end = old.find(L',', begin);
            if (end == std::wstring::npos)
                end = old.size();
            if (end > begin)
            {
                int i = MainToolBarParseIndex(old.substr(begin, end - begin));
                if (i == TBBE_CHANGE_DRIVE_L)
                    i = TBBE_CHANGE_DRIVE_R;
                if (!first)
                    values.right.push_back(L',');
                values.right += std::to_wstring(i);
                first = false;
            }
            begin = end + 1;
        }
    }
}

// SaveConfig writes all four
inline void SalWriteToolBars(IRegistry& registry, HKEY configuration, const SalToolBarConfigValues& values)
{
    registry.SetString(configuration, L"Top ToolBar", values.top.c_str());
    registry.SetString(configuration, L"Middle ToolBar", values.middle.c_str());
    registry.SetString(configuration, L"Left ToolBar", values.left.c_str());
    registry.SetString(configuration, L"Right ToolBar", values.right.c_str());
}
