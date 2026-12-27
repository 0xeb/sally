// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <string>
#include <cstdint>
#include <vector>

namespace Sally::Update
{

enum class UpdaterMode
{
    None,
    Prepare,
    Apply,
    Manual,
    Check,
    Report,
    WhatsNew,
};

struct UpdaterCommand
{
    UpdaterMode Mode = UpdaterMode::None;
    std::wstring Package;
    std::wstring Sha256;
    std::wstring Staging;
    std::wstring Version;
    std::wstring Arch;
    std::wstring InstallRoot;
    std::vector<DWORD> WaitPids;
    std::wstring FromVersion;
    std::wstring ToVersion;
    std::wstring ResultFile;
    bool Relaunch = true;
    bool Elevated = false;
    bool Notify = false;
    bool Progress = false;
    std::wstring Root;
    std::wstring Entry;
    bool Yes = false;
    bool Auto = false;
    uint64_t AppearanceOwner = 0;
    std::wstring FeedUrl;
};

bool ParseUpdaterCommand(const std::vector<std::wstring>& args, UpdaterCommand& command, std::wstring& error);
bool IsInsideRelativePath(const std::wstring& path);
std::wstring FormatUpdaterCommand(const UpdaterCommand& command);
std::wstring QuoteCommandLineArgument(const std::wstring& argument);

enum class UpdateStatus
{
    Prepared,
    Updated,
    Failed,
    Aborted,
};

struct UpdateResult
{
    UpdateStatus Status = UpdateStatus::Failed;
    std::wstring InstallRoot;
    std::wstring FromVersion;
    std::wstring ToVersion;
    std::wstring FailedPath;
    DWORD Code = 0;
    std::wstring Message;
    bool RolledBack = false;
    bool RollbackComplete = true;
    std::vector<std::wstring> Leftovers;
};

std::string FormatUpdateResult(const UpdateResult& result);
bool ParseUpdateResult(const std::string& text, UpdateResult& result);
bool WriteUpdateResult(const std::wstring& path, const UpdateResult& result);
bool ReadUpdateResult(const std::wstring& path, UpdateResult& result);

}
