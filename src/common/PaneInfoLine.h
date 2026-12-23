// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// A disk panel's information line for the caret's item, toolkit-neutral (CFilesWindow::ItemFocused:
// ExpandInfoLineItemsW over GetInfoLineExpArrayW(TRUE), the "Information Line Content" template):
// $(FileName), $(FileSize), $(FileDate), $(FileTime), $(FileAttributes), $(FileDOSName), with the
// expansion engine's widths ($(Var:N)) and environment variables ($[NAME]). Native's disk callbacks
// and the Qt panes take each value from here.

#include "PaneColumnText.h"
#include "unicode/WideVariableExpansion.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// The information line's variable names (native's FILEDATA_* of execute.cpp, GetInfoLineExpArrayW): one list for
// native's table, the expansion below and the Appearance page's check
constexpr const wchar_t* PaneInfoFileName = L"FileName";
constexpr const wchar_t* PaneInfoFileSize = L"FileSize";
constexpr const wchar_t* PaneInfoFileDate = L"FileDate";
constexpr const wchar_t* PaneInfoFileTime = L"FileTime";
constexpr const wchar_t* PaneInfoFileAttributes = L"FileAttributes";
constexpr const wchar_t* PaneInfoFileDosName = L"FileDOSName";

// ValidateInfoLineItems' table (execute.cpp:1749: "for validation there is no difference"): the names only
inline const sally::unicode::WideVarEntry* PaneInfoLineNames()
{
    static const sally::unicode::WideVarEntry names[] = {
        {PaneInfoFileName, nullptr}, {PaneInfoFileSize, nullptr},       {PaneInfoFileDate, nullptr},
        {PaneInfoFileTime, nullptr}, {PaneInfoFileAttributes, nullptr}, {PaneInfoFileDosName, nullptr},
        {nullptr, nullptr}};
    return names;
}

// Configuration.InfoLineContent's default
constexpr const wchar_t* PaneInfoLineDefaultContent =
    L"$(FileName): $(FileSize), $(FileDate), $(FileTime), $(FileAttributes), $(FileDOSName)";

// STR_FILE_DATA_NONE: a value the item has none of
constexpr const wchar_t* PaneInfoNone = L"-";

// The caret's item as the line reads it (a disk listing's: every value valid)
struct PaneInfoItem
{
    bool isDir = false;          // a folder or ".."
    std::wstring name;           // as listed
    std::wstring dosName;        // the 8.3 name; empty when it has none
    std::uint64_t size = 0;
    bool sizeValid = false;      // a folder's computed size (a file's is always valid)
    std::uint64_t lastWrite = 0; // UTC FILETIME ticks
    std::uint32_t attributes = 0;
};

// $(FileSize): a file's size in grouped bytes (never Configuration.SizeFormat); a folder's when
// computed, else "DIR"
inline std::wstring PaneInfoSize(const PaneInfoItem& item, const PaneCellFormats& f)
{
    if (!item.isDir || item.sizeValid)
        return PaneGroupedNumber(item.size, f.thousands);
    return f.dirText;
}

// $(FileDate), $(FileTime) on disk: the local time's short date or long time; "[invalid]" when the
// time cannot be converted; "-" for the ".." synthesized at 1602-01-01
inline std::wstring PaneInfoDate(const PaneInfoItem& item, const PaneCellFormats& f)
{
    SYSTEMTIME st;
    if (!f.toLocal(item.lastWrite, st))
        return f.invalidText;
    if (PaneIsBlankUpDirTime(item.name == L"..", st))
        return PaneInfoNone;
    return f.date(st);
}

inline std::wstring PaneInfoTime(const PaneInfoItem& item, const PaneCellFormats& f)
{
    SYSTEMTIME st;
    if (!f.toLocal(item.lastWrite, st))
        return f.invalidText;
    if (PaneIsBlankUpDirTime(item.name == L"..", st))
        return PaneInfoNone;
    return f.time(st);
}

// $(FileAttributes): R H S A T C E O, "-" when none
inline std::wstring PaneInfoAttributes(std::uint32_t attributes)
{
    const std::wstring text = PaneAttrText(attributes);
    return text.empty() ? std::wstring(PaneInfoNone) : text;
}

// $(FileDOSName): the 8.3 name, else the name
inline std::wstring PaneInfoDosName(const PaneInfoItem& item)
{
    return item.dosName.empty() ? item.name : item.dosName;
}

namespace pane_info_detail
{
struct Context
{
    const PaneInfoItem* item;
    const PaneCellFormats* formats;
    const std::function<std::wstring(const std::wstring&, bool)>* formatName;
};
inline std::wstring Name(void* p)
{
    const Context* c = static_cast<const Context*>(p);
    return *c->formatName ? (*c->formatName)(c->item->name, c->item->isDir) : c->item->name;
}
inline std::wstring Size(void* p)
{
    const Context* c = static_cast<const Context*>(p);
    return PaneInfoSize(*c->item, *c->formats);
}
inline std::wstring Date(void* p)
{
    const Context* c = static_cast<const Context*>(p);
    return PaneInfoDate(*c->item, *c->formats);
}
inline std::wstring Time(void* p)
{
    const Context* c = static_cast<const Context*>(p);
    return PaneInfoTime(*c->item, *c->formats);
}
inline std::wstring Attributes(void* p) { return PaneInfoAttributes(static_cast<const Context*>(p)->item->attributes); }
inline std::wstring DosName(void* p) { return PaneInfoDosName(*static_cast<const Context*>(p)->item); }
} // namespace pane_info_detail

// The line for 'item' from 'content' (the template); 'formatName' is AlterFileNameW with
// Configuration.FileNameFormat (unset: the name as listed); 'placements' the variables' ranges in
// the text (the status line's hot sub-texts). False when the template does not expand.
inline bool PaneInfoLineExpand(const wchar_t* content, const PaneInfoItem& item, const PaneCellFormats& formats,
                               const std::function<std::wstring(const std::wstring& name, bool isDir)>& formatName,
                               std::wstring& text, std::vector<sally::unicode::WideTextRange>* placements = nullptr)
{
    static const sally::unicode::WideVarEntry entries[] = {
        {PaneInfoFileName, pane_info_detail::Name},         {PaneInfoFileSize, pane_info_detail::Size},
        {PaneInfoFileDate, pane_info_detail::Date},         {PaneInfoFileTime, pane_info_detail::Time},
        {PaneInfoFileAttributes, pane_info_detail::Attributes}, {PaneInfoFileDosName, pane_info_detail::DosName},
        {nullptr, nullptr}};
    pane_info_detail::Context context{&item, &formats, &formatName};
    text.clear();
    return sally::unicode::ExpandWideVarString(content, entries, &context, &text, placements);
}
