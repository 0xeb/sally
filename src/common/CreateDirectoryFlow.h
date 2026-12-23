// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <windows.h>

#include "NewDirectory.h"

class IFileSystem;

namespace sally::filesystem
{
using CreateDirectoryPlan = ::NewDirectoryPlan;
using CreateDirectoryFailure = ::NewDirectoryFailure;

void NormalizeManualCreateInputW(std::wstring& inputPath);
bool PrepareCreateDirectoryTargetW(const std::wstring& inputPath,
                                   const wchar_t* currentDir,
                                   CreateDirectoryPlan& plan,
                                   CreateDirectoryFailure* failure = nullptr);
bool DirectoryExistsW(const std::wstring& path);
bool IsManualCreateLeafInvalidW(const std::wstring& path);
bool EnsureDirectoryTreeExistsW(const std::wstring& dirPath,
                                bool manualCreate,
                                std::wstring* firstCreatedDir = nullptr,
                                CreateDirectoryFailure* failure = nullptr);
}

BOOL SalCreateDirectoryExW(const wchar_t* name, DWORD* err);
