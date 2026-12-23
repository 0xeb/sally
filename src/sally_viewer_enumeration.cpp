// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
// CommentsTranslationProject: TRANSLATED

#include "precomp.h"
#include "common/ui/ProgressDialogText.h"
#include "common/PaneDiskSize.h" // PrintDiskSize's text, shared with the Qt build
#include "common/SalLock.h"

#include "common/LegacyRegistryApi.h"
#include "common/commands/ViewerEnumerationSources.h"
#include <sddl.h>

#include "common/IClipboard.h"
#include "common/IFileSystem.h"
#include "ui/IPrompter.h"
#include "ui/UnicodeHistoryUtils.h"
#include "common/unicode/ShellExtensionReason.h"
#include "common/unicode/helpers.h"
#include "common/PaneColumnText.h"
#include "common/IEnvironment.h"
#include "common/fsutil.h"
#include "common/OpenFileSelection.h"
#include "cfgdlg.h"
#include "mainwnd.h"
#include "plugins.h"
#include "fileswnd.h"
#include "dialogs.h"
#include "tasklist.h"
#include "md5.h"
#include "common/StoredSelection.h"
#include "common/ShellParentParking.h"

CProgressDlgArray ProgressDlgArray; // array of disk operation dialogs (only dialogs running in their own threads)

// section for calling GetNextFileNameForViewer, GetPreviousFileNameForViewer,
// IsFileNameForViewerSelected, and SetSelectionOnFileNameForViewer
CSalLock FileNamesEnumSect;
// section for working with data tied to enumeration (FileNamesEnumSources, FileNamesEnumData,
// FileNamesEnumDone, NextRequestUID, and NextSourceUID)
CSalLock FileNamesEnumDataSect;

// array of sources for enumeration: even indexes (including zero): UID, odd indexes: HWND
TDirectArray<HWND> FileNamesEnumSources(10, 10);
// structure containing the enumeration request and results
CFileNamesEnumData FileNamesEnumData;
// the event is "signaled" once the source fills FileNamesEnumData with the result
HANDLE FileNamesEnumDone;
// next free UID of a request
int NextRequestUID = 0;
// next free UID of a source
int NextSourceUID = 0;

HWND GetWndToFlash(HWND parent)
{
    HWND mainWnd = parent;
    if (parent != NULL)
    {
        HWND tmp;
        while ((tmp = ::GetParent(mainWnd)) != NULL && IsWindowEnabled(tmp))
            mainWnd = tmp;
        HWND foregrWnd = GetForegroundWindow();
        if (foregrWnd != mainWnd)
        {
            while ((tmp = ::GetParent(mainWnd)) != NULL)
                mainWnd = tmp;
            FlashWindow(mainWnd, TRUE);
        }
        else
            mainWnd = NULL;
    }
    return mainWnd;
}

BOOL CALLBACK CloseAllOwnedEnabledDialogsEnumProc(HWND wnd, LPARAM lParam)
{
    HWND parent = (HWND)lParam;
    LONG style = GetWindowLong(wnd, GWL_STYLE);
    if ((style & WS_CHILD) == 0 && IsWindowEnabled(wnd) && IsWindowVisible(wnd))
    {
        wchar_t clsName[200];
        if (GetClassNameW(wnd, clsName, _countof(clsName)) != 0 && wcscmp(clsName, L"#32770") == 0) // DIALOG class
        {
            HWND owner = wnd;
            while (1)
            {
                owner = IsWindow(owner) ? GetWindow(owner, GW_OWNER) : NULL;
                if (owner == NULL)
                    break;
                if (owner == parent)
                {
                    PostMessage(wnd, WM_CLOSE, 0, 0);
                    break;
                }
            }
        }
    }
    return TRUE; // walk through all windows; there may be multiple dialogs next to each other from the same owner
}

void CloseAllOwnedEnabledDialogs(HWND parent, DWORD tid)
{
    if (!IsWindowEnabled(parent))
        EnumThreadWindows(tid == 0 ? SalGetCurrentThreadId() : tid, CloseAllOwnedEnabledDialogsEnumProc, (LPARAM)parent);
}

void InitFileNamesEnumForViewers()
{
    CALL_STACK_MESSAGE_NONE
    FileNamesEnumDone = SalCreateEvent(false, false); // auto, nonsignaled
    if (FileNamesEnumDone == NULL)
        TRACE_E("Unable to create synchronization event for enumerating of file names for viewers!");
}

void ReleaseFileNamesEnumForViewers()
{
    CALL_STACK_MESSAGE_NONE
    if (FileNamesEnumDone != NULL)
        SalCloseEvent(FileNamesEnumDone);
}

BOOL IsFileEnumSourcePanel(int srcUID, int* panel)
{
    CALL_STACK_MESSAGE2("IsFileEnumSourcePanel(%d,)", srcUID);

    BOOL ret = FALSE;
    if (panel != NULL)
        *panel = -1;
    FileNamesEnumDataSect.Enter();
    int i;
    for (i = 0; i < FileNamesEnumSources.Count; i += 2)
    {
        if ((int)(UINT_PTR)(FileNamesEnumSources[i]) == srcUID)
        {
            if (i + 1 < FileNamesEnumSources.Count &&
                MainWindow != NULL && MainWindow->LeftPanel != NULL && MainWindow->RightPanel != NULL) // just to be extra safe
            {
                HWND hWnd = FileNamesEnumSources[i + 1];
                if (MainWindow->LeftPanel->HWindow == hWnd)
                {
                    ret = TRUE;
                    if (panel != NULL)
                        *panel = PANEL_LEFT;
                }
                if (MainWindow->RightPanel->HWindow == hWnd)
                {
                    ret = TRUE;
                    if (panel != NULL)
                        *panel = PANEL_RIGHT;
                }
            }
            break;
        }
    }
    FileNamesEnumDataSect.Leave();
    return ret;
}

