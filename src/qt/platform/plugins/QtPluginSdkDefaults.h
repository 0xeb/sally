// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtPluginSdk.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#endif

class CSalamanderDebugDefaults : public CSalamanderDebugAbstract
{
public:
    void WINAPI TraceI(const wchar_t* file, int line, const wchar_t* str) override {}
    void WINAPI TraceE(const wchar_t* file, int line, const wchar_t* str) override {}
    void WINAPI TraceAttachThread(HANDLE thread, unsigned tid) override {}
    void WINAPI TraceSetThreadName(const wchar_t* name) override {}
    unsigned WINAPI CallWithCallStack(unsigned(WINAPI* threadBody)(void*), void* param) override { return unsigned{}; }
    void WINAPI Push(const wchar_t* format, va_list args, CCallStackMsgContext* callStackMsgContext, BOOL doNotMeasureTimes) override {}
    void WINAPI Pop(CCallStackMsgContext* callStackMsgContext) override {}
    void WINAPI SetThreadNameInVC(const wchar_t* name) override {}
    void WINAPI SetThreadNameInVCAndTrace(const wchar_t* name) override {}
    void WINAPI TraceConnectToServer() override {}
    void WINAPI AddModuleWithPossibleMemoryLeaks(const wchar_t* fileName) override {}
};

class CSalamanderRegistryDefaults : public CSalamanderRegistryAbstract
{
public:
    BOOL WINAPI ClearKey(HKEY key) override { return BOOL{}; }
    BOOL WINAPI CreateKey(HKEY key, const wchar_t* name, HKEY& createdKey) override { return BOOL{}; }
    BOOL WINAPI OpenKey(HKEY key, const wchar_t* name, HKEY& openedKey) override { return BOOL{}; }
    void WINAPI CloseKey(HKEY key) override {}
    BOOL WINAPI DeleteKey(HKEY key, const wchar_t* name) override { return BOOL{}; }
    BOOL WINAPI GetValue(HKEY key, const wchar_t* name, DWORD type, void* buffer, DWORD bufferSize) override { return BOOL{}; }
    BOOL WINAPI SetValue(HKEY key, const wchar_t* name, DWORD type, const void* data, DWORD dataSize) override { return BOOL{}; }
    BOOL WINAPI DeleteValue(HKEY key, const wchar_t* name) override { return BOOL{}; }
    BOOL WINAPI GetSize(HKEY key, const wchar_t* name, DWORD type, DWORD& bufferSize) override { return BOOL{}; }
};

class CSalamanderConnectDefaults : public CSalamanderConnectAbstract
{
public:
    void WINAPI AddCustomPacker(const wchar_t* title, const wchar_t* defaultExtension, BOOL update) override {}
    void WINAPI AddCustomUnpacker(const wchar_t* title, const wchar_t* masks, BOOL update) override {}
    void WINAPI AddPanelArchiver(const wchar_t* extensions, BOOL edit, BOOL updateExts) override {}
    void WINAPI ForceRemovePanelArchiver(const wchar_t* extension) override {}
    void WINAPI AddViewer(const wchar_t* masks, BOOL force) override {}
    void WINAPI ForceRemoveViewer(const wchar_t* mask) override {}
    void WINAPI AddMenuItem(int iconIndex, const wchar_t* name, DWORD hotKey, int id, BOOL callGetState, DWORD state_or, DWORD state_and, DWORD skillLevel) override {}
    void WINAPI AddSubmenuStart(int iconIndex, const wchar_t* name, int id, BOOL callGetState, DWORD state_or, DWORD state_and, DWORD skillLevel) override {}
    void WINAPI AddSubmenuEnd() override {}
    void WINAPI SetChangeDriveMenuItem(const wchar_t* title, int iconIndex) override {}
    void WINAPI SetThumbnailLoader(const wchar_t* masks) override {}
    void WINAPI SetBitmapWithIcons(HBITMAP bitmap) override {}
    void WINAPI SetPluginIcon(int iconIndex) override {}
    void WINAPI SetPluginMenuAndToolbarIcon(int iconIndex) override {}
    void WINAPI SetIconListForGUI(CGUIIconListAbstract* iconList) override {}
};

class CSalamanderPluginEntryDefaults : public CSalamanderPluginEntryAbstract
{
public:
    int WINAPI GetVersion() override { return int{}; }
    HWND WINAPI GetParentWindow() override { return HWND{}; }
    CSalamanderDebugAbstract* WINAPI GetSalamanderDebug() override { return nullptr; }
    BOOL WINAPI SetBasicPluginData(const wchar_t* pluginName, DWORD functions, const wchar_t* version, const wchar_t* copyright, const wchar_t* description, const wchar_t* regKeyName, const wchar_t* extensions, const wchar_t* fsName) override { return BOOL{}; }
    CSalamanderGeneralAbstract* WINAPI GetSalamanderGeneral() override { return nullptr; }
    DWORD WINAPI GetLoadInformation() override { return DWORD{}; }
    WORD WINAPI GetCurrentSalamanderLanguageID() override { return WORD{}; }
    CSalamanderGUIAbstract* WINAPI GetSalamanderGUI() override { return nullptr; }
    CSalamanderSafeFileAbstract* WINAPI GetSalamanderSafeFile() override { return nullptr; }
    void WINAPI SetPluginHomePageURL(const wchar_t* url) override {}
    BOOL WINAPI AddFSName(const wchar_t* fsName, int* newFSNameIndex) override { return BOOL{}; }
};

