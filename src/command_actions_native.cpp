// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "panel_item_commands.h"
#include "command_actions_native.h"
#include "command_actions_context.h"
#include "command_actions_palette.h"
#include "command_actions_keyboard.h"
#include "ui/IPrompter.h"
#include "command_actions_plugins.h"
#include "plugins/shared/spl_actions.h"
#include "command_actions_resources.h"
#include "common/commands/CommandBindingsConfig.h"
#include "common/commands/CompositionChordGuard.h"
#include "common/commands/CompositionNativeInput.h"
#include "common/commands/CoreActionCatalog.h"
#include "common/commands/CoreViewerEncodings.h"
#include "plugins/shared/actions/DialogKeyPolicy.h"
#include "codetbl.h"
#include "common/commands/PluginMenuActions.h"
#include "cfgdlg.h"
#include "plugins.h"
#include "fileswnd.h"
#include "filesbox.h"
#include "mainwnd.h"
#include "foldertree.h"
#include "editwnd.h"
#include "stswnd.h"
#include "worker.h"
#include "common/CommandLinePathText.h"
#include "common/fsutil.h"
#include "plugin_panel_subject.h"
#include "menu.h"
#include "viewer.h"
#include "usermenu.h"
#include "find.h"
#include "windows_terminal_ui.h"
#include <algorithm>
#include <stdexcept>
#include <atomic>
#include <limits>
#include <optional>
#include <set>

namespace sally::commands
{
void TraceFocus(const std::wstring& text);
bool TraceFocusEnabled();
namespace
{
constexpr wchar_t FocusProperty[] = L"Sally.NamedActionFocusIdentityV1";
constexpr wchar_t PanelMenuProperty[] = L"Sally.NamedActionPanelMenuIdentityV1";
std::atomic<std::uint64_t> NextFocusIdentity{1};
std::atomic<std::uintptr_t> NextTargetCookie{1};
// Opt-in focus/shortcut diagnostics (SALLY_COMMAND_FOCUS_TRACE=1), read through a debugger
// or DBWIN listener. Off by default; nothing is written anywhere.
bool CommandFocusTraceEnabled()
{
#ifdef _DEBUG
    return true;
#else
    static const bool enabled = []
    {
        wchar_t value[2]{};
        return GetEnvironmentVariableW(L"SALLY_COMMAND_FOCUS_TRACE", value, 2) == 1 && value[0] == L'1';
    }();
    return enabled;
#endif
}
void CommandFocusTrace(const std::wstring& text)
{
    if (CommandFocusTraceEnabled())
        OutputDebugStringW((L"Sally command focus: " + text + L"\n").c_str());
}
} // namespace
void TraceFocus(const std::wstring& text) { CommandFocusTrace(text); }
bool TraceFocusEnabled() { return CommandFocusTraceEnabled(); }
namespace
{
const wchar_t* MainFileActionName(MainFileAction action)
{
    switch (action)
    {
    case MainFileAction::Focus: return L"core.find.focus";
    case MainFileAction::View: return L"core.find.view";
    case MainFileAction::AlternateView: return L"core.find.altview";
    case MainFileAction::Edit: return L"core.find.edit";
    case MainFileAction::ViewWith: return L"core.find.view-with";
    case MainFileAction::EditWith: return L"core.find.edit-with";
    case MainFileAction::UserMenu: return L"core.find.usermenu";
    }
    return nullptr;
}
std::uintptr_t TargetCookie()
{
    auto value = NextTargetCookie.load(std::memory_order_relaxed);
    while (value && value < (std::numeric_limits<std::uintptr_t>::max)())
        if (NextTargetCookie.compare_exchange_weak(value, value + 1, std::memory_order_relaxed)) return value;
    return 0;
}
std::wstring WithoutShortcut(const std::wstring& label)
{
    return label.substr(0, label.find(L'\t'));
}

std::wstring KeyName(unsigned key, bool extended)
{
    // These virtual keys have no nonextended counterpart. In particular scan
    // 0x35 without E0 names a printable key on layouts such as French.
    extended = extended || key == VK_DIVIDE || key == VK_APPS;
    const auto scan = MapVirtualKeyExW(key, MAPVK_VK_TO_VSC, GetKeyboardLayout(0));
    const auto parameter = static_cast<LONG>((scan & 0xff) << 16) | (extended ? 1L << 24 : 0);
    std::wstring text(32, L'\0');
    for (;;)
    {
        const int written = GetKeyNameTextW(parameter, text.data(), static_cast<int>(text.size()));
        if (written <= 0)
        {
            // Some keyboard layouts have no scan-code name for F13-F24.
            // Preserve localized OS names where available, then use the standard
            // function-key notation rather than exposing a virtual-key number.
            if (key >= VK_F1 && key <= VK_F24) return L"F" + std::to_wstring(key - VK_F1 + 1);
            return key >= L'0' && key <= L'Z' ? std::wstring(1, static_cast<wchar_t>(key)) : std::to_wstring(key);
        }
        if (static_cast<std::size_t>(written) + 1 < text.size())
        {
            text.resize(written);
            return text;
        }
        text.resize(text.size() * 2);
    }
}

bool TextOwnsChord(Chord chord, bool commandLine = false)
{
    const auto modifiers = chord.Modifiers & ~Extended;
    if (commandLine && ((chord.Key == VK_INSERT && modifiers == (Control | Shift)) || (chord.Key == VK_BACK && modifiers == Shift))) return false;
    if (modifiers == Control || modifiers == (Control | Shift))
    {
        switch (chord.Key)
        {
        case 'A': case 'C': case 'V': case 'X': case 'Z': case 'Y':
        case VK_INSERT: case VK_BACK: case VK_DELETE:
        case VK_LEFT: case VK_RIGHT: case VK_HOME: case VK_END:
            return true;
        }
    }
    if (modifiers == Shift && (chord.Key == VK_INSERT || chord.Key == VK_DELETE))
        return true;
    if (modifiers & (Control | Alt))
        return false;
    switch (chord.Key)
    {
    case VK_BACK: case VK_TAB: case VK_RETURN: case VK_ESCAPE: case VK_SPACE:
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
    case VK_LEFT: case VK_RIGHT: case VK_UP: case VK_DOWN: case VK_PRIOR: case VK_NEXT:
        return true;
    }
    return (chord.Key >= '0' && chord.Key <= 'Z') ||
           (chord.Key >= VK_NUMPAD0 && chord.Key <= VK_DIVIDE) ||
           (chord.Key >= VK_OEM_1 && chord.Key <= VK_OEM_102);
}

bool IsTabCommand(unsigned command)
{
    switch (command)
    {
    case CM_TAB_NEW: case CM_TAB_DUPLICATE: case CM_TAB_CLOSE: case CM_TAB_CLOSEOTHERS:
    case CM_TAB_REOPEN: case CM_TAB_NEXT: case CM_TAB_PREV: case CM_TAB_OPENFOCUSED:
    case CM_TAB_TOGGLEBAR: case CM_TAB_RENAME: case CM_TAB_LOCK: case CM_TAB_MOVELEFT:
    case CM_TAB_MOVERIGHT: case CM_TAB_COLOR: case CM_TAB_SYNCHRONIZE: case CM_TAB_SYNC_STOP: case CM_TAB_SHOWFOLDERS:
    case CM_TAB_SYNC_MARKER: case CM_TAB_SYNC_RETURN: case CM_TAB_SYNC_RETRY: case CM_TAB_TREE: case CM_TAB_PARTNER:
        return true;
    default: return false;
    }
}

bool HasExtendedAlias(unsigned key)
{
    switch (key)
    {
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
    case VK_PRIOR: case VK_NEXT: case VK_LEFT: case VK_RIGHT:
    case VK_UP: case VK_DOWN: case VK_DIVIDE: case VK_RETURN: case VK_APPS:
        return true;
    default:
        return false;
    }
}
}

std::wstring FormatActionChord(Chord chord)
{
    std::wstring result;
    for (const auto pair : {std::pair<unsigned, unsigned>{Control, VK_CONTROL}, {Shift, VK_SHIFT}, {Alt, VK_MENU}})
        if (chord.Modifiers & pair.first)
        {
            result += KeyName(pair.second, false);
            result += L'+';
        }
    result += KeyName(chord.Key, (chord.Modifiers & Extended) != 0);
    return result;
}

struct MainActionTargets::Impl
{
    struct ThreadLease
    {
        HANDLE Handle = nullptr;
        ThreadLease()
        {
            if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &Handle, SYNCHRONIZE, FALSE, 0)) Handle = nullptr;
        }
        ThreadLease(ThreadLease&& other) noexcept : Handle(other.Handle) { other.Handle = nullptr; }
        ~ThreadLease() { if (Handle) CloseHandle(Handle); }
        ThreadLease(const ThreadLease&) = delete;
        ThreadLease& operator=(const ThreadLease&) = delete;
    };
    struct Request
    {
        Origin Source;
        DWORD SourceThread;
        std::wstring Path, Name;
        ThreadLease Owner;
        MainFileAction Action = MainFileAction::Focus;
        int SourceUID = -1, LastIndex = -1;
        MainViewerFindSeed FindSeed;
        std::wstring Choice;
        std::uint32_t Handler = 0xffffffffu;
        std::optional<UserMenuChoice> UserCommand;
        std::vector<UserMenuFile> Files;
        Origin ParentSource; // validation only; never supplies a destination
        std::wstring EditAction;
        std::function<void()> EditorCompleted;
    };
    const HWND Window;
    const DWORD Thread;
    const std::uintptr_t Cookie = TargetCookie();
    const std::shared_ptr<std::atomic<std::uint64_t>> Revision;
    const std::shared_ptr<std::atomic<std::uint64_t>> MenuRevision;
    std::mutex Mutex;
    bool Stopped = false;
    std::uintptr_t NextTicket = 1;
    std::map<std::uintptr_t, Request> Pending;
    std::map<std::uintptr_t, std::wstring> OpenedFiles;
    std::shared_ptr<const Origin> Snapshot;
    std::shared_ptr<const FileChoiceSnapshot> ChoiceSnapshot;
    std::shared_ptr<const NativeUserMenuSnapshot> UserMenuSnapshot;
    std::shared_ptr<const NativeSavedFindSnapshot> SavedFindSnapshot;
    Impl(HWND window, DWORD thread, std::shared_ptr<std::atomic<std::uint64_t>> revision,
        std::shared_ptr<std::atomic<std::uint64_t>> menuRevision)
        : Window(window), Thread(thread), Revision(std::move(revision)), MenuRevision(std::move(menuRevision)) {}
    bool Queue(Request request)
    {
        if (!request.Source.Endpoint || !Window || !Cookie || !request.Owner.Handle) return false;
        if (request.EditAction.empty())
        {
            if (!request.Source.ContinuationTarget || request.Source.ContinuationTarget->ContinuationTarget ||
                (request.Action == MainFileAction::UserMenu ? request.Files.empty() : request.Path.empty()) || !MainFileActionName(request.Action)) return false;
        }
        else if (!request.EditorCompleted || !ValidIdentity(request.EditAction)) return false;
        std::uintptr_t ticket = 0;
        {
            std::lock_guard<std::mutex> lock(Mutex);
            if (Stopped || !NextTicket || NextTicket == (std::numeric_limits<std::uintptr_t>::max)()) return false;
            ticket = NextTicket++;
            Pending.emplace(ticket, std::move(request));
        }
        if (PostMessageW(Window, MainActionTargetMessage, Cookie, static_cast<LPARAM>(ticket))) return true;
        std::lock_guard<std::mutex> lock(Mutex);
        Pending.erase(ticket);
        return false;
    }
};

MainActionTargets::MainActionTargets(HWND window, DWORD thread, std::shared_ptr<std::atomic<std::uint64_t>> revision,
    std::shared_ptr<std::atomic<std::uint64_t>> menuRevision)
    : State(std::make_shared<Impl>(window, thread, std::move(revision), std::move(menuRevision))) {}
MainActionTargets::~MainActionTargets() { Stop(); }
std::shared_ptr<const Origin> MainActionTargets::Read() const { return std::atomic_load(&State->Snapshot); }
std::shared_ptr<const FileChoiceSnapshot> MainActionTargets::Choices() const
{
    const auto choices = std::atomic_load(&State->ChoiceSnapshot);
    const auto revision = State->Revision->load();
    return revision && choices && choices->SourceRevision == revision ? choices : nullptr;
}
void MainActionTargets::PublishChoices(std::shared_ptr<const FileChoiceSnapshot> choices)
{
    const auto state = State;
    if (GetCurrentThreadId() != state->Thread) return;
    std::lock_guard<std::mutex> lock(state->Mutex);
    if (!state->Stopped) std::atomic_store(&state->ChoiceSnapshot, std::move(choices));
}
std::shared_ptr<const NativeUserMenuSnapshot> MainActionTargets::UserMenu() const
{
    const auto snapshot = std::atomic_load(&State->UserMenuSnapshot);
    const auto revision = State->MenuRevision->load();
    return revision && snapshot && snapshot->SourceRevision == revision ? snapshot : nullptr;
}
void MainActionTargets::PublishUserMenu(std::shared_ptr<const NativeUserMenuSnapshot> snapshot)
{
    const auto state = State;
    if (GetCurrentThreadId() != state->Thread) return;
    std::lock_guard<std::mutex> lock(state->Mutex);
    if (!state->Stopped) std::atomic_store(&state->UserMenuSnapshot, std::move(snapshot));
}
std::shared_ptr<const NativeSavedFindSnapshot> MainActionTargets::SavedFind() const
{
    const auto snapshot = std::atomic_load(&State->SavedFindSnapshot);
    // Read the central store only while a live publication exists. A stopped
    // target service remains safe when retained past main-window teardown.
    return snapshot && snapshot->Source == FindOptions.Read() ? snapshot : nullptr;
}
void MainActionTargets::PublishSavedFind(std::shared_ptr<const NativeSavedFindSnapshot> snapshot)
{
    const auto state = State;
    if (GetCurrentThreadId() != state->Thread) return;
    std::lock_guard<std::mutex> lock(state->Mutex);
    if (!state->Stopped) std::atomic_store(&state->SavedFindSnapshot, std::move(snapshot));
}
void MainActionTargets::Wake()
{
    const auto state = State;
    std::lock_guard<std::mutex> lock(state->Mutex);
    if (!state->Stopped) PostMessageW(state->Window, WM_NULL, 0, 0);
}
bool MainActionTargets::RecordFileOpen(std::wstring path) try
{
    const auto state = State;
    if (path.empty() || path.find(L'\0') != std::wstring::npos || !state->Window || !state->Cookie) return false;
    std::uintptr_t ticket = 0;
    {
        std::lock_guard<std::mutex> lock(state->Mutex);
        if (state->Stopped || !state->NextTicket || state->NextTicket == (std::numeric_limits<std::uintptr_t>::max)()) return false;
        ticket = state->NextTicket++;
        state->OpenedFiles.emplace(ticket, std::move(path));
    }
    if (PostMessageW(state->Window, MainActionTargetMessage, state->Cookie, static_cast<LPARAM>(ticket))) return true;
    std::lock_guard<std::mutex> lock(state->Mutex);
    state->OpenedFiles.erase(ticket);
    return false;
}
catch (const std::bad_alloc&) { return false; }
bool MainActionTargets::SettleSavedFind()
{
    if (SavedFind()) return true;
    const auto state = State;
    HWND window;
    {
        std::lock_guard<std::mutex> lock(state->Mutex);
        if (state->Stopped) return false;
        window = state->Window;
    }
    DWORD_PTR ignored = 0;
    if (!SendMessageTimeoutW(window, WM_NULL, 0, 0, SMTO_ABORTIFHUNG, 2000, &ignored)) return false;
    return SavedFind() != nullptr;
}
bool MainActionTargets::QueueUserMenu(const Origin& source, const std::wstring& choice, std::vector<UserMenuFile> files)
{
    const auto snapshot = UserMenu();
    if (!snapshot || snapshot->CatalogueGeneration != source.CatalogueGeneration || files.empty() ||
        std::any_of(files.begin(), files.end(), [](const UserMenuFile& file) { return file.Path.empty() || file.Name.empty(); })) return false;
    const auto row = std::find_if(snapshot->Rows.begin(), snapshot->Rows.end(),
        [&](const UserMenuChoice& value) { return value.Type == UserMenuNode::Command && value.Id == choice && !value.Command.empty(); });
    if (row == snapshot->Rows.end()) return false;
    Impl::Request request{source, GetCurrentThreadId(), {}, {}, {}};
    request.Action = MainFileAction::UserMenu;
    request.Choice = row->Id;
    request.UserCommand = *row;
    request.Files = std::move(files);
    return State->Queue(std::move(request));
}
void MainActionTargets::Suspend() { std::atomic_store(&State->Snapshot, std::shared_ptr<const Origin>{}); }
void MainActionTargets::Publish(std::shared_ptr<const Origin> target)
{
    const auto state = State;
    if (GetCurrentThreadId() != state->Thread) return;
    std::lock_guard<std::mutex> lock(state->Mutex);
    if (!state->Stopped) std::atomic_store(&state->Snapshot, std::move(target));
}
void MainActionTargets::Stop()
{
    const auto state = State;
    decltype(state->Pending) cancelled;
    {
        std::lock_guard<std::mutex> lock(state->Mutex);
        state->Stopped = true;
        cancelled.swap(state->Pending);
        state->OpenedFiles.clear();
        std::atomic_store(&state->ChoiceSnapshot, std::shared_ptr<const FileChoiceSnapshot>{});
        std::atomic_store(&state->UserMenuSnapshot, std::shared_ptr<const NativeUserMenuSnapshot>{});
        std::atomic_store(&state->SavedFindSnapshot, std::shared_ptr<const NativeSavedFindSnapshot>{});
        Suspend();
    }
    for (auto& pair : cancelled)
        if (pair.second.EditorCompleted) try { pair.second.EditorCompleted(); } catch (...) {}
}
bool MainActionTargets::QueueFileFocus(const Origin& source, std::wstring path, std::wstring name, Origin parent)
{
    const auto state = State;
    Impl::Request request{source, GetCurrentThreadId(), std::move(path), std::move(name), {}};
    request.ParentSource = std::move(parent);
    return state->Queue(std::move(request));
}
bool MainActionTargets::QueueFileOpen(const Origin& source, MainFileAction action, std::wstring fileName,
    int sourceUID, int lastIndex, MainViewerFindSeed seed)
{
    if (action != MainFileAction::View && action != MainFileAction::AlternateView && action != MainFileAction::Edit) return false;
    const auto state = State;
    Impl::Request request{source, GetCurrentThreadId(), std::move(fileName), {}, {}};
    request.Action = action;
    request.SourceUID = sourceUID;
    request.LastIndex = lastIndex;
    request.FindSeed = std::move(seed);
    return state->Queue(std::move(request));
}

bool MainActionTargets::QueueShortcutEdit(const Origin& source, std::wstring action, std::function<void()> completed)
{
    Impl::Request request{source, GetCurrentThreadId(), {}, {}, {}};
    request.EditAction = std::move(action); request.EditorCompleted = std::move(completed);
    return State->Queue(std::move(request));
}
bool MainActionTargets::OwnsForeground() const
{
    const auto state = State;
    std::lock_guard<std::mutex> lock(state->Mutex);
    return !state->Stopped && GetForegroundWindow() == state->Window;
}

bool MainActionTargets::QueueFileChoice(const Origin& source, const std::wstring& choice, std::wstring fileName,
    int sourceUID, int lastIndex, MainViewerFindSeed seed)
{
    const auto state = State;
    const auto choices = Choices();
    if (!choices || choices->CatalogueGeneration != source.CatalogueGeneration) return false;
    const auto row = std::find_if(choices->Entries.begin(), choices->Entries.end(),
        [&](const FileChoice& value) { return value.Id == choice; });
    if (row == choices->Entries.end()) return false;
    Impl::Request request{source, GetCurrentThreadId(), std::move(fileName), {}, {}};
    request.Action = row->Kind == FileChoiceKind::View ? MainFileAction::ViewWith : MainFileAction::EditWith;
    request.Choice = row->Id;
    request.Handler = row->Handler;
    request.SourceUID = sourceUID;
    request.LastIndex = lastIndex;
    request.FindSeed = std::move(seed);
    return state->Queue(std::move(request));
}

struct CoreActionHost::Impl : std::enable_shared_from_this<CoreActionHost::Impl>
{
    CompositionChordGuard CompositionKeys;
    CMainWindow& Main;
    const DWORD OwnerThread = GetCurrentThreadId();
    std::shared_ptr<const CommandCatalog> CoreCatalogue;
    std::shared_ptr<const ViewerEncodingSnapshot> EncodingChoices;
    std::vector<FileChoice> FileChoices;
    std::uint64_t FileChoiceRevision = 0, FileChoiceCatalogue = 0;
    WORD FileChoiceLanguage = 0;
    std::shared_ptr<const NativeUserMenuSnapshot> UserMenuChoices;
    std::uint64_t UserMenuRevision = 0, UserMenuCatalogue = 0;
    WORD UserMenuLanguage = 0;
    std::shared_ptr<const CFindOptionsSnapshot> SavedFindSource;
    std::shared_ptr<void> SavedFindObserver;
    std::uint64_t SavedFindCatalogue = 0;
    std::vector<PluginActionSource> ResourceSources;
    struct ResourceDeclaration
    {
        std::uint64_t Instance = 0;
        std::uint64_t Connection = 0;
        std::uint16_t Language = 0;
        std::wstring Path;
        PluginResourceResult Result;
        PluginActionMetadata Metadata;
    };
    std::map<std::wstring, ResourceDeclaration> ResourceDeclarations;
    std::shared_ptr<NativePluginActionService> PluginActions;
    struct PluginTarget
    {
        std::uint64_t Instance;
        std::uint64_t MenuGeneration;
        int Command;
    };
    std::map<std::wstring, PluginTarget> PluginTargets;
    std::vector<LegacyPluginMenuEntry> PluginEntries;
    std::vector<BindingConflict> PluginConflicts;
    std::vector<LegacyBindingIssue> PluginInvalidBindings;
    bool ProfileReady = false;
    bool RebuildingPlugins = false;
    unsigned PluginMenuBatchDepth = 0;
    bool PluginMenuBatchDirty = false;
    BindingSettings Current;
    std::vector<std::wstring> PaletteRecents;
    std::shared_ptr<const CoreActionHost::KeyboardPresenter> KeyboardPresentation;
    BindingMap ActivePreset;
    std::uint64_t MainMenuPolicyRevision = 1;
    void AdvanceMainMenuPolicy() { if (MainMenuPolicyRevision != UINT64_MAX) ++MainMenuPolicyRevision; }
    bool SaveBlocked = false;
    std::shared_ptr<ActionDispatcher> Dispatcher;
    Origin PanelEndpoint;
    std::map<std::wstring, Origin> PanelContexts;
    Origin EditEndpoint;
    Origin CommandLineEndpoint;
    std::map<unsigned, std::wstring> MainCommands;
    std::map<unsigned, DWORD*> Enablers;
    std::map<unsigned, CorePanelTarget> PanelTargets;
    bool ForwardPending = false;
    unsigned ForwardCommand = 0;
    LPARAM ForwardParameter = 0;
    struct MenuFrame;
    std::weak_ptr<MenuFrame> OpeningMenu;
    unsigned InvocationDepth = 0;
    unsigned CommandStateBatchDepth = 0;
    struct CommandStateBatch
    {
        Impl& Owner;
        const bool First;
        explicit CommandStateBatch(Impl& owner) : Owner(owner), First(owner.CommandStateBatchDepth++ == 0) {}
        ~CommandStateBatch() { --Owner.CommandStateBatchDepth; }
    };
    unsigned PaletteDepth = 0;
    struct PaletteFocus
    {
        const std::shared_ptr<Impl> State;
        explicit PaletteFocus(std::shared_ptr<Impl> state) : State(std::move(state)) { ++State->PaletteDepth; }
        ~PaletteFocus() { --State->PaletteDepth; }
    };
    UINT DeferredCloseMessage = 0;
    WPARAM DeferredCloseCommand = 0;
    LPARAM DeferredCloseParameter = 0;
    std::shared_ptr<MainActionTargets> Targets;
    unsigned TargetFrameDepth = 0;
    unsigned TargetDispatchDepth = 0;
    bool TargetsStopped = false;
    bool HistoryDraining = false;

