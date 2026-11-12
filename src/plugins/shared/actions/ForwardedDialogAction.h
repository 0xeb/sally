// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "DialogActionWindow.h"

namespace sally::plugin_actions
{
// Thin native-command adapter. Pickers return into their original consumer,
// which must accept Continuation() before publishing staged results.
class ForwardedDialogAction
{
public:
    bool Initialize(HWND window, const wchar_t* context, const wchar_t* paletteLabel,
        unsigned paletteCommand, DialogActionWindow::CommandLookup command, DialogActionWindow::AdapterLookup adapter,
        DialogActionWindow::Snapshot snapshot, DialogActionWindow::Availability available,
        DialogActionWindow::ExtraKey extra = {})
    {
        Owner = window; Context = context; Lookup = command;
        const auto connection = GetConnection();
        if (!connection) return true;
        return Window.Initialize(connection, window, context, paletteLabel, paletteCommand, command, adapter,
            std::move(snapshot), [this, available](unsigned value) { return !Forward && available(value); },
            [this](unsigned value) {
                if (Forward) return SALLY_ACTION_UNAVAILABLE;
                Ticket = Window.BeginModal();
                if (!Ticket) return SALLY_ACTION_UNAVAILABLE;
                struct Invocation
                {
                    ForwardedDialogAction& Self;
                    ~Invocation()
                    {
                        if (Self.Ticket) Self.Window.EndModal(*Self.Ticket);
                        Self.Ticket.reset(); Self.Forward = 0; Self.Consumed = false;
                        Self.Window.Invalidate();
                    }
                } invocation{*this};
                Forward = value; Consumed = Rejected = false;
                SendMessageW(Owner, WM_COMMAND, MAKEWPARAM(value, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(Owner, value)));
                return Rejected ? SALLY_ACTION_STALE_ORIGIN : SALLY_ACTION_OK;
            }, false, std::move(extra));
    }
    bool Route(unsigned command)
    {
        if (!GetConnection() || !Lookup || !Lookup(Context, command)) return false;
        if (Forward == command && !Consumed) { Consumed = true; return false; }
        if (Forward) return true;
        return Window.Route(command);
    }
    bool Continuation()
    {
        if (!GetConnection()) return true;
        if (!Ticket) { Rejected = true; return false; }
        const auto ticket = *Ticket; Ticket.reset();
        if (!Window.EndModal(ticket)) { Rejected = true; return false; }
        return true;
    }
    bool Busy() const { return Forward || Window.Interacting(); }
    DialogActionWindow Window;
private:
    HWND Owner = nullptr;
    const wchar_t* Context = nullptr;
    DialogActionWindow::CommandLookup Lookup = nullptr;
    unsigned Forward = 0;
    bool Consumed = false, Rejected = false;
    std::optional<std::uint64_t> Ticket;
};
}
