// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include <windows.h>

#include "IVolumes.h"

#include <algorithm>
#include <vector>

namespace
{
std::wstring WindowsDrive()
{
    const UINT size = GetWindowsDirectoryW(nullptr, 0);
    if (size == 0)
        return std::wstring();
    std::vector<wchar_t> buffer(size + 1);
    const UINT n = GetWindowsDirectoryW(buffer.data(), static_cast<UINT>(buffer.size()));
    return n >= 2 && n < buffer.size() && buffer[1] == L':' ? std::wstring(buffer.data(), 2) : std::wstring();
}

class Win32Volumes : public IVolumes
{
public:
    std::vector<VolumeEntry> EnumerateVolumes() override
    {
        std::vector<VolumeEntry> out;
        const DWORD needed = GetLogicalDriveStringsW(0, nullptr);
        if (needed == 0)
            return out;
        std::vector<wchar_t> roots(needed + 1);
        if (GetLogicalDriveStringsW(static_cast<DWORD>(roots.size()), roots.data()) == 0)
            return out;
        const std::wstring windows = WindowsDrive();
        const UINT oldMode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
        for (const wchar_t* root = roots.data(); *root != 0; root += wcslen(root) + 1)
        {
            VolumeEntry e;
            e.path = root;
            switch (GetDriveTypeW(root))
            {
            case DRIVE_REMOVABLE: e.kind = VolumeKind::Removable; break;
            case DRIVE_REMOTE: e.kind = VolumeKind::Network; break;
            case DRIVE_CDROM: e.kind = VolumeKind::Optical; break;
            case DRIVE_NO_ROOT_DIR: continue;
            default: e.kind = VolumeKind::Fixed; break;
            }
            if (!windows.empty() && _wcsnicmp(root, windows.c_str(), 2) == 0)
                e.kind = VolumeKind::SystemRoot;
            e.caseSensitive = false;
            if (e.kind == VolumeKind::Fixed || e.kind == VolumeKind::SystemRoot)
            {
                wchar_t label[MAX_PATH + 1] = {}, fileSystem[MAX_PATH + 1] = {};
                DWORD flags = 0;
                if (GetVolumeInformationW(root, label, MAX_PATH + 1, nullptr, nullptr, &flags, fileSystem, MAX_PATH + 1))
                {
                    e.label = label;
                    e.fileSystem = fileSystem;
                    e.readOnly = (flags & FILE_READ_ONLY_VOLUME) != 0;
                }
            }
            out.push_back(e);
        }
        SetErrorMode(oldMode);
        std::stable_partition(out.begin(), out.end(), [](const VolumeEntry& e) { return e.kind == VolumeKind::SystemRoot; });
        return out;
    }
};

Win32Volumes g_win32Volumes;
}

IVolumes* GetWin32Volumes() { return &g_win32Volumes; }
