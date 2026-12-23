// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/PasswordManagerState.h"
#include "QtProfileCatalog.h"
#include "common/commands/KeyBindings.h"
#include "common/supporter/SupporterState.h"

#include "common/CommandShellSettings.h"
#include "common/ConfigConfirmations.h"
#include "common/PluginRecordsConfig.h"
#include "common/ConfigGeneral.h"
#include "common/ConfigHotPaths.h"
#include "common/ConfigChangeDrive.h"
#include "common/ConfigViewer.h"
#include "common/ConfigArchiveAssociations.h"
#include "common/PackerConfig.h"
#include "common/ConfigAppearance.h"
#include "common/ConfigColors.h"
#include "common/ui/HighlightRulesModel.h"
#include "common/ConfigMainWindow.h"
#include "common/ConfigRecycle.h"
#include "common/ConfigDrives.h"
#include "common/RunPolicies.h"
#include "common/HotPathValues.h"
#include "common/MainBarsConfigValues.h"
#include "common/MainConfigValues.h"
#include "common/ToolBarConfigValues.h"
#include "common/UserMenuItems.h"
#include "common/ui/ViewTemplates.h"
#include "mainwindow/QtMainFrameSpec.h"

#include <memory>
#include <optional>
#include <string>

#include "../../common/ConfigurationStartup.h"

namespace sally::security
{
class CredentialSession;
}

namespace sally::qt
{
struct QtMainSettings
{
    commands::BindingSettings actionBindings;
    configuration::FontSetting dialogFont;
    bool bindingsReadable = true;
    DWORD version = SalCurrentConfigVersion;
    std::optional<SalPanelConfigValues> panels[2];
    QtTabSession tabSessions[2];
    bool showTabs = true;
    tabs::Preferences tabPreferences;
    ShellTarget commandShell = Sally::ShellProfiles::DefaultTarget();
    Sally::ShellProfiles::Shortcuts shellShortcuts = Sally::ShellProfiles::EmptyShortcuts();
    std::optional<SalWindowConfigValues> window;
    std::optional<DWORD> rightPanelFocused;
    bool saveHistory = true;
    bool commandLineFocused = false;
    bool enableCmdLineHistory = true;
    bool saveCmdLineHistory = true;
    bool saveWorkDirs = false;
    ConfigRecycleValues recyclePage;
    RunPolicies runPolicies;
    ConfigDrivesValues drivesPage;
    std::vector<std::wstring> workingDirectories;
    ConfigGeneralValues generalPage = [] {
        ConfigGeneralValues values;
        values.updateCheckMode = 0;
        return values;
    }();
    ConfigPanelsValues panelsPage;
    QtConfigurationMemory configuration;
    bool alwaysOnTop = false;
    int skillLevel = 2;
    int thumbnailSize = 94;
    std::wstring language;
    std::wstring languageLoaded;
    bool confirmAlwaysOnTop = true;
    int mainWindowIconIndex = 0;
    ConfigMainWindowValues mainWindowPage;
    ConfigAppearanceValues appearancePage;
    sally::colors::ColorsValues colorsPage = [] {
        sally::colors::ColorsValues values;
        values.rules = sally::colors::DefaultHighlightRules();
        return values;
    }();
    ConfigChangeDriveValues changeDrivePage;
    bool hotPathAutoConfig = true;
    ConfigConfirmationsValues confirmations;
    QtMainClientSpec::Archivers archivers;
    QtClientMemory memory;
    SalHotPathValues hotPaths;
    MainBars bars;
    SalToolBarConfigValues toolBars;
    std::optional<std::vector<UserMenuItemValue>> userMenu;
    bool userMenuEdited = false;
    std::optional<ViewTemplates> viewTemplates;
    sally::viewer::ConfigViewerValues viewer;
    sally::viewer::ConfigAssociations associations = sally::viewer::DefaultAssociations();
    std::optional<std::vector<sally::archives::ArchiveAssociationLine>> archiveAssociations;
    std::optional<sally::packers::PackerList> customPackers;
    std::optional<sally::packers::UnpackerList> customUnpackers;
    bool stored = false;
    sally::plugins::PluginsConfigValues plugins;
};

class QtMainFrame;
class QtSettings;

void ApplyMainSettings(const QtMainSettings& stored, QtMainFrameSpec& spec);
void UpgradeStoredPackers(int version, const CLanguageCatalog& catalog);
std::wstring StoredPanelFolder(const QtMainSettings& stored, int panel);
RegistryResult SaveMainSettings(QtSettings& settings, const QtMainSettings& stored, const QtMainFrame& frame);
sally::passwords::PasswordManagerState& QtPasswordManager();
sally::security::CredentialSession* QtCredentials();
QtMainSettings CollectMainSettings(const QtMainSettings& stored, const QtMainFrame& frame);
bool SaveOnExit(const QtMainSettings& stored, const QtMainFrame& frame);

class QtSettings
{
public:
    static std::unique_ptr<QtSettings> Open(const std::string& option, const std::wstring& profile = std::wstring());
    RegistryResult StartProfile(const std::wstring& requested, bool specified);
    QtProfileCatalog* Profiles() const { return profiles_.get(); }
    const std::wstring& Root() const { return root_; }

    bool ChooseStartConfiguration(const sally::config::StartupQuestions& questions, std::vector<std::wstring>& remove);
    const std::wstring& AutoImportedFrom() const { return autoImportedFrom_; }
    bool UndoAutoImport();
    void DeleteOldConfigurations(const std::vector<std::wstring>& roots);
    QtMainSettings Load();
    plugins::ConfigurationStore PluginStore() const;
    plugins::ConfigurationStore StoreAt(const wchar_t* key) const;
    RegistryResult WriteBindings(const commands::BindingSettings& settings);
    std::wstring StoredLanguage();
    RegistryResult Save(const QtMainSettings& settings, double split, double beforeZoomSplit);
    bool Export(const std::wstring& file, bool clearKey, bool& readFailed);
    std::wstring StoreFile() const { return storeFile_; }
    std::uint64_t UpdateTime(const wchar_t* name) const;
    void SetUpdateTime(const wchar_t* name, std::uint64_t value);
    Sally::Supporter::Preferences SupporterState() const;
    bool WriteSupporterState(const Sally::Supporter::Preferences& state, unsigned fields);
    std::wstring UpdateFeedUrl() const;
    bool ImportConfigurationFile(const std::wstring& file);
    static bool RegistryFileParses(const std::wstring& file);

private:
    RegistryResult WriteMainSnapshot(IRegistry& destination, const QtMainSettings& settings, double split, double beforeZoomSplit);
    commands::BindingSettings persistedBindings_;
    packers::ArchiverExecutables persistedExecutables_;
    std::uint64_t persistedFindRevision_ = 0;
    bool credentialsCurrent_ = true;
    std::shared_ptr<IRegistry> store_;
    std::unique_ptr<QtProfileCatalog> profiles_;
    std::wstring storeFile_;
    std::wstring root_;
    std::wstring autoImportedFrom_;
};
void QtConfigurationFiles(const QtSettings* settings, std::wstring& file, std::wstring& folder);
}
