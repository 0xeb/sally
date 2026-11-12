// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "../shared/actions/ActionEndpoint.h"
#include "../shared/actions/ActionState.h"
#include <vector>
#include <functional>

namespace sally::webviewer
{
constexpr unsigned PaletteCommand = 61000, RefreshCommand = 61001, CloseCommand = 61002;
constexpr UINT DeliverActions = WM_APP + 37;
struct ActionDefinition { const wchar_t* Id; unsigned Command; unsigned Label; };
const ActionDefinition* ActionForCommand(unsigned command);
const ActionDefinition* ActionForAdapter(std::uint64_t adapter);
bool EligibleKey(unsigned key, bool control, bool alt, bool rightAlt, bool composing);

// UI-thread-owned adapter. Browser accelerator callbacks only enqueue owned
// origins; SDK revalidation happens again outside the WebView2 callback.
class ViewerActions
{
public:
    using Fields = plugin_actions::ActionState::Fields;
    using Snapshot = std::function<Fields()>;
    using Availability = std::function<bool(unsigned)>;
    using Execution = std::function<SallyActionStatusV1(unsigned)>;
    ~ViewerActions() { Close(); }
    bool Initialize(HWND window, const wchar_t* context, Snapshot snapshot, Availability available, Execution execute);
    void Close() noexcept;
    void Invalidate() noexcept { State.Invalidate(); }
    bool HandleKey(WPARAM key, LPARAM flags, bool composing);
    bool Route(unsigned command, const SallyActionOriginV1* origin = nullptr);
    bool CaptureMenu(SallyActionOriginV1& origin);
    void Deliver();
    void SetMenuActive(bool active) { MenuActive = active; }
    void UpdateMenu(HMENU menu) noexcept;
    bool Connected() const { return Endpoint.Connected(); }
private:
    static SallyActionStatusV1 SALLY_ACTION_CALL Capture(void*, SallyActionStateV1*);
    static SallyActionStatusV1 SALLY_ACTION_CALL Query(void*, std::uint64_t, const SallyActionOriginV1*, SallyActionQueryV1*);
    static SallyActionStatusV1 SALLY_ACTION_CALL Execute(void*, std::uint64_t, const SallyActionOriginV1*);
    static void SALLY_ACTION_CALL Changed(void*, std::uint64_t);
    void Observe() noexcept;
    bool Available(unsigned command, bool nativeMenu = false) const;
    plugin_actions::ActionEndpoint Endpoint;
    plugin_actions::ActionState State;
    HWND Window = nullptr;
    Snapshot Read;
    Availability CanRun;
    Execution Run;
    struct Pending { unsigned Command; SallyActionOriginV1 Origin; };
    std::vector<Pending> Queue;
    bool Deferring = false, Failed = false, MenuActive = false;
};
class MenuOrigin
{
public:
    void Begin(ViewerActions& actions, bool captured, const SallyActionOriginV1& origin) { Active = Pending = true; Captured = captured; Delivered = false; Origin = origin; if (!++Epoch) ++Epoch; actions.SetMenuActive(true); }
    void End(ViewerActions& actions) { Active = false; actions.SetMenuActive(false); }
    void Clear(std::uintptr_t epoch = 0) { if (!Active && (!epoch || epoch == Epoch)) Pending = Captured = false; }
    std::uintptr_t Generation() const { return Epoch; }
    bool IsActive() const { return Active; }
    bool Route(ViewerActions& actions, unsigned command);
private:
    SallyActionOriginV1 Origin{};
    bool Active = false, Pending = false, Captured = false, Delivered = false;
    std::uintptr_t Epoch = 0;
};
}
