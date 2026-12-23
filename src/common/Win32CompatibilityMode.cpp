// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "common/Win32CompatibilityMode.h"

#include <windows.h>

#include <cstdint>

bool Win32RunningInCompatibilityMode()
{
    const HMODULE kernel = GetModuleHandleW(L"kernel32.dll");
    const HRSRC resource = kernel != nullptr ? FindResourceW(kernel, MAKEINTRESOURCEW(1), RT_VERSION) : nullptr;
    const HGLOBAL data = resource != nullptr ? LoadResource(kernel, resource) : nullptr;
    const auto* bytes = data != nullptr ? static_cast<const std::uint8_t*>(LockResource(data)) : nullptr;
    const DWORD size = resource != nullptr ? SizeofResource(kernel, resource) : 0;
    using GetVersionFunction = BOOL(WINAPI*)(OSVERSIONINFOW*);
    const auto getVersion = kernel != nullptr
                                ? reinterpret_cast<GetVersionFunction>(reinterpret_cast<void*>(GetProcAddress(kernel, "GetVersionExW")))
                                : nullptr;
    OSVERSIONINFOW told{};
    told.dwOSVersionInfoSize = sizeof(told);
    if (bytes == nullptr || getVersion == nullptr || !getVersion(&told))
        return false;
    constexpr DWORD manifested = 10u << 16;
    for (DWORD at = 0; at + sizeof(VS_FIXEDFILEINFO) <= size; at += sizeof(DWORD))
    {
        const auto* info = reinterpret_cast<const VS_FIXEDFILEINFO*>(bytes + at);
        if (info->dwSignature != VS_FFI_SIGNATURE)
            continue;
        const DWORD real = info->dwProductVersionMS < manifested ? info->dwProductVersionMS : manifested;
        return real > ((told.dwMajorVersion << 16) | (told.dwMinorVersion & 0xFFFF));
    }
    return false;
}
