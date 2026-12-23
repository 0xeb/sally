// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtNtfsServices.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winioctl.h>
#include <shlobj.h>

namespace sally::qt
{

bool QtPlatformSetNtfsCompression(const std::wstring& path, bool compress, std::uint32_t* error)
{
    if (error != nullptr)
        *error = 0;
    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES)
    {
        if (error != nullptr)
            *error = GetLastError();
        return false;
    }
    const bool readOnly = (attrs & FILE_ATTRIBUTE_READONLY) != 0;
    if (readOnly)
        SetFileAttributesW(path.c_str(), attrs & ~FILE_ATTRIBUTE_READONLY);

    HANDLE handle = CreateFileW(path.c_str(),
                                GENERIC_READ | GENERIC_WRITE,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                nullptr,
                                OPEN_EXISTING,
                                FILE_FLAG_BACKUP_SEMANTICS,
                                nullptr);
    bool ok = false;
    DWORD lastErr = 0;
    if (handle != INVALID_HANDLE_VALUE)
    {
        USHORT state = compress ? COMPRESSION_FORMAT_DEFAULT : COMPRESSION_FORMAT_NONE;
        DWORD returned = 0;
        ok = DeviceIoControl(handle, FSCTL_SET_COMPRESSION, &state, sizeof(state), nullptr, 0, &returned, nullptr) != FALSE;
        if (!ok)
            lastErr = GetLastError();
        CloseHandle(handle);
    }
    else
    {
        lastErr = GetLastError();
    }

    if (readOnly)
        SetFileAttributesW(path.c_str(), attrs);
    if (!ok && error != nullptr)
        *error = lastErr;
    return ok;
}

bool QtPlatformSetNtfsEncryption(const std::wstring& path, bool encrypt, std::uint32_t* error)
{
    if (error != nullptr)
        *error = 0;
    const BOOL ok = encrypt ? EncryptFileW(path.c_str()) : DecryptFileW(path.c_str(), 0);
    if (!ok && error != nullptr)
        *error = GetLastError();
    return ok != FALSE;
}

bool QtPlatformShowSecurityPermissions(std::uintptr_t ownerWinId, const std::wstring& path)
{
    HWND owner = reinterpret_cast<HWND>(ownerWinId);
    return SHObjectProperties(owner, SHOP_FILEPATH, path.c_str(), L"Security") != FALSE;
}

}