BOOL GetFileNameForViewer(CFileNamesEnumRequestType requestType, int srcUID, int* lastFileIndex, const wchar_t* lastFileName,
                          BOOL preferSelected, BOOL onlyAssociatedExtensions, std::wstring* fileName,
                          BOOL* noMoreFiles, BOOL* srcBusy, CPluginInterfaceAbstract* plugin,
                          BOOL* isFileSelected, BOOL select)
{
    CALL_STACK_MESSAGE9("GetFileNameForViewer(%d, %d, %d, %ls, %d, %d, %ls, , , %d)",
                        requestType, srcUID, *lastFileIndex, lastFileName, preferSelected,
                         onlyAssociatedExtensions,
                         fileName != NULL ? fileName->c_str() : L"", select);
    if (noMoreFiles != NULL)
        *noMoreFiles = FALSE;
    if (srcBusy != NULL)
        *srcBusy = FALSE;
    if (isFileSelected != NULL)
        *isFileSelected = FALSE;
    if (FileNamesEnumDone == NULL)
        return FALSE; // this will probably never happen, but we still handle it (error: "source does not exist")

    BOOL ret = FALSE;
    FileNamesEnumSect.Enter();

    FileNamesEnumDataSect.Enter();
    int reqUID = FileNamesEnumData.RequestUID = NextRequestUID++;
    FileNamesEnumData.RequestType = requestType;
    FileNamesEnumData.SrcUID = srcUID;
    FileNamesEnumData.LastFileIndex = *lastFileIndex;
    FileNamesEnumData.LastFileName = lastFileName != NULL ? lastFileName : L"";
    FileNamesEnumData.PreferSelected = preferSelected;
    FileNamesEnumData.OnlyAssociatedExtensions = onlyAssociatedExtensions;
    FileNamesEnumData.Plugin = plugin;
    FileNamesEnumData.FileNameW.clear();
    FileNamesEnumData.TimedOut = FALSE;
    FileNamesEnumData.Found = FALSE;
    FileNamesEnumData.NoMoreFiles = FALSE;
    FileNamesEnumData.SrcBusy = FALSE;
    FileNamesEnumData.IsFileSelected = FALSE;
    FileNamesEnumData.Select = select;
    SalResetEvent(FileNamesEnumDone);
    HWND hWnd = NULL;
    int i;
    for (i = 0; i < FileNamesEnumSources.Count; i += 2)
    {
        if ((int)(UINT_PTR)(FileNamesEnumSources[i]) == srcUID)
        {
            if (i + 1 < FileNamesEnumSources.Count)
                hWnd = FileNamesEnumSources[i + 1];
            break;
        }
    }
    FileNamesEnumDataSect.Leave();

    if (hWnd != NULL)
    {
        PostMessage(hWnd, WM_USER_ENUMFILENAMES, reqUID, 0);

        DWORD waitRes = SalWaitForSingleObject(FileNamesEnumDone, FILENAMESENUM_TIMEOUT);
        if (waitRes == WAIT_OBJECT_0) // done
        {
            FileNamesEnumDataSect.Enter();
            *lastFileIndex = FileNamesEnumData.LastFileIndex;
            if (fileName != NULL)
                *fileName = FileNamesEnumData.FileNameW;
            if (noMoreFiles != NULL)
                *noMoreFiles = FileNamesEnumData.NoMoreFiles;
            if (srcBusy != NULL)
                *srcBusy = FileNamesEnumData.SrcBusy;
            if (isFileSelected != NULL)
                *isFileSelected = FileNamesEnumData.IsFileSelected;
            ret = FileNamesEnumData.Found;
            FileNamesEnumDataSect.Leave();
        }
        else // maybe a timeout
        {
            FileNamesEnumDataSect.Enter();
            waitRes = SalWaitForSingleObject(FileNamesEnumDone, 0);
            if (waitRes == WAIT_OBJECT_0) // done (the timeout was a false alarm; the message was delivered, the name lookup just was not finished)
            {
                *lastFileIndex = FileNamesEnumData.LastFileIndex;
                if (fileName != NULL)
                    *fileName = FileNamesEnumData.FileNameW;
                if (noMoreFiles != NULL)
                    *noMoreFiles = FileNamesEnumData.NoMoreFiles;
                if (srcBusy != NULL)
                    *srcBusy = FileNamesEnumData.SrcBusy;
                if (isFileSelected != NULL)
                    *isFileSelected = FileNamesEnumData.IsFileSelected;
                ret = FileNamesEnumData.Found;
            }
            else // a real timeout (timed out while delivering the message to the source)
            {
                FileNamesEnumData.TimedOut = TRUE;
                if (srcBusy != NULL)
                    *srcBusy = TRUE;
            }
            FileNamesEnumDataSect.Leave();
        }
    }

    FileNamesEnumSect.Leave();
    return ret;
}

BOOL GetNextFileNameForViewer(int srcUID, int* lastFileIndex, const wchar_t* lastFileName,
                              BOOL preferSelected, BOOL onlyAssociatedExtensions, std::wstring* fileName,
                              BOOL* noMoreFiles, BOOL* srcBusy,
                              CPluginInterfaceAbstract* plugin)
{
    CALL_STACK_MESSAGE_NONE
    return GetFileNameForViewer(fnertFindNext, srcUID, lastFileIndex, lastFileName, preferSelected,
                                onlyAssociatedExtensions, fileName, noMoreFiles,
                                 srcBusy, plugin, NULL, FALSE);
}

BOOL GetPreviousFileNameForViewer(int srcUID, int* lastFileIndex, const wchar_t* lastFileName,
                                  BOOL preferSelected, BOOL onlyAssociatedExtensions,
                                  std::wstring* fileName, BOOL* noMoreFiles, BOOL* srcBusy,
                                  CPluginInterfaceAbstract* plugin)
{
    CALL_STACK_MESSAGE_NONE
    return GetFileNameForViewer(fnertFindPrevious, srcUID, lastFileIndex, lastFileName, preferSelected,
                                onlyAssociatedExtensions, fileName, noMoreFiles,
                                 srcBusy, plugin, NULL, FALSE);
}

BOOL IsFileNameForViewerSelected(int srcUID, int lastFileIndex, const wchar_t* lastFileName,
                                 BOOL* isFileSelected, BOOL* srcBusy)
{
    CALL_STACK_MESSAGE_NONE
    return GetFileNameForViewer(fnertIsSelected, srcUID, &lastFileIndex, lastFileName, FALSE,
                                FALSE, NULL, NULL, srcBusy, NULL, isFileSelected, FALSE);
}

BOOL SetSelectionOnFileNameForViewer(int srcUID, int lastFileIndex, const wchar_t* lastFileName,
                                     BOOL select, BOOL* srcBusy)
{
    CALL_STACK_MESSAGE_NONE
    return GetFileNameForViewer(fnertSetSelection, srcUID, &lastFileIndex, lastFileName, FALSE,
                                FALSE, NULL, NULL, srcBusy, NULL, NULL, select);
}

void EnumFileNamesChangeSourceUID(HWND hWnd, int* srcUID)
{
    CALL_STACK_MESSAGE1("EnumFileNamesChangeSourceUID()");
    FileNamesEnumDataSect.Enter();
    *srcUID = NextSourceUID++;
    int i;
    for (i = 1; i < FileNamesEnumSources.Count; i += 2)
    {
        if (FileNamesEnumSources[i] == hWnd)
        {
            FileNamesEnumSources[i - 1] = (HWND)(UINT_PTR)*srcUID;
            sally::commands::ViewerSources().Register(reinterpret_cast<std::uintptr_t>(hWnd), *srcUID);
            break;
        }
    }
    if (i >= FileNamesEnumSources.Count)
        TRACE_E("Incorrect call to EnumFileNamesChangeSourceUID(): hWnd is not in array of sources!");
    FileNamesEnumDataSect.Leave();
}

void EnumFileNamesAddSourceUID(HWND hWnd, int* srcUID)
{
    CALL_STACK_MESSAGE1("EnumFileNamesAddSourceUID()");
    FileNamesEnumDataSect.Enter();
    *srcUID = NextSourceUID++;
    const int originalCount = FileNamesEnumSources.Count;
    FileNamesEnumSources.Add((HWND)(UINT_PTR)(*srcUID));
    if (FileNamesEnumSources.IsGood())
    {
        FileNamesEnumSources.Add(hWnd);
        if (!FileNamesEnumSources.IsGood())
        {
            FileNamesEnumSources.ResetState();
            FileNamesEnumSources.Delete(FileNamesEnumSources.Count - 1);
            if (!FileNamesEnumSources.IsGood())
                FileNamesEnumSources.ResetState();
        }
    }
    else
        FileNamesEnumSources.ResetState();
    if (FileNamesEnumSources.Count == originalCount + 2)
        sally::commands::ViewerSources().Register(reinterpret_cast<std::uintptr_t>(hWnd), *srcUID);
    FileNamesEnumDataSect.Leave();
}

