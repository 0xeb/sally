// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "common/commands/CommandSearch.h"
#include "common/commands/ActionDispatcher.h"
#include <functional>

namespace sally::commands
{
struct NativePaletteItem
{
    SearchRecord Search;
    std::wstring Shortcut;
};
struct NativePaletteResult
{
    std::wstring Id;
    bool EditShortcut = false;
};
struct NativePaletteLifetime
{
    std::function<bool(HWND)> Opened;
    std::function<void(HWND)> Closed;
    std::function<bool()> Valid;
    std::function<Availability(const std::wstring&)> Query;
};
NativePaletteResult ShowActionPalette(HWND owner,
    const std::vector<NativePaletteItem>& items, const std::vector<std::wstring>& recents,
    const NativePaletteLifetime& lifetime = {});
}
