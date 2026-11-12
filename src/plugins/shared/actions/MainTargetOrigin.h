// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "ActionConnection.h"
namespace sally::plugin_actions
{
// Capture at the source interaction boundary, before a popup/palette pumps
// messages. The host owns the actual main target and consumes its ticket once.
class MainTargetOrigin
{
public:
    ~MainTargetOrigin() { Reset(); }
    MainTargetOrigin() = default;
    MainTargetOrigin(const MainTargetOrigin&) = delete;
    MainTargetOrigin& operator=(const MainTargetOrigin&) = delete;
    bool Supported() const { return Connection && Connection->Host.CaptureMainTargetOrigin && Connection->Host.PostMainTargetCommand; }
    std::uint64_t Token() const { return Ticket; }
    void Capture()
    {
        Reset(); Connection = GetConnection();
        if (Supported() && Connection->Host.CaptureMainTargetOrigin(Connection->Connection, &Ticket) != SALLY_ACTION_OK) Ticket = 0;
    }
    bool Post(unsigned command)
    {
        const auto ticket = Ticket; Ticket = 0;
        return Supported() && ticket && Connection->Host.PostMainTargetCommand(Connection->Connection, ticket, command) == SALLY_ACTION_OK;
    }
    void Reset()
    {
        const auto ticket = Ticket; Ticket = 0;
        if (Supported() && ticket) Connection->Host.PostMainTargetCommand(Connection->Connection, ticket, UINT32_MAX);
    }
private:
    std::shared_ptr<const ActionConnection> Connection;
    std::uint64_t Ticket = 0;
};
}
