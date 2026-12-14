// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/commands/ActionDispatcher.h"
#include "common/commands/FileChoiceActions.h"
#include "common/commands/UserMenuActions.h"
#include "common/IRegistry.h"
#include <atomic>

struct CFindOptionsSnapshot;
class CMainWindow;
class CFilesWindow;
class CMenuPopup;

namespace sally::commands
{
// The opt-in focus and keyboard trace (SALLY_COMMAND_FOCUS_TRACE=1, read through a DBWIN listener).
void TraceFocus(const std::wstring& text);
bool TraceFocusEnabled();

class NativePluginActionService;
struct ViewerEncodingSnapshot;
inline constexpr UINT MainActionDispatchMessage = WM_APP + 0x1048;
inline constexpr UINT MainActionTargetMessage = WM_APP + 0x104d;
inline constexpr UINT MainUserMenuExecuteMessage = WM_APP + 0x104e;
class MainActionTargetScope;
enum class MainFileAction { Focus, View, AlternateView, Edit, ViewWith, EditWith, UserMenu };
struct NativeUserMenuSnapshot
{
    std::uint64_t CatalogueGeneration = 0, SourceRevision = 0;
    std::vector<UserMenuChoice> Rows;
    // Index-aligned native positions are transport only; action IDs exclude them.
    std::vector<unsigned> NativeCommands;
    // Independent CopyIcon handles stay alive through the source popup. No
    // borrowed CUserMenuItem or icon-reader ownership crosses the UI threads.
    std::vector<std::shared_ptr<void>> Icons;
};
struct NativeSavedFindSnapshot
{
    std::uint64_t CatalogueGeneration = 0;
    std::shared_ptr<const CFindOptionsSnapshot> Source;
};
struct MainUserMenuExecution
{
    const UserMenuChoice& Choice;
    const std::vector<UserMenuFile>& Files;
};
struct MainViewerFindSeed
{
    std::wstring Text;
    bool WholeWords = false, CaseSensitive = false, HexMode = false, Regular = false;
};
// Copied on the main owner before launching another UI thread. Readers never
// access mutable CMainWindow/panel objects; queued requests own their UTF-16 data.
class MainActionTargets
{
public:
    ~MainActionTargets();
    std::shared_ptr<const Origin> Read() const;
    std::shared_ptr<const FileChoiceSnapshot> Choices() const;
    std::shared_ptr<const NativeUserMenuSnapshot> UserMenu() const;
    std::shared_ptr<const NativeSavedFindSnapshot> SavedFind() const;
    // Complete the main owner's queued saved-search publication before a new
    // input origin. No command or borrowed payload crosses the bounded call.
    bool SettleSavedFind();
    void Wake();
    bool QueueShortcutEdit(const Origin& source, std::wstring action, std::function<void()> completed);
    bool OwnsForeground() const;
    // An admitted association attempt reports history to the original main
    // owner. This owned notification never selects a panel or invokes a file.
    bool RecordFileOpen(std::wstring path);
    bool QueueUserMenu(const Origin& source, const std::wstring& choice, std::vector<UserMenuFile> files);
    bool QueueFileFocus(const Origin& source, std::wstring path, std::wstring name, Origin parent = {});
    bool QueueFileOpen(const Origin& source, MainFileAction action, std::wstring fileName,
        int sourceUID, int lastIndex, MainViewerFindSeed seed = {});
    bool QueueFileChoice(const Origin& source, const std::wstring& choice, std::wstring fileName,
        int sourceUID, int lastIndex, MainViewerFindSeed seed = {});
private:
    struct Impl;
    std::shared_ptr<Impl> State;
    MainActionTargets(HWND window, DWORD thread, std::shared_ptr<std::atomic<std::uint64_t>> revision,
        std::shared_ptr<std::atomic<std::uint64_t>> menuRevision);
    void Publish(std::shared_ptr<const Origin> target);
    void PublishChoices(std::shared_ptr<const FileChoiceSnapshot> choices);
    void PublishUserMenu(std::shared_ptr<const NativeUserMenuSnapshot> choices);
    void PublishSavedFind(std::shared_ptr<const NativeSavedFindSnapshot> snapshot);
    void Suspend();
    void Stop();
    friend class CoreActionHost;
    friend class MainActionTargetScope;
};
enum class CorePanelTarget { Active, Left, Right };
struct CoreMenuAction
{
    const wchar_t* Id;
    std::uint32_t Command;
    std::uint32_t LabelResource;
    std::uint32_t CategoryResource;
    DWORD* Enabler;
    CorePanelTarget PanelTarget = CorePanelTarget::Active;
    std::uint32_t CanonicalCommand = 0;
};

// The native menu builder owns these enablers for the lifetime of the process.
// Every returned label/category is a built-in localized resource reference.
std::vector<CoreMenuAction> CoreMainMenuActions();
std::vector<CoreMenuAction> CoreToolBarActions();
const wchar_t* CoreMainMenuActionId(std::uint32_t command);

class CoreActionHost
{
public:
    explicit CoreActionHost(CMainWindow& main);
    ~CoreActionHost();
    CoreActionHost(const CoreActionHost&) = delete;
    CoreActionHost& operator=(const CoreActionHost&) = delete;

