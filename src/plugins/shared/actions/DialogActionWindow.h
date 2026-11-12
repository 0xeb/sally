// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "ActionEndpoint.h"
#include "ActionState.h"
#include "DialogKeyPolicy.h"
#include "../../../common/commands/CompositionChordGuard.h"
#include "../../../common/commands/CompositionNativeInput.h"
#include <functional>
#include <initializer_list>

namespace sally::plugin_actions
{
// One instance owns a dialog or active property page. Input hooks and native
// system-menu presentation stay on that endpoint's UI thread.
struct DialogActionIdentity
{
    const wchar_t* Id;
    std::uint64_t Adapter;
    unsigned Command;
};
class DialogActionWindow
{
public:
    using CommandLookup = std::function<std::optional<DialogActionIdentity>(const wchar_t*, unsigned)>;
    using AdapterLookup = std::function<std::optional<DialogActionIdentity>(const wchar_t*, std::uint64_t)>;
    using ExtraKey = std::function<bool(HWND, unsigned, bool, bool, bool)>;
    using Snapshot = std::function<ActionState::Fields()>;
    using Availability = std::function<bool(unsigned)>;
    using Execution = std::function<SallyActionStatusV1(unsigned)>;
    ~DialogActionWindow() { Close(); }
    // Opt in only when CanRun can query through this helper's own modal
    // palette; custom native modal ownership remains protected. Older hosts
    // and providers without the per-window marker retain snapshot queries.
    bool Initialize(std::shared_ptr<const ActionConnection> connection, HWND endpoint, const wchar_t* context, const wchar_t* paletteLabel,
        unsigned paletteCommand, CommandLookup byCommand, AdapterLookup byAdapter,
        Snapshot snapshot, Availability available, Execution execute, bool fileDialog = false, ExtraKey extraKey = {}, bool keyboardHooks = true, bool livePaletteQueries = false);
    void Close() noexcept;
    bool SetContext(const wchar_t* context);
    void Observe() noexcept;
    void SetInputStarted(std::function<void()> callback) { InputStarted = std::move(callback); }
    // A native tool/editor may own additional keys while active. Its priority
    // is stronger than an action binding or an eligible legacy alias.
    void SetProtectedKeys(ExtraKey policy) { ProtectedKeys = std::move(policy); }
    void SetStateInvalidator(std::function<void()> invalidator) { StateInvalidator = std::move(invalidator); }
    void TrackListSelectionWrites() noexcept { ListSelectionWrites = true; }
    void TrackEditSelectionWrites() noexcept { SelectionWrites = true; }
    void TrackDateTimeWrites() noexcept { DateTimeWrites = true; }
    void Invalidate() noexcept;
    bool Route(unsigned command, const SallyActionOriginV1* origin = nullptr);
    bool CaptureMenu(SallyActionOriginV1& origin);
    void EndMenu() { Popup = false; }
    std::optional<std::uint64_t> BeginModal();
    bool EndModal(std::uint64_t ticket) noexcept;
    class ModalOperation
    {
    public:
        explicit ModalOperation(DialogActionWindow& owner) : Owner(owner), Ticket(owner.BeginModal()) {}
        ~ModalOperation() { if (Ticket) Owner.EndModal(*Ticket); }
        ModalOperation(const ModalOperation&) = delete;
        ModalOperation& operator=(const ModalOperation&) = delete;
        explicit operator bool() const { return Ticket.has_value(); }
        bool Finish() noexcept { const auto ticket = Ticket; Ticket.reset(); return ticket && Owner.EndModal(*ticket); }
    private:
        DialogActionWindow& Owner;
        std::optional<std::uint64_t> Ticket;
    };
    bool Busy() const { return State.Busy(); }
    bool Interacting() const { return State.Busy() || Popup || SystemPopup; }
    bool Live() const { return State.Live(); }
    bool Connected() const { return Endpoint.Connected(); }
    bool Ready() const { return Endpoint.Ready(); }
    std::uint64_t Token() const noexcept { return Endpoint.Token(); }
    void SuspendChildInputs() noexcept;
    void RefreshInputs() noexcept;
    class ChildInputTransition
    {
    public:
        explicit ChildInputTransition(DialogActionWindow& owner) : Owner(owner) { Owner.SuspendChildInputs(); }
        ~ChildInputTransition() { Owner.RefreshInputs(); }
        ChildInputTransition(const ChildInputTransition&) = delete;
        ChildInputTransition& operator=(const ChildInputTransition&) = delete;
    private:
        DialogActionWindow& Owner;
    };
    bool HandleMessage(const MSG& message) noexcept;
    bool CopyInvocationOrigin(SallyActionOriginV1& origin) const noexcept;
    std::wstring MenuLabel(unsigned command, const wchar_t* label, const wchar_t* context = nullptr) const;
    static ActionState::Fields Controls(HWND window, std::initializer_list<unsigned> ids);
private:
    static SallyActionStatusV1 SALLY_ACTION_CALL Capture(void*, SallyActionStateV1*);
    static SallyActionStatusV1 SALLY_ACTION_CALL Query(void*, std::uint64_t, const SallyActionOriginV1*, SallyActionQueryV1*);
    static SallyActionStatusV1 SALLY_ACTION_CALL Execute(void*, std::uint64_t, const SallyActionOriginV1*);
    static void SALLY_ACTION_CALL Changed(void*, std::uint64_t);
    static LRESULT CALLBACK Input(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    static BOOL CALLBACK Attach(HWND, LPARAM);
    static BOOL CALLBACK Detach(HWND, LPARAM);
    bool Available(unsigned command, bool nativeMenu = false, bool paletteQuery = false) const;
    void UpdateMenu() noexcept;
    ActionEndpoint Endpoint;
    ActionState State;
    std::shared_ptr<bool> InputAlive;
    HWND Window = nullptr, Root = nullptr, Composition = nullptr;
    commands::CompositionChordGuard CompositionKeys;
    HMENU SystemMenu = nullptr;
    int Separator = -1;
    std::wstring Context, PaletteLabel;
    CommandLookup LookupCommand = nullptr;
    AdapterLookup LookupAdapter = nullptr;
    unsigned PaletteAction = 0;
    ExtraKey EligibleKey, ProtectedKeys;
    std::function<void()> StateInvalidator;
    std::function<void()> InputStarted;
    Snapshot Read;
    Availability CanRun;
    Execution Run;
    bool ListSelectionWrites = false, SelectionWrites = false, DateTimeWrites = false, FileDialog = false, Hooks = false, Failed = false, InputFailed = false, Popup = false, SystemPopup = false, MenuCaptured = false, ContextValid = true, KeyboardHooks = true;
    SallyActionOriginV1 MenuOrigin{}, InvocationOrigin{};
    bool InvocationOriginValid = false;
    bool OwnsLiveQueryMarker = false;
    ActionState::Token MenuToken{};
};
}
