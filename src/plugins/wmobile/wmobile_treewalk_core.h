// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

namespace wmobile
{

struct DeviceEntry
{
    std::wstring name;
    bool isDirectory = false;
    unsigned long sizeLow = 0;
    unsigned long attributes = 0;
};

class DeviceEnumerator
{
public:
    virtual ~DeviceEnumerator() = default;

    virtual bool Enumerate(const wchar_t* searchPath, std::vector<DeviceEntry>& out) = 0;
};

struct FoundItem
{
    std::wstring relativePath;
    bool isDirectory = false;
    unsigned long sizeLow = 0;
    unsigned long attributes = 0;
    bool isPreOrderMarker = false;
};

struct WalkOptions
{
    bool directoriesFirst = false;

    int maxDepth = 64;
    size_t maxPathChars = 0;
};

bool WalkDeviceTree(DeviceEnumerator& device,
                    const wchar_t* root,
                    const wchar_t* pattern,
                    const WalkOptions& options,
                    std::vector<FoundItem>& found);

}
