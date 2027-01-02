// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ConfigVersionConversions.h"

#include "MainConfigValues.h"
#include "ui/ToolBarCustomize.h"

#include <string>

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

inline void SalWriteToolBars(IRegistry& registry, HKEY configuration, const SalToolBarConfigValues& values)
{
    registry.SetString(configuration, L"Top ToolBar", values.top.c_str());
    registry.SetString(configuration, L"Middle ToolBar", values.middle.c_str());
    registry.SetString(configuration, L"Left ToolBar", values.left.c_str());
    registry.SetString(configuration, L"Right ToolBar", values.right.c_str());
}
