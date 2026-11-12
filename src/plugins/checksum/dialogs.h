// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <atomic>
#include "command_actions.h"

class CCRCMD5Thread;
class CCalculateThread;
class CVerifyThread;

#define WM_USER_STARTWORK WM_APP + 555 // start work when dialog is visible (instead of in WM_INITDIALOG)
#define WM_USER_ENDWORK WM_APP + 556   // end work when worker thread ends

class FILELISTITEM
{
public:
    FILELISTITEM()
    {
        IconIndex = 0;
        Size = CQuadWord(0, 0);
        FileExist = FALSE;
    }

public:
    int IconIndex;  // no synchronization needed, see CSFVMD5Dialog::SetItemTextAndIcon()
    std::wstring Name; // unchanged after adding to the array = no synchronized access needed
    CQuadWord Size; // unchanged after adding to the array = no synchronized access needed
    BOOL FileExist; // unchanged after adding to the array = no synchronized access needed

    // the order in this array matches the listview columns (depends on configuration)
    // no synchronization needed, see CSFVMD5Dialog::SetItemTextAndIcon()
    std::wstring Hashes[HT_COUNT];
};

class CSFVMD5Dialog : public CDialog
{
public:
    CSFVMD5Dialog(int id, HWND parent, BOOL alwaysOnTop);
    ~CSFVMD5Dialog();

protected:
    void InitList(int columns[], int widths[], int numcols, SHashInfo* pHashInfo = NULL);
    void InitLayout(int id[], int n, int m);
    void RecalcLayout(int cx, int cy, int id[], int n, int m);
    void SaveSizes(int sizes[], int numcols, SHashInfo* pHashInfo = NULL);
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
    void ConvertPath(char* str, char from, char to);
    virtual void OnThreadEnd();
    void SetItemTextAndIcon(int row, int col, const wchar_t* text = NULL, int icon = -1);
    std::wstring GetItemTextOwnedW(int row, int col);
    void IncreaseProgress(const CQuadWord& delta);
    virtual void DeleteItem(int index);
    virtual bool NamedAvailable(unsigned command) { return false; }
    bool RouteNamed(unsigned command);
    bool InitializeActions();
    sally::plugin_actions::DialogActionWindow NamedActions;
    sally::plugin_actions::MainTargetOrigin Destination;
    std::atomic<std::uint64_t> ResultsGeneration{1};
    HWND NamedFocus = nullptr;
    unsigned ForwardCommand = 0;
    bool ForwardConsumed = false;
    const wchar_t* ActionContext = nullptr;
    std::shared_ptr<sally::checksum_actions::FocusSource> FocusSource = std::make_shared<sally::checksum_actions::FocusSource>();
    void ScrollToItem(int i);
    void AddFileListItem(const wchar_t* name, CQuadWord size, BOOL fileExist);
    void SetRowsDirty(int firstRow, int lastRow);

    void EnterDataCS() { HANDLES(EnterCriticalSection(&DataCS)); }
    void LeaveDataCS() { HANDLES(LeaveCriticalSection(&DataCS)); }

    HWND hParent;
    HWND hList;
    HIMAGELIST hImg;
    int listX, listY;
    int ctrlX[7], ctrlY[7];
    int minX, minY;

    CRITICAL_SECTION DataCS;  // critical section guarding data shared by the dialog and worker thread
    int ScheduledScrollIndex; // synchronized via DataCS
    int ScrollIndex;
    int DirtyRowMin;
    int DirtyRowMax;
    CQuadWord totalSize;
    CQuadWord CurrentSize;
    CQuadWord ScheduledCurrentSize; // synchronized via DataCS
    BOOL bScrollToItem;
    BOOL bAlwaysOnTop;
    HANDLE hThread;  // handle can be used only in the thread queue (closed automatically when the thread ends)
    DWORD iThreadID; // thread ID of 'hThread'
    BOOL bThreadRunning;
    BOOL bTerminateThread;
    BOOL ReadingDirectories; // directory enumeration is in progress
    BOOL StopReadingDirectories;
    BOOL bDisableNotification;
    TIndirectArray<FILELISTITEM> FileList;

    friend class CCalculateThread;
    friend class CVerifyThread;
    friend class CSFVMD5ListView;
};