    struct Invocation
    {
        Impl& Owner;
        explicit Invocation(Impl& owner) : Owner(owner) { ++Owner.InvocationDepth; }
        ~Invocation()
        {
            if (--Owner.InvocationDepth == 0 && Owner.DeferredCloseMessage)
            {
                const auto message = Owner.DeferredCloseMessage;
                Owner.DeferredCloseMessage = 0;
                PostMessageW(Owner.Main.HWindow, message, Owner.DeferredCloseCommand, Owner.DeferredCloseParameter);
            }
        }
    };

    struct MenuFrame
    {
        std::shared_ptr<Impl> Owner;
        Invocation Active;
        Origin Source;
        std::shared_ptr<const NativeUserMenuSnapshot> Choices;
        std::shared_ptr<const FileChoiceSnapshot> Files;
        std::shared_ptr<PaletteFocus> TypingHold;
        MenuFrame(std::shared_ptr<Impl> owner, Origin source) : Owner(std::move(owner)), Active(*Owner),
                                                                Source(std::move(source)), Choices(Owner->UserMenuChoices), Files(Owner->Targets->Choices()), TypingHold(std::make_shared<PaletteFocus>(Owner)) {}
    };

    explicit Impl(CMainWindow& main) : Main(main)
    {
        const auto base = MakeCoreCatalog();
        if (!base)
            throw std::logic_error("Invalid core action catalogue");
        auto catalogue = std::make_shared<CommandCatalog>(base->Graph());
        const auto menu = CoreMainMenuActions();
        for (const auto& row : menu)
            if (row.PanelTarget != CorePanelTarget::Active) PanelTargets.emplace(row.Command, row.PanelTarget);
        for (const auto& pair : base->All())
        {
            auto action = pair.second;
            const auto declared = action.Defaults;
            for (auto binding : declared)
                if (HasExtendedAlias(binding.Key.Key))
                {
                    binding.Key.Modifiers |= Extended;
                    if (std::find(action.Defaults.begin(), action.Defaults.end(), binding) == action.Defaults.end())
                        action.Defaults.push_back(std::move(binding));
                }
            if (base->Supports(action, L"core.main.panel") ||
                std::any_of(action.Contexts.begin(), action.Contexts.end(), [](const auto& context)
                            { return context.rfind(L"core.main.panel.", 0) == 0; }))
            {
                MainCommands.emplace(static_cast<unsigned>(action.Adapter), action.Id);
                for (const auto& row : menu)
                    if (row.Command == action.Adapter)
                    {
                        action.LabelResource = row.LabelResource;
                        action.CategoryResource = row.CategoryResource;
                        action.Contexts = {L"core.main"};
                        Enablers.emplace(row.Command, row.Enabler);
                        break;
                    }
            }
            if (!catalogue->Add(std::move(action)))
                throw std::logic_error("Invalid core action metadata");
        }
        for (const auto& row : menu)
        {
            if (!MainCommands.count(row.Command))
            {
                if (const auto canonical = catalogue->Find(row.Id))
                {
                    if (!row.CanonicalCommand || canonical->Adapter != row.CanonicalCommand)
                        throw std::logic_error("Invalid core command alias");
                    MainCommands.emplace(row.Command, row.Id);
                    continue;
                }
                Action action;
                action.Id = row.Id;
                action.LabelResource = row.LabelResource;
                action.CategoryResource = row.CategoryResource;
                action.Contexts = {L"core.main"};
                action.Adapter = row.Command;
                if (!catalogue->Add(std::move(action)))
                    throw std::logic_error("Duplicate core menu identity");
                MainCommands.emplace(row.Command, row.Id);
                Enablers.emplace(row.Command, row.Enabler);
            }
        }
        CoreCatalogue = catalogue;
        Dispatcher = std::make_shared<ActionDispatcher>(std::move(catalogue));
        auto callbacks = EndpointCallbacks{OwnerThread,
            [this](const Origin& origin) { return Valid(origin); },
            [this](const Action& action, const Origin& origin) { return Query(action, origin); },
            [this](const Action& action, const Origin& origin) { return Execute(action, origin); }};
        PanelEndpoint = Dispatcher->Register(callbacks, L"core.main.panel");
        for (const auto* context : {L"core.main.panel.browse", L"core.main.panel.typing", L"core.main.panel.tree", L"core.main.panel.tree.browse", L"core.main.panel.tree.typing"})
            PanelContexts.emplace(context, Dispatcher->Register(callbacks, context));
        EditEndpoint = Dispatcher->Register(callbacks, L"core.main.edit");
        CommandLineEndpoint = Dispatcher->Register(std::move(callbacks), L"core.main.command-line");
        RefreshPreset(true);
    }

    std::optional<NativePluginActionService::MainPanelCapture> CaptureNativePanel(std::uint32_t requested, const std::wstring& pluginOwner = {}) const
    {
        if (GetCurrentThreadId() != OwnerThread || TargetsStopped || !Main.HWindow || !IsWindow(Main.HWindow) ||
            !Main.LeftPanel || !Main.RightPanel || Main.HelpMode || Main.DragMode) return {};
        auto panel = requested == SALLY_ACTION_MAIN_PANEL_LEFT ? Main.LeftPanel :
                     requested == SALLY_ACTION_MAIN_PANEL_RIGHT ? Main.RightPanel : Main.GetActivePanel();
        bool itemContext = true;
        std::shared_ptr<const PanelActionSubject> capturedSubject;
        CPluginData* invokingPlugin = nullptr;
        for (int i = 0; i < Plugins.GetCount(); ++i)
            if (PluginOwnerIdentity(Plugins.Get(i)->DLLName) == PluginOwnerIdentity(pluginOwner)) { invokingPlugin = Plugins.Get(i); break; }
        if (const auto* scope = CPluginPanelSubjectScope::Current(invokingPlugin))
        {
            if (requested == SALLY_ACTION_MAIN_PANEL_SOURCE) panel = scope->Resolve(PANEL_SOURCE);
            if (requested == SALLY_ACTION_MAIN_PANEL_TARGET) panel = scope->Resolve(PANEL_TARGET);
            if (panel == scope->Source) { itemContext = scope->ItemContext; capturedSubject = scope->Subject; }
        }
        else if (requested == SALLY_ACTION_MAIN_PANEL_TARGET && panel) panel = Main.GetOtherPanel(panel);
        if (!panel || panel->SwitchingTab || (Main.FolderTrees && Main.FolderTrees->HasErrorView(panel))) return {};
        const auto generation = Dispatcher->Read();
        NativePluginActionService::MainPanelCapture capture;
        capture.Panel = panel == Main.LeftPanel ? SALLY_ACTION_MAIN_PANEL_LEFT : SALLY_ACTION_MAIN_PANEL_RIGHT;
        capture.PluginOwner = pluginOwner;
        capture.ItemContext = itemContext;
        capture.Subject = capturedSubject ? std::move(capturedSubject) : std::make_shared<const PanelActionSubject>(panel->CaptureActionSubject(atCopy));
        const auto menu = MenuWindowQueue.FindTrackingPopup(Main.HWindow, OwnerThread);
        if (menu)
        {
            auto cookie = reinterpret_cast<std::uintptr_t>(GetPropW(menu, PanelMenuProperty));
            if (!cookie)
            {
                cookie = TargetCookie();
                if (!cookie || !SetPropW(menu, PanelMenuProperty, reinterpret_cast<HANDLE>(cookie))) cookie = 0;
            }
            if (cookie) { capture.NativeMenu = menu; capture.NativeMenuCookie = cookie; }
        }
        capture.MenuBarLoop = Main.MenuBar && Main.MenuBar->IsInMenuLoop();
        if (MainMenuPolicyRevision == UINT64_MAX || !EncodeSettings(Current, capture.BindingPolicy)) return {};
        capture.PolicyRevision = MainMenuPolicyRevision;
        auto& origin = capture.Identity;
        origin = PanelEndpoint;
        origin.CatalogueGeneration = generation->CatalogueGeneration;
        origin.BindingGeneration = generation->Bindings ? generation->Bindings->Generation : 0;
        origin.Panel = panel->ActionInstance;
        origin.Tab = panel->Tabs.ActiveTab().Id;
        origin.StateGeneration = panel->ActionGeneration;
        // Focus/other-panel changes are expected while a native modal form is
        // open. The chosen panel's own instance/tab/semantic epochs stay exact.
        return capture;
    }

    void InitializePluginActions()
    {
        const auto owner = weak_from_this();
        PluginActions = std::make_shared<NativePluginActionService>(Dispatcher, Main.HWindow,
            [owner](const PluginActionSource& source)
            { const auto state = owner.lock(); return state && state->ReplaceResourceSource(source); }, LanguageID ? LanguageID : 0x409);
        PluginActions->SetMainMenuTransport({[owner]() -> std::optional<NativePluginActionService::MainMenuCapture> {
            const auto state = owner.lock();
            if (!state || GetCurrentThreadId() != state->OwnerThread || state->TargetsStopped || !state->Main.NamedActions) return {};
            NativePluginActionService::MainMenuCapture captured;
            if (state->MainMenuPolicyRevision == UINT64_MAX) return {};
            captured.PolicyRevision = state->MainMenuPolicyRevision;
            captured.Source = state->Main.NamedActions->Capture();
            if (!EncodeSettings(state->Current, captured.BindingPolicy)) return {};
            return captured;
        }, [owner](const std::wstring& id, const NativePluginActionService::MainMenuCapture& captured) {
            const auto state = owner.lock();
            if (!state || GetCurrentThreadId() != state->OwnerThread || state->TargetsStopped || !state->Main.NamedActions)
                return DispatchResult::StaleOrigin;
            if (captured.PolicyRevision != state->MainMenuPolicyRevision || state->MainMenuPolicyRevision == UINT64_MAX)
                return DispatchResult::StaleOrigin;
            std::vector<std::uint8_t> policy;
            if (!EncodeSettings(state->Current, policy) || policy != captured.BindingPolicy) return DispatchResult::StaleOrigin;
            auto origin = captured.Source;
            const auto current = state->Main.NamedActions->Capture();
            // Dynamic menus are rebuilt between the initiating command and its
            // deferred popup. Reconcile only catalogue/binding publication IDs;
            // every original panel/tab/focus/state identity must still match,
            // and the profile binding policy must be exactly unchanged.
            origin.CatalogueGeneration = current.CatalogueGeneration;
            origin.BindingGeneration = current.BindingGeneration;
            if (origin != current) return DispatchResult::StaleOrigin;
            origin.Source = ActionSource::Menu;
            return state->Main.NamedActions->Invoke(id, origin);
        }, [targets = Targets] { return targets->Read(); },
        [owner](std::uint32_t panel, const std::wstring& pluginOwner) -> std::optional<NativePluginActionService::MainPanelCapture> {
            const auto state = owner.lock(); return state ? state->CaptureNativePanel(panel, pluginOwner) : std::nullopt;
        }, [owner](const NativePluginActionService::MainPanelCapture& captured, SallyActionMainPanelCallbackV1 callback, void* data) -> SallyActionStatusV1 {
            const auto state = owner.lock();
            if (!state) return SALLY_ACTION_STALE_ORIGIN;
            Invocation invocation(*state); // retain native main ownership through pumping SDK calls
            const auto current = state->CaptureNativePanel(captured.Panel);
            const bool menuSelection = captured.AllowNativeMenuSelection && captured.NativeMenu && captured.NativeMenuCookie && current &&
                current->NativeMenu == captured.NativeMenu && current->NativeMenuCookie == captured.NativeMenuCookie && current->MenuBarLoop == captured.MenuBarLoop;
            if (!current || !state->MainAvailable() || (captured.AllowNativeMenuSelection && !menuSelection) ||
                ((GetCapture() || current->NativeMenu || (state->Main.MenuBar && state->Main.MenuBar->IsInMenuLoop())) && !menuSelection) ||
                (menuSelection && GetCapture() && GetCapture() != captured.NativeMenu) || current->Panel != captured.Panel ||
                current->PolicyRevision != captured.PolicyRevision || current->BindingPolicy != captured.BindingPolicy)
                return SALLY_ACTION_STALE_ORIGIN;
            auto original = captured.Identity;
            original.CatalogueGeneration = current->Identity.CatalogueGeneration;
            original.BindingGeneration = current->Identity.BindingGeneration;
            if (original != current->Identity) return SALLY_ACTION_STALE_ORIGIN;
            auto* panel = captured.Panel == SALLY_ACTION_MAIN_PANEL_LEFT ? state->Main.LeftPanel : state->Main.RightPanel;
            if (!captured.Subject || !panel->ActionSubjectCurrent(*captured.Subject)) return SALLY_ACTION_STALE_ORIGIN;
            CPluginData* plugin = nullptr;
            for (int i = 0; i < Plugins.GetCount(); ++i)
                if (PluginOwnerIdentity(Plugins.Get(i)->DLLName) == PluginOwnerIdentity(captured.PluginOwner)) { plugin = Plugins.Get(i); break; }
            CPluginPanelSubjectScope subject(plugin, panel, captured.Subject, captured.ItemContext);
            return callback(data, captured.Panel);
        }, [owner](std::uint32_t source, const std::wstring& family, unsigned supported, const std::wstring& fsName) -> std::optional<sally::tabs::OperationDestination> {
            const auto state = owner.lock();
            if (!state || GetCurrentThreadId() != state->OwnerThread || state->TargetsStopped) return {};
            CFilesWindow* panel = source == SALLY_ACTION_MAIN_PANEL_LEFT ? state->Main.LeftPanel :
                source == SALLY_ACTION_MAIN_PANEL_RIGHT ? state->Main.RightPanel :
                source == SALLY_ACTION_MAIN_PANEL_TARGET ? state->Main.GetNonActivePanel() : state->Main.GetActivePanel();
            if (!panel) return {};
            return state->Main.GetFolderTrees().CaptureDestination(panel, family, supported,
                [fsName](const sally::tabs::PanelLocation& location) {
                    return location.Kind != sally::tabs::LocationKind::PluginFS || fsName.empty() || _wcsicmp(location.Primary.c_str(), fsName.c_str()) == 0;
                });
        }});
        PluginActions->SetShortcutEditor([owner](HWND editorOwner, const std::wstring& id)
        {
            const auto state = owner.lock();
            return state && GetCurrentThreadId() == state->OwnerThread && !state->TargetsStopped && state->Main.NamedActions &&
                state->Main.NamedActions->EditShortcut(id, editorOwner);
        });
    }

    ~Impl()
    {
        if (PluginActions) PluginActions->StopPublishing();
        // Main-window callbacks are synchronous on this owner thread. All queued
        // requests are cancelled before panel/window members are destroyed.
        for (const auto& entry : PanelContexts)
            if (Dispatcher->Quiesce(entry.second.Endpoint, std::chrono::milliseconds(0)))
                Dispatcher->Retire(entry.second.Endpoint);
        for (auto endpoint : {PanelEndpoint.Endpoint, EditEndpoint.Endpoint, CommandLineEndpoint.Endpoint})
            if (Dispatcher->Quiesce(endpoint, std::chrono::milliseconds(0)))
                Dispatcher->Retire(endpoint);
    }

    BindingMap MakePreset(const CommandCatalog* candidate = nullptr, const BindingSettings* settings = nullptr) const
    {
        BindingMap preset;
        // A recommendation must never displace an existing user/plugin chord,
        // including dormant assignments and legacy migration receipts.
        const auto& store = settings ? *settings : Current;
        const auto& catalogue = candidate ? *candidate : *Dispatcher->Read()->Catalogue;
        preset = CorePanelPreset(catalogue, Configuration.ShiftForHotPaths != FALSE);
        const Chord chord{'P', Control | Shift};
        const auto reservesMain = [&](const Binding& binding) {
            // Viewer/dialog roots can retain this chord independently of main.
            // Preserve an unknown context conservatively until it is declared.
            return binding.Key == chord && (!catalogue.Graph().Contains(binding.Context) ||
                catalogue.Graph().Overlaps(binding.Context, L"core.main"));
        };
        bool occupied = false;
        for (const auto& pair : ResolveLayers(catalogue, preset, store))
            if (pair.first != L"core.command-palette")
                for (const auto& binding : pair.second)
                    if (reservesMain(binding)) occupied = true;
        for (const auto& pair : store.Overrides)
            if (pair.first != L"core.command-palette" && !catalogue.Find(pair.first))
                for (const auto& binding : pair.second)
                    if (reservesMain(binding)) occupied = true;
        for (const auto& pair : store.LegacyPluginBindings)
            if (store.Overrides.find(pair.first) == store.Overrides.end() &&
                DecodeLegacyPluginHotKey(static_cast<std::uint16_t>(pair.second)) == chord) occupied = true;
        for (int index = 0; index < Plugins.GetCount(); ++index)
        {
            const auto plugin = Plugins.Get(index);
            for (int item = 0; item < plugin->MenuItems.Count; ++item)
                if (store.Overrides.find(PluginMenuActionId(plugin->DLLName, plugin->MenuItems[item]->ID)) == store.Overrides.end() &&
                    DecodeLegacyPluginHotKey(static_cast<std::uint16_t>(plugin->MenuItems[item]->HotKey)) == chord) occupied = true;
        }
        if (!occupied) preset[L"core.command-palette"] = {{L"core.main", chord}};
        return preset;
    }

    bool ProtectedMainChord(Chord chord) const
    {
        const auto legacy = EncodeLegacyPluginHotKey(chord);
        if (IsAssignedCommandShellShortcut(legacy))
            return true;
        // Migrated defaults are governed by the named map, including explicit
        // removals. Remaining raw navigation/editing/tool reservations retain
        // priority until their connected family is migrated.
        for (const auto& pair : CoreCatalogue->All())
            for (const auto& binding : pair.second.Defaults)
                if (binding.Key == chord && (CoreCatalogue->Graph().IsWithin(L"core.main.panel", binding.Context) || CoreCatalogue->Graph().IsWithin(binding.Context, L"core.main.panel")))
                    return false;
        for (const auto& action : CorePanelPreset(*CoreCatalogue, Configuration.ShiftForHotPaths != FALSE))
            for (const auto& binding : action.second)
                if (binding.Key == chord) return false;
        return IsLegacySalHotKey(legacy) != FALSE;
    }

    PluginMenuBindingMigration PrepareBindings(const BindingSettings& settings) const
    {
        const auto generation = Dispatcher->Read();
        return PreparePluginMenuBindings(*generation->Catalogue, MakePreset(generation->Catalogue.get(), &settings), settings,
            PluginEntries, [this](Chord chord) { return ProtectedMainChord(chord); });
    }

    bool ReplaceResourceSource(const PluginActionSource& source)
    {
        if (GetCurrentThreadId() != OwnerThread || RebuildingPlugins)
            return false;
        auto sources = ResourceSources;
        const auto owner = PluginOwnerIdentity(source.OwnerKey);
        const auto found = std::find_if(sources.begin(), sources.end(), [&](const PluginActionSource& value)
            { return PluginOwnerIdentity(value.OwnerKey) == owner; });
        if (found == sources.end()) sources.push_back(source);
        else *found = source;
        const auto files = AddFileChoiceActions(*CoreCatalogue, FileChoices, CM_FIND_VIEW_WITH, CM_FIND_EDIT_WITH,
            IDS_FFMENU_FILES_VIEWWITH, IDS_FFMENU_FILES_EDITWITH);
        const auto mainFiles = files ? AddFileChoiceActions(*files, FileChoices, CM_VIEW_WITH, CM_EDIT_WITH,
            IDS_FFMENU_FILES_VIEWWITH, IDS_FFMENU_FILES_EDITWITH, FileChoiceScope::MainPanel) : nullptr;
        const auto menus = mainFiles ? AddUserMenuActions(*mainFiles, UserMenuChoices ? UserMenuChoices->Rows : std::vector<UserMenuChoice>{},
            CM_FIND_USERMENU, IDS_FFMENU_FILES_USERMENU) : nullptr;
        const auto mainMenus = menus ? AddUserMenuActions(*menus, UserMenuChoices ? UserMenuChoices->Rows : std::vector<UserMenuChoice>{},
            CM_USERMENU, IDS_TBTT_USERMENU, UserMenuScope::MainPanel) : nullptr;
        const auto native = mainMenus ? AddSavedFindActions(*mainMenus, SavedFindSource ? SavedFindSource->Actions : std::vector<SavedFindAction>{},
            IDS_FFMENU_FIND_NOW) : nullptr;
        const auto base = native ? AddPluginMenuActions(*native, PluginEntries) : nullptr;
        const auto catalogue = base ? AddPluginResourceActions(*base, sources) : nullptr;
        if (!catalogue) return false;
        auto targets = PluginTargets;
        for (auto it = targets.begin(); it != targets.end();)
            if (!catalogue->Find(it->first)) it = targets.erase(it);
            else ++it;
        if (!AddResourceMenuTargets(sources, targets)) return false;
        auto preset = MakePreset(catalogue.get());
        auto migrated = PreparePluginMenuBindings(*catalogue, preset, Current, PluginEntries,
            [this](Chord chord) { return ProtectedMainChord(chord); });
        if (!Dispatcher->Publish(catalogue, preset, migrated.Runtime, LegacyPluginRetiredBindings(*catalogue, migrated.Store)))
            return false;
        ResourceSources = std::move(sources);
        PluginTargets = std::move(targets);
        ResourceDeclarations.erase(owner); // A new connected declaration revokes cached disk data.
        Current = std::move(migrated.Store);
        ActivePreset = std::move(preset);
        PluginConflicts = std::move(migrated.Conflicts);
        PluginInvalidBindings = std::move(migrated.Invalid);
        PublishFileChoices();
        if (PluginActions) PluginActions->NotifyBindingsChanged();
        return true;
    }

