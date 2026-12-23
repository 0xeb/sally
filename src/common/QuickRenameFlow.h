// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// Renaming a row of a disk panel, toolkit-neutral (CFilesWindow::RenameFileInternal, behind the
// inline editor and the Quick Rename dialog): the typed text checked, turned into the new name, the
// file moved, and what follows a failure - the short (8.3) name tried, a name taken only by another
// item's short name freed for a moment, an existing file overwritten when the user says so. The
// window matters are the caller's (services below): finding the target's names, the overwrite
// dialog, the error box, the other panel letting go of a folder being renamed.
//
// Names follow the platform's rules: a Windows path's (native's: \ / : < > | " and control
// characters refused, the text a mask - "*.bak" changes the extension - then leading spaces and
// trailing spaces and dots trimmed, names compared without case); a POSIX path's (only '/' refused,
// the text taken as typed, names compared exactly).

#include "IFileSystem.h"
#include "PathModel.h"
#include "text/MaskName.h"

#include <cwchar>
#include <functional>
#include <string>

// MakeValidFileNameW: leading spaces and trailing spaces and dots removed (Explorer's rule);
// true when anything was
inline bool FileNameMakeValid(std::wstring& name)
{
    bool changed = false;
    size_t begin = 0;
    while (begin < name.length() && name[begin] <= L' ')
        begin++;
    if (begin > 0)
    {
        name.erase(0, begin);
        changed = true;
    }
    size_t end = name.length();
    while (end > 0 && (name[end - 1] <= L' ' || name[end - 1] == L'.'))
        end--;
    if (end < name.length())
    {
        name.resize(end);
        changed = true;
    }
    return changed;
}

// Whether the typed text can name a file at all (an empty text cannot)
inline bool QuickRenameNameValid(PathFlavor flavor, const std::wstring& typed)
{
    if (typed.empty())
        return false;
    for (wchar_t c : typed)
    {
        if (flavor == PathFlavor::Posix)
        {
            if (c == L'/')
                return false;
        }
        else if (c == L'\\' || c == L'/' || c == L':' || c < 32 || c == L'<' || c == L'>' || c == L'|' || c == L'"')
            return false;
    }
    return true;
}

// The new name from the typed text: through the mask and trimmed (Windows); on POSIX through the mask
// when it has a wildcard ('*' or '?': native's "*.bak" renames report.txt to report.bak; Sally's
// users type masks there), else as typed (no trimming: a trailing dot or space is a POSIX name's own)
inline std::wstring QuickRenameTarget(PathFlavor flavor, const std::wstring& oldName, const std::wstring& typed)
{
    if (flavor == PathFlavor::Posix)
        return typed.find_first_of(L"*?") == std::wstring::npos ? typed : MaskNameOwned(oldName.c_str(), typed.c_str());
    std::wstring finalName = MaskNameOwned(oldName.c_str(), typed.c_str());
    FileNameMakeValid(finalName);
    return finalName;
}

// GetFileOverwriteInfoW: a file's line in the overwrite dialog - its size (grouped), its date and
// time (each empty when its time cannot be read), and its attribute letters after a comma when it
// has any
inline std::wstring FileOverwriteInfoText(const std::wstring& size, const std::wstring& date, const std::wstring& time,
                                          const std::wstring& attributes)
{
    std::wstring text = size + L", " + date + L", " + time;
    if (!attributes.empty())
        text += L", " + attributes;
    return text;
}

// The overwrite dialog's answers (IDYES, IDNO, IDCANCEL); -1 when it could not be shown (a file
// that would not open: the error is reported instead)
enum class QuickRenameOverwrite
{
    Yes,
    No,
    Cancel,
    NotAsked,
};

