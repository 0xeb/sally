// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "IFileSystem.h"
#include "fsutil.h"
#include <new>

// Existing names resolve through the filesystem's canonical spelling. Exact
// comparison of its opaque keys preserves case-sensitive directories/providers.
// Unavailable resolution keeps the old conservative literal-name comparison.
inline bool FilesystemPathNamesEqual(const std::wstring& left, const std::wstring& right, IFileSystem* files)
{
    if (left == right)
        return true;
    const auto absolute = [](const std::wstring& path)
    {
        return (path.size() >= 3 && path[1] == L':' && path[2] == L'\\') || path.compare(0, 2, L"\\\\") == 0;
    };
    if (!files || !absolute(left) || !absolute(right))
        return false;
    // History scans must never probe unrelated old paths (notably offline UNC
    // shares). Only spelling aliases are candidates for this comparison.
    if (!IsTheSamePath(left.c_str(), right.c_str()))
        return false;
    try
    {
        std::wstring leftKey, rightKey;
        return files->ResolvePathForComparison(left.c_str(), leftKey).success &&
               files->ResolvePathForComparison(right.c_str(), rightKey).success && leftKey == rightKey;
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
}