class CSFVMD5ListView : public CWindow
{
public:
    CSFVMD5ListView(CSFVMD5Dialog* parent) : CWindow(ooAllocated) { Parent = parent; }

protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
    {
        if (uMsg == WM_VSCROLL)
            Parent->bScrollToItem = FALSE; // user is scrolling manually -> disable autoscroll
        return CWindow::WindowProc(uMsg, wParam, lParam);
    }

    CSFVMD5Dialog* Parent;
};

class CCRCMD5Thread : public CThread
{
public:
    CCRCMD5Thread(BOOL* terminate) : CThread(L"Hash Worker Thread")
    {
        Terminate = terminate;
    };
    virtual unsigned Body() = 0;
    BOOL* Terminate; // the BOOL itself lives in the dialog so it can be toggled from there (thread object auto-deallocates)
};

typedef struct _SEEDFILEINFO
{
    CQuadWord Size;
    bool bDir;
    DWORD Attr;
    wchar_t Name[1];
} SEEDFILEINFO;

typedef TIndirectArray<SEEDFILEINFO> TSeedFileList;

class CCalculateDialog : public CSFVMD5Dialog
{
public:
    CCalculateDialog(HWND parent, BOOL alwaysOnTop, TSeedFileList* pFileList, const wchar_t* sourcePath);

protected:
    BOOL AddDir(const std::wstring& path, size_t root, BOOL* ignoreAll);
    BOOL GetFileList();
    virtual void OnThreadEnd();
    bool NamedAvailable(unsigned command) override;
    std::wstring SelectedDigest(eHASH_TYPE type);
    void EnableButtons(BOOL bEnable);
    virtual void DeleteItem(int index);
    BOOL GetSaveFileName(std::wstring& fileName);
    void SaveHashes();
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
    void OnContextMenu(int x, int y, eHASH_TYPE forceCopyHash = HT_COUNT);
    void RefreshUI();

    TSeedFileList* pSeedFileList;
    std::wstring SourcePath;
    SHashInfo HashInfo[HT_COUNT];
    DWORD RefreshCounter;
    eHASH_TYPE SaveHashType = HT_MD5;

    friend class CCalculateThread;
};

#define DIGEST_MAX_SIZE 64
#define HASH_MAX_SIZE (2 * DIGEST_MAX_SIZE + 1)

struct FILEINFO
{
    // nothing in this structure changes after it is added to the array = no synchronized access needed
    std::wstring fileName;
    char digest[DIGEST_MAX_SIZE];
    CQuadWord size;
    BOOL bFileExist;
};

class CVerifyDialog : public CSFVMD5Dialog
{
public:
    CVerifyDialog(HWND parent, BOOL alwaysOnTop, const wchar_t* path, const wchar_t* file);

protected:
    void LTrimStr(char* str);
    //char* GetLine(FILE* f, char* buffer, int max);
    char* LoadFile(const wchar_t* name);
    BOOL AnalyzeSourceFile();
    BOOL LoadSourceFile();
    virtual void OnThreadEnd();
    bool NamedAvailable(unsigned command) override;
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    TIndirectArray<FILEINFO> fileList;
    std::wstring sourcePath;
    std::wstring sourceFile;
    SHashInfo* pHashInfo;
    BOOL bCanceled;
    int nCorrupt, nMissing, nSkipped;

    friend class CVerifyThread;
};

BOOL OpenCalculateDialog(HWND parent);
BOOL OpenVerifyDialog(HWND parent);

extern CWindowQueue ModelessQueue; // list of all modeless windows
extern CThreadQueue ThreadQueue;   // list of all dialog and worker threads

//****************************************************************************
//
// CCommonDialog
//
// Dialog centered to parent
//

class CCommonDialog : public CDialog
{
public:
    CCommonDialog(HINSTANCE hInstance, int resID, HWND hParent, CObjectOrigin origin = ooStandard);
    CCommonDialog(HINSTANCE hInstance, int resID, int helpID, HWND hParent, CObjectOrigin origin = ooStandard);

protected:
    INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

//****************************************************************************
//
// CConfigurationDialog
//

class CConfigurationDialog : public CCommonDialog
{
private:
public:
    CConfigurationDialog(HWND hParent);

    virtual void Transfer(CTransferInfo& ti);

    /*  protected:
    INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);*/
};
