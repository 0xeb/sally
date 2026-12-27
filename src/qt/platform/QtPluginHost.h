// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/ui/IconPixels.h"
#include "common/unicode/WideTextRange.h"
#include "common/ThumbnailMaker.h"
#include "common/ArchiveTree.h"
#include "common/ConfigArchiveAssociations.h"
#include "common/ConfigConfirmations.h"
#include "common/ConfigDrives.h"
#include "common/ConfigGeneral.h"
#include "common/ConfigHistory.h"
#include "common/ConfigPanels.h"
#include "common/ConfigRecycle.h"
#include "common/PackerConfig.h"
#include "common/PluginRecordsConfig.h"
#include "common/PasswordManagerState.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class QRect;

namespace sally::security
{
class CredentialSession;
}
namespace sally::viewer
{
struct CodeTableSet;
}

namespace sally::qt
{
std::optional<std::uint32_t>& QtPluginCurrentColor(int salcol);

struct QtPluginPanelItem
{
    std::wstring name, dosName;
    std::size_t extOffset = 0;
    bool dir = false, selected = false;
    std::uint64_t size = 0, lastWrite = 0;
    std::uint32_t attributes = 0;
};
struct QtPluginPanelState
{
    std::wstring path;
    std::size_t archiveOffset = std::wstring::npos;
    bool pluginFs = false;
    int focused = -1;
    bool focusedUpDir = false;
    std::vector<QtPluginPanelItem> items;
    bool left = false;
    std::wstring filter;
    std::wstring lastDisk;
};

class QtPluginSafeWaitWindow
{
public:
    virtual ~QtPluginSafeWaitWindow() = default;
    virtual void SetText(const std::wstring&) = 0;
    virtual void Show(bool) = 0;
    virtual bool ClosePressed() const = 0;
};

class QtPluginProgressWindow
{
public:
    virtual ~QtPluginProgressWindow() = default;
    virtual void SetLines(const std::vector<std::wstring>& lines) = 0;
    virtual void SetProgress(int bar, int permille) = 0;
    virtual void EnableCancel(bool enable) = 0;
    virtual bool Cancelled() const = 0;
    virtual void Pump() = 0;
    virtual std::uintptr_t NativeHandle() const { return 0; }
};

struct QtPluginColumn
{
    int standard = -1;
    std::wstring name, description;
    bool leftAlignment = false, sortable = false, fixedWidth = false;
    int width = 0;
    std::uint32_t customData = 0;
    std::uintptr_t getText = 0;
};

class QtPluginPanelView
{
public:
    virtual ~QtPluginPanelView() = default;
    virtual std::vector<QtPluginColumn> Setup(bool leftPanel, bool detailed, const std::vector<QtPluginColumn>& columns) const = 0;
    virtual std::wstring Text(const QtPluginColumn& column, const std::wstring& name, bool directory, bool upDir) const = 0;
    virtual void WidthChanged(bool leftPanel, const QtPluginColumn& column, int width, bool fixed) const = 0;
    virtual bool Icon(const std::wstring& name, bool directory, int size, SalIconPixels& icon) const
    {
        (void)name, (void)directory, (void)size, (void)icon;
        return false;
    }
    virtual bool IconsWanted() const { return false; }
    virtual bool LoadNextIcon() const { return false; }
    virtual bool InfoLine(bool leftPanel, const std::wstring& name, bool directory, bool upDir, int files, int dirs, bool sizeKnown,
                          std::uint64_t size, std::wstring& text, std::vector<sally::unicode::WideTextRange>& hot) const
    {
        (void)leftPanel, (void)name, (void)directory, (void)upDir, (void)files, (void)dirs, (void)sizeKnown, (void)size, (void)text, (void)hot;
        return false;
    }
};

struct QtPluginMenuRow
{
    std::wstring text;
    bool separator = false;
    bool submenu = false;
    bool unavailable = false;
    bool checked = false;
    bool radio = false;
    bool isDefault = false;
    int imageIndex = -1;
    SalIconPixels icon;
    unsigned id = 0;
    std::vector<QtPluginMenuRow> children;
};

struct QtPluginConfiguration
{
    ConfigGeneralValues general;
    ConfigPanelsValues panels;
    ConfigHistoryValues history;
    ConfigRecycleValues recycle;
    ConfigDrivesValues drives;
    ConfigConfirmationsValues confirmations;
    bool singleClick = false;
    bool alwaysOnTop = false;
    bool topToolBar = true, middleToolBar = false, bottomToolBar = true, userMenuBar = false;
    bool packToOtherPanel = false, unpackToOtherPanel = false, unpackToSubfolder = false;
    std::wstring informationLine;
    std::wstring rescuePath;
};

struct QtPluginHostServices
{
    std::function<QtPluginConfiguration()> configuration;
    plugins::ConfigurationStore pluginStore;
    std::function<std::shared_ptr<QtPluginSafeWaitWindow>(const std::wstring& text, const std::wstring& caption,
        int delay, bool closeButton, std::uintptr_t foreground)> safeWaitWindow;
    std::function<std::uint16_t(const std::wstring& owner, int command)> pluginKey;
    std::function<void(const std::vector<QtPluginMenuRow>& rows, const QRect& below, std::function<void(unsigned id)> chosen)>
        openMenu;
    std::function<bool(int panel, QtPluginPanelState& state)> panelState;
    std::function<std::wstring(std::uint64_t size, int mode)> diskSize;
    std::function<std::wstring(std::uint32_t id)> text;
    std::function<void(const std::wstring& folder, const std::wstring& name)> openFile;
    std::function<const sally::viewer::CodeTableSet*()> codeTables;
    std::function<std::wstring(wchar_t drive)> driveFolder;
    std::function<void(const std::wstring& text)> showError;
    std::function<bool(const std::wstring& helpFile, int request, unsigned long helpId, bool quiet)> openManual;
    std::function<bool(const std::wstring& file, const std::wstring& caption)> openViewer;
    std::function<int(const std::wstring& text, const std::wstring& title, int type)> messageBox;
    std::function<void*()> parentWindow;
    std::function<QRect(bool& maximized)> mainPlacement;
    std::function<bool(int& mode, bool& dark)> themeInfo;
    sally::passwords::PasswordManagerState* passwords = nullptr;
    std::function<sally::security::CredentialSession*()> credentials;
    std::function<bool()> askMasterPassword;
    std::function<void(bool inside)> pluginCall;
    std::function<bool(int panel, const std::wstring& fsName, const std::wstring& userPart, const std::wstring& focusName)>
        changePanelPathToPluginFS;
    std::function<std::uintptr_t(int panel)> panelPluginFS;
    std::function<int(int panel, const std::wstring& path, const std::wstring& focusName, int topIndex, bool diskOnly)> changePanelPath;
    std::function<void(int panel)> leavePluginFS;
    std::function<int(int panel, std::uintptr_t fs, const std::wstring& focusName)> attachPluginFS;
    std::function<bool(std::uintptr_t fs)> closeDetachedFS;
    std::function<void(int panel, const std::wstring& folder, const std::wstring& name)> focusName;
    std::function<void(int panel, bool force)> refreshPanelNow;
    std::function<void(int panel, int item, bool select)> selectItem;
    std::function<void(int panel, int item)> focusItem;
    std::function<int(int panel)> topItem;
    std::function<void(int panel)> workedOn;
    std::function<void(int panel)> forgetPath;
    std::function<bool(unsigned command, std::wstring& label)> commandState;
    std::function<wchar_t(int panel, bool items, int x, int y, const std::wstring& path)> networkMenu;
    std::function<void()> skipActivateRefresh;
    std::function<void()> focusSourcePanel;
    std::function<void(int panel)> storeSelection;
    std::function<std::wstring()> cacheFolder;
    std::function<bool(const std::wstring& file, bool alternate, int with)> viewCopy;
    std::function<void(int panel, bool show, bool locked, const std::wstring& tooltip)> securityIcon;
    std::function<int(int panel, const std::wstring& tooltip, int delay)> startBusy;
    std::function<bool(int number)> stopBusy;
    std::function<bool(int panel, const std::wstring& file, int& source, int& index)> viewerSource;
    std::function<int(int source)> viewerSourcePanel;
    std::function<int(int source, bool previous, bool preferSelected, const std::wstring& masks, const std::wstring& current, int& index,
                      std::wstring& file)>
        viewerStep;
    std::function<std::optional<bool>(int source, const std::wstring& file, std::optional<bool> select)> viewerSelected;
    std::function<void(const std::wstring& path, bool subfolders)> pathChanged;
    std::function<void(unsigned command)> command;
    std::function<std::vector<std::wstring>*(int id)> history;
    std::function<bool(int panel)> changePanelPathToRescuePath;
    std::function<void*(int panel)> panelPluginData;
    std::function<void(int panel)> refreshPanelPath;
    std::wstring language;
    std::function<int(void* owner, const std::wstring& text, const std::wstring& title, unsigned type)> salMessageBox;
    std::function<int(void* owner, const std::wstring& text, const std::wstring& title, unsigned flags, const std::wstring& checkText,
                      bool* checked, const std::wstring& aliases, const std::wstring& url, const std::wstring& urlText,
                      const std::function<void()>& help)>
        salMessageBoxEx;
    std::function<int(unsigned buttons, const std::wstring& file, const std::wstring& error, const std::wstring& title)> fileError;
    std::function<int(const std::wstring& name1, const std::wstring& data1, const std::wstring& name2, const std::wstring& data2,
                      bool yesNoCancel)>
        overwrite;
    std::function<int(unsigned buttons, const std::wstring& file, const std::wstring& question, const std::wstring& title)> question;
    std::function<bool(bool hidden)> confirmOverwrite;
    std::function<std::wstring(const std::wstring& file)> overwriteInfo;
    std::function<std::unique_ptr<QtPluginProgressWindow>(const std::wstring& title, bool twoBars, bool fileProgress)>
        openProgress;
    std::function<bool(const std::wstring& source, const std::wstring& target, const std::wstring& shown, const std::wstring& shownAs)>
        moveFiles;
    std::function<std::wstring(const std::wstring& variable)> archiverProgram;
};

namespace pluginfs
{
constexpr int PanelSource = 1, PanelTarget = 2, PanelLeft = 3, PanelRight = 4;
constexpr int EventOpened = 1, EventDetached = 2, EventAttached = 3, EventActivateRefresh = 4, EventPathChanged = 6;
constexpr int TryCloseChangePath = 1, TryCloseUnload = 2, TryCloseAttachFailure = 4, TryCloseUnloadDetached = 5, TryClosePluginDetached = 6;
constexpr int ChangePathRefresh = 1, ChangePathPlugin = 2, ChangePathCommand = 3;
}

struct QtPluginRecord : plugins::PluginRecordValues
{
    std::shared_ptr<const int> instance = std::make_shared<const int>(0);
    std::shared_ptr<const int> connection;
    bool loaded = false;
    bool hasMenuExt = false;
    std::wstring panelArchiverExts;
    std::wstring panelArchiverEditExts;
    bool panelArchiverConnected = false;
    std::wstring customPackerTitle, customPackerExt;
    std::wstring customUnpackerTitle, customUnpackerMasks;
    std::wstring thumbnailMasks;
    bool Dynamic() const { return (functions & plugins::FunctionDynamicMenuExt) != 0; }
};

std::optional<std::vector<archives::ArchiveAssociationLine>>& QtArchiveAssociations();

std::optional<packers::PackerList>& QtCustomPackers();
std::optional<packers::UnpackerList>& QtCustomUnpackers();

class QtPluginHost
{
public:
    explicit QtPluginHost(QtPluginHostServices services);
    ~QtPluginHost();
    QtPluginHost(const QtPluginHost&) = delete;
    QtPluginHost& operator=(const QtPluginHost&) = delete;