    Origin Capture(HWND sourceFocus = nullptr);
    Availability Query(const std::wstring& id, const Origin& origin);
    std::vector<Availability> QueryMany(const std::vector<std::wstring>& ids, const Origin& origin);
    bool ValidateServiceOrigin(const Origin& origin) const;
    DispatchResult Invoke(const std::wstring& id, const Origin& origin);
    std::shared_ptr<const FileChoiceSnapshot> FileChoices();
    DispatchResult InvokeFileChoice(const std::wstring& id, Origin origin, const wchar_t* fileName = nullptr,
        int sourceUID = -1, int lastIndex = -1);
    std::wstring ActionForCommand(unsigned command) const;
    bool SubmitCommand(WPARAM command, LPARAM parameter);
    bool PostCommand(WPARAM command, LPARAM parameter = 0, bool menuSelection = false);
    std::shared_ptr<void> HoldMenuOrigin();
    bool PostToolbarCommand(WPARAM command, HWND toolbar);
    bool PostToolbarAction(const std::wstring& action, HWND toolbar);
    std::wstring ShortcutContext(const CFilesWindow* panel = nullptr) const;
    void Deliver();
    bool HasActiveInvocations() const;
    // Main-owned configuration presentation shares action close deferral. The
    // optional host-only presenter keeps native UI transport independently testable.
    using KeyboardPresenter = std::function<void(HWND, CoreActionHost&, const std::wstring&)>;
    void SetKeyboardPresenter(KeyboardPresenter presenter);
    bool EditShortcut(const std::wstring& action, HWND owner = nullptr);
    // Owner-thread presentation scope: automatic activation must not cancel
    // editing or change the captured panel context while the palette owns focus.
    std::shared_ptr<void> HoldPaletteFocus();
    bool OwnsPaletteFocus() const;
    bool DeferClose(UINT message, WPARAM command, LPARAM parameter);
    bool Translate(const MSG& message);
    bool TextInputProtected(const MSG& message);
    bool InvokeShortcut(Chord chord, bool protectedInput = false, bool repeat = false);
    bool Reserved(WORD hotkey);
    bool OwnsMigratedChord(WORD hotkey);
    void PluginMenusChanged();
    std::shared_ptr<void> PausePluginMenuPublication();
    bool RefreshPluginMenus();
    // Explicit install/configuration boundary, never a search-keystroke load.
    // Reads declarative resources as data only and keeps profile overrides.
    bool RefreshPluginResources();
    std::wstring PluginActionForMenuCommand(unsigned command) const;
    std::uint16_t EffectivePluginHotKey(const std::wstring& owner, int command) const;
    bool HasPluginMenuAction(const std::wstring& owner, int command) const;
    bool FindPluginHotKey(WORD key, bool ignoreSkillLevels, std::uint64_t ignoreInstance, int* pluginIndex, int* itemIndex) const;
    // True when a plugin command has this main-window key stored, even if it is currently set
    // aside because another owner claims the same key.
    bool PluginStoresHotKey(WORD key) const;
    bool PreparePluginKeyChanges(const std::wstring& owner, const std::vector<std::pair<int, WORD>>& changes, BindingSettings& draft) const;
    bool ResetPluginMenuBindings(const std::wstring& owner);