void EnumFileNamesRemoveSourceUID(HWND hWnd)
{
    CALL_STACK_MESSAGE1("EnumFileNamesRemoveSourceUID()");
    sally::commands::ViewerSources().Remove(reinterpret_cast<std::uintptr_t>(hWnd));
    FileNamesEnumDataSect.Enter();
    int i;
    for (i = 1; i < FileNamesEnumSources.Count; i += 2)
    {
        if (FileNamesEnumSources[i] == hWnd)
        {
            FileNamesEnumSources.Delete(i);
            if (!FileNamesEnumSources.IsGood())
                FileNamesEnumSources.ResetState();
            FileNamesEnumSources.Delete(i - 1);
            if (!FileNamesEnumSources.IsGood())
                FileNamesEnumSources.ResetState();
            break;
        }
    }
    FileNamesEnumDataSect.Leave();
}

void AddValueToStdHistoryValues(wchar_t** historyArr, int historyItemsCount,
                                const wchar_t* value, BOOL caseSensitiveValue)
{
    CALL_STACK_MESSAGE1("AddValueToStdHistoryValues()");
    AddValueToWideHistory(historyArr, historyItemsCount, value, caseSensitiveValue);
}


// 2026-08-26: the narrow IsPathOnVolumeSupADS(char*, ...) was deleted - confirmed-dead
// (zero real callers anywhere: core, plugins, tests - its only tests/ hits were a readBody() range
// marker and a ratchet CountTokens() absence check, neither a real call). IsPathOnVolumeSupADSW
// below is the only one actually used.

// Wide sibling - asked of a lossy CP_ACP mirror, IsPathOnVolumeSupADS could
// misreport ADS support for a non-ASCII panel/source path (same class of defect as
// the earlier MyGetVolumeInformationW fix for the adjacent ACL-support query).
BOOL IsPathOnVolumeSupADSW(const wchar_t* path, BOOL* isFAT32)
{
    CALL_STACK_MESSAGE1("IsPathOnVolumeSupADSW()");
    DWORD fileSystemFlags;
    std::wstring fileSystemName;
    if (isFAT32 != NULL)
        *isFAT32 = FALSE;
    if (!MyGetVolumeInformationW(path, NULL, NULL, NULL, NULL, NULL, NULL, &fileSystemFlags, &fileSystemName))
    {
        TRACE_EW(L"MyGetVolumeInformationW failed for: " << path);
        return TRUE; // we would rather assume the filesystem supports ADS; if not, something will fail later
    }
    if (isFAT32 != NULL)
        *isFAT32 = StrICmpW(fileSystemName.c_str(), L"FAT32") == 0;
    return (fileSystemFlags & FILE_NAMED_STREAMS) != 0 && StrICmpW(fileSystemName.c_str(), L"FAT") != 0 || // flag for ADS support (+ not a FAT volume — incorrectly reports ADS support on Windows DFS server) or
           StrICmpW(fileSystemName.c_str(), L"NTFS") == 0 && fileSystemFlags == 0x1F;                      // NTFS from NT 4.0
}

//******************************************************************************
//
// PrintDiskSize
//

std::wstring PrintDiskSize(const CQuadWord& size2, int mode)
{
    CALL_STACK_MESSAGE3("PrintDiskSize(, %g, %d)", size2.GetDouble(), mode);
    // the text is shared with the Qt build (common/PaneDiskSize.h); here the language's strings and the locale's
    // separators, the struct's defaults (native's texts) without a language
    PaneDiskSizeStrings strings;
    strings.decimal = DecimalSeparator;
    strings.thousands = ThousandsSeparator;
    const std::wstring bytes = HLanguage != NULL ? std::wstring(LoadStrW(IDS_PLURAL_X_BYTES)) : L"{!}%s byte{s|0||1|s}";
    strings.bytes = [&bytes](std::uint64_t size) {
        CQuadWord quad;
        quad.Value = size;
        return ExpandPluralStringOwnedW(bytes.c_str(), 1, &quad);
    };
    if (HLanguage != NULL)
    {
        for (size_t u = 0; u < strings.units.size(); u++)
            strings.units[u] = LoadStrW(IDS_SIZE_B + static_cast<int>(u));
        strings.kilobytes = LoadStrW(IDS_SIZE_KB);
    }
    return PaneDiskSizeFullText(size2.Value, mode, strings);
}

//******************************************************************************
//
// PrintTimeLeft
//

std::wstring PrintTimeLeft(CQuadWord const& secs)
{
    CALL_STACK_MESSAGE1("PrintTimeLeft(,)");
    return ProgressTimeLeftText(secs.Value, ProgDlgHoursStr, ProgDlgMinutesStr, ProgDlgSecsStr); // common/ui/ProgressDialogText.h
}

//
// ****************************************************************************
// CNames
//

CNames::CNames()
    : Dirs(10, 50), Files(10, 300)
{
    CaseSensitive = FALSE;
    NeedSort = TRUE;
}

CNames::~CNames()
{
    Clear();
}

void CNames::SetCaseSensitive(BOOL caseSensitive)
{
    if (CaseSensitive != caseSensitive)
    {
        CaseSensitive = caseSensitive;
        if (Dirs.Count > 1 || Files.Count > 1)
            NeedSort = TRUE;
    }
}

void SortNames(wchar_t* files[], int left, int right)
{

LABEL_SortNames:

    int i = left, j = right;
    wchar_t* pivot = files[(i + j) / 2];

    do
    {
        while (StrICmpW(files[i], pivot) < 0 && i < right)
            i++;
        while (StrICmpW(pivot, files[j]) < 0 && j > left)
            j--;

        if (i <= j)
        {
            wchar_t* swap = files[i];
            files[i] = files[j];
            files[j] = swap;
            i++;
            j--;
        }
    } while (i <= j);

    // we replaced the following "nice" code with one that saves stack space significantly (max. log(N) recursion depth)
    //  if (left < j) SortNames(files, left, j);
    //  if (i < right) SortNames(files, i, right);

    if (left < j)
    {
        if (i < right)
        {
            if (j - left < right - i) // we need to sort both "halves", so send the smaller one into recursion and process the other via "goto"
            {
                SortNames(files, left, j);
                left = i;
                goto LABEL_SortNames;
            }
            else
            {
                SortNames(files, i, right);
                right = j;
                goto LABEL_SortNames;
            }
        }
        else
        {
            right = j;
            goto LABEL_SortNames;
        }
    }
    else
    {
        if (i < right)
        {
            left = i;
            goto LABEL_SortNames;
        }
    }
}

void SortNamesCaseSensitive(wchar_t* files[], int left, int right)
{

LABEL_SortNamesCaseSensitive:

    int i = left, j = right;
    wchar_t* pivot = files[(i + j) / 2];

    do
    {
        while (wcscmp(files[i], pivot) < 0 && i < right)
            i++;
        while (wcscmp(pivot, files[j]) < 0 && j > left)
            j--;

        if (i <= j)
        {
            wchar_t* swap = files[i];
            files[i] = files[j];
            files[j] = swap;
            i++;
            j--;
        }
    } while (i <= j);

    // we replaced the following "nice" code with one that saves stack space significantly (max. log(N) recursion depth)
    //  if (left < j) SortNamesCaseSensitive(files, left, j);
    //  if (i < right) SortNamesCaseSensitive(files, i, right);

    if (left < j)
    {
        if (i < right)
        {
            if (j - left < right - i) // we need to sort both "halves", so send the smaller one into recursion and process the other via "goto"
            {
                SortNamesCaseSensitive(files, left, j);
                left = i;
                goto LABEL_SortNamesCaseSensitive;
            }
            else
            {
                SortNamesCaseSensitive(files, i, right);
                right = j;
                goto LABEL_SortNamesCaseSensitive;
            }
        }
        else
        {
            right = j;
            goto LABEL_SortNamesCaseSensitive;
        }
    }
    else
    {
        if (i < right)
        {
            left = i;
            goto LABEL_SortNamesCaseSensitive;
        }
    }
}