    static bool Available();
    void SetServices(QtPluginHostServices services);

    void Restore(std::vector<plugins::PluginRecordValues> records, int lastPluginVer, const std::wstring& removed, bool keepSorted);
    std::vector<plugins::PluginRecordValues> Records() const;
    RegistryResult SaveConfigurations(std::optional<size_t> only = {});
    int LastPluginVer() const;
    const std::wstring& RemovedPlugins() const;
    void LoadOnStart();
    void Event(int event, std::uint32_t param);
    void ClearHistory();
    bool PasswordManagerEvent(int event);
    bool UnloadAllAsking(const std::function<bool(const std::wstring& name)>& askForce);
    static std::wstring HotKeyText(std::uint32_t hotKey);
    bool PluginIcon(size_t plugin, int index, std::vector<std::uint32_t>& pixels) const;

    int InstallFromPluginsVer(const std::wstring& pluginsDirectory);
    const std::wstring& PluginsDirectory() const;
    std::wstring ModulePath(size_t index) const;
    int AddPlugins(const std::vector<std::wstring>& files);
    bool BeginManaging();
    void EndManaging();

    const std::vector<QtPluginRecord>& Plugins() const;
    std::wstring FullPath(const std::wstring& dll) const;
    bool ActionsBusy() const;

    std::uint32_t MenuItemState(size_t plugin, size_t item, std::uint32_t mask);
    bool PrepareMenu(size_t plugin, std::uint32_t skillLevel);

