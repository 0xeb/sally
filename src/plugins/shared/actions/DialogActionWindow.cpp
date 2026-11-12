// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "DialogActionWindow.h"
#include <commctrl.h>
#include <algorithm>
#include <cwchar>
#include <cstring>

namespace sally::plugin_actions
{
namespace
{
constexpr UINT_PTR Subclass = 0x50564441;
constexpr UINT PaletteCommand = 0xeed0;
std::wstring Text(HWND control)
{
    const auto length = GetWindowTextLengthW(control);
    if (length < 0) return {};
    std::wstring text(static_cast<std::size_t>(length) + 1, L'\0');
    const auto copied = GetWindowTextW(control, text.data(), static_cast<int>(text.size()));
    text.resize(copied > 0 ? static_cast<std::size_t>(copied) : 0);
    return text;
}
bool Editable(HWND control)
{
    wchar_t name[32]{}; // compare fixed Win32 protocol class names only
    GetClassNameW(control, name, 32);
    return !_wcsicmp(name, L"Edit") || !_wcsicmp(name, L"RichEdit20W") || !_wcsicmp(name, L"RICHEDIT50W");
}
}

ActionState::Fields DialogActionWindow::Controls(HWND window, std::initializer_list<unsigned> ids)
{
    ActionState::Fields fields;
    for (const auto id : ids)
    {
        const auto control = GetDlgItem(window, id);
        if (!control) { fields.push_back({id, 0, {}}); continue; }
        wchar_t name[32]{};
        GetClassNameW(control, name, 32);
        std::uint64_t value = 1 | (IsWindowEnabled(control) ? 2 : 0) | (IsWindowVisible(control) ? 4 : 0);
        if (!_wcsicmp(name, L"Button")) value |= static_cast<std::uint64_t>(SendMessageW(control, BM_GETCHECK, 0, 0)) << 8;
        if (!_wcsicmp(name, L"ComboBox")) value |= static_cast<std::uint64_t>(static_cast<std::uint32_t>(SendMessageW(control, CB_GETCURSEL, 0, 0))) << 16;
        fields.push_back({id, value, Text(control)});
    }
    return fields;
}
bool DialogActionWindow::Initialize(std::shared_ptr<const ActionConnection> connection, HWND window, const wchar_t* context, const wchar_t* paletteLabel,
    unsigned paletteCommand, CommandLookup byCommand, AdapterLookup byAdapter,
    Snapshot snapshot, Availability available, Execution execute, bool fileDialog, ExtraKey extraKey, bool keyboardHooks, bool livePaletteQueries)
{
    if (Window || !window || !context || !paletteLabel || !byCommand || !byAdapter || !paletteCommand || !snapshot || !available || !execute) return false;
    KeyboardHooks = keyboardHooks;
    Window = window; Root = GetAncestor(window, GA_ROOT); Context = context; PaletteLabel = paletteLabel; FileDialog = fileDialog;
    LookupCommand = std::move(byCommand); LookupAdapter = std::move(byAdapter); PaletteAction = paletteCommand; EligibleKey = std::move(extraKey);
    Read = std::move(snapshot); CanRun = std::move(available); Run = std::move(execute);
    Observe();
    try
    {
        if (!State.Live() || !Endpoint.Initialize(std::move(connection), Root, Context.c_str(), this, Capture, Query, Execute, Changed)) return false;
        InputAlive = std::make_shared<bool>(true);
        Hooks = true;
        RefreshInputs();
        if (InputFailed || !State.Live()) { Close(); return false; }
        SystemMenu = GetSystemMenu(Root, FALSE);
        if (SystemMenu)
        {
            Separator = GetMenuItemCount(SystemMenu);
            if (!AppendMenuW(SystemMenu, MF_SEPARATOR, 0, nullptr)) Separator = -1;
            if (!AppendMenuW(SystemMenu, MF_STRING, PaletteCommand, PaletteLabel.c_str()))
            {
                if (Separator >= 0) DeleteMenu(SystemMenu, Separator, MF_BYPOSITION);
                Separator = -1; SystemMenu = nullptr;
            }
        }
        if (livePaletteQueries && Endpoint.Connected())
        {
            if ((GetPropW(Root, SALLY_ACTION_LIVE_PALETTE_QUERY_PROPERTY) && GetPropW(Root, SALLY_ACTION_LIVE_PALETTE_QUERY_PROPERTY) != Window) ||
                !SetPropW(Root, SALLY_ACTION_LIVE_PALETTE_QUERY_PROPERTY, Window)) { Close(); return false; }
            OwnsLiveQueryMarker = true;
        }
        UpdateMenu();
        return true;
    }
    catch (...) { Close(); return false; }
}
bool DialogActionWindow::SetContext(const wchar_t* context)
{
    if (!context || !State.Live() || !Endpoint.Connected()) return false;
    if (ContextValid && Context == context) return true;
    try
    {
        std::wstring candidate(context);
        if (Endpoint.SetContext(context))
        {
            Context = std::move(candidate); ContextValid = true; Invalidate();
            return true;
        }
    }
    catch (...) {}
    ContextValid = false; Invalidate();
    return false;
}
void DialogActionWindow::Observe() noexcept
{
    if (!State.Live() || !Read) return;
    try
    {
        const auto before = State.Capture();
        State.Observe(Read()); Failed = false;
        if (before != State.Capture() && StateInvalidator) StateInvalidator();
    }
    catch (...) { Invalidate(); Failed = true; }
}
void DialogActionWindow::Invalidate() noexcept
{
    State.Invalidate();
    try { if (StateInvalidator) StateInvalidator(); }
    catch (...) { Failed = true; }
}
bool DialogActionWindow::Available(unsigned command, bool nativeMenu, bool paletteQuery) const
{
    const auto popup = paletteQuery ? GetWindow(Root, GW_ENABLEDPOPUP) : nullptr;
    const bool ownPalette = popup && popup != Root && IsWindowEnabled(popup) &&
        GetWindow(popup, GW_OWNER) == Root && GetPropW(popup, SALLY_ACTION_PALETTE_OWNER_PROPERTY) == Root &&
        OwnsLiveQueryMarker && GetPropW(Root, SALLY_ACTION_LIVE_PALETTE_QUERY_PROPERTY) == Window;
    if (!State.Live() || !ContextValid || Failed || State.Busy() || Composition || Popup || SystemPopup || !IsWindow(Window) ||
        !IsWindowVisible(Window) || ((!IsWindowEnabled(Window) || !IsWindowEnabled(Root)) && !ownPalette) || (!nativeMenu && GetCapture())) return false;
    return command == PaletteAction ? Endpoint.Ready() : CanRun && CanRun(command);
}
bool DialogActionWindow::Route(unsigned command, const SallyActionOriginV1* captured)
{
    if (!LookupCommand) return false;
    const auto action = LookupCommand(Context.c_str(), command);
    if (!action) return false;
    const std::wstring identity = action->Id;
    if (!State.Live() || State.Busy() || Popup || SystemPopup) return true;
    Observe();
    if (!Endpoint.Connected())
    {
        if (command != PaletteAction && Available(command)) Run(command);
        return true;
    }
    SallyActionOriginV1 origin{};
    if (captured) origin = *captured;
    else if (!Endpoint.Capture(SALLY_ACTION_SOURCE_DIRECT, origin)) return true;
    Endpoint.Invoke(identity.c_str(), origin);
    return true;
}
bool DialogActionWindow::CaptureMenu(SallyActionOriginV1& origin)
{
    if (State.Busy() || Popup || SystemPopup) return false;
    Observe();
    const bool captured = Endpoint.Capture(SALLY_ACTION_SOURCE_MENU, origin);
    Popup = captured || !Endpoint.Connected();
    return Popup;
}
std::optional<std::uint64_t> DialogActionWindow::BeginModal()
{
    Observe();
    if (Failed || Popup || SystemPopup) return std::nullopt;
    const auto ticket = State.BeginModal();
    if (ticket && StateInvalidator) StateInvalidator();
    return ticket;
}
bool DialogActionWindow::EndModal(std::uint64_t ticket) noexcept
{
    Observe();
    const bool current = State.EndModal(ticket);
    try { if (StateInvalidator) StateInvalidator(); } catch (...) { Failed = true; }
    return !Failed && current;
}
SallyActionStatusV1 SALLY_ACTION_CALL DialogActionWindow::Capture(void* value, SallyActionStateV1* result)
{
    auto& self = *static_cast<DialogActionWindow*>(value);
    if (!result || result->Size < sizeof(*result) || result->Version != SALLY_ACTIONS_ABI_V1) return SALLY_ACTION_INVALID_ARGUMENT;
    self.Observe();
    if (!self.State.Live()) return SALLY_ACTION_QUIESCING;
    if (!self.ContextValid) return SALLY_ACTION_UNAVAILABLE;
    if (self.Failed) return SALLY_ACTION_OUT_OF_MEMORY;
    const auto token = self.State.Capture();
    std::copy(token.begin(), token.end(), std::begin(result->Values));
    return SALLY_ACTION_OK;
}
SallyActionStatusV1 SALLY_ACTION_CALL DialogActionWindow::Query(void* value, std::uint64_t adapter, const SallyActionOriginV1* origin, SallyActionQueryV1* result)
{
    auto& self = *static_cast<DialogActionWindow*>(value);
    const auto action = self.LookupAdapter(self.Context.c_str(), adapter);
    if (!action) return SALLY_ACTION_MISSING;
    if (!result || result->Size < sizeof(*result) || result->Version != SALLY_ACTIONS_ABI_V1) return SALLY_ACTION_INVALID_ARGUMENT;
    const bool paletteQuery = origin && origin->Size >= SALLY_ACTION_ORIGIN_V1_PREFIX_SIZE && origin->Version == SALLY_ACTIONS_ABI_V1 &&
        origin->Source == SALLY_ACTION_SOURCE_PALETTE && origin->Endpoint == self.Endpoint.Token();
    result->Flags = self.Available(action->Command, false, paletteQuery) ? SALLY_ACTION_AVAILABLE : 0;
    result->ReasonLength = 0;
    return SALLY_ACTION_OK;
}
SallyActionStatusV1 SALLY_ACTION_CALL DialogActionWindow::Execute(void* value, std::uint64_t adapter, const SallyActionOriginV1* origin)
{
    auto& self = *static_cast<DialogActionWindow*>(value);
    const auto action = self.LookupAdapter(self.Context.c_str(), adapter);
    if (!action) return SALLY_ACTION_MISSING;
    if (!origin || origin->Version != SALLY_ACTIONS_ABI_V1 || origin->Size < SALLY_ACTION_ORIGIN_V1_PREFIX_SIZE)
        return SALLY_ACTION_INVALID_ARGUMENT;
    SallyActionOriginV1 copy{};
    std::memcpy(&copy, origin, (std::min<std::size_t>)(origin->Size, sizeof(copy)));
    const auto command = action->Command;
    const auto alive = self.InputAlive;
    if (!self.Available(command)) return SALLY_ACTION_UNAVAILABLE;
    if (!alive || !*alive) return SALLY_ACTION_QUIESCING;
    // Availability may call a provider that pumps its owner thread. Reobserve
    // before effects and compare the copied origin, not a newly captured target.
    self.Observe();
    if (self.Failed || !self.State.Live()) return SALLY_ACTION_UNAVAILABLE;
    const auto current = self.State.Capture();
    if (copy.State.Version != SALLY_ACTIONS_ABI_V1 || copy.State.Size < sizeof(copy.State) ||
        !std::equal(current.begin(), current.end(), std::begin(copy.State.Values))) return SALLY_ACTION_STALE_ORIGIN;
    SallyActionOriginV1 latest{};
    if (!self.Endpoint.Capture(copy.Source, latest)) return SALLY_ACTION_STALE_ORIGIN;
    if (!alive || !*alive) return SALLY_ACTION_QUIESCING;
    if (latest.Connection != copy.Connection || latest.ConnectionGeneration != copy.ConnectionGeneration ||
        latest.Endpoint != copy.Endpoint || latest.EndpointGeneration != copy.EndpointGeneration ||
        latest.CatalogueGeneration != copy.CatalogueGeneration || latest.BindingGeneration != copy.BindingGeneration ||
        !std::equal(std::begin(latest.State.Values), std::end(latest.State.Values), std::begin(copy.State.Values)))
        return SALLY_ACTION_STALE_ORIGIN;
    self.InvocationOriginValid = true;
    self.InvocationOrigin = copy;
    return self.Run(command);
}
bool DialogActionWindow::CopyInvocationOrigin(SallyActionOriginV1& origin) const noexcept
{
    if (!InvocationOriginValid || !State.Live()) return false;
    origin = InvocationOrigin;
    return true;
}

void SALLY_ACTION_CALL DialogActionWindow::Changed(void* value, std::uint64_t) { static_cast<DialogActionWindow*>(value)->UpdateMenu(); }
BOOL CALLBACK DialogActionWindow::Attach(HWND window, LPARAM value)
{
    auto& self = *reinterpret_cast<DialogActionWindow*>(value);
    DWORD_PTR previous = 0;
    if ((GetWindowSubclass(window, Input, Subclass, &previous) && previous != static_cast<DWORD_PTR>(value)) ||
        !SetWindowSubclass(window, Input, Subclass, static_cast<DWORD_PTR>(value))) self.InputFailed = true;
    return TRUE;
}
BOOL CALLBACK DialogActionWindow::Detach(HWND window, LPARAM value)
{
    DWORD_PTR previous = 0;
    if (GetWindowSubclass(window, Input, Subclass, &previous) && previous == static_cast<DWORD_PTR>(value))
    {
        RemovePropW(window, commands::CompositionTerminatorProperty);
        RemovePropW(window, commands::CompositionActiveProperty);
        RemoveWindowSubclass(window, Input, Subclass);
    }
    return TRUE;
}
void DialogActionWindow::SuspendChildInputs() noexcept
{
    if (!Hooks || !Root) return;
    // WinLib replaces its C++ controller by restoring GWLP_WNDPROC. Remove
    // our child layer first, so the next controller never saves a comctl32
    // subclass dispatcher as its native base procedure.
    EnumChildWindows(Root, Detach, reinterpret_cast<LPARAM>(this));
    Composition = nullptr;
    CompositionKeys.Reset();
    Invalidate();
}
void DialogActionWindow::RefreshInputs() noexcept
{
    if (!Hooks || !State.Live() || !Root) return;
    Attach(Root, reinterpret_cast<LPARAM>(this));
    EnumChildWindows(Root, Attach, reinterpret_cast<LPARAM>(this));
    if (InputFailed) Close();
}
LRESULT CALLBACK DialogActionWindow::Input(HWND window, UINT message, WPARAM low, LPARAM high, UINT_PTR id, DWORD_PTR value)
{
    auto& self = *reinterpret_cast<DialogActionWindow*>(value);
    const auto alive = self.InputAlive;
    try
    {
        if (self.InputStarted && (message == WM_KEYDOWN || message == WM_SYSKEYDOWN || message == WM_LBUTTONDOWN || message == WM_RBUTTONDOWN || message == WM_MBUTTONDOWN)) self.InputStarted();
        if (message == WM_IME_STARTCOMPOSITION) { self.Composition = window; self.Invalidate(); }
        if (message == WM_IME_ENDCOMPOSITION && self.Composition == window) { self.Composition = nullptr; self.Invalidate(); }
        if (commands::ObserveCompositionInput(window, message, low)) return 0;
        if (message == WM_KILLFOCUS || message == WM_INPUTLANGCHANGE)
        {
            self.CompositionKeys.Reset();
            if (self.Composition == window) { self.Composition = nullptr; self.Invalidate(); }
        }
        if (message == WM_GETDLGCODE && (self.Composition == window || commands::CompositionTerminatorPending(window)))
            return DefSubclassProc(window, message, low, high) | DLGC_WANTALLKEYS;
        if (message == WM_KEYDOWN || message == WM_SYSKEYDOWN || message == WM_KEYUP || message == WM_SYSKEYUP)
            self.CompositionKeys.Protect(reinterpret_cast<std::uintptr_t>(window), static_cast<unsigned>(low),
                message == WM_KEYDOWN || message == WM_SYSKEYDOWN, self.Composition != nullptr,
                GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0 || GetKeyState(VK_MENU) < 0);
        // A list view treats a delivered Space as a checkbox command. Give the
        // dialog's native system-menu gesture to its root before control handling.
        if (window != self.Root && low == VK_SPACE &&
            (message == WM_SYSKEYDOWN || message == WM_SYSCHAR))
            return SendMessageW(self.Root, message, low, high);
        if (self.KeyboardHooks && (message == WM_KEYDOWN || message == WM_SYSKEYDOWN))
        {
            MSG input{}; input.hwnd = window; input.message = message; input.wParam = low; input.lParam = high;
            if (self.HandleMessage(input)) return 0;
        }
        if (window == self.Root)
        {
            if ((message == WM_CLOSE || (message == WM_COMMAND && (LOWORD(low) == IDOK || LOWORD(low) == IDCANCEL || LOWORD(low) == IDHELP))) && self.State.Busy()) return 0;
            if (message == WM_INITMENUPOPUP && reinterpret_cast<HMENU>(low) == self.SystemMenu)
            {
                if (self.InputStarted) self.InputStarted();
                if (!alive || !*alive) return 0;
                // Settle observations before the host captures an endpoint
                // generation. A newly observed selection must revoke older
                // requests without making this first fresh menu stale.
                self.Observe();
                self.UpdateMenu();
                self.MenuCaptured = self.Available(self.PaletteAction, true) && self.Endpoint.Capture(SALLY_ACTION_SOURCE_MENU, self.MenuOrigin);
                self.MenuToken = self.State.Capture();
                self.SystemPopup = true;
            }
            if (message == WM_UNINITMENUPOPUP) self.SystemPopup = false;
            if (message == WM_SYSCOMMAND && (low & 0xfff0) == PaletteCommand)
            {
                self.SystemPopup = false;
                self.Observe();
                if (self.MenuCaptured && self.State.Matches(self.MenuToken)) self.Route(self.PaletteAction, &self.MenuOrigin);
                self.MenuCaptured = false;
                return 0;
            }
        }
        if (message == WM_DESTROY)
        {
            RemoveWindowSubclass(window, Input, id);
            if (self.Composition == window) { self.Composition = nullptr; self.Invalidate(); }
            if (window == self.Window || window == self.Root) self.Close();
        }
    }
    catch (...) { self.Invalidate(); self.Failed = true; }
    const auto result = DefSubclassProc(window, message, low, high);
    if (alive && *alive && self.State.Live() &&
        ((self.SelectionWrites && message == EM_SETSEL) ||
         (self.DateTimeWrites && message == DTM_SETSYSTEMTIME) ||
         (self.ListSelectionWrites && (message == LB_SETCURSEL || message == LB_SETCARETINDEX || message == CB_SETCURSEL ||
             message == LVM_SETITEMSTATE || message == LVM_SETSELECTIONMARK || message == LVM_SETITEMW ||
             message == LVM_SETITEMTEXTW || message == LVM_INSERTITEMW || message == LVM_DELETEITEM || message == LVM_DELETEALLITEMS)))) self.Observe();
    // DefSubclassProc can synchronously destroy the C++ owner. Keep a separate
    // frame token and check it before touching any member after native dispatch.
    if (alive && *alive && (message == WM_COMMAND || message == WM_NOTIFY) && self.State.Live()) self.Observe();
    return result;
}
bool DialogActionWindow::HandleMessage(const MSG& message) noexcept
{
    try
    {
        if (!Window || !Root || (message.hwnd != Root && !IsChild(Root, message.hwnd))) return false;
        if (message.message == WM_IME_STARTCOMPOSITION) { Composition = message.hwnd; Invalidate(); }
        if (message.message == WM_IME_ENDCOMPOSITION && Composition == message.hwnd) { Composition = nullptr; Invalidate(); }
        const bool key = message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN ||
            message.message == WM_KEYUP || message.message == WM_SYSKEYUP;
        const bool composing = key && CompositionKeys.Protect(reinterpret_cast<std::uintptr_t>(GetFocus()), static_cast<unsigned>(message.wParam),
            message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN, Composition != nullptr,
            GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_SHIFT) < 0 || GetKeyState(VK_MENU) < 0);
        if ((message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN) || !IsWindowVisible(Window)) return false;
        const bool control = GetKeyState(VK_CONTROL) < 0, shift = GetKeyState(VK_SHIFT) < 0, alt = GetKeyState(VK_MENU) < 0;
        const bool extra = EligibleKey && EligibleKey(message.hwnd, static_cast<unsigned>(message.wParam), control, shift, alt);
        const bool protect = Popup || SystemPopup || State.Busy() || composing || GetCapture() ||
            (ProtectedKeys && ProtectedKeys(message.hwnd, static_cast<unsigned>(message.wParam), control, shift, alt)) ||
            (!extra && ProtectedDialogKey(static_cast<unsigned>(message.wParam), control, shift, alt,
                Editable(message.hwnd), false, false, FileDialog));
        if (StateInvalidator) Observe(); // Publish revocation before capturing the first fresh key.
        return (message.message == WM_KEYDOWN || extra) && Endpoint.HandleKey(message.wParam, message.lParam, protect, composing);
    }
    catch (...) { Invalidate(); Failed = true; return true; }
}

