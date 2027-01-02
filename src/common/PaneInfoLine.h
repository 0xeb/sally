// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneColumnText.h"
#include "unicode/WideVariableExpansion.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

constexpr const wchar_t* PaneInfoFileName = L"FileName";
constexpr const wchar_t* PaneInfoFileSize = L"FileSize";
constexpr const wchar_t* PaneInfoFileDate = L"FileDate";
constexpr const wchar_t* PaneInfoFileTime = L"FileTime";
constexpr const wchar_t* PaneInfoFileAttributes = L"FileAttributes";
constexpr const wchar_t* PaneInfoFileDosName = L"FileDOSName";

inline const sally::unicode::WideVarEntry* PaneInfoLineNames()
{
    static const sally::unicode::WideVarEntry names[] = {
        {PaneInfoFileName, nullptr}, {PaneInfoFileSize, nullptr},       {PaneInfoFileDate, nullptr},
        {PaneInfoFileTime, nullptr}, {PaneInfoFileAttributes, nullptr}, {PaneInfoFileDosName, nullptr},
        {nullptr, nullptr}};
    return names;
}

constexpr const wchar_t* PaneInfoLineDefaultContent =
    L"$(FileName): $(FileSize), $(FileDate), $(FileTime), $(FileAttributes), $(FileDOSName)";

constexpr const wchar_t* PaneInfoNone = L"-";

struct PaneInfoItem
{
    bool isDir = false;
    std::wstring name;
    std::wstring dosName;
    std::uint64_t size = 0;
    bool sizeValid = false;
    std::uint64_t lastWrite = 0;
    std::uint32_t attributes = 0;
};

inline std::wstring PaneInfoSize(const PaneInfoItem& item, const PaneCellFormats& f)
{
    if (!item.isDir || item.sizeValid)
        return PaneGroupedNumber(item.size, f.thousands);
    return f.dirText;
}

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

inline std::wstring PaneInfoAttributes(std::uint32_t attributes)
{
    const std::wstring text = PaneAttrText(attributes);
    return text.empty() ? std::wstring(PaneInfoNone) : text;
}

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
}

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
