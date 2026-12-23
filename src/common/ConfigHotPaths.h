// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The Hot Paths page of the configuration (CCfgPageHotPath, IDD_CFGPAGE_HOTPATH), toolkit-neutral: the
// thirty slots as the page edits them (a name, a path as its stored expression, the Change Drive menu's
// check), "Open this page when Hot Path is assigned from panel" with native's default and the profile's
// name, and the page's rules: a name cleaned, an empty name clearing the path, Delete, the moves, the
// header's buttons, Path's enabling and OK's check of every named slot's path.

#include "ui/HotPathMenu.h" // HotPathsCount
#include "unicode/WideVariableExpansion.h"

#include <array>
#include <cstdint>
#include <limits>
#include <string>

constexpr const wchar_t* ConfigHotPathAutoConfigName = L"Auto Configurate Hot Paths";

struct ConfigHotPathSlot
{
    std::wstring name;
    std::wstring path; // the stored expression ('$' doubled, $(WinDir), $(SysDir), $(SalDir), $[VARIABLE])
    bool visible = true;

    bool operator==(const ConfigHotPathSlot& other) const
    {
        return name == other.name && path == other.path && visible == other.visible;
    }
};

struct ConfigHotPathsValues
{
    std::array<ConfigHotPathSlot, HotPathsCount> items;
    bool autoConfig = true; // HotPathAutoConfig, "Auto Configurate Hot Paths"
};

// The header's buttons (TLBHDRMASK_*: Modify, New, Delete, Sort, Up, Down; their order in the strip)
enum ConfigHeaderButton : unsigned
{
    ConfigHeaderModify = 0x01,
    ConfigHeaderNew = 0x02,
    ConfigHeaderDelete = 0x04,
    ConfigHeaderSort = 0x08,
    ConfigHeaderUp = 0x10,
    ConfigHeaderDown = 0x20,
};

// CHotPathItems::CleanName: the spaces at both ends trimmed; false when nothing is left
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

// LVN_ENDLABELEDIT: the slot named as edited (cleaned); without a name it keeps no path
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

// OnDelete: the slot's name and path cleared (its check kept)
inline void ConfigHotPathClear(ConfigHotPathsValues& values, int index)
{
    if (index < 0 || index >= HotPathsCount)
        return;
    values.items[static_cast<size_t>(index)].name.clear();
    values.items[static_cast<size_t>(index)].path.clear();
}

// OnMove: the slot swapped with the one above or below (its check with it); the slot it went to, or
// 'index' when it cannot move
inline int ConfigHotPathMove(ConfigHotPathsValues& values, int index, bool up)
{
    if (index < 0 || index >= HotPathsCount)
        return index;
    const int to = up ? (index > 0 ? index - 1 : index) : (index < HotPathsCount - 1 ? index + 1 : index);
    if (to != index)
        std::swap(values.items[static_cast<size_t>(index)], values.items[static_cast<size_t>(to)]);
    return to;
}

// EnableControls: Path and its button only for a selected slot with a name
inline bool ConfigHotPathPathEnabled(const ConfigHotPathsValues& values, int index)
{
    return index >= 0 && index < HotPathsCount && !values.items[static_cast<size_t>(index)].name.empty();
}

// EnableHeader: none while a name is edited; else Modify and Delete, Up below the first slot, Down
// above the last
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

// What OK found wrong with a slot's path
struct ConfigHotPathProblem
{
    int index = -1;
    bool empty = false; // "The path is invalid." (ValidatePathIsNotEmpty), the whole path selected
    sally::unicode::WideVarError error; // else the variable's error, its part selected
};

// ValidateHotPath of one path: not empty or spaces only, then its variables (HotPathExpArrayW: WinDir,
// SysDir, SalDir; an environment variable is not looked up while checking)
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

// CCfgPageHotPath::Validate: every named slot's path, the first wrong one reported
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

// The Hot Key column's text: "Ctrl+1" ... "Ctrl+9", "Ctrl+0" for the first ten slots
inline std::wstring ConfigHotPathKeyText(const std::wstring& ctrl, int index)
{
    if (index < 0 || index >= HotPathsWithKeys)
        return std::wstring();
    return ctrl + L"+" + std::to_wstring(index < 9 ? index + 1 : 0);
}