BOOL FindNameInArray(TDirectArray<wchar_t*>* items, const wchar_t* name, BOOL caseSensitive, int* foundOnIndex)
{
    int l = 0, r = items->Count - 1, m;
    while (1)
    {
        m = (l + r) / 2;
        int res = caseSensitive ? wcscmp(items->At(m), name) : StrICmpW(items->At(m), name);
        if (res == 0)
        {
            if (foundOnIndex != NULL)
                *foundOnIndex = m;
            return TRUE; // found
        }
        else
        {
            if (res > 0)
            {
                if (l == r || l > m - 1)
                    return FALSE; // not found
                r = m - 1;
            }
            else
            {
                if (l == r)
                    return FALSE; // not found
                l = m + 1;
            }
        }
    }
}

void CNames::Sort()
{
    if (!NeedSort) // not necessary; we are already sorted
        return;

    if (Dirs.Count > 1)
    {
        if (CaseSensitive)
            SortNamesCaseSensitive(Dirs.GetData(), 0, Dirs.Count - 1);
        else
            SortNames(Dirs.GetData(), 0, Dirs.Count - 1);
    }

    if (Files.Count > 1)
    {
        if (CaseSensitive)
            SortNamesCaseSensitive(Files.GetData(), 0, Files.Count - 1);
        else
            SortNames(Files.GetData(), 0, Files.Count - 1);
    }

    NeedSort = FALSE;
}

void CNames::Clear()
{
    int i;
    for (i = 0; i < Dirs.Count; i++)
        free(Dirs[i]);
    Dirs.DestroyMembers();
    for (i = 0; i < Files.Count; i++)
        free(Files[i]);
    Files.DestroyMembers();
}

BOOL CNames::Add(BOOL nameIsDir, const wchar_t* name)
{
    wchar_t* dup = DupStr(name);
    if (dup == NULL)
    {
        TRACE_E(LOW_MEMORY);
        return FALSE;
    }

    TDirectArray<wchar_t*>* items = nameIsDir ? &Dirs : &Files;

    items->Add(dup);
    if (!items->IsGood())
    {
        items->ResetState();
        return FALSE;
    }

    NeedSort = TRUE;

    return TRUE;
}

BOOL CNames::Contains(BOOL nameIsDir, const wchar_t* name, int* foundOnIndex)
{
    TDirectArray<wchar_t*>* items;
    if (foundOnIndex != NULL)
        *foundOnIndex = -1;
    if (nameIsDir)
    {
        if (Dirs.Count == 0)
            return FALSE;
        items = &Dirs;
    }
    else
    {
        if (Files.Count == 0)
            return FALSE;
        items = &Files;
    }

    if (NeedSort)
    {
        TRACE_E("CNames::Contains is called on unsorted data. Calling Sort() now.");
        Sort();
    }

    return FindNameInArray(items, name, CaseSensitive, foundOnIndex);
}

BOOL CNames::LoadFromClipboard(HWND hWindow)
{
    CALL_STACK_MESSAGE1("CNamesFromClipboard::LoadFromClipboard()");

    Clear();

    // Get text from clipboard using IClipboard interface
    std::wstring clipTextW;
    auto result = gClipboard->GetText(clipTextW);
    if (!result.success)
    {
        if (result.errorCode != ERROR_NOT_FOUND)
            TRACE_E("CNames::LoadFromClipboard(): gClipboard->GetText() failed!");
        return TRUE;
    }

    // common/StoredSelection.h: one name a line, trimmed, a path kept to its name (shared with the
    // Qt frontends); the clipboard's names are all files
    for (const std::wstring& name : StoredSelectionNamesFromText(clipTextW))
        if (!Add(FALSE, name.c_str()))
            break;

    return TRUE;
}

//******************************************************************************
//
// CProgressDlgArray
//

CProgressDlgArray::CProgressDlgArray() : Dlgs(5, 10)
{
}

CProgressDlgArray::~CProgressDlgArray()
{
    if (Dlgs.Count > 0)
        TRACE_E("Unexpected situation in CProgressDlgArray::~CProgressDlgArray(): some dialog with disk operation still exists!");
}

CProgressDlgArrItem*
CProgressDlgArray::PrepareNewDlg()
{
    CALL_STACK_MESSAGE1("CProgressDlgArray::PrepareNewDlg()");

    Monitor.Enter();
    CProgressDlgArrItem* ret = new CProgressDlgArrItem;
    if (ret != NULL)
    {
        Dlgs.Add(ret);
        if (!Dlgs.IsGood())
        {
            Dlgs.ResetState();
            delete ret;
            ret = NULL;
        }
    }
    else
        TRACE_E(LOW_MEMORY);
    Monitor.Leave();
    return ret;
}

void CProgressDlgArray::SetDlgData(CProgressDlgArrItem* dlg, HANDLE dlgThread, HWND dlgWindow)
{
    CALL_STACK_MESSAGE1("CProgressDlgArray::SetDlgData()");

    Monitor.Enter();
    if (dlgThread != NULL)
        dlg->DlgThread = dlgThread;
    if (dlgWindow != NULL)
        dlg->DlgWindow = dlgWindow;
    Monitor.Leave();
}

void CProgressDlgArray::RemoveDlg(CProgressDlgArrItem* dlg)
{
    CALL_STACK_MESSAGE1("CProgressDlgArray::RemoveDlg()");

    Monitor.Enter();
    int i;
    for (i = Dlgs.Count - 1; i >= 0; i--)
    {
        if (Dlgs[i] == dlg)
        {
            Dlgs.Delete(i);
            if (!Dlgs.IsGood())
                Dlgs.ResetState();
            break;
        }
    }
    if (i < 0)
        TRACE_E("CProgressDlgArray::RemoveDlg(): specified dialog was not found!");
    Monitor.Leave();
}

int CProgressDlgArray::RemoveFinishedDlgs()
{
    CALL_STACK_MESSAGE1("CProgressDlgArray::RemoveFinishedDlgs()");

    Monitor.Enter();
    int i;
    for (i = Dlgs.Count - 1; i >= 0; i--)
    {
        CProgressDlgArrItem* dlg = Dlgs[i];
        DWORD code;
        if (dlg->DlgThread != NULL &&
            (!SalGetExitCodeThread(dlg->DlgThread, &code) || code != STILL_ACTIVE))
        { // found a finished thread, remove it from the array
            SalCloseThread(dlg->DlgThread);
            Dlgs.Delete(i);
            if (!Dlgs.IsGood())
                Dlgs.ResetState();
        }
    }
    int count = Dlgs.Count;
    Monitor.Leave();
    return count;
}

void CProgressDlgArray::ClearDlgWindow(HWND hdlg)
{
    CALL_STACK_MESSAGE1("CProgressDlgArray::ClearDlgWindow()");

    Monitor.Enter();
    if (hdlg != NULL)
    {
        int i;
        for (i = Dlgs.Count - 1; i >= 0; i--)
        {
            CProgressDlgArrItem* dlg = Dlgs[i];
            if (dlg->DlgWindow == hdlg)
            {
                dlg->DlgWindow = NULL;
                break;
            }
        }
        if (i < 0)
            TRACE_E("CProgressDlgArray::ClearDlgWindow(): specified dialog was not found!");
    }
    Monitor.Leave();
}

