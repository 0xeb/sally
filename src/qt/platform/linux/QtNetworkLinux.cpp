// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtNetworkServices.h"

namespace sally::qt
{

std::vector<QtLocalShare> QtPlatformLocalShares()
{
    return {};
}

std::unordered_set<std::wstring> QtPlatformSharedNamesInFolder(const std::wstring&)
{
    return {};
}

std::uint32_t QtPlatformDeleteShare(const std::wstring&)
{
    return 1;
}

bool QtPlatformConnectNetworkDrive(std::uintptr_t)
{
    return false;
}

bool QtPlatformConnectNetworkDrive(std::uintptr_t, const std::wstring&)
{
    return false;
}

std::uint32_t QtPlatformNetworkConnections(bool, std::vector<QtNetworkConnection>& connections)
{
    connections.clear();
    return 0;
}

bool QtPlatformDisconnectNetworkDrive(std::uintptr_t, const std::wstring&, const std::wstring&)
{
    return false;
}

bool QtPlatformMappedNetworkDrive(const std::wstring&)
{
    return false;
}

bool QtPlatformDriveLetterPresent(const std::wstring&)
{
    return false;
}

void QtPlatformLeaveWorkingFolder()
{
}

}