std::wstring DialogActionWindow::MenuLabel(unsigned command, const wchar_t* label, const wchar_t* context) const
{
    if (!LookupCommand || !Endpoint.Connected()) return label ? label : L"";
    std::wstring result = label ? label : L"";
    const auto tab = result.find(L'\t');
    if (tab != std::wstring::npos) result.resize(tab);
    const auto action = LookupCommand(context ? context : Context.c_str(), command);
    if (action)
    {
        const std::wstring identity = action->Id;
        const auto key = ContextValid ? Endpoint.Shortcut(identity.c_str(), context) : std::wstring{};
        if (!key.empty()) result += L"\t" + key;
    }
    return result;
}
void DialogActionWindow::UpdateMenu() noexcept
{
    if (!SystemMenu || !IsMenu(SystemMenu) || Popup || SystemPopup) return;
    try
    {
        const auto label = MenuLabel(PaletteAction, PaletteLabel.c_str());
        ModifyMenuW(SystemMenu, PaletteCommand, MF_BYCOMMAND | MF_STRING, PaletteCommand, label.c_str());
        EnableMenuItem(SystemMenu, PaletteCommand, MF_BYCOMMAND | (Available(PaletteAction, true) ? MF_ENABLED : MF_GRAYED));
    }
    catch (...) {}
}
void DialogActionWindow::Close() noexcept
{
    if (OwnsLiveQueryMarker && Root && GetPropW(Root, SALLY_ACTION_LIVE_PALETTE_QUERY_PROPERTY) == Window)
        RemovePropW(Root, SALLY_ACTION_LIVE_PALETTE_QUERY_PROPERTY);
    OwnsLiveQueryMarker = false;
    if (InputAlive) *InputAlive = false;
    InvocationOriginValid = false;
    State.Close(); Endpoint.Close();
    if (Hooks)
    {
        Hooks = false;
        if (Root && IsWindow(Root))
        {
            EnumChildWindows(Root, Detach, reinterpret_cast<LPARAM>(this));
            Detach(Root, reinterpret_cast<LPARAM>(this));
        }
    }
    if (SystemMenu && IsMenu(SystemMenu))
    {
        DeleteMenu(SystemMenu, PaletteCommand, MF_BYCOMMAND);
        MENUITEMINFOW item{}; item.cbSize = sizeof(item); item.fMask = MIIM_FTYPE;
        if (Separator >= 0 && GetMenuItemInfoW(SystemMenu, Separator, TRUE, &item) && item.fType & MFT_SEPARATOR) DeleteMenu(SystemMenu, Separator, MF_BYPOSITION);
    }
    SystemMenu = nullptr; Window = Root = Composition = nullptr; MenuCaptured = Popup = SystemPopup = false;
    CompositionKeys.Reset();
}
}
