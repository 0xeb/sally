// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "command_actions.h"
#include "splitcbn.h"
#include "splitcbn.rh2"
#include "lang/lang.rh"
#include "../shared/actions/ThreadLifetime.h"
#include <mutex>
#include <cwchar>
namespace sally::split_actions
{
namespace
{
struct Definition { const wchar_t* Context; plugin_actions::DialogActionIdentity Action; };
constexpr Definition Definitions[] = {
    {L"split", {L"split.palette", SALLY_ACTION_ADAPTER_PALETTE, PaletteCommand}},
    {L"split", {L"split.browse-directory", IDC_BUTTON_BROWSE, IDC_BUTTON_BROWSE}},
    {L"split", {L"split.configure", IDC_BUTTON_CONFIG, IDC_BUTTON_CONFIG}},
    {L"combine", {L"combine.palette", SALLY_ACTION_ADAPTER_PALETTE, PaletteCommand}},
    {L"combine", {L"combine.move-up", IDC_BUTTON_UP, IDC_BUTTON_UP}},
    {L"combine", {L"combine.move-down", IDC_BUTTON_DOWN, IDC_BUTTON_DOWN}},
    {L"combine", {L"combine.add", IDC_BUTTON_ADD, IDC_BUTTON_ADD}},
    {L"combine", {L"combine.remove", IDC_BUTTON_REMOVE, IDC_BUTTON_REMOVE}},
    {L"combine", {L"combine.browse-target", IDC_BUTTON_BROWSE2, IDC_BUTTON_BROWSE2}},
    {L"combine", {L"combine.crc", IDC_BUTTON_CRC, IDC_BUTTON_CRC}}};
std::mutex Lifetime;
std::uint64_t Calls = 0;
bool Closing = false;
}
std::optional<plugin_actions::DialogActionIdentity> Command(const wchar_t* context, unsigned command)
{
    if (context) for (const auto& row : Definitions)
        if (!wcscmp(context, row.Context) && row.Action.Command == command) return row.Action;
    return {};
}
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t* context, std::uint64_t adapter)
{
    if (context) for (const auto& row : Definitions)
        if (!wcscmp(context, row.Context) && row.Action.Adapter == adapter) return row.Action;
    return {};
}
Call::Call()
{
    std::lock_guard<std::mutex> lock(Lifetime);
    if (!Closing && Calls != UINT64_MAX) { ++Calls; Active = true; }
}
Call::~Call()
{
    if (Active) { std::lock_guard<std::mutex> lock(Lifetime); --Calls; }
}
bool Release(bool force)
{
    bool active;
    {
        std::lock_guard<std::mutex> lock(Lifetime);
        Closing = true; active = Calls != 0;
        if (active && !force) Closing = false;
    }
    if (active && force) plugin_actions::ViewerThreadLifetime::RetainModuleUntilExit();
    return !active;
}
bool DialogActions::Initialize(HWND window, const wchar_t* context,
    plugin_actions::DialogActionWindow::Snapshot snapshot,
    plugin_actions::DialogActionWindow::Availability available,
    plugin_actions::DialogActionWindow::ExtraKey extra)
{
    Owner = window; Context = context;
    const auto connection = plugin_actions::GetConnection();
    if (!connection) return true;
    const auto label = LangStr(IDS_ACTION_PALETTE);
    return Window.Initialize(connection, window, context, label.c_str(), PaletteCommand, Command, Adapter,
        std::move(snapshot), [this, available](unsigned command) { return !Forward && available(command); },
        [this](unsigned command) {
            if (Forward) return SALLY_ACTION_UNAVAILABLE;
            Ticket = Window.BeginModal();
            if (!Ticket) return SALLY_ACTION_UNAVAILABLE;
            struct Invocation
            {
                DialogActions& Self;
                ~Invocation()
                {
                    if (Self.Ticket) Self.Window.EndModal(*Self.Ticket);
                    Self.Ticket.reset(); Self.Forward = 0; Self.Consumed = false;
                    Self.Window.Invalidate();
                }
            } invocation{*this};
            Forward = command; Consumed = Rejected = false;
            SendMessageW(Owner, WM_COMMAND, MAKEWPARAM(command, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(Owner, command)));
            return Rejected ? SALLY_ACTION_STALE_ORIGIN : SALLY_ACTION_OK;
        }, false, std::move(extra));
}
bool DialogActions::Route(unsigned command)
{
    if (!plugin_actions::GetConnection() || !Command(Context, command)) return false;
    if (Forward == command && !Consumed) { Consumed = true; return false; }
    if (Forward) return true;
    return Window.Route(command);
}
bool DialogActions::Continuation()
{
    if (!plugin_actions::GetConnection()) return true;
    if (!Ticket) { Rejected = true; return false; }
    const auto ticket = *Ticket; Ticket.reset();
    if (!Window.EndModal(ticket)) { Rejected = true; return false; }
    return true;
}
}
