// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Unified portable File Operations Engine contracts, planner, and resumable executor facade.
// Consolidates target-space checks, FAT32 size checks, recycle-mode policy, Change Attributes /
// Change Case / Convert / Delete / Copy planning, and resumable per-file execution over
// IFileSystem and PathFlavor so native Sally and the Qt frontend share one set of rules.

#include "IFileSystem.h"
#include "PaneChangeAttrs.h"
#include "PaneChangeCase.h"
#include "PaneConvert.h"
#include "PaneCopy.h"
#include "PaneCopyChecks.h"
#include "PaneCountSize.h"
#include "PaneDelete.h"
#include "PaneFileCopy.h"
#include "PathModel.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sally::operations
{

enum class OperationKind
{
    Copy,
    Move,
    Delete,
    ChangeAttrs,
    ChangeCase,
    Convert,
    CountSize,
};

struct TargetSpaceInput
{
    std::uint32_t bytesPerCluster = 0;
    std::uint64_t freeSpace = 0;
    std::uint64_t totalFileSize = 0;
    std::uint64_t occupiedSpace = 0;
    bool targetIsSamba = false;
};

// Shared target free-space warning predicate used by both OperationsCore.cpp
// (ShouldWarnNotEnoughSpaceForCopyMove) and PaneCopyChecks.h (PaneCopyNeedsMoreSpace).
inline bool CheckTargetSpace(const TargetSpaceInput& in, std::uint64_t& requiredSpace)
{
    requiredSpace = 0;
    if (in.bytesPerCluster == 0)
        return false;
    const bool occupiedTooBig =
        in.occupiedSpace != 0 && in.occupiedSpace > in.freeSpace && !in.targetIsSamba;
    const bool fileSizeTooBig = in.totalFileSize > in.freeSpace;
    if (!occupiedTooBig && !fileSizeTooBig)
        return false;
    requiredSpace = occupiedTooBig ? in.occupiedSpace : in.totalFileSize;
    return true;
}

inline int ComputeRecycleMode(bool driveHasRecycleBin, int configuredUseRecycleBin,
                              bool invertRecycleBin, bool bypassRecycleForEntry)
{
    return PaneDeleteRecycleMode(driveHasRecycleBin, configuredUseRecycleBin,
                                 invertRecycleBin, bypassRecycleForEntry);
}

// Unified portable planner for Change Attributes, Change Case, and Copy/Move preflight checks.
class OperationPlanner
{
public:
    explicit OperationPlanner(PathFlavor flavor = NativePathFlavor()) : flavor_(flavor) {}

    bool PlanChangeAttrs(IFileSystem& fs, const std::wstring& folder,
                         const std::vector<std::wstring>& names, bool recurseSubDirs,
                         std::vector<PaneChangeAttrsItem>& plan,
                         const PaneCopyPlanHooks& hooks = PaneCopyPlanHooks()) const
    {
        return PaneChangeAttrsPlan(flavor_, fs, folder, names, recurseSubDirs, plan, hooks);
    }

    bool PlanChangeCase(IFileSystem& fs, const std::wstring& folder,
                        const std::vector<PaneChangeCaseItem>& items,
                        const PaneChangeCaseOptions& options,
                        std::vector<PaneCopyItem>& plan,
                        const PaneCopyPlanHooks& hooks = PaneCopyPlanHooks()) const
    {
        return PaneChangeCasePlan(flavor_, fs, folder, items, options, plan, hooks);
    }

    bool NeedsMoreSpace(const std::vector<PaneCopyItem>& plan,
                        const PaneCopyTargetVolume& volume,
                        std::uint64_t& required) const
    {
        return PaneCopyNeedsMoreSpace(plan, volume, required);
    }

    size_t NextFat32Overflow(const std::vector<PaneCopyItem>& plan, size_t from) const
    {
        return PaneNextTooBigForFat32(plan, from);
    }

    void SkipPlanFile(std::vector<PaneCopyItem>& plan, size_t index) const
    {
        PaneSkipPlanFile(flavor_, plan, index);
    }

private:
    PathFlavor flavor_;
};

// Unified resumable per-file executor over IFileSystem (wraps PaneFileCopy and PaneDeleteTree).
class OperationExecutor
{
public:
    explicit OperationExecutor(IFileSystem& fs, PathFlavor flavor = NativePathFlavor())
        : fs_(fs), flavor_(flavor)
    {
    }

    PaneFileCopy CreateFileCopy(PaneFileCopyDisk& disk, const std::wstring& source,
                                const std::wstring& target, std::uint64_t size,
                                DWORD sourceAttributes, DWORD clearReadonlyMask = 0xFFFFFFFF,
                                std::uint32_t bufferSize = PaneFileCopyBuffer) const
    {
        return PaneFileCopy(fs_, disk, source, target, size, sourceAttributes, clearReadonlyMask, bufferSize);
    }

    bool DeleteTree(const std::wstring& path, std::wstring& failedPath, DWORD& error) const
    {
        return PaneDeleteTree(flavor_, fs_, path, failedPath, error);
    }

private:
    IFileSystem& fs_;
    PathFlavor flavor_;
};

} // namespace sally::operations