    bool Execute(size_t plugin, int id, std::uint32_t mask, bool& unselect);

    const plugins::PluginLastCommand& LastCommand() const;
    bool FindLastCommand(size_t& plugin, size_t& item);

    bool FindArchiver(const std::wstring& name, size_t& plugin) const;
    bool HandlesPanelArchive(size_t plugin, const std::wstring& name) const;
    bool ViewInPluginViewer(const std::wstring& path, std::optional<size_t> requested = {});
    std::vector<archives::ArchiveAssociationLine> ArchiveAssociations() const;
    bool ListArchive(size_t plugin, const std::wstring& file, archives::ArchiveTree& tree);
    std::shared_ptr<const QtPluginPanelView> PanelView(std::shared_ptr<const archives::ArchiveTree> tree, const std::wstring& file,
                                                       const std::wstring& inner);
    bool ArchiverEdits(size_t plugin, const std::wstring& name) const;
    bool UnpackArchive(size_t plugin, const std::wstring& file, const archives::ArchiveTree& tree, const std::wstring& root,
                       const std::vector<std::wstring>& names, const std::wstring& targetDir);
    bool DeleteFromArchive(size_t plugin, const std::wstring& file, const archives::ArchiveTree& tree, const std::wstring& root,
                           const std::vector<std::wstring>& names);
    bool PackToArchive(size_t plugin, const std::wstring& file, const std::wstring& root, bool move,
                       const std::wstring& sourceDir, const std::vector<std::wstring>& names);
    bool UnpackOneFile(size_t plugin, const std::wstring& file, const archives::ArchiveTree& tree,
                       const std::wstring& nameInArchive, const std::wstring& targetDir);