    std::shared_ptr<const CommandCatalog> Catalog() const;
    std::shared_ptr<const BindingSnapshot> Bindings() const;
    // Workers must pin the pair, never combine two independent accessor reads.
    std::shared_ptr<const ActionGeneration> Generation() const;
    // Copy on the main UI thread before launching an auxiliary UI owner.
    std::shared_ptr<ActionDispatcher> SharedDispatcher() const;
    std::shared_ptr<MainActionTargets> TargetService() const;
    void RefreshTargetSnapshot();
    DispatchResult DeliverTarget(WPARAM cookie, LPARAM token);
    std::shared_ptr<NativePluginActionService> PluginService() const;
    std::shared_ptr<const ViewerEncodingSnapshot> ViewerEncodings();
    const BindingSettings& Settings() const;
    BindingMap Preset() const;
    bool Apply(const BindingSettings& settings);
    RegistryResult SaveAndApply(HKEY profileConfiguration, const BindingSettings& settings);
    bool IsShortcutReserved(const Binding& binding) const;
    RegistryResult Load(HKEY profileConfiguration);
    RegistryResult Save(HKEY profileConfiguration);
    std::wstring ShortcutText(const std::wstring& action, const std::wstring& context) const;
    // Shortcut editing uses the stable catalogue name; invocation surfaces use the current panel.
    std::wstring Label(const Action& action, bool contextual = true) const;
    void UpdateMenuLabels(CMenuPopup& menu);

private:
    RegistryResult ApplySettings(const BindingSettings& settings, HKEY saveProfile);
    bool QueueCommand(WPARAM command, const Origin& origin);
    bool QueueAction(const std::wstring& action, const Origin& origin);
    struct Impl;
    std::shared_ptr<Impl> State;
    static void RefreshTargetSnapshot(const std::shared_ptr<Impl>& state);
    static bool FlushFileHistory(const std::shared_ptr<Impl>& state);
    friend class MainActionTargetScope;
};

// Stack-only owner boundaries. The thread-dispatch scope also covers panel
// children and idle work; nested window messages cannot publish intermediate
// state. Destruction of the main window invalidates pending work.
class MainActionTargetScope
{
public:
    explicit MainActionTargetScope(CMainWindow* main);
    MainActionTargetScope(CMainWindow& main, UINT message);
    ~MainActionTargetScope();
    MainActionTargetScope(const MainActionTargetScope&) = delete;
    MainActionTargetScope& operator=(const MainActionTargetScope&) = delete;
private:
    std::shared_ptr<void> State;
    bool DispatchBoundary = false;
};

CoreActionHost& MainActions(CMainWindow& main);
std::shared_ptr<ActionDispatcher> MainActionDispatcher();
std::shared_ptr<NativePluginActionService> MainActionWindowService();
std::shared_ptr<const ViewerEncodingSnapshot> MainViewerEncodingActions();
std::shared_ptr<MainActionTargets> MainActionTargetService();
bool TranslateMainActionShortcut(CMainWindow* main, const MSG& message);
bool MainActionTextInputProtected(CMainWindow* main, const MSG& message);
// True means an owned action was submitted (including a rejected stale/disabled
// request). False means the caller should retain its existing command route.
std::shared_ptr<void> HoldMainActionMenu(HWND owner);
bool PostMainActionCommand(HWND owner, WPARAM command, LPARAM parameter = 0);
bool PostMainToolbarAction(HWND owner, HWND toolbar, WPARAM command);
bool RouteMainActionCommand(CMainWindow& main, WPARAM command, LPARAM parameter);
std::wstring FormatActionChord(Chord chord);
// This host-only hook never loads a DLL or clears compatibility records.
bool NotifyPluginMenuActionsChanged();
std::shared_ptr<void> BatchPluginMenuActions();
}
