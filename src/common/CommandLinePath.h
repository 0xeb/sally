// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <functional>
#include <string>

class IEnvironment;

namespace sally::cmdline
{

enum class ResolveFailure
{
    None,
    HotPath,
    Environment,
};

struct ResolvedPath
{
    std::wstring path;
    ResolveFailure failure = ResolveFailure::None;
};

using ExpandHotPathFn = std::function<bool(const std::wstring& hotPath, std::wstring& expanded)>;
using IsPluginFsPathFn = std::function<bool(const std::wstring& path)>;
using MakeFullPathFn = std::function<void(std::wstring& path, const std::wstring& currentDirectory)>;

ResolvedPath ResolveCommandLinePath(const std::wstring& argument, bool hotPath, IEnvironment& environment,
                                    const ExpandHotPathFn& expandHotPath, const IsPluginFsPathFn& isPluginFsPath,
                                    const MakeFullPathFn& makeFullPath);

}