    bool DiscoverResourceSources(std::vector<PluginActionSource>& sources)
    {
        std::set<std::wstring> owners;
        const auto language = static_cast<std::uint16_t>(LanguageID ? LanguageID : 0x409);
        for (int i = 0; i < Plugins.GetCount(); ++i)
        {
            const auto plugin = Plugins.Get(i);
            const auto owner = PluginOwnerIdentity(plugin->DLLName);
            if (owner.empty() || !owners.insert(owner).second) return false;
            const auto connected = std::find_if(ResourceSources.begin(), ResourceSources.end(),
                [&](const PluginActionSource& source) { return PluginOwnerIdentity(source.OwnerKey) == owner; });
            // A connected provider's published additional set is authoritative.
            // Re-reading the static resource must not erase its dynamic actions.
            if (plugin->GetLoaded() && connected != ResourceSources.end() && connected->ProviderConnection &&
                connected->ProviderConnection == plugin->ActionLifetime->Read().Connection)
            {
                sources.push_back(*connected);
                sources.back().DisplayName = plugin->Name;
                continue;
            }
            std::wstring path;
            if (!plugin->GetActionResourcePath(path)) continue;
            const auto connection = plugin->ActionLifetime->Read().Connection;
            auto found = ResourceDeclarations.find(owner);
            if (found == ResourceDeclarations.end() || found->second.Instance != plugin->ActionInstance ||
                found->second.Connection != connection || found->second.Language != language || found->second.Path != path)
            {
                ResourceDeclaration declaration;
                declaration.Instance = plugin->ActionInstance;
                declaration.Connection = connection;
                declaration.Language = language;
                declaration.Path = std::move(path);
                declaration.Result = ReadPluginActionResources(declaration.Path, language, declaration.Metadata);
                found = ResourceDeclarations.insert_or_assign(owner, std::move(declaration)).first;
            }
            if (found->second.Result.Status == PluginResourceStatus::Loaded)
                sources.push_back({plugin->DLLName, found->second.Metadata, 0, plugin->Name});
            // Missing/invalid/unreadable declarations never disable legacy menu
            // commands or erase dormant settings. Explicit refresh retries them.
        }
        for (auto item = ResourceDeclarations.begin(); item != ResourceDeclarations.end();)
            if (!owners.count(item->first)) item = ResourceDeclarations.erase(item);
            else ++item;
        return true;
    }

    bool AddResourceMenuTargets(const std::vector<PluginActionSource>& sources, std::map<std::wstring, PluginTarget>& targets) const
    {
        std::map<std::wstring, CPluginData*> owners;
        for (int i = 0; i < Plugins.GetCount(); ++i)
            if (!owners.emplace(PluginOwnerIdentity(Plugins.Get(i)->DLLName), Plugins.Get(i)).second)
                return false;
        for (const auto& source : sources)
        {
            const auto configured = owners.find(PluginOwnerIdentity(source.OwnerKey));
            // Connection can publish before its legacy owner is attached.
            // Metadata then remains unavailable until a later rebuild.
            if (configured == owners.end()) continue;
            const auto owner = configured->second;
            for (const auto& row : source.Metadata.Actions)
                if (row.MenuCommand)
                    targets.insert_or_assign(PluginMenuActionId(source.OwnerKey, *row.MenuCommand),
                        PluginTarget{owner->ActionInstance, owner->ActionMenuGeneration, *row.MenuCommand});
        }
        return true;
    }

    bool RebuildPluginMenus()
    {
        if (PluginMenuBatchDepth)
        {
            PluginMenuBatchDirty = true;
            return true;
        }
        if (RebuildingPlugins)
            return false;
        struct Guard
        {
            bool& Value;
            explicit Guard(bool& value) : Value(value) { Value = true; }
            ~Guard() { Value = false; }
        } guard(RebuildingPlugins);
        std::vector<LegacyPluginMenuEntry> entries;
        std::map<std::wstring, PluginTarget> targets;
        for (int i = 0; i < Plugins.GetCount(); ++i)
        {
            const auto plugin = Plugins.Get(i);
            for (int j = 0; j < plugin->MenuItems.Count; ++j)
            {
                const auto item = plugin->MenuItems[j];
                if (item->Type != pmitItemOrSeparator || item->Name.empty())
                    continue;
                entries.push_back({plugin->DLLName, item->ID, item->Name, plugin->Name,
                    item->DeclaredHotKey, item->HotKey, item->ActionDefaultsKnown});
                const auto id = PluginMenuActionId(plugin->DLLName, item->ID);
                if (!targets.emplace(id, PluginTarget{plugin->ActionInstance, plugin->ActionMenuGeneration, item->ID}).second)
                    return false;
            }
        }
        std::vector<PluginActionSource> sources;
        if (!DiscoverResourceSources(sources)) return false;
        if (!AddResourceMenuTargets(sources, targets)) return false;
        const auto files = AddFileChoiceActions(*CoreCatalogue, FileChoices, CM_FIND_VIEW_WITH, CM_FIND_EDIT_WITH,
            IDS_FFMENU_FILES_VIEWWITH, IDS_FFMENU_FILES_EDITWITH);
        const auto mainFiles = files ? AddFileChoiceActions(*files, FileChoices, CM_VIEW_WITH, CM_EDIT_WITH,
            IDS_FFMENU_FILES_VIEWWITH, IDS_FFMENU_FILES_EDITWITH, FileChoiceScope::MainPanel) : nullptr;
        const auto menus = mainFiles ? AddUserMenuActions(*mainFiles, UserMenuChoices ? UserMenuChoices->Rows : std::vector<UserMenuChoice>{},
            CM_FIND_USERMENU, IDS_FFMENU_FILES_USERMENU) : nullptr;
        const auto mainMenus = menus ? AddUserMenuActions(*menus, UserMenuChoices ? UserMenuChoices->Rows : std::vector<UserMenuChoice>{},
            CM_USERMENU, IDS_TBTT_USERMENU, UserMenuScope::MainPanel) : nullptr;
        const auto native = mainMenus ? AddSavedFindActions(*mainMenus, SavedFindSource ? SavedFindSource->Actions : std::vector<SavedFindAction>{},
            IDS_FFMENU_FIND_NOW) : nullptr;
        auto catalog = native ? AddPluginMenuActions(*native, entries) : nullptr;
        if (catalog && !sources.empty())
            catalog = AddPluginResourceActions(*catalog, sources);
        if (!catalog || Dispatcher->CatalogueGeneration() == (std::numeric_limits<std::uint64_t>::max)())
            return false;
        auto preset = MakePreset(catalog.get());
        auto migrated = PreparePluginMenuBindings(*catalog, preset, Current, entries,
            [this](Chord chord) { return ProtectedMainChord(chord); });
        if (!Dispatcher->Publish(catalog, preset, migrated.Runtime, LegacyPluginRetiredBindings(*catalog, migrated.Store)))
            return false;
        PluginTargets = std::move(targets);
        ResourceSources = std::move(sources);
        PluginEntries = std::move(entries);
        Current = std::move(migrated.Store);
        PluginConflicts = std::move(migrated.Conflicts);
        PluginInvalidBindings = std::move(migrated.Invalid);
        ActivePreset = std::move(preset);
        PublishFileChoices();
        if (PluginActions) PluginActions->NotifyBindingsChanged();
        return true;
    }

    void PublishFileChoices()
    {
        if (!Targets) return;
        auto snapshot = std::make_shared<FileChoiceSnapshot>();
        snapshot->CatalogueGeneration = Dispatcher->Read()->CatalogueGeneration;
        snapshot->SourceRevision = FileChoiceRevision;
        snapshot->Entries = FileChoices;
        Targets->PublishChoices(std::move(snapshot));
        if (SavedFindSource)
            Targets->PublishSavedFind(std::make_shared<NativeSavedFindSnapshot>(NativeSavedFindSnapshot{Dispatcher->Read()->CatalogueGeneration, SavedFindSource}));
        if (UserMenuChoices)
        {
            auto menu = std::make_shared<NativeUserMenuSnapshot>(*UserMenuChoices);
            menu->CatalogueGeneration = Dispatcher->Read()->CatalogueGeneration;
            Targets->PublishUserMenu(std::move(menu));
        }
    }

    bool RefreshSavedFind()
    {
        if (RebuildingPlugins) return false;
        const auto source = FindOptions.Read();
        const auto generation = Dispatcher->Read()->CatalogueGeneration;
        if (source == SavedFindSource && SavedFindCatalogue == generation) return true;
        if (source != SavedFindSource)
        {
            const auto previous = SavedFindSource;
            SavedFindSource = source;
            if (!RebuildPluginMenus()) { SavedFindSource = previous; return false; }
        }
        const auto published = Targets ? Targets->SavedFind() : nullptr;
        if (!published || published->CatalogueGeneration != Dispatcher->Read()->CatalogueGeneration) PublishFileChoices();
        SavedFindCatalogue = Dispatcher->Read()->CatalogueGeneration;
        return true;
    }

    bool RefreshUserMenu()
    {
        if (RebuildingPlugins) return false;
        const auto revision = Main.UserMenuRevision->load();
        const auto language = static_cast<WORD>(LanguageID);
        const auto catalogue = Dispatcher->Read()->CatalogueGeneration;
        if (!revision) return false;
        if (revision == UserMenuRevision && language == UserMenuLanguage && catalogue == UserMenuCatalogue) return true;
        if (revision != UserMenuRevision || language != UserMenuLanguage || !UserMenuChoices)
        {
            auto snapshot = std::make_shared<NativeUserMenuSnapshot>();
            snapshot->SourceRevision = revision;
            const auto count = Main.UserMenuItems ? (std::min)(Main.UserMenuItems->Count, CM_USERMENU_MAX - CM_USERMENU_MIN) : 0;
            for (int index = 0; index < count; ++index)
            {
                const auto item = Main.UserMenuItems->At(index);
                UserMenuChoice row;
                switch (item->Type)
                {
                case umitItem: row.Type = UserMenuNode::Command; break;
                case umitSubmenuBegin: row.Type = UserMenuNode::SubmenuBegin; break;
                case umitSubmenuEnd: row.Type = UserMenuNode::SubmenuEnd; break;
                case umitSeparator: row.Type = UserMenuNode::Separator; break;
                default: continue; // preserve the legacy omission of corrupt row kinds
                }
                row.Label = item->ItemName;
                row.Command = item->UMCommand;
                row.Arguments = item->Arguments;
                row.Directory = item->InitDir;
                row.ThroughShell = item->ThroughShell != 0;
                row.CloseShell = item->CloseShell != 0;
                row.UseWindow = item->UseWindow != 0;
                row.Id = UserMenuChoiceId(row);
                std::shared_ptr<void> icon;
                const auto sourceIcon = item->Type == umitSubmenuBegin ? HGroupIcon : item->UMIcon;
                if (sourceIcon)
                {
                    const auto copy = CopyIcon(sourceIcon);
                    if (!copy) return false;
                    HANDLES_ADD(__htIcon, __hoLoadImage, copy);
                    icon = std::shared_ptr<void>(copy, [](void* value) { HANDLES(DestroyIcon(static_cast<HICON>(value))); });
                }
                snapshot->NativeCommands.push_back(CM_USERMENU_MIN + index);
                snapshot->Rows.push_back(std::move(row));
                snapshot->Icons.push_back(std::move(icon));
            }
            if (Main.UserMenuRevision->load() != revision) return false;
            auto previous = std::move(UserMenuChoices);
            const auto previousRevision = UserMenuRevision;
            UserMenuChoices = std::move(snapshot);
            UserMenuRevision = revision;
            if (!RebuildPluginMenus()) { UserMenuChoices = std::move(previous); UserMenuRevision = previousRevision; return false; }
        }
        const auto published = Targets ? Targets->UserMenu() : nullptr;
        if (!published || published->CatalogueGeneration != Dispatcher->Read()->CatalogueGeneration) PublishFileChoices();
        UserMenuCatalogue = Dispatcher->Read()->CatalogueGeneration;
        UserMenuLanguage = language;
        return true;
    }

    unsigned MainUserMenuCommand(const std::wstring& id)
    {
        if (!UserMenuChoices || UserMenuChoices->SourceRevision != Main.UserMenuRevision->load() ||
            !Main.UserMenuItems || UserMenuChoices->NativeCommands.size() != UserMenuChoices->Rows.size()) return 0;
        const auto count = (std::min)(Main.UserMenuItems->Count, CM_USERMENU_MAX - CM_USERMENU_MIN);
        const auto shown = Sally::UserMenuConditions::MenuEntriesShown(
            UserMenuConditionEntries(*Main.UserMenuItems, count, Main.GetUserMenuContext()));
        for (std::size_t row = 0; row < UserMenuChoices->Rows.size(); ++row)
        {
            const auto command = UserMenuChoices->NativeCommands[row];
            const auto index = command - CM_USERMENU_MIN;
            if (index < shown.size() && shown[index] &&
                UserMenuChoiceId(UserMenuChoices->Rows[row], UserMenuScope::MainPanel) == id) return command;
        }
        return 0;
    }

    std::wstring IndexedUserMenuAction(unsigned command) const
    {
        if (!UserMenuChoices || !Main.UserMenuItems || UserMenuChoices->SourceRevision != Main.UserMenuRevision->load()) return {};
        for (std::size_t row = 0; row < UserMenuChoices->NativeCommands.size(); ++row)
            if (UserMenuChoices->NativeCommands[row] == command)
                return UserMenuChoiceId(UserMenuChoices->Rows[row], UserMenuScope::MainPanel);
        return {};
    }

    bool IsIndexedUserMenuCommand(unsigned command) const
    {
        // Submenu opening uses WM_USER_BUTTONDROPDOWN, never WM_COMMAND.
        // Structural, empty and removed positions also own this stale raw range.
        return command >= CM_USERMENU_MIN && command <= CM_USERMENU_MAX;
    }

    bool IsIndexedFileChoiceCommand(unsigned command) const
    {
        return (command >= CM_VIEWWITH_MIN && command <= CM_VIEWWITH_MAX) ||
            (command >= CM_EDITWITH_MIN && command <= CM_EDITWITH_MAX);
    }

    std::wstring IndexedFileChoiceAction(unsigned command, const FileChoiceSnapshot* snapshot = nullptr) const
    {
        const auto& choices = snapshot ? snapshot->Entries : FileChoices;
        for (const auto& choice : choices)
            if (choice.NativeCommand && choice.NativeCommand == command)
                return FileChoiceActionId(choice.Id, FileChoiceScope::MainPanel);
        return {};
    }

    const FileChoice* MainFileChoice(const std::wstring& id) const
    {
        if (id.rfind(L"core.main.view-with.", 0) != 0 && id.rfind(L"core.main.edit-with.", 0) != 0) return nullptr;
        const auto row = std::find_if(FileChoices.begin(), FileChoices.end(), [&](const FileChoice& choice)
            { return FileChoiceActionId(choice.Id, FileChoiceScope::MainPanel) == id; });
        return row == FileChoices.end() ? nullptr : &*row;
    }

    bool RefreshFileChoices()
    {
        if (RebuildingPlugins) return false;
        const auto revision = Main.FileChoicesRevision->load();
        const auto language = static_cast<WORD>(LanguageID);
        const auto catalogue = Dispatcher->Read()->CatalogueGeneration;
        if (!revision) return false;
        const auto providersCurrent = [&]
        {
            for (const auto& choice : FileChoices)
            {
                if (!choice.ProviderInstance) continue;
                bool found = false;
                for (int index = 0; index < Plugins.GetCount(); ++index)
                {
                    const auto plugin = Plugins.Get(index);
                    if (plugin->ActionInstance != choice.ProviderInstance) continue;
                    found = plugin->Name == choice.Provider && plugin->ActionLifetime->Read().Connection == choice.ProviderGeneration;
                    break;
                }
                if (!found) return false;
            }
            return true;
        };
        if (revision == FileChoiceRevision && language == FileChoiceLanguage && catalogue == FileChoiceCatalogue && providersCurrent()) return true;
        std::vector<FileChoice> choices;
        std::set<std::wstring> viewers, editors;
        unsigned viewCommand = CM_VIEWWITH_MIN;
        {
            struct MasksLock
            {
                CMainWindow& Main;
                explicit MasksLock(CMainWindow& main) : Main(main) { Main.EnterViewerMasksCS(); }
                ~MasksLock() { Main.LeaveViewerMasksCS(); }
            } lock(Main);
            for (const auto masks : {Main.ViewerMasks, Main.AltViewerMasks})
            {
                if (!masks) continue;
                for (int i = 0; i < masks->Count; ++i)
                {
                    const auto item = masks->At(i);
                    FileChoice choice;
                    choice.Handler = item->HandlerID;
                    if (item->ViewerType == VIEWER_INTERNAL)
                    {
                        choice.Id = InternalViewerChoiceId();
                        choice.Label = LoadStrW(IDS_VIEWWITH_INTERNAL);
                    }
                    else if (item->ViewerType == VIEWER_EXTERNAL)
                    {
                        choice.Id = ExternalFileChoiceId(FileChoiceKind::View, item->Command, item->Arguments, item->InitDir);
                        choice.Label = FormatStrW(LoadStrW(IDS_VIEWWITH_EXTERNAL), item->Command.c_str());
                    }
                    else if (item->ViewerType < 0)
                    {
                        const auto index = -static_cast<std::int64_t>(item->ViewerType) - 1;
                        if (index >= Plugins.GetCount()) continue;
                        const auto plugin = Plugins.Get(static_cast<int>(index));
                        if (!plugin) continue;
                        choice.Id = PluginViewerChoiceId(plugin->DLLName);
                        choice.Label = plugin->Name;
                        choice.Provider = plugin->Name;
                        choice.ProviderInstance = plugin->ActionInstance;
                        choice.ProviderGeneration = plugin->ActionLifetime->Read().Connection;
                    }
                    if (!choice.Id.empty() && viewers.insert(choice.Id).second)
                    {
                        choice.NativeCommand = viewCommand <= CM_VIEWWITH_MAX ? viewCommand++ : 0;
                        choices.push_back(std::move(choice));
                    }
                }
            }
            if (Main.EditorMasks)
                for (int i = 0; i < Main.EditorMasks->Count; ++i)
                {
                    const auto item = Main.EditorMasks->At(i);
                    FileChoice choice;
                    choice.Kind = FileChoiceKind::Edit;
                    choice.Handler = item->HandlerID;
                    choice.Id = ExternalFileChoiceId(choice.Kind, item->Command, item->Arguments, item->InitDir);
                    choice.Label = FormatStrW(LoadStrW(IDS_EDITWITH_EXTERNAL), item->Command.c_str());
                    if (!choice.Id.empty() && editors.insert(choice.Id).second)
                    {
                        choice.NativeCommand = static_cast<unsigned>(i) <= CM_EDITWITH_MAX - CM_EDITWITH_MIN ? CM_EDITWITH_MIN + i : 0;
                        choices.push_back(std::move(choice));
                    }
                }
        }
        if (Main.FileChoicesRevision->load() != revision) return false;
        const auto previousRevision = FileChoiceRevision;
        FileChoiceRevision = revision;
        if (choices != FileChoices || (previousRevision && previousRevision != revision) || language != FileChoiceLanguage)
        {
            auto previous = std::move(FileChoices);
            FileChoices = std::move(choices);
            if (!RebuildPluginMenus()) { FileChoices = std::move(previous); FileChoiceRevision = previousRevision; return false; }
        }
        const auto published = Targets ? Targets->Choices() : nullptr;
        if (!published || published->CatalogueGeneration != Dispatcher->Read()->CatalogueGeneration) PublishFileChoices();
        FileChoiceLanguage = language;
        FileChoiceCatalogue = Dispatcher->Read()->CatalogueGeneration;
        return true;
    }

    CPluginData* FindPluginOwner(const PluginTarget& target) const
    {
        for (int i = 0; i < Plugins.GetCount(); ++i)
        {
            const auto plugin = Plugins.Get(i);
            if (plugin->ActionInstance == target.Instance && plugin->ActionMenuGeneration == target.MenuGeneration && !plugin->ActionMenuBuilding)
                return plugin;
        }
        return nullptr;
    }

    CPluginData* FindPlugin(const PluginTarget& target, int* pluginIndex = nullptr, int* itemIndex = nullptr) const
    {
        for (int i = 0; i < Plugins.GetCount(); ++i)
        {
            const auto plugin = Plugins.Get(i);
            if (plugin->ActionInstance != target.Instance || plugin->ActionMenuGeneration != target.MenuGeneration || plugin->ActionMenuBuilding)
                continue;
            for (int j = 0; j < plugin->MenuItems.Count; ++j)
                if (plugin->MenuItems[j]->ID == target.Command && plugin->MenuItems[j]->Type == pmitItemOrSeparator && !plugin->MenuItems[j]->Name.empty())
                {
                    if (pluginIndex) *pluginIndex = i;
                    if (itemIndex) *itemIndex = j;
                    return plugin;
                }
        }
        return nullptr;
    }

    std::wstring ResolveInvocation(const std::wstring& requested) const
    {
        if (requested != L"core.last-plugin-cmd")
            return requested;
        int index = -1, item = -1;
        if (!Plugins.FindLastMenuAction(&index, &item, Main.HWindow))
            return {};
        const auto plugin = Plugins.Get(index);
        const auto id = PluginMenuActionId(plugin->DLLName, plugin->MenuItems[item]->ID);
        return PluginTargets.count(id) ? id : std::wstring{};
    }