HWND CProgressDlgArray::GetNextOpenedDlg(int* index)
{
    CALL_STACK_MESSAGE1("CProgressDlgArray::GetNextOpenedDlg()");

    Monitor.Enter();
    HWND ret = NULL;
    if (index != NULL)
    {
        if (*index >= Dlgs.Count)
            *index = 0;
        int attempts = 0;
        while (*index < Dlgs.Count)
        {
            ret = Dlgs[*index]->DlgWindow;
            if (ret != NULL)
            {
                (*index)++;
                break; // found an open dialog, return it
            }
            else // we encountered a closed dialog; we have to skip it
            {
                if (++attempts >= Dlgs.Count)
                    break; // all dialogs in the array are closed
                (*index)++;
                if (*index >= Dlgs.Count)
                    *index = 0;
            }
        }
    }
    Monitor.Leave();
    return ret;
}

void CProgressDlgArray::PostCancelToAllDlgs()
{
    CALL_STACK_MESSAGE1("CProgressDlgArray::PostCancelToAllDlgs()");

    Monitor.Enter();
    int i;
    for (i = Dlgs.Count - 1; i >= 0; i--)
    {
        CProgressDlgArrItem* dlg = Dlgs[i];
        if (dlg->DlgWindow != NULL)
            PostMessage(dlg->DlgWindow, WM_USER_CANCELPROGRDLG, 0, 0);
    }
    Monitor.Leave();
}

void CProgressDlgArray::PostIconChange()
{
    CALL_STACK_MESSAGE1("CProgressDlgArray::PostIconChange()");

    Monitor.Enter();
    int i;
    for (i = Dlgs.Count - 1; i >= 0; i--)
    {
        CProgressDlgArrItem* dlg = Dlgs[i];
        if (dlg->DlgWindow != NULL)
            PostMessage(dlg->DlgWindow, WM_USER_PROGRDLG_UPDATEICON, 0, 0);
    }
    Monitor.Leave();
}

//****************************************************************************
//
// CShellExecuteWnd
//

CShellExecuteWnd::CShellExecuteWnd()
    : CWindow(ooStatic)
{
    CanClose = FALSE;
}

CShellExecuteWnd::~CShellExecuteWnd()
{
    CanClose = TRUE;
    if (HWindow != NULL)
        DestroyWindow(HWindow);
}

HWND CShellExecuteWnd::Create(HWND hParent, const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    HWND hwnd = CreateV(hParent, format, args);
    va_end(args);
    return hwnd;
}

HWND CShellExecuteWnd::CreateV(HWND hParent, const wchar_t* format, va_list args)
{
    if (HWindow != NULL)
    {
        TRACE_E("CShellExecuteWnd::Create HWindow=0x" << HWindow);
    }
    else
    {
        CanClose = FALSE;
        va_list measureArgs;
        va_copy(measureArgs, args);
        const int required = _vscwprintf(format, measureArgs);
        va_end(measureArgs);
        std::vector<wchar_t> formatted(required >= 0 ? static_cast<size_t>(required) + 1 : 1, L'\0');
        if (required >= 0)
            _vsnwprintf_s(formatted.data(), formatted.size(), _TRUNCATE, format, args);

        // we inherit the size of the parent window because some users complained that emails
        // opened from SS (via Mozilla) are displayed in a tiny window; some shell extensions probably
        // take the size of CMINVOKECOMMANDINFOEX::hwnd into account when constructing their window, and 1x1 pixel was not
        // an optimal size
        RECT r;
        if (!IsWindow(hParent) || !GetClientRect(hParent, &r))
        {
            // hopefully a good default...
            r.right = 800;
            r.bottom = 600;
        }

        // the window will be stretched across the MainWindow/Find area and must be transparent (otherwise the dialog background will not redraw)
        // example: if I remove WS_EX_TRANSPARENT, open Find and press Delete (to the Recycle Bin), then move the
        // confirmation dialog for deleting to the Recycle Bin, the background of the Find window will not repaint beneath it (this shell window,
        // which has WM_ERASEBKGND/WM_PAINT suppressed, will show up there)
        CWindow::CreateEx(WS_EX_TRANSPARENT,
                           SHELLEXECUTE_CLASSNAMEW,
                           formatted.data(),
                           WS_CHILDWINDOW | WS_CLIPSIBLINGS | WS_CLIPCHILDREN | WS_VISIBLE, // without WS_CLIPSIBLINGS the main window flickered
                           0, 0, r.right, r.bottom,
                           hParent,
                           (HMENU)0,
                           HInstance,
                           this);
    }
    if (HWindow != NULL)
        return HWindow;
    else
        return hParent; // in case of an error we return at least the correct parent
}

// Parked CShellExecuteWnd windows (see CKeptShellExecuteWnd), oldest first, with the tick count
// at which each was parked. Main thread only.
static std::vector<std::pair<CShellExecuteWnd*, ULONGLONG>> ParkedShellExecuteWnds;

static void ParkShellExecuteWnd(CShellExecuteWnd* wnd)
{
    if (wnd == NULL)
        return;
    if (wnd->HWindow == NULL || !IsWindow(wnd->HWindow))
    {
        delete wnd; // never created (the command used another parent)
        return;
    }
    // Hidden, it can no longer take mouse input over the main window; alive, the command that
    // still uses it as its parent keeps working.
    ShowWindow(wnd->HWindow, SW_HIDE);
    ParkedShellExecuteWnds.push_back({wnd, GetTickCount64()});

    std::vector<std::uint64_t> parkedAt;
    parkedAt.reserve(ParkedShellExecuteWnds.size());
    for (const auto& parked : ParkedShellExecuteWnds)
        parkedAt.push_back(parked.second);
    const std::vector<std::size_t> release = Sally::Shell::ParkedShellParentsToRelease(parkedAt, GetTickCount64());
    for (auto it = release.rbegin(); it != release.rend(); ++it)
    {
        delete ParkedShellExecuteWnds[*it].first; // the destructor allows and performs DestroyWindow
        ParkedShellExecuteWnds.erase(ParkedShellExecuteWnds.begin() + *it);
    }
}

void ReleaseParkedShellExecuteWnds()
{
    for (auto& parked : ParkedShellExecuteWnds)
        delete parked.first;
    ParkedShellExecuteWnds.clear();
}

CKeptShellExecuteWnd::CKeptShellExecuteWnd()
    : Wnd(new CShellExecuteWnd)
{
}

CKeptShellExecuteWnd::~CKeptShellExecuteWnd()
{
    ParkShellExecuteWnd(Wnd);
}

HWND CKeptShellExecuteWnd::Create(HWND hParent, const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    HWND hwnd = Wnd->CreateV(hParent, format, args);
    va_end(args);
    return hwnd;
}

LRESULT
CShellExecuteWnd::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CShellExecuteWnd::WindowProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);

    switch (uMsg)
    {
    case WM_ERASEBKGND:
    {
        // the window will be tucked under other child windows, but we'll disable erase just to be safe
        return TRUE;
    }

    case WM_DESTROY:
    {
        if (!CanClose)
        {
            MSG msg; // flush the message queue (WMP9 buffered Enter and pressed OK for us)
            // while (PeekMessageW(&msg, HWindow, 0, 0, PM_REMOVE));  // Petr: replaced it with just discarding messages from the keyboard (without TranslateMessage and DispatchMessage an endless loop threatens; observed when unloading Automation with memory leaks, before the message box about leaks appeared there was an infinite loop, WM_PAINT kept being added to the queue and we kept throwing it away)
            while (PeekMessageW(&msg, NULL, WM_KEYFIRST, WM_KEYLAST, PM_REMOVE))
                ;

            MSGBOXEX_PARAMS params;
            memset(&params, 0, sizeof(params));
            params.HParent = HWindow;
            params.Flags = MSGBOXEX_OK | MSGBOXEX_ICONINFORMATION;
            params.Caption = SALAMANDER_TEXT_VERSIONW();
            const std::wstring message = LoadStrOwned(IDS_SHELLEXTBREAK2);
            params.Text = message.c_str();
            SalMessageBoxEx(&params);

            // trigger a breakpoint
            SetBugReportReasonBreak(L"Some faulty shell extension has destroyed our window.\r\n" +
                                    GetWindowTextStringW(HWindow));
            TaskList.FireEvent(TASKLIST_TODO_BREAK, gProcess->GetCurrentProcessId());

            // freeze this thread
            while (1)
                SalSleep(1000);
            /*
        // the creation of the bug report has started in a separate thread
        // now we ensure this thread gets stuck as long as the bug report dialog is open
        // this thread will freeze on the following macro thanks to the DontSuspend and ExceptionExists variables
        CALL_STACK_MESSAGE1("CShellExecuteWnd::WindowProc: LOCK");
*/
        }
        break;
    }
    }
    return CWindow::WindowProc(uMsg, wParam, lParam);
}

