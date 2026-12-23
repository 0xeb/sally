// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
#include "../shared/actions/MainTargetOrigin.h"
#include <atomic>
namespace sally::checksum_actions
{
inline constexpr unsigned PaletteCommand = 61000;
inline constexpr unsigned CopyCommand = 61100;
inline constexpr unsigned RemoveCommand = 100;
std::optional<plugin_actions::DialogActionIdentity> Command(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
bool RegisterDialog(HWND window);
void Quiesce();
void Resume();
inline constexpr unsigned FocusCommandFirst = 900000, FocusCommandLast = 999999;
struct FocusSource
{
    std::atomic<bool> Alive{true};
    std::atomic<std::uint64_t> Generation{1};
    void Invalidate()
    {
        if (Generation.fetch_add(1) == UINT64_MAX) Alive = false;
    }
};
unsigned QueueFocus(std::shared_ptr<FocusSource> source, std::wstring path);
std::wstring TakeFocus(unsigned command);
}
