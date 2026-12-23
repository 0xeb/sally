// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

enum class VolumeKind
{
    SystemRoot,
    Home,
    Fixed,
    Removable,
    Network,
    Optical,
};

struct VolumeEntry
{
    std::wstring path;
    std::wstring label;
    VolumeKind kind = VolumeKind::Fixed;
    std::wstring fileSystem;
    bool readOnly = false;
    bool caseSensitive = true;
};

class IVolumes
{
public:
    virtual ~IVolumes() = default;
    virtual std::vector<VolumeEntry> EnumerateVolumes() = 0;
};

IVolumes* GetPosixVolumes();
IVolumes* GetWin32Volumes();
