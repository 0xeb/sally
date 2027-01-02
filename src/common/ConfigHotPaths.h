// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "ui/HotPathMenu.h"
#include "unicode/WideVariableExpansion.h"

#include <array>
#include <cstdint>
#include <limits>
#include <string>

constexpr const wchar_t* ConfigHotPathAutoConfigName = L"Auto Configurate Hot Paths";

struct ConfigHotPathSlot
{
    std::wstring name;
    std::wstring path;
    bool visible = true;

    bool operator==(const ConfigHotPathSlot& other) const
    {
        return name == other.name && path == other.path && visible == other.visible;
    }
};

struct ConfigHotPathsValues
{
    std::array<ConfigHotPathSlot, HotPathsCount> items;
    bool autoConfig = true;
};

enum ConfigHeaderButton : unsigned
{
    ConfigHeaderModify = 0x01,
    ConfigHeaderNew = 0x02,
    ConfigHeaderDelete = 0x04,
    ConfigHeaderSort = 0x08,
    ConfigHeaderUp = 0x10,
    ConfigHeaderDown = 0x20,
};

inline bool ConfigHotPathCleanName(std::wstring& name)
{
    const size_t first = name.find_first_not_of(L' ');
    if (first == std::wstring::npos)
    {
        name.clear();
        return false;
    }
    name = name.substr(first, name.find_last_not_of(L' ') - first + 1);
    return true;
}

inline void ConfigHotPathRename(ConfigHotPathsValues& values, int index, std::wstring name)
{
    if (index < 0 || index >= HotPathsCount)
        return;
    ConfigHotPathCleanName(name);
    ConfigHotPathSlot& slot = values.items[static_cast<size_t>(index)];
    if (name.empty())
        slot.path.clear();
    slot.name = name;
}

inline void ConfigHotPathClear(ConfigHotPathsValues& values, int index)
{
    if (index < 0 || index >= HotPathsCount)
        return;
    values.items[static_cast<size_t>(index)].name.clear();
    values.items[static_cast<size_t>(index)].path.clear();
}

inline int ConfigHotPathMove(ConfigHotPathsValues& values, int index, bool up)
{
    if (index < 0 || index >= HotPathsCount)
        return index;
    const int to = up ? (index > 0 ? index - 1 : index) : (index < HotPathsCount - 1 ? index + 1 : index);
    if (to != index)
        std::swap(values.items[static_cast<size_t>(index)], values.items[static_cast<size_t>(to)]);
    return to;
}

inline bool ConfigHotPathPathEnabled(const ConfigHotPathsValues& values, int index)
{
    return index >= 0 && index < HotPathsCount && !values.items[static_cast<size_t>(index)].name.empty();
}

inline unsigned ConfigHotPathHeaderMask(bool labelEdit, int index)
{
    if (labelEdit)
        return 0;
    unsigned mask = ConfigHeaderModify | ConfigHeaderDelete;
    if (index > 0)
        mask |= ConfigHeaderUp;
    if (index < HotPathsCount - 1)
        mask |= ConfigHeaderDown;
    return mask;
}

struct ConfigHotPathProblem
{
    int index = -1;
    bool empty = false;
    sally::unicode::WideVarError error;
};

inline bool ConfigHotPathValid(const std::wstring& path, ConfigHotPathProblem& problem)
{
    if (path.find_first_not_of(L' ') == std::wstring::npos)
    {
        problem.empty = true;
        problem.error = {};
        problem.error.Position1 = 0;
        problem.error.Position2 = -1;
        return false;
    }
    static const wchar_t* const names[] = {L"WinDir", L"SysDir", L"SalDir"};
    const auto resolve = [](const wchar_t* name, int length, bool, int, std::wstring&, int&) {
        for (const wchar_t* known : names)
            if (sally::unicode::SegmentEqualsNoCase(name, length, known))
                return sally::unicode::WideVarResolveResult::Found;
        return sally::unicode::WideVarResolveResult::NotFound;
    };
    const auto ignoreEnvironment = [](const sally::unicode::WideVarError&) { return true; };
    sally::unicode::WideVarError error;
    if (sally::unicode::ExpandWideVarStringCore(path.c_str(), true, resolve, nullptr, nullptr, false, nullptr, 0,
                                                (std::numeric_limits<std::size_t>::max)(), &error, ignoreEnvironment))
        return true;
    problem.empty = false;
    problem.error = error;
    return false;
}

inline bool ConfigHotPathsValid(const ConfigHotPathsValues& values, ConfigHotPathProblem& problem)
{
    for (int i = 0; i < HotPathsCount; i++)
    {
        const ConfigHotPathSlot& slot = values.items[static_cast<size_t>(i)];
        if (!slot.name.empty() && !ConfigHotPathValid(slot.path, problem))
        {
            problem.index = i;
            return false;
        }
    }
    return true;
}

inline std::wstring ConfigHotPathKeyText(const std::wstring& ctrl, int index)
{
    if (index < 0 || index >= HotPathsWithKeys)
        return std::wstring();
    return ctrl + L"+" + std::to_wstring(index < 9 ? index + 1 : 0);
}