struct EnumWndStruct
{
    std::wstring* Text;
    int Count;
};

static std::wstring GetWindowClassNameStringW(HWND hwnd)
{
    std::vector<wchar_t> className(64, L'\0');
    for (;;)
    {
        const int copied = GetClassNameW(hwnd, className.data(), (int)className.size());
        if (copied <= 0)
            return std::wstring();
        if ((size_t)copied < className.size() - 1)
            return std::wstring(className.data(), copied);
        className.resize(className.size() * 2, L'\0');
    }
}

BOOL CALLBACK EnumChildProc(HWND hwnd, LPARAM lParam)
{
    // is this a window whose class is SHELLEXECUTE_CLASSNAME?
    const std::wstring className = GetWindowClassNameStringW(hwnd);
    // A parked one (hidden, its WS_VISIBLE style cleared) belongs to a command that already
    // returned; only a visible one means a command is still inside InvokeCommand.
    if (!className.empty() && _wcsicmp(className.c_str(), SHELLEXECUTE_CLASSNAMEW) == 0 &&
        (GetWindowLongPtrW(hwnd, GWL_STYLE) & WS_VISIBLE) != 0)
    {
        EnumWndStruct* data = (EnumWndStruct*)lParam;
        // the window title holds the requested string
        const std::wstring title = GetWindowTextStringW(hwnd);
        if (!title.empty())
        {
            Sally::Unicode::AppendShellExtensionWindowTitle(*data->Text, title);
        }
        data->Count++;
    }
    return TRUE; // keep searching; we want every window
}

int EnumCShellExecuteWnd(HWND hParent, std::wstring& text)
{
    // enumerate all child windows of hParent (also descends into sub-children)
    EnumWndStruct data;
    data.Text = &text;
    data.Count = 0;
    EnumChildWindows(hParent, EnumChildProc, (LPARAM)&data);
    return data.Count;
}

int IsFileLink(const wchar_t* fileExtension)
{
    // Was: fold three characters through LowerCase[] - a 256-entry BYTE table
    // (common/str.h:23) indexed by a wchar_t, an out-of-bounds read above U+00FF - into a
    // scratch buffer, then compare *(DWORD*)lowerExt against *(DWORD*)"lnk". A DWORD spans
    // four narrow characters but only TWO wide ones, so once the extension went wide the
    // comparison could never match and no file was reported as a link.
    //
    // _wcsicmp needs neither the scratch buffer nor the fold table, and the original's
    // "longer than three characters" early-out is implicit: a longer extension cannot equal
    // a three-character literal. Unlike the paint copy, this buffer fed nothing else, so
    // there is no stored-key fold to keep in step.
    return (_wcsicmp(fileExtension, L"lnk") == 0 ||
            _wcsicmp(fileExtension, L"pif") == 0 ||
            _wcsicmp(fileExtension, L"url") == 0)
               ? 1
               : 0;
}

// Wide version - no MAX_PATH buffers
BOOL IsSambaDrivePathW(const wchar_t* path)
{
    std::wstring root = GetRootPath(path);
    if (root.empty())
        return FALSE;

    VolumeInformation info;
    if (gFileSystem->QueryVolumeInformation(root.c_str(),
                                            VolumeInfoMaxComponent | VolumeInfoFlags | VolumeInfoFileSystem,
                                            info).success)
    {
        return _wcsicmp(info.fileSystemName.c_str(), L"NTFS") == 0 && (info.flags & FS_UNICODE_STORED_ON_DISK) == 0;
    }
    return FALSE;
}

// 2026-08-26: the narrow ANSI wrapper IsSambaDrivePath(char*) was deleted -
// confirmed-dead (zero callers anywhere: core, plugins, tests). IsSambaDrivePathW above is the
// only one actually used.

CTargetPathState GetTargetPathState(CTargetPathState upperDirState, const wchar_t* targetPath)
{
    switch (upperDirState)
    {
    case tpsUnknown:
    {
        DWORD attr = gFileSystem->GetFileAttributes(targetPath);
        if (attr == INVALID_FILE_ATTRIBUTES)
        {
            TRACE_E("GetTargetPathState(): unexpected situation, target path should always exists!");
            return tpsNotEncryptedNotExisting; // if the path truly does not exist, nothing happens anyway, and if we just cannot read the attributes, assume the path has no Encrypted attribute
        }
        if (attr & FILE_ATTRIBUTE_ENCRYPTED)
            return tpsEncryptedExisting;
        else
            return tpsNotEncryptedExisting;
    }

    case tpsEncryptedExisting:
    case tpsNotEncryptedExisting:
    {
        DWORD attr = gFileSystem->GetFileAttributes(targetPath);
        if (attr == INVALID_FILE_ATTRIBUTES) // the next subdirectory no longer exists, inherit the Encrypted attribute
            return upperDirState == tpsEncryptedExisting ? tpsEncryptedNotExisting : tpsNotEncryptedNotExisting;
        if (attr & FILE_ATTRIBUTE_ENCRYPTED)
            return tpsEncryptedExisting;
        else
            return tpsNotEncryptedExisting;
    }

    case tpsEncryptedNotExisting:
    case tpsNotEncryptedNotExisting:
        return upperDirState;
    }
    TRACE_E("GetTargetPathState(): unexpected situation, unknown value of upperDirState!");
    return tpsUnknown;
}

// Forwarder. LPOPENFILENAME IS LPOPENFILENAMEW now that UNICODE is unconditional,
// so this and SafeGetOpenFileNameW had become the same function written twice - and the copy below was
// the better one: it null-checks lpstrFile/nMaxFile before writing lpstrFile[0] (a plugin passing
// a NULL buffer crashed here) and passes NULL rather than an empty string when the Documents
// fallback itself fails. The signature stays spelled LPOPENFILENAME because it mirrors
// CSalamanderGeneral::SafeGetOpenFileName (plugins/shared/spl_gen.h) exactly; that vtable slot is
// unchanged.
BOOL SafeGetOpenFileName(LPOPENFILENAME lpofn) { return SafeGetOpenFileNameW(lpofn); }

// Forwarder. LPOPENFILENAME IS LPOPENFILENAMEW now that UNICODE is unconditional,
// so this and SafeGetSaveFileNameW had become the same function written twice - and the copy below was
// the better one: it null-checks lpstrFile/nMaxFile before writing lpstrFile[0] (a plugin passing
// a NULL buffer crashed here) and passes NULL rather than an empty string when the Documents
// fallback itself fails. The signature stays spelled LPOPENFILENAME because it mirrors
// CSalamanderGeneral::SafeGetSaveFileName (plugins/shared/spl_gen.h) exactly; that vtable slot is
// unchanged.
BOOL SafeGetSaveFileName(LPOPENFILENAME lpofn) { return SafeGetSaveFileNameW(lpofn); }

