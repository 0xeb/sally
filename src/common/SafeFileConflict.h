// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// What CSalamanderSafeFileAbstract::SafeFileCreate does about a target that is already there (safefile.cpp), without
// its windows: which question is asked, what the plugin's silent mask and the confirmation settings answer by
// themselves, and what an answer means. The questions come back through 'Ask'; the plugin SDK's DIALOG_*, BUTTONS_*
// and SILENT_* values are the caller's (include spl_gen.h and spl_file.h first).

namespace sally::safe_file
{
struct ExistingTarget
{
    DWORD Attributes = 0;
    bool WantsFolder = false;            // isDir
    bool AllowSkip = false;
    bool HasSource = false;              // the source's name given: the settings below count
    bool ConfirmOverwrite = true;        // Configuration.CnfrmFileOver
    bool ConfirmHiddenOverwrite = true;  // Configuration.CnfrmSHFileOver
};

enum class ExistingQuestion
{
    FolderInTheWay,  // a file is wanted (Retry, Skip, Skip All, Cancel; without Skip: Retry, Cancel)
    FileInTheWay,    // a folder is wanted (the same buttons)
    Overwrite,       // Yes, All, Skip, Skip All, Cancel; without Skip: Yes, No, Cancel
    OverwriteHidden, // the same; without Skip: Yes, All, Cancel
};

enum class ExistingOutcome
{
    UseFolder, // the folder is there, as wanted
    Overwrite, // the file may go; 'clearAttributes' first when it is hidden, system or read-only
    LookAgain, // Retry: the target may have changed
    Skipped,
    Refused,   // Cancel, No, or the question could not be shown
};

// 'ask(question, buttons)' returns a DIALOG_* value
template <class Ask>
ExistingOutcome ResolveExistingTarget(const ExistingTarget& target, DWORD* silentMask, bool& clearAttributes, Ask ask)
{
    clearAttributes = false;
    const auto silent = [silentMask](DWORD flag) { return silentMask != nullptr && (*silentMask & flag) != 0; };
    const auto remember = [silentMask](DWORD flag) {
        if (silentMask != nullptr)
            *silentMask |= flag;
    };
    const bool folder = (target.Attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    if (folder && target.WantsFolder)
        return ExistingOutcome::UseFolder;
    if (folder || target.WantsFolder)
    {
        const DWORD skipFlag = folder ? SILENT_SKIP_FILE_NAMEUSED : SILENT_SKIP_DIR_NAMEUSED;
        const int answer = silent(skipFlag) && target.AllowSkip
                               ? DIALOG_SKIP
                               : ask(folder ? ExistingQuestion::FolderInTheWay : ExistingQuestion::FileInTheWay,
                                     target.AllowSkip ? BUTTONS_RETRYSKIPCANCEL : BUTTONS_RETRYCANCEL);
        if (answer == DIALOG_SKIPALL)
            remember(skipFlag);
        if (answer == DIALOG_SKIP || answer == DIALOG_SKIPALL)
            return ExistingOutcome::Skipped;
        return answer == DIALOG_CANCEL || answer == DIALOG_FAIL ? ExistingOutcome::Refused : ExistingOutcome::LookAgain;
    }

    int answer;
    if ((target.HasSource && !target.ConfirmOverwrite) || silent(SILENT_OVERWRITE_FILE_EXIST))
        answer = DIALOG_YES;
    else if (silent(SILENT_SKIP_FILE_EXIST) && target.AllowSkip)
        answer = DIALOG_SKIP;
    else
        answer = ask(ExistingQuestion::Overwrite, target.AllowSkip ? BUTTONS_YESALLSKIPCANCEL : BUTTONS_YESNOCANCEL);
    if (answer == DIALOG_SKIPALL)
        remember(SILENT_SKIP_FILE_EXIST);
    if (answer == DIALOG_SKIP || answer == DIALOG_SKIPALL)
        return ExistingOutcome::Skipped;
    if (answer == DIALOG_ALL)
        remember(SILENT_OVERWRITE_FILE_EXIST);
    else if (answer != DIALOG_YES)
        return ExistingOutcome::Refused;

    constexpr DWORD hiddenOrSystem = FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM;
    if ((target.Attributes & (hiddenOrSystem | FILE_ATTRIBUTE_READONLY)) == 0)
        return ExistingOutcome::Overwrite;
    if (!target.HasSource || !target.ConfirmHiddenOverwrite || silent(SILENT_OVERWRITE_FILE_SYSHID) ||
        (target.Attributes & hiddenOrSystem) == 0)
        answer = DIALOG_YES;
    else if (silent(SILENT_SKIP_FILE_SYSHID) && target.AllowSkip)
        answer = DIALOG_SKIP;
    else
        answer = ask(ExistingQuestion::OverwriteHidden, target.AllowSkip ? BUTTONS_YESALLSKIPCANCEL : BUTTONS_YESALLCANCEL);
    if (answer == DIALOG_SKIPALL)
        remember(SILENT_SKIP_FILE_SYSHID);
    if (answer == DIALOG_SKIP || answer == DIALOG_SKIPALL)
        return ExistingOutcome::Skipped;
    if (answer == DIALOG_ALL)
        remember(SILENT_OVERWRITE_FILE_SYSHID);
    else if (answer != DIALOG_YES)
        return ExistingOutcome::Refused;
    clearAttributes = true;
    return ExistingOutcome::Overwrite;
}
} // namespace sally::safe_file
