// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ActionConnection.h"

namespace sally::plugin_actions
{
// Main UI thread only. The host retains panel/tab identities; no HWND or borrowed
// path storage crosses the C ABI. The callback executes synchronously under a
// provider lease after the host validates that exact panel again.
class MainPanelOrigin
{
    std::shared_ptr<const ActionConnection> Connection;
    std::uint64_t Ticket = 0;
    bool Required = false;
public:
    MainPanelOrigin() = default;
    ~MainPanelOrigin() { Reset(); }
    MainPanelOrigin(const MainPanelOrigin&) = delete;
    MainPanelOrigin& operator=(const MainPanelOrigin&) = delete;
    bool Guarded() const { return Required; }
    bool Captured() const { return !Required || Ticket != 0; }
    bool SupportsCommands() const { return Required && Connection && Connection->Host.InvokeMainPanelCommand; }
    bool InvokeCommand(const SallyActionMainPanelCommandV1& command)
    {
        const auto ticket = Ticket; Ticket = 0;
        return SupportsCommands() && ticket && Connection->Host.InvokeMainPanelCommand(Connection->Connection, ticket, &command) == SALLY_ACTION_OK;
    }
    void Capture(unsigned panel)
    {
        Reset(); Connection = GetConnection();
        Required = Connection && Connection->Host.CaptureMainPanelOrigin && Connection->Host.InvokeMainPanelOrigin;
        if (Required && Connection->Host.CaptureMainPanelOrigin(Connection->Connection, panel, &Ticket) != SALLY_ACTION_OK) Ticket = 0;
    }
    bool Invoke(SallyActionMainPanelCallbackV1 callback, void* userData)
    {
        if (!callback) { Reset(); return false; }
        const auto ticket = Ticket; Ticket = 0;
        return Required && Connection && ticket && callback &&
            Connection->Host.InvokeMainPanelOrigin(Connection->Connection, ticket, callback, userData) == SALLY_ACTION_OK;
    }
    void Reset() noexcept
    {
        const auto ticket = Ticket; Ticket = 0;
        if (Connection && ticket && Connection->Host.InvokeMainPanelOrigin)
            Connection->Host.InvokeMainPanelOrigin(Connection->Connection, ticket, nullptr, nullptr);
    }
};
}