// Wide implementation shared by caller-owned and SDK buffer adapters.
BOOL SafeGetOpenFileNameW(LPOPENFILENAMEW lpofn)
{
    BOOL ret = GetOpenFileNameW(lpofn);
    if (!ret && FNERR_INVALIDFILENAME == CommDlgExtendedError())
    {
        // Windows refuse to open the dialog for a path like "C:\" or for a non-existent path.
        // In that case, force Documents
        std::wstring initDir;
        const wchar_t* oldInitDir = lpofn->lpstrInitialDir;
        if (!GetMyDocumentsOrDesktopPathW(initDir))
            initDir.clear();
        lpofn->lpstrInitialDir = initDir.empty() ? NULL : initDir.c_str();
        if (lpofn->lpstrFile != NULL && lpofn->nMaxFile > 0)
            lpofn->lpstrFile[0] = L'\0';
        ret = GetOpenFileNameW(lpofn);
        lpofn->lpstrInitialDir = oldInitDir;
    }
    if (!ret && CommDlgExtendedError() != 0 /* only if this is not Cancel in the dialog */)
        TRACE_E("Cannot open OpenFile dialog box. CommDlgExtendedError()=" << CommDlgExtendedError());
    return ret;
}

// Wide sibling of SafeGetSaveFileName, mirroring SafeGetOpenFileNameW's shape.
BOOL SafeGetSaveFileNameW(LPOPENFILENAMEW lpofn)
{
    BOOL ret = GetSaveFileNameW(lpofn);
    if (!ret && FNERR_INVALIDFILENAME == CommDlgExtendedError())
    {
        // Windows refuse to open the dialog for a path like "C:\" or for a non-existent path.
        // In that case, force Documents
        std::wstring initDir;
        const wchar_t* oldInitDir = lpofn->lpstrInitialDir;
        if (!GetMyDocumentsOrDesktopPathW(initDir))
            initDir.clear();
        lpofn->lpstrInitialDir = initDir.empty() ? NULL : initDir.c_str();
        if (lpofn->lpstrFile != NULL && lpofn->nMaxFile > 0)
            lpofn->lpstrFile[0] = L'\0';
        ret = GetSaveFileNameW(lpofn);
        lpofn->lpstrInitialDir = oldInitDir;
    }
    if (!ret && CommDlgExtendedError() != 0 /* only if this is not Cancel in the dialog */)
        TRACE_E("Cannot open SaveFile dialog box. CommDlgExtendedError()=" << CommDlgExtendedError());
    return ret;
}

static BOOL SafeGetFileNameOwnedW(LPOPENFILENAMEW lpofn, const std::wstring& seed,
                                  std::vector<wchar_t>& buffer, BOOL save)
{
    if (lpofn == NULL)
        return FALSE;

    const LPWSTR callerBuffer = lpofn->lpstrFile;
    const DWORD callerCapacity = lpofn->nMaxFile;

    // Starting size for the result buffer - a guess, not a ceiling; the loop below
    // grows it on FNERR_BUFFERTOOSMALL.
    //
    // It must not be derived from the seed. GetOpenFileNameW reports a short buffer
    // only AFTER the user has chosen, by closing the dialog and failing, so each
    // growth step costs a whole extra trip through the dialog. With the seed's length
    // as the first guess, an empty seed produced a two-character buffer - and
    // SafeGetOpenFileNamesOwnedW passes no seed at all, so every multi-select made the
    // user pick their files twice.
    static const size_t startingChars = 4096;
    buffer.assign((std::max<size_t>)(seed.length() + 1, startingChars), L'\0');

    BOOL selected = FALSE;
    while (buffer.size() <= MAXDWORD)
    {
        std::copy(seed.begin(), seed.end(), buffer.begin());
        buffer[seed.length()] = L'\0';
        lpofn->lpstrFile = buffer.data();
        lpofn->nMaxFile = static_cast<DWORD>(buffer.size());
        selected = save ? SafeGetSaveFileNameW(lpofn) : SafeGetOpenFileNameW(lpofn);
        if (selected || CommDlgExtendedError() != FNERR_BUFFERTOOSMALL)
            break;

        const size_t required = *reinterpret_cast<const WORD*>(buffer.data());
        const size_t doubled = buffer.size() <= MAXDWORD / 2 ? buffer.size() * 2 : MAXDWORD;
        const size_t nextSize = (std::max)(doubled, required + 1);
        if (nextSize <= buffer.size() || nextSize > MAXDWORD)
            break;
        buffer.assign(nextSize, L'\0');
    }

    lpofn->lpstrFile = callerBuffer;
    lpofn->nMaxFile = callerCapacity;
    return selected;
}

BOOL SafeGetOpenFileNameOwnedW(LPOPENFILENAMEW lpofn, std::wstring& fileName)
{
    std::vector<wchar_t> buffer;
    if (!SafeGetFileNameOwnedW(lpofn, fileName, buffer, FALSE))
        return FALSE;
    fileName.assign(buffer.data());
    return TRUE;
}

BOOL SafeGetSaveFileNameOwnedW(LPOPENFILENAMEW lpofn, std::wstring& fileName)
{
    std::vector<wchar_t> buffer;
    if (!SafeGetFileNameOwnedW(lpofn, fileName, buffer, TRUE))
        return FALSE;
    fileName.assign(buffer.data());
    return TRUE;
}

BOOL SafeGetOpenFileNamesOwnedW(LPOPENFILENAMEW lpofn, std::vector<std::wstring>& fileNames)
{
    std::vector<wchar_t> buffer;
    if (!SafeGetFileNameOwnedW(lpofn, std::wstring(), buffer, FALSE))
        return FALSE;
    fileNames = sally::unicode::DecodeOpenFileSelection(buffer.data(), buffer.size());
    return TRUE;
}

// Wide version - no MAX_PATH buffer limitations
void GetIfPathIsInaccessibleGoToW(std::wstring& path, BOOL forceIsMyDocs)
{
    path.clear();
    if (forceIsMyDocs || Configuration.IfPathIsInaccessibleGoToIsMyDocs)
    {
        if (!GetMyDocumentsOrDesktopPathW(path))
        {
            std::wstring winPath;
            if (gEnvironment->GetWindowsDirectory(winPath).success)
                path = GetRootPath(winPath.c_str());
            else
                path = L"C:\\";
        }
    }
    else
    {
        path = Configuration.IfPathIsInaccessibleGoTo;
        if (path.length() >= 2 && path[1] == L':')
        {
            path[0] = towupper(path[0]);
            if (path.length() == 2)
            { // "C:" -> "C:\"
                path += L'\\';
            }
        }
    }
}

HICON SalLoadImage(StockIcon icon, int cx, int cy, UINT flags)
{
    // the bundled stock icon (common/ui/StockIcons.h)
    (void)cy;
    (void)flags;
    return SalLoadStockIcon(icon, cx);
}

HICON LoadArchiveIcon(int cx, int cy, UINT flags)
{
    (void)cy;
    (void)flags;
    return SalLoadStockIcon(StockIcon::CompressedFolder, cx); // archive (bundled)
}

BOOL DuplicateBackslashes(std::wstring& text) noexcept
{
    try
    {
        std::wstring escaped;
        escaped.reserve(text.size());
        for (wchar_t ch : text)
        {
            escaped.push_back(ch);
            if (ch == L'\\')
                escaped.push_back(ch);
        }
        text.swap(escaped);
        return TRUE;
    }
    catch (const std::bad_alloc&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return FALSE;
    }
    catch (const std::length_error&)
    {
        SetLastError(ERROR_NOT_ENOUGH_MEMORY);
        return FALSE;
    }
}

