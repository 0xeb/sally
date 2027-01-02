// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IFileSystem.h"
#include "PathModel.h"

#include <string>

inline int PaneDeleteRecycleMode(bool driveHasRecycleBin, int configuredUseRecycleBin, bool invertRecycleBin,
                                 bool bypassRecycleForEntry)
{
    int recycle = 0;
    if (driveHasRecycleBin)
    {
        if (invertRecycleBin)
            recycle = configuredUseRecycleBin == 0 ? 1 : 0;
        else
            recycle = configuredUseRecycleBin;
    }
    if (bypassRecycleForEntry)
        recycle = 0;
    return recycle;
}

inline std::wstring PaneFormatOne(const std::wstring& format, const std::wstring& value)
{
    std::wstring out;
    bool inserted = false;
    for (size_t i = 0; i < format.size(); i++)
    {
        if (format[i] == L'%' && i + 1 < format.size())
        {
            if (format[i + 1] == L'%')
            {
                out += L'%';
                i++;
                continue;
            }
            if (format[i + 1] == L's' && !inserted)
            {
                out += value;
                inserted = true;
                i++;
                continue;
            }
        }
        out += format[i];
    }
    return out;
}

inline std::wstring PaneDeleteQuestion(const std::wstring& confirmFormat, const std::wstring& what, const std::wstring& name)
{
    const std::wstring subject = PaneFormatOne(confirmFormat, what);
    return name.empty() && what.find(L"%s") == std::wstring::npos ? subject : PaneFormatOne(subject, name);
}

inline bool PaneDeleteTree(PathFlavor flavor, IFileSystem& fs, const std::wstring& path, std::wstring& failedPath,
                           DWORD& error)
{
    const DWORD attributes = fs.GetFileAttributes(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES)
    {
        failedPath = path;
        error = SalGetLastError();
        return false;
    }
    const bool directory = (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    const bool link = (attributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
    if (directory && !link)
    {
        WIN32_FIND_DATAW data;
        const std::wstring pattern = PathJoin(flavor, path, L"*");
        HANDLE find = fs.FindFirstFile(pattern.c_str(), &data);
        if (find != INVALID_HANDLE_VALUE)
        {
            bool ok = true;
            do
            {
                const std::wstring name = data.cFileName;
                if (name == L"." || name == L"..")
                    continue;
                if (!PaneDeleteTree(flavor, fs, PathJoin(flavor, path, name), failedPath, error))
                {
                    ok = false;
                    break;
                }
            } while (fs.FindNextFile(find, &data));
            fs.CloseFind(find);
            if (!ok)
                return false;
        }
    }
    const bool asDirectory = directory && (!link || flavor == PathFlavor::Windows);
    const FileResult result = asDirectory ? fs.RemoveDirectory(path.c_str()) : fs.DeleteFile(path.c_str());
    if (!result.success)
    {
        failedPath = path;
        error = result.errorCode;
        return false;
    }
    return true;
}