    DispatchResult Run(const std::wstring& requested, Origin origin, std::optional<Chord> chord = {})
    {
        Invocation invocation(*this);
        // A provider's presentation query may pump a real command. Its fresh
        // admission must refresh enablers independently of the outer batch.
        struct ExecutionQueries
        {
            unsigned& Depth;
            const unsigned Previous;
            explicit ExecutionQueries(unsigned& depth) : Depth(depth), Previous(depth) { Depth = 0; }
            ~ExecutionQueries() { Depth = Previous; }
        } executionQueries(CommandStateBatchDepth);
        Origin refreshed;
        if (!Valid(origin) && origin.TargetFingerprint && CurrentFocusSource(origin, refreshed) &&
            SameTargetAfterPanelRefresh(origin, refreshed, TargetFingerprint()))
        {
            // A routine refresh while the menu or palette was open; the files it acts on are the
            // same, so run it on the current panel data.
            CommandFocusTrace(L"refreshed " + requested.substr(0, 40) + L": same target, running");
            origin.StateGeneration = refreshed.StateGeneration;
            origin.OtherStateGeneration = refreshed.OtherStateGeneration;
        }
        if (!Valid(origin))
        {
            if (CommandFocusTraceEnabled())
            {
                Origin current;
                const bool found = CurrentFocusSource(origin, current);
                std::wstring changed;
                const auto field = [&](const wchar_t* name, std::uint64_t then, std::uint64_t now)
                { if (then != now) changed += std::wstring(L" ") + name + L"=" + std::to_wstring(then) + L"/" + std::to_wstring(now); };
                field(L"endpoint", origin.EndpointGeneration, current.EndpointGeneration);
                field(L"catalogue", origin.CatalogueGeneration, current.CatalogueGeneration);
                field(L"bindings", origin.BindingGeneration, current.BindingGeneration);
                field(L"panel", origin.Panel, current.Panel);
                field(L"tab", origin.Tab, current.Tab);
                field(L"state", origin.StateGeneration, current.StateGeneration);
                field(L"otherState", origin.OtherStateGeneration, current.OtherStateGeneration);
                field(L"context", origin.ContextGeneration, current.ContextGeneration);
                field(L"focusWindow", origin.FocusWindow, current.FocusWindow);
                field(L"focus", origin.FocusGeneration, current.FocusGeneration);
                if (origin.Context != current.Context) changed += L" contextName=" + origin.Context + L"/" + current.Context;
                CommandFocusTrace(L"stale " + requested.substr(0, 40) + L" source=" + std::to_wstring(found) + changed);
            }
            return DispatchResult::StaleOrigin;
        }
        const auto id = ResolveInvocation(requested);
        if (id.empty())
            return DispatchResult::Unavailable;
        if (MainFileChoice(id))
        {
            const auto prepared = PrepareFileChoice(id, origin);
            if (prepared != DispatchResult::Executed) return prepared;
        }
        PluginActionLifetime::Lease pluginLease;
        const auto found = PluginTargets.find(id);
        if (found != PluginTargets.end())
        {
            const auto target = found->second;
            const auto plugin = FindPluginOwner(target);
            if (!plugin)
                return DispatchResult::Unavailable;
            if (!plugin->GetLoaded())
            {
                // Lazy connection precedes final capture. It may rebuild menus,
                // but cannot retarget a changed panel/tab/focus or another owner.
                if (!plugin->InitDLL(Main.HWindow))
                    return DispatchResult::Unavailable;
                const auto refreshed = PluginTargets.find(id);
                if (refreshed == PluginTargets.end() || refreshed->second.Instance != target.Instance ||
                    refreshed->second.Command != target.Command || !FindPlugin(refreshed->second))
                    return DispatchResult::StaleOrigin;
                const auto generation = Dispatcher->Read();
                origin.CatalogueGeneration = generation->CatalogueGeneration;
                origin.BindingGeneration = generation->Bindings ? generation->Bindings->Generation : 0;
                if (!Valid(origin))
                    return DispatchResult::StaleOrigin;
            }
            const auto current = PluginTargets.find(id);
            const auto live = current == PluginTargets.end() ? nullptr : FindPlugin(current->second);
            if (!live)
                return DispatchResult::StaleOrigin;
            pluginLease = live->ActionLifetime->AcquireCurrent(OwnerThread);
            if (!pluginLease)
                return DispatchResult::Unavailable;
        }
        else if (id.compare(0, 12, L"plugin.menu.") == 0)
            return DispatchResult::Unavailable;
        if (chord)
        {
            const auto generation = Dispatcher->Read();
            if (!generation->Bindings)
                return DispatchResult::Unavailable;
            const auto resolution = generation->Bindings->Resolve(generation->Catalogue->Graph(), origin.Context, *chord);
            if (resolution.Kind != ResolutionKind::Resolved || resolution.ActionId != requested)
                return DispatchResult::StaleOrigin;
        }
        return Dispatcher->Submit({id, origin}, OwnerThread);
    }

    bool ShiftHotPathPreset = false;
    void RefreshPreset(bool force = false)
    {
        if (!force && ShiftHotPathPreset == (Configuration.ShiftForHotPaths != FALSE)) return;
        ShiftHotPathPreset = Configuration.ShiftForHotPaths != FALSE;
        auto preset = MakePreset();
        const auto generation = Dispatcher->Read();
        auto migrated = PreparePluginMenuBindings(*generation->Catalogue, preset, Current, PluginEntries,
            [this](Chord chord) { return ProtectedMainChord(chord); });
        if (Dispatcher->Publish(generation->Catalogue, preset, migrated.Runtime, LegacyPluginRetiredBindings(*generation->Catalogue, migrated.Store)))
        {
            Current = std::move(migrated.Store);
            PluginConflicts = std::move(migrated.Conflicts);
            PluginInvalidBindings = std::move(migrated.Invalid);
            ActivePreset = std::move(preset);
            AdvanceMainMenuPolicy();
            if (PluginActions) PluginActions->NotifyBindingsChanged();
        }
    }

    Origin Capture(const std::wstring& context) const
    {
        const auto effective = context == L"core.main.panel" ? FocusContext(GetFocus()) : context;
        auto origin = effective == L"core.main.command-line" ? CommandLineEndpoint : effective == L"core.main.edit" ? EditEndpoint
                                                                                 : PanelContexts.count(effective)   ? PanelContexts.at(effective)
                                                                                                                    : PanelEndpoint;
        const auto generation = Dispatcher->Read();
        origin.CatalogueGeneration = generation->CatalogueGeneration;
        origin.BindingGeneration = generation->Bindings ? generation->Bindings->Generation : 0;
        auto panel = Main.GetActivePanel();
        auto other = panel ? Main.GetOtherPanel(panel) : nullptr;
        if (!panel || !other)
            return {};
        origin.Panel = panel->ActionInstance;
        origin.Tab = panel->Tabs.ActiveTab().Id;
        origin.StateGeneration = panel->ActionGeneration;
        origin.OtherPanel = other->ActionInstance;
        origin.OtherTab = other->Tabs.ActiveTab().Id;
        origin.OtherStateGeneration = other->ActionGeneration;
        origin.ContextGeneration = Main.ActionContextGeneration;
        return origin;
    }

    bool OwnsFocusWindow(HWND window) const
    {
        return window && IsWindow(window) && GetWindowThreadProcessId(window, nullptr) == OwnerThread &&
               (window == Main.HWindow || IsChild(Main.HWindow, window));
    }

    static std::wstring PanelContext(const CFilesWindow* panel)
    {
        if (panel && panel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree)
            return panel->QuickSearchMode ? L"core.main.panel.tree.typing" : L"core.main.panel.tree.browse";
        return panel && panel->QuickSearchMode ? L"core.main.panel.typing" : L"core.main.panel.browse";
    }

    std::wstring FocusContext(HWND window) const
    {
        if (Main.EditMode)
            return L"core.main.command-line";
        if (window && OwnsFocusWindow(window))
        {
            std::wstring name(32, L'\0');
            for (;;)
            {
                const auto count = GetClassNameW(window, name.data(), static_cast<int>(name.size()));
                if (count <= 0)
                    break;
                if (static_cast<std::size_t>(count) + 1 < name.size())
                {
                    name.resize(count);
                    if (_wcsicmp(name.c_str(), L"Edit") == 0 || _wcsnicmp(name.c_str(), L"RichEdit", 8) == 0 ||
                        _wcsicmp(name.c_str(), L"ComboBox") == 0 || _wcsicmp(name.c_str(), L"ComboBoxEx32") == 0)
                        return L"core.main.edit";
                    break;
                }
                name.resize(name.size() * 2);
            }
        }
        return PanelContext(Main.GetActivePanel());
    }

    void AssignFocus(Origin& origin, HWND window) const
    {
        origin.FocusWindow = reinterpret_cast<std::uintptr_t>(window);
        origin.FocusGeneration = 0;
        if (!window || !OwnsFocusWindow(window))
            return;
        auto cookie = reinterpret_cast<std::uintptr_t>(GetPropW(window, FocusProperty));
        if (!cookie)
        {
            const auto next = NextFocusIdentity.fetch_add(1, std::memory_order_relaxed);
            if (!next || next > (std::numeric_limits<std::uintptr_t>::max)())
                return;
            cookie = static_cast<std::uintptr_t>(next);
            if (!SetPropW(window, FocusProperty, reinterpret_cast<HANDLE>(cookie)))
                return;
        }
        // Window properties disappear with the window; numeric cookies own no
        // allocations or callbacks. A reused HWND cannot resurrect an origin.
        origin.FocusGeneration = cookie;
        const auto context = FocusContext(window);
        const auto endpoint = context == L"core.main.command-line" ? CommandLineEndpoint : context == L"core.main.edit" ? EditEndpoint
                                                                                       : PanelContexts.count(context)   ? PanelContexts.at(context)
                                                                                                                        : PanelEndpoint;
        origin.Endpoint = endpoint.Endpoint;
        origin.EndpointGeneration = endpoint.EndpointGeneration;
        origin.Context = endpoint.Context;
    }