struct QuickRenameServices
{
    IFileSystem* fs = nullptr;
    // SalFindFirstFileHW on the target: its long and short (8.3) names; false when not found
    std::function<bool(const std::wstring& path, std::wstring& longName, std::wstring& shortName)> findNames;
    // COverwriteDlg (target, then the file renamed onto it), the files opened for their sizes and times
    std::function<QuickRenameOverwrite(const std::wstring& target, const std::wstring& source)> askOverwrite;
    // gPrompter->ShowError(IDS_ERRORRENAMINGFILE, GetErrorText(error))
    std::function<void(DWORD error)> showError;
    // ClearReadOnlyAttr before the target is deleted
    std::function<void(const std::wstring& path)> clearReadOnly;
    // HandsOff: before the move ('off' true) and after it (false); 'path' the item renamed (the
    // other panel showing it or a folder below lets go of its watch meanwhile)
    std::function<void(const std::wstring& path, bool off)> handsOff;
    // the temporary name's counter seed (SalGetTickCount() / 10)
    std::function<unsigned()> tick;
    // two names the same but for case (native: _wcsicmp; a POSIX path's: exactly the same)
    std::function<bool(const std::wstring& a, const std::wstring& b)> sameButCase;
};

struct QuickRenameOutcome
{
    bool tryAgain = true;    // the editor (or dialog) stays with the text typed
    bool mayChange = false;  // the folder may have changed (the change is posted to the panels)
    bool renamed = false;    // the item has its new name ('finalName': the caret goes on it)
    std::wstring finalName;
};

// Where a rename stands: done ('outcome'), or at the overwrite question when the caller asks it
// itself (services.askOverwrite unset: a frontend whose dialogs do not block) - then
// ContinueQuickRename with the answer
struct QuickRenameStep
{
    QuickRenameOutcome outcome;
    bool askOverwrite = false;
    std::wstring target; // the file overwritten
    std::wstring source; // the file renamed onto it
    DWORD error = ERROR_SUCCESS;
    bool ret = false;
};

namespace quick_rename_detail
{
// the overwrite question answered: the target deleted and the move made again (Yes), the editor
// staying (No) or closed with nothing renamed (Cancel); then the error, the other panel back
inline QuickRenameOutcome Answered(QuickRenameStep step, QuickRenameOverwrite answer, const QuickRenameServices& s)
{
    QuickRenameOutcome& out = step.outcome;
    DWORD err = step.error;
    bool ret = step.ret;
    switch (answer)
    {
    case QuickRenameOverwrite::Cancel:
        ret = true; // closed, nothing renamed
        err = ERROR_SUCCESS;
        break;
    case QuickRenameOverwrite::No:
        err = ERROR_SUCCESS; // the editor stays, no message
        break;
    case QuickRenameOverwrite::Yes:
    {
        s.clearReadOnly(step.target);
        const FileResult deleted = s.fs->DeleteFile(step.target.c_str());
        if (!deleted.success)
            err = deleted.errorCode;
        else
        {
            const FileResult moved = s.fs->MoveFile(step.source.c_str(), step.target.c_str());
            err = moved.success ? ERROR_SUCCESS : moved.errorCode;
        }
        if (err == ERROR_SUCCESS)
        {
            ret = true;
            out.renamed = true;
        }
        break;
    }
    case QuickRenameOverwrite::NotAsked:
        break;
    }
    if (err != ERROR_SUCCESS)
        s.showError(err);
    s.handsOff(step.source, false);
    out.tryAgain = !ret;
    return out;
}
} // namespace quick_rename_detail

