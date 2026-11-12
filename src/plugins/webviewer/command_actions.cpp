// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "command_actions.h"
#include "webviewer.rh2"
#include <algorithm>
#include <climits>

namespace sally::webviewer
{
namespace
{
constexpr ActionDefinition Definitions[] = {
    {L"palette", PaletteCommand, IDS_COMMAND_PALETTE},
    {L"refresh", RefreshCommand, IDS_COMMAND_REFRESH},
    {L"close", CloseCommand, IDS_COMMAND_CLOSE},
    {L"background.checkerboard", 40001, IDS_SVG_CHECKERBOARD},
    {L"background.light", 40002, IDS_SVG_LIGHT},
    {L"background.dark", 40003, IDS_SVG_DARK}};
}
const ActionDefinition* ActionForCommand(unsigned command)
{
    for (const auto& action : Definitions) if (action.Command == command) return &action;
    return nullptr;
}
const ActionDefinition* ActionForAdapter(std::uint64_t adapter)
{
    return adapter <= UINT_MAX ? ActionForCommand(static_cast<unsigned>(adapter)) : nullptr;
}
bool EligibleKey(unsigned key, bool control, bool alt, bool rightAlt, bool composing)
{
    if (composing || (rightAlt && control)) return false;
    // Browser editing, navigation, cancellation and its own native tool UI keep
    // priority. Ctrl+R and its historically consumed modifier aliases are owned
    // here; ordinary page text must never become a configurable command.
    if ((alt && key == VK_F4) || key == VK_APPS || key == VK_MENU || key == VK_SHIFT || key == VK_CONTROL ||
        key == VK_BACK || key == VK_ESCAPE || key == VK_RETURN || key == VK_TAB || key == VK_PROCESSKEY ||
        key == VK_INSERT || key == VK_DELETE || (key >= VK_PRIOR && key <= VK_DOWN)) return false;
    if (control && (key == 'A' || key == 'C' || key == 'X' || key == 'V' || key == 'Z' || key == 'Y' ||
        key == 'F' || key == 'L' || key == 'O' || key == 'P' || key == 'S')) return false;
    return control || alt || (key >= VK_F1 && key <= VK_F24);
}
bool ViewerActions::Initialize(HWND window, const wchar_t* context, Snapshot snapshot, Availability available, Execution execute)
{
    Window = window; Read = std::move(snapshot); CanRun = std::move(available); Run = std::move(execute);
    const auto connection = plugin_actions::GetConnection();
    if (!connection) return true;
    Observe();
    return !Failed && Endpoint.Initialize(connection, Window, context, this, Capture, Query, Execute, Changed);
}
void ViewerActions::Observe() noexcept
{
    try { if (State.Live() && Read) { State.Observe(Read()); Failed = false; } }
    catch (...) { Failed = true; State.Invalidate(); }
}
bool ViewerActions::Available(unsigned command, bool nativeMenu) const
{
    return State.Live() && !Failed && !State.Busy() && (nativeMenu || (!MenuActive && !GetCapture())) && IsWindow(Window) && IsWindowEnabled(Window) &&
        CanRun && CanRun(command) && (command != PaletteCommand || Endpoint.Ready());
}
SallyActionStatusV1 SALLY_ACTION_CALL ViewerActions::Capture(void* target, SallyActionStateV1* state)
{
    auto& self = *static_cast<ViewerActions*>(target);
    if (!state || state->Size < sizeof(*state) || state->Version != SALLY_ACTIONS_ABI_V1) return SALLY_ACTION_INVALID_ARGUMENT;
    self.Observe();
    if (!self.State.Live()) return SALLY_ACTION_QUIESCING;
    if (self.Failed) return SALLY_ACTION_OUT_OF_MEMORY;
    const auto token = self.State.Capture();
    std::copy(token.begin(), token.end(), std::begin(state->Values));
    return SALLY_ACTION_OK;
}
SallyActionStatusV1 SALLY_ACTION_CALL ViewerActions::Query(void* target, std::uint64_t adapter, const SallyActionOriginV1*, SallyActionQueryV1* result)
{
    auto& self = *static_cast<ViewerActions*>(target);
    if (!result || result->Size < sizeof(*result) || result->Version != SALLY_ACTIONS_ABI_V1) return SALLY_ACTION_INVALID_ARGUMENT;
    const auto action = ActionForAdapter(adapter);
    if (!action) return SALLY_ACTION_MISSING;
    result->Flags = self.Available(action->Command) ? SALLY_ACTION_AVAILABLE : 0;
    result->ReasonLength = 0;
    return SALLY_ACTION_OK;
}
SallyActionStatusV1 SALLY_ACTION_CALL ViewerActions::Execute(void* target, std::uint64_t adapter, const SallyActionOriginV1* origin)
{
    auto& self = *static_cast<ViewerActions*>(target);
    const auto action = ActionForAdapter(adapter);
    if (!action) return SALLY_ACTION_MISSING;
    const auto command = action->Command;
    if (!self.Available(command)) return SALLY_ACTION_UNAVAILABLE;
    if (self.Deferring || command == PaletteCommand)
    {
        if (!origin) return SALLY_ACTION_INVALID_ARGUMENT;
        self.Queue.push_back({command, *origin});
        if (!PostMessageW(self.Window, DeliverActions, 0, 0)) { self.Queue.pop_back(); return SALLY_ACTION_UNAVAILABLE; }
        return SALLY_ACTION_QUEUED;
    }
    return self.Run(command);
}
bool ViewerActions::HandleKey(WPARAM key, LPARAM flags, bool composing)
{
    if (!Connected() || MenuActive || GetCapture() || GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0 || !EligibleKey(static_cast<unsigned>(key), GetKeyState(VK_CONTROL) < 0,
        GetKeyState(VK_MENU) < 0, GetKeyState(VK_RMENU) < 0, composing)) return false;
    Observe();
    struct Scope { bool& Flag; Scope(bool& value) : Flag(value) { Flag = true; } ~Scope() { Flag = false; } } scope(Deferring);
    return Endpoint.HandleKey(key, flags, false, false);
}
bool ViewerActions::Route(unsigned command, const SallyActionOriginV1* captured)
{
    const auto action = ActionForCommand(command);
    if (!action) return false;
    if (!Connected()) return false; // caller retains its older-host implementation
    Observe();
    SallyActionOriginV1 origin{};
    if (captured) origin = *captured;
    else if (!Endpoint.Capture(SALLY_ACTION_SOURCE_DIRECT, origin)) return true;
    Endpoint.Invoke(action->Id, origin);
    return true;
}
bool ViewerActions::CaptureMenu(SallyActionOriginV1& origin)
{
    Observe();
    return Endpoint.Capture(SALLY_ACTION_SOURCE_MENU, origin);
}
void ViewerActions::Deliver()
{
    auto pending = std::move(Queue); Queue.clear();
    for (const auto& item : pending)
    {
        if (!State.Live()) break;
        if (item.Command == PaletteCommand)
        {
            // Outside both the WebView2 accelerator callback and a dispatcher
            // Execute frame. The host revalidates the copied origin again.
            Observe();
            const auto connection = plugin_actions::GetConnection();
            if (connection && Available(PaletteCommand)) connection->Host.ShowPalette(connection->Connection, Endpoint.Token(), &item.Origin);
        }
        else Route(item.Command, &item.Origin);
    }
}
void ViewerActions::UpdateMenu(HMENU menu) noexcept
{
    try
    {
    for (const auto& action : Definitions)
    {
        if (!menu || !Connected()) continue;
        // Preserve each localized menu label and replace only its effective key.
        const int length = GetMenuStringW(menu, action.Command, nullptr, 0, MF_BYCOMMAND);
        if (length <= 0) continue;
        std::wstring label(static_cast<std::size_t>(length) + 1, L'\0');
        label.resize(GetMenuStringW(menu, action.Command, label.data(), static_cast<int>(label.size()), MF_BYCOMMAND));
        label.erase(label.find(L'\t') == std::wstring::npos ? label.size() : label.find(L'\t'));
        const auto shortcut = Endpoint.Shortcut(action.Id);
        if (!shortcut.empty()) label += L"\t" + shortcut;
        ModifyMenuW(menu, action.Command, MF_BYCOMMAND | MF_STRING, action.Command, label.c_str());
        EnableMenuItem(menu, action.Command, MF_BYCOMMAND | (Available(action.Command, true) ? MF_ENABLED : MF_GRAYED));
    }
    }
    catch (...) {}
}
void SALLY_ACTION_CALL ViewerActions::Changed(void* target, std::uint64_t)
{
    auto& self = *static_cast<ViewerActions*>(target);
    self.UpdateMenu(GetMenu(self.Window));
    DrawMenuBar(self.Window);
}
bool MenuOrigin::Route(ViewerActions& actions, unsigned command)
{
    if (!ActionForCommand(command)) return false;
    if (Active) return true; // pumped commands cannot become native choices
    if (Pending)
    {
        if (Captured && !Delivered)
        {
            Delivered = true;
            actions.Route(command, &Origin);
        }
    }
    else actions.Route(command);
    return true;
}
void ViewerActions::Close() noexcept
{
    State.Close(); Queue.clear(); Endpoint.Close(); Window = nullptr;
}
}
