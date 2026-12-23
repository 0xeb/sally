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
    std::vector<unsigned> NativeCommands;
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
class MainActionTargets
{
public:
    ~MainActionTargets();
    std::shared_ptr<const Origin> Read() const;
    std::shared_ptr<const FileChoiceSnapshot> Choices() const;
    std::shared_ptr<const NativeUserMenuSnapshot> UserMenu() const;
    std::shared_ptr<const NativeSavedFindSnapshot> SavedFind() const;
    bool SettleSavedFind();
    void Wake();
    bool QueueShortcutEdit(const Origin& source, std::wstring action, std::function<void()> completed);
    bool OwnsForeground() const;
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
    using KeyboardPresenter = std::function<void(HWND, CoreActionHost&, const std::wstring&)>;
    void SetKeyboardPresenter(KeyboardPresenter presenter);
    bool EditShortcut(const std::wstring& action, HWND owner = nullptr);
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
    bool RefreshPluginResources();
    void SettleDeferredPluginResources();
    std::wstring PluginActionForMenuCommand(unsigned command) const;
    std::uint16_t EffectivePluginHotKey(const std::wstring& owner, int command) const;
    bool HasPluginMenuAction(const std::wstring& owner, int command) const;
    bool FindPluginHotKey(WORD key, bool ignoreSkillLevels, std::uint64_t ignoreInstance, int* pluginIndex, int* itemIndex) const;
    bool PluginStoresHotKey(WORD key) const;
    bool PreparePluginKeyChanges(const std::wstring& owner, const std::vector<std::pair<int, WORD>>& changes, BindingSettings& draft) const;
    bool ResetPluginMenuBindings(const std::wstring& owner);

    std::shared_ptr<const CommandCatalog> Catalog() const;
    std::shared_ptr<const BindingSnapshot> Bindings() const;
    std::shared_ptr<const ActionGeneration> Generation() const;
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
std::shared_ptr<void> HoldMainActionMenu(HWND owner);
bool PostMainActionCommand(HWND owner, WPARAM command, LPARAM parameter = 0);
bool PostMainToolbarAction(HWND owner, HWND toolbar, WPARAM command);
bool RouteMainActionCommand(CMainWindow& main, WPARAM command, LPARAM parameter);
std::wstring FormatActionChord(Chord chord);
bool NotifyPluginMenuActionsChanged();
std::shared_ptr<void> BatchPluginMenuActions();
}
