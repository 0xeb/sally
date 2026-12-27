// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "update/UpdateInstall.h"

#include "update/ReleaseChecksums.h"
#include "update/UpdatePackage.h"
#include "update/UpdateProcesses.h"
#include "zip/ZipReader.h"

#include <chrono>
#include <thread>

namespace Sally::Update
{

bool PrepareStagedRelease(const std::wstring& package, const std::wstring& sha256, const std::wstring& staging,
                          const StagedReleaseCheck& check, IUpdateFileOps& ops, IUpdateHost& host,
                          UpdateResult& result)
{
    host.Log(L"prepare " + package + L" -> " + staging);
    host.Progress(InstallStage::Verifying, 0, 0);
    std::string actual;
    DWORD error = 0;
    std::string expected;
    for (wchar_t ch : sha256)
        expected.push_back(static_cast<char>(ch >= L'A' && ch <= L'F' ? ch - L'A' + L'a' : ch));
    if (!ComputeFileSha256(package, actual, error))
    {
        result.FailedPath = package;
        result.Code = error;
        result.Message = L"Cannot read the downloaded package.";
        return false;
    }
    if (actual != expected)
    {
        result.FailedPath = package;
        result.Message = L"The downloaded package does not match its published SHA-256 checksum.";
        return false;
    }

    const std::wstring files = StagedFilesFolder(staging);
    if (!RemoveUpdateTree(files, ops, error))
    {
        result.FailedPath = files;
        result.Code = error;
        result.Message = L"Cannot clear the folder for the new version.";
        return false;
    }
    ops.CreateFolder(staging, error);
    if (!ops.CreateFolder(files, error))
    {
        result.FailedPath = files;
        result.Code = error;
        result.Message = L"Cannot create the folder for the new version.";
        return false;
    }

    Sally::Zip::ZipReader reader;
    const bool unpacked = reader.Open(package) &&
                          reader.ExtractAll(files, [&](size_t done, size_t total) {
                              host.Progress(InstallStage::Unpacking, done, total);
                          });
    if (!unpacked)
    {
        result.FailedPath = package;
        result.Code = reader.ErrorCode();
        result.Message = L"The package cannot be unpacked: " + reader.ErrorText();
        reader.Close();
        RemoveUpdateTree(files, ops, error);
        return false;
    }
    reader.Close();

    std::wstring problem;
    if (check && !check(files, problem))
    {
        result.FailedPath = package;
        result.Message = problem;
        RemoveUpdateTree(files, ops, error);
        return false;
    }
    result.Status = UpdateStatus::Prepared;
    return true;
}

FolderWait WaitForInstallFolder(const std::vector<DWORD>& pids, const std::wstring& installRoot, DWORD selfPid,
                                DWORD exitTimeoutMs, DWORD idleTimeoutMs, IUpdateHost& host, UpdateResult& result)
{
    host.Progress(InstallStage::Waiting, 0, 0);
    if (!WaitForProcessesToExit(pids, exitTimeoutMs))
    {
        result.Status = UpdateStatus::Aborted;
        result.Message = L"Sally did not close.";
        return FolderWait::StillRunning;
    }
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(idleTimeoutMs);
    std::vector<RunningProcess> running = FindProcessesInFolder(installRoot, selfPid);
    while (!running.empty() && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(250));
        running = FindProcessesInFolder(installRoot, selfPid);
    }
    if (!running.empty())
    {
        result.Status = UpdateStatus::Aborted;
        result.FailedPath = running.front().Image;
        result.Message = L"A program from the Sally folder is still running.";
        return FolderWait::OthersRunning;
    }
    return FolderWait::Idle;
}

void ApplyStagedRelease(const std::wstring& filesFolder, const std::wstring& installRoot, IUpdateFileOps& ops,
                        IUpdateHost& host, UpdateResult& result)
{
    UpdatePlan plan;
    UpdateFailure failure;
    if (!BuildUpdatePlan(filesFolder, installRoot, ops, plan, failure))
    {
        result.Status = UpdateStatus::Failed;
        result.FailedPath = failure.Path;
        result.Code = failure.Code;
        result.Message = failure.What;
        return;
    }
    host.Log(L"replacing " + std::to_wstring(plan.Files.size()) + L" files");
    host.Progress(InstallStage::Installing, 0, plan.Files.size());
    const ApplyOutcome outcome = ApplyUpdate(plan, ops, [&](size_t done, size_t total) {
        host.Progress(InstallStage::Installing, done, total);
    });
    result.Status = outcome.Ok ? UpdateStatus::Updated : UpdateStatus::Failed;
    result.FailedPath = outcome.Failure.Path;
    result.Code = outcome.Failure.Code;
    result.Message = outcome.Failure.What;
    result.RolledBack = outcome.RolledBack;
    result.RollbackComplete = outcome.RollbackComplete;
    result.Leftovers = outcome.Leftovers;
    for (const std::wstring& leftover : outcome.Leftovers)
        host.Log(L"still in use, left for later: " + leftover);
}

}
