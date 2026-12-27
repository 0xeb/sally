// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
// Generated from the current SDK. Unsupported services expose no capability.
#pragma once
namespace winscp::sdk {
class PluginDefaults : public CPluginInterfaceAbstract
{
public:
    void WINAPI About(HWND parent) override { (void)parent; }
    BOOL WINAPI Release(HWND parent, BOOL force) override { (void)parent; (void)force; return {}; }
    void WINAPI LoadConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry) override { (void)parent; (void)regKey; (void)registry; }
    void WINAPI SaveConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry) override { (void)parent; (void)regKey; (void)registry; }
    void WINAPI Configuration(HWND parent) override { (void)parent; }
    void WINAPI Connect(HWND parent, CSalamanderConnectAbstract* salamander) override { (void)parent; (void)salamander; }
    void WINAPI ReleasePluginDataInterface(CPluginDataInterfaceAbstract* pluginData) override { (void)pluginData; }
    CPluginInterfaceForArchiverAbstract* WINAPI GetInterfaceForArchiver() override { return {}; }
    CPluginInterfaceForViewerAbstract* WINAPI GetInterfaceForViewer() override { return {}; }
    CPluginInterfaceForMenuExtAbstract* WINAPI GetInterfaceForMenuExt() override { return {}; }
    CPluginInterfaceForFSAbstract* WINAPI GetInterfaceForFS() override { return {}; }
    CPluginInterfaceForThumbLoaderAbstract* WINAPI GetInterfaceForThumbLoader() override { return {}; }
    void WINAPI Event(int event, DWORD param) override { (void)event; (void)param; }
    void WINAPI ClearHistory(HWND parent) override { (void)parent; }
    void WINAPI AcceptChangeOnPathNotification(const wchar_t* path, BOOL includingSubdirs) override { (void)path; (void)includingSubdirs; }
    void WINAPI PasswordManagerEvent(HWND parent, int event) override { (void)parent; (void)event; }
};
class FsFactoryDefaults : public CPluginInterfaceForFSAbstract
{
public:
    CPluginFSInterfaceAbstract* WINAPI OpenFS(const wchar_t* fsName, int fsNameIndex) override { (void)fsName; (void)fsNameIndex; return {}; }
    void WINAPI CloseFS(CPluginFSInterfaceAbstract* fs) override { (void)fs; }
    void WINAPI ExecuteChangeDriveMenuItem(int panel) override { (void)panel; }
    BOOL WINAPI ChangeDriveMenuItemContextMenu(HWND parent, int panel, int x, int y, CPluginFSInterfaceAbstract* pluginFS, const wchar_t* pluginFSName, int pluginFSNameIndex, BOOL isDetachedFS, BOOL& refreshMenu, BOOL& closeMenu, int& postCmd, void*& postCmdParam) override { (void)parent; (void)panel; (void)x; (void)y; (void)pluginFS; (void)pluginFSName; (void)pluginFSNameIndex; (void)isDetachedFS; (void)refreshMenu; (void)closeMenu; (void)postCmd; (void)postCmdParam; return {}; }
    void WINAPI ExecuteChangeDrivePostCommand(int panel, int postCmd, void* postCmdParam) override { (void)panel; (void)postCmd; (void)postCmdParam; }
    void WINAPI ExecuteOnFS(int panel, CPluginFSInterfaceAbstract* pluginFS, const wchar_t* pluginFSName, int pluginFSNameIndex, CFileData& file, int isDir) override { (void)panel; (void)pluginFS; (void)pluginFSName; (void)pluginFSNameIndex; (void)file; (void)isDir; }
    BOOL WINAPI DisconnectFS(HWND parent, BOOL isInPanel, int panel, CPluginFSInterfaceAbstract* pluginFS, const wchar_t* pluginFSName, int pluginFSNameIndex) override { (void)parent; (void)isInPanel; (void)panel; (void)pluginFS; (void)pluginFSName; (void)pluginFSNameIndex; return {}; }
    BOOL WINAPI ConvertPathToInternal(const wchar_t* fsName, int fsNameIndex, CSalamanderStringBuffer* fsUserPart) override { (void)fsName; (void)fsNameIndex; (void)fsUserPart; return {}; }
    BOOL WINAPI ConvertPathToExternal(const wchar_t* fsName, int fsNameIndex, CSalamanderStringBuffer* fsUserPart) override { (void)fsName; (void)fsNameIndex; (void)fsUserPart; return {}; }
    void WINAPI EnsureShareExistsOnServer(int panel, const wchar_t* server, const wchar_t* share) override { (void)panel; (void)server; (void)share; }
};
class FileSystemDefaults : public CPluginFSInterfaceAbstract
{
public:
    BOOL WINAPI GetCurrentPath(CSalamanderStringBuffer* userPart) override { (void)userPart; return {}; }
    BOOL WINAPI GetFullName(CFileData& file, int isDir, CSalamanderStringBuffer* fullName) override { (void)file; (void)isDir; (void)fullName; return {}; }
    BOOL WINAPI GetFullFSPath(HWND parent, const wchar_t* fsName, CSalamanderStringBuffer* path, BOOL& success) override { (void)parent; (void)fsName; (void)path; (void)success; return {}; }
    BOOL WINAPI GetRootPath(CSalamanderStringBuffer* userPart) override { (void)userPart; return {}; }
    BOOL WINAPI IsCurrentPath(int currentFSNameIndex, int fsNameIndex, const wchar_t* userPart) override { (void)currentFSNameIndex; (void)fsNameIndex; (void)userPart; return {}; }
    BOOL WINAPI IsOurPath(int currentFSNameIndex, int fsNameIndex, const wchar_t* userPart) override { (void)currentFSNameIndex; (void)fsNameIndex; (void)userPart; return {}; }
    BOOL WINAPI ChangePath(int currentFSNameIndex, CSalamanderStringBuffer* fsName, int fsNameIndex, const wchar_t* userPart, CSalamanderStringBuffer* cutFileName, BOOL* pathWasCut, BOOL forceRefresh, int mode) override { (void)currentFSNameIndex; (void)fsName; (void)fsNameIndex; (void)userPart; (void)cutFileName; (void)pathWasCut; (void)forceRefresh; (void)mode; return {}; }
    BOOL WINAPI ListCurrentPath(CSalamanderDirectoryAbstract* dir, CPluginDataInterfaceAbstract*& pluginData, int& iconsType, BOOL forceRefresh) override { (void)dir; (void)pluginData; (void)iconsType; (void)forceRefresh; return {}; }
    BOOL WINAPI TryCloseOrDetach(BOOL forceClose, BOOL canDetach, BOOL& detach, int reason) override { (void)forceClose; (void)canDetach; (void)detach; (void)reason; return {}; }
    void WINAPI Event(int event, DWORD param) override { (void)event; (void)param; }
    void WINAPI ReleaseObject(HWND parent) override { (void)parent; }
    DWORD WINAPI GetSupportedServices() override { return {}; }
    BOOL WINAPI GetChangeDriveOrDisconnectItem(const wchar_t* fsName, wchar_t*& title, HICON& icon, BOOL& destroyIcon) override { (void)fsName; (void)title; (void)icon; (void)destroyIcon; return {}; }
    HICON WINAPI GetFSIcon(BOOL& destroyIcon) override { (void)destroyIcon; return {}; }
    void WINAPI GetDropEffect(const wchar_t* srcFSPath, const wchar_t* tgtFSPath, DWORD allowedEffects, DWORD keyState, DWORD* dropEffect) override { (void)srcFSPath; (void)tgtFSPath; (void)allowedEffects; (void)keyState; (void)dropEffect; }
    void WINAPI GetFSFreeSpace(CQuadWord* retValue) override { (void)retValue; }
    BOOL WINAPI GetNextDirectoryLineHotPath(const wchar_t* text, int pathLen, int& offset) override { (void)text; (void)pathLen; (void)offset; return {}; }
    BOOL WINAPI CompleteDirectoryLineHotPath( CSalamanderStringBuffer* path) override { (void)path; return {}; }
    BOOL WINAPI GetPathForMainWindowTitle( const wchar_t* fsName, int mode, CSalamanderStringBuffer* buf) override { (void)fsName; (void)mode; (void)buf; return {}; }
    void WINAPI ShowInfoDialog(const wchar_t* fsName, HWND parent) override { (void)fsName; (void)parent; }
    BOOL WINAPI ExecuteCommandLine(HWND parent, CSalamanderStringBuffer* command, int& selFrom, int& selTo) override { (void)parent; (void)command; (void)selFrom; (void)selTo; return {}; }
    BOOL WINAPI QuickRename(const wchar_t* fsName, int mode, HWND parent, CFileData& file, BOOL isDir, CSalamanderStringBuffer* newName, BOOL& cancel) override { (void)fsName; (void)mode; (void)parent; (void)file; (void)isDir; (void)newName; (void)cancel; return {}; }
    void WINAPI AcceptChangeOnPathNotification(const wchar_t* fsName, const wchar_t* path, BOOL includingSubdirs) override { (void)fsName; (void)path; (void)includingSubdirs; }
    BOOL WINAPI CreateDir(const wchar_t* fsName, int mode, HWND parent, CSalamanderStringBuffer* newName, BOOL& cancel) override { (void)fsName; (void)mode; (void)parent; (void)newName; (void)cancel; return {}; }
    void WINAPI ViewFile(const wchar_t* fsName, HWND parent, CSalamanderForViewFileOnFSAbstract* salamander, CFileData& file) override { (void)fsName; (void)parent; (void)salamander; (void)file; }
    BOOL WINAPI Delete(const wchar_t* fsName, int mode, HWND parent, int panel, int selectedFiles, int selectedDirs, BOOL& cancelOrError) override { (void)fsName; (void)mode; (void)parent; (void)panel; (void)selectedFiles; (void)selectedDirs; (void)cancelOrError; return {}; }
    BOOL WINAPI CopyOrMoveFromFS(BOOL copy, int mode, const wchar_t* fsName, HWND parent, int panel, int selectedFiles, int selectedDirs, CSalamanderStringBuffer* targetPath, BOOL& operationMask, BOOL& cancelOrHandlePath, HWND dropTarget) override { (void)copy; (void)mode; (void)fsName; (void)parent; (void)panel; (void)selectedFiles; (void)selectedDirs; (void)targetPath; (void)operationMask; (void)cancelOrHandlePath; (void)dropTarget; return {}; }
    BOOL WINAPI CopyOrMoveFromDiskToFS(BOOL copy, int mode, const wchar_t* fsName, HWND parent, const wchar_t* sourcePath, SalEnumSelection2 next, void* nextParam, int sourceFiles, int sourceDirs, CSalamanderStringBuffer* targetPath, BOOL* invalidPathOrCancel) override { (void)copy; (void)mode; (void)fsName; (void)parent; (void)sourcePath; (void)next; (void)nextParam; (void)sourceFiles; (void)sourceDirs; (void)targetPath; (void)invalidPathOrCancel; return {}; }
    BOOL WINAPI ChangeAttributes(const wchar_t* fsName, HWND parent, int panel, int selectedFiles, int selectedDirs) override { (void)fsName; (void)parent; (void)panel; (void)selectedFiles; (void)selectedDirs; return {}; }
    void WINAPI ShowProperties(const wchar_t* fsName, HWND parent, int panel, int selectedFiles, int selectedDirs) override { (void)fsName; (void)parent; (void)panel; (void)selectedFiles; (void)selectedDirs; }
    void WINAPI ContextMenu(const wchar_t* fsName, HWND parent, int menuX, int menuY, int type, int panel, int selectedFiles, int selectedDirs) override { (void)fsName; (void)parent; (void)menuX; (void)menuY; (void)type; (void)panel; (void)selectedFiles; (void)selectedDirs; }
    BOOL WINAPI HandleMenuMsg(UINT uMsg, WPARAM wParam, LPARAM lParam, LRESULT* plResult) override { (void)uMsg; (void)wParam; (void)lParam; (void)plResult; return {}; }
    BOOL WINAPI OpenFindDialog(const wchar_t* fsName, int panel) override { (void)fsName; (void)panel; return {}; }
    void WINAPI OpenActiveFolder(const wchar_t* fsName, HWND parent) override { (void)fsName; (void)parent; }
    void WINAPI GetAllowedDropEffects(int mode, const wchar_t* tgtFSPath, DWORD* allowedEffects) override { (void)mode; (void)tgtFSPath; (void)allowedEffects; }
    BOOL WINAPI GetNoItemsInPanelText( CSalamanderStringBuffer* textBuf) override { (void)textBuf; return {}; }
    void WINAPI ShowSecurityInfo(HWND parent) override { (void)parent; }
};
class MenuDefaults : public CPluginInterfaceForMenuExtAbstract
{
public:
    DWORD WINAPI GetMenuItemState(int id, DWORD eventMask) override { (void)id; (void)eventMask; return {}; }
    BOOL WINAPI ExecuteMenuItem(CSalamanderForOperationsAbstract* salamander, HWND parent, int id, DWORD eventMask) override { (void)salamander; (void)parent; (void)id; (void)eventMask; return {}; }
    BOOL WINAPI HelpForMenuItem(HWND parent, int id) override { (void)parent; (void)id; return {}; }
    void WINAPI BuildMenu(HWND parent, CSalamanderBuildMenuAbstract* salamander) override { (void)parent; (void)salamander; }
};
class FileDataDefaults : public CPluginDataInterfaceAbstract
{
public:
    BOOL WINAPI CallReleaseForFiles() override { return {}; }
    BOOL WINAPI CallReleaseForDirs() override { return {}; }
    void WINAPI ReleasePluginData(CFileData& file, BOOL isDir) override { (void)file; (void)isDir; }
    void WINAPI GetFileDataForUpDir(const wchar_t* archivePath, CFileData& upDir) override { (void)archivePath; (void)upDir; }
    BOOL WINAPI GetFileDataForNewDir(const wchar_t* dirName, CFileData& dir) override { (void)dirName; (void)dir; return {}; }
    HIMAGELIST WINAPI GetSimplePluginIcons(int iconSize) override { (void)iconSize; return {}; }
    BOOL WINAPI HasSimplePluginIcon(CFileData& file, BOOL isDir) override { (void)file; (void)isDir; return {}; }
    HICON WINAPI GetPluginIcon(const CFileData* file, int iconSize, BOOL& destroyIcon) override { (void)file; (void)iconSize; (void)destroyIcon; return {}; }
    int WINAPI CompareFilesFromFS(const CFileData* file1, const CFileData* file2) override { (void)file1; (void)file2; return {}; }
    void WINAPI SetupView(BOOL leftPanel, CSalamanderViewAbstract* view, const wchar_t* archivePath, const CFileData* upperDir) override { (void)leftPanel; (void)view; (void)archivePath; (void)upperDir; }
    void WINAPI ColumnFixedWidthShouldChange(BOOL leftPanel, const CColumn* column, int newFixedWidth) override { (void)leftPanel; (void)column; (void)newFixedWidth; }
    void WINAPI ColumnWidthWasChanged(BOOL leftPanel, const CColumn* column, int newWidth) override { (void)leftPanel; (void)column; (void)newWidth; }
    BOOL WINAPI GetInfoLineContent(int panel, const CFileData* file, BOOL isDir, int selectedFiles, int selectedDirs, BOOL displaySize, const CQuadWord& selectedSize, CSalamanderStringBuffer* buffer, CSalamanderTextRangeBuffer* hotTexts) override { (void)panel; (void)file; (void)isDir; (void)selectedFiles; (void)selectedDirs; (void)displaySize; (void)selectedSize; (void)buffer; (void)hotTexts; return {}; }
    BOOL WINAPI CanBeCopiedToClipboard() override { return {}; }
    BOOL WINAPI GetByteSize(const CFileData* file, BOOL isDir, CQuadWord* size) override { (void)file; (void)isDir; (void)size; return {}; }
    BOOL WINAPI GetLastWriteDate(const CFileData* file, BOOL isDir, SYSTEMTIME* date) override { (void)file; (void)isDir; (void)date; return {}; }
    BOOL WINAPI GetLastWriteTime(const CFileData* file, BOOL isDir, SYSTEMTIME* time) override { (void)file; (void)isDir; (void)time; return {}; }
};
} // namespace winscp::sdk
