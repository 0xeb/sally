// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "IFileSystem.h"
#include "PathModel.h"
#include "text/MaskName.h"

#include <cwchar>
#include <functional>
#include <string>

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

inline std::wstring QuickRenameTarget(PathFlavor flavor, const std::wstring& oldName, const std::wstring& typed)
{
    if (flavor == PathFlavor::Posix)
        return typed.find_first_of(L"*?") == std::wstring::npos ? typed : MaskNameOwned(oldName.c_str(), typed.c_str());
    std::wstring finalName = MaskNameOwned(oldName.c_str(), typed.c_str());
    FileNameMakeValid(finalName);
    return finalName;
}

inline std::wstring FileOverwriteInfoText(const std::wstring& size, const std::wstring& date, const std::wstring& time,
                                          const std::wstring& attributes)
{
    std::wstring text = size + L", " + date + L", " + time;
    if (!attributes.empty())
        text += L", " + attributes;
    return text;
}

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
    std::function<bool(const std::wstring& path, std::wstring& longName, std::wstring& shortName)> findNames;
    std::function<QuickRenameOverwrite(const std::wstring& target, const std::wstring& source)> askOverwrite;
    std::function<void(DWORD error)> showError;
    std::function<void(const std::wstring& path)> clearReadOnly;
    std::function<void(const std::wstring& path, bool off)> handsOff;
    std::function<unsigned()> tick;
    std::function<bool(const std::wstring& a, const std::wstring& b)> sameButCase;
};

struct QuickRenameOutcome
{
    bool tryAgain = true;
    bool mayChange = false;
    bool renamed = false;
    std::wstring finalName;
};

struct QuickRenameStep
{
    QuickRenameOutcome outcome;
    bool askOverwrite = false;
    std::wstring target;
    std::wstring source;
    DWORD error = ERROR_SUCCESS;
    bool ret = false;
};

namespace quick_rename_detail
{
inline QuickRenameOutcome Answered(QuickRenameStep step, QuickRenameOverwrite answer, const QuickRenameServices& s)
{
    QuickRenameOutcome& out = step.outcome;
    DWORD err = step.error;
    bool ret = step.ret;
    switch (answer)
    {
    case QuickRenameOverwrite::Cancel:
        ret = true;
        err = ERROR_SUCCESS;
        break;
    case QuickRenameOverwrite::No:
        err = ERROR_SUCCESS;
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
}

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
    const std::wstring finalName = QuickRenameTarget(flavor, name, typed);
    out.finalName = finalName;
    const std::wstring tgtPath = dir + finalName;
    std::wstring path = dir + name;
    if (path == tgtPath)
    {
        out.tryAgain = false;
        return step;
    }
    const auto& sameButCase = s.sameButCase;

    s.handsOff(path, true);
    out.mayChange = true;
    FileResult moved = s.fs->MoveFile(path.c_str(), tgtPath.c_str());
    DWORD err = moved.success ? ERROR_SUCCESS : moved.errorCode;
    bool moveRet = moved.success;
    if (!moveRet && (err == ERROR_FILE_NOT_FOUND || err == ERROR_INVALID_NAME) && !dosName.empty())
    {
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
            const DWORD inAttr = s.fs->GetFileAttributes(path.c_str());
            const DWORD outAttr = s.fs->GetFileAttributes(tgtPath.c_str());
            if ((inAttr & FILE_ATTRIBUTE_DIRECTORY) == 0 && (outAttr & FILE_ATTRIBUTE_DIRECTORY) == 0)
            {
                step.target = tgtPath;
                step.source = path;
                step.error = err;
                if (!s.askOverwrite)
                {
                    step.askOverwrite = true;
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

inline QuickRenameOutcome ContinueQuickRename(const QuickRenameStep& step, QuickRenameOverwrite answer,
                                              const QuickRenameServices& s)
{
    return quick_rename_detail::Answered(step, answer, s);
}

inline QuickRenameOutcome RunQuickRename(PathFlavor flavor, const std::wstring& dir, const std::wstring& name,
                                         const std::wstring& dosName, const std::wstring& typed,
                                         const QuickRenameServices& s)
{
    return BeginQuickRename(flavor, dir, name, dosName, typed, s).outcome;
}
