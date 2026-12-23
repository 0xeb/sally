// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include <windows.h>
#include <shlobj.h>

namespace sally::clipboard
{
struct HDropSelection
{
    std::wstring SourcePath;
    std::vector<std::wstring> Names;
};

bool TryDecodeClipboardStringList(const void* data, std::size_t dataSize, bool wide,
                                  std::vector<std::wstring>& strings) noexcept;

bool TryDecodeHDropPaths(const DROPFILES* data, std::size_t dataSize,
                         std::vector<std::wstring>& paths) noexcept;

bool TryParseHDropSelection(const DROPFILES* data, std::size_t dataSize,
                            HDropSelection& selection) noexcept;

bool TryGetSingleHDropPath(const DROPFILES* data, std::size_t dataSize,
                           std::wstring& path) noexcept;
}
