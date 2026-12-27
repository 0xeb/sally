// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "SalWinTypes.h"

#include <string>

namespace Sally::Update
{

std::wstring UpdateWorkFolder();
std::wstring StagingFolderFor(const std::wstring& workFolder, const std::wstring& version, const std::wstring& arch);
std::wstring StagedFilesFolder(const std::wstring& staging);
std::wstring UpdateResultPath(const std::wstring& workFolder);

WORD MachineForArch(const std::wstring& arch);

bool ReadPeMachine(const std::wstring& path, WORD& machine);
#ifdef _WIN32
bool ReadFileVersionText(const std::wstring& path, std::wstring& version);
#endif
bool VersionMatches(const std::wstring& actual, const std::wstring& expected);

enum class VersionOrder
{
    Older,
    Same,
    Newer,
    Unknown,
};

VersionOrder CompareVersionText(const std::wstring& installed, const std::wstring& package);

std::wstring InstallRootOfUpdater(const std::wstring& updaterPath);

#ifdef _WIN32
bool FindChecksumNextTo(const std::wstring& packagePath, std::string& sha256, std::wstring& sumsPath);

bool CheckStagedRelease(const std::wstring& filesFolder, const std::wstring& version, const std::wstring& arch,
                        std::wstring& error);
#endif

}
