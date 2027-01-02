// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "HistoryList.h"
#include "PathFullName.h"
#include "PathModel.h"
#include "SalWinTypes.h"
#include "SmbLocation.h"
#include "texts.rh2"

#include <cstdint>
#include <functional>
#include <string>

constexpr int ChangeDirHistorySize = 20;

constexpr unsigned ChangeDirMenuBrowse = 1;
constexpr unsigned ChangeDirMenuLeft = 3;
constexpr unsigned ChangeDirMenuRight = 4;
constexpr unsigned ChangeDirMenuHotPath = 5;
constexpr unsigned ChangeDirMenuHotPathLast = 34;

inline bool ChangeDirIsFileUrl(const std::wstring& text)
{
    size_t s = 0;
    while (s < text.size() && text[s] <= L' ')
        s++;
    if (text.size() - s < 5 || text[s + 4] != L':')
        return false;
    const wchar_t* file = L"file";
    for (size_t i = 0; i < 4; i++)
        if (static_cast<wchar_t>(std::towlower(text[s + i])) != file[i])
            return false;
    return true;
}

inline bool ChangeDirIsPluginPath(const std::wstring& text, std::wstring* fsName = nullptr)
{
    size_t start = 0;
    while (start < text.size() && text[start] >= 1 && text[start] <= L' ')
        start++;
    size_t name = start;
    while (name < text.size())
    {
        const wchar_t c = static_cast<wchar_t>(std::towlower(text[name]));
        if (!((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9') || c == L'_' || c == L'-' || c == L'+'))
            break;
        name++;
    }
    if (name < text.size() && text[name] == L':' && name - start >= 2)
    {
        if (fsName != nullptr)
            fsName->assign(text, start, name - start);
        return true;
    }
    return false;
}

enum class ChangeDirPrepared
{
    Ok,
    PluginPath,
    InvalidUrl,
    Failed,
    Share,
};

struct ChangeDirTextServices
{
    std::function<bool(const std::wstring& url, std::wstring& path)> pathFromFileUrl;
    std::function<bool(const std::wstring& text, std::wstring& expanded)> expandVariables;
    std::function<bool(const std::wstring& name, std::wstring& value)> posixVariable;
};

inline std::wstring ChangeDirExpandPosix(const std::wstring& text,
                                         const std::function<bool(const std::wstring& name, std::wstring& value)>& variable)
{
    auto nameStart = [](wchar_t c) { return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z') || c == L'_'; };
    auto nameChar = [&nameStart](wchar_t c) { return nameStart(c) || (c >= L'0' && c <= L'9'); };
    std::wstring out;
    size_t i = 0;
    std::wstring value;
    if (!text.empty() && text[0] == L'~' && (text.size() == 1 || text[1] == L'/') && variable(L"HOME", value))
    {
        out = value;
        i = 1;
    }
    while (i < text.size())
    {
        if (text[i] == L'$' && i + 1 < text.size())
        {
            size_t nameAt = i + 1, nameEnd = nameAt;
            bool braced = text[nameAt] == L'{';
            if (braced)
                nameAt++;
            nameEnd = nameAt;
            if (nameEnd < text.size() && nameStart(text[nameEnd]))
                while (nameEnd < text.size() && nameChar(text[nameEnd]))
                    nameEnd++;
            const bool closed = !braced || (nameEnd < text.size() && text[nameEnd] == L'}');
            if (nameEnd > nameAt && closed && variable(text.substr(nameAt, nameEnd - nameAt), value))
            {
                out += value;
                i = nameEnd + (braced ? 1 : 0);
                continue;
            }
        }
        out += text[i++];
    }
    return out;
}

inline ChangeDirPrepared ChangeDirPrepareText(std::wstring& text, const ChangeDirTextServices& services, SmbLocation* share = nullptr)
{
    if (share == nullptr)
    {
        const SmbParse parsed = SmbUrlToUnc(text);
        if (parsed != SmbParse::NotSmb)
            return parsed == SmbParse::Ok ? ChangeDirPrepared::Ok : ChangeDirPrepared::InvalidUrl;
    }
    else
    {
        std::wstring name = text;
        while (!name.empty() && name.back() <= L' ')
            name.pop_back();
        size_t from = 0;
        while (from < name.size() && name[from] <= L' ')
            from++;
        name.erase(0, from);
        if (name.size() >= 2 && name.front() == L'"' && name.back() == L'"')
            name = name.substr(1, name.size() - 2);
        if (SmbIsUrl(name))
            name = SmbTrimUrl(name);
        SmbParse parsed = SmbParseUrl(name, *share);
        if (parsed == SmbParse::NotSmb && SmbIsUnc(name))
        {
            std::wstring expanded;
            if (services.expandVariables && services.expandVariables(name, expanded))
                name = expanded.c_str();
            parsed = SmbParseUnc(name, *share);
        }
        if (parsed != SmbParse::NotSmb)
        {
            text = SmbWithoutPassword(name);
            return parsed == SmbParse::Ok ? ChangeDirPrepared::Share : ChangeDirPrepared::InvalidUrl;
        }
        text = SmbWithoutPassword(text);
    }
    if (!ChangeDirIsFileUrl(text) && ChangeDirIsPluginPath(text))
        return ChangeDirPrepared::PluginPath;
    size_t start = 0, end = text.size();
    while (start < end && text[start] <= L' ')
        start++;
    while (end > start && text[end - 1] <= L' ')
        end--;
    text = text.substr(start, end - start);
    if (text.size() >= 2 && text.front() == L'"' && text.back() == L'"')
        text = text.substr(1, text.size() - 2);
    if (ChangeDirIsFileUrl(text))
    {
        std::wstring local;
        if (!services.pathFromFileUrl || !services.pathFromFileUrl(text, local))
            return ChangeDirPrepared::InvalidUrl;
        text.swap(local);
    }
    else if (ChangeDirIsPluginPath(text))
        return ChangeDirPrepared::PluginPath;
    if (services.expandVariables)
    {
        std::wstring expanded;
        if (!services.expandVariables(text, expanded))
            return ChangeDirPrepared::Failed;
        text = expanded.c_str();
    }
    if (services.posixVariable)
        text = ChangeDirExpandPosix(text, services.posixVariable);
    return ChangeDirPrepared::Ok;
}

struct ChangeDirLookup
{
    bool found = false;
    std::uint32_t attributes = 0;
    std::wstring name;
    std::uint32_t error = 0;
};

struct ChangeDirDisk
{
    std::function<ChangeDirLookup(const std::wstring& path)> find;
    std::function<bool(const std::wstring& folder)> listable;
    std::function<std::uint32_t(const std::wstring& path)> attributes;
    std::function<std::wstring(wchar_t)> defaultDirForDrive;
    std::function<bool(const std::wstring& file)> isArchive;
};

enum class ChangeDirOutcome
{
    Nothing,
    Folder,
    FileFocused,
    Archive,
    Error,
};

struct ChangeDirTarget
{
    ChangeDirOutcome outcome = ChangeDirOutcome::Nothing;
    std::wstring path;
    std::wstring focusName;
    std::wstring archivePath;
    int textId = 0;
    std::uint32_t error = 0;
};

namespace change_dir_detail
{
inline bool NotFound(std::uint32_t error)
{
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND || error == ERROR_BAD_PATHNAME ||
           error == ERROR_INVALID_NAME;
}

inline size_t AppendNext(PathFlavor flavor, const std::wstring& path, size_t& end, std::wstring& copy)
{
    size_t next = end + 1;
    while (next < path.size() && !IsPathSeparator(flavor, path[next]))
        next++;
    const size_t at = copy.size();
    copy += PathSeparator(flavor);
    copy.append(path, end + 1, next - end - 1);
    end = next;
    return at;
}
}

inline void ChangeDirFixSeparators(PathFlavor flavor, std::wstring& path)
{
    const wchar_t sep = PathSeparator(flavor);
    size_t write = 0;
    for (wchar_t ch : path)
    {
        if (IsPathSeparator(flavor, ch))
            ch = sep;
        if (ch == sep && write > (flavor == PathFlavor::Windows ? 1u : 0u) && path[write - 1] == sep)
            continue;
        path[write++] = ch;
    }
    path.resize(write);
}

inline ChangeDirTarget ChangeDirResolve(PathFlavor flavor, std::wstring path, const std::wstring& currentPath,
                                        const ChangeDirDisk& disk)
{
    using namespace change_dir_detail;
    ChangeDirTarget target;
    ChangeDirFixSeparators(flavor, path);
    const std::function<std::wstring(wchar_t)> noDrive = [](wchar_t) { return std::wstring(); };
    const int err = PathFullName(flavor, path, currentPath.empty() ? nullptr : currentPath.c_str(), nullptr, nullptr,
                                 false, disk.defaultDirForDrive ? disk.defaultDirForDrive : noDrive);
    if (err == IDS_EMPTYNAMENOTALLOWED)
        return target;
    if (err != 0)
    {
        target.outcome = ChangeDirOutcome::Error;
        target.path = path;
        target.textId = err;
        return target;
    }
    if (flavor == PathFlavor::Windows && path.size() > 1 && path[1] == L':')
        path[0] = static_cast<wchar_t>(std::towupper(path[0]));
    const size_t rootLength = PathRootLength(flavor, path);
    if (rootLength == 0 || rootLength > path.size())
    {
        target.outcome = ChangeDirOutcome::Error;
        target.path = path;
        target.textId = IDS_PATHISINVALID;
        return target;
    }
    if (disk.listable && !disk.listable(path.substr(0, rootLength)))
    {
        target.outcome = ChangeDirOutcome::Error;
        target.path = path;
        target.textId = IDS_PATHNOTFOUND;
        return target;
    }
    target.outcome = ChangeDirOutcome::Folder;
    if (rootLength == path.size() || (rootLength + 1 == path.size() && IsPathSeparator(flavor, path.back())))
    {
        target.path = path;
        return target;
    }
    size_t end = rootLength - 1;
    std::wstring copy = path.substr(0, end);
    if (!IsPathSeparator(flavor, path[end]))
    {
        end = rootLength;
        copy = path.substr(0, rootLength);
    }
    while (end < path.size())
    {
        size_t writeStart = AppendNext(flavor, path, end, copy);
        bool spaceOrDot = false;
        std::uint32_t copyAttributes = 0;
        if (flavor == PathFlavor::Windows && !copy.empty() && (copy.back() <= L' ' || copy.back() == L'.') && disk.attributes)
        {
            copyAttributes = disk.attributes(copy);
            spaceOrDot = copyAttributes != INVALID_FILE_ATTRIBUTES;
        }
        ChangeDirLookup found;
        std::uint32_t error = 0;
        if (!spaceOrDot)
        {
            found = disk.find(copy);
            if (!found.found)
            {
                error = found.error;
                if (!NotFound(error))
                {
                    const std::uint32_t firstError = error;
                    const size_t firstCopyEnd = copy.size();
                    while (end < path.size())
                    {
                        writeStart = AppendNext(flavor, path, end, copy);
                        found = disk.find(copy);
                        if (found.found)
                            break;
                        error = found.error;
                        if (NotFound(error))
                            break;
                    }
                    if (end == path.size() && !found.found && disk.listable && disk.listable(copy))
                    {
                        target.path = copy;
                        return target;
                    }
                    if (!found.found)
                    {
                        error = firstError;
                        copy.resize(firstCopyEnd);
                    }
                }
            }
        }
        if (found.found || spaceOrDot)
        {
            if (found.found)
            {
                copy.resize(writeStart + 1);
                copy += found.name;
                copyAttributes = found.attributes;
            }
            if ((copyAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0 && disk.isArchive && disk.isArchive(copy))
            {
                target.outcome = ChangeDirOutcome::Archive;
                target.path = copy;
                target.archivePath = end < path.size() ? path.substr(end + 1) : std::wstring();
                return target;
            }
            if ((copyAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                if (end == path.size())
                {
                    target.outcome = ChangeDirOutcome::FileFocused;
                    target.path = copy.substr(0, writeStart);
                    if (target.path.size() < PathRootLength(flavor, copy))
                        target.path = copy.substr(0, PathRootLength(flavor, copy));
                    target.focusName = copy.substr(writeStart + 1);
                    return target;
                }
                target.outcome = ChangeDirOutcome::Error;
                target.path = copy;
                target.textId = IDS_NOTARCHIVEPATH;
                return target;
            }
        }
        else
        {
            target.outcome = ChangeDirOutcome::Error;
            target.path = copy;
            if (NotFound(error) && error != ERROR_INVALID_NAME)
                target.textId = IDS_PATHNOTFOUND;
            else
                target.error = error;
            return target;
        }
    }
    target.path = copy;
    return target;
}

inline void ChangeDirRemember(std::vector<std::wstring>& history, const std::wstring& text,
                              const std::function<bool(const std::wstring&, const std::wstring&)>& equalNoCase)
{
    HistoryAddToFront(history, ChangeDirHistorySize, text, equalNoCase);
}
