// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/DialogActionWindow.h"
namespace sally::split_actions
{
inline constexpr unsigned PaletteCommand = 61000;
std::optional<plugin_actions::DialogActionIdentity> Command(const wchar_t*, unsigned);
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t*, std::uint64_t);
class Call
{
public:
    Call();
    ~Call();
    Call(const Call&) = delete;
    Call& operator=(const Call&) = delete;
    explicit operator bool() const { return Active; }
private:
    bool Active = false;
};
bool Release(bool force);
class DialogActions
{
public:
    std::wstring SourceBase, DestinationBase;
    bool Initialize(HWND, const wchar_t*, plugin_actions::DialogActionWindow::Snapshot,
                    plugin_actions::DialogActionWindow::Availability, plugin_actions::DialogActionWindow::ExtraKey = {});
    bool Route(unsigned command);
    bool Continuation();
    bool Busy() const { return Forward || Window.Interacting(); }
    plugin_actions::DialogActionWindow Window;
private:
    HWND Owner = nullptr;
    const wchar_t* Context = nullptr;
    unsigned Forward = 0;
    bool Consumed = false, Rejected = false;
    std::optional<std::uint64_t> Ticket;
};
}