BOOL GetStringSid(std::wstring& stringSid)
{
    stringSid.clear();
    std::vector<uint8_t> sid;
    if (!gProcess->GetCurrentUserId(sid, stringSid).success)
    {
        TRACE_E("GetStringSid(): unable to read the process user.");
        stringSid.clear();
        return FALSE;
    }
    return TRUE;
}

BOOL GetSidMD5(BYTE* sidMD5)
{
    ZeroMemory(sidMD5, 16);

    std::vector<uint8_t> sid;
    std::wstring text;
    if (!gProcess->GetCurrentUserId(sid, text).success || sid.empty())
    {
        TRACE_E("GetSidMD5(): unable to read the process user.");
        return FALSE;
    }

    MD5 context;
    context.update(sid.data(), (unsigned int)sid.size());
    context.finalize();
    memcpy(sidMD5, context.digest, 16);
    return TRUE;
}

//****************************************************************************
//
// GetProcessIntegrityLevel (taken from MSDN)
// On success, returns TRUE and fills the DWORD referenced by 'integrityLevel'
// otherwise (on failure or on OS versions older than Vista) it returns FALSE
//

BOOL GetProcessIntegrityLevel(DWORD* integrityLevel)
{
    DWORD level = 0;
    if (!gProcess->GetCurrentIntegrityLevel(level).success)
        return FALSE;
    *integrityLevel = level;
    return TRUE;
}

// Wide sibling.
//
// THE HAZARD HERE IS THE COUNT, NOT THE STRING. 'lpcbData' is a size in BYTES on
// both sides of RegQueryValueW — it does NOT become a character count when the
// data goes wide. So every terminator calculation the narrow version does by
// indexing bytes has to be re-expressed: the last code unit lives at
// index (*lpcbData / sizeof(wchar_t)) - 1, and reserving room for a terminator
// costs sizeof(wchar_t), not 1. Getting that wrong would either truncate the
// last character or silently write one WCHAR past the caller's buffer.
LONG SalRegQueryValueW(HKEY hKey, LPCWSTR lpSubKey, LPWSTR lpData, PLONG lpcbData)
{
    // The byte-count terminator arithmetic described above lives in SalRegQueryValueCompat
    // (common/LegacyRegistryApi), which reads through IRegistry.
    return SalRegQueryValueCompat(hKey, lpSubKey, lpData, lpcbData);
}

// Collapsed into a forwarder onto SalRegQueryValueW above, whose signature this
// is byte-identical to. The body that used to live here was the NARROW original with (wchar_t*)
// casts bolted on: it indexed the wchar_t array with *lpcbData - a BYTE count - so an unterminated
// REG_SZ had its terminator written at byte offset 2 * (*lpcbData), past the caller's buffer.
// Exactly the hazard SalRegQueryValueW's own header comment warns about. Forwarding deletes the
// second, wrong copy of the terminator arithmetic rather than repairing it in parallel.
// NOTE: consts.h:2668 still declares a NARROW SalRegQueryValue inside extern "C", so nothing can
// reach this overload yet; widening that declaration is a separate ~10-caller cluster.
LONG SalRegQueryValue(HKEY hKey, LPCWSTR lpSubKey, LPWSTR lpData, PLONG lpcbData)
{
    return SalRegQueryValueW(hKey, lpSubKey, lpData, lpcbData);
}

LONG SalRegQueryValueEx(HKEY hKey, LPCWSTR lpValueName, LPDWORD lpReserved,
                        LPDWORD lpType, LPBYTE lpData, LPDWORD lpcbData)
{
    // Same contract as documented in the SDK: terminated strings, terminator room on
    // size queries (SalRegQueryValueExCompat, over IRegistry). lpReserved stays unused.
    (void)lpReserved;
    return SalRegQueryValueExCompat(hKey, lpValueName, lpType, lpData, lpcbData);
}

//******************************************************************************
//
// SalGetProcessId
//
// Works under W2K as well (SDK7.1 pretends that GetProcessId is available under W2K,
// but that is a mistake, and SDK8 already requires _WIN32_WINNT >= 0x0501 for GetProcessId
//
// As long as we want to support Windows 2000, we cannot statically link either GetProcessId() or ZwQueryInformationProcess.
//

DWORD SalGetProcessId(HANDLE hProcess)
{
    // called at the start of the process, so we cannot rely on global variables that are set later,
    // such as WindowsVistaAndLater or NtDLL
    static BOOL osDetected = FALSE;
    static BOOL vistaAndLater = FALSE;
    if (!osDetected)
    {
        vistaAndLater = SalIsWindowsVersionOrGreater(6, 0, 0);
        osDetected = TRUE;
    }
    DWORD ret = 0xffffffff;
    if (vistaAndLater)
    {
        // the function already existed in XPSP1, but there ZwQueryInformationProcess still worked 100%, see below
        typedef DWORD(WINAPI * PGetProcessId)(IN HANDLE Process);
        HINSTANCE hDLL = NOHANDLES(LoadLibraryA("kernel32.dll"));
        if (hDLL != NULL)
        {
            PGetProcessId pGetProcessId = (PGetProcessId)gModuleLoader->GetSymbol(hDLL, "GetProcessId");
            if (pGetProcessId != NULL)
                ret = pGetProcessId(hProcess);
            else
                TRACE_E("SalGetProcessId() failed while calling GetProcessId()");
            NOHANDLES(FreeLibrary(hDLL));
        }
    }
    else
    {
// for W2K and XP use the "undocumented" API http://msdn.microsoft.com/en-us/library/windows/desktop/ms687420%28v=vs.85%29.aspx
// which Microsoft threatens to discontinue eventually
#if !defined PROCESSINFOCLASS
        typedef LONG PROCESSINFOCLASS;
#endif
#if !defined PPEB
        typedef struct _PEB* PPEB;
#endif
#if !defined PROCESS_BASIC_INFORMATION
        typedef struct _PROCESS_BASIC_INFORMATION
        {
            PVOID Reserved1;
            PPEB PebBaseAddress;
            PVOID Reserved2[2];
            ULONG_PTR UniqueProcessId;
            PVOID Reserved3;
        } PROCESS_BASIC_INFORMATION;
#endif
        typedef NTSTATUS(WINAPI * PFN_ZWQUERYINFORMATIONPROCESS)(HANDLE, PROCESSINFOCLASS, PVOID, ULONG, PULONG);

        HINSTANCE hDLL = NOHANDLES(LoadLibraryA("ntdll.dll"));
        if (hDLL != NULL)
        {
            PFN_ZWQUERYINFORMATIONPROCESS fnProcInfo = PFN_ZWQUERYINFORMATIONPROCESS(gModuleLoader->GetSymbol(hDLL, "ZwQueryInformationProcess"));
            if (fnProcInfo != NULL)
            {
                PROCESS_BASIC_INFORMATION pbi;
                ZeroMemory(&pbi, sizeof(PROCESS_BASIC_INFORMATION));
                if (fnProcInfo(hProcess, 0, &pbi, sizeof(PROCESS_BASIC_INFORMATION), NULL) == 0) // STATUS_SUCCESS
                    ret = (DWORD)pbi.UniqueProcessId;
                else
                    TRACE_E("SalGetProcessId() failed while calling ZwQueryInformationProcess()");
            }
            else
                TRACE_E("SalGetProcessId() failed to get ZwQueryInformationProcess() proc address");
            NOHANDLES(FreeLibrary(hDLL));
        }
        else
            TRACE_E("SalGetProcessId() failed to load ntdll.dll");
    }
    return ret;
}
