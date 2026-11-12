// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "command_actions_context.h"
#include "command_actions_native.h"
#include "plugins/shared/spl_actions.h"
#include "common/commands/CommandSearch.h"
#include "common/commands/CompositionChordGuard.h"
#include "common/commands/CompositionNativeInput.h"
#include "menu.h"
#include "shellib.h"
#include <atomic>
#include <limits>

namespace sally::commands
{
namespace
{
constexpr wchar_t ContextProperty[] = L"Sally.NativeActionContextV1";
constexpr wchar_t FocusProperty[] = L"Sally.ContextActionFocusV1";
constexpr wchar_t FocusEpochProperty[] = L"Sally.ContextActionFocusEpochV1";
constexpr UINT_PTR EditorCompletionTimer = 0xa104f;
constexpr wchar_t PaletteFocusProperty[] = L"Sally.ContextPaletteFocus.V1";
constexpr wchar_t InputFocusProperty[] = L"Sally.ActionInputFocusV1";
thread_local HWND NativeFocusTransferRoot = nullptr;
struct NativeFocusTransfer
{
    HWND Previous = NativeFocusTransferRoot;
    explicit NativeFocusTransfer(HWND root, bool active = true) { if (active) NativeFocusTransferRoot = root; }
    ~NativeFocusTransfer() { NativeFocusTransferRoot = Previous; }
};
struct EditSelection
{
    HWND Window = nullptr;
    DWORD Start = 0, End = 0;
    explicit EditSelection(HWND window = nullptr)
    {
        wchar_t name[16]{};
        if (window && GetClassNameW(window, name, _countof(name)) && _wcsicmp(name, L"Edit") == 0)
        {
            Window = window;
            SendMessageW(window, EM_GETSEL, reinterpret_cast<WPARAM>(&Start), reinterpret_cast<LPARAM>(&End));
        }
    }
    void Restore(HWND root) const
    {
        if (!Window) return;
        NativeFocusTransfer transfer(root);
        SendMessageW(Window, EM_SETSEL, Start, End);
    }
};
std::atomic<std::uintptr_t> NextCookie{1};
std::uintptr_t Cookie()
{
    auto value = NextCookie.load(std::memory_order_relaxed);
    while (value && value < (std::numeric_limits<std::uintptr_t>::max)())
        if (NextCookie.compare_exchange_weak(value, value + 1, std::memory_order_relaxed)) return value;
    return 0;
}

bool TextWindow(HWND window)
{
    std::wstring name(32, L'\0');
    const int count = GetClassNameW(window, name.data(), static_cast<int>(name.size()));
    if (count <= 0) return false;
    name.resize(count);
    return _wcsicmp(name.c_str(), L"Edit") == 0 || _wcsnicmp(name.c_str(), L"RichEdit", 8) == 0 ||
        _wcsicmp(name.c_str(), L"ComboBox") == 0 || _wcsicmp(name.c_str(), L"ComboBoxEx32") == 0;
}

LRESULT CALLBACK TextComposition(HWND window, UINT message, WPARAM command, LPARAM parameter, UINT_PTR id, DWORD_PTR)
{
    if (ObserveCompositionInput(window, message, command)) return 0;
    if (message == WM_GETDLGCODE && (GetPropW(window, CompositionActiveProperty) || CompositionTerminatorPending(window)))
        return DefSubclassProc(window, message, command, parameter) | DLGC_WANTALLKEYS;
    if (message == WM_KILLFOCUS || message == WM_DESTROY || message == WM_NCDESTROY || message == WM_INPUTLANGCHANGE)
    {
        RemovePropW(window, InputFocusProperty);
        RemovePropW(window, CompositionActiveProperty);
    }
    if (message == WM_SETFOCUS || message == WM_INPUTLANGCHANGE)
        SetPropW(window, InputFocusProperty, reinterpret_cast<HANDLE>(Cookie()));
    const bool focusChange = message == WM_SETFOCUS || message == WM_KILLFOCUS;
    const auto root = GetAncestor(window, GA_ROOT);
    const bool selectionWrite = message == EM_SETSEL || message == CB_SETEDITSEL;
    // Native combo edits select/deselect text synchronously inside focus
    // notifications. Those expected transfers belong to palette presentation;
    // a separate selection write, including background ABA, still revokes intent.
    const bool presentationSelection = selectionWrite && NativeFocusTransferRoot == root;
    const bool textWrite = TextWindow(window) && !presentationSelection &&
        (message == WM_SETTEXT || selectionWrite || message == EM_REPLACESEL || message == CB_SETCURSEL);
    const bool checkWrite = message == BM_SETCHECK;
    const bool paletteFocus = focusChange && GetPropW(GetAncestor(window, GA_ROOT), PaletteFocusProperty);
    if ((!paletteFocus && focusChange) || message == WM_IME_STARTCOMPOSITION || message == WM_IME_ENDCOMPOSITION || textWrite || checkWrite)
        InvalidateContextActionSource(GetAncestor(window, GA_ROOT), !focusChange, message == WM_SETFOCUS);
    if ((!paletteFocus && focusChange) || message == WM_IME_STARTCOMPOSITION || message == WM_IME_ENDCOMPOSITION)
    {
        const auto root = GetAncestor(window, GA_ROOT);
        if (GetPropW(root, FocusEpochProperty))
        {
            const auto epoch = Cookie();
            if (!epoch || !SetPropW(root, FocusEpochProperty, reinterpret_cast<HANDLE>(epoch)))
                RemovePropW(root, FocusEpochProperty);
        }
    }
    // CWindow detaches and restores its original procedure during WM_DESTROY.
    // Remove our outer hook first so that restoration sees the CWindow procedure.
    if (message == WM_DESTROY || message == WM_NCDESTROY) RemoveWindowSubclass(window, TextComposition, id);
    NativeFocusTransfer transfer(root, focusChange);
    return DefSubclassProc(window, message, command, parameter);
}
BOOL CALLBACK WatchText(HWND window, LPARAM value)
{
    bool success = SetWindowSubclass(window, TextComposition, 0x1049, 0) != FALSE;
    if (success && !GetPropW(window, InputFocusProperty))
    {
        const auto cookie = Cookie();
        success = cookie && SetPropW(window, InputFocusProperty, reinterpret_cast<HANDLE>(cookie));
    }
    if (!success && value) *reinterpret_cast<bool*>(value) = false;
    return success;
}

BOOL CALLBACK UnwatchText(HWND window, LPARAM)
{
    RemoveWindowSubclass(window, TextComposition, 0x1049);
    RemovePropW(window, InputFocusProperty);
    RemovePropW(window, CompositionActiveProperty);
    RemovePropW(window, CompositionTerminatorProperty);
    return TRUE;
}

bool TextKey(Chord chord)
{
    const auto modifiers = chord.Modifiers & ~Extended;
    if (modifiers == Control || modifiers == (Control | Shift))
        switch (chord.Key)
        {
        case 'A': case 'C': case 'V': case 'X': case 'Z': case 'Y':
        case VK_INSERT: case VK_BACK: case VK_DELETE: case VK_LEFT: case VK_RIGHT: case VK_HOME: case VK_END:
            return true;
        }
    if (modifiers == Shift && (chord.Key == VK_INSERT || chord.Key == VK_DELETE)) return true;
    if (modifiers & (Control | Alt)) return false;
    return (chord.Key >= '0' && chord.Key <= 'Z') || (chord.Key >= VK_NUMPAD0 && chord.Key <= VK_DIVIDE) ||
        (chord.Key >= VK_OEM_1 && chord.Key <= VK_OEM_102) || chord.Key == VK_SPACE || chord.Key == VK_BACK ||
        chord.Key == VK_RETURN || chord.Key == VK_INSERT || chord.Key == VK_DELETE ||
        (chord.Key >= VK_PRIOR && chord.Key <= VK_DOWN);
}
}

struct NativeActionContext::Impl : std::enable_shared_from_this<Impl>
{
    const std::shared_ptr<ActionDispatcher> Dispatcher;
    const HWND Window;
    const DWORD Thread = GetCurrentThreadId();
    const std::wstring Family;
    const std::uintptr_t WakeCookie = Cookie();
    const std::shared_ptr<std::atomic<std::uint64_t>> InputStamp = std::make_shared<std::atomic<std::uint64_t>>(Cookie());
    NativeContextCallbacks Callbacks;
    Origin Endpoint;
    bool PaletteEnabled = false, PaletteShowing = false;
    std::shared_ptr<MainActionTargets> PaletteTargets;
    NativeActionContext::PalettePresenter PalettePresentation;
    NativeActionContext::MessagePoster EditorPoster;
    bool EditorTimer = false;
    std::optional<ActionRequest> DeferredPalette;
    std::vector<std::wstring> PaletteRecents;
    std::optional<Origin> PaletteOpening;
    HWND PaletteWindow = nullptr;
    struct EditorReturn
    {
        Origin Opening;
        std::uint64_t Input = 0;
        std::shared_ptr<void> OwnerHold;
        std::shared_ptr<std::atomic<bool>> Completed;
        EditSelection Selection;
    };
    std::optional<EditorReturn> PendingEditor;
    std::map<unsigned, std::wstring> Commands;
    std::vector<std::pair<unsigned, unsigned>> ScopedMenuRanges;
    bool ScopedMenuCommand(unsigned command) const
    {
        for (const auto& range : ScopedMenuRanges)
            if (command >= range.first && command < range.second) return true;
        return false;
    }
    bool Closed = false;
    CompositionChordGuard CompositionKeys;
    bool Forward = false;
    unsigned ForwardCommand = 0;
    unsigned Depth = 0;
    UINT CloseMessage = 0;
    WPARAM CloseCommand = 0;
    LPARAM CloseParameter = 0;
    struct MenuFrame;
    std::vector<std::weak_ptr<MenuFrame>> Menus;

