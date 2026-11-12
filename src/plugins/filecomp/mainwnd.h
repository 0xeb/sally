// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "command_actions.h"
#include "deferred_close.h"

// ****************************************************************************
//
// CMainWindow
//

#define BI_TOOLBAR 0  // band with the toolbar
#define BI_DIFFLIST 1 // band with the combo box

#define IDC_REBAR 100
#define IDC_TOOLBAR 101
#define IDC_DIFFLIST 102
#define IDC_LEFTFILEVIEW 103
#define IDC_RIGHTFILEVIEW 104

// bitmap indices for the toolbar
#define BI_COPY 0
#define BI_SELECTALL 1
#define BI_FIRSTDIFF 2
#define BI_PREVDIFF 3
#define BI_NEXTDIFF 4
#define BI_LASTDIFF 5

#define REBAR_BORDER 2 // height of the gap below the rebar

// flags for CMainWindow::UpdateToolbarButtons()
#define UTB_DIFFSSELECTION 0x01
#define UTB_TEXTSELECTION 0x02
#define UTB_MENU 0x04
#define UTB_FORCEDISABLE 0x08
#define UTB_ALL (UTB_DIFFSSELECTION | UTB_TEXTSELECTION | UTB_MENU)

#define CW_CONTINUE 0 // keep going
#define CW_CANCEL 1   // cancel the operation
#define CW_EXIT 2     // cancel and exit the file comparator
#define CW_SILENT 3   // end the thread without a message box for the user

extern HCURSOR HWaitCursor;

extern HPALETTE Palette;
extern BOOL UsePalette;

extern CBandParams BandsParams[2];

extern LPCWSTR MAINWINDOW_CLASSNAME;

class CMainWindow : public CWindow
{
protected:
    std::wstring Path1WStr,
        Path2WStr;
    CFilecompPathContext PathContext;
    DWORD HeaderHeight;
    CFileHeaderWindow* LeftHeader;
    CFileHeaderWindow* RightHeader;
    HWND LeftFileViewHWnd;
    HWND RightFileViewHWnd;
    CFileViewWindow* FileView[2];
    int Active;
    CSplitBarWindow* SplitBar;
    CRebar* Rebar;
    LONG RebarHeight; // height of the rebar plus the gap below it
    CComboBox* ComboBox;
    HWND HToolbar;
    HIMAGELIST ToolbarImages;
    CIntIndexes LinesToChanges;
    CIntIndexes ChangesToLines[2]; // fvmStandard, fvmOnlyDifferences
    CIntIndexes ChangesLengths;
    CEditScript TextChanges; // data to fill combo box
    int DifferencesCount;
    LONG Height;
    LONG Width;
    double SplitProp, PrevSplitProp;
    BOOL Initialized;
    int SelectedDifference;
    BOOL DataValid;
    BOOL InputEnabled;
    int CancelWorker; // see the CW_xxx constants
    BOOL FirstCompare;
    CCompareOptions Options;
    //int DifferencesCount;
    CFileViewMode ViewMode;
    BOOL ShowWhiteSpace;
    BOOL ShowCaret;
    HANDLE WorkerEvent;
    BOOL Wait;
    BOOL OptionsChanged;
    BOOL DetailedDifferences;
    BOOL CalculatingDetailedDifferences;
    BOOL Recompare;
    BOOL bOptionsChangedBeingHandled; // Simple semaphore

    // for the binary comparator
    CBinaryChanges Changes;
    BOOL OutOfRange;
    UINT ShowCmd;

public:
    sally::plugin_actions::DialogActionWindow NamedActions;
    bool InitializeActions();
    bool ActionAvailable(unsigned command) const;
    bool RouteAction(unsigned command);
    SallyActionStatusV1 ExecuteAction(unsigned command);
    bool ProcessActionMessage(const MSG&);
    bool DeliverActionClose(std::uintptr_t ticket);
    void ActionMenuMessage(UINT message, WPARAM parameter, LPARAM detail);
    void RefreshActionLabels(HMENU menu = nullptr);
    HWND NamedFocus = nullptr;
    std::uint64_t ConfigurationGeneration = 1;
    HWND NamedSelectionFocus = nullptr;
    DWORD NamedSelectionFirst = 0, NamedSelectionLast = 0;
    bool NamedRestoringFocus = false;
    unsigned NamedSelectionTransition = 0;
    void CaptureComboSelection();
    void RestoreActionFocus();
    static LRESULT CALLBACK ComboSelectionInput(HWND, UINT, WPARAM, LPARAM, UINT_PTR, DWORD_PTR);
    std::uint64_t ContentGeneration = 1;
    bool NamedExecuting = false, NamedForwardPending = false;
    unsigned NamedForwardCommand = 0;
    bool NamedMenuActive = false, NamedMenuPending = false, NamedMenuDelivered = false, NamedMenuCaptured = false;
    SallyActionOriginV1 NamedMenuOrigin{};
    sally::filecomp::DeferredCloseRequest NamedClose;
    bool NamedCloseDelivering = false, NamedCloseAccepted = false;
    CMainWindow(const wchar_t* path1, const wchar_t* path2, CCompareOptions* options, UINT showCmd,
                const CFilecompPathContext* pathContext = nullptr);
    virtual ~CMainWindow();
    BOOL Init();
    void EnableInput(BOOL enable);
    void LayoutChilds();
    void ApplyHorizontalView(BOOL horizontal);
    void SelectDifference(int i, int cmd = 0, BOOL setSel = TRUE, BOOL center = TRUE);
    void SelectDifferenceByLine(int line, BOOL center);
    BOOL GetDifferenceRange(int line, int* start, int* end);
    void SelectDifferenceByOffset(QWORD offset, BOOL center);
    int FindDifference(QWORD offset);
    BOOL EnableToolbarButton(UINT cmd, BOOL enable);
    void UpdateToolbarButtons(DWORD flags);
    BOOL RebuildFileViewScripts(BOOL& cancel);
    void ResetComboBox(BOOL* cancel = NULL);
    void SaveRebarLayout();
    void RestoreRebarLayout();
    //void UpdateSelection();
    void SpawnWorker(const wchar_t* path1, const wchar_t* path2, BOOL recompare,
                     const CCompareOptions& options);
    void SetActiveFileView(CFileViewID id) { if (Active != id) NamedActions.Invalidate(); Active = id; }
    void SetWait(BOOL wait);
    int GetChangeFirstLine(int line)
    {
        return int(ChangesToLines[ViewMode][LinesToChanges[line]]);
    }
    template <class CChar>
    bool TextFilesDiffer(CTextCompareResults<CChar>* res, std::wstring& message, UINT& type, const wchar_t* (&encoding)[2]);
    friend class CFileViewWindow;

protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};
