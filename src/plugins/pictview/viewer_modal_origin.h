// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <cstdint>
#include <string>

namespace pictview
{
// Modal file/image dialogs may pump drops, loads and owner destruction. Keep the
// original parameter owned and require its exact source/load owner afterward.
struct ViewerModalOrigin
{
    const std::wstring SourcePath;
    const std::uintptr_t Window;
    const std::uint64_t Load;
    bool Current(const std::wstring& path, std::uintptr_t window, std::uint64_t load, bool ready, bool requireFile = true) const noexcept
    {
        return ready && Window != 0 && (!requireFile || !SourcePath.empty()) && Window == window && Load == load && SourcePath == path;
    }
};
}
