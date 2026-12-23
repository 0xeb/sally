// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Deleting a panel's items, toolkit-neutral (CFilesWindow::FilesAction's atDelete, shared with the Qt
// panes): whether the items go to the Recycle Bin (the desktop's trash) or are deleted for good, the
// question native asks before deleting for good, and the deletion of a tree.

#include "IFileSystem.h"
#include "PathModel.h"

#include <string>

// ComputeDeleteRecycleMode: 0 deleted for good (with Sally's question), 1 the Recycle Bin (the shell
// asks, or not, as the system is set), 2 the Recycle Bin for the names matching the recycle masks.
// Only a drive with a Recycle Bin uses it (a fixed one; the desktop's trash's own file system on
// POSIX); Shift inverts the configured choice; an entry the Recycle Bin cannot take is deleted for good.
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

// FormatStrW of a template with one "%s" (the rest as written; "%%" one '%')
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

// The question before deleting for good (IDS_CONFIRM_DELETE's "Are you sure you want to delete %s?"):
// one item named ('what' IDS_QUESTION_FILE / IDS_QUESTION_DIRECTORY with its "%s", 'name' the item's
// name as shown), or several counted ('what' the plural count text, 'name' empty)
inline std::wstring PaneDeleteQuestion(const std::wstring& confirmFormat, const std::wstring& what, const std::wstring& name)
{
    const std::wstring subject = PaneFormatOne(confirmFormat, what);
    return name.empty() && what.find(L"%s") == std::wstring::npos ? subject : PaneFormatOne(subject, name);
}

// The tree at 'path' deleted for good, its contents first: a folder emptied, then removed; a link (a
// reparse point: a junction, a symbolic link) removed itself, never followed. Stops at the first
// failure: false with the path that failed and its error.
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
    // a folder (Windows: a junction or a folder's symbolic link too) goes with RemoveDirectory; a file
    // and, on POSIX, any symbolic link with DeleteFile (unlink)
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
