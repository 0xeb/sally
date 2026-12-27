// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"
#include "update/UpdateFiles.h"
#include "update/UpdaterCommand.h"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace Sally::Update
{

enum class InstallStage
{
    Verifying,
    Unpacking,
    Waiting,
    Installing
};

class IUpdateHost
{
public:
    virtual ~IUpdateHost() = default;
    virtual void Log(const std::wstring& text) = 0;
    virtual void Progress(InstallStage stage, size_t done, size_t total)
    {
        (void)stage;
        (void)done;
        (void)total;
    }
};

using StagedReleaseCheck = std::function<bool(const std::wstring& filesFolder, std::wstring& problem)>;

bool PrepareStagedRelease(const std::wstring& package, const std::wstring& sha256, const std::wstring& staging,
                          const StagedReleaseCheck& check, IUpdateFileOps& ops, IUpdateHost& host,
                          UpdateResult& result);

enum class FolderWait
{
    Idle,
    StillRunning,
    OthersRunning,
};

FolderWait WaitForInstallFolder(const std::vector<DWORD>& pids, const std::wstring& installRoot, DWORD selfPid,
                                DWORD exitTimeoutMs, DWORD idleTimeoutMs, IUpdateHost& host, UpdateResult& result);

void ApplyStagedRelease(const std::wstring& filesFolder, const std::wstring& installRoot, IUpdateFileOps& ops,
                        IUpdateHost& host, UpdateResult& result);

}
