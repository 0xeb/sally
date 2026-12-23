// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Platform network drive & local share services for the Qt frontend.
// Windows implements these via Win32 NetShareEnum/NetShareDel and WNetConnectionDialog/
// WNetDisconnectDialog under qt/platform/windows/QtNetworkWindows.cpp; POSIX returns empty/false.

#include <cstdint>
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

// Enumerates local disk shares (NetShareEnum level 502, STYPE_DISKTREE on Windows).
std::vector<QtLocalShare> QtPlatformLocalShares();

// Returns lowercased immediate child directory names inside 'folder' that are locally shared.
std::unordered_set<std::wstring> QtPlatformSharedNamesInFolder(const std::wstring& folder);

// Stops sharing a local share by name (NetShareDel on Windows). Returns 0 on success or Win32 error code.
std::uint32_t QtPlatformDeleteShare(const std::wstring& shareName);

// Shows the OS Map Network Drive dialog (WNetConnectionDialog).
bool QtPlatformConnectNetworkDrive(std::uintptr_t owner);
// Map Network Drive for the UNC root 'uncRoot' (\\server\share, no trailing separator), its path read-only:
// CFilesWindow::ConnectNet(TRUE) from the shell menu (WNetConnectionDialog1, CONNDLG_RO_PATH)
bool QtPlatformConnectNetworkDrive(std::uintptr_t owner, const std::wstring& uncRoot);
// the disk connections there are now, or ('remembered') those restored at logon; 0 or the error (no network: 0, none)
struct QtNetworkConnection
{
    std::wstring local; // "Z:", empty without a drive letter
    std::wstring remote;
};
std::uint32_t QtPlatformNetworkConnections(bool remembered, std::vector<QtNetworkConnection>& connections);
// WNetDisconnectDialog1 (DISC_UPDATE_PROFILE) of "Z:" and its share, or of a share alone; asks about open files itself
bool QtPlatformDisconnectNetworkDrive(std::uintptr_t owner, const std::wstring& name, const std::wstring& remote);
// 'path' is on a drive letter mapped to a network share
bool QtPlatformMappedNetworkDrive(const std::wstring& path);
// "Z:": the drive letter is there now
bool QtPlatformDriveLetterPresent(const std::wstring& drive);
// SetCurrentDirectoryToSystem: so that the working folder keeps no drive in use
void QtPlatformLeaveWorkingFolder();

} // namespace sally::qt
