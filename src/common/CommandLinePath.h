// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
//
// A path given to -L, -R or -A on the command line, resolved as at start-up: environment variables expanded (or, for
// a jump list's -AJ, the hot path expanded), then a relative path made absolute against the process's current folder;
// a plugin file system path is left as it is. UI-free and platform-free: the hot path expansion and the plugin file
// system check belong to the caller (they need its configuration and its plugins), and so does making a path full (the
// platform's path rules: native SalGetFullNameW, common/PathFullName.h's flavors); they are passed in.

#pragma once

#include <functional>
#include <string>

class IEnvironment;

namespace sally::cmdline
{

// which step failed (the path is then kept as it was before that step, as native has always done)
enum class ResolveFailure
{
    None,
    HotPath,     // the hot path could not be expanded
    Environment, // the environment variables could not be expanded
};

struct ResolvedPath
{
    std::wstring path;
    ResolveFailure failure = ResolveFailure::None;
};

using ExpandHotPathFn = std::function<bool(const std::wstring& hotPath, std::wstring& expanded)>;
using IsPluginFsPathFn = std::function<bool(const std::wstring& path)>;
// makes 'path' full against 'currentDirectory' in place, by the platform's rules
using MakeFullPathFn = std::function<void(std::wstring& path, const std::wstring& currentDirectory)>;

ResolvedPath ResolveCommandLinePath(const std::wstring& argument, bool hotPath, IEnvironment& environment,
                                    const ExpandHotPathFn& expandHotPath, const IsPluginFsPathFn& isPluginFsPath,
                                    const MakeFullPathFn& makeFullPath);

} // namespace sally::cmdline