// RenameFileInternal: 'dir' the panel's folder with its separator, 'name' the row's, 'dosName' its
// short name (empty when none), 'typed' the editor's text. With services.askOverwrite set the
// whole rename (native); without it the step may stop at the question.
inline QuickRenameStep BeginQuickRename(PathFlavor flavor, const std::wstring& dir, const std::wstring& name,
                                        const std::wstring& dosName, const std::wstring& typed,
                                        const QuickRenameServices& s)
{
    QuickRenameStep step;
    QuickRenameOutcome& out = step.outcome;
    if (!QuickRenameNameValid(flavor, typed))
    {
        s.showError(ERROR_INVALID_NAME);
        return step;
    }
    // the mask is not cleaned first: a trailing dot is what makes "*." drop the extension
    const std::wstring finalName = QuickRenameTarget(flavor, name, typed);
    out.finalName = finalName;
    const std::wstring tgtPath = dir + finalName;
    std::wstring path = dir + name;
    if (path == tgtPath) // ArePathsExactlySame: the same name, nothing to do
    {
        out.tryAgain = false;
        return step;
    }
    // a case-only change is a rename of its own, never an overwrite
    const auto& sameButCase = s.sameButCase;

    s.handsOff(path, true);
    out.mayChange = true;
    FileResult moved = s.fs->MoveFile(path.c_str(), tgtPath.c_str());
    DWORD err = moved.success ? ERROR_SUCCESS : moved.errorCode;
    bool moveRet = moved.success;
    if (!moveRet && (err == ERROR_FILE_NOT_FOUND || err == ERROR_INVALID_NAME) && !dosName.empty())
    {
        // the long name failed: from the short one (an item reachable only by it)
        const std::wstring shortPath = dir + dosName;
        moved = s.fs->MoveFile(shortPath.c_str(), tgtPath.c_str());
        moveRet = moved.success;
        if (!moveRet)
            err = moved.errorCode;
    }
    bool done = moveRet;
    if (!moveRet)
    {
        if (!sameButCase(path, tgtPath) && (err == ERROR_FILE_EXISTS || err == ERROR_ALREADY_EXISTS))
        {
            // the target taken only by another item's short name: that item moved to a temporary
            // short name, the rename made, the item given its name back
            std::wstring longName, shortName;
            if (s.findNames(tgtPath, longName, shortName) && sameButCase(finalName, shortName) &&
                !sameButCase(finalName, longName))
            {
                const std::wstring origFullName = dir + longName;
                std::wstring tmpName;
                unsigned num = s.tick() % 0xFFF;
                for (;;)
                {
                    wchar_t suffix[8];
                    std::swprintf(suffix, 8, L"sal%03X", num++);
                    tmpName = dir + suffix;
                    const FileResult tempMove = s.fs->MoveFile(origFullName.c_str(), tmpName.c_str());
                    if (tempMove.success)
                        break;
                    if (tempMove.errorCode != ERROR_FILE_EXISTS && tempMove.errorCode != ERROR_ALREADY_EXISTS)
                    {
                        tmpName.clear();
                        break;
                    }
                }
                if (!tmpName.empty())
                {
                    bool moveDone = s.fs->MoveFile(path.c_str(), tgtPath.c_str()).success;
                    if (!s.fs->MoveFile(tmpName.c_str(), origFullName.c_str()).success && moveDone)
                    {
                        // the system made a file with the long name instead: undone
                        if (s.fs->MoveFile(tgtPath.c_str(), path.c_str()).success)
                            moveDone = false;
                        s.fs->MoveFile(tmpName.c_str(), origFullName.c_str());
                    }
                    done = moveDone;
                }
            }
        }
        if (!done && (err == ERROR_ALREADY_EXISTS || err == ERROR_FILE_EXISTS) && !sameButCase(path, tgtPath))
        {
            // overwrite the file? (only a file onto a file)
            const DWORD inAttr = s.fs->GetFileAttributes(path.c_str());
            const DWORD outAttr = s.fs->GetFileAttributes(tgtPath.c_str());
            if ((inAttr & FILE_ATTRIBUTE_DIRECTORY) == 0 && (outAttr & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                step.target = tgtPath;
                step.source = path;
                step.error = err;
                if (!s.askOverwrite)
                {
                    step.askOverwrite = true; // the caller asks, then ContinueQuickRename
                    return step;
                }
                step.outcome = quick_rename_detail::Answered(step, s.askOverwrite(tgtPath, path), s);
                return step;
            }
        }
        if (!done && err != ERROR_SUCCESS)
            s.showError(err);
    }
    step.ret = done;
    if (done)
        out.renamed = true;
    s.handsOff(path, false);
    out.tryAgain = !done;
    return step;
}

// The rename with the overwrite question answered
inline QuickRenameOutcome ContinueQuickRename(const QuickRenameStep& step, QuickRenameOverwrite answer,
                                              const QuickRenameServices& s)
{
    return quick_rename_detail::Answered(step, answer, s);
}

// The whole rename, the question asked through services.askOverwrite
inline QuickRenameOutcome RunQuickRename(PathFlavor flavor, const std::wstring& dir, const std::wstring& name,
                                         const std::wstring& dosName, const std::wstring& typed,
                                         const QuickRenameServices& s)
{
    return BeginQuickRename(flavor, dir, name, dosName, typed, s).outcome;
}
