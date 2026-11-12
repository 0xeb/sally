// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "ActionEndpoint.h"
#include <new>
#include <mutex>

namespace sally::plugin_actions
{
struct ActionEndpoint::Cell
{
    std::shared_ptr<const ActionConnection> Connection;
    SallyActionEndpointV1 Target{};
    std::uint64_t Token = 0;
    DWORD Thread = GetCurrentThreadId();
    Cell* Next = nullptr;

    static SallyActionStatusV1 SALLY_ACTION_CALL Capture(void* value, SallyActionStateV1* result) noexcept
    {
        auto& cell = *static_cast<Cell*>(value);
        if (GetCurrentThreadId() != cell.Thread) return SALLY_ACTION_WRONG_THREAD;
        if (!cell.Target.UserData) return SALLY_ACTION_QUIESCING;
        try { return cell.Target.Capture(cell.Target.UserData, result); }
        catch (const std::bad_alloc&) { return SALLY_ACTION_OUT_OF_MEMORY; }
        catch (...) { return SALLY_ACTION_INTERNAL_ERROR; }
    }
    static SallyActionStatusV1 SALLY_ACTION_CALL Query(void* value, std::uint64_t action,
        const SallyActionOriginV1* origin, SallyActionQueryV1* result) noexcept
    {
        auto& cell = *static_cast<Cell*>(value);
        if (GetCurrentThreadId() != cell.Thread) return SALLY_ACTION_WRONG_THREAD;
        if (!cell.Target.UserData) return SALLY_ACTION_QUIESCING;
        try { return cell.Target.Query(cell.Target.UserData, action, origin, result); }
        catch (const std::bad_alloc&) { return SALLY_ACTION_OUT_OF_MEMORY; }
        catch (...) { return SALLY_ACTION_INTERNAL_ERROR; }
    }
    static SallyActionStatusV1 SALLY_ACTION_CALL Execute(void* value, std::uint64_t action,
        const SallyActionOriginV1* origin) noexcept
    {
        auto& cell = *static_cast<Cell*>(value);
        if (GetCurrentThreadId() != cell.Thread) return SALLY_ACTION_WRONG_THREAD;
        if (!cell.Target.UserData) return SALLY_ACTION_QUIESCING;
        try { return cell.Target.Execute(cell.Target.UserData, action, origin); }
        catch (const std::bad_alloc&) { return SALLY_ACTION_OUT_OF_MEMORY; }
        catch (...) { return SALLY_ACTION_INTERNAL_ERROR; }
    }
    static void SALLY_ACTION_CALL Changed(void* value, std::uint64_t generation) noexcept
    {
        auto& cell = *static_cast<Cell*>(value);
        if (GetCurrentThreadId() != cell.Thread || !cell.Target.UserData || !cell.Target.BindingsChanged) return;
        try { cell.Target.BindingsChanged(cell.Target.UserData, generation); }
        catch (...) {}
    }
};

struct ActionEndpoint::Retired
{
    std::mutex Mutex;
    Cell* Head = nullptr;
};
ActionEndpoint::Retired& ActionEndpoint::Retirements()
{
    // No dynamic TLS destructor runs after a worker releases its DLL reference.
    // The SDK connection owns retirement until drain/Disconnect; forced-timeout
    // shutdown retains the DLL and its remaining data until process exit.
    static Retired retired;
    return retired;
}
void ActionEndpoint::Retain(Cell* cell) noexcept
{
    try
    {
        auto& retired = Retirements();
        std::lock_guard<std::mutex> lock(retired.Mutex);
        cell->Next = retired.Head;
        retired.Head = cell;
    }
    catch (...) {} // retain storage even if bookkeeping fails; never free a leased callback
}
void ActionEndpoint::DrainRetired() noexcept
{
    Cell* pending = nullptr;
    try
    {
        auto& retired = Retirements();
        std::lock_guard<std::mutex> lock(retired.Mutex);
        auto** link = &retired.Head;
        while (*link)
        {
            auto* cell = *link;
            if (cell->Thread == GetCurrentThreadId())
            {
                *link = cell->Next;
                cell->Next = pending;
                pending = cell;
            }
            else link = &cell->Next;
        }
    }
    catch (...) { return; }
    // Neither SDK functions nor cell/connection destruction run under the lock.
    while (pending)
    {
        auto* cell = pending;
        pending = cell->Next;
        SallyActionStatusV1 status = SALLY_ACTION_INTERNAL_ERROR;
        try { status = cell->Connection->Host.UnregisterEndpoint(cell->Connection->Connection, cell->Token); }
        catch (...) {}
        if (status == SALLY_ACTION_OK || status == SALLY_ACTION_MISSING) delete cell;
        else Retain(cell);
    }
}
void ActionEndpoint::ConnectionDisconnected(std::uint64_t connection) noexcept
{
    Cell* drained = nullptr;
    try
    {
        auto& retired = Retirements();
        std::lock_guard<std::mutex> lock(retired.Mutex);
        auto** link = &retired.Head;
        while (*link)
        {
            auto* cell = *link;
            if (cell->Connection->Connection == connection)
            {
                *link = cell->Next;
                cell->Next = drained;
                drained = cell;
            }
            else link = &cell->Next;
        }
    }
    catch (...) { return; }
    // Disconnect's host-side drain guarantee covers all owning UI threads.
    while (drained) { auto* cell = drained; drained = cell->Next; delete cell; }
}
ActionEndpoint::ActionEndpoint() = default;
ActionEndpoint::~ActionEndpoint() { Close(); }

std::uint64_t ActionEndpoint::Token() const noexcept { return Callbacks ? Callbacks->Token : 0; }

bool ActionEndpoint::Initialize(std::shared_ptr<const ActionConnection> connection, HWND window,
    const wchar_t* context, void* target, SallyActionCaptureV1 capture,
    SallyActionQueryCallbackV1 query, SallyActionExecuteV1 execute, SallyActionBindingsChangedV1 changed)
{
    if (Callbacks || !context || !target || !capture || !query || !execute) return false;
    DrainRetired();
    Connection = std::move(connection);
    Context = context;
    if (!Connection) return false; // older hosts keep their native dialog commands
    auto cell = std::make_unique<Cell>();
    cell->Connection = Connection;
    auto& original = cell->Target;
    original.Size = sizeof(original); original.Version = SALLY_ACTIONS_ABI_V1;
    original.Window = reinterpret_cast<std::uintptr_t>(window);
    original.Context = Text(Context.c_str());
    original.UserData = target; original.Capture = capture; original.Query = query;
    original.Execute = execute; original.BindingsChanged = changed;
    original.CallbackOriginSize = sizeof(SallyActionOriginV1);
    auto descriptor = original;
    original.Context = {}; // descriptor storage is borrowed only through registration
    descriptor.UserData = cell.get(); descriptor.Capture = Cell::Capture;
    descriptor.Query = Cell::Query; descriptor.Execute = Cell::Execute;
    descriptor.BindingsChanged = Cell::Changed;
    SallyActionStatusV1 status = SALLY_ACTION_INTERNAL_ERROR;
    try { status = Connection->Host.RegisterEndpoint(Connection->Connection, &descriptor, &cell->Token); }
    catch (...) {}
    Callbacks = std::move(cell);
    if (status != SALLY_ACTION_OK || !Callbacks->Token)
    {
        if (Callbacks->Token) Close(); // roll back even a partially admitted registration
        else Callbacks.reset();
        return false;
    }
    return true;
}
void ActionEndpoint::Close() noexcept
{
    if (!Callbacks) return;
    auto* cell = Callbacks.get();
    cell->Target.UserData = nullptr;
    SallyActionStatusV1 status = SALLY_ACTION_INTERNAL_ERROR;
    try { status = Connection->Host.UnregisterEndpoint(Connection->Connection, cell->Token); }
    catch (...) {}
    if (status == SALLY_ACTION_OK || status == SALLY_ACTION_MISSING) Callbacks.reset();
    else
    {
        // No allocation and no synchronous wait while an SDK callback unwinds.
        Retain(Callbacks.release());
    }
}
bool ActionEndpoint::Ready() const { return Callbacks && Callbacks->Token && Callbacks->Target.UserData; }
bool ActionEndpoint::SetContext(const wchar_t* context)
{
    if (!Ready() || !context) return false;
    if (Context == context) return true;
    std::wstring candidate(context);
    if (Connection->Host.SetContext(Connection->Connection, Callbacks->Token, Text(candidate.c_str())) != SALLY_ACTION_OK)
        return false;
    Context.swap(candidate);
    return true;
}
bool ActionEndpoint::Capture(std::uint32_t source, SallyActionOriginV1& origin) const
{
    origin = {}; origin.Size = sizeof(origin); origin.Version = SALLY_ACTIONS_ABI_V1;
    return Ready() && Connection->Host.CaptureOrigin(Connection->Connection, Callbacks->Token, source, &origin) == SALLY_ACTION_OK;
}
SallyActionStatusV1 ActionEndpoint::Invoke(const wchar_t* action, const SallyActionOriginV1& origin) const
{
    return Ready() ? Connection->Host.InvokeAction(Connection->Connection, Callbacks->Token, Text(action), &origin) : SALLY_ACTION_QUIESCING;
}
bool ActionEndpoint::HandleKey(WPARAM key, LPARAM flags, bool protectedInput, bool composing) const
{
    if (protectedInput || composing || !Connection) return false;
    if (!Ready()) return true;
    SallyActionInputV1 input{};
    input.Size = sizeof(input); input.Version = SALLY_ACTIONS_ABI_V1;
    input.Key.VirtualKey = static_cast<std::uint16_t>(key);
    input.Key.Modifiers = (GetKeyState(VK_CONTROL) < 0 ? SALLY_ACTION_MOD_CONTROL : 0) |
        (GetKeyState(VK_SHIFT) < 0 ? SALLY_ACTION_MOD_SHIFT : 0) |
        (GetKeyState(VK_MENU) < 0 ? SALLY_ACTION_MOD_ALT : 0) | ((flags & (1ll << 24)) ? SALLY_ACTION_MOD_EXTENDED : 0);
    if (GetKeyState(VK_RMENU) < 0 && GetKeyState(VK_CONTROL) < 0) input.Flags |= SALLY_ACTION_INPUT_ALTGR;
    if (flags & (1ll << 30)) input.Flags |= SALLY_ACTION_INPUT_REPEAT;
    std::uint32_t disposition = SALLY_ACTION_SUPPRESSED;
    const auto status = Connection->Host.HandleKey(Connection->Connection, Callbacks->Token, &input, &disposition);
    return (status != SALLY_ACTION_OK && status != SALLY_ACTION_QUEUED) || disposition != SALLY_ACTION_UNHANDLED;
}
std::wstring ActionEndpoint::Shortcut(const wchar_t* action, const wchar_t* context) const
{
    if (!Ready()) return {};
    std::uint32_t required = 0; std::uint64_t generation = 0;
    const auto& host = Connection->Host;
    if (host.FormatShortcut(Connection->Connection, Text(action), Text(context ? context : Context.c_str()),
        nullptr, 0, &required, &generation) != SALLY_ACTION_BUFFER_TOO_SMALL || !required) return {};
    std::wstring result(required, L'\0');
    if (host.FormatShortcut(Connection->Connection, Text(action), Text(context ? context : Context.c_str()),
        reinterpret_cast<std::uint16_t*>(result.data()), required, &required, &generation) != SALLY_ACTION_OK) return {};
    const auto end = result.find(L'\0'); if (end != std::wstring::npos) result.resize(end);
    return result;
}
}
