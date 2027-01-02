// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/SmbLocation.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_set>
#include <vector>

namespace sally::qt
{

struct QtLocalShare
{
    std::wstring name;
    std::wstring path;
    std::wstring comment;
};

std::vector<QtLocalShare> QtPlatformLocalShares();

std::unordered_set<std::wstring> QtPlatformSharedNamesInFolder(const std::wstring& folder);

std::uint32_t QtPlatformDeleteShare(const std::wstring& shareName);

bool QtPlatformConnectNetworkDrive(std::uintptr_t owner);
bool QtPlatformConnectNetworkDrive(std::uintptr_t owner, const std::wstring& uncRoot);
struct QtNetworkConnection
{
    std::wstring local;
    std::wstring remote;
};
std::uint32_t QtPlatformNetworkConnections(bool remembered, std::vector<QtNetworkConnection>& connections);
bool QtPlatformDisconnectNetworkDrive(std::uintptr_t owner, const std::wstring& name, const std::wstring& remote);
bool QtPlatformMappedNetworkDrive(const std::wstring& path);
bool QtPlatformDriveLetterPresent(const std::wstring& drive);
void QtPlatformLeaveWorkingFolder();

#if !defined(_WIN32)
std::wstring QtPlatformMountedShare(const SmbLocation& location);

struct QtShareLogon
{
    std::wstring domain, user, password;
};
struct QtShareResult
{
    std::wstring path;
    bool cancelled = false;
    std::uint32_t error = 0;
    int textId = 0;
    std::wstring text;
};
struct QtShareRequest
{
    SmbLocation location;
    std::function<void(const QtShareLogon& suggested, bool refused, std::function<void(std::optional<QtShareLogon>)> answer)> askLogon;
    std::function<void(const std::vector<std::wstring>& shares, std::function<void(const std::wstring&)> answer)> chooseShare;
    std::function<void(const QtShareResult&)> done;
};
class QtShareConnection
{
public:
    virtual ~QtShareConnection() = default;
    virtual void Cancel() = 0;
};
std::shared_ptr<QtShareConnection> QtPlatformConnectShare(QtShareRequest request);
#endif

}