class CSalamanderGeneralDefaults : public CSalamanderGeneralAbstract
{
public:
    int WINAPI ShowMessageBox(const wchar_t* text, const wchar_t* title, int type) override { return int{}; }
    int WINAPI SalMessageBox(HWND hParent, LPCWSTR lpText, LPCWSTR lpCaption, UINT uType) override { return int{}; }
    int WINAPI SalMessageBoxEx(const MSGBOXEX_PARAMS* params) override { return int{}; }
    HWND WINAPI GetMsgBoxParent() override { return HWND{}; }
    HWND WINAPI GetMainWindowHWND() override { return HWND{}; }
    void WINAPI RestoreFocusInSourcePanel() override {}
    int WINAPI DialogError(HWND parent, DWORD flags, const wchar_t* fileName, const wchar_t* error, const wchar_t* title) override { return int{}; }
    int WINAPI DialogOverwrite(HWND parent, DWORD flags, const wchar_t* fileName1, const wchar_t* fileData1, const wchar_t* fileName2, const wchar_t* fileData2) override { return int{}; }
    int WINAPI DialogQuestion(HWND parent, DWORD flags, const wchar_t* fileName, const wchar_t* question, const wchar_t* title) override { return int{}; }
    BOOL WINAPI CheckAndCreateDirectory(const wchar_t* dir, HWND parent, BOOL quiet, CSalamanderStringBuffer* errorText, CSalamanderStringBuffer* firstCreatedDir, BOOL manualCrDir) override { return BOOL{}; }
    BOOL WINAPI TestFreeSpace(HWND parent, const wchar_t* path, const CQuadWord& totalSize, const wchar_t* messageTitle) override { return BOOL{}; }
    void WINAPI GetDiskFreeSpace(CQuadWord* retValue, const wchar_t* path, CQuadWord* total) override {}
    BOOL WINAPI SalGetDiskFreeSpace(const wchar_t* path, LPDWORD lpSectorsPerCluster, LPDWORD lpBytesPerSector, LPDWORD lpNumberOfFreeClusters, LPDWORD lpTotalNumberOfClusters) override { return BOOL{}; }
    BOOL WINAPI SalGetVolumeInformation(const wchar_t* path, CSalamanderStringBuffer* rootOrCurReparsePoint, CSalamanderStringBuffer* volumeName, LPDWORD lpVolumeSerialNumber, LPDWORD lpMaximumComponentLength, LPDWORD lpFileSystemFlags, CSalamanderStringBuffer* fileSystemName) override { return BOOL{}; }
    UINT WINAPI SalGetDriveType(const wchar_t* path) override { return UINT{}; }
    BOOL WINAPI SalGetTempFileName(const wchar_t* path, const wchar_t* prefix, CSalamanderStringBuffer* tmpName, BOOL file, DWORD* err) override { return BOOL{}; }
    void WINAPI RemoveTemporaryDir(const wchar_t* dir) override {}
    BOOL WINAPI SalMoveFile(const wchar_t* srcName, const wchar_t* destName, DWORD* err) override { return BOOL{}; }
    BOOL WINAPI SalGetFileSize(HANDLE file, CQuadWord& size, DWORD& err) override { return BOOL{}; }
    void WINAPI ExecuteAssociation(HWND parent, const wchar_t* path, const wchar_t* name) override {}
    BOOL WINAPI GetTargetDirectory(HWND parent, HWND hCenterWindow, const wchar_t* title, const wchar_t* comment, CSalamanderStringBuffer* path, BOOL onlyNet, const wchar_t* initDir) override { return BOOL{}; }
    BOOL WINAPI PrepareMask(const wchar_t* src, CSalamanderStringBuffer* mask) override { return BOOL{}; }
    BOOL WINAPI AgreeMask(const wchar_t* filename, const wchar_t* mask, BOOL hasExtension) override { return BOOL{}; }
    BOOL WINAPI MaskName(const wchar_t* name, const wchar_t* mask, CSalamanderStringBuffer* maskedName) override { return BOOL{}; }
    BOOL WINAPI PrepareExtMask(const wchar_t* src, CSalamanderStringBuffer* mask) override { return BOOL{}; }
    BOOL WINAPI AgreeExtMask(const wchar_t* filename, const wchar_t* mask, BOOL hasExtension) override { return BOOL{}; }
    CSalamanderMaskGroup* WINAPI AllocSalamanderMaskGroup() override { return nullptr; }
    void WINAPI FreeSalamanderMaskGroup(CSalamanderMaskGroup* maskGroup) override {}
    void* WINAPI Alloc(int size) override { return nullptr; }
    void WINAPI Free(void* ptr) override {}
    wchar_t* WINAPI DupStr(const wchar_t* str) override { return nullptr; }
    void WINAPI GetLowerAndUpperCase(unsigned char** lowerCase, unsigned char** upperCase) override {}
    BOOL WINAPI ToLowerCase(CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI ToUpperCase(CSalamanderStringBuffer* text) override { return BOOL{}; }
    int WINAPI StrCmpEx(const wchar_t* s1, int l1, const wchar_t* s2, int l2) override { return int{}; }
    BOOL WINAPI StrICpy(const wchar_t* src, CSalamanderStringBuffer* dest) override { return BOOL{}; }
    int WINAPI StrICmp(const wchar_t* s1, const wchar_t* s2) override { return int{}; }
    int WINAPI StrICmpEx(const wchar_t* s1, int l1, const wchar_t* s2, int l2) override { return int{}; }
    int WINAPI StrNICmp(const wchar_t* s1, const wchar_t* s2, int n) override { return int{}; }
    int WINAPI MemICmp(const void* buf1, const void* buf2, int n) override { return int{}; }
    int WINAPI RegSetStrICmp(const wchar_t* s1, const wchar_t* s2) override { return int{}; }
    int WINAPI RegSetStrICmpEx(const wchar_t* s1, int l1, const wchar_t* s2, int l2, BOOL* numericalyEqual) override { return int{}; }
    int WINAPI RegSetStrCmp(const wchar_t* s1, const wchar_t* s2) override { return int{}; }
    int WINAPI RegSetStrCmpEx(const wchar_t* s1, int l1, const wchar_t* s2, int l2, BOOL* numericalyEqual) override { return int{}; }
    BOOL WINAPI GetPanelPath(int panel, CSalamanderStringBuffer* path, int* type, DWORD* archiveOrFSOffset, BOOL convertFSPathToExternal) override { return BOOL{}; }
    BOOL WINAPI GetLastWindowsPanelPath(int panel, CSalamanderStringBuffer* path) override { return BOOL{}; }
    BOOL WINAPI GetPluginFSName(CSalamanderStringBuffer* name, int fsNameIndex) override { return BOOL{}; }
    CPluginFSInterfaceAbstract* WINAPI GetPanelPluginFS(int panel) override { return nullptr; }
    CPluginDataInterfaceAbstract* WINAPI GetPanelPluginData(int panel) override { return nullptr; }
    const CFileData* WINAPI GetPanelFocusedItem(int panel, BOOL* isDir) override { return nullptr; }
    const CFileData* WINAPI GetPanelItem(int panel, int* index, BOOL* isDir) override { return nullptr; }
    const CFileData* WINAPI GetPanelSelectedItem(int panel, int* index, BOOL* isDir) override { return nullptr; }
    BOOL WINAPI GetPanelSelection(int panel, int* selectedFiles, int* selectedDirs) override { return BOOL{}; }
    int WINAPI GetPanelTopIndex(int panel) override { return int{}; }
    void WINAPI SkipOneActivateRefresh() override {}
    void WINAPI SelectPanelItem(int panel, const CFileData* file, BOOL select) override {}
    void WINAPI RepaintChangedItems(int panel) override {}
    void WINAPI SelectAllPanelItems(int panel, BOOL select, BOOL repaint) override {}
    void WINAPI SetPanelFocusedItem(int panel, const CFileData* file, BOOL partVis) override {}
    BOOL WINAPI GetFilterFromPanel(int panel, CSalamanderStringBuffer* masks) override { return BOOL{}; }
    int WINAPI GetSourcePanel() override { return int{}; }
    BOOL WINAPI GetPanelWithPluginFS(CPluginFSInterfaceAbstract* pluginFS, int& panel) override { return BOOL{}; }
    void WINAPI ChangePanel() override {}
    BOOL WINAPI NumberToStr(const CQuadWord& number, CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI PrintDiskSize(const CQuadWord& size, int mode, CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI PrintTimeLeft(const CQuadWord& secs, CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI HasTheSameRootPath(const wchar_t* path1, const wchar_t* path2) override { return BOOL{}; }
    int WINAPI CommonPrefixLength(const wchar_t* path1, const wchar_t* path2) override { return int{}; }
    BOOL WINAPI IsPathPrefix(const wchar_t* prefix, const wchar_t* path) override { return BOOL{}; }
    BOOL WINAPI IsTheSamePath(const wchar_t* path1, const wchar_t* path2) override { return BOOL{}; }
    BOOL WINAPI GetRootPath(const wchar_t* path, CSalamanderStringBuffer* root) override { return BOOL{}; }
    BOOL WINAPI CutDirectory(CSalamanderStringBuffer* path, CSalamanderStringBuffer* cutDir) override { return BOOL{}; }
    BOOL WINAPI SalPathAppend(CSalamanderStringBuffer* path, const wchar_t* name) override { return BOOL{}; }
    BOOL WINAPI SalPathAddBackslash(CSalamanderStringBuffer* path) override { return BOOL{}; }
    BOOL WINAPI SalPathRemoveBackslash(CSalamanderStringBuffer* path) override { return BOOL{}; }
    BOOL WINAPI SalPathStripPath(CSalamanderStringBuffer* path) override { return BOOL{}; }
    BOOL WINAPI SalPathRemoveExtension(CSalamanderStringBuffer* path) override { return BOOL{}; }
    BOOL WINAPI SalPathAddExtension(CSalamanderStringBuffer* path, const wchar_t* extension) override { return BOOL{}; }
    BOOL WINAPI SalPathRenameExtension(CSalamanderStringBuffer* path, const wchar_t* extension) override { return BOOL{}; }
    const wchar_t* WINAPI SalPathFindFileName(const wchar_t* path) override { return nullptr; }
    BOOL WINAPI SalGetFullName(CSalamanderStringBuffer* name, int* errTextID, const wchar_t* curDir, CSalamanderStringBuffer* nextFocus) override { return BOOL{}; }
    void WINAPI SalUpdateDefaultDir(BOOL activePrefered) override {}
    BOOL WINAPI GetGFNErrorText(int GFN, CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI GetErrorText(int err, CSalamanderStringBuffer* text) override { return BOOL{}; }
    COLORREF WINAPI GetCurrentColor(int color) override { return COLORREF{}; }
    void WINAPI FocusNameInPanel(int panel, const wchar_t* path, const wchar_t* name) override {}
    BOOL WINAPI ChangePanelPath(int panel, const wchar_t* path, int* failReason, int suggestedTopIndex, const wchar_t* suggestedFocusName, BOOL convertFSPathToInternal) override { return BOOL{}; }
    BOOL WINAPI ChangePanelPathToDisk(int panel, const wchar_t* path, int* failReason, int suggestedTopIndex, const wchar_t* suggestedFocusName) override { return BOOL{}; }
    BOOL WINAPI ChangePanelPathToArchive(int panel, const wchar_t* archive, const wchar_t* archivePath, int* failReason, int suggestedTopIndex, const wchar_t* suggestedFocusName, BOOL forceUpdate) override { return BOOL{}; }
    BOOL WINAPI ChangePanelPathToPluginFS(int panel, const wchar_t* fsName, const wchar_t* fsUserPart, int* failReason, int suggestedTopIndex, const wchar_t* suggestedFocusName, BOOL forceUpdate, BOOL convertPathToInternal) override { return BOOL{}; }
    BOOL WINAPI ChangePanelPathToDetachedFS(int panel, CPluginFSInterfaceAbstract* detachedFS, int* failReason, int suggestedTopIndex, const wchar_t* suggestedFocusName) override { return BOOL{}; }
    BOOL WINAPI ChangePanelPathToFixedDrive(int panel, int* failReason) override { return BOOL{}; }
    void WINAPI RefreshPanelPath(int panel, BOOL forceRefresh, BOOL focusFirstNewItem) override {}
    void WINAPI PostRefreshPanelPath(int panel, BOOL focusFirstNewItem) override {}
    void WINAPI PostRefreshPanelFS(CPluginFSInterfaceAbstract* modifiedFS, BOOL focusFirstNewItem) override {}
    BOOL WINAPI CloseDetachedFS(HWND parent, CPluginFSInterfaceAbstract* detachedFS) override { return BOOL{}; }
    BOOL WINAPI DuplicateAmpersands(CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI RemoveAmpersands(CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI ValidateVarString(HWND msgParent, const wchar_t* varText, int& errorPos1, int& errorPos2, const CSalamanderVarStrEntry* variables) override { return BOOL{}; }
    BOOL WINAPI ExpandVarString(HWND msgParent, const wchar_t* varText, CSalamanderStringBuffer* buffer, const CSalamanderVarStrEntry* variables, void* param, BOOL ignoreEnvVarNotFoundOrTooLong, CSalamanderTextRangeBuffer* varPlacements, BOOL detectMaxVarWidths, int* maxVarWidths, int maxVarWidthsCount) override { return BOOL{}; }
    BOOL WINAPI SetFlagLoadOnSalamanderStart(BOOL start) override { return BOOL{}; }
    void WINAPI PostUnloadThisPlugin() override {}
    BOOL WINAPI EnumInstalledModules(int* index, CSalamanderStringBuffer* module, CSalamanderStringBuffer* version) override { return BOOL{}; }
    void WINAPI CallLoadOrSaveConfiguration(BOOL load, FSalLoadOrSaveConfiguration loadOrSaveFunc, void* param) override {}
    BOOL WINAPI CopyTextToClipboard(const wchar_t* text, int textLen, BOOL showEcho, HWND echoParent) override { return BOOL{}; }
    void WINAPI PostMenuExtCommand(int id, BOOL waitForSalIdle) override {}
    BOOL WINAPI SalamanderIsNotBusy(DWORD* lastIdleTime) override { return BOOL{}; }
    void WINAPI SetPluginBugReportInfo(const wchar_t* message, const wchar_t* email) override {}
    BOOL WINAPI IsPluginInstalled(const wchar_t* pluginSPL) override { return BOOL{}; }
    BOOL WINAPI ViewFileInPluginViewer(const wchar_t* pluginSPL, CSalamanderPluginViewerData* pluginData, BOOL useCache, const wchar_t* rootTmpPath, const wchar_t* fileNameInCache, int& error) override { return BOOL{}; }
    void WINAPI PostChangeOnPathNotification(const wchar_t* path, BOOL includingSubdirs) override {}
    DWORD WINAPI SalCheckPath(BOOL echo, const wchar_t* path, DWORD err, HWND parent) override { return DWORD{}; }
    BOOL WINAPI SalCheckAndRestorePath(HWND parent, const wchar_t* path, BOOL tryNet) override { return BOOL{}; }
    BOOL WINAPI SalCheckAndRestorePathWithCut(HWND parent, std::wstring& path, BOOL& tryNet, DWORD& err, DWORD& lastErr, BOOL& pathInvalid, BOOL& cut, BOOL donotReconnect) override { return BOOL{}; }
    BOOL WINAPI SalParsePath(HWND parent, CSalamanderStringBuffer* path, int& type, BOOL& isDir, DWORD& secondPartOffset, const wchar_t* errorTitle, CSalamanderStringBuffer* nextFocus, BOOL curPathIsDiskOrArchive, const wchar_t* curPath, const wchar_t* curArchivePath, int* error) override { return BOOL{}; }
    BOOL WINAPI SalSplitWindowsPath(HWND parent, const wchar_t* title, const wchar_t* errorTitle, int selCount, CSalamanderStringBuffer* path, DWORD secondPartOffset, BOOL pathIsDir, BOOL backslashAtEnd, const wchar_t* dirName, const wchar_t* curDiskPath, CSalamanderStringBuffer* mask) override { return BOOL{}; }
    BOOL WINAPI SalSplitGeneralPath(HWND parent, const wchar_t* title, const wchar_t* errorTitle, int selCount, CSalamanderStringBuffer* path, DWORD afterRootOffset, DWORD secondPartOffset, BOOL pathIsDir, BOOL backslashAtEnd, const wchar_t* dirName, const wchar_t* curPath, CSalamanderStringBuffer* mask, CSalamanderStringBuffer* newDirs, SGP_IsTheSamePathF isTheSamePathF) override { return BOOL{}; }
    BOOL WINAPI SalRemovePointsFromPath(CSalamanderStringBuffer* afterRoot) override { return BOOL{}; }
    BOOL WINAPI GetConfigParameter(int paramID, void* buffer, int bufferSize, int* type) override { return BOOL{}; }
    BOOL WINAPI AlterFileName(const wchar_t* srcName, int format, int changedParts, BOOL isDir, CSalamanderStringBuffer* targetName) override { return BOOL{}; }
    void WINAPI CreateSafeWaitWindow(const wchar_t* message, const wchar_t* caption, int delay, BOOL showCloseButton, HWND hForegroundWnd) override {}
    void WINAPI DestroySafeWaitWindow() override {}
    void WINAPI ShowSafeWaitWindow(BOOL show) override {}
    BOOL WINAPI GetSafeWaitWindowClosePressed() override { return BOOL{}; }
    void WINAPI SetSafeWaitWindowText(const wchar_t* message) override {}
    BOOL WINAPI GetFileFromCache(const wchar_t* uniqueFileName, const wchar_t*& tmpName, HANDLE fileLock) override { return BOOL{}; }
    void WINAPI UnlockFileInCache(HANDLE fileLock) override {}
    BOOL WINAPI MoveFileToCache(const wchar_t* uniqueFileName, const wchar_t* nameInCache, const wchar_t* rootTmpPath, const wchar_t* newFileName, const CQuadWord& newFileSize, BOOL* alreadyExists) override { return BOOL{}; }
    void WINAPI RemoveOneFileFromCache(const wchar_t* uniqueFileName) override {}
    void WINAPI RemoveFilesFromCache(const wchar_t* fileNamesRoot) override {}
    BOOL WINAPI EnumConversionTables(HWND parent, int* index, const wchar_t** name, const char** table) override { return BOOL{}; }
    BOOL WINAPI GetConversionTable(HWND parent, char* table, const wchar_t* conversion) override { return BOOL{}; }
    BOOL WINAPI GetWindowsCodePage(HWND parent, CSalamanderStringBuffer* codePage) override { return BOOL{}; }
    void WINAPI RecognizeFileType(HWND parent, const char* pattern, int patternLen, BOOL forceText, BOOL* isText, CSalamanderStringBuffer* codePage) override {}
    BOOL WINAPI IsANSIText(const char* text, int textLen) override { return BOOL{}; }
    void WINAPI CallPluginOperationFromDisk(int panel, SalPluginOperationFromDisk callback, void* param) override {}
    BYTE WINAPI GetUserDefaultCharset() override { return BYTE{}; }
    CSalamanderBMSearchData* WINAPI AllocSalamanderBMSearchData() override { return nullptr; }
    void WINAPI FreeSalamanderBMSearchData(CSalamanderBMSearchData* data) override {}
    CSalamanderREGEXPSearchData* WINAPI AllocSalamanderREGEXPSearchData() override { return nullptr; }
    void WINAPI FreeSalamanderREGEXPSearchData(CSalamanderREGEXPSearchData* data) override {}
    BOOL WINAPI EnumSalamanderCommands(int* index, int* salCmd, CSalamanderStringBuffer* name, BOOL* enabled, int* type) override { return BOOL{}; }
    BOOL WINAPI GetSalamanderCommand(int salCmd, CSalamanderStringBuffer* name, BOOL* enabled, int* type) override { return BOOL{}; }
    void WINAPI PostSalamanderCommand(int salCmd) override {}
    void WINAPI SetUserWorkedOnPanelPath(int panel) override {}
    void WINAPI StoreSelectionOnPanelPath(int panel) override {}
    DWORD WINAPI UpdateCrc32(const void* buffer, DWORD count, DWORD crcVal) override { return DWORD{}; }
    CSalamanderMD5* WINAPI AllocSalamanderMD5() override { return nullptr; }
    void WINAPI FreeSalamanderMD5(CSalamanderMD5* md5) override {}
    BOOL WINAPI LookForSubTexts(CSalamanderStringBuffer* text, CSalamanderTextRangeBuffer* varPlacements) override { return BOOL{}; }
    void WINAPI WaitForESCRelease() override {}
    DWORD WINAPI GetMouseWheelScrollLines() override { return DWORD{}; }
    HWND WINAPI GetTopVisibleParent(HWND hParent) override { return HWND{}; }
    BOOL WINAPI MultiMonGetDefaultWindowPos(HWND hByWnd, POINT* p) override { return BOOL{}; }
    void WINAPI MultiMonGetClipRectByRect(const RECT* rect, RECT* workClipRect, RECT* monitorClipRect) override {}
    void WINAPI MultiMonGetClipRectByWindow(HWND hByWnd, RECT* workClipRect, RECT* monitorClipRect) override {}
    void WINAPI MultiMonCenterWindow(HWND hWindow, HWND hByWnd, BOOL findTopWindow) override {}
    BOOL WINAPI MultiMonEnsureRectVisible(RECT* rect, BOOL partialOK) override { return BOOL{}; }
    BOOL WINAPI InstallWordBreakProc(HWND hWindow) override { return BOOL{}; }
    BOOL WINAPI IsFirstInstance3OrLater() override { return BOOL{}; }
    BOOL WINAPI ExpandPluralString(const wchar_t* format, int parametersCount, const CQuadWord* parametersArray, CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI ExpandPluralFilesDirs(int files, int dirs, int mode, BOOL forDlgCaption, CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI ExpandPluralBytesFilesDirs(const CQuadWord& selectedBytes, int files, int dirs, BOOL useSubTexts, CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI GetCommonFSOperSourceDescr(int panel, int selectedFiles, int selectedDirs, const wchar_t* fileOrDirName, BOOL isDir, BOOL forDlgCaption, CSalamanderStringBuffer* sourceDescr) override { return BOOL{}; }
    BOOL WINAPI AddStrToStr(CSalamanderStringBuffer* dstText, const wchar_t* srcStr) override { return BOOL{}; }
    BOOL WINAPI SalIsValidFileNameComponent(const wchar_t* fileNameComponent) override { return BOOL{}; }
    BOOL WINAPI SalMakeValidFileNameComponent(CSalamanderStringBuffer* fileNameComponent) override { return BOOL{}; }
    BOOL WINAPI IsFileEnumSourcePanel(int srcUID, int* panel) override { return BOOL{}; }
    BOOL WINAPI GetNextFileNameForViewer(int srcUID, int* lastFileIndex, const wchar_t* lastFileName, BOOL preferSelected, BOOL onlyAssociatedExtensions, CSalamanderStringBuffer* fileName, BOOL* noMoreFiles, BOOL* srcBusy) override { return BOOL{}; }
    BOOL WINAPI GetPreviousFileNameForViewer(int srcUID, int* lastFileIndex, const wchar_t* lastFileName, BOOL preferSelected, BOOL onlyAssociatedExtensions, CSalamanderStringBuffer* fileName, BOOL* noMoreFiles, BOOL* srcBusy) override { return BOOL{}; }
    BOOL WINAPI IsFileNameForViewerSelected(int srcUID, int lastFileIndex, const wchar_t* lastFileName, BOOL* isFileSelected, BOOL* srcBusy) override { return BOOL{}; }
    BOOL WINAPI SetSelectionOnFileNameForViewer(int srcUID, int lastFileIndex, const wchar_t* lastFileName, BOOL select, BOOL* srcBusy) override { return BOOL{}; }
    BOOL WINAPI GetStdHistoryValues(int historyID, wchar_t*** historyArr, int* historyItemsCount) override { return BOOL{}; }
    void WINAPI AddValueToStdHistoryValues(wchar_t** historyArr, int historyItemsCount, const wchar_t* value, BOOL caseSensitiveValue) override {}
    void WINAPI LoadComboFromStdHistoryValues(HWND combo, wchar_t** historyArr, int historyItemsCount) override {}
    BOOL WINAPI CanUse256ColorsBitmap() override { return BOOL{}; }
    HWND WINAPI GetWndToFlash(HWND parent) override { return HWND{}; }
    void WINAPI ActivateDropTarget(HWND dropTarget, HWND progressWnd) override {}
    void WINAPI PostOpenPackDlgForThisPlugin(int delFilesAfterPacking) override {}
    void WINAPI PostOpenUnpackDlgForThisPlugin(const wchar_t* unpackMask) override {}
    HANDLE WINAPI SalCreateFileEx(const wchar_t* fileName, DWORD desiredAccess, DWORD shareMode, DWORD flagsAndAttributes, DWORD* err) override { return HANDLE{}; }
    BOOL WINAPI SalCreateDirectoryEx(const wchar_t* name, DWORD* err) override { return BOOL{}; }
    void WINAPI PanelStopMonitoring(int panel, BOOL stopMonitoring) override {}
    CSalamanderDirectoryAbstract* WINAPI AllocSalamanderDirectory(BOOL isForFS) override { return nullptr; }
    void WINAPI FreeSalamanderDirectory(CSalamanderDirectoryAbstract* salDir) override {}
    BOOL WINAPI AddPluginFSTimer(int timeout, CPluginFSInterfaceAbstract* timerOwner, DWORD timerParam) override { return BOOL{}; }
    int WINAPI KillPluginFSTimer(CPluginFSInterfaceAbstract* timerOwner, BOOL allTimers, DWORD timerParam) override { return int{}; }
    BOOL WINAPI GetChangeDriveMenuItemVisibility() override { return BOOL{}; }
    void WINAPI SetChangeDriveMenuItemVisibility(BOOL visible) override {}
    void WINAPI OleSpySetBreak(int alloc) override {}
    HICON WINAPI GetSalamanderIcon(int icon, int iconSize) override { return HICON{}; }
    BOOL WINAPI GetFileIcon(const wchar_t* path, HICON* hIcon, int iconSize, BOOL fallbackToDefIcon, BOOL defIconIsDir) override { return BOOL{}; }
    BOOL WINAPI GetFileIconFromPIDL(LPCITEMIDLIST pidl, HICON* hIcon, int iconSize, BOOL fallbackToDefIcon, BOOL defIconIsDir) override { return BOOL{}; }
    BOOL WINAPI FileExists(const wchar_t* fileName) override { return BOOL{}; }
    void WINAPI DisconnectFSFromPanel(HWND parent, int panel) override {}
    BOOL WINAPI IsArchiveHandledByThisPlugin(const wchar_t* name) override { return BOOL{}; }
    DWORD WINAPI GetIconLRFlags() override { return DWORD{}; }
    int WINAPI IsFileLink(const wchar_t* fileExtension) override { return int{}; }
    DWORD WINAPI GetImageListColorFlags() override { return DWORD{}; }
    BOOL WINAPI SafeGetOpenFileName(LPOPENFILENAME lpofn) override { return BOOL{}; }
    BOOL WINAPI SafeGetSaveFileName(LPOPENFILENAME lpofn) override { return BOOL{}; }
    void WINAPI SetHelpFileName(const wchar_t* chmName) override {}
    BOOL WINAPI OpenHtmlHelp(HWND parent, CHtmlHelpCommand command, DWORD_PTR dwData, BOOL quiet) override { return BOOL{}; }
    BOOL WINAPI PathsAreOnTheSameVolume(const wchar_t* path1, const wchar_t* path2, BOOL* resIsOnlyEstimation) override { return BOOL{}; }
    void* WINAPI Realloc(void* ptr, int size) override { return nullptr; }
    void WINAPI GetPanelEnumFilesParams(int panel, int* enumFilesSourceUID, int* enumFilesCurrentIndex) override {}
    BOOL WINAPI PostRefreshPanelFS2(CPluginFSInterfaceAbstract* modifiedFS, BOOL focusFirstNewItem) override { return BOOL{}; }
    BOOL WINAPI LoadStr(HINSTANCE module, int resID, CSalamanderStringBuffer* text) override { return BOOL{}; }
    BOOL WINAPI ChangePanelPathToRescuePathOrFixedDrive(int panel, int* failReason) override { return BOOL{}; }
    void WINAPI SetPluginIsNethood() override {}
    void WINAPI OpenNetworkContextMenu(HWND parent, int panel, BOOL forItems, int menuX, int menuY, const wchar_t* netPath, wchar_t* newlyMappedDrive) override {}
    BOOL WINAPI DuplicateBackslashes(CSalamanderStringBuffer* text) override { return BOOL{}; }
    int WINAPI StartThrobber(int panel, const wchar_t* tooltip, int delay) override { return int{}; }
    BOOL WINAPI StopThrobber(int id) override { return BOOL{}; }
    void WINAPI ShowSecurityIcon(int panel, BOOL showIcon, BOOL isLocked, const wchar_t* tooltip) override {}
    void WINAPI RemoveCurrentPathFromHistory(int panel) override {}
    BOOL WINAPI IsUserAdmin() override { return BOOL{}; }
    BOOL WINAPI IsRemoteSession() override { return BOOL{}; }
    DWORD WINAPI SalWNetAddConnection2Interactive(LPNETRESOURCE lpNetResource) override { return DWORD{}; }
    DWORD WINAPI GetMouseWheelScrollChars() override { return DWORD{}; }
    CSalamanderZLIBAbstract* WINAPI GetSalamanderZLIB() override { return nullptr; }
    CSalamanderPNGAbstract* WINAPI GetSalamanderPNG() override { return nullptr; }
    CSalamanderCryptAbstract* WINAPI GetSalamanderCrypt() override { return nullptr; }
    void WINAPI SetPluginUsesPasswordManager() override {}
    CSalamanderPasswordManagerAbstract* WINAPI GetSalamanderPasswordManager() override { return nullptr; }
    BOOL WINAPI OpenHtmlHelpForSalamander(HWND parent, CHtmlHelpCommand command, DWORD_PTR dwData, BOOL quiet) override { return BOOL{}; }
    CSalamanderBZIP2Abstract* WINAPI GetSalamanderBZIP2() override { return nullptr; }
    void WINAPI GetFocusedItemMenuPos(POINT* pos) override {}
    void WINAPI LockMainWindow(BOOL lock, HWND hToolWnd, const wchar_t* lockReason) override {}
    void WINAPI PostPluginMenuChanged() override {}
    BOOL WINAPI GetMenuItemHotKey(int id, WORD* hotKey, CSalamanderStringBuffer* hotKeyText) override { return BOOL{}; }
    LONG WINAPI SalRegQueryValue(HKEY hKey, LPCWSTR lpSubKey, LPWSTR lpData, PLONG lpcbData) override { return LONG{}; }
    LONG WINAPI SalRegQueryValueEx(HKEY hKey, LPCWSTR lpValueName, LPDWORD lpReserved, LPDWORD lpType, LPBYTE lpData, LPDWORD lpcbData) override { return LONG{}; }
    DWORD WINAPI SalGetFileAttributes(const wchar_t* fileName) override { return DWORD{}; }
    BOOL WINAPI IsPathOnSSD(const wchar_t* path) override { return BOOL{}; }
    BOOL WINAPI IsUNCPath(const wchar_t* path) override { return BOOL{}; }
    BOOL WINAPI ResolveSubsts(CSalamanderStringBuffer* resPath) override { return BOOL{}; }
    BOOL WINAPI ResolveLocalPathWithReparsePoints(const wchar_t* path, CSalamanderStringBuffer* resPath, BOOL* cutResPathIsPossible, BOOL* rootOrCurReparsePointSet, CSalamanderStringBuffer* rootOrCurReparsePoint, CSalamanderStringBuffer* junctionOrSymlinkTgt, int* linkType, CSalamanderStringBuffer* netPath) override { return BOOL{}; }
    BOOL WINAPI GetResolvedPathMountPointAndGUID(const wchar_t* path, CSalamanderStringBuffer* mountPoint, CSalamanderStringBuffer* guidPath) override { return BOOL{}; }
    BOOL WINAPI PointToLocalDecimalSeparator(CSalamanderStringBuffer* text) override { return BOOL{}; }
    void WINAPI SetPluginIconOverlays(int iconOverlaysCount, HICON* iconOverlays) override {}
    BOOL WINAPI SalGetFileSize2(const wchar_t* fileName, CQuadWord& size, DWORD* err) override { return BOOL{}; }
    BOOL WINAPI GetLinkTgtFileSize(HWND parent, const wchar_t* fileName, CQuadWord* size, BOOL* cancel, BOOL* ignoreAll) override { return BOOL{}; }
    BOOL WINAPI DeleteDirLink(const wchar_t* name, DWORD* err) override { return BOOL{}; }
    BOOL WINAPI ClearReadOnlyAttr(const wchar_t* name, DWORD attr) override { return BOOL{}; }
    BOOL WINAPI IsCriticalShutdown() override { return BOOL{}; }
    void WINAPI CloseAllOwnedEnabledDialogs(HWND parent, DWORD tid) override {}
    BOOL WINAPI GetThemeInfo(CSalamanderThemeInfo* info) override { return BOOL{}; }
    BOOL WINAPI GetConfigParameterString(int paramID, CSalamanderStringBuffer* value) override { return BOOL{}; }
};

class CSalamanderGUIDefaults : public CSalamanderGUIAbstract
{
public:
    CGUIProgressBarAbstract* WINAPI AttachProgressBar(HWND hParent, int ctrlID) override { return nullptr; }
    CGUIStaticTextAbstract* WINAPI AttachStaticText(HWND hParent, int ctrlID, DWORD flags) override { return nullptr; }
    CGUIHyperLinkAbstract* WINAPI AttachHyperLink(HWND hParent, int ctrlID, DWORD flags) override { return nullptr; }
    CGUIButtonAbstract* WINAPI AttachButton(HWND hParent, int ctrlID, DWORD flags) override { return nullptr; }
    CGUIColorArrowButtonAbstract* WINAPI AttachColorArrowButton(HWND hParent, int ctrlID, BOOL showArrow) override { return nullptr; }
    BOOL WINAPI ChangeToArrowButton(HWND hParent, int ctrlID) override { return BOOL{}; }
    CGUIMenuPopupAbstract* WINAPI CreateMenuPopup() override { return nullptr; }
    BOOL WINAPI DestroyMenuPopup(CGUIMenuPopupAbstract* popup) override { return BOOL{}; }
    CGUIMenuBarAbstract* WINAPI CreateMenuBar(CGUIMenuPopupAbstract* menu, HWND hNotifyWindow) override { return nullptr; }
    BOOL WINAPI DestroyMenuBar(CGUIMenuBarAbstract* menuBar) override { return BOOL{}; }
    BOOL WINAPI CreateGrayscaleAndMaskBitmaps(HBITMAP hSource, COLORREF transparent, HBITMAP& hGrayscale, HBITMAP& hMask) override { return BOOL{}; }
    CGUIToolBarAbstract* WINAPI CreateToolBar(HWND hNotifyWindow) override { return nullptr; }
    BOOL WINAPI DestroyToolBar(CGUIToolBarAbstract* toolBar) override { return BOOL{}; }
    void WINAPI SetCurrentToolTip(HWND hNotifyWindow, DWORD id) override {}
    void WINAPI SuppressToolTipOnCurrentMousePos() override {}
    BOOL WINAPI DisableWindowVisualStyles(HWND hWindow) override { return BOOL{}; }
    CGUIIconListAbstract* WINAPI CreateIconList() override { return nullptr; }
    BOOL WINAPI DestroyIconList(CGUIIconListAbstract* iconList) override { return BOOL{}; }
    BOOL WINAPI PrepareToolTipText(CSalamanderStringBuffer* text, BOOL stripHotKey) override { return BOOL{}; }
    void WINAPI SetSubjectTruncatedText(HWND subjectWnd, const wchar_t* subjectFormatString, const wchar_t* fileName, BOOL isDir, BOOL duplicateAmpersands) override {}
    CGUIToolbarHeaderAbstract* WINAPI AttachToolbarHeader(HWND hParent, int ctrlID, HWND hAlignWindow, DWORD buttonMask) override { return nullptr; }
    void WINAPI ArrangeHorizontalLines(HWND hWindow) override {}
    int WINAPI GetWindowFontHeight(HWND hWindow) override { return int{}; }
};

class CSalamanderSafeFileDefaults : public CSalamanderSafeFileAbstract
{
public:
    BOOL WINAPI SafeFileOpen(SAFE_FILE* file, const wchar_t* fileName, DWORD dwDesiredAccess, DWORD dwShareMode, DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes, HWND hParent, DWORD flags, DWORD* pressedButton, DWORD* silentMask) override { return BOOL{}; }
    HANDLE WINAPI SafeFileCreate(const wchar_t* fileName, DWORD dwDesiredAccess, DWORD dwShareMode, DWORD dwFlagsAndAttributes, BOOL isDir, HWND hParent, const wchar_t* srcFileName, const wchar_t* srcFileInfo, DWORD* silentMask, BOOL allowSkip, BOOL* skipped, wchar_t* skipPath, int skipPathMax, CQuadWord* allocateWholeFile, SAFE_FILE* file) override { return HANDLE{}; }
    void WINAPI SafeFileClose(SAFE_FILE* file) override {}
    BOOL WINAPI SafeFileSeek(SAFE_FILE* file, CQuadWord* distance, DWORD moveMethod, DWORD* error) override { return BOOL{}; }
    BOOL WINAPI SafeFileSeekMsg(SAFE_FILE* file, CQuadWord* distance, DWORD moveMethod, HWND hParent, DWORD flags, DWORD* pressedButton, DWORD* silentMask, BOOL seekForRead) override { return BOOL{}; }
    BOOL WINAPI SafeFileGetSize(SAFE_FILE* file, CQuadWord* fileSize, DWORD* error) override { return BOOL{}; }
    BOOL WINAPI SafeFileRead(SAFE_FILE* file, LPVOID lpBuffer, DWORD nNumberOfBytesToRead, LPDWORD lpNumberOfBytesRead, HWND hParent, DWORD flags, DWORD* pressedButton, DWORD* silentMask) override { return BOOL{}; }
    BOOL WINAPI SafeFileWrite(SAFE_FILE* file, LPVOID lpBuffer, DWORD nNumberOfBytesToWrite, LPDWORD lpNumberOfBytesWritten, HWND hParent, DWORD flags, DWORD* pressedButton, DWORD* silentMask) override { return BOOL{}; }
};

class CSalamanderForOperationsDefaults : public CSalamanderForOperationsAbstract
{
public:
    void WINAPI OpenProgressDialog(const wchar_t* title, BOOL twoProgressBars, HWND parent, BOOL fileProgress) override {}
    void WINAPI ProgressDialogAddText(const wchar_t* txt, BOOL delayedPaint) override {}
    void WINAPI ProgressSetTotalSize(const CQuadWord& totalSize1, const CQuadWord& totalSize2) override {}
    BOOL WINAPI ProgressSetSize(const CQuadWord& size1, const CQuadWord& size2, BOOL delayedPaint) override { return BOOL{}; }
    BOOL WINAPI ProgressAddSize(int size, BOOL delayedPaint) override { return BOOL{}; }
    void WINAPI ProgressEnableCancel(BOOL enable) override {}
    HWND WINAPI ProgressGetHWND() override { return HWND{}; }
    void WINAPI CloseProgressDialog() override {}
    BOOL WINAPI MoveFiles(const wchar_t* source, const wchar_t* target, const wchar_t* remapNameFrom, const wchar_t* remapNameTo) override { return BOOL{}; }
};

class CGUIIconListDefaults : public CGUIIconListAbstract
{
public:
    BOOL WINAPI Create(int imageWidth, int imageHeight, int imageCount) override { return BOOL{}; }
    BOOL WINAPI CreateFromImageList(HIMAGELIST hIL, int requiredImageSize) override { return BOOL{}; }
    BOOL WINAPI CreateFromPNG(HINSTANCE hInstance, LPCWSTR lpBitmapName, int imageWidth) override { return BOOL{}; }
    BOOL WINAPI ReplaceIcon(int index, HICON hIcon) override { return BOOL{}; }
    HICON WINAPI GetIcon(int index) override { return HICON{}; }
    BOOL WINAPI CreateFromRawPNG(const void* rawPNG, DWORD rawPNGSize, int imageWidth) override { return BOOL{}; }
    BOOL WINAPI CreateAsCopy(const CGUIIconListAbstract* iconList, BOOL grayscale) override { return BOOL{}; }
    HIMAGELIST WINAPI GetImageList() override { return HIMAGELIST{}; }
};

#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif
