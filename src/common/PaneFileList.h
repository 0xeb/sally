// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Make File List's text, toolkit-neutral: native's MakeFileListExpArrayW (execute.cpp) over a panel's
// items and CFilesWindow::MakeFileList's two passes (files_window_copy_move.cpp: the ":max" widths
// measured first, then the Line expanded once per item, in the panel's order). The variables are
// matched without case; a missing environment variable expands to nothing.

#include "PathDisplayUtils.h"
#include "PathModel.h"
#include "unicode/WideVariableExpansion.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

// The Line's default and the history's size (FILELIST_HISTORY_SIZE)
inline const wchar_t* PaneFileListDefaultLine() { return L"$(FileName)$(CRLF)"; }
constexpr int PaneFileListHistorySize = 15;

// What Make File List keeps (File List History W, Make File List Destination, Name, Append)
struct PaneFileListKept
{
    std::vector<std::wstring> history{PaneFileListDefaultLine()}; // the first is the current Line
    int destination = 0; // 0 clipboard, 1 the internal viewer, 2 a file
    std::wstring fileName;
    bool append = false;
};

// One listed item (a CFileData as the expansion reads it)
struct PaneFileListItem
{
    std::wstring name;
    bool dir = false;
    std::uint64_t size = 0;
    bool sizeValid = false; // a folder's size calculated
    std::uint64_t lastWrite = 0; // FILETIME ticks, UTC
    std::uint32_t attributes = 0;
    std::wstring dosName; // empty: none (the name itself)
};

struct PaneFileListContext
{
    PathFlavor flavor = PathFlavor::Windows;
    std::wstring panelPath; // GetPathW
    std::wstring dosPanelPath; // GetShortPathW of it (empty: the same)
    int fileNameFormat = 4;  // Configuration.FileNameFormat
    std::wstring dirText;     // IDS_DIRCOLUMN
    std::wstring invalidText; // IDS_INVALID_DATEORTIME
    std::function<bool(std::uint64_t, SYSTEMTIME&)> toLocal; // FileTimeToLocalFileTime + FileTimeToSystemTime
    std::function<std::wstring(const SYSTEMTIME&)> date, time; // the user's short date and time
};

namespace pane_file_list_detail
{
inline std::wstring Root(const PaneFileListContext& c, const std::wstring& path)
{
    return path.substr(0, PathRootLength(c.flavor, path));
}

// MFLFileDataPathW: the path after its root's last separator, with a trailing separator
inline std::wstring PathPart(const PaneFileListContext& c, const std::wstring& path)
{
    std::size_t rootLength = PathRootLength(c.flavor, path);
    if (rootLength > 0 && IsPathSeparator(c.flavor, path[rootLength - 1]))
        rootLength--;
    std::wstring result = path.size() >= rootLength ? path.substr(rootLength) : std::wstring();
    if (result.empty() || !IsPathSeparator(c.flavor, result.back()))
        result += PathSeparator(c.flavor);
    return result;
}

inline std::size_t ExtensionOffset(const PaneFileListItem& item)
{
    return sally::unicode::ExtensionOffsetAfterDotW(item.name, item.dir);
}

// The variable's value; false: no such variable
inline bool Value(const std::wstring& name, const PaneFileListItem& item, const PaneFileListContext& c, std::wstring& value)
{
    auto is = [&name](const wchar_t* v) { return sally::unicode::SegmentEqualsNoCase(name.c_str(), static_cast<int>(name.size()), v); };
    auto formatted = [&]() { return AlterFileNameW(item.name.c_str(), c.fileNameFormat, 0, item.dir); };
    auto local = [&](SYSTEMTIME& st) { return c.toLocal && c.toLocal(item.lastWrite, st); };
    if (is(L"FileName"))
        value = formatted();
    else if (is(L"FileNamePart"))
        value = sally::unicode::FileNamePartFromExtensionOffsetW(formatted(), ExtensionOffset(item));
    else if (is(L"FileExtension"))
        value = sally::unicode::FileExtensionFromExtensionOffsetW(formatted(), ExtensionOffset(item));
    else if (is(L"FileSize")) // FileDataExpFileSizeNoSpacesW
        value = !item.dir || item.sizeValid ? std::to_wstring(item.size) : c.dirText;
    else if (is(L"FileDate"))
    {
        SYSTEMTIME st{};
        value = local(st) && c.date ? c.date(st) : c.invalidText;
    }
    else if (is(L"FileTime"))
    {
        SYSTEMTIME st{};
        value = local(st) && c.time ? c.time(st) : c.invalidText;
    }
    else if (is(L"FileAttributes"))
    {
        value.clear();
        const std::pair<std::uint32_t, wchar_t> letters[] = {{0x0001, L'R'}, {0x0002, L'H'}, {0x0004, L'S'}, {0x0020, L'A'},
                                                            {0x0100, L'T'}, {0x0800, L'C'}, {0x4000, L'E'}, {0x1000, L'O'}};
        for (const auto& [bit, letter] : letters)
            if (item.attributes & bit)
                value += letter;
        if (value.empty())
            value = L"-";
    }
    else if (is(L"FileDOSName"))
        value = item.dosName.empty() ? item.name : item.dosName;
    else if (is(L"Drive"))
    {
        value = Root(c, c.panelPath);
        if (!value.empty() && IsPathSeparator(c.flavor, value.back()))
            value.pop_back();
    }
    else if (is(L"Path"))
        value = PathPart(c, c.panelPath);
    else if (is(L"DOSPath"))
        value = PathPart(c, c.dosPanelPath.empty() ? c.panelPath : c.dosPanelPath);
    else if (is(L"LF"))
        value = L"\n";
    else if (is(L"CR"))
        value = L"\r";
    else if (is(L"CRLF"))
        value = L"\r\n";
    else if (is(L"TAB"))
        value = L"\t";
    else
        return false;
    return true;
}

// ExpandMakeFileListW: one item (validateOnly: ValidateMakeFileList, no item)
inline bool Expand(const std::wstring& line, const PaneFileListItem* item, const PaneFileListContext& c, std::wstring* out,
                   bool detectMax, int* maxWidths, int maxCount, sally::unicode::WideVarError* error)
{
    using namespace sally::unicode;
    const auto resolve = [&](const wchar_t* name, int nameLength, bool execute, int requestedWidth, std::wstring& value,
                             int& measurementWidth) {
        const std::wstring n(name, static_cast<std::size_t>(nameLength > 0 ? nameLength : 0));
        PaneFileListItem none;
        std::wstring v;
        if (!Value(n, item != nullptr ? *item : none, c, v))
            return WideVarResolveResult::NotFound;
        if (!execute)
            return WideVarResolveResult::Found;
        value = v;
        measurementWidth = static_cast<int>(value.size());
        if (requestedWidth > 0)
        {
            if (value.size() > static_cast<std::size_t>(requestedWidth))
                value.resize(static_cast<std::size_t>(requestedWidth));
            else
                value.append(static_cast<std::size_t>(requestedWidth) - value.size(), L' ');
        }
        return WideVarResolveResult::Found;
    };
    const auto ignoreEnvironment = [](const WideVarError&) { return true; };
    return ExpandWideVarStringCore(line.c_str(), item == nullptr, resolve, out, nullptr, detectMax, maxWidths, maxCount,
                                   (std::numeric_limits<std::size_t>::max)(), error, ignoreEnvironment);
}
}

// ValidateMakeFileList: the Line's syntax ('error' the kind and the faulty part)
inline bool PaneFileListValidate(const std::wstring& line, sally::unicode::WideVarError& error)
{
    return pane_file_list_detail::Expand(line, nullptr, PaneFileListContext(), nullptr, false, nullptr, 0, &error);
}

// CFilesWindow::MakeFileList's text: the ":max" widths measured over every item (at most 100), then
// the Line once per item, in order
inline bool PaneFileListText(const std::wstring& line, const std::vector<PaneFileListItem>& items, const PaneFileListContext& c,
                             std::wstring& text, sally::unicode::WideVarError& error)
{
    int maxWidths[100] = {};
    for (const PaneFileListItem& item : items)
        if (!pane_file_list_detail::Expand(line, &item, c, nullptr, true, maxWidths, 100, &error))
            return false;
    text.clear();
    for (const PaneFileListItem& item : items)
    {
        std::wstring one;
        if (!pane_file_list_detail::Expand(line, &item, c, &one, false, maxWidths, 100, &error))
            return false;
        text += one;
    }
    return true;
}