    bool CurrentFocusSource(const Origin& origin, Origin& current) const
    {
        current = Capture(origin.Context);
        current.FocusWindow = origin.FocusWindow;
        current.FocusGeneration = origin.FocusGeneration;
        current.Source = origin.Source;
        const auto focus = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(origin.FocusWindow));
        const bool focusValid = !focus ? origin.FocusGeneration == 0 :
            OwnsFocusWindow(focus) && origin.FocusGeneration != 0 &&
            reinterpret_cast<std::uintptr_t>(GetPropW(focus, FocusProperty)) == origin.FocusGeneration;
        return GetCurrentThreadId() == OwnerThread && origin.Endpoint != 0 &&
               origin.Context == FocusContext(focus) &&
               focusValid && origin.Source <= ActionSource::Palette;
    }

    bool Valid(const Origin& origin) const
    {
        Origin current;
        return CurrentFocusSource(origin, current) && origin == current;
    }

    // What a command started from a menu or the palette acts on: both panels' paths, focused
    // names and selected names. Compared when the choice arrives, so a routine folder refresh
    // that left these unchanged does not reject it (see SameTargetAfterPanelRefresh).
    std::uint64_t TargetFingerprint()
    {
        std::uint64_t hash = 1469598103934665603ull;
        // Each string is tagged with what it is, so a folder and a file of the same name, or a
        // path and a name, never hash alike.
        const auto mix = [&hash](wchar_t tag, const wchar_t* text)
        {
            const auto add = [&hash](wchar_t c) { hash ^= static_cast<std::uint16_t>(c); hash *= 1099511628211ull; };
            add(tag);
            for (const wchar_t* c = text ? text : L""; *c; ++c) add(*c);
            add(0x1F); // keeps "ab"+"c" apart from "a"+"bc"
        };
        const auto name = [](CFilesWindow* panel, int index) -> const wchar_t*
        {
            if (index < 0) return L"";
            if (index < panel->Dirs->Count) return panel->Dirs->At(index).Name;
            index -= panel->Dirs->Count;
            return index < panel->Files->Count ? panel->Files->At(index).Name : L"";
        };
        CFilesWindow* active = Main.GetActivePanel();
        for (CFilesWindow* panel : {active, active ? Main.GetOtherPanel(active) : nullptr})
        {
            mix(L'|', L""); // panel boundary
            if (!panel) continue;
            std::wstring path;
            panel->GetGeneralPath(path);
            mix(L'P', path.c_str());
            if (panel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree && Main.FolderTrees)
            {
                const auto cursor = Main.FolderTrees->ActionCursor(panel);
                mix(L'T', Main.FolderTrees->ActionFolderPath(panel).c_str());
                mix(L'E', (std::to_wstring(cursor.first) + L":" + std::to_wstring(cursor.second)).c_str());
                continue;
            }
            if (!panel->Dirs || !panel->Files) continue;
            mix(L'C', name(panel, panel->GetCaretIndex()));
            for (int i = 0; i < panel->Dirs->Count; i++)
                if (panel->Dirs->At(i).Selected) mix(L'D', panel->Dirs->At(i).Name);
            for (int i = 0; i < panel->Files->Count; i++)
                if (panel->Files->At(i).Selected) mix(L'F', panel->Files->At(i).Name);
        }
        return hash ? hash : 1;
    }

    bool CanRestoreFocus(const Origin& origin) const
    {
        Origin current;
        return CurrentFocusSource(origin, current) && SameFocusDestination(origin, current);
    }

    bool MainAvailable(bool allowTabSwitch = false) const
    {
        const auto panel = Main.GetActivePanel();
        return panel && !Main.HelpMode && !Main.HasLockedUI() && !Main.HDisabledKeyboard && !Main.DragMode &&
            (!panel->SwitchingTab || allowTabSwitch) && (!Main.HWindow || IsWindowEnabled(Main.HWindow));
    }

    Availability Query(const Action& action, const Origin& origin)
    {
        auto panel = Main.GetActivePanel();
        const auto nativeCommand = static_cast<unsigned>(action.Adapter);
        const auto nativeOwner = MainCommands.find(nativeCommand);
        const bool coreCommand = nativeOwner != MainCommands.end() && nativeOwner->second == action.Id;
        const bool paired = coreCommand && (nativeCommand == CM_OPEN_IN_OTHER_PANEL || nativeCommand == CM_OPEN_IN_OTHER_PANEL_ACT ||
            nativeCommand == CM_ACTIVE_AS_OTHER || nativeCommand == CM_LEFT_AS_OTHER || nativeCommand == CM_RIGHT_AS_OTHER);
        const auto commandPanel = coreCommand ? PanelTargets.find(nativeCommand) : PanelTargets.end();
        if (commandPanel != PanelTargets.end())
            panel = commandPanel->second == CorePanelTarget::Left ? Main.LeftPanel : Main.RightPanel;
        if (!panel || (commandPanel != PanelTargets.end() && panel->SwitchingTab) ||
            (paired && (Main.LeftPanel->SwitchingTab || Main.RightPanel->SwitchingTab)) ||
            !MainAvailable(commandPanel != PanelTargets.end() || (coreCommand && IsTabCommand(nativeCommand))))
            return {false, false, LoadStrW(IDS_ACTION_BUSY)};
        const bool failedListing = Main.FolderTrees && Main.FolderTrees->HasErrorView(panel);
        if (coreCommand && (nativeCommand == CM_ACTIVE_AS_OTHER || nativeCommand == CM_LEFT_AS_OTHER || nativeCommand == CM_RIGHT_AS_OTHER) &&
            Main.FolderTrees && (Main.FolderTrees->HasErrorView(Main.LeftPanel) || Main.FolderTrees->HasErrorView(Main.RightPanel)))
            return {false, false, LoadStrW(IDS_ACTION_UNAVAILABLE)};
        if (failedListing && action.Id.rfind(L"core.find.", 0) != 0 &&
            ((coreCommand && RequiresReadableListing(nativeCommand)) ||
             action.Id.rfind(L"core.main.usermenu.command.", 0) == 0 || MainFileChoice(action.Id) || PluginTargets.count(action.Id)))
            return {false, false, LoadStrW(IDS_ACTION_UNAVAILABLE)};
        if ((action.Adapter & UserMenuChoiceAdapter) && action.Id.rfind(L"core.main.usermenu.command.", 0) == 0)
        {
            const bool enabled = panel->Is(ptDisk) && !GetCapture() &&
                !(Main.MenuBar && Main.MenuBar->IsInMenuLoop()) && MainUserMenuCommand(action.Id) != 0;
            return {enabled, false, enabled ? std::wstring{} : LoadStrW(IDS_ACTION_UNAVAILABLE)};
        }
        if (const auto choice = MainFileChoice(action.Id))
        {
            if (FileChoiceRevision != Main.FileChoicesRevision->load() || GetCapture() ||
                (Main.MenuBar && Main.MenuBar->IsInMenuLoop())) return {false, false, LoadStrW(IDS_ACTION_UNAVAILABLE)};
            const auto kind = choice->Kind;
            if (!CommandStateBatchDepth) Main.RefreshCommandStates();
            const auto enabler = kind == FileChoiceKind::View ? &EnablerViewFile : &EnablerFileOnDiskOrArchive;
            return {*enabler != FALSE, false, *enabler ? std::wstring{} : LoadStrW(IDS_ACTION_UNAVAILABLE)};
        }
        // The Find owner already validated and copied its file argument. This
        // continuation needs the common main-window policy and a live panel,
        // not unrelated menu enablers or a refresh of every toolbar control.
        if (action.Id == L"core.find.focus" || action.Id == L"core.find.view" ||
            action.Id == L"core.find.altview" || action.Id == L"core.find.edit" ||
            action.Id == L"core.find.view-with" || action.Id == L"core.find.edit-with" || action.Id == L"core.find.usermenu" ||
            ((action.Adapter & UserMenuChoiceAdapter) && action.Id.rfind(L"core.find.usermenu.command.", 0) == 0) ||
            ((action.Adapter & FileChoiceAdapter) && (action.Id.rfind(L"core.find.view-with.", 0) == 0 || action.Id.rfind(L"core.find.edit-with.", 0) == 0)))
        {
            if (SalamanderBusy || GetCapture() || (Main.MenuBar && Main.MenuBar->IsInMenuLoop()))
                return {false, false, LoadStrW(IDS_ACTION_BUSY)};
            return {panel->HWindow != nullptr, false, panel->HWindow ? std::wstring{} : LoadStrW(IDS_ACTION_UNAVAILABLE)};
        }
        const auto pluginTarget = PluginTargets.find(action.Id);
        if (pluginTarget != PluginTargets.end())
        {
            const auto target = pluginTarget->second;
            int pluginIndex = -1, itemIndex = -1;
            const auto plugin = FindPlugin(target, &pluginIndex, &itemIndex);
            if (!plugin || !(plugin->MenuItems[itemIndex]->SkillLevel & CfgSkillLevelToMenu(Configuration.SkillLevel)))
                return {false, false, LoadStrW(IDS_ACTION_UNAVAILABLE)};
            // Search does not initialize a provider merely to query its menu.
            // Run performs lazy connection, validates the original panel/tab/
            // focus again, then queries the live provider before execution.
            if (!plugin->GetLoaded() && plugin->MenuItems[itemIndex]->StateMask == static_cast<DWORD>(-1))
                return {true, false, {}};
            auto lease = plugin->GetLoaded() ? plugin->ActionLifetime->AcquireCurrent(OwnerThread) : PluginActionLifetime::Lease{};
            if (plugin->GetLoaded() && !lease)
                return {false, false, LoadStrW(IDS_ACTION_UNAVAILABLE)};
            Plugins.RefreshMenuActionState();
            MENU_ITEM_INFO info{};
            plugin->GetMenuItemStateType(pluginIndex, itemIndex, &info);
            const bool enabled = (info.State & MENU_STATE_GRAYED) == 0;
            return {enabled, (info.State & MENU_STATE_CHECKED) != 0, enabled ? std::wstring{} : LoadStrW(IDS_ACTION_UNAVAILABLE)};
        }
        if (action.Id.compare(0, 12, L"plugin.menu.") == 0)
            return {false, false, LoadStrW(IDS_ACTION_UNAVAILABLE)};
        const unsigned command = static_cast<unsigned>(action.Adapter);
        if (command == CM_LAST_PLUGIN_CMD)
        {
            int index = -1, item = -1;
            if (Plugins.FindLastMenuAction(&index, &item, Main.HWindow))
            {
                const auto plugin = Plugins.Get(index);
                const auto id = PluginMenuActionId(plugin->DLLName, plugin->MenuItems[item]->ID);
                const auto catalog = Dispatcher->Read()->Catalogue;
                const auto target = catalog->Find(id);
                if (target && PluginTargets.count(id))
                    return Query(*target, origin);
            }
            return {false, false, LoadStrW(IDS_ACTION_UNAVAILABLE)};
        }
        if (command >= CM_PANEL_SEARCH_FINISH && command <= CM_PANEL_SEARCH_COMPLETE)
            return {panel->QuickSearchMode != FALSE, false, panel->QuickSearchMode ? std::wstring{} : LoadStrW(IDS_ACTION_UNAVAILABLE)};
        if (command == CM_COMPAREDIRS &&
            (Main.LeftPanel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree ||
             Main.RightPanel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree))
            return {false, false, LoadStrW(IDS_COMPARE_REQUIRES_FILES)};
        if (PanelNavigationCommand(command))
        {
            const bool assigning = command >= CM_HOTPATH_SET_FIRST && command <= CM_HOTPATH_SET_FREE;
            const bool enabled = !assigning || !failedListing;
            return {enabled, false, enabled ? std::wstring{} : LoadStrW(IDS_ACTION_UNAVAILABLE)};
        }
        if (CommandLineInsertCommand(command))
        {
            auto source = command == CM_COMMAND_INSERT_LEFT_PATH || command == CM_COMMAND_INSERT_LEFT_SHORT_PATH ? Main.LeftPanel :
                          command == CM_COMMAND_INSERT_RIGHT_PATH || command == CM_COMMAND_INSERT_RIGHT_SHORT_PATH ? Main.RightPanel : panel;
            const bool name = command == CM_COMMAND_INSERT_NAME || command == CM_COMMAND_INSERT_SHORT_NAME;
            const bool readable = source && !(Main.FolderTrees && Main.FolderTrees->HasErrorView(source));
            const bool enabled = readable && Main.EditWindow && Main.EditWindow->IsEnabled() &&
                (name ? !source->CommandLineItemName(false).empty() : source->Is(ptDisk));
            return {enabled, false, enabled ? std::wstring{} : LoadStrW(IDS_ACTION_UNAVAILABLE)};
        }
        if (command == CM_UNDO)
        {
            const bool enabled = Main.CanUndoTarget(reinterpret_cast<HWND>(static_cast<std::uintptr_t>(origin.FocusWindow))) != FALSE;
            return {enabled, false, enabled ? std::wstring{} : LoadStrW(IDS_ACTION_UNAVAILABLE)};
        }
        if (command == CM_EDITLINE && Main.EditMode && Main.EditWindow && Main.EditWindow->Dropped())
            return {false, false, LoadStrW(IDS_ACTION_BUSY)};
        if (IsTabCommand(command))
        {
            // The tab controller owns continuation during its in-flight path
            // transition. Its latest pending command must not be dropped here.
            if (panel->SwitchingTab)
                return {true, false, {}};
            const auto role = panel->Tabs.ActiveTab().Role;
            if (Main.FolderTrees && Main.FolderTrees->Busy()) return {false, false, LoadStrW(IDS_ACTION_BUSY)};
            bool enabled = true;
            const bool treeMode = Main.FolderTrees && Main.FolderTrees->IsTreeMode(panel, panel->Tabs.Active());
            if (command == CM_TAB_TREE)
                enabled = treeMode || (role != sally::tabs::TabRole::OwnedFiles && panel->Is(ptDisk) && sally::tree::IsLocalTreeLocation(panel->GetPathW()));
            if (command == CM_TAB_PARTNER || command == CM_TAB_SYNC_STOP || command == CM_TAB_SYNC_MARKER || command == CM_TAB_SYNC_RETRY)
                enabled = panel->Tabs.ActiveTab().PairKey != 0;
            if (command == CM_TAB_SYNC_RETURN) enabled = failedListing;
            if (command == CM_TAB_SYNC_RETRY) enabled = Main.FolderTrees && Main.FolderTrees->CanRetrySynchronization(panel, panel->Tabs.ActiveTab().Id);
            if (command == CM_TAB_SHOWFOLDERS) enabled = role == sally::tabs::TabRole::Browser && !panel->Is(ptZIPArchive);
            if ((command == CM_TAB_CLOSE || command == CM_TAB_DUPLICATE || command == CM_TAB_LOCK) && role == sally::tabs::TabRole::OwnedFiles)
                return {false, false, LoadStrW(IDS_TREE_OWNED)};
            if (command == CM_TAB_NEXT || command == CM_TAB_PREV)
                enabled = panel->Tabs.Count() > 1;
            // New Tab and Duplicate stay available at the tab limit: running them explains the
            // limit, where a disabled command would ignore the key or menu click silently.
            if (command == CM_TAB_CLOSE)
                enabled = std::count_if(panel->Tabs.Records().begin(), panel->Tabs.Records().end(), [](const auto& tab) { return tab.Role != sally::tabs::TabRole::OwnedFiles; }) > 1 && !panel->Tabs.ActiveTab().Locked;
            if (command == CM_TAB_CLOSEOTHERS)
            {
                enabled = false;
                for (std::size_t i = 0; i < panel->Tabs.Count(); ++i)
                    if (i != panel->Tabs.Active() && !panel->Tabs.At(i).Locked)
                        enabled = true;
            }
            if (command == CM_TAB_MOVELEFT)
                enabled = panel->Tabs.Active() > 0;
            if (command == CM_TAB_MOVERIGHT)
                enabled = panel->Tabs.Active() + 1 < panel->Tabs.Count();
            if (command == CM_TAB_OPENFOCUSED)
            {
                const auto index = panel->GetCaretIndex();
                enabled = !panel->Tabs.IsFull() && panel->Is(ptDisk) &&
                          (role == sally::tabs::TabRole::Tree || (index >= 0 && index < panel->Dirs->Count && wcscmp(panel->Dirs->At(index).Name, L"..") != 0));
            }
            if (command == CM_TAB_REOPEN)
                enabled = panel->Tabs.CanReopen();
            return {enabled, (command == CM_TAB_LOCK && panel->Tabs.ActiveTab().Locked) || (command == CM_TAB_TREE && treeMode) || (command == CM_TAB_SHOWFOLDERS && (panel->Is(ptZIPArchive) || panel->Tabs.ActiveTab().ShowFolders)),
                    enabled ? std::wstring{} : LoadStrW(IDS_ACTION_UNAVAILABLE)};
        }
        if (panel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree && PanelSubjectCommand(command))
        {
            const auto path = Main.FolderTrees ? Main.FolderTrees->ActionFolderPath(panel) : std::wstring{};
            const bool root = path == sally::tree::Root(path);
            bool enabled = !path.empty() && !(Main.FolderTrees && Main.FolderTrees->Busy()) && (!root || RootSubjectCommandAllowed(command));
            if (command == CM_AFOCUSSHORTCUT)
                enabled = enabled && (SalLPGetFileAttributes(path.c_str()) & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
            return {enabled, false, enabled ? std::wstring{} : LoadStrW(root ? IDS_TREE_ROOTOP : IDS_ACTION_UNAVAILABLE)};
        }
        if (panel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree &&
            (RequiresPanelItems(command) || UnsupportedTreeSortCommand(command)))
            return {false, false, LoadStrW(IDS_ACTION_UNAVAILABLE)};
        if (!CommandStateBatchDepth) Main.RefreshCommandStates();
        const auto it = Enablers.find(command);
        const bool enabled = it == Enablers.end() || !it->second || *it->second != 0;
        bool checked = command == CM_TOGGLEHIDDENFILES ? Configuration.NotHiddenSystemFiles == FALSE :
                       command == CM_TOGGLEELASTICSMART && Main.GetSmartColumnMode(panel);
        switch (command)
        {
        case CM_ACTIVENAME: case CM_LEFTNAME: case CM_RIGHTNAME: checked = panel->SortType == stName; break;
        case CM_ACTIVEEXT: case CM_LEFTEXT: case CM_RIGHTEXT: checked = panel->SortType == stExtension; break;
        case CM_ACTIVESIZE: case CM_LEFTSIZE: case CM_RIGHTSIZE: checked = panel->SortType == stSize; break;
        case CM_ACTIVETIME: case CM_LEFTTIME: case CM_RIGHTTIME: checked = panel->SortType == stTime; break;
        case CM_ACTIVEATTR: case CM_LEFTATTR: case CM_RIGHTATTR: checked = panel->SortType == stAttr; break;
        case CM_ACTIVE_SMARTMODE: case CM_LEFT_SMARTMODE: case CM_RIGHT_SMARTMODE: checked = Main.GetSmartColumnMode(panel); break;
        }
        return {enabled, checked, enabled ? std::wstring{} : LoadStrW(IDS_ACTION_UNAVAILABLE)};
    }

    DispatchResult PrepareFileChoice(const std::wstring& id, Origin& origin)
    {
        const auto selected = MainFileChoice(id);
        if (!selected) return DispatchResult::MissingAction;
        const auto choice = *selected;
        if (!choice.ProviderInstance) return DispatchResult::Executed;
        CPluginData* plugin = nullptr;
        for (int i = 0; i < Plugins.GetCount(); ++i)
            if (Plugins.Get(i)->ActionInstance == choice.ProviderInstance) { plugin = Plugins.Get(i); break; }
        if (!plugin || !plugin->SupportViewer) return DispatchResult::Unavailable;
        if (!plugin->GetLoaded())
        {
            const auto policy = MainMenuPolicyRevision;
            if (policy == UINT64_MAX) return DispatchResult::StaleOrigin;
            if (!plugin->InitDLL(Main.HWindow)) return DispatchResult::Unavailable;
            if (policy != MainMenuPolicyRevision || MainMenuPolicyRevision == UINT64_MAX) return DispatchResult::StaleOrigin;
            if (!RefreshFileChoices()) return DispatchResult::StaleOrigin;
            const auto generation = Dispatcher->Read();
            origin.CatalogueGeneration = generation->CatalogueGeneration;
            origin.BindingGeneration = generation->Bindings ? generation->Bindings->Generation : 0;
            const auto live = MainFileChoice(id);
            if (!live || live->ProviderInstance != choice.ProviderInstance || !Valid(origin)) return DispatchResult::StaleOrigin;
        }
        return DispatchResult::Executed;
    }

    bool ExecuteFileChoice(const std::wstring& id, const Origin& origin, const wchar_t* fileName, int sourceUID, int lastIndex)
    {
        const auto selected = MainFileChoice(id);
        if (!selected || !Valid(origin)) return false;
        const auto choice = *selected;
        const auto panel = Main.GetActivePanel();
        if (!panel || !panel->HWindow) return false;
        std::wstring ownedName = fileName ? fileName : L"";
        if (!fileName && panel->Is(ptDisk))
        {
            const auto index = panel->GetCaretIndex();
            if (index < panel->Dirs->Count || index >= panel->Dirs->Count + panel->Files->Count) return false;
            const auto& file = panel->Files->At(index - panel->Dirs->Count);
            std::wstring base = panel->GetPathW();
            if (!base.empty() && base.back() != L'\\') base += L'\\';
            ownedName = base + file.Name;
            const auto dosName = file.DosName ? base + file.DosName : std::wstring{};
            if (!dosName.empty() && SalLPGetFileAttributes(ownedName.c_str()) == INVALID_FILE_ATTRIBUTES)
            {
                const auto error = GetLastError();
                if ((error == ERROR_FILE_NOT_FOUND || error == ERROR_INVALID_NAME) &&
                    SalLPGetFileAttributes(dosName.c_str()) != INVALID_FILE_ATTRIBUTES) ownedName = dosName;
            }
            fileName = ownedName.c_str();
            if (sourceUID == -1) sourceUID = panel->EnumFileNamesSourceUID;
            if (lastIndex == -1) lastIndex = index - panel->Dirs->Count;
        }
        const FileActionValidation valid = [owner = shared_from_this(), origin, choice]()
        {
            try
            {
                if (!owner->Valid(origin) || !owner->MainAvailable() || GetCapture() ||
                    (owner->Main.MenuBar && owner->Main.MenuBar->IsInMenuLoop()) || owner->Main.FileChoicesRevision->load() != owner->FileChoiceRevision) return false;
                const auto live = owner->MainFileChoice(FileChoiceActionId(choice.Id, FileChoiceScope::MainPanel));
                return live && *live == choice;
            }
            catch (...) { return false; }
        };
        PluginActionLifetime::Lease lease;
        if (choice.ProviderInstance)
        {
            for (int i = 0; i < Plugins.GetCount(); ++i)
                if (Plugins.Get(i)->ActionInstance == choice.ProviderInstance)
                { lease = Plugins.Get(i)->ActionLifetime->AcquireCurrent(OwnerThread); break; }
            if (!lease) return false;
        }
        if (!valid()) return false;
        auto focus = std::make_shared<PaletteFocus>(shared_from_this());
        struct Busy { BOOL Previous = SalamanderBusy; Busy() { SalamanderBusy = TRUE; } ~Busy() { SalamanderBusy = Previous; } } busy;
        panel->UserWorkedOnThisPath = TRUE;
        if (choice.Kind == FileChoiceKind::View)
        {
            if (!fileName && sourceUID == -1 && panel->Is(ptDisk)) sourceUID = panel->EnumFileNamesSourceUID;
            COpenViewerData data{fileName ? ownedName.c_str() : nullptr, sourceUID, lastIndex, valid};
            SendMessageW(panel->HWindow, WM_USER_VIEWFILEWITH, reinterpret_cast<WPARAM>(&data), choice.Handler);
        }
        else if (!fileName && panel->Is(ptZIPArchive))
            panel->ExecuteFromArchive(panel->GetCaretIndex(), TRUE, nullptr, nullptr, choice.Handler, valid);
        else
        {
            CEditFileData data{fileName ? ownedName.c_str() : nullptr, valid};
            SendMessageW(panel->HWindow, WM_USER_EDITFILEWITH, reinterpret_cast<WPARAM>(&data), choice.Handler);
        }
        return true;
    }

    bool Execute(const Action& action, const Origin& origin)
    {
        if (!Valid(origin))
            return false;
        if (action.Id == L"core.command-palette")
        {
            const auto generation = Dispatcher->Read();
            std::vector<NativePaletteItem> items;
            // One enabler refresh for this coherent presentation batch. Provider
            // availability still runs through the normal dispatcher and leases.
            {
                CommandStateBatch batch(*this);
                if (batch.First) Main.RefreshCommandStates();
                for (const auto& pair : generation->Catalogue->All())
                {
                    const auto& row = pair.second;
                    if (!generation->Catalogue->Supports(row, origin.Context)) continue;
                    std::wstring name = Main.NamedActions ? Main.NamedActions->Label(row) : std::wstring{};
                    if (name.empty()) continue;
                    auto plain = DisplayActionText(name);
                    const auto available = Dispatcher->Query({row.Id, origin}, OwnerThread);
                    auto aliases = row.Aliases;
                    if (row.Id == L"core.tabs.tree" && Main.NamedActions)
                    {
                        const auto stable = DisplayActionText(Main.NamedActions->Label(row, false));
                        if (stable != plain) aliases.push_back(stable);
                    }
                    SearchRecord record{row.Id, std::move(plain), row.Category, std::move(aliases), available.Enabled, available.Reason, row.Provider};
                    if (row.Id == action.Id)
                    {
                        record.Available = false;
                        record.UnavailableReason = LoadStrW(IDS_ACTION_UNAVAILABLE);
                    }
                    if (record.Category.empty() && row.CategoryResource) record.Category = LoadStrW(row.CategoryResource);
                    const auto shortcut = Main.NamedActions ? Main.NamedActions->ShortcutText(row.Id, origin.Context) : std::wstring{};
                    items.push_back({std::move(record), shortcut});
                }
            }
            const auto paletteTarget = TargetFingerprint();
            auto focusOwnership = std::make_shared<PaletteFocus>(shared_from_this());
            const auto selected = ShowActionPalette(Main.HWindow, items, PaletteRecents);
            // Restoring a raw HWND could focus a reused child or another tab.
            // Validate the captured source and focus cookie before any SetFocus.
            const bool focusCurrent = CanRestoreFocus(origin);
#ifdef _DEBUG
            const bool tracePaletteFocus = true;
#else
            wchar_t traceValue[2]{};
            const bool tracePaletteFocus = GetEnvironmentVariableW(L"SALLY_COMMAND_FOCUS_TRACE", traceValue, 2) == 1 && traceValue[0] == L'1';
#endif
            if (tracePaletteFocus)
            {
                const auto currentFocusSource = Capture(origin.Context);
                std::wstring focusTrace = L"Sally core palette focus: destination=" + std::to_wstring(focusCurrent) +
                    L" active=" + std::to_wstring(GetActiveWindow() == Main.HWindow) +
                    L" enabled=" + std::to_wstring(IsWindowEnabled(Main.HWindow));
                const auto pair = [&](const wchar_t* label, std::uint64_t before, std::uint64_t after)
                { focusTrace += std::wstring(L" ") + label + L"=" + std::to_wstring(before) + L"/" + std::to_wstring(after); };
                pair(L"catalogue", origin.CatalogueGeneration, currentFocusSource.CatalogueGeneration);
                pair(L"bindings", origin.BindingGeneration, currentFocusSource.BindingGeneration);
                pair(L"panel", origin.Panel, currentFocusSource.Panel);
                pair(L"tab", origin.Tab, currentFocusSource.Tab);
                pair(L"state", origin.StateGeneration, currentFocusSource.StateGeneration);
                pair(L"other", origin.OtherStateGeneration, currentFocusSource.OtherStateGeneration);
                pair(L"context", origin.ContextGeneration, currentFocusSource.ContextGeneration);
                pair(L"cookie", origin.FocusGeneration, reinterpret_cast<std::uintptr_t>(GetPropW(reinterpret_cast<HWND>(origin.FocusWindow), FocusProperty)));
                OutputDebugStringW((focusTrace + L"\n").c_str());
            }
            if (GetActiveWindow() == Main.HWindow && IsWindowEnabled(Main.HWindow) && focusCurrent && origin.FocusWindow)
                SetFocus(reinterpret_cast<HWND>(origin.FocusWindow));
            focusOwnership.reset(); // keep presentation ownership through native focus callbacks
            if (selected.Id.empty()) return true;
            if (selected.EditShortcut)
            {
                if (!Valid(origin) || !Main.NamedActions) return false;
                ShowKeyboardEditor(Main.HWindow, *Main.NamedActions, selected.Id);
                return true;
            }
            if (selected.Id == action.Id) return true;
            auto source = origin;
            source.Source = ActionSource::Palette;
            source.TargetFingerprint = paletteTarget;
            const auto result = Run(selected.Id, source);
            if (result == DispatchResult::Executed)
            {
                PaletteRecents.erase(std::remove(PaletteRecents.begin(), PaletteRecents.end(), selected.Id), PaletteRecents.end());
                PaletteRecents.insert(PaletteRecents.begin(), selected.Id);
                if (PaletteRecents.size() > 12) PaletteRecents.resize(12);
                return true;
            }
            gPrompter->ShowError(Main.HWindow, LoadStrW(IDS_ERRORTITLE), LoadStrW(result == DispatchResult::StaleOrigin ? IDS_ACTION_STALE : IDS_ACTION_UNAVAILABLE));
            return false;
        }
        if (MainFileChoice(action.Id)) return ExecuteFileChoice(action.Id, origin, nullptr, -1, -1);
        const auto pluginTarget = PluginTargets.find(action.Id);
        if (pluginTarget != PluginTargets.end())
        {
            const auto target = pluginTarget->second;
            int index = -1;
            const auto plugin = FindPlugin(target, &index);
            if (!plugin || !plugin->GetLoaded() || !plugin->GetPluginInterfaceForMenuExt()->NotEmpty())
                return false;
            auto lease = plugin->ActionLifetime->AcquireCurrent(OwnerThread);
            if (!lease)
                return false;
            struct ThreadPriority
            {
                int Previous = GetThreadPriority(GetCurrentThread());
                ThreadPriority() { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_NORMAL); }
                ~ThreadPriority()
                {
                    if (Previous != THREAD_PRIORITY_ERROR_RETURN)
                        SetThreadPriority(GetCurrentThread(), Previous);
                }
            } priority;
            const auto panel = Main.GetActivePanel();
            if (panel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree && Main.FolderTrees)
                Main.FolderTrees->FinishTyping(panel);
            BOOL unselect = FALSE;
            const bool executed = plugin->ExecuteMenuItem2(panel, Main.HWindow, index, target.Command, unselect) != FALSE;
            if (executed && unselect && Valid(origin))
            {
                panel->StoreSelection();
                panel->SetSel(FALSE, -1, TRUE);
                PostMessageW(panel->HWindow, WM_USER_SELCHANGED, 0, 0);
            }
            UpdateWindow(Main.HWindow);
            return executed;
        }
        if (action.Id.compare(0, 12, L"plugin.menu.") == 0) return false;
        const bool userMenu = (action.Adapter & UserMenuChoiceAdapter) && action.Id.rfind(L"core.main.usermenu.command.", 0) == 0;
        const auto command = userMenu ? MainUserMenuCommand(action.Id) : static_cast<unsigned>(action.Adapter);
        if (userMenu && !command) CommandFocusTrace(L"user menu: no shown entry for the chosen command");
        if (!command || (!userMenu && !MainCommands.count(command)))
            return false;
        if (command >= CM_PANEL_SEARCH_FINISH && command <= CM_PANEL_SEARCH_COMPLETE)
            return Main.GetActivePanel()->PerformTypingCommand(command);
        if (command == CM_UNDO)
        {
            Main.UndoMenuTarget = nullptr;
            Main.ExecuteUndo(reinterpret_cast<HWND>(static_cast<std::uintptr_t>(origin.FocusWindow)));
            return true;
        }
        if (command == CM_EDITLINE && Main.EditMode)
        {
            Main.FocusPanel(Main.GetActivePanel());
            return true;
        }
        if (PanelNavigationCommand(command))
        {
            auto* panel = Main.GetActivePanel();
            if (command != CM_PANEL_ENTER && Main.FolderTrees && panel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree)
                Main.FolderTrees->FinishTyping(panel, command >= CM_HOTPATH_SET_FIRST && command <= CM_HOTPATH_SET_FREE);
            if (command >= CM_HOTPATH_GO_FIRST && command <= CM_HOTPATH_GO_LAST)
                panel->GotoHotPath(command - CM_HOTPATH_GO_FIRST);
            else if (command >= CM_HOTPATH_OTHER_FIRST && command <= CM_HOTPATH_OTHER_LAST)
                Main.GetOtherPanel(panel)->GotoHotPath(command - CM_HOTPATH_OTHER_FIRST);
            else if (command >= CM_HOTPATH_SET_FIRST && command <= CM_HOTPATH_SET_LAST)
            {
                panel->SetUnescapedHotPath(command - CM_HOTPATH_SET_FIRST);
                if (!Configuration.HotPathAutoConfig && panel->DirectoryLine) panel->DirectoryLine->FlashText();
            }
            else if (command == CM_HOTPATH_SET_FREE)
            {
                if (panel->SetUnescapedHotPathToEmptyPos() && !Configuration.HotPathAutoConfig && panel->DirectoryLine)
                    panel->DirectoryLine->FlashText();
            }
            else if (command >= CM_PANEL_DRIVE_FIRST && command <= CM_PANEL_DRIVE_LAST)
                panel->ChangeDrive(static_cast<wchar_t>('A' + command - CM_PANEL_DRIVE_FIRST));
            else if (command == CM_PANEL_DOCUMENTS)
            {
                std::wstring path;
                if (GetMyDocumentsOrDesktopPathW(path)) panel->ChangePathToDisk(Main.HWindow, path.c_str());
            }
            else if (command == CM_PANEL_NETWORK)
                panel->NavigateNetwork();
            else if (command == CM_PANEL_ENTER)
            {
                if (panel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree && Main.FolderTrees)
                    Main.FolderTrees->Command(panel, CM_OPEN);
                else panel->CtrlPageDnOrEnter(VK_NEXT);
            }
            return true;
        }
        if (CommandLineInsertCommand(command))
        {
            auto* panel = command == CM_COMMAND_INSERT_LEFT_PATH || command == CM_COMMAND_INSERT_LEFT_SHORT_PATH ? Main.LeftPanel :
                          command == CM_COMMAND_INSERT_RIGHT_PATH || command == CM_COMMAND_INSERT_RIGHT_SHORT_PATH ? Main.RightPanel : Main.GetActivePanel();
            std::wstring text;
            if (command == CM_COMMAND_INSERT_NAME || command == CM_COMMAND_INSERT_SHORT_NAME)
            {
                text = panel->CommandLineItemName(command == CM_COMMAND_INSERT_SHORT_NAME);
                if (text.empty()) return false;
                text = sally::input::QuoteCommandLinePath(text) + L' ';
            }
            else
            {
                text = panel->Tabs.ActiveTab().Role == sally::tabs::TabRole::Tree && Main.FolderTrees ? Main.FolderTrees->ActionFolderPath(panel) : panel->GetPathW();
                if (command >= CM_COMMAND_INSERT_LEFT_SHORT_PATH)
                {
                    const auto shortPath = GetShortPathW(text.c_str());
                    if (!shortPath.empty()) text = shortPath;
                }
                SalPathAddBackslashW(text);
            }
            if (!Main.EditMode) Main.WindowProc(WM_COMMAND, CM_EDITLINE, 0);
            if (!Main.EditWindow->IsEnabled()) return false;
            Main.EditWindow->GetEditLine()->InsertTextW(text.c_str());
            SetFocus(Main.EditWindow->GetEditLine()->HWindow);
            return true;
        }
        ForwardCommand = command;
        ForwardParameter = origin.Source == ActionSource::Toolbar ? 1 : 0;
        ForwardPending = true;
        // The receiver consumes this one-shot forwarding marker at entry, before
        // the operation can pump messages. Nested commands reenter the dispatcher.
        Main.WindowProc(WM_COMMAND, command, ForwardParameter);
        ForwardPending = false;
        return true;
    }
};

