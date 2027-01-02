// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../PaneColumnText.h"

#include <cstdint>
#include <string>

namespace sally::find
{
struct FindFoundItem
{
    std::wstring path;
    std::wstring name;
    std::uint64_t size = 0;
    std::uint32_t attributes = 0;
    std::uint64_t lastWrite = 0;
    bool isDir = false;
    std::uint64_t group = 0;
    int different = 0;
};

enum FindColumn
{
    FindColumnName,
    FindColumnPath,
    FindColumnSize,
    FindColumnDate,
    FindColumnTime,
    FindColumnAttr,
};

inline std::wstring FindFoundItemText(const FindFoundItem& item, int column, const std::wstring& name, const PaneCellFormats& f)
{
    switch (column)
    {
    case FindColumnName:
        return name;
    case FindColumnPath:
        return item.path;
    case FindColumnSize:
        return item.isDir ? f.dirText : PaneGroupedNumber(item.size, f.thousands);
    case FindColumnDate:
    case FindColumnTime:
    {
        SYSTEMTIME local{};
        if (!f.toLocal || !f.toLocal(item.lastWrite, local))
            return f.invalidText;
        const auto& format = column == FindColumnDate ? f.date : f.time;
        return format ? format(local) : std::wstring();
    }
    default:
        return PaneAttrText(item.attributes);
    }
}
}
