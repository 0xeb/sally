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
// Presentation owns copied metadata only. The caller captures the origin before
// opening, then revalidates and dispatches the returned identity after closure.
struct NativePaletteResult
{
    std::wstring Id;
    bool EditShortcut = false;
};
// Host-only lifecycle callbacks run on the modal owner thread. Opened/Closed
// bracket the native window, including initialization failures. Valid may close
// a stale source while the modal loop is running; no DLL owns these callbacks.
struct NativePaletteLifetime
{
    std::function<bool(HWND)> Opened;
    std::function<void(HWND)> Closed;
    std::function<bool()> Valid;
    // Requery availability against the original captured target. Presentation
    // never replaces that target when external service readiness changes.
    std::function<Availability(const std::wstring&)> Query;
};
NativePaletteResult ShowActionPalette(HWND owner,
    const std::vector<NativePaletteItem>& items, const std::vector<std::wstring>& recents,
    const NativePaletteLifetime& lifetime = {});
}