CoreActionHost::CoreActionHost(CMainWindow& main) : State(std::make_shared<Impl>(main))
{
    State->Targets = std::shared_ptr<MainActionTargets>(new MainActionTargets(main.HWindow, State->OwnerThread, main.FileChoicesRevision, main.UserMenuRevision));
    const std::weak_ptr<MainActionTargets> target = State->Targets;
    State->SavedFindObserver = FindOptions.Watch([target] { if (const auto service = target.lock()) service->Wake(); });
    State->InitializePluginActions();
    RefreshTargetSnapshot();
}
CoreActionHost::~CoreActionHost()
{
    State->TargetsStopped = true;
    if (State->Targets) State->Targets->Stop();
    if (State->PluginActions) State->PluginActions->StopPublishing();
}

std::shared_ptr<MainActionTargets> CoreActionHost::TargetService() const { return State->Targets; }
bool CoreActionHost::FlushFileHistory(const std::shared_ptr<Impl>& state)
{
    if (GetCurrentThreadId() != state->OwnerThread || state->TargetsStopped || !state->Targets ||
        state->TargetFrameDepth || state->TargetDispatchDepth || state->HistoryDraining) return false;
    const auto targets = state->Targets->State;
    decltype(targets->OpenedFiles) opened;
    {
        std::lock_guard<std::mutex> lock(targets->Mutex);
        if (targets->Stopped) return false;
        opened.swap(targets->OpenedFiles);
    }
    if (opened.empty()) return true;
    Impl::Invocation invocation(*state);
    state->HistoryDraining = true;
    struct Draining { bool& Value; ~Draining() { Value = false; } } draining{state->HistoryDraining};
    bool success = true;
    for (const auto& entry : opened)
        try
        {
            if (state->TargetsStopped || !state->Main.FileHistory || !state->Main.FileHistory->AddFile(fhitOpen, 0, entry.second.c_str())) success = false;
        }
        catch (...) { success = false; }
    // An icon provider may pump another notification. Its data stays queued;
    // a later boundary drains it after this mutation and any native menu end.
    {
        std::lock_guard<std::mutex> lock(targets->Mutex);
        if (!targets->Stopped && !targets->OpenedFiles.empty()) PostMessageW(targets->Window, WM_NULL, 0, 0);
    }
    return success;
}
void CoreActionHost::RefreshTargetSnapshot() { RefreshTargetSnapshot(State); }
void CoreActionHost::RefreshTargetSnapshot(const std::shared_ptr<Impl>& state)
{
    if (GetCurrentThreadId() != state->OwnerThread || state->TargetsStopped || !state->Targets || state->TargetFrameDepth || state->TargetDispatchDepth || state->HistoryDraining) return;
    FlushFileHistory(state);
    auto& main = state->Main;
    if (!main.HWindow || !IsWindow(main.HWindow) || !IsWindowEnabled(main.HWindow) || !main.LeftPanel || !main.RightPanel ||
        !main.GetActivePanel() || main.HasLockedUI() || main.HelpMode || main.HDisabledKeyboard || main.DragMode ||
        main.LeftPanel->SwitchingTab || main.RightPanel->SwitchingTab)
    {
        state->Targets->Suspend();
        return;
    }
    if (!state->RefreshFileChoices() || !state->RefreshUserMenu() || !state->RefreshSavedFind()) { state->Targets->Suspend(); return; }
    auto target = state->Capture(L"core.main.panel");
    const auto panel = main.GetActivePanel();
    state->AssignFocus(target, panel->HWindow ? panel->HWindow : main.HWindow);
    if (!state->Valid(target)) { state->Targets->Suspend(); return; }
    state->Targets->Publish(std::make_shared<const Origin>(std::move(target)));
}

MainActionTargetScope::MainActionTargetScope(CMainWindow* main)
{
    if (!main || !main->NamedActions) return;
    const auto state = main->NamedActions->State;
    if (state->OwnerThread != GetCurrentThreadId() || state->TargetsStopped || !state->Targets) return;
    State = state;
    DispatchBoundary = true;
    ++state->TargetDispatchDepth;
}

MainActionTargetScope::MainActionTargetScope(CMainWindow& main, UINT message)
{
    if (!main.NamedActions) return;
    const auto state = main.NamedActions->State;
    if (state->OwnerThread != GetCurrentThreadId() || state->TargetsStopped || !state->Targets) return;
    State = state;
    ++state->TargetFrameDepth;
    // Readers keep the last committed snapshot while this owner is working.
    // Delivery validates current state and rejects nested/busy execution.
    if (message == WM_DESTROY || message == WM_NCDESTROY)
    {
        state->TargetsStopped = true;
        state->Targets->Stop();
    }
}
MainActionTargetScope::~MainActionTargetScope()
{
    if (!State) return;
    const auto state = std::static_pointer_cast<CoreActionHost::Impl>(State);
    if (DispatchBoundary) --state->TargetDispatchDepth;
    else --state->TargetFrameDepth;
    CoreActionHost::RefreshTargetSnapshot(state);
}

DispatchResult CoreActionHost::DeliverTarget(WPARAM cookie, LPARAM token)
{
    const auto state = State;
    if (GetCurrentThreadId() != state->OwnerThread) return DispatchResult::WrongThread;
    const auto targets = state->Targets ? state->Targets->State : nullptr;
    if (!targets || cookie != targets->Cookie || !token) return DispatchResult::StaleOrigin;
    std::optional<MainActionTargets::Impl::Request> request;
    bool openedFile = false;
    {
        std::lock_guard<std::mutex> lock(targets->Mutex);
        if (targets->Stopped) return DispatchResult::StaleOrigin;
        const auto history = targets->OpenedFiles.find(static_cast<std::uintptr_t>(token));
        if (history != targets->OpenedFiles.end())
            openedFile = true;
        else
        {
            const auto found = targets->Pending.find(static_cast<std::uintptr_t>(token));
            if (found == targets->Pending.end()) return DispatchResult::StaleOrigin;
            request.emplace(std::move(found->second));
            targets->Pending.erase(found);
        }
    }
    if (openedFile)
    {
        if (state->TargetFrameDepth || state->TargetDispatchDepth || state->HistoryDraining) return DispatchResult::Queued;
        return FlushFileHistory(state) ? DispatchResult::Executed : DispatchResult::Unavailable;
    }
    struct EditorCompletion
    {
        std::function<void()>& Callback;
        ~EditorCompletion() { if (Callback) try { Callback(); } catch (...) {} }
    } completion{request->EditorCompleted};
    if (state->TargetFrameDepth > 1) return DispatchResult::Unavailable;
    Impl::Invocation invocation(*state);
    const auto sourceValid = [&]
    {
        const auto current = [&](const Origin& expected) {
            const auto source = state->Dispatcher->CaptureEndpoint(expected.Endpoint, request->SourceThread);
            return source.Endpoint && source.EndpointGeneration == expected.EndpointGeneration && source.Context == expected.Context &&
                source.CatalogueGeneration == expected.CatalogueGeneration && source.BindingGeneration == expected.BindingGeneration;
        };
        return current(request->Source) && (!request->ParentSource.Endpoint || current(request->ParentSource)) &&
            WaitForSingleObject(request->Owner.Handle, 0) == WAIT_TIMEOUT;
    };
    if (!sourceValid()) return DispatchResult::StaleOrigin;
    if (!request->EditAction.empty())
    {
        if (!state->Dispatcher->Read()->Catalogue->Find(request->EditAction)) return DispatchResult::MissingAction;
        if (!state->MainAvailable() || GetCapture() || !state->Main.NamedActions) return DispatchResult::Unavailable;
        // The originating owner already supplied explicit user intent. Validate
        // before the expected activation transition, then retain main ownership
        // throughout the editor. No callback queries a foreign window's UI.
        if (!state->KeyboardPresentation && GetForegroundWindow() != state->Main.HWindow) SetForegroundWindow(state->Main.HWindow);
        const bool opened = state->Main.NamedActions->EditShortcut(request->EditAction);
        return opened ? DispatchResult::Executed : DispatchResult::Unavailable;
    }
    const auto& target = request->Source.ContinuationTarget;
    if (!target || !state->Valid(*target)) return DispatchResult::StaleOrigin;
    const auto generation = state->Dispatcher->Read();
    const auto id = request->Choice.empty() ? MainFileActionName(request->Action) : request->Choice.c_str();
    const auto action = id ? generation->Catalogue->Find(id) : nullptr;
    if (!action) return DispatchResult::MissingAction;
    if (request->Action == MainFileAction::UserMenu)
    {
        const auto menu = state->Targets->UserMenu();
        if (!menu || !request->UserCommand || menu->CatalogueGeneration != request->Source.CatalogueGeneration ||
            std::none_of(menu->Rows.begin(), menu->Rows.end(), [&](const UserMenuChoice& choice) { return choice == *request->UserCommand; }))
            return DispatchResult::StaleOrigin;
    }
    else if (!request->Choice.empty())
    {
        const auto choices = state->Targets->Choices();
        if (!choices || choices->CatalogueGeneration != request->Source.CatalogueGeneration ||
            choices->SourceRevision != state->Main.FileChoicesRevision->load()) return DispatchResult::StaleOrigin;
        const auto row = std::find_if(choices->Entries.begin(), choices->Entries.end(), [&](const FileChoice& choice)
            { return choice.Id == request->Choice && choice.Handler == request->Handler; });
        if (row == choices->Entries.end()) return DispatchResult::StaleOrigin;
    }
    const auto availability = state->Query(*action, *target);
    if (!state->Valid(*target) || !sourceValid()) return DispatchResult::StaleOrigin;
    if (!availability.Enabled) return DispatchResult::Unavailable;
    const auto panel = state->Main.GetActivePanel();
    if (!panel || !panel->HWindow) return DispatchResult::Unavailable;
    struct Busy
    {
        const BOOL Previous = SalamanderBusy;
        Busy() { SalamanderBusy = TRUE; }
        ~Busy() { SalamanderBusy = Previous; }
    } busy;
    struct FileContinuation
    {
        std::shared_ptr<Impl> State;
        Origin Source, Parent, Target;
        DWORD Thread;
        HANDLE Owner;
        std::uint64_t FileRevision, PolicyRevision;
        std::wstring Action;
        std::shared_ptr<const ActionGeneration> Generation;
        bool Rejected = false;
        bool Check() noexcept
        {
            try
            {
                const auto endpoint = [&](const Origin& expected)
                {
                    if (!expected.Endpoint) return true;
                    const auto current = State->Dispatcher->CaptureEndpoint(expected.Endpoint, Thread);
                    return current.Endpoint == expected.Endpoint && current.EndpointGeneration == expected.EndpointGeneration &&
                        current.Context == expected.Context && current.CatalogueGeneration == expected.CatalogueGeneration &&
                        current.BindingGeneration == expected.BindingGeneration;
                };
                if (endpoint(Source) && endpoint(Parent) && State->Valid(Target) && State->MainAvailable() && !GetCapture() &&
                    !(State->Main.MenuBar && State->Main.MenuBar->IsInMenuLoop()) && State->Main.FileChoicesRevision->load() == FileRevision && State->MainMenuPolicyRevision == PolicyRevision &&
                    PolicyRevision != UINT64_MAX && WaitForSingleObject(Owner, 0) == WAIT_TIMEOUT)
                    return true;
            }
            catch (...) {}
            Rejected = true;
            return false;
        }
        bool Prepare(const std::function<bool()>& initialize) noexcept
        {
            try
            {
                if (!Check() || !initialize()) return false;
                if (!State->RefreshFileChoices()) { Rejected = true; return false; }
                if (State->MainMenuPolicyRevision != PolicyRevision || PolicyRevision == UINT64_MAX)
                { Rejected = true; return false; }
                const auto next = State->Dispatcher->Read();
                if (next->CatalogueGeneration == Generation->CatalogueGeneration) return Check();
                const auto oldAction = Generation->Catalogue->Find(Action);
                const auto newAction = next->Catalogue->Find(Action);
                if (!oldAction || !newAction || oldAction->Adapter != newAction->Adapter || oldAction->Contexts != newAction->Contexts ||
                    !Generation->Bindings || !next->Bindings ||
                    !EquivalentContextBindings(*Generation->Catalogue, *Generation->Bindings, *next->Catalogue, *next->Bindings, Source.Context) ||
                    (Parent.Endpoint && !EquivalentContextBindings(*Generation->Catalogue, *Generation->Bindings,
                        *next->Catalogue, *next->Bindings, Parent.Context)))
                { Rejected = true; return false; }
                // Adopt only the provider's expected publication. Endpoint identity,
                // semantic generations, target panel/tab/focus and mask revision stay pinned.
                for (auto origin : {&Source, &Parent, &Target})
                {
                    origin->CatalogueGeneration = next->CatalogueGeneration;
                    origin->BindingGeneration = next->Bindings->Generation;
                }
                Generation = next;
                return Check();
            }
            catch (...) { Rejected = true; return false; }
        }
    };
    auto continuation = std::make_shared<FileContinuation>(FileContinuation{state, request->Source, request->ParentSource,
        *target, request->SourceThread, request->Owner.Handle, state->FileChoiceRevision, state->MainMenuPolicyRevision, id, generation});
    const FileActionValidation fileValid{[continuation] { return continuation->Check(); },
        [continuation](const std::function<bool()>& initialize) { return continuation->Prepare(initialize); }};
    auto focusOwnership = std::make_shared<Impl::PaletteFocus>(state);
    // Both the request storage and this synchronous adapter live on the main
    // owner. No borrowed Find data or mutable panel pointer crosses a thread.
    if (request->Action == MainFileAction::UserMenu)
    {
        MainUserMenuExecution execution{*request->UserCommand, request->Files};
        SendMessageW(state->Main.HWindow, MainUserMenuExecuteMessage, reinterpret_cast<WPARAM>(&execution), 0);
    }
    else if (request->Action == MainFileAction::Focus)
    {
        CFocusFileDataW data{request->Name.c_str(), request->Path.c_str()};
        CommandFocusTrace(L"find-focus: focus file begin");
        SendMessageW(panel->HWindow, WM_USER_FOCUSFILEW, reinterpret_cast<WPARAM>(&data), 0);
        CommandFocusTrace(L"find-focus: focus file end, active=" + std::to_wstring(GetActiveWindow() == state->Main.HWindow) +
            L" palette=" + std::to_wstring(state->PaletteDepth));
        // Focusing the file brings the main window forward. When that activation arrives
        // while this adapter still holds palette focus, the main window skips its usual
        // hand-over and the keyboard stays on the frame. Unlike View or Edit, Focus means
        // "continue in the panel", so release the hold and hand the keyboard over here,
        // the way activation does. A later activation does the same by itself.
        focusOwnership.reset();
        auto& main = state->Main;
        if (GetActiveWindow() == main.HWindow && IsWindowEnabled(main.HWindow) && state->PaletteDepth == 0)
        {
            if (main.EditMode)
            {
                if (main.EditWindow->HWindow != NULL && GetFocus() != main.EditWindow->HWindow)
                    SetFocus(main.EditWindow->HWindow);
            }
            else if (main.GetActivePanel() != NULL && GetFocus() != main.GetActivePanel()->GetListBoxHWND())
                main.FocusPanel(main.GetActivePanel());
        }
        CommandFocusTrace(L"find-focus: hand-over done");
    }
    else if (request->Action == MainFileAction::Edit || request->Action == MainFileAction::EditWith)
    {
        CEditFileData data{request->Path.c_str(), fileValid};
        SendMessageW(panel->HWindow, request->Action == MainFileAction::Edit ? WM_USER_EDITFILE : WM_USER_EDITFILEWITH,
            reinterpret_cast<WPARAM>(&data), request->Choice.empty() ? 0 : request->Handler);
    }
    else
    {
        if (Configuration.CopyFindText && !request->FindSeed.Text.empty())
        {
            auto previous = GlobalFindDialog;
            GlobalFindDialog.Forward = TRUE;
            GlobalFindDialog.Text = request->FindSeed.Text;
            GlobalFindDialog.WholeWords = request->FindSeed.WholeWords;
            GlobalFindDialog.CaseSensitive = request->FindSeed.CaseSensitive;
            GlobalFindDialog.HexMode = request->FindSeed.HexMode;
            GlobalFindDialog.Regular = request->FindSeed.Regular;
            CTransferInfo transfer(state->Main.HWindow, ttDataFromWindow);
            HistoryComboBox(nullptr, transfer, 0, GlobalFindDialog.Text,
                !GlobalFindDialog.Regular && GlobalFindDialog.HexMode, VIEWER_HISTORY_SIZE, ViewerHistory, TRUE);
            if (!transfer.IsGood()) GlobalFindDialog = previous;
        }
        COpenViewerData data{request->Path.c_str(), request->SourceUID, request->LastIndex, fileValid};
        SendMessageW(panel->HWindow, request->Action == MainFileAction::ViewWith ? WM_USER_VIEWFILEWITH : WM_USER_VIEWFILE,
            reinterpret_cast<WPARAM>(&data), request->Action == MainFileAction::ViewWith ? request->Handler : request->Action == MainFileAction::AlternateView);
    }
    return continuation->Rejected ? DispatchResult::StaleOrigin : DispatchResult::Executed;
}

Origin CoreActionHost::Capture(HWND sourceFocus)
{
    if (GetCurrentThreadId() != State->OwnerThread)
        return {};
    auto origin = State->Capture(State->Main.EditMode ? L"core.main.command-line" : L"core.main.panel");
    State->AssignFocus(origin, sourceFocus ? sourceFocus : GetFocus());
    return origin;
}

Availability CoreActionHost::Query(const std::wstring& id, const Origin& origin)
{
    if (GetCurrentThreadId() != State->OwnerThread)
        return {};
    Impl::Invocation invocation(*State);
    if (!State->Valid(origin))
        return {false, false, LoadStrW(IDS_ACTION_STALE)};
    return State->Dispatcher->Query({id, origin}, GetCurrentThreadId());
}

std::vector<Availability> CoreActionHost::QueryMany(const std::vector<std::wstring>& ids, const Origin& origin)
{
    const auto state = State;
    if (GetCurrentThreadId() != state->OwnerThread) return std::vector<Availability>(ids.size());
    Impl::Invocation invocation(*state);
    Impl::CommandStateBatch batch(*state);
    if (batch.First && state->Valid(origin)) state->Main.RefreshCommandStates();
    std::vector<Availability> result;
    result.reserve(ids.size());
    for (const auto& id : ids) result.push_back(Query(id, origin));
    return result;
}

std::shared_ptr<const FileChoiceSnapshot> CoreActionHost::FileChoices()
{
    if (GetCurrentThreadId() != State->OwnerThread || !State->RefreshFileChoices()) return {};
    return State->Targets->Choices();
}

DispatchResult CoreActionHost::InvokeFileChoice(const std::wstring& id, Origin origin, const wchar_t* fileName, int sourceUID, int lastIndex)
{
    if (GetCurrentThreadId() != State->OwnerThread) return DispatchResult::WrongThread;
    const std::wstring ownedName = fileName ? fileName : L"";
    Impl::Invocation invocation(*State);
    if (!State->Valid(origin)) return DispatchResult::StaleOrigin;
    const auto prepared = State->PrepareFileChoice(id, origin);
    if (prepared != DispatchResult::Executed) return prepared;
    const auto availability = State->Dispatcher->Query({id, origin}, State->OwnerThread);
    if (!State->Valid(origin)) return DispatchResult::StaleOrigin;
    if (!availability.Enabled) return DispatchResult::Unavailable;
    return State->ExecuteFileChoice(id, origin, fileName ? ownedName.c_str() : nullptr, sourceUID, lastIndex) ? DispatchResult::Executed : DispatchResult::Unavailable;
}

DispatchResult CoreActionHost::Invoke(const std::wstring& id, const Origin& origin)
{
    if (GetCurrentThreadId() != State->OwnerThread)
        return DispatchResult::WrongThread;
    return State->Run(id, origin);
}

bool CoreActionHost::SubmitCommand(WPARAM command, LPARAM parameter)
{
    if (State->ForwardPending && State->ForwardCommand == LOWORD(command) && parameter == State->ForwardParameter && !HIWORD(command))
    {
        State->ForwardPending = false;
        return false;
    }
    if (State->Main.HelpMode) return false;
    // Menu and toolbar producers enqueue a stable identity with their opening
    // origin. A raw ordinal carries neither and can already name a new row.
    if (State->IsIndexedUserMenuCommand(LOWORD(command)) || State->IsIndexedFileChoiceCommand(LOWORD(command)))
    {
        CommandFocusTrace(L"user menu: raw indexed command " + std::to_wstring(LOWORD(command)) + L" consumed without a menu origin");
        return true;
    }
    if (parameter || HIWORD(command) > 1) return false;
    const auto it = State->MainCommands.find(LOWORD(command));
    const auto id = it != State->MainCommands.end() ? it->second :
        State->IsIndexedUserMenuCommand(LOWORD(command)) ? State->IndexedUserMenuAction(LOWORD(command)) :
        State->IsIndexedFileChoiceCommand(LOWORD(command)) ? State->IndexedFileChoiceAction(LOWORD(command)) : PluginActionForMenuCommand(LOWORD(command));
    if (id.empty())
        return State->IsIndexedUserMenuCommand(LOWORD(command)) || State->IsIndexedFileChoiceCommand(LOWORD(command)) || (LOWORD(command) >= CM_PLUGINCMD_MIN && LOWORD(command) <= CM_PLUGINCMD_MAX);
    Invoke(id, Capture());
    return true;
}

