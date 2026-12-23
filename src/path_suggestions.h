// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>

#include <optional>
#include <string>

#include "common/PathCompletion.h"

struct PathSuggestionOptions
{
    Sally::PathCompletion::CandidateKinds Kinds = Sally::PathCompletion::CandidateKinds::Folders;
    bool AppendFolderSeparator = false;
    bool AcceptOnlyWhileVisible = false;
    std::optional<std::wstring> BaseDirectory;
    bool ArchiveFolders = false;
};

void AttachPathSuggestions(HWND dialog, int controlId, const PathSuggestionOptions& options);

void AttachPathSuggestions(HWND dialog, int controlId, bool appendSeparator = false);

inline PathSuggestionOptions PackTargetSuggestions()
{
    PathSuggestionOptions options;
    options.AppendFolderSeparator = true;
    options.AcceptOnlyWhileVisible = true;
    return options;
}
