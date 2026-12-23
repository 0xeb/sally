// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "HistoryList.h"
#include "text/MaskGroup.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

constexpr int PaneFilterHistorySize = 15;

struct PaneFilterSetting
{
    bool enabled = false;
    std::wstring masks = L"*.*";
};

struct PaneFilterCheck
{
    bool valid = true;
    int errorPos = 0;
};

inline PaneFilterCheck PaneFilterValidate(bool useFilter, const std::wstring& masks)
{
    PaneFilterCheck check;
    if (!useFilter)
        return check;
    if (masks.find_first_not_of(L' ') == std::wstring::npos)
    {
        check.valid = false;
        check.errorPos = 0;
        return check;
    }
    MaskGroup group;
    check.valid = group.Prepare(masks, false, check.errorPos);
    if (check.valid)
        check.errorPos = 0;
    return check;
}

inline std::shared_ptr<const MaskGroup> PaneFilterMask(const PaneFilterSetting& setting)
{
    if (!setting.enabled)
        return nullptr;
    auto group = std::make_shared<MaskGroup>();
    int errorPos = 0;
    if (!group->Prepare(setting.masks, false, errorPos))
        return nullptr;
    return group;
}

template <class EqualNoCase>
void PaneFilterRemember(std::vector<std::wstring>& history, const std::wstring& masks, EqualNoCase equalNoCase)
{
    HistoryAddToFront(history, PaneFilterHistorySize, masks, equalNoCase);
}

inline std::wstring PaneFilterLineText(const std::wstring& path, wchar_t separator, const PaneFilterSetting& setting,
                                       int& pathChars)
{
    if (!setting.enabled)
    {
        pathChars = -1;
        return path;
    }
    pathChars = static_cast<int>(path.size());
    std::wstring text = path;
    if (!text.empty() && text.back() != separator)
        text += separator;
    text += setting.masks;
    return text;
}

inline PaneFilterSetting PaneFilterFromConfig(const std::optional<std::uint32_t>& enabled,
                                              const std::optional<std::wstring>& masks, std::uint32_t configVersion)
{
    PaneFilterSetting setting;
    if (enabled)
        setting.enabled = *enabled != 0;
    if (masks)
    {
        if (!masks->empty())
            setting.masks = *masks;
    }
    else if (configVersion >= 22)
        setting.enabled = false;
    MaskGroup group;
    int errorPos = 0;
    if (!group.Prepare(setting.masks, false, errorPos))
        setting.masks = L"*.*";
    return setting;
}
