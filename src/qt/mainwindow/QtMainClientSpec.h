// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "QtTabPreferences.h"
#include "common/CommandShellSettings.h"

#include "common/find/FindIgnore.h"
#include "common/find/FindPreset.h"

#include "common/PaneCompareDirs.h"
#include "common/PaneFileList.h"
#include "common/ConfigGeneral.h"
#include "common/ConfigHistory.h"
#include "common/ConfigConfirmations.h"
#include "common/ConfigRecycle.h"
#include "common/ConfigDrives.h"
#include "common/RunPolicies.h"
#include "common/ConfigPanels.h"
#include "common/PathModel.h"
#include "common/PanelTabs.h"
#include "common/PaneColumnText.h"
#include "common/PaneCopyOptions.h"
#include "common/PaneFilterSetting.h"
#include "common/PaneTypeText.h"
#include "common/ui/ViewTemplates.h"
#include "common/ui/MainWindowBars.h"
#include "common/PackerConfig.h"

#include <array>
#include <optional>
#include <string>
#include <utility>
#include <vector>

class CLanguageCatalog;

namespace sally::qt
{
constexpr int NativeDefaultEditLineHeight96 = 22;
constexpr int NativeDefaultBottomToolBarHeight96 = 19;
constexpr int NativeDefaultStatusLineHeight96 = 18;

struct QtAccessibleNames
{
    std::wstring menuBar, open, splitBar, leftPanel, rightPanel, directoryLine, fileList, informationLine;
    std::wstring freeSpaceTooltip, zoomTooltip, press;
    std::wstring trimDragPath, hiddenFiles, hiddenDirs, hiddenBoth;
    std::wstring driveTooltip;
    std::wstring sortedAscending, sortedDescending;
    std::wstring bottomToolBar;
    std::wstring selectedFiles, selectedDirs, selectedBoth, selectedBytesFiles, selectedBytesDirs, selectedBytesBoth;
    std::wstring noItems;
};

struct QtBottomBarSpec
{
    bool visible = true;
    std::vector<std::vector<std::wstring>> rows;
    struct Key
    {
        std::wstring label;
        bool unavailable = false;
        std::wstring description;
        std::wstring shortcut;
    };
    std::vector<Key> keys;
    std::vector<std::wstring> tooltips;
};

struct QtTabSession
{
    std::vector<tabs::TabRecord> records;
    size_t active = 0;
    bool preserveStored = false;
};

struct QtPanelSpec
{
    bool directoryLine = true;
    bool statusLine = true;
    bool headerLine = true;
    int directoryLineHeight = 0;
    int statusLineHeight = NativeDefaultStatusLineHeight96;
};

struct QtDirectoryLineContent
{
    bool textAssigned = false;
    std::wstring text;
    int rootChars = 0;
    PathFlavor flavor = PathFlavor::Windows;
    std::wstring size;
    int hiddenFiles = 0;
    int hiddenDirs = 0;
    int pathChars = -1;
    std::vector<int> parts;
};

struct QtHeaderColumns
{
    struct Column
    {
        std::wstring label;
        int width = 0;
        bool fixedWidth = false;
        bool sortable = true;
        bool sorted = false;
        bool extInside = false;
        int sortType = -1;
        int standard = -1;
    };
    std::vector<Column> columns;
    std::wstring extLabel;
    bool extSorted = false;
    bool reverse = false;
};

inline QtHeaderColumns HeaderColumnsSortedBy(QtHeaderColumns header, int sortType, bool reverse)
{
    for (QtHeaderColumns::Column& c : header.columns)
        c.sorted = c.sortType == sortType;
    header.extSorted = sortType == 1;
    header.reverse = reverse;
    return header;
}

struct QtFileListRows
{
    struct Row
    {
        std::wstring name;
        std::vector<std::wstring> cells;
    };
    std::vector<Row> rows;
    int focused = 0;
    std::vector<std::wstring> info;
};

struct QtCommandLineSpec
{
    bool visible = true;
    std::string comboButtonFile;
    bool focused = false;
    bool closeShell = false;
    bool enableHistory = true;
};

struct QtFindKept
{
    std::vector<find::FindPreset> presets;
    bool presetsReadable = true;
    bool managing = false;
    std::uint64_t revision = 0;
    std::vector<std::wstring> namedHistory, lookInHistory, grepHistory;
    int fileTypeMode = 0;
    bool searchFileContent = false;
    bool confirmCloseFind = true, confirmStopFind = true;
    bool showErrors = false, fullRowSelect = false;
    bool placed = false;
    int left = 0, top = 0, right = 0, bottom = 0;
    unsigned show = 1;
    int nameWidth = -1;
    bool ignoreKept = false;
    std::uint64_t ignoreRevision = 0;
    std::vector<sally::find::FindIgnoreEntry> ignore;
    bool sameName = true, sameSize = true, sameContent = true;
};

struct QtClientMemory
{
    std::vector<std::wstring> copyHistory;
    std::vector<std::wstring> createDirHistory;
    std::vector<std::wstring> editNewHistory;
    bool useEditNewDefault = false;
    std::wstring editNewDefault;
    std::vector<std::wstring> quickRenameHistory;
    std::vector<std::wstring> selectHistory;
    std::vector<std::wstring> filterHistory;
    std::vector<std::wstring> changeDirHistory;
    std::vector<std::wstring> commandHistory;
    std::optional<PaneCopyOptions> copyMoveDefaults;
    std::vector<std::pair<std::wstring, std::wstring>> defaultDirectories;
    QtFindKept find;
    PaneCompareDirsOptions compareDirs;
    PaneFileListKept fileList;
    std::vector<std::wstring> convertHistory;
};

struct QtMainClientSpec
{
    double splitPosition = 0.5;
    double beforeZoomSplitPosition = 0.5;
    int editLineHeight = NativeDefaultEditLineHeight96;
    int bottomToolBarHeight = NativeDefaultBottomToolBarHeight96;
    QtPanelSpec panel;
    RunPolicies runPolicies;
    QtPanelSpec rightPanel;
    QtAccessibleNames accessible;
    QtDirectoryLineContent directoryLine;
    QtHeaderColumns header;
    QtHeaderColumns rightHeader;
    QtFileListRows files;
    const CLanguageCatalog* catalog = nullptr;
    bool liveListing = false;
    std::wstring livePath;
    bool livePathAsked = false;
    std::wstring rightLivePath;
    QtDirectoryLineContent rightDirectoryLine;
    int viewTemplates[2] = {2, 2};
    QtTabSession tabSessions[2];
    bool restoreTabLocation[2] = {true, true};
    bool showTabs = true;
    tabs::Preferences tabPreferences;
    ShellTarget commandShell = Sally::ShellProfiles::DefaultTarget();
    Sally::ShellProfiles::Shortcuts shellShortcuts = Sally::ShellProfiles::EmptyShortcuts();
    int thumbnailSize = 94;
    ViewTemplates views;
    bool viewsStored = false;
    std::array<std::wstring, ViewStandardColumnsCount> columnLabels;
    PaneTypeNames typeNames;
    QtClientMemory memory;
    int sortTypes[2] = {0, 0};
    bool reverseSorts[2] = {false, false};
    PaneFilterSetting filters[2];
    std::wstring dirColumnText;
    PaneSizeUnits sizeUnits = {L"B", L"KB", L"MB", L"GB", L"TB", L"PB", L"EB"};
    bool freeSpaceRecorded = false;
    std::wstring invalidDateText;
    std::wstring datePicture, timePicture, amDesignator, pmDesignator;
    std::string folderIconFile;
    QtBottomBarSpec bottomBar;
    QtCommandLineSpec commandLine;
    bool quickRenameSelectAll = false;
    ConfigPanelsValues panels;
    ConfigHistoryValues history;
    ConfigRecycleValues recycle;
    ConfigDrivesValues drives;
    ConfigConfirmationsValues confirmations;
    struct Archivers
    {
        bool anotherPanelForPack = false;
        bool anotherPanelForUnpack = false;
        bool subdirByArchive = false;
        packers::ArchiverExecutables executables = packers::DefaultArchiverExecutables();
    } archivers;
    std::vector<std::wstring> workingDirectories;
    ConfigGeneralValues general = [] {
        ConfigGeneralValues values;
        values.updateCheckMode = 0;
        return values;
    }();
    bool minBeepWhenDone = true;
    bool leftPanelActive = true;
};
}
