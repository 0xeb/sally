// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CommandLinePath.h"

#include "IEnvironment.h"

namespace sally::cmdline
{

ResolvedPath ResolveCommandLinePath(const std::wstring& argument, bool hotPath, IEnvironment& environment,
                                    const ExpandHotPathFn& expandHotPath, const IsPluginFsPathFn& isPluginFsPath,
                                    const MakeFullPathFn& makeFullPath)
{
    ResolvedPath resolved;
    if (argument.empty())
        return resolved;

    resolved.path = argument;
    if (hotPath)
    {
        std::wstring expanded;
        if (expandHotPath && expandHotPath(argument, expanded))
            resolved.path.swap(expanded);
        else
            resolved.failure = ResolveFailure::HotPath;
    }
    else
    {
        // ExpandEnvironmentStringsW reports the required size including NUL.
        // Query first so semantic command-line paths never inherit a ceiling.
        std::wstring expanded;
        if (environment.ExpandEnvironmentStrings(argument.c_str(), expanded).success)
            resolved.path.assign(expanded.c_str());
        else
            resolved.failure = ResolveFailure::Environment;
    }

    std::wstring curDir;
    if (!(isPluginFsPath && isPluginFsPath(resolved.path)) && environment.GetCurrentDirectory(curDir).success &&
        makeFullPath)
        makeFullPath(resolved.path, curDir);
    return resolved;
}

} // namespace sally::cmdline
