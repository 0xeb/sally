// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <string>
#include <vector>

namespace Sally::Update
{

struct RunningProcess
{
    DWORD Pid = 0;
    std::wstring Image;
};

bool IsPathInsideFolder(const std::wstring& path, const std::wstring& folder);

std::vector<RunningProcess> FindProcessesInFolder(const std::wstring& folder, DWORD excludePid);

std::wstring ModuleFilePath(HMODULE module);

bool WaitForProcessesToExit(const std::vector<DWORD>& pids, DWORD timeoutMs);

}