bool CoreActionHost::PostCommand(WPARAM command, LPARAM parameter, bool menuSelection)
{
    if (GetCurrentThreadId() != State->OwnerThread)
        return false;
    if (State->Main.HelpMode) return false;
    if (parameter || HIWORD(command) > 1)
        return State->IsIndexedUserMenuCommand(LOWORD(command)) || State->IsIndexedFileChoiceCommand(LOWORD(command));
    if (menuSelection && State->IsIndexedFileChoiceCommand(LOWORD(command)))
    {
        if (const auto frame = State->OpeningMenu.lock())
        {
            auto source = frame->Source; source.Source = ActionSource::Menu;
            if (frame->Files)
            {
                const auto id = State->IndexedFileChoiceAction(LOWORD(command), frame->Files.get());
                if (!id.empty()) return QueueAction(id, source);
            }
        }
        return true;
    }
    if (menuSelection && State->IsIndexedUserMenuCommand(LOWORD(command)))
    {
        if (const auto frame = State->OpeningMenu.lock())
        {
            auto source = frame->Source; source.Source = ActionSource::Menu;
            const auto snapshot = frame->Choices;
            if (snapshot)
                for (std::size_t row = 0; row < snapshot->NativeCommands.size(); ++row)
                    if (snapshot->NativeCommands[row] == LOWORD(command))
                    {
                        const auto queued = QueueAction(UserMenuChoiceId(snapshot->Rows[row], UserMenuScope::MainPanel), source);
                        CommandFocusTrace(L"user menu: menu choice " + std::to_wstring(LOWORD(command)) + L" queued=" + std::to_wstring(queued));
                        return queued;
                    }
            CommandFocusTrace(L"user menu: menu choice " + std::to_wstring(LOWORD(command)) + (snapshot ? L" not in the opening snapshot" : L" without a snapshot"));
            return true;
        }
    }
    if (menuSelection)
    {
        const auto id = PluginActionForMenuCommand(LOWORD(command));
        const auto found = State->PluginTargets.find(id);
        if (found != State->PluginTargets.end())
        {
            const auto target = found->second;
            auto source = Capture();
            source.Source = ActionSource::Menu;
            // A cold menu can connect a viewer provider. Settle its dependent
            // catalogue before capturing the final generations for this new
            // request; outer dispatch cleanup would otherwise stale it at once.
            if (!State->RefreshFileChoices() || !State->RefreshUserMenu() || !State->RefreshSavedFind()) return true;
            const auto current = State->PluginTargets.find(id);
            if (current == State->PluginTargets.end() || current->second.Instance != target.Instance ||
                current->second.MenuGeneration != target.MenuGeneration || current->second.Command != target.Command) return true;
            const auto generation = State->Dispatcher->Read();
            source.CatalogueGeneration = generation->CatalogueGeneration;
            source.BindingGeneration = generation->Bindings ? generation->Bindings->Generation : 0;
            if (!State->Valid(source)) return true;
            return QueueAction(id, source);
        }
    }
    auto source = Capture();
    source.Source = menuSelection ? ActionSource::Menu : ActionSource::Direct;
    if (menuSelection && LOWORD(command) == CM_UNDO)
        State->AssignFocus(source, State->Main.UndoMenuTarget);
    return QueueCommand(command, source);
}

bool CoreActionHost::PostToolbarCommand(WPARAM command, HWND toolbar)
{
    if (GetCurrentThreadId() != State->OwnerThread)
        return false;
    if (State->Main.HelpMode || HIWORD(command) > 1 || !State->OwnsFocusWindow(toolbar) || toolbar == State->Main.HWindow)
        return false;
    auto source = Capture();
    source.Source = ActionSource::Toolbar;
    return QueueCommand(command, source);
}

bool CoreActionHost::PostToolbarAction(const std::wstring& action, HWND toolbar)
{
    if (GetCurrentThreadId() != State->OwnerThread || State->Main.HelpMode ||
        !State->OwnsFocusWindow(toolbar) || toolbar == State->Main.HWindow)
        return false;
    auto source = Capture();
    source.Source = ActionSource::Toolbar;
    // Consume stale/removed identities without falling back to a numeric command.
    QueueAction(action, source);
    return true;
}

std::shared_ptr<void> CoreActionHost::HoldMenuOrigin()
{
    if (GetCurrentThreadId() != State->OwnerThread) return {};
    if (const auto current = State->OpeningMenu.lock()) return current;
    RefreshTargetSnapshot();
    auto source = Capture();
    source.TargetFingerprint = State->TargetFingerprint();
    auto frame = std::make_shared<Impl::MenuFrame>(State, std::move(source));
    State->OpeningMenu = frame;
    return frame;
}

std::shared_ptr<void> HoldMainActionMenu(HWND window)
{
    if (GetCurrentThreadId() != MainThreadID || !MainWindow || MainWindow->HWindow != window ||
        !MainWindow->LeftPanel || !MainWindow->RightPanel) return {};
    return MainActions(*MainWindow).HoldMenuOrigin();
}

std::wstring CoreActionHost::ShortcutContext(const CFilesWindow* panel) const
{
    if (GetCurrentThreadId() != State->OwnerThread)
        return {};
    return panel != nullptr ? State->PanelContext(panel) : State->FocusContext(GetFocus());
}

bool CoreActionHost::ValidateServiceOrigin(const Origin& origin) const
{
    return GetCurrentThreadId() == State->OwnerThread && State->Valid(origin) && State->MainAvailable();
}

std::wstring CoreActionHost::ActionForCommand(unsigned command) const
{
    const auto found = State->MainCommands.find(command);
    if (found != State->MainCommands.end()) return found->second;
    return State->IsIndexedFileChoiceCommand(command) ? State->IndexedFileChoiceAction(command) : State->IndexedUserMenuAction(command);
}

bool CoreActionHost::QueueCommand(WPARAM command, const Origin& source)
{
    const auto it = State->MainCommands.find(LOWORD(command));
    const auto id = it != State->MainCommands.end() ? it->second :
        State->IsIndexedUserMenuCommand(LOWORD(command)) ? State->IndexedUserMenuAction(LOWORD(command)) :
        State->IsIndexedFileChoiceCommand(LOWORD(command)) ? State->IndexedFileChoiceAction(LOWORD(command)) : PluginActionForMenuCommand(LOWORD(command));
    if (id.empty())
        return State->IsIndexedUserMenuCommand(LOWORD(command)) || State->IsIndexedFileChoiceCommand(LOWORD(command)) || (LOWORD(command) >= CM_PLUGINCMD_MIN && LOWORD(command) <= CM_PLUGINCMD_MAX);
    return QueueAction(id, source);
}

bool CoreActionHost::QueueAction(const std::wstring& id, const Origin& source)
{
    std::uint64_t token = 0;
    const auto target = State->ResolveInvocation(id);
    if (target.empty())
    {
        CommandFocusTrace(L"queue " + id.substr(0, 40) + L" has no invocation target");
        return true;
    }
    if (State->Dispatcher->Queue({target, source}, &token) == DispatchResult::Queued &&
        !PostMessageW(State->Main.HWindow, MainActionDispatchMessage, 0, 0))
    {
        // A failed wakeup must never leave a request for a later unrelated wakeup.
        State->Dispatcher->CancelQueued(source.Endpoint, token);
    }
    return true;
}

void CoreActionHost::Deliver()
{
    if (GetCurrentThreadId() != State->OwnerThread)
        return;
    Impl::Invocation invocation(*State);
    std::vector<std::uint64_t> endpoints{State->PanelEndpoint.Endpoint, State->EditEndpoint.Endpoint, State->CommandLineEndpoint.Endpoint};
    for (const auto& entry : State->PanelContexts)
        endpoints.push_back(entry.second.Endpoint);
    for (auto endpoint : endpoints)
        for (const auto& request : State->Dispatcher->TakeQueued(endpoint, GetCurrentThreadId()))
        {
            const auto result = State->Run(request.ActionId, request.Source);
            if (result != DispatchResult::Executed)
                CommandFocusTrace(L"queued " + request.ActionId.substr(0, 40) + L" result=" + std::to_wstring(static_cast<int>(result)));
            // A menu choice whose files changed while the menu was open is refused; say so
            // instead of closing the menu with no effect. Other stale reasons (a plugin that
            // rebuilt its menu, a lost focus target) are not about files and stay silent.
            if (result == DispatchResult::StaleOrigin && request.Source.Source == ActionSource::Menu &&
                request.Source.TargetFingerprint && State->TargetFingerprint() != request.Source.TargetFingerprint)
                gPrompter->ShowInfo(State->Main.HWindow, LoadStrW(IDS_INFOTITLE), LoadStrW(IDS_ACTION_STALE_MENU));
        }
}

std::shared_ptr<void> CoreActionHost::HoldPaletteFocus()
{
    const auto state = State;
    return GetCurrentThreadId() == state->OwnerThread && !state->TargetsStopped ? std::make_shared<Impl::PaletteFocus>(state) : nullptr;
}
bool CoreActionHost::OwnsPaletteFocus() const
{
    return GetCurrentThreadId() == State->OwnerThread && State->PaletteDepth != 0;
}

void CoreActionHost::SetKeyboardPresenter(KeyboardPresenter presenter)
{
    if (GetCurrentThreadId() != State->OwnerThread) return;
    State->KeyboardPresentation = presenter ? std::make_shared<const KeyboardPresenter>(std::move(presenter)) : nullptr;
}

bool CoreActionHost::EditShortcut(const std::wstring& action, HWND owner)
{
    const auto state = State;
    if (!owner) owner = state->Main.HWindow;
    const bool owningDialog = owner != state->Main.HWindow && IsWindow(owner) &&
        GetWindowThreadProcessId(owner, nullptr) == state->OwnerThread &&
        GetAncestor(owner, GA_ROOT) == owner && GetAncestor(owner, GA_ROOTOWNER) == state->Main.HWindow;
    if (GetCurrentThreadId() != state->OwnerThread || state->TargetsStopped || !state->Dispatcher->Read()->Catalogue->Find(action) ||
        (!owningDialog && owner != state->Main.HWindow) || !IsWindowEnabled(owner) || state->Main.HasLockedUI() || state->Main.HelpMode ||
        state->Main.HDisabledKeyboard || state->Main.DragMode || GetCapture()) return false;
    Impl::Invocation invocation(*state);
    const auto presenter = state->KeyboardPresentation;
    if (presenter) (*presenter)(owner, *this, action);
    else ShowKeyboardEditor(owner, *this, action);
    return true;
}

bool CoreActionHost::HasActiveInvocations() const
{
    return State->InvocationDepth != 0;
}

bool CoreActionHost::DeferClose(UINT message, WPARAM command, LPARAM parameter)
{
    if (!State->InvocationDepth)
        return false;
    State->DeferredCloseMessage = message;
    State->DeferredCloseCommand = command;
    State->DeferredCloseParameter = parameter;
    return true;
}

bool CoreActionHost::TextInputProtected(const MSG& message)
{
    if (GetCurrentThreadId() != State->OwnerThread || !State->OwnsFocusWindow(message.hwnd)) return false;
    const bool key = message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN ||
        message.message == WM_KEYUP || message.message == WM_SYSKEYUP;
    const auto focus = GetFocus();
    if (!State->OwnsFocusWindow(focus)) return false;
    const bool textContext = State->FocusContext(message.hwnd).rfind(L"core.main.panel", 0) != 0;
    const bool tracked = !key || !textContext || TrackActionTextComposition(focus);
    const bool composing = key && State->CompositionKeys.Protect(ActionTextFocusToken(focus),
        static_cast<unsigned>(message.wParam), message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN,
        ActionTextComposing(focus), ((GetKeyState(VK_CONTROL) | GetKeyState(VK_SHIFT) | GetKeyState(VK_MENU)) & 0x8000) != 0);
    return !tracked || composing || CompositionTerminatorPending(focus);
}

bool CoreActionHost::Translate(const MSG& message)
{
    auto& main = State->Main;
    if (CommandFocusTraceEnabled() && (message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN) &&
        (GetKeyState(VK_CONTROL) & 0x8000))
    {
        CommandFocusTrace(L"key=" + std::to_wstring(message.wParam) +
            L" owner=" + std::to_wstring(GetCurrentThreadId() == State->OwnerThread) +
            L" owns=" + std::to_wstring(State->OwnsFocusWindow(message.hwnd)) +
            L" focus=" + std::to_wstring(message.hwnd == GetFocus()) +
            L" caption=" + std::to_wstring(main.CaptionIsActive != FALSE) +
            L" busy=" + std::to_wstring(SalamanderBusy != FALSE) +
            L" capture=" + std::to_wstring(GetCapture() != nullptr) +
            L" locked=" + std::to_wstring(main.HasLockedUI() != FALSE) +
            L" disabledKeys=" + std::to_wstring(main.HDisabledKeyboard != nullptr) +
            L" quickRename=" + std::to_wstring(main.QuickRenameWindowActive() != FALSE) +
            L" palette=" + std::to_wstring(State->PaletteDepth) +
            L" frames=" + std::to_wstring(State->TargetFrameDepth) + L"/" + std::to_wstring(State->TargetDispatchDepth));
    }
    if (GetCurrentThreadId() != State->OwnerThread || !State->OwnsFocusWindow(message.hwnd)) return false;
    if (message.hwnd == GetFocus() && main.FolderTrees && main.FolderTrees->IsErrorControl(message.hwnd))
    {
        const bool down = message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN;
        const bool up = message.message == WM_KEYUP || message.message == WM_SYSKEYUP;
        if ((down && (message.wParam == VK_APPS || (message.wParam == VK_F10 && (GetKeyState(VK_SHIFT) & 0x8000)))) ||
            (up && message.wParam == VK_F10))
            return true; // F10 key-up must not activate the system menu through DefWindowProc.
    }
    if (message.message == WM_KEYDOWN && message.hwnd == GetFocus() &&
        main.FolderTrees && main.FolderTrees->IsErrorControl(message.hwnd) &&
        !(GetKeyState(VK_CONTROL) & 0x8000) && !(GetKeyState(VK_MENU) & 0x8000) &&
        (message.wParam == VK_RETURN || message.wParam == VK_ESCAPE || message.wParam == VK_SPACE || message.wParam == VK_TAB))
    {
        // Consume before the legacy accelerator table can translate Tab into a
        // panel switch. The native recovery control owns these editing keys.
        SendMessage(message.hwnd, message.message, message.wParam, message.lParam);
        return true;
    }
    const bool protectedInput = TextInputProtected(message);
    if ((message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN) && message.hwnd == GetFocus() &&
        IsCompositionTerminator(message.hwnd, message.wParam))
        return true; // Already handled by the IME, even when capture/tool gates bypass shortcut resolution.
    const bool textContext = State->FocusContext(message.hwnd).rfind(L"core.main.panel", 0) != 0;
    if ((message.message != WM_KEYDOWN && message.message != WM_SYSKEYDOWN) || !main.CaptionIsActive ||
        !main.LeftPanel || !main.RightPanel || main.QuickRenameWindowActive() || main.HasLockedUI() ||
        main.HDisabledKeyboard || main.DragMode || GetCapture() || message.wParam == VK_PROCESSKEY ||
        message.wParam == VK_PACKET || (message.hwnd != main.HWindow && !IsChild(main.HWindow, message.hwnd)))
        return false;
    const unsigned modifiers = ((GetKeyState(VK_CONTROL) & 0x8000) ? Control : 0) |
                               ((GetKeyState(VK_SHIFT) & 0x8000) ? Shift : 0) |
                               ((GetKeyState(VK_MENU) & 0x8000) ? Alt : 0) |
                               ((message.lParam & (1L << 24)) ? Extended : 0);
    Chord chord{static_cast<std::uint16_t>(message.wParam), static_cast<std::uint16_t>(modifiers)};
    // AltGr composition/text belongs to the focused control and keyboard layout.
    if (protectedInput || ((GetKeyState(VK_RMENU) & 0x8000) && (modifiers & Control) && (textContext || chord.Key != VK_RETURN)) ||
        (textContext && TextOwnsChord(chord, State->FocusContext(message.hwnd) == L"core.main.command-line")) ||
        (main.GetActivePanel()->QuickSearchMode && !(modifiers & (Control | Alt)) && TextOwnsChord(chord) &&
         ((chord.Key >= L'0' && chord.Key <= L'Z') || chord.Key == VK_SPACE ||
          (chord.Key >= VK_NUMPAD0 && chord.Key <= VK_DIVIDE) || (chord.Key >= VK_OEM_1 && chord.Key <= VK_OEM_102))) ||
        (main.EditMode && main.EditWindow && main.EditWindow->Dropped() &&
         (message.wParam == VK_UP || message.wParam == VK_DOWN || message.wParam == VK_RETURN || message.wParam == VK_ESCAPE)))
        return false;
    return InvokeShortcut(chord, false, (message.lParam & (1L << 30)) != 0);
}

bool CoreActionHost::InvokeShortcut(Chord chord, bool protectedInput, bool repeat)
{
    if (GetCurrentThreadId() != State->OwnerThread || protectedInput || State->ProtectedMainChord(chord))
        return false;
    State->RefreshPreset();
    const auto generation = State->Dispatcher->Read();
    const auto snapshot = generation->Bindings;
    if (!snapshot)
        return false;
    auto origin = Capture();
    origin.CatalogueGeneration = generation->CatalogueGeneration;
    origin.BindingGeneration = snapshot->Generation;
    origin.Source = ActionSource::Keyboard;
    const auto resolution = snapshot->Resolve(generation->Catalogue->Graph(), origin.Context, chord);
    if (resolution.Kind == ResolutionKind::Unhandled)
    {
        CommandFocusTrace(L"shortcut key=" + std::to_wstring(chord.Key) + L" unhandled in " + origin.Context);
        // Retired native/hardcoded defaults remain consumed after explicit unbind
        // or remap. Raw text still belongs to WM_CHAR/IME rather than this map.
        for (const auto& entry : State->CoreCatalogue->All())
            for (const auto& binding : entry.second.Defaults)
                if (binding.Key == chord && State->CoreCatalogue->Graph().IsWithin(origin.Context, binding.Context))
                    return true;
        return false;
    }
    if (resolution.Kind == ResolutionKind::Resolved)
    {
        const auto action = generation->Catalogue->Find(resolution.ActionId);
        const bool nonRepeating = action && (action->Adapter == CM_EDITLINE || (chord.Modifiers == Control &&
            ((action->Adapter == CM_UNDO && chord.Key == 'Z') ||
            ((action->Adapter == CM_TAB_NEW && chord.Key == 'T') ||
             (action->Adapter == CM_TAB_CLOSE && chord.Key == 'W')))));
        if (!repeat || !nonRepeating)
        {
            const auto result = State->Run(resolution.ActionId, origin, chord);
            CommandFocusTrace(L"shortcut " + resolution.ActionId + L" result=" + std::to_wstring(static_cast<int>(result)));
        }
    }
    return true;
}

bool CoreActionHost::Reserved(WORD hotkey)
{
    const unsigned flags = HIBYTE(hotkey);
    Chord chord{LOBYTE(hotkey), static_cast<std::uint16_t>(((flags & HOTKEYF_CONTROL) ? Control : 0) |
        ((flags & HOTKEYF_SHIFT) ? Shift : 0) | ((flags & HOTKEYF_ALT) ? Alt : 0) | ((flags & HOTKEYF_EXT) ? Extended : 0))};
    const auto generation = State->Dispatcher->Read();
    const auto snapshot = generation->Bindings;
    if (!snapshot)
        return false;
    const auto resolution = snapshot->Resolve(generation->Catalogue->Graph(), L"core.main.panel", chord);
    return resolution.Kind == ResolutionKind::Resolved && !State->PluginTargets.count(resolution.ActionId);
}

bool CoreActionHost::OwnsMigratedChord(WORD hotkey)
{
    const auto key = DecodeLegacyPluginHotKey(hotkey);
    const auto generation = State->Dispatcher->Read();
    const auto snapshot = generation->Bindings;
    if (!snapshot || !key.Valid())
        return false;
    for (const auto map : {&snapshot->Effective, &snapshot->Retired})
        for (const auto& pair : *map)
            if (!State->PluginTargets.count(pair.first))
                for (const auto& binding : pair.second)
                    if (binding.Key == key && generation->Catalogue->Graph().IsWithin(L"core.main.panel", binding.Context))
                        return true;
    return false;
}

std::shared_ptr<void> CoreActionHost::PausePluginMenuPublication()
{
    if (GetCurrentThreadId() != State->OwnerThread || State->TargetsStopped ||
        State->PluginMenuBatchDepth == (std::numeric_limits<unsigned>::max)()) return {};
    struct Batch
    {
        std::shared_ptr<Impl> Owner;
        Impl::Invocation Call;
        explicit Batch(std::shared_ptr<Impl> owner) : Owner(std::move(owner)), Call(*Owner) { ++Owner->PluginMenuBatchDepth; }
        ~Batch()
        {
            if (--Owner->PluginMenuBatchDepth || !Owner->PluginMenuBatchDirty) return;
            Owner->PluginMenuBatchDirty = false;
            if (Owner->TargetsStopped || !Owner->ProfileReady) return;
            try
            {
                if (!Owner->RebuildPluginMenus()) TRACE_E("Batched plugin action metadata publication failed; previous generation retained.");
            }
            catch (...) { TRACE_E("Batched plugin action metadata publication failed; previous generation retained."); }
        }
    };
    return std::make_shared<Batch>(State);
}

void CoreActionHost::PluginMenusChanged()
{
    if (GetCurrentThreadId() == State->OwnerThread && State->ProfileReady && !State->RebuildPluginMenus())
        TRACE_E("Plugin action metadata could not be published; previous generation retained.");
}

