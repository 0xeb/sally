// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PaneCopy.h"

#include <cstdint>
#include <cwctype>
#include <string>
#include <vector>

inline bool PaneFileSystemIsFat32(const std::wstring& name)
{
    std::wstring folded;
    for (wchar_t c : name)
        folded += static_cast<wchar_t>(std::towlower(c));
    return folded == L"fat32" || folded == L"vfat" || folded == L"msdos";
}

inline bool PaneFileSystemIsSambaShare(const std::wstring& name, std::uint32_t flags)
{
    constexpr std::uint32_t unicodeOnDisk = 0x00000004;
    std::wstring folded;
    for (wchar_t c : name)
        folded += static_cast<wchar_t>(std::towlower(c));
    return folded == L"cifs" || (folded == L"ntfs" && (flags & unicodeOnDisk) == 0);
}

inline bool PaneTooBigForFat32(const PaneCopyItem& item)
{
    return (item.step == PaneCopyStep::CopyFile || item.step == PaneCopyStep::MoveCopy) && item.size > 0xFFFFFFFFull;
}

inline size_t PaneNextTooBigForFat32(const std::vector<PaneCopyItem>& plan, size_t from)
{
    for (size_t i = from; i < plan.size(); i++)
        if (PaneTooBigForFat32(plan[i]))
            return i;
    return plan.size();
}

inline void PaneSkipPlanFile(PathFlavor flavor, std::vector<PaneCopyItem>& plan, size_t index)
{
    if (index >= plan.size())
        return;
    const std::wstring source = plan[index].source;
    plan.erase(plan.begin() + static_cast<std::ptrdiff_t>(index));
    for (size_t i = 0; i < plan.size();)
        if (plan[i].step == PaneCopyStep::DeleteFolder && PaneDeleteUnder(flavor, source, plan[i].source))
            plan.erase(plan.begin() + static_cast<std::ptrdiff_t>(i));
        else
            i++;
}

inline std::uint64_t PaneClusterRounded(std::uint64_t size, std::uint32_t bytesPerCluster)
{
    if (bytesPerCluster == 0 || size == 0)
        return 0;
    return size - ((size - 1) % bytesPerCluster) + (bytesPerCluster - 1);
}

struct PaneCopyTargetVolume
{
    std::uint32_t bytesPerCluster = 0;
    std::uint64_t freeSpace = 0;
    bool fat32 = false;
    bool sambaShare = false;
};

inline bool PaneCopyNeedsMoreSpace(const std::vector<PaneCopyItem>& plan, const PaneCopyTargetVolume& volume, std::uint64_t& required)
{
    required = 0;
    if (volume.bytesPerCluster == 0)
        return false;
    std::uint64_t totalFileSize = 0, occupied = 0;
    for (const PaneCopyItem& item : plan)
        if (item.step == PaneCopyStep::CopyFile || item.step == PaneCopyStep::MoveCopy)
        {
            totalFileSize += item.size;
            occupied += PaneClusterRounded(item.size, volume.bytesPerCluster);
        }
    const bool occupiedTooBig = occupied != 0 && occupied > volume.freeSpace && !volume.sambaShare;
    const bool fileSizeTooBig = totalFileSize > volume.freeSpace;
    if (!occupiedTooBig && !fileSizeTooBig)
        return false;
    required = occupiedTooBig ? occupied : totalFileSize;
    return true;
}
