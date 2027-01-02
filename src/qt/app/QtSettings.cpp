// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSettings.h"
#include "common/SalSync.h"
#include "common/security/CredentialJournalRegistry.h"
#include "qt/app/CredentialSession.h"
#include <QCryptographicHash>
#include <random>
#include "common/commands/CoreActionCatalog.h"
#include "common/PanelTabPairs.h"
#include "common/commands/CommandBindingsConfig.h"
#include "common/configuration/CheckedRegistryWriter.h"
#include <QUuid>
#include "QtHotPathExpansion.h"

#include "mainwindow/QtMainClient.h"
#include "mainwindow/QtMainFrame.h"
#include "mainwindow/QtPanel.h"
#include "viewer/QtViewerWindow.h"
#include "platform/QtPlatformServices.h"
#include "platform/QtPluginHost.h"
#include "common/CommandLineEdit.h"
#include "common/ConfigProfile.h"
#include "common/ConfigVersionConversions.h"
#include "common/ConfigVersionImport.h"
#include "common/SettingsDocument.h"
#include "common/PaneNavigation.h"
#include "common/PathModel.h"
#include "common/CopyMoveOptionsValues.h"
#include "common/PaneFilterSetting.h"
#include "common/IEnvironment.h"
#include "common/IProcess.h"
#include "common/unicode/WideVariableExpansion.h"
#include "common/WorkdirsHistorySerializer.h"
#include "registry_names.h"
#include "common/ConfigExportReg.h"
#include "common/lang/LanguageCatalog.h"
#if !defined(_WIN32)
#include "linux/PosixSettingsServices.h"
#include <filesystem>
#endif

#include <cwctype>
#include <algorithm>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QDebug>
#if defined(_WIN32)
#include "../../reglib/src/precomp.h"
#include "../../reglib/src/regparse.h"
#endif
#include <QFileInfo>
#include <QString>

