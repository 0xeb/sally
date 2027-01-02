// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtApplicationLifecycle.h"
#include "qt/dialogs/QtDiagnosticReportDialog.h"

#include "QtLanguage.h"
#include "QtSettings.h"

#include "../../registry_names.h"
#include "../controls/QtControlPainter.h"
#include "../dialogs/QtImportConfigDialog.h"
#include "../dialogs/QtDialogHost.h"
#ifdef _WIN32
#include "common/Win32CompatibilityMode.h"
#endif
#include "../dialogs/QtMessageBox.h"
#include "../dialogs/QtSallyMessageBox.h"
#include "QtImportFile.h"

namespace
{
bool WholeFileParses(const std::wstring& file)
{
    return sally::qt::QtSettings::RegistryFileParses(file);
}
}
#include "../../common/CommandLinePath.h"
#include "../../common/EditNewFileName.h"
#include "../../common/IEnvironment.h"
#include "../../common/PathFullName.h"
#include "../mainwindow/QtDriveBar.h"
#include "../mainwindow/QtDriveBarVolumes.h"
#include "../platform/QtPlatformServices.h"
#include "../platform/QtShellIcons.h"
#include "common/PathModel.h"
#include "qt/pane/QtPaneLister.h"
#include "common/PanelSort.h"
#include "../mainwindow/QtMenuBar.h"
#include "QtLifecycleTrace.h"
#include "QtStartupContext.h"
#include "QtStartupExtension.h"
#include "common/CommandLineParser.h"
#include "QtMainMenuPopups.h"
#include "../mainwindow/QtMainFrame.h"
#include "../mainwindow/QtMainClient.h"
#include "common/ConfigAppearance.h"
#include "../mainwindow/QtMainFrameSpec.h"
#include "../platform/QtPlatformBootstrap.h"
#include "../accessibility/QtAccessible.h"
#include "QtInstanceHandover.h"

namespace
{
std::wstring ResolveSwitchPath(const std::wstring& argument)
{
    if (argument.empty() || gEnvironment == nullptr)
        return argument;
    return sally::cmdline::ResolveCommandLinePath(
               argument, false, *gEnvironment, nullptr, [](const std::wstring&) { return false; },
               [](std::wstring& path, const std::wstring& curDir) {
                   PathFullName(NativePathFlavor(), path, curDir.c_str(), nullptr, nullptr, false,
                                [](wchar_t) { return std::wstring(); });
               })
        .path;
}

sally::cmdline::CommandLineRequest ResolvedForHandOver(sally::cmdline::CommandLineRequest request)
{
    request.leftPath = ResolveSwitchPath(request.leftPath);
    request.rightPath = ResolveSwitchPath(request.rightPath);
    request.activePath = ResolveSwitchPath(request.activePath);
    return request;
}

void SwitchedFolders(const sally::cmdline::CommandLineRequest& commandLine, bool& leftActive, std::wstring switched[2])
{
    if (commandLine.activatePanel == 1 || commandLine.activatePanel == 2)
        leftActive = commandLine.activatePanel == 1;
    auto resolve = [](const std::wstring& argument) { return ResolveSwitchPath(argument); };
    if (commandLine.leftPath.empty() && commandLine.rightPath.empty() && !commandLine.activePath.empty())
        switched[leftActive ? 0 : 1] = resolve(commandLine.activePath);
    else
    {
        switched[0] = resolve(commandLine.leftPath);
        switched[1] = resolve(commandLine.rightPath);
    }
}
}

#include <QApplication>
#include <QInputMethodQueryEvent>
#include <QKeyEvent>
#include <QStyleHints>
#include <QTimer>
#include <algorithm>
#include <functional>
#include <cstdio>
#include <QCoreApplication>
#include <QString>

#include "yyjson/yyjson.h"
#include "common/ui/BottomBarSpec.h"
#include "common/ui/MainToolBarButtons.h"
#include "common/ui/MainMenuTemplate.h"
#include "common/ui/MenuHotKeys.h"
#include "common/ui/ViewModeMenu.h"
#include <QTimer>

#include "git_version.h"
#include "versinfo.rh2"
#include "texts.rh2"

