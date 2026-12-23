// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/PathCompletion.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
class QtDialogHost;

struct QtPathSuggestionOptions
{
    std::wstring baseDirectory;
    bool files = false;
    std::function<bool(const std::wstring& name)> isArchive;
    bool appendSeparator = false;
    bool acceptOnlyWhileShown = false;
    std::vector<Sally::PathCompletion::ArchiveFolderTree> archives;
};

void QtAttachPathSuggestions(QtDialogHost& dialog, std::uint32_t comboId, QtPathSuggestionOptions options);
}
