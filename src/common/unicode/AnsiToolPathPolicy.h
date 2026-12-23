// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/Win32TextCodec.h"

#include <string>

namespace sally::unicode
{

enum class AnsiToolPathKind
{
    Direct,
    ShortAlias,
    Unavailable,
};

struct AnsiToolPath
{
    AnsiToolPathKind Kind = AnsiToolPathKind::Unavailable;
    std::string Path;
    std::wstring WidePath;

    bool Usable() const { return Kind != AnsiToolPathKind::Unavailable; }
};

template <typename ShortPathProvider>
inline AnsiToolPath ResolveAnsiToolPath(const std::wstring& widePath, ShortPathProvider getShortPath)
{
    AnsiToolPath result;
    if (widePath.empty())
        return result;

    std::string direct;
    if (Win32EncodeAcpExact(widePath, direct))
    {
        result.Kind = AnsiToolPathKind::Direct;
        result.Path = direct;
        result.WidePath = widePath;
        return result;
    }

    const std::wstring shortPath = getShortPath(widePath);
    if (shortPath.empty())
        return result;

    std::string alias;
    if (!Win32EncodeAcpExact(shortPath, alias))
        return result;

    result.Kind = AnsiToolPathKind::ShortAlias;
    result.Path = alias;
    result.WidePath = shortPath;
    return result;
}

inline bool AnsiNameShowsNarrowingLoss(const char* ansiName)
{
    if (ansiName == nullptr)
        return false;
    for (const char* p = ansiName; *p != 0; ++p)
    {
        if (*p == '?')
            return true;
    }
    return false;
}

}