#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace sally::qt
{
namespace
{
QtMainFrameIdentityFacts MakeIdentityFacts(const QtPlatformBootstrap& bootstrap, const QtLanguage& language)
{
    QtMainFrameIdentityFacts facts;
    facts.productName = L"Sally";
#if defined(GIT_VERSION_AVAILABLE) && defined(GIT_VERSION_W)
    facts.version = GIT_VERSION_W;
#else
    facts.version = VERSINFO_wstr(VERSINFO_SALAMANDER_MAJOR) L"." VERSINFO_wstr(VERSINFO_SALAMANDER_MINORA) L"." VERSINFO_wstr(VERSINFO_SALAMANDER_MINORB);
#endif
#if defined(SALLY_QT_CHANNEL)
#define SAL_QT_CHANNEL_WIDEN_PASTE(x) L##x
#define SAL_QT_CHANNEL_WIDEN(x) SAL_QT_CHANNEL_WIDEN_PASTE(x)
    const std::wstring channel = SAL_QT_CHANNEL_WIDEN(SALLY_QT_CHANNEL);
    if (!channel.empty())
        facts.version += channel == L"qt" ? L"-qt" : (L"-qt-" + channel);
#undef SAL_QT_CHANNEL_WIDEN
#undef SAL_QT_CHANNEL_WIDEN_PASTE
#endif
    facts.platform = SAL_VER_PLATFORM_W;
    facts.administratorLabel = language.String(IDS_AS_ADMIN_TITLE);
    facts.runningAsAdministrator = bootstrap.IsRunningAsAdministrator();
    return facts;
}
}

QtApplicationLifecycle::QtApplicationLifecycle(const QtStartupContext& startupContext,
                                               QtPlatformBootstrap& bootstrap,
                                               QtLifecycleTrace& trace)
    : startupContext_(startupContext),
      bootstrap_(bootstrap),
      trace_(trace)
{
}

int QtApplicationLifecycle::Run()
{
    if (run_)
    {
        trace_.Add("application.run.rejected");
        return 1;
    }
    run_ = true;

    std::vector<std::string> arguments = startupContext_.Arguments();
    std::vector<char*> argumentPointers;
    argumentPointers.reserve(arguments.size());
    for (std::string& argument : arguments)
    {
        argumentPointers.push_back(argument.data());
    }
    int argumentCount = static_cast<int>(argumentPointers.size());

    trace_.Add("application.construct.begin");
    int exitCode = 1;
    {
#if defined(Q_OS_MACOS)
        QCoreApplication::setAttribute(Qt::AA_MacDontSwapCtrlAndMeta);
#endif
        QApplication application(argumentCount, argumentPointers.data());
#if defined(Q_OS_MACOS)
        struct MacIgnoreCommandKeyFilter final : public QObject
        {
            using QObject::QObject;
            bool eventFilter(QObject*, QEvent* event) override
            {
                if (event->type() == QEvent::InputMethodQuery &&
                    ((QGuiApplication::queryKeyboardModifiers() | QGuiApplication::keyboardModifiers()) & Qt::ControlModifier) != 0)
                {
                    auto* query = static_cast<QInputMethodQueryEvent*>(event);
                    if (query->queries().testFlag(Qt::ImEnabled))
                    {
                        query->setValue(Qt::ImEnabled, QVariant(false));
                        if (query->queries().testFlag(Qt::ImHints))
                            query->setValue(Qt::ImHints, QVariant(static_cast<int>(Qt::ImhDigitsOnly)));
                        query->accept();
                        return true;
                    }
                    return false;
                }
                if (event->type() == QEvent::KeyPress)
                {
                    const auto* keyEvent = static_cast<const QKeyEvent*>(event);
                    if (keyEvent->key() == Qt::Key_Meta || (keyEvent->modifiers() & Qt::MetaModifier) != 0)
                    {
                        event->accept();
                        return true;
                    }
                }
                return false;
            }
        };
        MacIgnoreCommandKeyFilter macIgnoreCommandKey(&application);
        application.installEventFilter(&macIgnoreCommandKey);
#endif
        InstallQtAccessibility();
        QGuiApplication::setDesktopFileName(QStringLiteral("sally-qt"));
        trace_.Add("application.constructed");

        std::vector<std::wstring> sallyTokens{L"sally"};
        for (const std::string& token : startupContext_.SallySwitches())
            sallyTokens.push_back(QString::fromStdString(token).toStdWString());
        sally::cmdline::CommandLineRequest commandLine = sally::cmdline::Parse(sallyTokens);
        const bool commandLineRefused = !commandLine.ok();
        for (const std::wstring& error : commandLine.errors)
        {
            trace_.Add("command-line.invalid:" + QString::fromStdWString(error).toStdString());
            std::fprintf(stderr, "Invalid command line parameters: %s\n", QString::fromStdWString(error).toUtf8().constData());
        }
        std::unique_ptr<QtSettings> settings = QtSettings::Open(startupContext_.Settings());
        if (!settings && startupContext_.Settings() != "none")
        {
            qCritical("The requested settings store could not be opened");
            return 1;
        }
        if (settings && !commandLineRefused)
        {
            const auto result = settings->StartProfile(commandLine.profile, commandLine.profileSpecified);
            if (!result.success)
            {
                qCritical("Cannot open startup configuration profile: %ld", static_cast<long>(result.errorCode));
                return 1;
            }
            if (!commandLine.profileSpecified && !settings->Profiles()->Active().empty())
            {
                commandLine.profile = settings->Profiles()->Active();
                if (!commandLine.titlePrefixSpecified)
                {
                    commandLine.setTitlePrefix = true;
                    commandLine.titlePrefix = commandLine.profile;
                }
            }
        }

        const auto listener = MakeInstanceHandover(commandLineRefused ? std::wstring() : commandLine.profile,
                                                  settings ? QString::fromStdWString(settings->StoreFile()).toStdString() : "none");
        if (listener && !commandLineRefused)
        {
            const auto result = listener->BeginStartup();
            if (!result.success)
            {
                qCritical("Cannot coordinate startup for the configuration profile: %ld", static_cast<long>(result.errorCode));
                return 1;
            }
        }
        trace_.Add("language.load.begin");
        QtLanguage language;
        std::string languageError;
        std::wstring languageName = startupContext_.Language();
        if (languageName.empty() && settings)
            languageName = settings->StoredLanguage();
        std::wstring languageLoaded = languageName.empty() ? std::wstring(L"english.slg") : SalPersistedLanguageName(languageName);
        if (!language.Load(languageName, languageError))
        {
            trace_.Add("language.load.failed:" + languageError);
            languageLoaded = L"english.slg";
            if (languageName.empty() || !language.Load(std::wstring(), languageError))
            {
                trace_.Add("language.english.failed:" + languageError);
                return 1;
            }
        }
        trace_.Add("language.loaded:" + language.Catalog().Language());

        std::wstring importError;
        std::wstring importFile;
        if (commandLineRefused == false && settings != nullptr)
        {
            if (commandLine.configFileSpecified)
                importFile = commandLine.configFile;
            else if (commandLine.profile.empty())
            {
                std::wstring found, folder;
                QtConfigurationFiles(settings.get(), found, folder);
                if (ImportFileExists(found))
                    importFile = found;
            }
        }
        if (!importFile.empty())
        {
            const std::wstring& file = importFile;
            auto said = [&](int id) {
                std::wstring text = language.String(id);
                for (const std::wstring& part : {file, ImportFileOpenError(file)})
                {
                    const size_t at = text.find(L"%s");
                    if (at != std::wstring::npos)
                        text.replace(at, 2, part);
                }
                return text;
            };
            const ImportFileCheck check = CheckImportFile(file, WholeFileParses);
            if (check == ImportFileCheck::Missing)
                importError = said(IDS_IMPORTCFG_OPENERR);
            else if (check == ImportFileCheck::TooBig)
                importError = said(IDS_IMPORTCFG_TOOBIG);
            else if (check == ImportFileCheck::InvalidFormat)
                importError = said(IDS_IMPORTCFG_INVALIDFORMAT);
            else if (check == ImportFileCheck::NotRegistry)
                importError = said(IDS_IMPORTCFG_NOTREG);
            else
            {
                bool import = true;
                if (!ImportFileHoldsOurConfiguration(file, settings->Root()))
                {
                    const std::wstring question = said(IDS_IMPORTCFG_NOTOURVER);
                    std::fprintf(stderr, "%s\n", QString::fromStdWString(question).toUtf8().constData());
                    QtMessageBox box(language.String(IDS_QUESTION), question, QtSystemIcon::Question, QtControls(), nullptr,
                                     QtMessageBoxButtons::YesNo);
                    box.setObjectName(QStringLiteral("messageBox"));
                    import = box.Execute() == 6;
                }
                if (import && !settings->ImportConfigurationFile(file))
                    importError = said(IDS_IMPORTCFG_REGERR);
            }
            trace_.Add(importError.empty() ? "configuration.imported" : "configuration.import.failed");
        }
        std::vector<std::wstring> removeOldRoots;
        bool exitWithoutSaving = false;
        if (settings != nullptr && !commandLineRefused)
        {
            sally::config::StartupQuestions questions;
            questions.upgradeOverExisting = [&](const std::wstring& oldName) {
                const auto facts = MakeIdentityFacts(bootstrap_, language);
                const std::wstring version = facts.productName + L" " + facts.version + L" (" + facts.platform + L")";
                const std::wstring text = L"You have upgraded from " + oldName + L" (old version) to " + version +
                    L" (new version). The configuration of the old version should be imported to the new version now, but "
                    L"there is already existing configuration for the new version. You can use this existing configuration "
                    L"(the configuration of the old version remains in registry, so you can import it later). Or you can "
                    L"overwrite this existing configuration (it would be lost) with the configuration of the old version. "
                    L"Or you can exit Open Salamander and solve this problem later.";
                QtSallyMessageBoxSpec spec;
                spec.title = version;
                spec.text = text;
                spec.type = SallyBoxAbortRetryIgnore;
                spec.icon = QtSystemIcon::Question;
                spec.aliases = L"3\t&Use Existing Configuration\t4\t&Overwrite Existing Configuration\t5\t&Exit";
                QtSallyMessageBox box(language.Catalog(), spec, QtControls(), nullptr);
                box.setObjectName(QStringLiteral("messageBox"));
                const int pressed = box.Execute();
                return pressed == 3 ? 0 : pressed == 4 ? 1 : 2;
            };
            questions.removeDamaged = [&](const std::wstring& root) {
                std::wstring text = language.String(IDS_CORRUPTEDCONFIGFOUND);
                const size_t at = text.find(L"%s");
                if (at != std::wstring::npos)
                    text.replace(at, 2, root);
                std::fprintf(stderr, "%s\n", QString::fromStdWString(text).toUtf8().constData());
                const auto facts = MakeIdentityFacts(bootstrap_, language);
                QtSallyMessageBoxSpec spec;
                spec.title = facts.productName + L" " + facts.version + L" (" + facts.platform + L")";
                spec.text = text;
                spec.type = SallyBoxOkCancel;
                spec.icon = QtSystemIcon::Hand;
                spec.defaultButton = 1;
                spec.aliases = L"1\t" + language.String(IDS_CORRUPTEDCONFIGREMOVEBTN) + L"\t2\t" +
                               language.String(IDS_SELLANGEXITBUTTON);
                QtSallyMessageBox box(language.Catalog(), spec, QtControls(), nullptr);
                box.setObjectName(QStringLiteral("messageBox"));
                return box.Execute() == SallyBoxIdOk;
            };
            questions.welcome = [&](const std::vector<int>& offered, int& load, std::vector<int>& remove) {
                const auto facts = MakeIdentityFacts(bootstrap_, language);
                return QtImportConfigDialog::Run(language.Catalog(), facts.productName + L" " + facts.version + L" (" +
                                                                         facts.platform + L")",
                                                 language.String(IDS_IMPORTCFG_DEFCFG), offered, load, remove);
            };
            if (!settings->ChooseStartConfiguration(questions, removeOldRoots))
                return 0;
        }
        const QtMainSettings storedAtStart = settings != nullptr ? settings->Load() : QtMainSettings();
        const QtMainSettings& stored = storedAtStart;

        auto makeSpec = [&](const QtMainSettings& stored, bool dark, const QtStartupContext& context) {
            trace_.Add("frame.create.begin");
            QtMainFrameSpec spec =
                MakeQtMainFrameSpec(MakeIdentityFacts(bootstrap_, language), dark ? QtMainFrameTheme::Dark : QtMainFrameTheme::Light);
            ApplyMainSettings(stored, spec);
            spec.profiles = settings ? settings->Profiles() : nullptr;
            if (settings)
            {
                spec.pluginStore = settings->PluginStore();
                spec.client.persistEditNewDefault = [configStore = settings->StoreAt(L"Configuration")](bool useDefault, const std::wstring& defaultName) {
                    configStore(true, [&](IRegistry& registry, const std::wstring& path) {
                        HKEY key = nullptr;
                        RegistryResult res = registry.CreateKey(HKEY_CURRENT_USER, path.c_str(), key);
                        if (!res.success)
                            return res;
                        const bool ok = SalWriteEditNewFileDefault(registry, key, useDefault, defaultName);
                        registry.CloseKey(key);
                        return ok ? RegistryResult::Ok() : RegistryResult::Error(ERROR_WRITE_FAULT);
                    });
                };
            }
            UpgradeStoredPackers(static_cast<int>(stored.version), language.Catalog());
            spec.keyboardCues = context.KeyboardCues();
            if (commandLine.titlePrefixSpecified || commandLine.setTitlePrefix)
                spec.useTitlePrefixForced = true;
            if (commandLine.setTitlePrefix)
                spec.titlePrefixForced = commandLine.titlePrefix;
            if (commandLine.setMainWindowIconIndex)
                spec.mainWindowIconIndexForced = static_cast<int>(commandLine.mainWindowIconIndex);
            spec.language = spec.languageLoaded = languageLoaded;
            if (context.CommandHistorySet())
                spec.client.memory.commandHistory = context.CommandHistory();
            if (context.SplitPercent() >= 0)
            {
                spec.client.splitPosition = context.SplitPercent() / 100.0;
            }
            if (context.DirectoryLine() >= 0)
            {
                spec.client.panel.directoryLine = context.DirectoryLine() != 0;
                spec.client.rightPanel.directoryLine = spec.client.panel.directoryLine;
            }
            if (context.StatusLine() >= 0)
            {
                spec.client.panel.statusLine = context.StatusLine() != 0;
                spec.client.rightPanel.statusLine = spec.client.panel.statusLine;
            }
            for (std::uint32_t id : QtMenuBar::TopLevelLabelIds())
            {
                spec.menuBar.labels.push_back(language.String(id));
            }
            spec.menuBar.popups = MainMenuPopups(language, MainMenuAdvanced, &spec.menuBar.popupIds);
            spec.menuBar.popupsForSkill = [&language](unsigned char skill) { return MainMenuPopups(language, skill); };
            QtConfigurationFiles(settings.get(), spec.configurationFile, spec.exportFolder);
            spec.menuBar.executeAction = language.String(IDS_ACC_EXECUTE);
            QtAccessibleNames& names = spec.client.accessible;
            spec.client.catalog = &language.Catalog();
            names.menuBar = language.String(IDS_ACC_MENUBAR);
            names.open = language.String(IDS_ACC_OPEN);
            names.splitBar = language.String(IDS_ACC_SPLITBAR);
            names.leftPanel = language.String(IDS_ACC_LEFTPANEL);
            names.rightPanel = language.String(IDS_ACC_RIGHTPANEL);
            names.directoryLine = language.String(IDS_ACC_DIRECTORYLINE);
            names.fileList = language.String(IDS_ACC_FILELIST);
            names.informationLine = language.String(IDS_ACC_INFORMATIONLINE);
            names.bottomToolBar = language.String(IDS_ACC_BOTTOMTOOLBAR);
            spec.topToolBar.buttons = stored.toolBars.top;
            for (const MainToolBarButtonLook& look : MainToolBarButtons)
                spec.topToolBar.tooltips.push_back(look.ToolTipResID != 0 ? language.String(look.ToolTipResID) : std::wstring());
            spec.topToolBar.accessibleName = language.String(IDS_ACC_TOPTOOLBAR);
            spec.topToolBar.press = language.String(IDS_ACC_PRESS);
            MainBars& bars = spec.bars;
            auto option = [&spec](int value, bool& flag) {
                if (value >= 0)
                {
                    flag = value != 0;
                    spec.barsStored = true;
                }
            };
            option(context.MiddleToolBar(), bars.middleToolBar);
            option(context.PluginBar(), bars.pluginsBar);
            option(context.UserMenuBar(), bars.userMenuBar);
            option(context.UserMenuLabels(), bars.userMenuLabels);
            option(context.HotPathsBar(), bars.hotPathsBar);
            option(context.CommandLine(), bars.commandLine);
            option(context.DriveBar2(), bars.driveBar2);
            if (context.DriveBar2() == 1)
                bars.driveBar = true;
            spec.middleToolBar.visible = bars.middleToolBar;
            spec.middleToolBar.buttons = stored.toolBars.middle;
            spec.leftToolBar = stored.toolBars.left;
            spec.rightToolBar = stored.toolBars.right;
            spec.middleToolBar.tooltips = spec.topToolBar.tooltips;
            spec.client.bottomBar.tooltips = spec.topToolBar.tooltips;
            spec.middleToolBar.accessibleName = language.String(IDS_ACC_MIDDLETOOLBAR);
            spec.middleToolBar.press = spec.topToolBar.press;
            spec.driveBar.accessibleName = language.String(IDS_ACC_DRIVEBAR);
            spec.driveBar.press = language.String(IDS_ACC_PRESS);
            spec.pluginBar.visible = bars.pluginsBar;
            spec.pluginBar.accessibleName = language.String(IDS_ACC_PLUGINBAR);
            spec.pluginBar.press = language.String(IDS_ACC_PRESS);
            spec.userMenuBar.visible = bars.userMenuBar;
            spec.userMenuBar.labels = bars.userMenuLabels;
            spec.userMenuBar.accessibleName = language.String(IDS_ACC_USERMENUBAR);
            spec.userMenuBar.press = language.String(IDS_ACC_PRESS);
            spec.userMenuBar.emptyText = language.String(IDS_EMPTYUSERMENU);
            spec.dropDowns.ctrl = language.String(IDS_CTRL);
            spec.dropDowns.shift = language.String(IDS_SHIFT);
            spec.dropDowns.emptyHotPaths = language.String(IDS_EMPTYHOTPATHS);
            spec.dropDowns.customize = language.String(IDS_CUSTOMIZE_HOTPATHS);
            spec.hotPathsBar.visible = bars.hotPathsBar;
            spec.hotPathsBar.accessibleName = language.String(IDS_ACC_HOTPATHBAR);
            spec.hotPathsBar.press = language.String(IDS_ACC_PRESS);
            spec.driveBar2.visible = bars.driveBar2;
            spec.driveBar2.accessibleName = spec.driveBar.accessibleName;
            spec.driveBar2.press = spec.driveBar.press;
            names.freeSpaceTooltip = language.String(IDS_FREESPACE);
            names.trimDragPath = language.String(IDS_TRIM_DRAG_PATH);
            names.hiddenFiles = language.String(IDS_PLURAL_X_HID_FILES);
            names.hiddenDirs = language.String(IDS_PLURAL_X_HID_DIRS);
            names.hiddenBoth = language.String(IDS_PLURAL_X_HID_FILES_Y_HID_DIRS);
            names.zoomTooltip = language.String(IDS_ZOOMPANEL);
            names.selectedFiles = language.String(IDS_PLURAL_X_SEL_FILES);
            names.selectedDirs = language.String(IDS_PLURAL_X_SEL_DIRS);
            names.selectedBoth = language.String(IDS_PLURAL_X_SEL_FILES_Y_SEL_DIRS);
            names.selectedBytesFiles = language.String(IDS_PLURAL_X_BYTES_Y_SEL_FILES);
            names.selectedBytesDirs = language.String(IDS_PLURAL_X_BYTES_Y_SEL_DIRS);
            names.selectedBytesBoth = language.String(IDS_PLURAL_X_BYTES_Y_SEL_FILES_Z_SEL_DIRS);
            names.noItems = language.String(IDS_NOITEMSINPANEL);
            names.driveTooltip = language.String(IDS_TBTT_CHANGEDRIVE);
            names.press = language.String(IDS_ACC_PRESS);
            names.sortedAscending = language.String(IDS_ACC_SORTED_ASC);
            names.sortedDescending = language.String(IDS_ACC_SORTED_DESC);
            for (std::uint32_t id : {IDS_BTBTEXTS, IDS_BTBTEXTS_A, IDS_BTBTEXTS_C, IDS_BTBTEXTS_S, IDS_BTBTEXTS_CS,
                                     IDS_BTBTEXTS_AS, IDS_BTBTEXTS_MENU})
            {
                std::vector<std::wstring> labels;
                BottomBarLabels(language.String(id), BottomBarLabelMax, labels);
                labels.resize(12);
                spec.client.bottomBar.rows.push_back(std::move(labels));
            }
            {
                const std::uint32_t labels[] = {IDS_COLUMN_NAME_NAME, IDS_COLUMN_NAME_SIZE, IDS_COLUMN_NAME_DATE,
                                                IDS_COLUMN_NAME_TIME, IDS_COLUMN_NAME_ATTR};
                for (int panel = 0; panel < 2; panel++)
                {
                    QtHeaderColumns& header = panel == 0 ? spec.client.header : spec.client.rightHeader;
                    for (int i = 0; i < 5; i++)
                    {
                        QtHeaderColumns::Column column;
                        column.label = language.String(labels[i]);
                        column.width = 0;
                        column.sortType = std::array<int, 5>{stName, stSize, stTime, stTime, stAttr}[static_cast<size_t>(i)];
                        column.sorted = i == 0;
                        column.extInside = i == 0;
                        column.standard = std::array<int, 5>{ViewColumnName, ViewColumnSize, ViewColumnDate, ViewColumnTime,
                                                             ViewColumnAttr}[static_cast<size_t>(i)];
                        header.columns.push_back(column);
                    }
                    header.extLabel = language.String(IDS_COLUMN_NAME_EXT);
                }
                ViewTemplateNames names;
                names.tree = language.String(IDS_TREE_VIEW);
                for (size_t i = 0; i < names.builtIn.size(); i++)
                    names.builtIn[i] = language.String(static_cast<std::uint32_t>(ViewTemplateDefaultNameIds[i]));
                spec.client.views.SetBuiltInNames(names);
                const std::uint32_t standard[ViewStandardColumnsCount] = {
                    IDS_COLUMN_NAME_NAME, IDS_COLUMN_NAME_EXT, IDS_COLUMN_NAME_DOSNAME, IDS_COLUMN_NAME_SIZE, IDS_COLUMN_NAME_TYPE,
                    IDS_COLUMN_NAME_DATE, IDS_COLUMN_NAME_TIME, IDS_COLUMN_NAME_ATTR,  IDS_COLUMN_NAME_DESC};
                for (int i = 0; i < ViewStandardColumnsCount; i++)
                    spec.client.columnLabels[static_cast<size_t>(i)] = language.String(standard[i]);
                spec.client.typeNames.folder = QtPaneFolderTypeName();
                spec.client.typeNames.upDir = language.String(IDS_UPDIRTYPENAME);
                spec.client.typeNames.common = language.String(IDS_COMMONFILETYPE);
                spec.client.typeNames.common2 = language.String(IDS_COMMONFILETYPE2);
            }
            spec.client.commandLine.visible = bars.commandLine;
            {
                auto makeLine = [](const std::wstring& folder) {
                    QtDirectoryLineContent line;
                    line.textAssigned = true;
                    line.text = folder;
                    const size_t root = PathRootLength(NativePathFlavor(), line.text);
                    line.rootChars = static_cast<int>(root > 0 ? root : line.text.size());
                    line.flavor = NativePathFlavor();
                    return line;
                };
                const std::wstring asked = QString::fromStdString(context.PanelPath()).toStdWString();
                std::wstring switched[2];
                SwitchedFolders(commandLine, spec.client.leftPanelActive, switched);
                std::wstring folders[2];
                for (int panel = 0; panel < 2; panel++)
                {
                    spec.client.restoreTabLocation[panel] = asked.empty() && switched[panel].empty();
                    folders[panel] = QtPaneStartFolder(!asked.empty()              ? asked
                                                       : !switched[panel].empty() ? switched[panel]
                                                                                  : StoredPanelFolder(stored, panel));
                }
                spec.client.directoryLine = makeLine(folders[0]);
                if (folders[1] != folders[0])
                {
                    spec.client.rightDirectoryLine = makeLine(folders[1]);
                    spec.client.rightLivePath = folders[1];
                }
                QtDirectoryLineContent& line = spec.client.directoryLine;
                spec.driveVolumes = DriveBarItemsFromVolumes(QtPlatformVolumes().EnumerateVolumes(), line.text,
                                                             NativePathFlavor(), language.String(IDS_LOCAL_DISK));
                spec.driveMenu = DriveItemsShown(spec.driveVolumes, spec.changeDrive, NativePathFlavor());
                QtDriveBarSpec::Item& documents = spec.driveBarDocuments;
                documents.name = language.String(IDS_MYDOCUMENTS);
                documents.description = documents.name;
                documents.stock = "documents";
                documents.place = QtDriveBarSpec::Item::Place::Documents;
                spec.driveBar.items = DriveBarItemsShown(spec.driveMenu, spec.changeDrive, documents);
                spec.driveBar2.items = spec.driveBar.items;
                spec.liveDriveMenu.documents = language.String(IDS_MYDOCUMENTS);
                if (NativePathFlavor() == PathFlavor::Windows)
                    spec.liveDriveMenu.network = language.String(IDS_NETWORKDRIVE);
                spec.liveDriveMenu.otherPanel = language.String(IDS_ANOTHERPANEL);
                spec.client.liveListing = true;
                spec.client.livePath = line.text;
                spec.client.livePathAsked = !context.PanelPath().empty();
                spec.client.dirColumnText = language.String(IDS_DIRCOLUMN);
                for (size_t unit = 0; unit < spec.client.sizeUnits.size(); unit++)
                    spec.client.sizeUnits[unit] = language.String(IDS_SIZE_B + static_cast<int>(unit));
                spec.client.invalidDateText = language.String(IDS_INVALID_DATEORTIME);
            }
            for (QtStartupExtension* extension : QtStartupExtensions())
                extension->BeforeFrame(spec, language);
            return spec;
        };
        auto systemDark = [] { return QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark; };
        auto highContrast = [] {
#ifdef _WIN32
            HIGHCONTRASTW hc = {};
            hc.cbSize = sizeof hc;
            return SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof hc, &hc, 0) != FALSE &&
                   (hc.dwFlags & HCF_HIGHCONTRASTON) != 0;
#else
            return false;
#endif
        };
        const int startThemeMode = startupContext_.ThemeGiven()
            ? (startupContext_.IsDarkTheme() ? ConfigThemeDark : ConfigThemeLight)
            : storedAtStart.appearancePage.themeMode;
        const bool startDark = ConfigThemeIsDark(startThemeMode, systemDark(), highContrast());
#ifdef _WIN32
        if (const SalLangDialog* warning = language.Catalog().FindDialog(IDD_COMPATIBILITY_MODE);
            warning != nullptr && Win32RunningInCompatibilityMode())
        {
            QtDialogHost dialog(*warning, QtControls(), nullptr);
            dialog.setObjectName("compatibilityMode");
            if (dialog.Execute() == 2)
                return 0;
        }
#endif
        const std::vector<QtStartupExtension*>& extensions = QtStartupExtensions();
        if (!commandLineRefused && (storedAtStart.generalPage.onlyOneInstance || commandLine.forceOnlyOneInstance) &&
            (settings == nullptr || settings->AutoImportedFrom().empty()))
        {
            if (listener && listener->HandOver(ResolvedForHandOver(commandLine), 5000))
            {
                trace_.Add("one-instance.handed-over");
                return 0;
            }
            trace_.Add("one-instance.not-taken");
        }
        QtMainFrameSpec spec = makeSpec(storedAtStart, startDark, startupContext_);
        auto frame = std::make_unique<QtMainFrame>(std::move(spec), trace_);
        const auto writeBindings = [&settings](const commands::BindingSettings& changes) {
            return settings && settings->WriteBindings(changes).success;
        };
        frame->SetBindingProfile(storedAtStart.actionBindings, storedAtStart.bindingsReadable, writeBindings);
        if (listener && !listener->PublishRoot(*frame))
        {
            qCritical("Cannot publish the active configuration profile");
            return 1;
        }
        if (listener)
            listener->Listen([&frame](const sally::cmdline::CommandLineRequest& request) {
                if (!frame || QApplication::activeModalWidget() != nullptr)
                    return false;
                QtMainClient* client = frame->MainClient();
                if (client == nullptr)
                    return false;
                bool leftActive = client->LeftPanelActive();
                std::wstring switched[2];
                SwitchedFolders(request, leftActive, switched);
                if (leftActive != client->LeftPanelActive())
                    client->ChangePanel(true);
                for (int panel = 0; panel < 2; panel++)
                    if (!switched[panel].empty())
                        client->GoToHotPath(panel, switched[panel]);
                if (request.setTitlePrefix)
                    frame->ForceTitlePrefix(request.titlePrefix);
                if (request.setMainWindowIconIndex)
                    frame->ForceMainWindowIconIndex(static_cast<int>(request.mainWindowIconIndex));
                frame->showNormal();
                frame->raise();
                frame->activateWindow();
                std::vector<bool> edits;
                for (const std::wstring& action : request.actions)
                    edits.push_back(action == L"edit");
                frame->RunStartupActions(edits);
                return true;
            });
        if (listener) listener->EndStartup();
        if (commandLineRefused)
        {
            const auto facts = MakeIdentityFacts(bootstrap_, language);
            frame->ShowError(facts.productName + L" " + facts.version + L" (" + facts.platform + L")",
                             language.String(IDS_INVALIDCMDLINE));
            return 2;
        }
        {
            std::vector<bool> edits;
            for (const std::wstring& action : commandLine.actions)
                edits.push_back(action == L"edit");
            frame->RunStartupActions(edits);
            if (settings != nullptr)
            {
                std::vector<std::wstring> now = removeOldRoots;
                now.erase(std::remove(now.begin(), now.end(), settings->AutoImportedFrom()), now.end());
                settings->DeleteOldConfigurations(now);
            }
        }
        if (!importError.empty())
        {
            std::fprintf(stderr, "%s\n", QString::fromStdWString(importError).toUtf8().constData());
            frame->ShowError(language.String(IDS_ERRORTITLE), importError);
        }
        if (settings != nullptr)
        {
            frame->SetSaveConfiguration([&settings, &stored, &frame] { return SaveMainSettings(*settings, stored, *frame); });
            frame->SetUpdateFeedUrl([&settings] { return settings ? settings->UpdateFeedUrl() : std::wstring(); });
            frame->SetSupporterState([&settings] { return settings ? settings->SupporterState() : Sally::Supporter::Preferences(); });
            frame->SetSupporterWrite([&settings](const Sally::Supporter::Preferences& state, unsigned fields) { return settings && settings->WriteSupporterState(state, fields); });
            frame->SetExportConfiguration([&settings](const std::wstring& file, bool clearKey, bool& readFailed) {
                return settings->Export(file, clearKey, readFailed);
            });
            if (!settings->AutoImportedFrom().empty())
                frame->SetAfterPluginsStarted([this, &language, &settings, &exitWithoutSaving](
                                                  const sally::plugins::MissingPlugins& missing) {
                    if (!missing.any())
                    {
                        settings->DeleteOldConfigurations({settings->AutoImportedFrom()});
                        return;
                    }
                    std::wstring names = missing.names;
                    if (missing.skipped > 0)
                    {
                        std::wstring more = language.String(IDS_NUMOFSKIPPEDPLUGINNAMES);
                        const size_t n = more.find(L"%d");
                        if (n != std::wstring::npos)
                            more.replace(n, 2, std::to_wstring(missing.skipped));
                        names += more;
                    }
                    std::wstring text = language.String(IDS_NOTALLPLUGINSCFGIMPORTED);
                    const size_t at = text.find(L"%s");
                    if (at != std::wstring::npos)
                        text.replace(at, 2, names);
                    const auto facts = MakeIdentityFacts(bootstrap_, language);
                    QtSallyMessageBoxSpec spec;
                    spec.title = facts.productName + L" " + facts.version + L" (" + facts.platform + L")";
                    spec.text = text;
                    spec.type = SallyBoxOkCancel;
                    spec.icon = QtSystemIcon::Hand;
                    QtSallyMessageBox box(language.Catalog(), spec, QtControls(), nullptr);
                    box.setObjectName(QStringLiteral("messageBox"));
                    if (box.Execute() != SallyBoxIdOk)
                    {
                        exitWithoutSaving = true;
                        settings->UndoAutoImport();
                        QCoreApplication::exit(0);
                    }
                });
        }
        trace_.Add("frame.created");
        if (!frame->FinalizeBeforeShow(bootstrap_))
        {
            trace_.Add("frame.finalize.failed");
            return 1;
        }
        if (!frame->Show(bootstrap_))
        {
            trace_.Add("frame.show.failed");
            return 1;
        }
        if (QtPasswordManager().Damaged())
            QtMessageBox::Start(language.String(IDS_ERRORLOADCONFIG), language.String(IDS_MASTERPASSWORD_STORE_DAMAGED),
                                QtSystemIcon::Exclamation, QtControls(), frame.get());
        {
            const auto facts = MakeIdentityFacts(bootstrap_, language);
            const std::wstring versionTitle = facts.productName + L" " + facts.version + L" (" + facts.platform + L")";
            const std::wstring missing = language.String(IDS_SALMON_NOT_RUNNING);
            bootstrap_.NotifyCrashReporterLanguage(languageLoaded, versionTitle, missing);
            bootstrap_.CheckCrashReports(versionTitle, missing);
        }
        frame->ReportUpdateResult();
        if (settings != nullptr)
        {
            frame->StartScheduledUpdateCheck(
                storedAtStart.generalPage.updateCheckMode,
                [&settings](const wchar_t* name) { return settings ? settings->UpdateTime(name) : std::uint64_t{0}; },
                [&settings](const wchar_t* name, std::uint64_t value) {
                    if (settings)
                        settings->SetUpdateTime(name, value);
                });
        }

        bool runsEventLoop = true;
        for (QtStartupExtension* extension : extensions)
        {
            extension->AfterShow(*frame, trace_);
            runsEventLoop &= extension->RunsEventLoop();
        }

#ifndef _WIN32
        if (runsEventLoop) QtOpenDiagnosticReports(language.Catalog(), frame.get(), {}, true);
#endif

        const QtStartupContext rebuildContext = startupContext_.WithoutOverrides();
        int themeMode = storedAtStart.appearancePage.themeMode;
        bool frameDark = startDark;
        std::function<void(bool)> rebuild;
        std::function<void(QtMainFrame&)> watchTheme = [&](QtMainFrame& f) {
            f.SetThemeModeChanged([&](int mode) {
                themeMode = mode;
                const bool dark = ConfigThemeIsDark(mode, systemDark(), highContrast());
                if (dark != frameDark || f.ColorsChangedPending())
                    rebuild(dark);
            });
        };
        rebuild = [&](bool dark)
        {
            const auto children = frame->findChildren<QWidget*>(QString(), Qt::FindDirectChildrenOnly);
            const bool busy = std::any_of(children.begin(), children.end(), [](const QWidget* w)
                                          { return w->isWindow() && w->isVisible() &&
                                                   (w->objectName() == QLatin1String("viewer") || w->objectName() == QLatin1String("findWindow") ||
                                                    w->objectName() == QLatin1String("pluginsManager") || w->objectName() == QLatin1String("archiverScan")); });
            if (busy)
            {
                trace_.Add("frame.theme.rebuild.waits");
                QTimer::singleShot(500, frame.get(), [&rebuild, &frameDark, &themeMode, &frame, systemDark, highContrast] {
                    const bool want = ConfigThemeIsDark(themeMode, systemDark(), highContrast());
                    if (want != frameDark || frame->ColorsChangedPending())
                        rebuild(want);
                });
                return;
            }
            trace_.Add(dark ? "frame.theme.rebuild:dark" : "frame.theme.rebuild:light");
            QtMainSettings now = CollectMainSettings(storedAtStart, *frame);
            QtMainFrameSpec next = makeSpec(now, dark, rebuildContext);
            if (now.window)
            {
                const SalConfigRect& at = now.window->normal;
                next.normalRect = {at.left, at.top, at.right, at.bottom};
                next.usePhysicalNormalRect = true;
            }
            if (const QtMainClient* client = frame->MainClient())
            {
                next.client.splitPosition = client->SplitPosition();
            }
            const QRect geometry = frame->geometry();
            const bool maximized = frame->isMaximized();
            const QtMainFrame::PanelsState panels = frame->PanelsNow();
            auto fresh = std::make_unique<QtMainFrame>(std::move(next), trace_);
            if (listener && !listener->PublishRoot(*fresh))
            {
                qCritical("Cannot publish the active configuration profile on the rebuilt frame");
                return;
            }
            fresh->SetBindingProfile(frame->AppliedBindings(),storedAtStart.bindingsReadable,writeBindings);
            if (settings != nullptr)
            {
                fresh->SetSaveConfiguration([&settings, &stored, &frame] { return SaveMainSettings(*settings, stored, *frame); });
                fresh->SetUpdateFeedUrl([&settings] { return settings ? settings->UpdateFeedUrl() : std::wstring(); });
            fresh->SetSupporterState([&settings] { return settings ? settings->SupporterState() : Sally::Supporter::Preferences(); });
            fresh->SetSupporterWrite([&settings](const Sally::Supporter::Preferences& state, unsigned fields) { return settings && settings->WriteSupporterState(state, fields); });
            fresh->SetExportConfiguration([&settings](const std::wstring& file, bool clearKey, bool& readFailed) {
                    return settings->Export(file, clearKey, readFailed);
                });
            }
            if (!fresh->FinalizeBeforeShow(bootstrap_))
            {
                trace_.Add("frame.theme.rebuild.failed");
                return;
            }
            fresh->setGeometry(geometry);
            if (!fresh->Show(bootstrap_))
            {
                trace_.Add("frame.theme.rebuild.failed");
                return;
            }
            if (maximized)
                fresh->showMaximized();
            fresh->RestorePanels(panels);
            watchTheme(*fresh);
            QtMainFrame* old = frame.release();
            frame = std::move(fresh);
            frameDark = dark;
            for (QtStartupExtension* extension : extensions)
                extension->AfterRebuild(*frame, trace_);
            old->hide();
            old->deleteLater();
            frame->activateWindow();
            frame->raise();
            if (!maximized)
                frame->setGeometry(geometry);
            trace_.Add("frame.theme.rebuilt");
        };
        watchTheme(*frame);
        QObject::connect(QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged, &application, [&](Qt::ColorScheme) {
            if (startupContext_.ThemeGiven() && themeMode == storedAtStart.appearancePage.themeMode)
                return;
            const bool dark = ConfigThemeIsDark(themeMode, systemDark(), highContrast());
            if (dark != frameDark)
                QTimer::singleShot(0, frame.get(), [&rebuild, dark] { rebuild(dark); });
        });

        trace_.Add("eventloop.enter");
        exitCode = runsEventLoop ? application.exec() : 0;
        for (QtStartupExtension* extension : extensions)
            exitCode = extension->ExitCode(exitCode);
        trace_.Add("eventloop.exit:" + std::to_string(exitCode));
        if (settings != nullptr && !exitWithoutSaving && SaveOnExit(stored, *frame))
        {
            for (;;)
            {
                const auto saved = SaveMainSettings(*settings, stored, *frame);
                if (saved.success) break;
                const auto reason = QtPlatformErrorText(saved.errorCode);
                qCritical("Could not save configuration at exit: %s", qPrintable(QString::fromStdWString(reason)));
                if (runsEventLoop)
                {
                    QtMessageBox retry(language.String(IDS_ERRORSAVECONFIG), reason, QtSystemIcon::Exclamation, QtControls(), nullptr, QtMessageBoxButtons::RetryCancel);
                    if (retry.Execute() == 4  ) continue;
                }
                exitCode = 1;
                break;
            }
        }
        frame.reset();
        trace_.Add("application.destroy.begin");
    }
    trace_.Add("application.destroyed");
    return exitCode;
}
}