    struct Packer
    {
        size_t plugin = 0;
        std::wstring title, ext;
    };
    std::vector<Packer> Packers() const;
    std::vector<Packer> Unpackers() const;
#ifdef _WIN32
    bool PackWithProgram(const std::wstring& program, const std::wstring& arguments, bool ansiList, const std::wstring& file,
                         const std::wstring& sourceDir, const std::vector<std::wstring>& names);
    bool UnpackWithProgram(const std::wstring& program, const std::wstring& arguments, bool ansiList, const std::wstring& file,
                           const std::wstring& masks, const std::wstring& targetDir);
#endif
    bool UnpackWholeArchive(size_t plugin, const std::wstring& file, const std::wstring& mask, const std::wstring& targetDir,
                            bool deleteArchive, std::vector<std::wstring>& volumes);

    using FsHandle = std::uintptr_t;
    bool FindFsName(const std::wstring& fsName, size_t& plugin, int& fsNameIndex) const;
    void ExecuteChangeDriveItem(size_t plugin, int panel);
    FsHandle OpenFs(size_t plugin, const std::wstring& fsName, int& fsNameIndex);
    void FsClose(FsHandle fs);
    bool FsTryClose(FsHandle fs, bool force, int reason, bool* detach = nullptr);
    bool FsIsOurPath(FsHandle fs, int currentIndex, int fsNameIndex, const std::wstring& userPart);
    bool FsIsCurrentPath(FsHandle fs, int currentIndex, int fsNameIndex, const std::wstring& userPart);
    bool FsChangePath(FsHandle fs, int currentIndex, std::wstring& fsName, int fsNameIndex, const std::wstring& userPart,
                      int mode, bool forceRefresh, bool& cut, std::wstring& cutFile);
    bool FsList(FsHandle fs, bool forceRefresh, DiskListing& listing, bool& hasUpDir, DiskListingEntry& upDir);
    bool FsDelete(FsHandle fs, const std::wstring& fsName, int sdkPanel, int mode, int files, int dirs, bool& cancelOrError);
    bool FsQuickRename(FsHandle fs, const std::wstring& fsName, int mode, const std::wstring& name, bool isDir,
                       std::wstring& newName, bool& cancel);
    bool FsCreateDir(FsHandle fs, const std::wstring& fsName, int mode, std::wstring& newName, bool& cancel);
    bool FsChangeAttributes(FsHandle fs, const std::wstring& fsName, int sdkPanel, int files, int dirs);
    bool FsCopyOrMoveFromFs(FsHandle fs, bool copy, int mode, const std::wstring& fsName, int sdkPanel, int files,
                            int dirs, std::wstring& targetPath, bool& operationMask, bool& cancelOrHandlePath);
    bool FsCopyOrMoveFromDiskToFs(FsHandle fs, bool copy, int mode, const std::wstring& fsName,
                                  const std::wstring& sourcePath, const std::vector<std::wstring>& names, int files,
                                  int dirs, std::wstring& targetPath, bool& invalidPathOrCancel);
    bool FsConvertUserPath(FsHandle fs, const std::wstring& name, int nameIndex, std::wstring& part, bool toInternal);
    bool FsExecuteCommandLine(FsHandle fs, std::wstring& command, int& selFrom, int& selTo);
    bool FsGetFreeSpace(FsHandle fs, std::uint64_t& freeSpace);
    bool FsGetFullPath(FsHandle fs, const std::wstring& fsName, std::wstring& path, bool& success);
    bool FsCurrentPath(FsHandle fs, std::wstring& userPart);
    std::shared_ptr<const QtPluginPanelView> FsPanelView(FsHandle fs);
    void FsContextMenu(FsHandle fs, const std::wstring& fsName, int x, int y, int type, int sdkPanel, int files, int dirs);
    std::vector<int> FsPathParts(FsHandle fs, const std::wstring& text, int pathLength);
    void FsCompletePathPart(FsHandle fs, std::wstring& path);
    bool FsOpenFind(FsHandle fs, const std::wstring& fsName, int sdkPanel);
    void FsShowProperties(FsHandle fs, const std::wstring& fsName, int sdkPanel, int files, int dirs);
    void FsOpenActiveFolder(FsHandle fs, const std::wstring& fsName);
    void FsShowInfo(FsHandle fs, const std::wstring& fsName);
    bool FsTitlePath(FsHandle fs, const std::wstring& fsName, int mode, std::wstring& path);
    bool FsNoItemsText(FsHandle fs, std::wstring& text);
    bool FsIcon(FsHandle fs, SalIconPixels& icon);
    bool FsRootPath(FsHandle fs, std::wstring& userPart);
    std::uint32_t FsServices(FsHandle fs);
    void FsEvent(FsHandle fs, int event, std::uint32_t param);
    bool FsViewFile(FsHandle fs, const std::wstring& fsName, const std::wstring& name, bool alternate, int with);
    void FsSecurityInfo(FsHandle fs);
    void FsPathChanged(FsHandle fs, const std::wstring& fsName, const std::wstring& path, bool subfolders);
    void ChangeDriveItemMenu(size_t plugin, int sdkPanel, int x, int y, FsHandle fs, const std::wstring& fsName, int fsNameIndex, bool detached);
    bool FsChangeDriveItem(FsHandle fs, const std::wstring& fsName, std::wstring& title, SalIconPixels* icon = nullptr);
    bool FsDisconnect(FsHandle fs, const std::wstring& fsName, int fsNameIndex, int sdkPanel, std::uintptr_t parent);
    void FsExecute(FsHandle fs, int panel, const std::wstring& fsName, int fsNameIndex, const DiskListingEntry& item, int isDir);
    bool FsPlugin(FsHandle fs, size_t& plugin) const;

    bool ThumbnailLoaderTakes(const std::wstring& name) const;
    bool LoadThumbnail(const std::wstring& path, const std::wstring& name, int size, bool fast, ThumbnailMakerCore& maker,
                       const std::function<bool()>& cancelled) const;

    bool Test(size_t plugin);
    bool UnloadOne(size_t plugin, const std::function<bool(const std::wstring& name)>& askForce);
    bool Remove(size_t plugin, const std::function<bool(const std::wstring& name)>& askForce);
    void Move(size_t from, size_t to);
    bool KeepSorted() const;
    void SortByName();
    void ShowInBar(size_t plugin, bool visible);
    void ShowInDrive(size_t plugin, bool visible);
    bool HasConfiguration(size_t plugin) const;
    bool Configure(size_t plugin);
    bool About(size_t plugin, std::uintptr_t owner = 0);

    void UnloadAll();
    bool InPlugin() const;

private:
    struct Impl;
    void SortFrom(size_t first);
    class PanelViewImpl;
    class FsPanelViewImpl;
    std::unique_ptr<Impl> impl_;
};
}