namespace sally::qt
{
namespace
{
constexpr int HistorySize = 20;
constexpr int FindHistorySize = 30;

#ifdef _WIN32
class ProfileWriteLease
{
public:
    ProfileWriteLease()
    {
        std::wstring sid;
        std::vector<uint8_t> binary;
        const auto user = GetWin32Process()->GetCurrentUserId(binary, sid);
        if (!user.success)
        {
            error_ = user.errorCode;
            return;
        }
        const std::wstring name = L"Global\\" SAL_REG_MUTEX_LOADSAVE_W L"_" + sid;
        handle_ = SalOpenNamedMutexForWait(name.c_str());
        if (!handle_)
        {
            error_ = GetLastError();
            return;
        }
        const auto result = SalWaitForSingleObject(handle_, 5000);
        held_ = result == WAIT_OBJECT_0 || result == WAIT_ABANDONED;
        if (!held_)
            error_ = result == WAIT_TIMEOUT ? ERROR_BUSY : GetLastError();
    }
    ~ProfileWriteLease()
    {
        if (held_)
            SalReleaseMutex(handle_);
        if (handle_)
            SalCloseMutex(handle_);
    }
    RegistryResult Status() const { return held_ ? RegistryResult::Ok() : RegistryResult::Error(error_); }

private:
    HANDLE handle_ = nullptr;
    bool held_ = false;
    LONG error_ = ERROR_ACCESS_DENIED;
};
#endif

QtTabSession LoadTabSession(IRegistry& registry, HKEY root, const wchar_t* panel, std::wstring& generation)
{
    QtTabSession session;
    HKEY key = nullptr;
    const auto opened = registry.OpenKeyRead(root, (std::wstring(panel) + L"\\Tabs").c_str(), key);
    if (!opened.success)
    {
        session.preserveStored = !opened.notFound() && opened.errorCode != ERROR_PATH_NOT_FOUND;
        return session;
    }
    DWORD active = 0;
    registry.GetString(key, L"Pair Save Generation", generation);
    registry.GetDWord(key, L"Active", active);
    for (size_t i = 0; i < tabs::PanelTabSet::kMaxTabs; ++i)
    {
        HKEY tab = nullptr;
        const auto openedTab = registry.OpenKeyRead(key, std::to_wstring(i + 1).c_str(), tab);
        if (!openedTab.success)
        {
            session.preserveStored = !openedTab.notFound() && openedTab.errorCode != ERROR_PATH_NOT_FOUND;
            break;
        }
        tabs::TabValues values;
        for (const auto* name : tabs::kTabNumberValues)
        {
            DWORD value = 0;
            if (registry.GetDWord(tab, name, value).success)
                values.Numbers.emplace(name, value);
        }
        for (const auto* name : tabs::kTabStringValues)
        {
            std::wstring value;
            if (registry.GetString(tab, name, value).success)
                values.Strings.emplace(name, std::move(value));
        }
        registry.CloseKey(tab);
        tabs::TabRecord record;
        if (!tabs::Decode(values, ViewTemplateCount, stAttr, record) || !record.DecodedSchema)
        {
            session.preserveStored = true;
            break;
        }
        session.records.push_back(std::move(record));
    }
    registry.CloseKey(key);
    if (!session.records.empty() && active >= session.records.size())
        session.preserveStored = true;
    session.active = active;
    return session;
}

bool SaveTabSession(IRegistry& registry, HKEY root, const wchar_t* panel, const QtTabSession& session, const std::wstring& generation)
{
    if (session.preserveStored || session.records.empty())
        return true;
    HKEY key = nullptr;
    if (!registry.CreateKey(root, (std::wstring(panel) + L"\\Tabs").c_str(), key).success)
        return false;
    bool ok = registry.SetString(key, L"Pair Save Generation", L"").success;
    const auto removed=[](RegistryResult status){return status.success || status.notFound() || status.errorCode==ERROR_PATH_NOT_FOUND;};
    for (size_t i = 0; ok && i < session.records.size(); ++i)
    {
        const auto name = std::to_wstring(i + 1);
        HKEY tab = nullptr;
        ok = registry.CreateKey(key, name.c_str(), tab).success;
        if (!ok)
            break;
        const auto encoded = tabs::Encode(session.records[i]);
        for (const auto& pair : encoded.Numbers)
            ok = registry.SetDWord(tab, pair.first.c_str(), pair.second).success && ok;
        for (const auto& pair : encoded.Strings)
            ok = registry.SetString(tab, pair.first.c_str(), pair.second.c_str()).success && ok;
        for (const auto* field : tabs::kTabStringValues)
            if (!encoded.Strings.count(field))
                ok = removed(registry.DeleteValue(tab, field)) && ok;
        for (const auto* field : tabs::kTabNumberValues)
            if (!encoded.Numbers.count(field))
                ok = removed(registry.DeleteValue(tab, field)) && ok;
        registry.CloseKey(tab);
    }
    for (size_t i = session.records.size(); ok && i < tabs::PanelTabSet::kMaxTabs; ++i)
    {
        const auto name = std::to_wstring(i + 1);
        ok = removed(registry.DeleteKeyRecursive(key, name.c_str()));
    }
    if (ok)
        ok = registry.SetDWord(key, L"Active", static_cast<DWORD>(session.active)).success;
    if (ok)
        ok = registry.SetString(key, L"Pair Save Generation", generation.c_str()).success;
    registry.CloseKey(key);
    return ok;
}

std::wstring ExistingFolderOrParent(std::wstring path)
{
    for (int depth = 0; depth < 256 && !path.empty(); depth++)
    {
        if (QFileInfo(QString::fromStdWString(path)).isDir())
            return path;
        const std::optional<PaneUpTarget> up = PathUpTarget(NativePathFlavor(), path);
        if (!up)
            break;
        path = up->parent;
    }
    return std::wstring();
}

struct HotPathExpansion
{
    bool failed = false;
};

std::wstring WithSeparator(std::wstring folder)
{
    const wchar_t separator = QDir::separator().unicode();
    if (!folder.empty() && folder.back() != separator)
        folder += separator;
    return folder;
}

std::wstring HotPathWinDir(void* param)
{
    std::wstring folder;
    if (gEnvironment == nullptr || !gEnvironment->GetWindowsDirectory(folder).success || folder.empty())
        static_cast<HotPathExpansion*>(param)->failed = true;
    return WithSeparator(folder);
}

std::wstring HotPathSysDir(void* param)
{
    std::wstring folder;
    if (gEnvironment == nullptr || !gEnvironment->GetSystemDirectory(folder).success || folder.empty())
        static_cast<HotPathExpansion*>(param)->failed = true;
    return WithSeparator(folder);
}

std::wstring HotPathSalDir(void*)
{
    return WithSeparator(QDir::toNativeSeparators(QCoreApplication::applicationDirPath()).toStdWString());
}

bool ExpandHotPathExpressionHere(const std::wstring& expression, std::wstring& folder)
{
    static const sally::unicode::WideVarEntry variables[] = {
        {L"WinDir", HotPathWinDir}, {L"SysDir", HotPathSysDir}, {L"SalDir", HotPathSalDir}, {nullptr, nullptr}};
    HotPathExpansion expansion;
    std::wstring text;
    if (!sally::unicode::ExpandWideVarString(expression.c_str(), variables, &expansion, &text) || expansion.failed)
        return false;
    const wchar_t separator = QDir::separator().unicode();
    const size_t keep = separator == L'\\' ? 2 : 1;
    if (text.size() > keep)
    {
        size_t write = keep;
        for (size_t read = keep; read < text.size(); read++)
        {
            if (text[read] == separator && read + 1 < text.size() && text[read + 1] == separator)
                continue;
            text[write++] = text[read];
        }
        text.resize(write);
    }
    folder = text;
    return true;
}
}

bool ExpandHotPathExpression(const std::wstring& expression, std::wstring& folder)
{
    return ExpandHotPathExpressionHere(expression, folder);
}

std::wstring StoredPanelFolder(const QtMainSettings& stored, int panel)
{
    return stored.panels[panel] ? ExistingFolderOrParent(stored.panels[panel]->path) : std::wstring();
}

void UpgradeStoredPackers(int version, const CLanguageCatalog& catalog)
{
    const auto loadText = [&catalog](int id) {
        const std::wstring* text = catalog.FindStringPointer(id);
        return text != nullptr ? *text : std::wstring();
    };
    if (QtCustomPackers())
        sally::packers::UpgradePackers(*QtCustomPackers(), version, loadText);
    if (QtCustomUnpackers())
        sally::packers::UpgradeUnpackers(*QtCustomUnpackers(), version, loadText);
}

namespace
{
class SettingsCredentialStore final : public security::ICredentialRewriteStore
{
public:
    explicit SettingsCredentialStore(plugins::ConfigurationStore store) : store_(std::move(store)) {}
    RegistryResult Read(security::CredentialJournalSnapshot& snapshot) override
    {
        return store_(false, [&snapshot](IRegistry& registry, const std::wstring& path)
                      { return security::ReadCredentialJournal(registry, path, snapshot); });
    }
    RegistryResult CompareAndWrite(const security::CredentialJournalSnapshot& expected, const security::CredentialBytes& replacement) override
    {
        return store_(true, [&](IRegistry& registry, const std::wstring& path)
                      { return security::ReplaceCredentialJournal(registry, path, expected, replacement); });
    }

private:
    plugins::ConfigurationStore store_;
};
struct CredentialsOfStore
{
    explicit CredentialsOfStore(plugins::ConfigurationStore place)
        : store(std::move(place)), session(QtPasswordManager(), store,
                                           [](const BYTE* data, size_t size, security::CipherFingerprint& fingerprint) -> DWORD {
                                               const QByteArray digest = QCryptographicHash::hash(
                                                   QByteArrayView(reinterpret_cast<const char*>(data), static_cast<qsizetype>(size)),
                                                   QCryptographicHash::Sha256);
                                               if (size == 0 || digest.size() != static_cast<qsizetype>(fingerprint.size()))
                                                   return ERROR_INVALID_PARAMETER;
                                               std::copy(digest.begin(), digest.end(), fingerprint.begin());
                                               return ERROR_SUCCESS;
                                           },
                                           [] {
                                               static std::random_device device;
                                               return static_cast<std::uint8_t>(device() & 0xFF);
                                           })
    {
    }
    SettingsCredentialStore store;
    security::CredentialSession session;
};
std::unique_ptr<CredentialsOfStore>& Credentials()
{
    static std::unique_ptr<CredentialsOfStore> credentials;
    return credentials;
}
void OpenCredentials(plugins::ConfigurationStore place)
{
    Credentials() = std::make_unique<CredentialsOfStore>(std::move(place));
    if (const RegistryResult loaded = Credentials()->session.Load(); !loaded.success)
        qWarning("Cannot read the stored passwords' journal: %ld", static_cast<long>(loaded.errorCode));
}
}

void ApplyMainSettings(const QtMainSettings& stored, QtMainFrameSpec& spec)
{
    spec.client.showTabs = stored.showTabs;
    spec.client.tabPreferences = stored.tabPreferences;
    spec.client.commandShell = stored.commandShell;
    spec.client.shellShortcuts = stored.shellShortcuts;
    for (int panel = 0; panel < 2; ++panel)
        spec.client.tabSessions[panel] = stored.tabSessions[panel];
    if (stored.window)
    {
        const SalConfigRect& r = stored.window->normal;
        if (r.right > r.left && r.bottom > r.top)
        {
            spec.normalRect = {r.left, r.top, r.right, r.bottom};
            spec.usePhysicalNormalRect = true;
        }
        spec.showState = stored.window->show == 3   ? QtMainFrameShowState::Maximized
                                                                         : QtMainFrameShowState::Normal;
        if (stored.window->split)
            spec.client.splitPosition = *stored.window->split;
        if (stored.window->beforeZoomSplit)
            spec.client.beforeZoomSplitPosition = *stored.window->beforeZoomSplit;
    }
    for (int panel = 0; panel < 2; panel++)
        if (stored.panels[panel])
        {
            const SalPanelConfigValues& values = *stored.panels[panel];
            if (values.viewTemplate)
                spec.client.viewTemplates[panel] = static_cast<int>(*values.viewTemplate);
            if (values.sortType)
                spec.client.sortTypes[panel] = static_cast<int>(*values.sortType);
            if (values.reverseSort)
                spec.client.reverseSorts[panel] = *values.reverseSort != 0;
            spec.client.filters[panel] = PaneFilterFromConfig(values.filterEnabled, values.filter, stored.version);
        }
    for (int panel = 0; panel < 2; panel++)
        if (stored.panels[panel])
        {
            const SalPanelConfigValues& values = *stored.panels[panel];
            QtPanelSpec& lines = panel == 0 ? spec.client.panel : spec.client.rightPanel;
            if (values.directoryLine)
                lines.directoryLine = *values.directoryLine != 0;
            if (values.statusLine)
                lines.statusLine = *values.statusLine != 0;
            if (values.headerLine)
                lines.headerLine = *values.headerLine != 0;
        }
    spec.bars = stored.bars;
    spec.barsStored = stored.stored;
    if (stored.rightPanelFocused)
        spec.client.leftPanelActive = *stored.rightPanelFocused == 0;
    spec.client.memory = stored.memory;
    if (stored.viewTemplates)
    {
        spec.client.views = *stored.viewTemplates;
        spec.client.viewsStored = true;
    }
    spec.client.commandLine.focused = stored.commandLineFocused;
    spec.client.general = stored.generalPage;
    spec.client.commandLine.closeShell = stored.generalPage.closeShell;
    spec.client.commandLine.enableHistory = stored.enableCmdLineHistory;
    spec.client.history = {stored.saveHistory, stored.saveWorkDirs, stored.enableCmdLineHistory, stored.saveCmdLineHistory};
    spec.client.workingDirectories = stored.workingDirectories;
    spec.client.recycle = stored.recyclePage;
    spec.client.drives = stored.drivesPage;
    spec.client.runPolicies = stored.runPolicies;
    spec.client.confirmations = stored.confirmations;
    spec.client.archivers = stored.archivers;
    spec.client.confirmations.closeFind = stored.memory.find.confirmCloseFind;
    spec.client.confirmations.stopFind = stored.memory.find.confirmStopFind;
    spec.client.confirmations.alwaysOnTop = stored.confirmAlwaysOnTop;
    spec.client.quickRenameSelectAll = stored.generalPage.quickRenameSelectAll;
    spec.client.panels = stored.panelsPage;
    spec.configuration = stored.configuration;
    spec.alwaysOnTop = stored.alwaysOnTop;
    spec.skillLevel = stored.skillLevel;
    spec.client.thumbnailSize = stored.thumbnailSize;
    spec.confirmAlwaysOnTop = stored.confirmAlwaysOnTop;
    spec.mainWindowIconIndex = stored.mainWindowIconIndex;
    spec.mainWindow = stored.mainWindowPage;
    spec.appearance = stored.appearancePage;
    spec.dialogFont=stored.dialogFont;
    spec.colors = stored.colorsPage;
    spec.changeDrive = stored.changeDrivePage;
    QtViewerConfiguration() = stored.viewer;
    QtViewerAssociations() = stored.associations;
    QtArchiveAssociations() = stored.archiveAssociations;
    QtCustomPackers() = stored.customPackers;
    QtCustomUnpackers() = stored.customUnpackers;
    spec.hotPathAutoConfig = stored.hotPathAutoConfig;
    spec.plugins = stored.plugins;
    spec.client.minBeepWhenDone = stored.generalPage.minBeepWhenDone;
    if (stored.userMenu && spec.userMenuBar.userMenu.empty() && spec.userMenuBar.userMenuItems.empty())
        spec.userMenuBar.userMenuItems = *stored.userMenu;
    for (int index = 0; index < HotPathsCount; index++)
    {
        const SalHotPathValue& value = stored.hotPaths[static_cast<size_t>(index)];
        std::wstring folder;
        if (!value.present || value.name.empty() || value.path.empty() || !ExpandHotPathExpressionHere(value.path, folder))
            continue;
        auto existing = std::find_if(spec.dropDowns.hotPaths.begin(), spec.dropDowns.hotPaths.end(),
                                     [index](const QtDropDownSpec::HotPath& h) { return h.index == index; });
        QtDropDownSpec::HotPath entry;
        entry.index = index;
        entry.name = value.name;
        entry.path = folder;
        entry.visible = value.visible != FALSE;
        if (existing != spec.dropDowns.hotPaths.end())
            *existing = entry;
        else
            spec.dropDowns.hotPaths.push_back(entry);
        spec.hotPathsStored = true;
    }
}

QtMainSettings CollectMainSettings(const QtMainSettings& stored, const QtMainFrame& frame)
{
    QtMainClient* client = frame.MainClient();
    QtMainSettings out = stored;
    if (client == nullptr)
        return out;
    out.showTabs = client->ShowTabs();
    out.tabPreferences = client->TabPreferences();
    out.commandShell = client->CommandShellDefault();
    out.shellShortcuts = client->ShellShortcuts();
    out.actionBindings = frame.AppliedBindings();
    for (int panel = 0; panel < 2; panel++)
    {
        SalPanelConfigValues values;
        if (stored.panels[panel])
            values = *stored.panels[panel];
        const PanelLines lines = client->PanelLinesOf(panel);
        values.headerLine = lines.headerLine ? 1 : 0;
        values.directoryLine = lines.directoryLine ? 1 : 0;
        values.statusLine = lines.statusLine ? 1 : 0;
        const QtPanelItemsBox* box = (panel == 0 ? client->LeftPanel() : client->RightPanel())->ItemsBox();
        values.path = client->PanelFolder(panel);
        out.tabSessions[panel] = client->TabSession(panel);
        values.viewTemplate = static_cast<DWORD>(box->ViewTemplate());
        values.sortType = static_cast<DWORD>(box->Sort().type);
        values.reverseSort = box->Sort().reverse ? 1 : 0;
        const PaneFilterSetting& filter = client->PanelFilter(panel);
        values.filterEnabled = filter.enabled ? 1 : 0;
        values.filter = filter.masks;
        const auto& session = out.tabSessions[panel];
        if (!session.preserveStored && session.active < session.records.size())
        {
            const auto& tab = session.records[session.active];
            values.path = tabs::FullLocation(tab, PathSeparator(NativePathFlavor()));
            values.viewTemplate = tab.ViewTemplate;
            values.sortType = tab.SortType;
            values.reverseSort = tab.ReverseSort;
            values.filterEnabled = tab.FilterEnabled;
            values.filter = tab.Filter;
        }
        if (!values.path.empty())
            out.panels[panel] = values;
    }
    SalWindowConfigValues window;
    const QtMainFrameRect normal = frame.NormalWindowRect();
    window.normal = {normal.left, normal.top, normal.right, normal.bottom};
    window.show = frame.isMaximized() ? 3   : 1  ;
    out.window = window;
    out.rightPanelFocused = client->SavedActivePanel();
    out.memory = client->Memory();
    out.commandLineFocused = client->EditMode();
    out.bars = frame.Bars();
    out.toolBars = frame.ToolBars();
    out.alwaysOnTop = frame.AlwaysOnTop();
    out.skillLevel = frame.SkillLevel();
    out.thumbnailSize = client->LeftPanel()->ItemsBox()->ThumbnailSize();
    out.language = frame.Language();
    out.languageLoaded = frame.LanguageLoaded();
    if (frame.UserMenuEdited())
    {
        out.userMenu = frame.UserMenuItems();
        out.userMenuEdited = true;
    }
    out.panelsPage = client->ConfigPanels();
    out.generalPage = client->ConfigGeneral();
    const ConfigHistoryValues& history = client->ConfigHistory();
    out.saveHistory = history.saveHistory;
    out.saveWorkDirs = history.saveWorkDirs;
    out.enableCmdLineHistory = history.enableCmdLineHistory;
    out.saveCmdLineHistory = history.saveCmdLineHistory;
    out.workingDirectories = client->WorkingDirectoriesOldestFirst();
    out.recyclePage = client->ConfigRecycle();
    out.drivesPage = client->ConfigDrives();
    out.confirmations = client->ConfigConfirmations();
    out.mainWindowPage = frame.MainWindowSettings();
    out.appearancePage = frame.AppearanceSettings();
    out.dialogFont=frame.ConfigurationFont();
    out.mainWindowIconIndex = frame.MainWindowIconIndex();
    out.appearancePage.thumbnailSize = out.thumbnailSize;
    out.colorsPage = frame.ColorsSettings();
    out.changeDrivePage = frame.ChangeDriveSettings();
    out.viewer = QtViewerConfiguration();
    out.associations = QtViewerAssociations();
    out.archiveAssociations = QtArchiveAssociations();
    out.customPackers = QtCustomPackers();
    out.customUnpackers = QtCustomUnpackers();
    out.archivers = client->Archivers();
    out.viewTemplates = client->Views();
    out.hotPathAutoConfig = frame.HotPathAutoConfig();
    out.plugins = frame.PluginsNow();
    out.configuration = frame.Configuration();
    out.confirmAlwaysOnTop = frame.ConfirmAlwaysOnTop();
    for (int index = 0; index < HotPathsCount; index++)
    {
        SalHotPathValue& value = out.hotPaths[static_cast<size_t>(index)];
        const HotPathState::Entry* held = frame.HotPaths().Get(index);
        std::wstring loaded;
        const bool expanded = value.present && !value.name.empty() && !value.path.empty() &&
                              ExpandHotPathExpressionHere(value.path, loaded);
        if (expanded && held->name == value.name && held->path == loaded && held->visible == (value.visible != FALSE) &&
            (held->expression.empty() || held->expression == value.path))
            continue;
        if (!expanded && value.present && held->name.empty() && held->path.empty())
            continue;
        value.present = true;
        value.name = held->name;
        value.path = !held->expression.empty() ? held->expression
                     : held->path.empty()      ? std::wstring()
                                               : HotPathLiteralExpression(held->path);
        value.visible = held->visible ? TRUE : FALSE;
    }
    return out;
}

RegistryResult SaveMainSettings(QtSettings& settings, const QtMainSettings& stored, const QtMainFrame& frame)
{
    const QtMainClient* client = frame.MainClient();
    if (client == nullptr)
        return RegistryResult::Error(ERROR_INVALID_HANDLE);
    if (auto* host = client->PluginHost())
    {
        const auto result = host->SaveConfigurations();
        if (!result.success)
            return result;
    }
    return settings.Save(CollectMainSettings(stored, frame), client->SplitPosition(), client->BeforeZoomSplitPosition());
}

plugins::ConfigurationStore QtSettings::PluginStore() const
{
    return StoreAt(L"Plugins Configuration");
}

plugins::ConfigurationStore QtSettings::StoreAt(const wchar_t* key) const
{
    return [store = store_, path = root_ + L"\\" + key]([[maybe_unused]] bool write, const plugins::ConfigurationOperation& operation)
    {
        const auto run = [&](IRegistry& registry)
        { return operation(registry, path); };
#ifdef _WIN32
        ProfileWriteLease lease;
        return lease.Status().success ? run(*store) : lease.Status();
#else
        return write ? EditPosixRegistrySnapshot(*store, run) : InspectPosixRegistry(*store, run);
#endif
    };
}

bool SaveOnExit(const QtMainSettings& stored, const QtMainFrame& frame)
{
    const QtMainClient* client = frame.MainClient();
    return client != nullptr ? client->ConfigGeneral().autoSave : stored.generalPage.autoSave;
}

std::unique_ptr<QtSettings> QtSettings::Open(const std::string& option, const std::wstring& profile)
{
    if (option == "none")
        return nullptr;
    std::string file = option;
#ifndef _WIN32
    std::error_code error;
    auto path = std::filesystem::absolute(file.empty() ? SalDefaultRegistryStorePath() : file, error);
    if (!error) path = std::filesystem::weakly_canonical(path, error);
    if (error) { qCritical("Cannot resolve settings store: %s", error.message().c_str()); return nullptr; }
    file = path.string();
#endif
    std::shared_ptr<IRegistry> store = QtPlatformSettingsStore(file);
    if (store == nullptr)
        return nullptr;
    auto settings = std::unique_ptr<QtSettings>(new QtSettings());
    settings->store_ = std::move(store);
    settings->root_ = profile.empty() ? std::wstring(SAL_REG_ROOT_SALLY_CURRENT_W)
                                      : sally::profile::ProfileRegistryRoot(SAL_REG_ROOT_SALLY_CURRENT_W, profile);
#if !defined(_WIN32)
    settings->storeFile_ = QString::fromStdString(file).toStdWString();
#endif
    return settings;
}

std::wstring QtSettings::StoredLanguage()
{
    IRegistry& registry = *store_;
    HKEY root = NULL;
    if (!registry.OpenKeyReadWrite(HKEY_CURRENT_USER, root_.c_str(), root).success)
        return std::wstring();
    std::wstring language;
    if (SalReadConfigVersion(registry, root) >= 59)
        if (HKEY configuration = SalOpenConfiguration(registry, root, false))
        {
            if (!registry.GetString(configuration, L"Language", language).success)
                language.clear();
            registry.CloseKey(configuration);
        }
    registry.CloseKey(root);
    return language;
}

RegistryResult QtSettings::StartProfile(const std::wstring& requested, bool specified)
{
    auto profiles = std::make_unique<QtProfileCatalog>(*store_, storeFile_);
    auto result = profiles->Start(requested, specified);
    if (result.success)
    {
        root_ = profile::Store(*store_, SAL_REG_ROOT_SALLY_CURRENT_W).Root(profiles->Active());
        profiles_ = std::move(profiles);
    }
    return result;
}

QtMainSettings QtSettings::Load()
{
    QtMainSettings settings;
    persistedFindRevision_ = 0;
    persistedExecutables_ = settings.archivers.executables;
    IRegistry& registry = *store_;
    settings.runPolicies = LoadRunPolicies(registry, SAL_REG_KEY_POLICIES_EXPLORER_CURRENT_USER_W,
                                           SAL_REG_KEY_POLICIES_EXPLORER_RESTRICT_RUN_CURRENT_USER_W,
                                           SAL_REG_KEY_POLICIES_EXPLORER_DISALLOW_RUN_CURRENT_USER_W);
    HKEY root = NULL;
    const auto openedRoot = registry.OpenKeyReadWrite(HKEY_CURRENT_USER, root_.c_str(), root);
    if (!openedRoot.success)
    {
        settings.bindingsReadable = openedRoot.notFound();
        settings.memory.find.presetsReadable = openedRoot.notFound();
        return settings;
    }
    const auto versionStatus = SalReadConfigVersion(registry, root, settings.version);
    settings.stored = true;
    HKEY bindingKey = nullptr;
    const auto openedBindings = registry.OpenKeyRead(root, SalConfigConfigurationKey, bindingKey);
    if (openedBindings.success)
    {
        settings.bindingsReadable = commands::LoadSettings(registry, bindingKey, settings.actionBindings).success;
        auto& findState = settings.memory.find;
        const auto read = versionStatus.success ? find::ReadPresets(registry, bindingKey, settings.version, findState.presets)
                                                : versionStatus;
        findState.presetsReadable = read.success;
        if (!read.success)
            qWarning("Cannot load saved searches: %ld", static_cast<long>(read.errorCode));
        else if (settings.version <= 13 && !findState.presets.empty())
            ++findState.revision;
        registry.CloseKey(bindingKey);
    }
    else
    {
        settings.bindingsReadable = openedBindings.notFound();
        settings.memory.find.presetsReadable = openedBindings.notFound() && versionStatus.success;
    }
    if (settings.bindingsReadable) persistedBindings_ = settings.actionBindings;
    if (settings.bindingsReadable)
        commands::MigrateLegacyTabPreset(*commands::MakeCoreCatalog(),
                                         SalReadConfigurationDWord(registry, root, L"Total Commander Tab Keys").value_or(0) != 0,
                                         settings.actionBindings);
    SalReadMainBars(registry, root, settings.bars);
    settings.plugins = sally::plugins::SalReadPluginsConfig(registry, root);
    std::wstring generations[2];
    for (int panel = 0; panel < 2; panel++)
    {
        SalPanelConfigValues values;
        if (SalReadPanelConfig(registry, root, panel == 0 ? SalConfigLeftPanelKey : SalConfigRightPanelKey, settings.version,
                               values))
            settings.panels[panel] = values;
        settings.tabSessions[panel] = LoadTabSession(registry, root, panel == 0 ? SalConfigLeftPanelKey : SalConfigRightPanelKey,
                                                    generations[panel]);
    }
    if (!settings.tabSessions[0].preserveStored && !settings.tabSessions[1].preserveStored)
    {
        tabs::PanelTabSet sets[2];
        for (int i = 0; i < 2; ++i)
            sets[i].Replace(settings.tabSessions[i].records, settings.tabSessions[i].active);
        tabs::PanelTabPairs pairs(sets[0], sets[1]);
        const bool ok = pairs.ValidateRestoredPairs(!generations[0].empty() && generations[0] == generations[1]) == tabs::PairResult::Ok;
        for (int i = 0; i < 2; ++i)
        {
            auto& session = settings.tabSessions[i];
            if (ok && !session.records.empty())
                session.records = sets[i].Records();
            session.preserveStored = !ok;
        }
    }
    if (settings.tabSessions[0].preserveStored || settings.tabSessions[1].preserveStored)
    {
        settings.tabSessions[0].preserveStored = settings.tabSessions[1].preserveStored = true;
        qWarning("Preserving both tab sets: an unreadable or unsupported endpoint is present.");
    }
    SalWindowConfigValues window;
    if (SalReadWindowConfig(registry, root, window))
        settings.window = window;
    settings.rightPanelFocused = SalReadConfigurationDWord(registry, root, SalConfigRightPanelFocused);
    if (const std::optional<DWORD> save = SalReadConfigurationDWord(registry, root, SalConfigSaveHistory))
        settings.saveHistory = *save != 0;
    auto flag = [&](const wchar_t* name, bool& value) {
        if (const std::optional<DWORD> read = SalReadConfigurationDWord(registry, root, name))
            value = *read != 0;
    };
    auto number = [&](const wchar_t* name, int& value) {
        if (const std::optional<DWORD> read = SalReadConfigurationDWord(registry, root, name))
            value = static_cast<int>(*read);
    };
    flag(L"Command Line Focused", settings.commandLineFocused);
    flag(L"Show Tab Bar", settings.showTabs);
    flag(L"Open Tabs At End", settings.tabPreferences.openAtEnd);
    flag(L"Tree Files Show Folders", settings.tabPreferences.showFoldersInCompanion);
    flag(L"Tree Select New Folder", settings.tabPreferences.selectNewFolder);
    number(L"Destination Policy", settings.tabPreferences.destinationPolicy);
    settings.tabPreferences.typingFollow = SalReadConfigurationDWord(registry, root, L"Tree Typing Follow").value_or(0) == 1 ? 1u : 0u;
    flag(L"Enable CmdLine History", settings.enableCmdLineHistory);
    flag(L"Save CmdLine History", settings.saveCmdLineHistory);
    flag(L"Save Working Dirs", settings.saveWorkDirs);
    if (HKEY configurationKey = SalOpenConfiguration(registry, root, false))
    {
        registry.GetString(configurationKey, L"Fixed Destination Folder", settings.tabPreferences.fixedFolder);
        settings.commandShell = Sally::ShellProfiles::LoadDefaultTarget(&registry, configurationKey);
        settings.shellShortcuts = Sally::ShellProfiles::LoadShortcuts(&registry, configurationKey);
        sally::config::ReadRecycleSettings(registry, configurationKey, settings.recyclePage);
        sally::config::ReadDrivesSettings(registry, root, configurationKey, settings.version,
                                          NativePathFlavor() == PathFlavor::Windows,
                                          QtPlatformDocuments, settings.drivesPage);
        sally::config::ReadGeneralSettings(registry, configurationKey, settings.generalPage);
        sally::config::ReadPanelsSettings(registry, configurationKey, settings.panelsPage);
        sally::config::ReadChangeDriveSettings(registry, configurationKey, settings.changeDrivePage);
        sally::config::ReadMainWindowSettings(registry, configurationKey, settings.mainWindowPage);
        sally::config::ReadAppearanceSettings(registry, configurationKey, settings.appearancePage);
        settings.dialogFont=configuration::ReadFontSetting(registry,configurationKey);
        registry.CloseKey(configurationKey);
    }
    else
    {
        sally::config::ReadDrivesSettings(registry, root, nullptr, settings.version,
                                          NativePathFlavor() == PathFlavor::Windows,
                                          QtPlatformDocuments, settings.drivesPage);
    }
    if (const auto page = SalReadConfigurationDWord(registry, root, L"Last Focused Page V2"))
        settings.configuration.lastPage = *page < 28 ? static_cast<int>(*page) : 0;
    else
    {
        number(L"Last Focused Page", settings.configuration.lastPage);
        if (settings.configuration.lastPage >= 2 && settings.configuration.lastPage < 27) ++settings.configuration.lastPage;
        if (settings.configuration.lastPage < 0 || settings.configuration.lastPage >= 28) settings.configuration.lastPage = 0;
    }
    number(L"Configuration Height", settings.configuration.height);
    flag(L"Viewers And Editors Expanded", settings.configuration.viewersExpanded);
    flag(L"Packers And Unpackers Expanded", settings.configuration.packersExpanded);
    flag(L"Always On Top", settings.alwaysOnTop);
    number(L"Skill Level", settings.skillLevel);
    number(L"Thumbnail Size", settings.thumbnailSize);
    flag(ConfigHotPathAutoConfigName, settings.hotPathAutoConfig);
    number(L"Main window icon index", settings.mainWindowIconIndex);
    if (settings.mainWindowIconIndex < 0 || settings.mainWindowIconIndex > 5)
        settings.mainWindowIconIndex = 0;
    HKEY views = NULL;
    if (registry.OpenKeyReadWrite(root, ViewTemplatesKey, views).success)
    {
        ViewTemplates read;
        ReadViewTemplates(registry, views, settings.version, read);
        settings.viewTemplates = read;
        registry.CloseKey(views);
    }
    {
        HKEY key = NULL;
        if (registry.OpenKeyReadWrite(root, L"Viewer", key).success)
        {
            sally::viewer::SalReadViewerConfig(registry, key, settings.viewer);
            registry.CloseKey(key);
        }
        if (registry.OpenKeyReadWrite(root, L"Colors", key).success)
        {
            sally::viewer::SalReadViewerColors(registry, key, settings.viewer);
            if (auto scheme = sally::colors::ReadScheme(registry, key))
                settings.colorsPage.scheme = *scheme <= 3 ? *scheme : 4;
            sally::colors::ReadSchemeColors(registry, key, settings.colorsPage.user.data());
            if (auto rules = sally::colors::ReadHighlightRules(registry, key))
                settings.colorsPage.rules = std::move(*rules);
            registry.CloseKey(key);
        }
        if (registry.OpenKeyReadWrite(root, L"Custom Colors", key).success)
        {
            sally::colors::ReadCustomColors(registry, key, settings.colorsPage.custom.data());
            registry.CloseKey(key);
        }
        if (HKEY configurationKey = SalOpenConfiguration(registry, root, false))
        {
            DWORD copyFind = 0;
            if (registry.GetDWord(configurationKey, L"Copy Find Text", copyFind).success)
                settings.viewer.copyFindText = copyFind != 0;
            registry.CloseKey(configurationKey);
        }
        if (auto viewers = sally::viewer::SalReadViewers(registry, root, L"Viewers"))
            settings.associations.viewers = *viewers;
        if (auto viewers = sally::viewer::SalReadViewers(registry, root, L"Alternative Viewers"))
            settings.associations.altViewers = *viewers;
        if (auto editors = sally::viewer::SalReadEditors(registry, root))
            settings.associations.editors = *editors;
    }
    settings.archiveAssociations = sally::archives::SalReadArchiveAssociations(registry, root);
    if (settings.archiveAssociations)
        sally::archives::UpgradeArchiveAssociations(*settings.archiveAssociations, static_cast<int>(settings.version));
    {
        const auto lowerCase = [](std::wstring& ext) { ext = QString::fromStdWString(ext).toLower().toStdWString(); };
        settings.customPackers = sally::packers::SalReadCustomPackers(registry, root, settings.version, lowerCase);
        settings.customUnpackers = sally::packers::SalReadCustomUnpackers(registry, root, settings.version, lowerCase);
    }
    HKEY userMenu = NULL;
    if (registry.OpenKeyReadWrite(root, SalConfigUserMenuKey, userMenu).success)
    {
        settings.userMenu = SalReadUserMenu(registry, userMenu, settings.version);
        registry.CloseKey(userMenu);
    }
    settings.bars.userMenuBar = sally::config::versions::UserMenuToolBarVisible(
        settings.version, settings.bars.userMenuBar, settings.userMenu ? static_cast<int>(settings.userMenu->size()) : 0);
    HKEY hotPaths = NULL;
    if (registry.OpenKeyReadWrite(root, SalConfigHotPathsKey, hotPaths).success)
    {
        SalReadHotPaths(registry, hotPaths, settings.version, settings.hotPaths);
        registry.CloseKey(hotPaths);
    }
    HKEY passwordKey = NULL;
    if (registry.OpenKeyRead(root, L"Password Manager", passwordKey).success)
    {
        const auto read = [](const RegistryResult& result) {
            using sally::passwords::StoredValue;
            return result.success ? StoredValue::Read : result.notFound() ? StoredValue::Absent : StoredValue::Unreadable;
        };
        DWORD use = 0;
        std::vector<std::uint8_t> verifier;
        const auto flag = read(registry.GetDWord(passwordKey, L"Use Master Password", use));
        const auto stored = read(registry.GetBinary(passwordKey, L"Master Password Verifier", verifier));
        sally::passwords::LoadStored(QtPasswordManager(), flag, use, stored, std::move(verifier));
        registry.CloseKey(passwordKey);
    }
    OpenCredentials(StoreAt(L"Password Manager"));
    if (HKEY configuration = SalOpenConfiguration(registry, root, false))
    {
        QtClientMemory& memory = settings.memory;
        memory.selectHistory = SalReadHistoryList(registry, configuration, L"Select History W", HistorySize);
        memory.copyHistory = SalReadHistoryList(registry, configuration, L"Copy History W", HistorySize);
        memory.createDirHistory = SalReadHistoryList(registry, configuration, L"Create Directory History W", HistorySize);
        memory.editNewHistory = SalReadHistoryList(registry, configuration, L"Edit New History W", HistorySize);
        {
            DWORD use = 0;
            if (registry.GetDWord(configuration, L"Edit New File Use Default", use).success)
                memory.useEditNewDefault = use != 0;
            std::wstring text;
            if (registry.GetString(configuration, L"Edit New File Default", text).success)
                memory.editNewDefault = text;
        }
        memory.quickRenameHistory = SalReadHistoryList(registry, configuration, L"Quick Rename History W", HistorySize);
        memory.filterHistory = SalReadHistoryList(registry, configuration, L"Filter History W", PaneFilterHistorySize);
        memory.changeDirHistory = SalReadHistoryList(registry, configuration, L"ChangeDir History W", ChangeDirHistorySize);
        memory.commandHistory = SalReadHistoryList(registry, configuration, L"Command History W", CommandLineHistorySize);
        memory.find.namedHistory = SalReadHistoryList(registry, configuration, L"Named History W", FindHistorySize);
        memory.find.lookInHistory = SalReadHistoryList(registry, configuration, L"Look In History W", FindHistorySize);
        memory.find.grepHistory = SalReadHistoryList(registry, configuration, L"Grep History W", FindHistorySize);
        if (sally::config::ReadFindIgnoreSettings(registry, configuration, memory.find.ignore))
            memory.find.ignoreKept = true;
        DWORD value = 0;
        if (registry.GetDWord(configuration, L"Find Files Type Filter", value).success)
            memory.find.fileTypeMode = value <= 2 ? static_cast<int>(value) : 0;
        if (registry.GetDWord(configuration, L"Search File Content", value).success)
            memory.find.searchFileContent = value != 0;
        sally::config::ReadCompareDirsSettings(registry, configuration, memory.compareDirs);
        memory.convertHistory = SalReadHistoryList(registry, configuration, L"Convert History W", 15);
        memory.convertHistory.erase(std::remove(memory.convertHistory.begin(), memory.convertHistory.end(), std::wstring()),
                                    memory.convertHistory.end());
        sally::config::ReadMakeFileListSettings(registry, configuration, memory.fileList);
        HKEY workDirs = NULL;
        if (registry.OpenKeyReadWrite(configuration, L"Working Directories", workDirs).success)
        {
            std::vector<sally::path::history::Entry> entries;
            sally::path::history::ReadEntries(&registry, workDirs, entries);
            for (const sally::path::history::Entry& entry : entries)
                if (entry.kind == sally::path::history::EntryKind::Disk)
                    settings.workingDirectories.push_back(entry.nameW);
            registry.CloseKey(workDirs);
        }
        sally::config::ReadConfirmationsSettings(registry, configuration, settings.confirmations);
        memory.find.confirmCloseFind = settings.confirmations.closeFind;
        memory.find.confirmStopFind = settings.confirmations.stopFind;
        DWORD findErrors = 0, findFullRow = 0;
        registry.GetDWord(configuration, L"Show Errors In Find Files", findErrors);
        registry.GetDWord(configuration, L"Show Full Row In Find Files", findFullRow);
        memory.find.showErrors = sally::config::versions::ShowGrepErrors(settings.version, findErrors != 0);
        memory.find.fullRowSelect = findFullRow != 0;
        settings.confirmAlwaysOnTop = settings.confirmations.alwaysOnTop;
        HKEY legacyPackers = NULL;
        if (registry.OpenKeyRead(configuration, sally::packers::CustomPackersKey, legacyPackers).success)
        {
            if (registry.GetDWord(legacyPackers, sally::packers::UseAnotherPanelValue, value).success)
                settings.archivers.anotherPanelForPack = value != 0;
            registry.CloseKey(legacyPackers);
        }
        if (registry.OpenKeyRead(configuration, sally::packers::CustomUnpackersKey, legacyPackers).success)
        {
            if (registry.GetDWord(legacyPackers, sally::packers::UseAnotherPanelValue, value).success)
                settings.archivers.anotherPanelForUnpack = value != 0;
            if (registry.GetDWord(legacyPackers, sally::packers::UseSubdirNameByArchiveValue, value).success)
                settings.archivers.subdirByArchive = value != 0;
            registry.CloseKey(legacyPackers);
        }
        SalReadToolBars(registry, configuration, settings.version, settings.toolBars);
        HKEY options = NULL;
        if (registry.OpenKeyReadWrite(configuration, SalConfigCopyMoveOptionsKey, options).success)
        {
            memory.copyMoveDefaults = SalReadCopyMoveDefaults(registry, options);
            registry.CloseKey(options);
        }
        registry.CloseKey(configuration);
    }
    {
        HKEY packAndUnpack = NULL, packers = NULL;
        DWORD value = 0;
        if (registry.OpenKeyRead(root, sally::packers::PackAndUnpackKey, packAndUnpack).success)
        {
            if (registry.OpenKeyRead(packAndUnpack, sally::packers::CustomPackersKey, packers).success)
            {
                if (registry.GetDWord(packers, sally::packers::UseAnotherPanelValue, value).success)
                    settings.archivers.anotherPanelForPack = value != 0;
                registry.CloseKey(packers);
            }
            if (registry.OpenKeyRead(packAndUnpack, sally::packers::CustomUnpackersKey, packers).success)
            {
                if (registry.GetDWord(packers, sally::packers::UseAnotherPanelValue, value).success)
                    settings.archivers.anotherPanelForUnpack = value != 0;
                if (registry.GetDWord(packers, sally::packers::UseSubdirNameByArchiveValue, value).success)
                    settings.archivers.subdirByArchive = value != 0;
                registry.CloseKey(packers);
            }
            registry.CloseKey(packAndUnpack);
        }
        settings.archivers.executables = sally::packers::SalReadArchiverExecutables(registry, root);
        persistedExecutables_ = settings.archivers.executables;
    }
    settings.memory.defaultDirectories = sally::config::ReadDefaultDirectoriesSettings(registry, root);
    HKEY findWindow = NULL;
    if (registry.OpenKeyReadWrite(root, L"Find Dialog Window", findWindow).success)
    {
        QtFindKept& find = settings.memory.find;
        DWORD left = 0, right = 0, top = 0, bottom = 0, show = 1, width = static_cast<DWORD>(-1);
        find.placed = registry.GetDWord(findWindow, L"Left", left).success && registry.GetDWord(findWindow, L"Right", right).success &&
                      registry.GetDWord(findWindow, L"Top", top).success && registry.GetDWord(findWindow, L"Bottom", bottom).success;
        registry.GetDWord(findWindow, L"Show", show);
        registry.GetDWord(findWindow, L"Name Width", width);
        find.left = static_cast<int>(left);
        find.right = static_cast<int>(right);
        find.top = static_cast<int>(top);
        find.bottom = static_cast<int>(bottom);
        find.show = show;
        find.nameWidth = static_cast<int>(width);
        registry.CloseKey(findWindow);
    }
    registry.CloseKey(root);
    return settings;
}

RegistryResult QtSettings::Save(const QtMainSettings& settings, double split, double beforeZoomSplit)
{
    credentialsCurrent_ = QtCredentials() == nullptr || QtCredentials()->Check().success;
#ifdef _WIN32
    ProfileWriteLease lease;
    if(!lease.Status().success) return lease.Status();
#endif
    const auto write = [&](IRegistry& destination) {
        return WriteMainSnapshot(destination, settings, split, beforeZoomSplit);
    };
#ifdef _WIN32
    auto status = write(*store_);
#else
    auto status = UpdatePosixRegistry(*store_, write);
#endif
    if (status.success)
        persistedExecutables_ = settings.archivers.executables;
    if (status.success && settings.memory.find.presetsReadable)
        persistedFindRevision_ = settings.memory.find.revision;
    if (status.success && settings.bindingsReadable && !(settings.actionBindings == persistedBindings_))
        status = WriteBindings(settings.actionBindings);
    if (status.success && profiles_)
        status = profiles_->SaveChoice();
    if (!status.success) qWarning("Configuration write failed: %ld", static_cast<long>(status.errorCode));
    return status;
}

RegistryResult QtSettings::WriteMainSnapshot(IRegistry& destination, const QtMainSettings& settings, double split, double beforeZoomSplit)
{
    configuration::CheckedRegistryWriter registry(destination);
    HKEY root = NULL;
    if (!registry.CreateKey(HKEY_CURRENT_USER, root_.c_str(), root).success)
        return registry.Result();
    const bool savePresets = settings.memory.find.presetsReadable && settings.memory.find.revision != persistedFindRevision_;
    if (!registry.KeyExists(root, SalConfigVersionKey) && settings.memory.find.presetsReadable && !savePresets)
        SalWriteConfigVersion(registry, root, SalCurrentConfigVersion);
    if (settings.window)
        SalWriteWindowConfig(registry, root, *settings.window, split, beforeZoomSplit);
    for (int panel = 0; panel < 2; panel++)
        if (settings.panels[panel])
            SalWritePanelConfig(registry, root, panel == 0 ? SalConfigLeftPanelKey : SalConfigRightPanelKey,
                                *settings.panels[panel]);
    if (settings.rightPanelFocused)
        SalWriteConfigurationDWord(registry, root, SalConfigRightPanelFocused, *settings.rightPanelFocused);
    const auto generation = QUuid::createUuid().toString(QUuid::WithoutBraces).toStdWString();
    for (int panel = 0; panel < 2; ++panel)
        if (settings.panels[panel] && !SaveTabSession(registry, root, panel == 0 ? SalConfigLeftPanelKey : SalConfigRightPanelKey,
                                                      settings.tabSessions[panel], generation))
            qWarning("Could not save tabs for panel %d", panel);
    SalWriteConfigurationDWord(registry, root, L"Show Tab Bar", settings.showTabs ? 1 : 0);
    SalWriteMainBars(registry, root, settings.bars);
    if (QtPluginHost::Available())
        sally::plugins::SalWritePluginsConfig(registry, root, settings.plugins);
    SalWriteConfigurationDWord(registry, root, L"Command Line Focused", settings.commandLineFocused ? 1 : 0);
    SalWriteConfigurationDWord(registry, root, L"Always On Top", settings.alwaysOnTop ? 1 : 0);
    SalWriteConfigurationDWord(registry, root, L"Skill Level", static_cast<DWORD>(settings.skillLevel));
    SalWriteConfigurationDWord(registry, root, L"Thumbnail Size", static_cast<DWORD>(settings.thumbnailSize));
    if (!settings.language.empty())
    {
        if (HKEY configuration = SalOpenConfiguration(registry, root, true))
        {
            registry.SetString(configuration, L"Language", settings.language.c_str());
            registry.CloseKey(configuration);
        }
        SalWriteConfigurationDWord(registry, root, L"Language Changed",
                                   SalSameLanguage(settings.language, settings.languageLoaded) ? 0u : 1u);
    }
    if (settings.userMenuEdited && settings.userMenu)
    {
        HKEY userMenu = NULL;
        if (registry.CreateKey(root, SalConfigUserMenuKey, userMenu).success)
        {
            SalWriteUserMenu(registry, userMenu, *settings.userMenu);
            registry.CloseKey(userMenu);
        }
    }
    {
        const std::pair<const wchar_t*, DWORD> values[] = {
            {L"Save History", settings.saveHistory ? 1u : 0u},
            {ConfigHotPathAutoConfigName, settings.hotPathAutoConfig ? 1u : 0u},
            {L"Save Working Dirs", settings.saveWorkDirs ? 1u : 0u},
            {L"Enable CmdLine History", settings.enableCmdLineHistory ? 1u : 0u},
            {L"Save CmdLine History", settings.saveCmdLineHistory ? 1u : 0u},
            {L"Last Focused Page V2", static_cast<DWORD>(settings.configuration.lastPage)},
            {L"Open Tabs At End", settings.tabPreferences.openAtEnd ? 1u : 0u},
            {L"Tree Files Show Folders", settings.tabPreferences.showFoldersInCompanion ? 1u : 0u},
            {L"Tree Select New Folder", settings.tabPreferences.selectNewFolder ? 1u : 0u},
            {L"Tree Typing Follow", settings.tabPreferences.typingFollow},
            {L"Destination Policy", static_cast<DWORD>(settings.tabPreferences.destinationPolicy)},
            {L"Configuration Height", static_cast<DWORD>(settings.configuration.height)},
            {L"Viewers And Editors Expanded", settings.configuration.viewersExpanded ? 1u : 0u},
            {L"Packers And Unpackers Expanded", settings.configuration.packersExpanded ? 1u : 0u},
        };
        for (const auto& [name, value] : values)
            SalWriteConfigurationDWord(registry, root, name, value);
        if (HKEY config = SalOpenConfiguration(registry, root, true))
        {
            registry.SetString(config, L"Fixed Destination Folder", settings.tabPreferences.fixedFolder.c_str());
            Sally::ShellProfiles::SaveDefaultTarget(&registry, config, settings.commandShell);
            Sally::ShellProfiles::SaveShortcuts(&registry, config, settings.shellShortcuts);
            registry.CloseKey(config);
        }
    }
    {
        HKEY key = NULL;
        if (registry.CreateKey(root, L"Viewer", key).success)
        {
            sally::viewer::SalWriteViewerConfig(registry, key, settings.viewer);
            registry.CloseKey(key);
        }
        if (registry.CreateKey(root, L"Colors", key).success)
        {
            sally::viewer::SalWriteViewerColors(registry, key, settings.viewer);
            sally::colors::WriteScheme(registry, key, static_cast<sally::colors::Scheme>(settings.colorsPage.scheme),
                                       settings.colorsPage.user.data());
            sally::colors::WriteHighlightRules(registry, key, settings.colorsPage.rules);
            registry.CloseKey(key);
        }
        if (registry.CreateKey(root, L"Custom Colors", key).success)
        {
            sally::colors::WriteCustomColors(registry, key, settings.colorsPage.custom.data());
            registry.CloseKey(key);
        }
        SalWriteConfigurationDWord(registry, root, L"Copy Find Text", settings.viewer.copyFindText ? 1 : 0);
        sally::viewer::SalWriteViewers(registry, root, L"Viewers", settings.associations.viewers);
        sally::viewer::SalWriteViewers(registry, root, L"Alternative Viewers", settings.associations.altViewers);
        sally::viewer::SalWriteEditors(registry, root, settings.associations.editors);
    }
    if (settings.archiveAssociations)
        sally::archives::SalWriteArchiveAssociations(registry, root, *settings.archiveAssociations);
    if (settings.customPackers)
        sally::packers::SalWriteCustomPackers(registry, root, *settings.customPackers);
    if (settings.customUnpackers)
        sally::packers::SalWriteCustomUnpackers(registry, root, *settings.customUnpackers);
    if (registry.Result().success && settings.archivers.executables != persistedExecutables_)
    {
        const auto saved = packers::SalWriteArchiverExecutables(registry, root, persistedExecutables_, settings.archivers.executables);
        if (!saved.success)
        {
            registry.CloseKey(root);
            return saved;
        }
    }
    sally::packers::SalWritePackUnpackOptions(registry, root, settings.archivers.anotherPanelForPack,
                                              settings.archivers.anotherPanelForUnpack,
                                              settings.archivers.subdirByArchive);
    if (settings.viewTemplates)
    {
        HKEY views = NULL;
        if (registry.CreateKey(root, ViewTemplatesKey, views).success)
        {
            WriteViewTemplates(registry, views, *settings.viewTemplates);
            registry.CloseKey(views);
        }
    }
    HKEY hotPaths = NULL;
    if (registry.CreateKey(root, SalConfigHotPathsKey, hotPaths).success)
    {
        SalWriteHotPaths(registry, hotPaths, settings.hotPaths);
        registry.CloseKey(hotPaths);
    }
    sally::passwords::PasswordManagerStored stored = sally::passwords::StoredValues(QtPasswordManager());
    stored.keep = stored.keep || !credentialsCurrent_;
    HKEY passwordKey = NULL;
    if (!stored.keep && registry.CreateKey(root, L"Password Manager", passwordKey).success)
    {
        if (stored.use)
            registry.SetBinary(passwordKey, L"Master Password Verifier", stored.verifier.data(), stored.verifier.size());
        registry.SetDWord(passwordKey, L"Use Master Password", stored.use ? 1 : 0);
        if (!stored.use)
            registry.DeleteValue(passwordKey, L"Master Password Verifier");
        registry.CloseKey(passwordKey);
    }
    if (HKEY configuration = SalOpenConfiguration(registry, root, true))
    {
        sally::config::WriteGeneralSettings(registry, configuration, settings.generalPage);
        sally::config::WritePanelsSettings(registry, configuration, settings.panelsPage);
        sally::config::WriteAppearanceSettings(registry, configuration, settings.appearancePage);
        registry.SetDWord(configuration, L"Main window icon index", static_cast<DWORD>(settings.mainWindowIconIndex));
        registry.SetDWord(configuration,L"Use Custom Configuration Font",settings.dialogFont.custom?1:0);
        registry.SetString(configuration,L"Configuration Font W",sally::viewer::FormatViewerFont(settings.dialogFont.font).c_str());
        sally::config::WriteMainWindowSettings(registry, configuration, settings.mainWindowPage);
        sally::config::WriteChangeDriveSettings(registry, configuration, settings.changeDrivePage);
        sally::config::WriteRecycleSettings(registry, configuration, settings.recyclePage);
        sally::config::WriteDrivesSettings(registry, root, configuration, settings.drivesPage);

        const QtClientMemory& memory = settings.memory;
        const bool onlyClear = !settings.saveHistory;
        SalWriteHistoryList(registry, configuration, L"Select History W", memory.selectHistory, HistorySize, onlyClear);
        SalWriteHistoryList(registry, configuration, L"Copy History W", memory.copyHistory, HistorySize, onlyClear);
        SalWriteHistoryList(registry, configuration, L"Create Directory History W", memory.createDirHistory, HistorySize,
                            onlyClear);
        SalWriteHistoryList(registry, configuration, L"Edit New History W", memory.editNewHistory, HistorySize, onlyClear);
        registry.SetDWord(configuration, L"Edit New File Use Default", memory.useEditNewDefault ? 1 : 0);
        registry.SetString(configuration, L"Edit New File Default", memory.editNewDefault.c_str());
        SalWriteHistoryList(registry, configuration, L"Quick Rename History W", memory.quickRenameHistory, HistorySize,
                            onlyClear);
        SalWriteHistoryList(registry, configuration, L"Filter History W", memory.filterHistory, PaneFilterHistorySize,
                            onlyClear);
        SalWriteHistoryList(registry, configuration, L"ChangeDir History W", memory.changeDirHistory, ChangeDirHistorySize,
                            onlyClear);
        SalWriteHistoryList(registry, configuration, L"Named History W", memory.find.namedHistory, FindHistorySize, onlyClear);
        SalWriteHistoryList(registry, configuration, L"Look In History W", memory.find.lookInHistory, FindHistorySize, onlyClear);
        SalWriteHistoryList(registry, configuration, L"Grep History W", memory.find.grepHistory, FindHistorySize, onlyClear);
        if (memory.find.ignoreKept)
            sally::config::WriteFindIgnoreSettings(registry, configuration, memory.find.ignore);
        if (savePresets && registry.Result().success)
        {
            const auto saved = find::ReplacePresets(registry, configuration, memory.find.presets, [&]
                                                    {
                if (settings.version <= 13 || !registry.KeyExists(root, SalConfigVersionKey))
                    SalWriteConfigVersion(registry, root, SalCurrentConfigVersion);
                return registry.Result(); });
            if (!saved.success)
            {
                registry.CloseKey(configuration);
                registry.CloseKey(root);
                return saved;
            }
        }
        registry.SetDWord(configuration, L"Find Files Type Filter", static_cast<DWORD>(memory.find.fileTypeMode));
        registry.SetDWord(configuration, L"Search File Content", memory.find.searchFileContent ? 1 : 0);
        registry.SetDWord(configuration, L"Show Errors In Find Files", memory.find.showErrors ? 1 : 0);
        registry.SetDWord(configuration, L"Show Full Row In Find Files", memory.find.fullRowSelect ? 1 : 0);
        sally::config::WriteCompareDirsSettings(registry, configuration, memory.compareDirs);
        sally::config::WriteMakeFileListSettings(registry, configuration, memory.fileList, onlyClear);
        SalWriteHistoryList(registry, configuration, L"Convert History W", memory.convertHistory, 15, onlyClear);
        ConfigConfirmationsValues confirmations = settings.confirmations;
        confirmations.closeFind = memory.find.confirmCloseFind;
        confirmations.stopFind = memory.find.confirmStopFind;
        confirmations.alwaysOnTop = settings.confirmAlwaysOnTop;
        sally::config::WriteConfirmationsSettings(registry, configuration, confirmations);
        SalWriteHistoryList(registry, configuration, L"Command History W", memory.commandHistory, CommandLineHistorySize,
                            !(settings.saveHistory && settings.enableCmdLineHistory && settings.saveCmdLineHistory));
        SalWriteToolBars(registry, configuration, settings.toolBars);
        HKEY workDirs = NULL;
        if (registry.CreateKey(configuration, L"Working Directories", workDirs).success)
        {
            std::vector<sally::path::history::Entry> entries;
            if (settings.saveWorkDirs)
                for (const std::wstring& path : settings.workingDirectories)
                    entries.push_back({sally::path::history::EntryKind::Disk, path, std::wstring()});
            sally::path::history::WriteEntries(&registry, workDirs, entries);
            registry.CloseKey(workDirs);
        }
        HKEY options = NULL;
        if (registry.CreateKey(configuration, SalConfigCopyMoveOptionsKey, options).success)
        {
            SalWriteCopyMoveDefaults(registry, options, memory.copyMoveDefaults ? &*memory.copyMoveDefaults : nullptr);
            registry.CloseKey(options);
        }
        registry.CloseKey(configuration);
    }
    HKEY defaultDirs = NULL;
    if (registry.CreateKey(root, L"Default Directories", defaultDirs).success)
    {
        const auto& kept = settings.memory.defaultDirectories;
        std::vector<std::wstring> names;
        if (registry.EnumValues(defaultDirs, names).success)
            for (const std::wstring& name : names)
                if (std::none_of(kept.begin(), kept.end(), [&name](const auto& value) { return value.first == name; }))
                    registry.DeleteValue(defaultDirs, name.c_str());
        for (const auto& [name, path] : kept)
            registry.SetString(defaultDirs, name.c_str(), path.c_str());
        registry.CloseKey(defaultDirs);
    }
    if (settings.memory.find.placed)
    {
        HKEY findWindow = NULL;
        if (registry.CreateKey(root, L"Find Dialog Window", findWindow).success)
        {
            const QtFindKept& find = settings.memory.find;
            registry.SetDWord(findWindow, L"Left", static_cast<DWORD>(find.left));
            registry.SetDWord(findWindow, L"Right", static_cast<DWORD>(find.right));
            registry.SetDWord(findWindow, L"Top", static_cast<DWORD>(find.top));
            registry.SetDWord(findWindow, L"Bottom", static_cast<DWORD>(find.bottom));
            registry.SetDWord(findWindow, L"Show", find.show);
            registry.SetDWord(findWindow, L"Name Width", static_cast<DWORD>(find.nameWidth));
            registry.CloseKey(findWindow);
        }
    }
    registry.FlushKey(root);
    registry.CloseKey(root);
    return registry.Result();
}

bool QtSettings::Export(const std::wstring& file, bool clearKey, bool& readFailed)
{
    readFailed = false;
    std::wstring text;
    if (!sally::ConfigExportRegText(*store_, L"HKEY_CURRENT_USER", HKEY_CURRENT_USER, root_.c_str(), clearKey,
                                    text))
    {
        readFailed = true;
        return false;
    }
    const std::vector<std::uint8_t> bytes = sally::ConfigExportUtf16Bytes(text);
    QFile out(QString::fromStdWString(file));
    if (!out.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    const bool written = out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<qint64>(bytes.size())) ==
                         static_cast<qint64>(bytes.size());
    out.close();
    return written && out.error() == QFileDevice::NoError;
}

static bool CopyRegistryTree(IRegistry& source, HKEY from, IRegistry& target, HKEY to)
{
    bool ok = true;
    std::vector<std::wstring> values;
    if (!source.EnumValues(from, values).success) return false;
    for (const std::wstring& name : values)
    {
        RegValueType type{};
        std::vector<uint8_t> data;
        if (!source.GetValue(from, name.c_str(), type, data).success) return false;
        ok = target.WriteValue(to, name.c_str(), type, data.data(), static_cast<DWORD>(data.size())).success && ok;
    }
    std::vector<std::wstring> subkeys;
    if (!source.EnumSubKeys(from, subkeys).success) return false;
    for (const std::wstring& name : subkeys)
    {
        HKEY child = NULL, made = NULL;
        if (!source.OpenKeyRead(from, name.c_str(), child).success)
            return false;
        if (target.CreateKey(to, name.c_str(), made).success)
        {
            ok = CopyRegistryTree(source, child, target, made) && ok;
            target.CloseKey(made);
        }
        else
            ok = false;
        source.CloseKey(child);
    }
    return ok;
}

#if defined(_WIN32)
static wchar_t* ReadRegistryFileUtf16(const std::wstring& file)
{
    QFile in(QString::fromStdWString(file));
    if (!in.open(QIODevice::ReadOnly) || in.size() > 10000000)
        return nullptr;
    const QByteArray bytes = in.readAll();
    wchar_t* buf = static_cast<wchar_t*>(malloc(static_cast<size_t>(bytes.size()) + sizeof(wchar_t)));
    if (buf == nullptr)
        return nullptr;
    memcpy(buf, bytes.constData(), static_cast<size_t>(bytes.size()));
    *reinterpret_cast<wchar_t*>(reinterpret_cast<char*>(buf) + bytes.size()) = 0;
    DWORD utf16 = 0;
    if (ConvertRegistryFileToUtf16(&buf, static_cast<DWORD>(bytes.size()), utf16) != RPE_OK)
    {
        free(buf);
        return nullptr;
    }
    return buf;
}

static bool ParseRegistryFileInto(const std::wstring& file, CSalamanderRegistryExAbstractW* registry)
{
    wchar_t* buf = ReadRegistryFileUtf16(file);
    if (buf == nullptr || registry == nullptr)
    {
        free(buf);
        if (registry != nullptr)
            registry->Release();
        return false;
    }
    const bool parsed = ParseRegistryFileW(buf, registry, TRUE) == RPE_OK;
    registry->Release();
    free(buf);
    return parsed;
}
#endif

bool QtSettings::UndoAutoImport()
{
    if (autoImportedFrom_.empty() || store_ == nullptr)
        return false;
    store_->DeleteKeyRecursive(HKEY_CURRENT_USER, root_.c_str());
    HKEY current = NULL;
    if (!store_->CreateKey(HKEY_CURRENT_USER, root_.c_str(), current).success)
        return false;
    const std::wstring name = autoImportedFrom_.substr(autoImportedFrom_.find_last_of(L'\\') + 1);
    const bool set = store_->SetString(current, L"AutoImportConfig", name.c_str()).success;
    store_->CloseKey(current);
    return set;
}

bool QtSettings::ChooseStartConfiguration(const sally::config::StartupQuestions& questions,
                                          std::vector<std::wstring>& remove)
{
    if (!store_)
        return true;
    std::vector<std::wstring> roots;
    if (root_ != SAL_REG_ROOT_SALLY_CURRENT_W)
        roots.push_back(root_);
    else
    {
        static const wchar_t* const all[] = {SAL_REG_CONFIGURATION_ROOTS};
        for (const wchar_t* root : all)
            if (root != nullptr)
                roots.push_back(root);
    }
    const auto importConfiguration = [&](HKEY current, const std::wstring& from)
    {
        DWORD version;
        return store_->SetDWord(current, L"Save In Progress", 1).success &&
               store_->CopyTree(HKEY_CURRENT_USER, from.c_str(), current).success &&
               SalReadConfigVersion(*store_, current, version).success &&
               SalConvertImportedConfiguration(*store_, current, version) &&
               SalWriteConfigVersion(*store_, current, SalCurrentConfigVersion) &&
               store_->DeleteValue(current, L"Save In Progress").success;
    };
    if (root_ == SAL_REG_ROOT_SALLY_CURRENT_W)
    {
        const std::wstring from = sally::config::FindAutoImport(*store_, root_);
        HKEY current = NULL;
        if (!from.empty() && store_->OpenKeyReadWrite(HKEY_CURRENT_USER, root_.c_str(), current).success)
        {
            HKEY configuration = NULL;
            const bool existing = store_->OpenKeyRead(current, L"Configuration", configuration).success;
            if (existing)
                store_->CloseKey(configuration);
            const int answer = existing && questions.upgradeOverExisting
                                   ? questions.upgradeOverExisting(from.substr(from.find_last_of(L'\\') + 1))
                                   : existing ? 0 : 1;
            if (answer == 2)
            {
                store_->CloseKey(current);
                return false;
            }
            if (answer == 0)
                store_->DeleteValue(current, L"AutoImportConfig");
            else
            {
                if (existing)
                {
                    store_->CloseKey(current);
                    if (!store_->DeleteKeyRecursive(HKEY_CURRENT_USER, root_.c_str()).success ||
                        !store_->CreateKey(HKEY_CURRENT_USER, root_.c_str(), current).success)
                    {
                        qWarning("Cannot replace the current configuration during automatic import");
                        return false;
                    }
                }
                if (!importConfiguration(current, from))
                {
                    store_->CloseKey(current);
                    qWarning("Cannot copy or convert the automatic configuration import");
                    return false;
                }
                store_->DeleteValue(current, L"AutoImportConfig");
                remove.push_back(from);
                autoImportedFrom_ = from;
            }
            store_->CloseKey(current);
        }
    }
    const sally::config::StartupChoice choice = sally::config::FindLatestConfiguration(*store_, roots, questions);
    if (choice.exit)
        return false;
    if (choice.load > 0)
    {
        HKEY current = NULL;
        if (store_->CreateKey(HKEY_CURRENT_USER, root_.c_str(), current).success)
        {
            if (!importConfiguration(current, roots[static_cast<size_t>(choice.load)]))
            {
                store_->CloseKey(current);
                qWarning("Cannot copy or convert the selected configuration");
                return false;
            }
            store_->CloseKey(current);
        }
        else
        {
            qWarning("Cannot create the destination for the selected configuration");
            return false;
        }
    }
    for (const int index : choice.remove)
        remove.push_back(roots[static_cast<size_t>(index)]);
    return true;
}

void QtSettings::DeleteOldConfigurations(const std::vector<std::wstring>& roots)
{
    if (!store_ || roots.empty())
        return;
    for (const std::wstring& root : roots)
        store_->DeleteKeyRecursive(HKEY_CURRENT_USER, root.c_str());
    QtPlatformFlushSettings(*store_);
}

bool QtSettings::RegistryFileParses(const std::wstring& file)
{
#if defined(_WIN32)
    return ParseRegistryFileInto(file, REG_MemRegistryFactoryW());
#else
    return PosixRegistryFileParses(QString::fromStdWString(file).toStdString());
#endif
}

bool QtSettings::ImportConfigurationFile(const std::wstring& file)
{
    if (!store_)
        return false;
#if defined(_WIN32)
    if (root_ == SAL_REG_ROOT_SALLY_CURRENT_W)
        return ParseRegistryFileInto(file, REG_SysRegistryFactoryW());
    const auto release = [](CSalamanderRegistryExAbstractW* registry) { if (registry) registry->Release(); };
    std::unique_ptr<CSalamanderRegistryExAbstractW, decltype(release)> memory(REG_MemRegistryFactoryW(), release), system(REG_SysRegistryFactoryW(), release);
    std::unique_ptr<wchar_t, decltype(&free)> buffer(ReadRegistryFileUtf16(file), free);
    if (!memory || !system || !buffer || ParseRegistryFileW(buffer.get(), memory.get(), TRUE) != RPE_OK) return false;
    const std::wstring branch = L"HKEY_CURRENT_USER\\" + root_;
    return CopyRegistryBranchW(branch.c_str(), memory.get(), system.get()) == RPE_OK;
#else
    std::unique_ptr<QtSettings> imported = QtSettings::Open(QString::fromStdWString(file).toStdString(), std::wstring());
    if (imported == nullptr || !imported->store_)
        return false;
    if (root_ != SAL_REG_ROOT_SALLY_CURRENT_W)
    {
        return InspectPosixRegistry(*imported->store_, [&](IRegistry& source) {
            HKEY from = nullptr;
            const auto opened = source.OpenKeyRead(HKEY_CURRENT_USER, root_.c_str(), from);
            if (!opened.success) return opened;
            auto result = UpdatePosixRegistry(*store_, [&](IRegistry& target) {
                HKEY to = nullptr;
                auto status = target.CreateKey(HKEY_CURRENT_USER, root_.c_str(), to);
                if (status.success)
                {
                    if (!CopyRegistryTree(source, from, target, to)) status = RegistryResult::Error(ERROR_INVALID_DATA);
                    target.CloseKey(to);
                }
                return status;
            });
            source.CloseKey(from);
            return result;
        }).success;
    }
    return CopyRegistryTree(*imported->store_, HKEY_CURRENT_USER, *store_, HKEY_CURRENT_USER);
#endif
}

void QtConfigurationFiles(const QtSettings* settings, std::wstring& file, std::wstring& folder)
{
    const QString beside = QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("config.reg"));
#if defined(_WIN32)
    const QString appData = QDir(QString::fromLocal8Bit(qgetenv("APPDATA"))).filePath(QStringLiteral("Sally"));
#else
    const QString appData =
        settings != nullptr ? QFileInfo(QString::fromStdWString(settings->StoreFile())).absolutePath() : QString();
#endif
    QString found = beside;
    if (!QFileInfo::exists(beside) && !appData.isEmpty() &&
        QFileInfo::exists(QDir(appData).filePath(QStringLiteral("config.reg"))))
        found = QDir(appData).filePath(QStringLiteral("config.reg"));
    file = QDir::toNativeSeparators(found).toStdWString();
    folder = QDir::toNativeSeparators(appData.isEmpty() ? QCoreApplication::applicationDirPath() : appData)
                 .toStdWString();
}
sally::passwords::PasswordManagerState& QtPasswordManager()
{
    static sally::passwords::PasswordManagerState state;
    return state;
}
sally::security::CredentialSession* QtCredentials()
{
    return Credentials() ? &Credentials()->session : nullptr;
}
std::wstring QtSettings::UpdateFeedUrl() const
{
    std::wstring url;
    if (!store_)
        return url;
    IRegistry& registry = *store_;
    HKEY root = NULL;
    if (registry.OpenKeyRead(HKEY_CURRENT_USER, root_.c_str(), root).success)
    {
        HKEY configuration = NULL;
        if (registry.OpenKeyRead(root, SalConfigConfigurationKey, configuration).success)
        {
            if (!registry.GetString(configuration, L"Update Feed Url", url).success)
                url.clear();
            registry.CloseKey(configuration);
        }
        registry.CloseKey(root);
    }
    const std::wstring https = L"https://";
    bool secure = url.size() > https.size();
    for (size_t i = 0; secure && i < https.size(); i++)
        secure = std::towlower(url[i]) == https[i];
    return secure ? url : std::wstring();
}
bool QtSettings::WriteSupporterState(const Sally::Supporter::Preferences& state, unsigned fields)
{
    if (!store_ || !Sally::Supporter::WriteSupporterState(root_, *store_, state, fields).success)
        return false;
    QtPlatformFlushSettings(*store_);
    return true;
}
RegistryResult QtSettings::WriteBindings(const commands::BindingSettings& settings)
{
    auto write = [&](IRegistry& registry)
    {
        HKEY config = nullptr;
        const auto path = root_ + L"\\" + SAL_REG_SUBKEY_CONFIGURATION_W;
        auto result = registry.CreateKey(HKEY_CURRENT_USER, path.c_str(), config);
        if (!result.success)
            return result;
        struct Key
        {
            IRegistry& registry;
            HKEY key;
            ~Key() { registry.CloseKey(key); }
        } key{registry, config};
        commands::BindingSettings disk;
        result = commands::LoadSettings(registry, config, disk);
        if (!result.success)
            return result;
        if (!(disk == persistedBindings_))
            return RegistryResult::Error(ERROR_INVALID_DATA);
        return commands::SaveSettings(registry, config, settings);
    };
    auto saved = settings;
#if defined(_WIN32)
    ProfileWriteLease lease;
    const auto locked = lease.Status();
    if (!locked.success)
        return locked;
    const auto result = write(*store_);
#else
    const auto result = UpdatePosixRegistry(*store_, write);
#endif
    if (result.success)
        persistedBindings_ = std::move(saved);
    return result;
}
std::uint64_t QtSettings::UpdateTime(const wchar_t* name) const
{
    HKEY key = nullptr;
    const std::wstring path = root_ + L"\\" + SAL_REG_SUBKEY_CONFIGURATION_W;
    if (!store_ || !store_->OpenKeyRead(HKEY_CURRENT_USER, path.c_str(), key).success)
        return 0;
    std::uint64_t value = 0;
    if (!store_->GetQWord(key, name, value).success)
        value = 0;
    store_->CloseKey(key);
    return value;
}

void QtSettings::SetUpdateTime(const wchar_t* name, std::uint64_t value)
{
    HKEY key = nullptr;
    const std::wstring path = root_ + L"\\" + SAL_REG_SUBKEY_CONFIGURATION_W;
    if (!store_ || !store_->CreateKey(HKEY_CURRENT_USER, path.c_str(), key).success)
        return;
    if (value == 0)
        store_->DeleteValue(key, name);
    else
        store_->SetQWord(key, name, value);
    store_->CloseKey(key);
    QtPlatformFlushSettings(*store_);
}

Sally::Supporter::Preferences QtSettings::SupporterState() const
{
    return store_ ? Sally::Supporter::ReadSupporterState(root_, *store_) : Sally::Supporter::Preferences();
}
}
