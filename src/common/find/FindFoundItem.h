// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A found item (CFoundFilesData) and its columns' texts (GetTextW), toolkit-neutral: Name (as the
// caller formats it: AlterFileNameW), Path, Size (a folder's the "DIR" text, a file's grouped),
// Date and Time (the local time's short date and time, the "invalid" text when it cannot be
// converted), Attr - native's found items list and the Qt frontend's show the same texts.

#include "../PaneColumnText.h"

#include <cstdint>
#include <string>

namespace sally::find
{
struct FindFoundItem
{
    std::wstring path; // the folder (GetDirectoryWithoutSearchBackslashW)
    std::wstring name;
    std::uint64_t size = 0;
    std::uint32_t attributes = 0;
    std::uint64_t lastWrite = 0; // UTC FILETIME ticks
    bool isDir = false;
    // after Find Duplicate Files: its group's number and the group's shading (every other group)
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

// GetTextW(column): 'name' the Name column's (the formatted name)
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