bool CoreActionHost::RefreshPluginMenus()
{
    if (GetCurrentThreadId() != State->OwnerThread)
        return false;
    State->ProfileReady = true;
    return State->RebuildPluginMenus();
}

bool CoreActionHost::RefreshPluginResources()
{
    if (GetCurrentThreadId() != State->OwnerThread || State->RebuildingPlugins) return false;
    State->ResourceDeclarations.clear();
    State->ProfileReady = true;
    return State->RebuildPluginMenus();
}

std::wstring CoreActionHost::PluginActionForMenuCommand(unsigned command) const
{
    if (command < CM_PLUGINCMD_MIN || command > CM_PLUGINCMD_MAX)
        return {};
    std::wstring result;
    for (int i = 0; i < Plugins.GetCount(); ++i)
    {
        const auto plugin = Plugins.Get(i);
        if (plugin->ActionMenuBuilding)
            continue;
        for (int j = 0; j < plugin->MenuItems.Count; ++j)
        {
            const auto item = plugin->MenuItems[j];
            if (item->SUID != static_cast<int>(command) || item->Type != pmitItemOrSeparator || item->Name.empty())
                continue;
            const auto id = PluginMenuActionId(plugin->DLLName, item->ID);
            const auto target = State->PluginTargets.find(id);
            if (target == State->PluginTargets.end() || !State->FindPlugin(target->second))
                continue;
            if (!result.empty() && result != id)
                return {};
            result = id;
        }
    }
    return result;
}

std::uint16_t CoreActionHost::EffectivePluginHotKey(const std::wstring& owner, int command) const
{
    const auto generation = State->Dispatcher->Read();
    const auto snapshot = generation->Bindings;
    if (!snapshot)
        return 0;
    const auto found = snapshot->Effective.find(PluginMenuActionId(owner, command));
    if (found != snapshot->Effective.end())
        for (const auto& binding : found->second)
            if (generation->Catalogue->Graph().IsWithin(L"core.main.panel", binding.Context))
                return EncodeLegacyPluginHotKey(binding.Key);
    return 0;
}

bool CoreActionHost::HasPluginMenuAction(const std::wstring& owner, int command) const
{
    return State->Dispatcher->Read()->Catalogue->Find(PluginMenuActionId(owner, command)) != nullptr;
}

bool CoreActionHost::PluginStoresHotKey(WORD key) const
{
    const auto chord = DecodeLegacyPluginHotKey(key);
    if (GetCurrentThreadId() != State->OwnerThread || !chord.Valid())
        return false;
    const auto generation = State->Dispatcher->Read();
    const auto& catalogue = *generation->Catalogue;
    for (const auto& pair : ResolveLayers(catalogue, State->ActivePreset, State->Current))
        if (pair.first.compare(0, 12, L"plugin.menu.") == 0)
            for (const auto& binding : pair.second)
                if (binding.Key == chord && catalogue.Graph().Overlaps(binding.Context, L"core.main.panel"))
                    return true;
    return false;
}

bool CoreActionHost::FindPluginHotKey(WORD key, bool ignoreSkillLevels, std::uint64_t ignoreInstance,
                                     int* pluginIndex, int* itemIndex) const
{
    const auto generation = State->Dispatcher->Read();
    const auto snapshot = generation->Bindings;
    if (!snapshot)
        return false;
    const auto resolved = snapshot->Resolve(generation->Catalogue->Graph(), L"core.main.panel", DecodeLegacyPluginHotKey(key));
    const auto target = State->PluginTargets.find(resolved.ActionId);
    if (resolved.Kind != ResolutionKind::Resolved || target == State->PluginTargets.end() || target->second.Instance == ignoreInstance)
        return false;
    int owner = -1, item = -1;
    const auto plugin = State->FindPlugin(target->second, &owner, &item);
    if (!plugin || (!ignoreSkillLevels && !(plugin->MenuItems[item]->SkillLevel & CfgSkillLevelToMenu(Configuration.SkillLevel))))
        return false;
    if (pluginIndex) *pluginIndex = owner;
    if (itemIndex) *itemIndex = item;
    return true;
}

bool CoreActionHost::PreparePluginKeyChanges(const std::wstring& owner,
    const std::vector<std::pair<int, WORD>>& changes, BindingSettings& draft) const
{
    auto candidate = State->Current;
    const auto generation = State->Dispatcher->Read();
    const auto effective = generation->Bindings;
    if (!effective)
        return false;
    const auto stored = ResolveLayers(*generation->Catalogue, State->ActivePreset, State->Current);
    for (const auto& change : changes)
    {
        const auto id = PluginMenuActionId(owner, change.first);
        const auto found = effective->Effective.find(id);
        if (found == effective->Effective.end())
            return false;
        auto& list = candidate.Overrides[id];
        list = stored.at(id);
        // The compatibility editor displays the first executable alias. Locate
        // that exact binding in Store; quarantined aliases remain editable data
        // and must not disappear when an unrelated displayed alias is changed.
        const auto displayed = std::find_if(found->second.begin(), found->second.end(), [&](const Binding& binding)
            { return generation->Catalogue->Graph().IsWithin(L"core.main.panel", binding.Context); });
        auto selected = list.end();
        if (displayed != found->second.end())
            selected = std::find(list.begin(), list.end(), *displayed);
        else
            selected = std::find_if(list.begin(), list.end(), [&](const Binding& binding)
                { return generation->Catalogue->Graph().IsWithin(L"core.main.panel", binding.Context); });
        if (!change.second)
        {
            if (selected != list.end())
                list.erase(selected);
        }
        else
        {
            const auto key = DecodeLegacyPluginHotKey(change.second);
            if (!key.Valid())
                return false;
            if (selected == list.end())
                list.push_back({L"core.main.panel", key});
            else
                selected->Key = key;
        }
        candidate.LegacyPluginBindings.emplace(id, 0x00010000u | change.second);
    }
    if (!IsPluginBindingRepair(State->PrepareBindings(State->Current), State->PrepareBindings(candidate)))
        return false;
    draft = std::move(candidate);
    return true;
}

bool CoreActionHost::ResetPluginMenuBindings(const std::wstring& owner)
{
    auto candidate = State->Current;
    const auto zero = PluginMenuActionId(owner, 0);
    if (zero.empty())
        return false;
    const auto prefix = zero.substr(0, zero.size() - 1);
    const auto generation = State->Dispatcher->Read();
    for (const auto& pair : generation->Catalogue->All())
        if (pair.first.compare(0, prefix.size(), prefix) == 0 && !pair.second.DefaultsKnown)
            return false;
    for (auto item = candidate.Overrides.begin(); item != candidate.Overrides.end();)
        if (item->first.compare(0, prefix.size(), prefix) == 0)
            item = candidate.Overrides.erase(item);
        else
            ++item;
    return Apply(candidate);
}

std::shared_ptr<const ActionGeneration> CoreActionHost::Generation() const { return State->Dispatcher->Read(); }
std::shared_ptr<NativePluginActionService> CoreActionHost::PluginService() const { return State->PluginActions; }
std::shared_ptr<const CommandCatalog> CoreActionHost::Catalog() const { return Generation()->Catalogue; }
std::shared_ptr<const BindingSnapshot> CoreActionHost::Bindings() const { return Generation()->Bindings; }
std::shared_ptr<const ViewerEncodingSnapshot> CoreActionHost::ViewerEncodings()
{
    if (GetCurrentThreadId() != State->OwnerThread || State->TargetsStopped) return {};
    if (State->EncodingChoices) return State->EncodingChoices;
    if (!CodeTables.IsLoaded() || State->RebuildingPlugins || State->PluginMenuBatchDepth) return {};
    std::vector<ViewerEncodingInput> inputs;
    ViewerEncodingInput none;
    if (!CodeTables.GetCodeName(0, none.Name)) return {};
    inputs.push_back(std::move(none));
    int index = 0; const wchar_t* name = nullptr; const char* table = nullptr;
    while (CodeTables.EnumCodeTables(State->Main.HWindow, &index, &name, &table))
    {
        if (!name || !table || index > CM_CODING_MAX - CM_CODING_MIN) continue;
        ViewerEncodingInput row; row.Ordinal = index; row.Name = name;
        std::copy(table, table + row.Table.size(), row.Table.begin());
        inputs.push_back(std::move(row));
    }
    const auto choices = MakeViewerEncodingSnapshot(inputs);
    const auto catalogue = choices ? AddViewerEncodingActions(*State->CoreCatalogue, *choices, CM_CODING_MIN, IDS_VIEWERCODINGMENU) : nullptr;
    if (!catalogue) return {};
    const auto previous = State->CoreCatalogue;
    State->CoreCatalogue = catalogue;
    if (!State->RebuildPluginMenus()) { State->CoreCatalogue = previous; return {}; }
    State->EncodingChoices = choices;
    return choices;
}
const BindingSettings& CoreActionHost::Settings() const { return State->Current; }
BindingMap CoreActionHost::Preset() const { return State->ActivePreset; }

bool CoreActionHost::Apply(const BindingSettings& settings)
{
    return ApplySettings(settings, nullptr).success;
}
RegistryResult CoreActionHost::SaveAndApply(HKEY profileConfiguration, const BindingSettings& settings)
{
    if (!profileConfiguration) return RegistryResult::Error(ERROR_INVALID_HANDLE);
    return ApplySettings(settings, profileConfiguration);
}
bool CoreActionHost::IsShortcutReserved(const Binding& binding) const
{
    if (GetCurrentThreadId() != State->OwnerThread) return true;
    const auto key = binding.Key;
    if (!key.Valid() || key.Key == VK_ESCAPE || key.Key == VK_TAB || (key.Key == VK_F4 && (key.Modifiers & Alt))) return true;
    const auto graph = State->Dispatcher->Read()->Catalogue;
    if (graph->Graph().IsWithin(binding.Context, L"core.main.edit") && TextOwnsChord(key, binding.Context == L"core.main.command-line")) return true;
    if (graph->Graph().IsWithin(binding.Context, L"core.viewer") &&
        ((key.Key >= VK_PRIOR && key.Key <= VK_DOWN) || key.Key == VK_APPS ||
            (key.Key == VK_F10 && (key.Modifiers & Shift)))) return true;
    if ((binding.Context == L"core.viewer.find" || binding.Context == L"core.viewer.offset") &&
        sally::plugin_actions::ProtectedDialogKey(key.Key, key.Modifiers & Control, key.Modifiers & Shift,
            key.Modifiers & Alt, false, false, false)) return true;
    for (const auto* scope : {L"core.find.criteria", L"core.find.settings", L"core.find.ignore-list", L"core.find.messages", L"core.find.duplicates"})
        if (graph->Graph().IsWithin(binding.Context, scope))
        {
            const bool list = binding.Context == std::wstring(scope) + L".list";
            const bool nativeList = list && ((key.Key == VK_INSERT || key.Key == VK_DELETE || key.Key == VK_F2) ||
                ((key.Modifiers & Alt) && (key.Key == VK_UP || key.Key == VK_DOWN)));
            const bool help = key.Key == VK_F1 && !(key.Modifiers & (Control | Shift | Alt));
            if (!nativeList && !help && sally::plugin_actions::ProtectedDialogKey(key.Key, key.Modifiers & Control, key.Modifiers & Shift,
                key.Modifiers & Alt, false, false, false)) return true;
        }
    if (graph->Graph().IsWithin(binding.Context, L"core.find") &&
        (key.Key == VK_APPS || (key.Key == VK_F10 && (key.Modifiers & Shift)))) return true;
    return graph->Graph().IsWithin(binding.Context, L"core.main") && State->ProtectedMainChord(key);
}
RegistryResult CoreActionHost::ApplySettings(const BindingSettings& settings, HKEY saveProfile)
{
    if (GetCurrentThreadId() != State->OwnerThread) return RegistryResult::Error(ERROR_INVALID_THREAD_ID);
    if (saveProfile && (State->SaveBlocked || !gRegistry)) return RegistryResult::Error(ERROR_INVALID_DATA);
    auto prepared = State->PrepareBindings(settings);
    if (!IsPluginBindingRepair(State->PrepareBindings(State->Current), prepared)) return RegistryResult::Error(ERROR_INVALID_DATA);
    const auto generation = State->Dispatcher->Read();
    auto preset = State->MakePreset(generation->Catalogue.get(), &prepared.Store);
    const auto retired = LegacyPluginRetiredBindings(*generation->Catalogue, prepared.Store);
    RegistryResult saved = RegistryResult::Error(ERROR_INVALID_DATA);
    const bool published = saveProfile ? State->Dispatcher->PublishWithWriter(generation->Catalogue, preset, prepared.Runtime, retired,
        [&] { saved = SaveSettings(*gRegistry, saveProfile, prepared.Store); return saved.success; }) :
        State->Dispatcher->Publish(generation->Catalogue, preset, prepared.Runtime, retired);
    if (!published) return saveProfile ? saved : RegistryResult::Error(ERROR_INVALID_DATA);
    State->AdvanceMainMenuPolicy();
    State->ActivePreset = std::move(preset);
    State->Current = std::move(prepared.Store);
    State->PluginConflicts = std::move(prepared.Conflicts);
    State->PluginInvalidBindings = std::move(prepared.Invalid);
    if (State->PluginActions) State->PluginActions->NotifyBindingsChanged();
    if (MainMenu.GetItemCount()) UpdateMenuLabels(MainMenu);
    return RegistryResult::Ok();
}

RegistryResult CoreActionHost::Load(HKEY profileConfiguration)
{
    if (GetCurrentThreadId() != State->OwnerThread)
        return RegistryResult::Error(ERROR_INVALID_THREAD_ID);
    if (!gRegistry)
        return RegistryResult::Error(ERROR_INVALID_HANDLE);
    BindingSettings settings;
    auto result = LoadSettings(*gRegistry, profileConfiguration, settings);
    if (result.success)
    {
        MigrateLegacyTabPreset(*State->CoreCatalogue, Configuration.TabKeysTotalCommander != FALSE, settings);
        State->AdvanceMainMenuPolicy();
        State->Current = std::move(settings);
        State->ProfileReady = true;
        if (!State->RebuildPluginMenus())
            result = RegistryResult::Error(ERROR_INVALID_DATA);
    }
    State->SaveBlocked = !result.success;
    return result;
}

RegistryResult CoreActionHost::Save(HKEY profileConfiguration)
{
    if (GetCurrentThreadId() != State->OwnerThread)
        return RegistryResult::Error(ERROR_INVALID_THREAD_ID);
    if (State->SaveBlocked)
        return RegistryResult::Error(ERROR_INVALID_DATA);
    return gRegistry ? SaveSettings(*gRegistry, profileConfiguration, State->Current) : RegistryResult::Error(ERROR_INVALID_HANDLE);
}

std::wstring CoreActionHost::ShortcutText(const std::wstring& id, const std::wstring& context) const
{
    const auto generation = State->Dispatcher->Read();
    const auto snapshot = generation->Bindings;
    if (!snapshot)
        return {};
    const auto it = snapshot->Effective.find(id);
    if (it == snapshot->Effective.end())
        return {};
    std::wstring text;
    std::vector<std::wstring> labels;
    for (const auto& binding : it->second)
        if (generation->Catalogue->Graph().IsWithin(context, binding.Context))
        {
            auto label = FormatActionChord(binding.Key);
            if (std::find(labels.begin(), labels.end(), label) != labels.end())
                continue;
            labels.push_back(label);
            if (!text.empty()) text += L", ";
            text += label;
        }
    return text;
}

std::wstring CoreActionHost::Label(const Action& action, bool contextual) const
{
    // Plugin resource references belong to their module, not sally.exe. Native
    // discovery has already copied their localized text into the catalogue.
    auto label = !action.Label.empty() ? WithoutShortcut(action.Label) :
        action.LabelResource ? WithoutShortcut(LoadStrW(action.LabelResource)) : std::wstring{};
    const auto command = static_cast<unsigned>(action.Adapter);
    const auto canonical = State->MainCommands.find(command);
    if (contextual && action.Id == L"core.tabs.tree" && command == CM_TAB_TREE &&
        canonical != State->MainCommands.end() && canonical->second == action.Id)
    {
        auto* panel = State->Main.GetActivePanel();
        if (panel && State->Main.FolderTrees)
            label = WithoutShortcut(LoadStrW(State->Main.FolderTrees->ToggleLabelResource(panel, panel->Tabs.Active())));
    }
    if (command >= CM_HOTPATH_GO_FIRST && command <= CM_HOTPATH_SET_LAST)
        label += L" " + std::to_wstring((command - CM_HOTPATH_GO_FIRST) % (CM_HOTPATH_GO_LAST - CM_HOTPATH_GO_FIRST + 1) + 1);
    if (command >= CM_PANEL_DRIVE_FIRST && command <= CM_PANEL_DRIVE_LAST)
        label += L" " + std::wstring(1, L'A' + command - CM_PANEL_DRIVE_FIRST) + L":";
    const auto target = State->PanelTargets.find(command);
    const auto owner = State->MainCommands.find(command);
    if (target != State->PanelTargets.end() && owner != State->MainCommands.end() && owner->second == action.Id)
        label = WithoutShortcut(LoadStrW(target->second == CorePanelTarget::Left ? IDS_MENU_LEFT : IDS_MENU_RIGHT)) + L" \u2014 " + label;
    return label;
}

void CoreActionHost::UpdateMenuLabels(CMenuPopup& menu)
{
    State->RefreshPreset();
    for (int i = 0; i < menu.GetItemCount(); ++i)
    {
        MENU_ITEM_INFO item{};
        item.Mask = MENU_MASK_ID | MENU_MASK_SUBMENU | MENU_MASK_STRING;
        if (!menu.GetItemInfo(i, TRUE, &item))
            continue;
        if (item.SubMenu)
            UpdateMenuLabels(*static_cast<CMenuPopup*>(item.SubMenu));
        const auto it = State->MainCommands.find(item.ID);
        const auto id = it != State->MainCommands.end() ? it->second :
            State->IsIndexedUserMenuCommand(item.ID) ? State->IndexedUserMenuAction(item.ID) :
            State->IsIndexedFileChoiceCommand(item.ID) ? State->IndexedFileChoiceAction(item.ID) : PluginActionForMenuCommand(item.ID);
        if (id.empty())
            continue;
        const auto target = State->PluginTargets.find(id);
        if (target != State->PluginTargets.end() && !State->Current.Overrides.count(id))
        {
            int index = -1;
            const auto plugin = State->FindPlugin(target->second, nullptr, &index);
            if (plugin && (plugin->MenuItems[index]->HotKey & HOTKEY_HINT))
                continue; // compatibility hint, not an executable host alias
        }
        std::wstring text(item.StringLen + 1, L'\0');
        item.String = text.data();
        item.StringLen = static_cast<DWORD>(text.size());
        if (!menu.GetItemInfo(i, TRUE, &item))
            continue;
        text.resize(wcslen(text.c_str()));
        text = WithoutShortcut(text);
        if (item.ID == CM_TAB_TREE && id == L"core.tabs.tree")
            if (const auto* action = Catalog()->Find(id)) text = Label(*action);
        const auto keys = ShortcutText(id, State->FocusContext(GetFocus()));
        if (!keys.empty()) text += L'\t' + keys;
        menu.SetItemTextW(i, TRUE, text.c_str());
    }
}

std::shared_ptr<ActionDispatcher> CoreActionHost::SharedDispatcher() const
{
    return GetCurrentThreadId() == State->OwnerThread ? State->Dispatcher : nullptr;
}

CoreActionHost& MainActions(CMainWindow& main)
{
    if (!main.NamedActions)
        main.NamedActions = std::make_unique<CoreActionHost>(main);
    return *main.NamedActions;
}

std::shared_ptr<ActionDispatcher> MainActionDispatcher()
{
    if (GetCurrentThreadId() != MainThreadID || !MainWindow) return {};
    return MainActions(*MainWindow).SharedDispatcher();
}

std::shared_ptr<NativePluginActionService> MainActionWindowService()
{
    if (GetCurrentThreadId() != MainThreadID || !MainWindow) return {};
    return MainActions(*MainWindow).PluginService();
}

std::shared_ptr<const ViewerEncodingSnapshot> MainViewerEncodingActions()
{
    if (GetCurrentThreadId() != MainThreadID || !MainWindow) return {};
    return MainActions(*MainWindow).ViewerEncodings();
}

std::shared_ptr<MainActionTargets> MainActionTargetService()
{
    if (GetCurrentThreadId() != MainThreadID || !MainWindow) return {};
    return MainActions(*MainWindow).TargetService();
}

bool TranslateMainActionShortcut(CMainWindow* main, const MSG& message)
{
    return main && main->LeftPanel && main->RightPanel && MainActions(*main).Translate(message);
}

bool MainActionTextInputProtected(CMainWindow* main, const MSG& message)
{
    return main && main->LeftPanel && main->RightPanel && MainActions(*main).TextInputProtected(message);
}

bool PostMainActionCommand(HWND owner, WPARAM command, LPARAM parameter)
{
    if (PostContextActionCommand(owner, command, parameter, ActionSource::Menu)) return true;
    if (GetCurrentThreadId() != MainThreadID) return false;
    return MainWindow && MainWindow->HWindow == owner && MainWindow->LeftPanel && MainWindow->RightPanel &&
           MainActions(*MainWindow).PostCommand(command, parameter, true);
}

bool PostMainToolbarAction(HWND owner, HWND toolbar, WPARAM command)
{
    if (PostContextActionCommand(owner, command, reinterpret_cast<LPARAM>(toolbar), ActionSource::Toolbar)) return true;
    if (GetCurrentThreadId() != MainThreadID) return false;
    if (!MainWindow || MainWindow->HWindow != owner || !toolbar || !IsChild(owner, toolbar) ||
        GetWindowThreadProcessId(toolbar, nullptr) != GetCurrentThreadId() ||
        !MainWindow->LeftPanel || !MainWindow->RightPanel)
        return false;
    return MainActions(*MainWindow).PostToolbarCommand(command, toolbar);
}

bool RouteMainActionCommand(CMainWindow& main, WPARAM command, LPARAM parameter)
{
    return main.LeftPanel && main.RightPanel && MainActions(main).SubmitCommand(command, parameter);
}

std::shared_ptr<void> BatchPluginMenuActions()
{
    if (!MainWindow || !MainWindow->NamedActions) return {};
    return MainActions(*MainWindow).PausePluginMenuPublication();
}

bool NotifyPluginMenuActionsChanged()
{
    if (!MainWindow)
        return false;
    MainActions(*MainWindow).PluginMenusChanged();
    return true;
}
}