    Impl(std::shared_ptr<ActionDispatcher> dispatcher, HWND window, std::wstring family, NativeContextCallbacks callbacks)
        : Dispatcher(std::move(dispatcher)), Window(window), Family(std::move(family)), Callbacks(std::move(callbacks)) {}

    bool Alive() const
    {
        return GetCurrentThreadId() == Thread && !Closed && Window && IsWindow(Window) &&
            GetWindowThreadProcessId(Window, nullptr) == Thread && GetPropW(Window, ContextProperty) == this;
    }
    void Initialize()
    {
        if (!Dispatcher || !WakeCookie || !Callbacks.Context || !Callbacks.CaptureState || !Callbacks.Query || !Callbacks.Execute ||
            GetWindowThreadProcessId(Window, nullptr) != Thread || GetPropW(Window, ContextProperty)) return;
        const auto generation = Dispatcher->Read();
        for (const auto& row : generation->Catalogue->All())
        {
            if (row.second.Adapter > (std::numeric_limits<unsigned>::max)()) continue;
            for (const auto& context : row.second.Contexts)
                if (generation->Catalogue->Graph().IsWithin(context, Family))
                    Commands.emplace(static_cast<unsigned>(row.second.Adapter), row.first);
        }
        const std::weak_ptr<Impl> weak = shared_from_this();
        Endpoint = Dispatcher->Register({Thread,
            [weak](const Origin& origin) { const auto state = weak.lock(); return state && state->Valid(origin); },
            [weak](const Action& action, const Origin& origin)
            {
                const auto state = weak.lock();
                if (!state || !state->Alive()) return Availability{};
                const auto query = state->Callbacks.Query;
                auto available = query(action, origin);
                if (action.OpensPalette && state->PaletteEnabled) available.Enabled = available.Enabled && !state->PaletteShowing && !state->PendingEditor;
                return available;
            },
            [weak](const Action& action, const Origin& origin)
            {
                const auto state = weak.lock();
                if (!state || !state->Alive() || state->PaletteShowing) return false;
                if (action.OpensPalette && state->PaletteEnabled) return state->ShowPalette(origin);
                const auto execute = state->Callbacks.Execute;
                state->Forward = true;
                state->ForwardCommand = static_cast<unsigned>(action.Adapter);
                const bool result = execute(action, origin);
                state->Forward = false;
                return result;
            }}, Family);
        if (!Endpoint.Endpoint || !SetPropW(Window, ContextProperty, this)) { Stop(); return; }
        if (!SetPropW(Window, FocusEpochProperty, reinterpret_cast<HANDLE>(WakeCookie))) { Stop(); return; }
        bool watched = WatchText(Window, 0) != FALSE;
        EnumChildWindows(Window, WatchText, reinterpret_cast<LPARAM>(&watched));
        if (!watched) Stop();
    }
    Origin Capture()
    {
        if (!Alive()) return {};
        Invocation invocation(shared_from_this());
        const auto captureContext = Callbacks.Context;
        const auto captureState = Callbacks.CaptureState;
        const auto captureTarget = Callbacks.CaptureContinuationTarget;
        const auto context = PaletteOpening ? PaletteOpening->Context : captureContext();
        const auto providerState = captureState();
        auto origin = Dispatcher->SetContext(Endpoint.Endpoint, Thread, context);
        if (!origin.Endpoint) return {};
        origin.ProviderState = providerState;
        origin.InputModifiers = ((GetKeyState(VK_CONTROL) & 0x8000) ? Control : 0) |
            ((GetKeyState(VK_SHIFT) & 0x8000) ? Shift : 0) | ((GetKeyState(VK_MENU) & 0x8000) ? Alt : 0);
        const HWND focus = PaletteOpening ? reinterpret_cast<HWND>(PaletteOpening->FocusWindow) : GetFocus() ? GetFocus() : Window;
        if (!WatchText(focus, 0)) return {};
        if (focus != Window && !IsChild(Window, focus)) return {};
        auto cookie = reinterpret_cast<std::uintptr_t>(GetPropW(focus, FocusProperty));
        if (!cookie)
        {
            cookie = Cookie();
            if (!cookie || !SetPropW(focus, FocusProperty, reinterpret_cast<HANDLE>(cookie))) return {};
        }
        origin.ContextGeneration = reinterpret_cast<std::uintptr_t>(GetPropW(Window, FocusEpochProperty));
        if (!origin.ContextGeneration) return {};
        origin.FocusWindow = reinterpret_cast<std::uintptr_t>(focus);
        origin.FocusGeneration = cookie;
        if (captureTarget) origin.ContinuationTarget = captureTarget();
        return Alive() ? origin : Origin{};
    }
    bool Valid(const Origin& origin)
    {
        const bool ownPalette = PaletteOpening && PaletteWindow && IsWindow(PaletteWindow) &&
            GetWindow(PaletteWindow, GW_OWNER) == Window && GetPropW(PaletteWindow, SALLY_ACTION_PALETTE_OWNER_PROPERTY) == Window;
        const auto capture = GetCapture();
        if (!Alive() || (!IsWindowEnabled(Window) && !ownPalette) ||
            (capture && (!ownPalette || (capture != PaletteWindow && !IsChild(PaletteWindow, capture)))) ||
            GetPropW(reinterpret_cast<HWND>(origin.FocusWindow), CompositionActiveProperty)) return false;
        auto current = Capture();
        current.Source = origin.Source;
        current.InputModifiers = origin.InputModifiers;
        current.ContinuationTarget = origin.ContinuationTarget; // peer validation belongs to its owner, not this UI thread
        return current.Endpoint && current == origin;
    }
    struct Invocation
    {
        const std::shared_ptr<Impl> State;
        explicit Invocation(std::shared_ptr<Impl> state) : State(std::move(state)) { ++State->Depth; }
        ~Invocation()
        {
            if (--State->Depth == 0)
            {
                if (State->Closed) State->Dispatcher->Retire(State->Endpoint.Endpoint);
                else if (State->CloseMessage && State->Alive())
                {
                    PostMessageW(State->Window, ContextActionDispatchMessage, State->WakeCookie, 1);
                }
            }
        }
    };
    bool ShowPalette(const Origin& opening) try
    {
        if (PaletteShowing || PendingEditor || !Valid(opening)) return false;
        Invocation hold(shared_from_this());
        PaletteShowing = true;
        struct ShowingScope { bool& Value; ~ShowingScope() { Value = false; } } showing{PaletteShowing};
        const auto generation = Dispatcher->Read();
        std::vector<NativePaletteItem> items;
        for (const auto& pair : generation->Catalogue->All())
        {
            const auto& action = pair.second;
            if (action.OpensPalette || !generation->Catalogue->Supports(action, opening.Context)) continue;
            const auto label = action.Label.empty() ? LoadStrOwned(action.LabelResource) : action.Label;
            if (label.empty()) continue;
            const auto availability = Dispatcher->Query({action.Id, opening}, Thread);
            SearchRecord record{action.Id, DisplayActionText(label), action.Category.empty() && action.CategoryResource ? LoadStrOwned(action.CategoryResource) : action.Category,
                action.Aliases, availability.Enabled, availability.Reason, action.Provider};
            std::wstring shortcut; std::set<Chord> seen;
            if (const auto found = generation->Bindings->Effective.find(action.Id); found != generation->Bindings->Effective.end())
                for (const auto& binding : found->second)
                    if (generation->Catalogue->Graph().IsWithin(opening.Context, binding.Context) && seen.insert(binding.Key).second)
                    {
                        if (!shortcut.empty()) shortcut += L", ";
                        shortcut += FormatActionChord(binding.Key);
                    }
            items.push_back({std::move(record), std::move(shortcut)});
        }
        if (!Valid(opening) || GetPropW(Window, PaletteFocusProperty)) return false;
        const EditSelection selection(reinterpret_cast<HWND>(opening.FocusWindow));
        PaletteOpening = opening;
        if (!SetPropW(Window, PaletteFocusProperty, this)) { PaletteOpening.reset(); return false; }
        struct PresentationScope
        {
            Impl& State;
            ~PresentationScope()
            {
                if (GetPropW(State.Window, PaletteFocusProperty) == &State) RemovePropW(State.Window, PaletteFocusProperty);
                State.PaletteWindow = nullptr; State.PaletteOpening.reset();
            }
        } scope{*this};
        NativePaletteLifetime lifetime;
        lifetime.Opened = [this](HWND window) {
            PaletteWindow = window;
            return SetPropW(window, SALLY_ACTION_PALETTE_OWNER_PROPERTY, Window) && Valid(*PaletteOpening);
        };
        lifetime.Closed = [this](HWND window) {
            if (GetPropW(window, SALLY_ACTION_PALETTE_OWNER_PROPERTY) == Window) RemovePropW(window, SALLY_ACTION_PALETTE_OWNER_PROPERTY);
            if (PaletteWindow == window) PaletteWindow = nullptr;
        };
        lifetime.Valid = [this, opening] { return Valid(opening); };
        lifetime.Query = [this, opening](const std::wstring& id) { return Dispatcher->Query({id, opening}, Thread); };
        const auto presenter = PalettePresentation;
        const auto chosen = presenter ? presenter(Window, items, PaletteRecents, lifetime) : ShowActionPalette(Window, items, PaletteRecents, lifetime);
        if (!Valid(opening)) return false;
        if (GetActiveWindow() == Window && IsWindowEnabled(Window) && opening.FocusWindow)
        {
            SetFocus(reinterpret_cast<HWND>(opening.FocusWindow));
            if (!Valid(opening)) return false;
            selection.Restore(Window);
        }
        if (chosen.Id.empty()) return true;
        if (std::none_of(items.begin(), items.end(), [&](const NativePaletteItem& item) { return item.Search.Id == chosen.Id; })) return false;
        // Effects run after the modal has closed, against the original exact
        // focus/context and semantic fields. Presentation never recaptures intent.
        PaletteOpening.reset();
        if (GetPropW(Window, PaletteFocusProperty) == this) RemovePropW(Window, PaletteFocusProperty);
        if (chosen.EditShortcut)
        {
            if (!PaletteTargets || !Valid(opening)) return false;
            const auto completed = std::make_shared<std::atomic<bool>>(false);
            PendingEditor = EditorReturn{opening, InputStamp->load(std::memory_order_acquire), std::make_shared<Invocation>(shared_from_this()), completed, selection};
            EditorTimer = SetTimer(Window, EditorCompletionTimer, 200, EditorTimerCallback) != 0;
            if (!EditorTimer) { CancelEditor(); return false; }
            const std::weak_ptr<Impl> weak = shared_from_this();
            const auto poster = EditorPoster;
            if (PaletteTargets->QueueShortcutEdit(Dispatcher->CaptureEndpoint(Endpoint.Endpoint, Thread), chosen.Id, [weak, completed, poster] {
                completed->store(true, std::memory_order_release);
                if (const auto state = weak.lock())
                {
                    if (poster) poster(state->Window, ContextActionDispatchMessage, state->WakeCookie, 2);
                    else PostMessageW(state->Window, ContextActionDispatchMessage, state->WakeCookie, 2);
                }
            })) return true;
            CancelEditor(); return false;
        }
        PaletteShowing = false; // only the chosen post-modal identity may execute now
        auto source = opening; source.Source = ActionSource::Palette;
        source.InputModifiers = 0; // the palette-opening gesture is not a modifier of the chosen operation
        const auto result = Invoke(chosen.Id, source);
        if (result != DispatchResult::Executed) return false;
        PaletteRecents.erase(std::remove(PaletteRecents.begin(), PaletteRecents.end(), chosen.Id), PaletteRecents.end());
        PaletteRecents.insert(PaletteRecents.begin(), chosen.Id);
        if (PaletteRecents.size() > 12) PaletteRecents.resize(12);
        return true;
    }
    catch (...) { CancelEditor(); return false; }
    void CancelEditor()
    {
        if (EditorTimer) KillTimer(Window, EditorCompletionTimer);
        EditorTimer = false; PendingEditor.reset();
    }
    static void CALLBACK EditorTimerCallback(HWND window, UINT, UINT_PTR id, DWORD)
    {
        if (id != EditorCompletionTimer) return;
        try
        {
            const auto raw = static_cast<Impl*>(GetPropW(window, ContextProperty));
            if (!raw || !raw->Alive()) return;
            const auto state = raw->shared_from_this();
            if (state->PendingEditor && state->PendingEditor->Completed->load(std::memory_order_acquire)) state->RestoreEditorFocus();
        }
        catch (...)
        {
            const auto raw = static_cast<Impl*>(GetPropW(window, ContextProperty));
            if (raw && raw->Alive()) raw->CancelEditor();
        }
    }
    void RestoreEditorFocus()
    {
        const auto pending = std::move(PendingEditor); CancelEditor();
        if (!pending || !Alive() || CloseMessage || !PaletteTargets || !PaletteTargets->OwnsForeground() || !IsWindowEnabled(Window) ||
            InputStamp->load(std::memory_order_acquire) != pending->Input) return;
        const auto focus = reinterpret_cast<HWND>(pending->Opening.FocusWindow);
        const auto sameFocus = [&] { return focus && (focus == Window || IsChild(Window, focus)) &&
            reinterpret_cast<std::uintptr_t>(GetPropW(focus, FocusProperty)) == pending->Opening.FocusGeneration; };
        const auto capture = Callbacks.CaptureState;
        if (!sameFocus() || !capture) return;
        const auto fields = capture();
        if (!Alive() || CloseMessage || !sameFocus() || fields != pending->Opening.ProviderState ||
            InputStamp->load(std::memory_order_acquire) != pending->Input || !PaletteTargets->OwnsForeground()) return;
        SetForegroundWindow(Window);
        if (Alive() && !CloseMessage && sameFocus() && GetActiveWindow() == Window && GetForegroundWindow() == Window &&
            InputStamp->load(std::memory_order_acquire) == pending->Input)
        {
            SetFocus(focus);
            if (Alive() && sameFocus() && GetFocus() == focus && InputStamp->load(std::memory_order_acquire) == pending->Input)
                pending->Selection.Restore(Window);
        }
    }
    struct MenuFrame : Invocation
    {
        Origin Source;
        bool Chosen = false;
        explicit MenuFrame(std::shared_ptr<Impl> state) : Invocation(std::move(state)), Source(State->Capture())
        {
            Source.Source = ActionSource::Menu;
        }
        ~MenuFrame()
        {
            if (State->DeferredPalette && State->Alive() && !PostMessageW(State->Window, ContextActionDispatchMessage, State->WakeCookie, 3))
                State->DeferredPalette.reset();
        }
    };
    std::shared_ptr<MenuFrame> CurrentMenu()
    {
        while (!Menus.empty())
        {
            if (auto menu = Menus.back().lock()) return menu;
            Menus.pop_back();
        }
        return {};
    }
    std::wstring ShortcutText(const std::wstring& id) const
    {
        if (!Alive()) return {};
        const auto generation = Dispatcher->Read();
        if (!generation->Bindings) return {};
        const auto bindings = generation->Bindings->Effective.find(id);
        if (bindings == generation->Bindings->Effective.end()) return {};
        std::wstring result;
        std::set<std::wstring> seen;
        for (const auto& binding : bindings->second)
        {
            const auto text = FormatActionChord(binding.Key);
            if (seen.insert(text).second)
            {
                if (!result.empty()) result += L" / ";
                result += text;
            }
        }
        return result;
    }
    void UpdateMenuItem(CMenuPopup& menu, unsigned position, const std::wstring& action,
        const Origin& origin, bool preserveProviderState)
    {
        MENU_ITEM_INFO item{};
        item.Mask = MENU_MASK_TYPE | MENU_MASK_STATE | MENU_MASK_STRING | MENU_MASK_SUBMENU;
        if (!Alive() || !menu.GetItemInfo(position, TRUE, &item) || item.SubMenu || !(item.Type & MENU_TYPE_STRING) ||
            (item.Type & MENU_TYPE_OWNERDRAW)) return;
        const auto availability = Query(action, origin);
        if (!Alive()) return; // a reentrant Query may stop and delete the public context
        menu.EnableItem(position, TRUE, availability.Enabled && (!preserveProviderState || !(item.State & MENU_STATE_GRAYED)));
        if (!preserveProviderState) menu.CheckItem(position, TRUE, availability.Checked);
        std::wstring text(item.StringLen + 1, L'\0');
        item.String = text.data(); item.StringLen = static_cast<DWORD>(text.size());
        if (!menu.GetItemInfo(position, TRUE, &item)) return;
        text.resize(wcslen(text.c_str())); text = text.substr(0, text.find(L'\t'));
        const auto shortcuts = ShortcutText(action);
        if (!shortcuts.empty()) text += L'\t' + shortcuts;
        menu.SetItemTextW(position, TRUE, text.c_str());
    }
    void UpdateMenu(CMenuPopup& menu, const Origin& origin)
    {
        for (int i = 0; Alive() && i < menu.GetItemCount(); ++i)
        {
            MENU_ITEM_INFO item{};
            item.Mask = MENU_MASK_ID | MENU_MASK_SUBMENU;
            if (!menu.GetItemInfo(i, TRUE, &item)) continue;
            if (item.SubMenu) UpdateMenu(*static_cast<CMenuPopup*>(item.SubMenu), origin);
            const auto command = Commands.find(item.ID);
            if (command != Commands.end()) UpdateMenuItem(menu, i, command->second, origin, false);
        }
    }
    DispatchResult Invoke(const std::wstring& id, const Origin& source)
    {
        if (GetCurrentThreadId() != Thread) return DispatchResult::WrongThread;
        if (PaletteShowing) return DispatchResult::Unavailable;
        Invocation invocation(shared_from_this());
        return Dispatcher->Submit({id, source}, GetCurrentThreadId());
    }
    Availability Query(const std::wstring& id, const Origin& source)
    {
        if (GetCurrentThreadId() != Thread) return {};
        Invocation invocation(shared_from_this());
        return Dispatcher->Query({id, source}, GetCurrentThreadId());
    }
    bool Shortcut(Chord chord, bool protectedInput)
    {
        if (!Alive() || protectedInput) return false;
        auto origin = Capture();
        if (!origin.Endpoint) return false;
        const auto generation = Dispatcher->Read();
        if (!generation->Bindings) return false;
        origin.CatalogueGeneration = generation->CatalogueGeneration;
        origin.BindingGeneration = generation->Bindings->Generation;
        origin.Source = ActionSource::Keyboard;
        origin.InputModifiers = chord.Modifiers;
        const auto resolution = generation->Bindings->Resolve(generation->Catalogue->Graph(), origin.Context, chord);
        if (resolution.Kind == ResolutionKind::Unhandled) return false;
        if (resolution.Kind == ResolutionKind::Resolved) Invoke(resolution.ActionId, origin);
        return true;
    }
    bool Post(WPARAM command, LPARAM parameter, ActionSource source)
    {
        if (!Alive() || HIWORD(command) > 1) return false;
        const auto found = Commands.find(LOWORD(command));
        const bool scoped = ScopedMenuCommand(LOWORD(command));
        if (found == Commands.end()) return scoped;
        if (parameter && !IsChild(Window, reinterpret_cast<HWND>(parameter))) return scoped;
        const auto menu = source == ActionSource::Menu && !parameter ? CurrentMenu() : nullptr;
        if (scoped && (!menu || !menu->Chosen)) return true;
        if (menu && !menu->Chosen) return true; // unrelated commands cannot run through a protected menu loop
        auto origin = menu ? menu->Source : Capture();
        origin.Source = source;
        std::uint64_t token = 0;
        if (Dispatcher->Queue({found->second, origin}, &token) == DispatchResult::Queued &&
            !PostMessageW(Window, ContextActionDispatchMessage, WakeCookie, 0))
            Dispatcher->CancelQueued(origin.Endpoint, token);
        return true;
    }
    void Stop()
    {
        if (Closed) return;
        Closed = true;
        CancelEditor(); DeferredPalette.reset();
        if (PaletteWindow && IsWindow(PaletteWindow)) SendMessageW(PaletteWindow, WM_CLOSE, 0, 0);
        if (GetPropW(Window, PaletteFocusProperty) == this) RemovePropW(Window, PaletteFocusProperty);
        if (GetPropW(Window, ContextProperty) == this)
        {
            RemovePropW(Window, ContextProperty);
            UnwatchText(Window, 0);
            EnumChildWindows(Window, UnwatchText, 0);
        }
        Callbacks = {};
        if (Dispatcher && Endpoint.Endpoint)
        {
            Dispatcher->Quiesce(Endpoint.Endpoint, std::chrono::milliseconds(0));
            Dispatcher->Retire(Endpoint.Endpoint);
        }
    }
};

NativeActionContext::NativeActionContext(std::shared_ptr<ActionDispatcher> dispatcher, HWND window,
    const std::wstring& family, NativeContextCallbacks callbacks)
    : State(std::make_shared<Impl>(std::move(dispatcher), window, family, std::move(callbacks))) { State->Initialize(); }
NativeActionContext::~NativeActionContext() { Stop(); }
Origin NativeActionContext::Capture() { return State->Capture(); }
Origin NativeActionContext::RevisionIdentity() const
{
    return State->Alive() ? State->Dispatcher->CaptureEndpoint(State->Endpoint.Endpoint, State->Thread) : Origin{};
}
std::uint64_t NativeActionContext::InputRevision() const
{
    return State->Alive() ? State->InputStamp->load(std::memory_order_acquire) : 0;
}
void NativeActionContext::EnablePalette(std::shared_ptr<MainActionTargets> targets, PalettePresenter presenter, MessagePoster editorPoster)
{
    if (!State->Alive()) return;
    State->PaletteTargets = std::move(targets); State->PalettePresentation = std::move(presenter);
    State->EditorPoster = std::move(editorPoster); State->PaletteEnabled = true;
}
Availability NativeActionContext::Query(const std::wstring& id, const Origin& origin) { return State->Query(id, origin); }
DispatchResult NativeActionContext::Invoke(const std::wstring& id, const Origin& origin) { return State->Invoke(id, origin); }
std::shared_ptr<void> NativeActionContext::HoldContinuation()
{
    const auto state = State;
    return state->Alive() ? std::make_shared<Impl::Invocation>(state) : nullptr;
}
bool NativeActionContext::InvokeShortcut(Chord chord, bool protectedInput) { return State->Shortcut(chord, protectedInput); }
void NativeActionContext::Stop() { State->Stop(); }
bool NativeActionContext::Active() const { return State->Depth != 0; }
void NativeActionContext::InvalidateSource()
{
    const auto state = State;
    if (state->Alive())
    {
        state->InputStamp->store(Cookie(), std::memory_order_release);
        state->Dispatcher->Invalidate(state->Endpoint.Endpoint);
    }
}
std::function<void()> NativeActionContext::SourceInvalidator() const
{
    const auto state = State;
    if (!state->Alive()) return {};
    return [dispatcher = state->Dispatcher, endpoint = state->Endpoint.Endpoint, input = state->InputStamp] {
        input->store(Cookie(), std::memory_order_release);
        dispatcher->Invalidate(endpoint);
    };
}

bool NativeActionContext::Translate(const MSG& message)
{
    const auto state = State;
    const bool key = message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN ||
        message.message == WM_KEYUP || message.message == WM_SYSKEYUP;
    const auto focus = GetFocus();
    const bool composing = key && state->Alive() && state->CompositionKeys.Protect(
        reinterpret_cast<std::uintptr_t>(GetPropW(focus, InputFocusProperty)), static_cast<unsigned>(message.wParam),
        message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN, GetPropW(focus, CompositionActiveProperty) != nullptr,
        ((GetKeyState(VK_CONTROL) | GetKeyState(VK_SHIFT) | GetKeyState(VK_MENU)) & 0x8000) != 0);
    if (!state->Alive() || !IsWindowEnabled(state->Window) || GetCapture() ||
        (message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN) ||
        (message.hwnd != state->Window && !IsChild(state->Window, message.hwnd)) ||
        message.wParam == VK_PROCESSKEY || message.wParam == VK_PACKET || message.wParam == VK_ESCAPE ||
        message.wParam == VK_TAB || message.wParam == VK_APPS ||
        (message.wParam == VK_F10 && (GetKeyState(VK_SHIFT) & 0x8000))) return false;
    const unsigned modifiers = ((GetKeyState(VK_CONTROL) & 0x8000) ? Control : 0) |
        ((GetKeyState(VK_SHIFT) & 0x8000) ? Shift : 0) | ((GetKeyState(VK_MENU) & 0x8000) ? Alt : 0) |
        ((message.lParam & (1L << 24)) ? Extended : 0);
    if (message.wParam == VK_F4 && (modifiers & Alt)) return false;
    Chord chord{static_cast<std::uint16_t>(message.wParam), static_cast<std::uint16_t>(modifiers)};
    const bool text = TextWindow(focus);
    if (composing || (text && (!GetPropW(focus, InputFocusProperty) || TextKey(chord) ||
        ((GetKeyState(VK_RMENU) & 0x8000) && (modifiers & Control))))) return false;
    if (text) WatchText(focus, 0);
    return state->Shortcut(chord, false);
}

bool TrackActionTextComposition(HWND focus) { return focus && WatchText(focus, 0); }
bool ActionTextComposing(HWND focus) { return GetPropW(focus, CompositionActiveProperty) != nullptr; }
std::uintptr_t ActionTextFocusToken(HWND focus) { return reinterpret_cast<std::uintptr_t>(GetPropW(focus, InputFocusProperty)); }

bool NativeActionContext::RouteCommand(WPARAM command, LPARAM parameter)
{
    const auto state = State;
    if (state->Forward && state->ForwardCommand == LOWORD(command) && !HIWORD(command) && !parameter)
    {
        state->Forward = false;
        return false;
    }
    if (HIWORD(command) > 1) return false;
    // Dynamic ordinal IDs are transport-only. Only the captured native menu
    // queue or direct identity invocation may execute their definitions.
    if (state->ScopedMenuCommand(LOWORD(command))) return true;
    const auto found = state->Commands.find(LOWORD(command));
    if (found == state->Commands.end()) return false;
    if (!state->Alive()) return true;
    if (parameter && !IsChild(state->Window, reinterpret_cast<HWND>(parameter))) return false;
    // Real menu choices arrive through the captured queue, then the checked
    // adapter's Forward branch above. Pumped legacy WM_COMMAND cannot bypass it.
    if (state->CurrentMenu()) return true;
    auto origin = state->Capture();
    origin.Source = parameter ? ActionSource::Toolbar : ActionSource::Menu;
    state->Invoke(found->second, origin);
    return true;
}

bool NativeActionContext::HandleMessage(UINT message, WPARAM command, LPARAM parameter)
{
    const auto state = State;
    if (message != ContextActionDispatchMessage) return false;
    if (state->Alive() && command == state->WakeCookie)
    {
        if (parameter == 1 && state->CloseMessage && !state->Depth)
        {
            const auto close = state->CloseMessage;
            state->CloseMessage = 0;
            SendMessageW(state->Window, close, state->CloseCommand, state->CloseParameter);
        }
        else if (parameter == 2)
        {
            if (state->PendingEditor && state->PendingEditor->Completed->load(std::memory_order_acquire)) state->RestoreEditorFocus();
        }
        else if (parameter == 3)
        {
            if (state->DeferredPalette && !state->CurrentMenu())
            {
                auto request = std::move(*state->DeferredPalette); state->DeferredPalette.reset();
                state->Invoke(request.ActionId, request.Source);
            }
        }
        else if (!parameter)
            for (const auto& request : state->Dispatcher->TakeQueued(state->Endpoint.Endpoint, state->Thread))
            {
                const auto action = state->Dispatcher->Read()->Catalogue->Find(request.ActionId);
                if (action && action->OpensPalette && state->CurrentMenu()) state->DeferredPalette = request;
                else state->Invoke(request.ActionId, request.Source);
            }
    }
    return true;
}
bool NativeActionContext::DeferClose(UINT message, WPARAM command, LPARAM parameter)
{
    if (!State->Depth) return false;
    State->CloseMessage = message; State->CloseCommand = command; State->CloseParameter = parameter;
    return true;
}

std::wstring NativeActionContext::ShortcutText(unsigned command) const
{
    return ContextActionShortcutText(State->Window, command);
}
std::wstring NativeActionContext::ShortcutText(const std::wstring& action) const
{
    return State->ShortcutText(action);
}

bool NativeActionContext::ReplaceMenuCommands(unsigned first, unsigned lastExclusive, const std::vector<std::wstring>& actions)
{
    const auto state = State;
    if (!state->Alive() || first >= lastExclusive || lastExclusive > 0x10000u || actions.size() > lastExclusive - first) return false;
    const auto generation = state->Dispatcher->Read();
    for (const auto& id : actions)
    {
        const auto action = generation->Catalogue->Find(id);
        if (!action || std::none_of(action->Contexts.begin(), action->Contexts.end(), [&](const std::wstring& context)
            { return generation->Catalogue->Graph().IsWithin(context, state->Family); })) return false;
    }
    auto commands = state->Commands;
    auto ranges = state->ScopedMenuRanges;
    bool existing = false;
    for (const auto& range : ranges)
    {
        if (range.first == first && range.second == lastExclusive) existing = true;
        else if (first < range.second && range.first < lastExclusive) return false;
    }
    if (!existing)
    {
        // Never steal a static adapter's existing transport ID.
        const auto found = commands.lower_bound(first);
        if (found != commands.end() && found->first < lastExclusive) return false;
        ranges.emplace_back(first, lastExclusive);
    }
    commands.erase(commands.lower_bound(first), commands.lower_bound(lastExclusive));
    for (std::size_t index = 0; index < actions.size(); ++index) commands.emplace(first + static_cast<unsigned>(index), actions[index]);
    state->Commands.swap(commands);
    state->ScopedMenuRanges.swap(ranges);
    return true;
}

void NativeActionContext::UpdateMenu(CMenuPopup& menu)
{
    const auto state = State;
    if (!state->Alive()) return;
    Impl::Invocation scope(state);
    const auto frame = state->CurrentMenu();
    const auto origin = frame ? frame->Source : state->Capture();
    state->UpdateMenu(menu, origin);
}

void NativeActionContext::UpdateShellMenu(CMenuPopup& menu, IContextMenu2* provider, const Origin& origin,
    const wchar_t* (*actionForVerb)(std::wstring_view))
{
    const auto state = State;
    if (!state->Alive() || !provider || !actionForVerb) return;
    Impl::Invocation scope(state);
    for (int i = 0; state->Alive() && i < menu.GetItemCount(); ++i)
    {
        MENU_ITEM_INFO item{};
        item.Mask = MENU_MASK_ID | MENU_MASK_TYPE | MENU_MASK_SUBMENU;
        if (!menu.GetItemInfo(i, TRUE, &item) || item.SubMenu || !(item.Type & MENU_TYPE_STRING) ||
            (item.Type & MENU_TYPE_OWNERDRAW)) continue;
        std::wstring verb;
        AuxGetCommandString(provider, item.ID, GCS_VERBW, NULL, verb);
        if (const auto action = actionForVerb(verb))
            state->UpdateMenuItem(menu, i, action, origin, true);
    }
}

std::shared_ptr<void> HoldContextActionMenu(HWND window)
{
    if (!window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return {};
    const auto raw = static_cast<NativeActionContext::Impl*>(GetPropW(window, ContextProperty));
    if (!raw || !raw->Alive()) return {};
    const auto state = raw->shared_from_this();
    auto frame = std::make_shared<NativeActionContext::Impl::MenuFrame>(state);
    // Drop expired weak owners before adding a live top frame; otherwise each
    // ordinary open/close cycle would retain a make_shared allocation until exit.
    state->Menus.erase(std::remove_if(state->Menus.begin(), state->Menus.end(),
        [](const auto& menu) { return menu.expired(); }), state->Menus.end());
    state->Menus.emplace_back(frame);
    return frame;
}

void InvalidateContextActionSource(HWND window, bool semantic, bool focused)
{
    if (!window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return;
    const auto raw = static_cast<NativeActionContext::Impl*>(GetPropW(window, ContextProperty));
    if (!raw || !raw->Alive()) return;
    const auto state = raw->shared_from_this();
    if (focused) state->CancelEditor(); // a newer explicit return to the source owns focus
    if (semantic) state->InputStamp->store(Cookie(), std::memory_order_release);
    state->Dispatcher->Invalidate(state->Endpoint.Endpoint);
}

HWND ContextActionFocus(HWND window)
{
    if (!window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return nullptr;
    const auto state = static_cast<NativeActionContext::Impl*>(GetPropW(window, ContextProperty));
    return state && state->Alive() && state->PaletteOpening ? reinterpret_cast<HWND>(state->PaletteOpening->FocusWindow) : GetFocus();
}

void CaptureContextActionMenuModifiers(HWND window, unsigned modifiers)
{
    if (!window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return;
    const auto raw = static_cast<NativeActionContext::Impl*>(GetPropW(window, ContextProperty));
    if (!raw || !raw->Alive()) return;
    const auto state = raw->shared_from_this();
    if (const auto menu = state->CurrentMenu())
    {
        menu->Source.InputModifiers = modifiers & (Control | Shift | Alt);
        menu->Chosen = true;
    }
}

bool PostContextActionCommand(HWND window, WPARAM command, LPARAM parameter, ActionSource source)
{
    if (!window || GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return false;
    NativeActionContext::Impl* raw = nullptr;
    for (auto owner = window; owner && GetWindowThreadProcessId(owner, nullptr) == GetCurrentThreadId(); owner = GetParent(owner))
        if ((raw = static_cast<NativeActionContext::Impl*>(GetPropW(owner, ContextProperty)))) break;
    if (!raw) return false;
    const auto state = raw->shared_from_this();
    return state->Post(command, parameter, source);
}

std::wstring ContextActionShortcutText(HWND window, unsigned command)
{
    if (GetWindowThreadProcessId(window, nullptr) != GetCurrentThreadId()) return {};
    const auto raw = static_cast<NativeActionContext::Impl*>(GetPropW(window, ContextProperty));
    if (!raw || !raw->Alive()) return {};
    const auto state = raw->shared_from_this();
    const auto found = state->Commands.find(command);
    if (found == state->Commands.end()) return {};
    return state->ShortcutText(found->second);
}
}
