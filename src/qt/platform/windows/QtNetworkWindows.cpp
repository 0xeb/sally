// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtNetworkServices.h"

#include <windows.h>
#include <lm.h>
#include <winnetwk.h>

#include <algorithm>
#include <cwctype>

namespace sally::qt
{
namespace
{
std::wstring NormalizeFoldedPath(std::wstring path)
{
    for (wchar_t& c : path)
    {
        if (c == L'/')
            c = L'\\';
        else
            c = static_cast<wchar_t>(std::towlower(c));
    }
    while (path.size() > 3 && path.back() == L'\\')
        path.pop_back();
    return path;
}
} // namespace

std::vector<QtLocalShare> QtPlatformLocalShares()
{
    std::vector<QtLocalShare> result;
    PSHARE_INFO_502 buf = nullptr;
    DWORD entriesRead = 0;
    DWORD totalEntries = 0;
    DWORD resumeHandle = 0;
    NET_API_STATUS status = ERROR_MORE_DATA;
    do
    {
        buf = nullptr;
        entriesRead = 0;
        totalEntries = 0;
        status = NetShareEnum(nullptr, 502, reinterpret_cast<LPBYTE*>(&buf), MAX_PREFERRED_LENGTH,
                              &entriesRead, &totalEntries, &resumeHandle);
        if ((status == NERR_Success || status == ERROR_MORE_DATA) && buf != nullptr)
        {
            for (DWORD i = 0; i < entriesRead; i++)
            {
                const SHARE_INFO_502& info = buf[i];
                if ((info.shi502_type & STYPE_MASK) != STYPE_DISKTREE)
                    continue;
                if (info.shi502_netname == nullptr || info.shi502_path == nullptr || info.shi502_path[0] == L'\0')
                    continue;
                QtLocalShare share;
                share.name = info.shi502_netname;
                share.path = info.shi502_path;
                if (info.shi502_remark != nullptr)
                    share.comment = info.shi502_remark;
                result.push_back(std::move(share));
            }
            NetApiBufferFree(buf);
        }
    } while (status == ERROR_MORE_DATA);
    return result;
}

std::unordered_set<std::wstring> QtPlatformSharedNamesInFolder(const std::wstring& folder)
{
    std::unordered_set<std::wstring> names;
    if (folder.empty())
        return names;
    // Match native CShares::PrepareSearch (files_window_directory_read.cpp:298-301):
    // local disk folders only, not UNC network paths.
    if (folder.size() >= 2 && folder[0] == L'\\' && folder[1] == L'\\')
        return names;

    std::wstring prefix = NormalizeFoldedPath(folder);
    if (prefix.empty())
        return names;
    if (prefix.back() != L'\\')
        prefix.push_back(L'\\');

    for (const QtLocalShare& share : QtPlatformLocalShares())
    {
        const std::wstring sp = NormalizeFoldedPath(share.path);
        if (sp.size() <= prefix.size() || sp.compare(0, prefix.size(), prefix) != 0)
            continue;
        const std::wstring tail = sp.substr(prefix.size());
        if (!tail.empty() && tail.find(L'\\') == std::wstring::npos)
            names.insert(tail);
    }
    return names;
}

std::uint32_t QtPlatformDeleteShare(const std::wstring& shareName)
{
    if (shareName.empty())
        return ERROR_INVALID_PARAMETER;
    std::wstring mutableName = shareName;
    const NET_API_STATUS st = NetShareDel(nullptr, mutableName.data(), 0);
    return st == NERR_Success ? 0u : static_cast<std::uint32_t>(st);
}

bool QtPlatformConnectNetworkDrive(std::uintptr_t owner)
{
    return WNetConnectionDialog(reinterpret_cast<HWND>(owner), RESOURCETYPE_DISK) == NO_ERROR;
}

bool QtPlatformConnectNetworkDrive(std::uintptr_t owner, const std::wstring& uncRoot)
{
    std::wstring remote = uncRoot;
    NETRESOURCEW resource{};
    resource.dwType = RESOURCETYPE_DISK;
    resource.lpRemoteName = remote.data();
    CONNECTDLGSTRUCTW dialog{};
    dialog.cbStructure = sizeof(dialog);
    dialog.hwndOwner = reinterpret_cast<HWND>(owner);
    dialog.lpConnRes = &resource;
    dialog.dwFlags = CONNDLG_RO_PATH;
    return WNetConnectionDialog1W(&dialog) == WN_SUCCESS;
}

std::uint32_t QtPlatformNetworkConnections(bool remembered, std::vector<QtNetworkConnection>& connections)
{
    connections.clear();
    HANDLE list = nullptr;
    DWORD error = WNetOpenEnumW(remembered ? RESOURCE_REMEMBERED : RESOURCE_CONNECTED, RESOURCETYPE_DISK, 0, nullptr, &list);
    if (error != NO_ERROR)
        return error == ERROR_NO_NETWORK ? 0 : error;
    std::vector<NETRESOURCEW> records(16384 / sizeof(NETRESOURCEW) + 1);
    for (;;)
    {
        DWORD count = 0xFFFFFFFF; // as many as fit
        DWORD size = static_cast<DWORD>(records.size() * sizeof(NETRESOURCEW));
        error = WNetEnumResourceW(list, &count, records.data(), &size);
        if (error != NO_ERROR || count == 0)
            break;
        for (DWORD i = 0; i < count; i++)
            connections.push_back({records[i].lpLocalName != nullptr ? records[i].lpLocalName : L"",
                                   records[i].lpRemoteName != nullptr ? records[i].lpRemoteName : L""});
    }
    WNetCloseEnum(list);
    return error == ERROR_NO_MORE_ITEMS ? 0 : error;
}

bool QtPlatformDisconnectNetworkDrive(std::uintptr_t owner, const std::wstring& name, const std::wstring& remote)
{
    std::wstring local = name, share = remote;
    DISCDLGSTRUCTW dialog{};
    dialog.cbStructure = sizeof(dialog);
    dialog.hwndOwner = reinterpret_cast<HWND>(owner);
    dialog.lpLocalName = local.data();
    dialog.lpRemoteName = share.empty() ? nullptr : share.data();
    dialog.dwFlags = DISC_UPDATE_PROFILE;
    return WNetDisconnectDialog1W(&dialog) == NO_ERROR;
}

bool QtPlatformMappedNetworkDrive(const std::wstring& path)
{
    return path.size() >= 2 && path[1] == L':' && GetDriveTypeW((path.substr(0, 2) + L"\\").c_str()) == DRIVE_REMOTE;
}

bool QtPlatformDriveLetterPresent(const std::wstring& drive)
{
    const std::wint_t letter = drive.empty() ? 0 : std::towlower(static_cast<std::wint_t>(drive[0]));
    return letter < L'a' || letter > L'z' || (GetLogicalDrives() & (1u << (letter - L'a'))) != 0; // not a letter: nothing to miss
}

void QtPlatformLeaveWorkingFolder()
{
    wchar_t folder[MAX_PATH] = {};
    if (GetSystemDirectoryW(folder, MAX_PATH) != 0)
        SetCurrentDirectoryW(folder);
}

} // namespace sally::qt
