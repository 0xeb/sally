// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

//****************************************************************************
//
// Copyright (c) 2023 Open Salamander Authors
//
// This is a part of the Open Salamander SDK library.
//
//****************************************************************************

#include "precomp.h"
#include "common/SalLanguageUi.h"
#include "../shared/LocalizedPropertySheet.h"

// ****************************************************************************
// VIEWER SECTION
// ****************************************************************************

#define IDX_TB_TERMINATOR -2
#define IDX_TB_SEPARATOR -1
#define IDX_TB_CUT 0
#define IDX_TB_COPY 1
#define IDX_TB_PASTE 2
#define IDX_TB_FILTER 3
#define IDX_TB_COUNT 4

#define FILTER_COUNT (CM_FILTER_LAST - CM_FILTER_FIRST + 1)

MENU_TEMPLATE_ITEM MenuTemplate[] =
    {
        {MNTT_PB, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        // Files
        {MNTT_PB, IDS_MENU_FILES, MNTS_B | MNTS_I | MNTS_A, CML_VIEWER_FILES, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_FILES_OPEN, MNTS_B | MNTS_I | MNTS_A, CM_VIEWER_OPEN, -1, 0, NULL},
        {MNTT_SP, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_FILES_EXIT, MNTS_B | MNTS_I | MNTS_A, CM_VIEWER_EXIT, -1, 0, NULL},
        {MNTT_PE},

        // Edit
        {MNTT_PB, IDS_MENU_EDIT, MNTS_B | MNTS_I | MNTS_A, CML_VIEWER_EDIT, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_EDIT_CUT, MNTS_B | MNTS_I | MNTS_A, CM_VIEWER_CUT, IDX_TB_CUT, 0, (DWORD*)vweCut},
        {MNTT_IT, IDS_MENU_EDIT_COPY, MNTS_B | MNTS_I | MNTS_A, CM_VIEWER_COPY, IDX_TB_COPY, 0, NULL},
        {MNTT_IT, IDS_MENU_EDIT_PASTE, MNTS_B | MNTS_I | MNTS_A, CM_VIEWER_PASTE, IDX_TB_PASTE, 0, (DWORD*)vwePaste},
        {MNTT_PE},

        // View
        {MNTT_PB, IDS_MENU_VIEW, MNTS_B | MNTS_I | MNTS_A, CML_VIEWER_VIEW, -1, 0, NULL},
        {MNTT_PB, IDS_MENU_FILTER, MNTS_B | MNTS_I | MNTS_A, CML_VIEWER_FILTER, IDX_TB_FILTER, 0, NULL},
        {MNTT_PE},
        {MNTT_PE},

        // Options
        {MNTT_PB, IDS_MENU_OPTIONS, MNTS_B | MNTS_I | MNTS_A, CML_VIEWER_OPTIONS, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_OPTIONS_CFG, MNTS_B | MNTS_I | MNTS_A, CM_VIEWER_CFG, -1, 0, NULL},
        {MNTT_PE},

        // Help
        {MNTT_PB, IDS_MENU_HELP, MNTS_B | MNTS_I | MNTS_A, CML_VIEWER_HELP, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_HELP_ABOUT, MNTS_B | MNTS_I | MNTS_A, CM_VIEWER_ABOUT, -1, 0, NULL},
        {MNTT_PE},

        {MNTT_PE}, // terminator
};

MENU_TEMPLATE_ITEM PopupMenuTemplate[] =
    {
        {MNTT_PB, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_EDIT_CUT, MNTS_B | MNTS_I | MNTS_A, CM_VIEWER_CUT, IDX_TB_CUT, 0, (DWORD*)vweCut},
        {MNTT_IT, IDS_MENU_EDIT_COPY, MNTS_B | MNTS_I | MNTS_A, CM_VIEWER_COPY, IDX_TB_COPY, 0, NULL},
        {MNTT_IT, IDS_MENU_EDIT_PASTE, MNTS_B | MNTS_I | MNTS_A, CM_VIEWER_PASTE, IDX_TB_PASTE, 0, (DWORD*)vwePaste},
        {MNTT_PE}, // terminator
};

struct CButtonData
{
    int ImageIndex;                   // zero base index
    WORD ToolTipResID;                // resource ID containing the tooltip string
    WORD ID;                          // generic command ID
    CViewerWindowEnablerEnum Enabler; // control variable that enables the button
};

CButtonData ToolBarButtons[] =
    {
        // ImageIndex     ToolTipResID     ID                Enabler
        {IDX_TB_CUT, IDS_TBTT_CUT, CM_VIEWER_CUT, vweCut},
        {IDX_TB_COPY, IDS_TBTT_COPY, CM_VIEWER_COPY, vweAlwaysEnabled},
        {IDX_TB_SEPARATOR},
        {IDX_TB_PASTE, IDS_TBTT_PASTE, CM_VIEWER_PASTE, vwePaste},
        {IDX_TB_SEPARATOR},
        {IDX_TB_FILTER, IDS_TBTT_FILTER, CM_VIEWER_FILTER, vweAlwaysEnabled},
        {IDX_TB_TERMINATOR}};

CWindowQueue ViewerWindowQueue("DemoPlug Viewers"); // list of all viewer windows
CThreadQueue ThreadQueue("DemoPlug Viewers");       // list of all viewer window threads

HACCEL ViewerAccels = NULL; // accelerators for the viewer

void WINAPI HTMLHelpCallback(HWND hWindow, UINT helpID)
{
    SalamanderGeneral->OpenHtmlHelp(hWindow, HHCDisplayContext, helpID, FALSE);
}

BOOL InitViewer()
{
    if (!InitializeWinLib(PluginNameEN, DLLInstance))
    {
        ReleaseWinLib(DLLInstance);
        return FALSE;
    }
    sally::demo_actions::Calls().Resume();
    SetWinLibStrings(LangStr(IDS_INVALID_NUM).c_str(), LangStr(IDS_PLUGINNAME).c_str());
    SetupWinLibHelp(HTMLHelpCallback);
    ViewerAccels = SalLoadAccelerators(DLLInstance, IDA_ACCELERATORS);
    return TRUE;
}

void ReleaseViewer()
{
    ReleaseWinLib(DLLInstance);
    DestroyAcceleratorTable(ViewerAccels);
    ViewerAccels = NULL;
}

/*   // viewer thread start variant without using the CThread object
struct CTVData
{
  BOOL AlwaysOnTop;
  const char *Name;
  int Left, Top, Width, Height;
  UINT ShowCmd;
  BOOL ReturnLock;
  HANDLE *Lock;
  BOOL *LockOwner;
  BOOL Success;
  HANDLE Continue;
};

unsigned WINAPI ViewerThreadBody(void *param)
{
  CALL_STACK_MESSAGE1("ViewerThreadBody()");
  SetThreadNameInVCAndTrace(L"DOP Viewer");
  TRACE_I("Begin");

  // sample application crash
//  int *p = 0;
//  *p = 0;       // ACCESS VIOLATION !

  CTVData *data = (CTVData *)param;

  CViewerWindow *window = new CViewerWindow;
  if (window != NULL)
  {
    if (data->ReturnLock)
    {
      *data->Lock = window->GetLock();
      *data->LockOwner = TRUE;
    }
    CALL_STACK_MESSAGE1("ViewerThreadBody::CreateWindowEx");
    if (!data->ReturnLock || *data->Lock != NULL)
    {
      if (CfgSavePosition && CfgWindowPlacement.length != 0)
      {
        WINDOWPLACEMENT place = CfgWindowPlacement;
        // GetWindowPlacement respects the taskbar so if it sits at the top or left,
        // the coordinates are offset by its size; correct them.
        RECT monitorRect;
        RECT workRect;
        SalamanderGeneral->MultiMonGetClipRectByRect(&place.rcNormalPosition, &workRect, &monitorRect);
        OffsetRect(&place.rcNormalPosition, workRect.left - monitorRect.left,
                   workRect.top - monitorRect.top);
        SalamanderGeneral->MultiMonEnsureRectVisible(&place.rcNormalPosition, TRUE);
        data->Left = place.rcNormalPosition.left;
        data->Top = place.rcNormalPosition.top;
        data->Width = place.rcNormalPosition.right - place.rcNormalPosition.left;
        data->Height = place.rcNormalPosition.bottom - place.rcNormalPosition.top;
        data->ShowCmd = place.showCmd;
      }

      // NOTE: on an existing window/dialog the top-most state is easy to apply:
      //   SetWindowPos(HWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);

      if (window->CreateEx(data->AlwaysOnTop ? WS_EX_TOPMOST : 0,
                           CWINDOW_CLASSNAME2,
                           "DOP Viewer",
                           WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                           data->Left,
                           data->Top,
                           data->Width,
                           data->Height,
                           NULL,
                           NULL,
                           DLLInstance,
                           window) != NULL)
      {
        CALL_STACK_MESSAGE1("ViewerThreadBody::ShowWindow");
        ShowWindow(window->HWindow, data->ShowCmd);
        SetForegroundWindow(window->HWindow);
        UpdateWindow(window->HWindow);
        data->Success = TRUE;
      }
      else
      {
        if (data->ReturnLock && *data->Lock != NULL) SalCloseEvent(*data->Lock);
      }
    }
  }

  CALL_STACK_MESSAGE1("ViewerThreadBody::SetEvent");
  std::string name(data->Name);
  BOOL openFile = data->Success;
  SetEvent(data->Continue);    // wake the main thread; the data are no longer valid past this point (=NULL)
  data = NULL;

  // if everything went well, open the requested file in the window
  if (openFile)
  {
    CALL_STACK_MESSAGE1("ViewerThreadBody::OpenFile");
    window->OpenFile(name, FALSE);

    CALL_STACK_MESSAGE1("ViewerThreadBody::message-loop");
    // message loop
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0))
    {
      if (!window->IsMenuBarMessage(&msg) &&
          !TranslateAccelerator(window->HWindow, ViewerAccels, &msg))
      {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
      }
    }
  }
  if (window != NULL)
    delete window;

  TRACE_I("End");
  return 0;
}

BOOL
CPluginInterfaceForViewer::ViewFile(const char *name, int left, int top, int width, int height,
                                    UINT showCmd, BOOL alwaysOnTop, BOOL returnLock, HANDLE *lock,
                                    BOOL *lockOwner, CSalamanderPluginViewerData *viewerData,
                                    int enumFilesSourceUID, int enumFilesCurrentIndex)
{
  // DemoPlug does not use 'viewerData'; otherwise we would pass the values (not references)
  // via CTVData to the viewer thread...

  CTVData data;
  data.AlwaysOnTop = alwaysOnTop;
  data.Name = name;
  data.Left = left;
  data.Top = top;
  data.Width = width;
  data.Height = height;
  data.ShowCmd = showCmd;
  data.ReturnLock = returnLock;
  data.Lock = lock;
  data.LockOwner = lockOwner;
  data.Success = FALSE;
  data.Continue = SalCreateEvent(false, false);
  if (data.Continue == NULL)
  {
    TRACE_E("Unable to create Continue event.");
    return FALSE;
  }

  if (ThreadQueue.StartThread(ViewerThreadBody, &data))
  {
    // wait until the thread processes the supplied data and returns results
    WaitForSingleObject(data.Continue, INFINITE);
  }
  else data.Success = FALSE;
  SalCloseEvent(data.Continue);
  return data.Success;
}
*/

class CViewerThread : public CThread
{
protected:
    std::wstring Name;
    int Left, Top, Width, Height;
    UINT ShowCmd;
    BOOL AlwaysOnTop;
    BOOL ReturnLock;

    HANDLE Continue; // after the following return values are filled the event switches to "signaled"
    HANDLE* Lock;
    BOOL* LockOwner;
    BOOL* Success;

    int EnumFilesSourceUID;    // UID of the source used to enumerate files in the viewer
    int EnumFilesCurrentIndex; // index of the first viewer file in the source

public:
    CViewerThread(const wchar_t* name, int left, int top, int width, int height,
                  UINT showCmd, BOOL alwaysOnTop, BOOL returnLock,
                  HANDLE* lock, BOOL* lockOwner, HANDLE contEvent,
                  BOOL* success, int enumFilesSourceUID,
                  int enumFilesCurrentIndex) : CThread(L"DOP Viewer")
    {
        Name = name != NULL ? name : L"";
        Left = left;
        Top = top;
        Width = width;
        Height = height;
        ShowCmd = showCmd;
        AlwaysOnTop = alwaysOnTop;
        ReturnLock = returnLock;

        Continue = contEvent;
        Lock = lock;
        LockOwner = lockOwner;
        Success = success;

        EnumFilesSourceUID = enumFilesSourceUID;
        EnumFilesCurrentIndex = enumFilesCurrentIndex;
    }

    virtual unsigned Body();
    void CompleteStartup(BOOL success)
    {
        if (!Continue) return;
        if (!success && ReturnLock && Lock && *Lock) { CloseHandle(*Lock); *Lock = NULL; }
        if (!success && ReturnLock && LockOwner) *LockOwner = FALSE;
        if (Success) *Success = success;
        const auto event = Continue; Continue = NULL; Lock = NULL; LockOwner = NULL; Success = NULL;
        SetEvent(event);
    }
};

unsigned
CViewerThread::Body()
{
    CALL_STACK_MESSAGE1("CViewerThread::Body()");
    TRACE_I("Begin");

    // sample application crash
    //  int *p = 0;
    //  *p = 0;       // ACCESS VIOLATION !

    struct Startup { CViewerThread& Owner; ~Startup() { Owner.CompleteStartup(FALSE); } } startup{*this};
    struct DeleteWindow
    {
        void operator()(CViewerWindow* window) const
        {
            if (window && window->HWindow && IsWindow(window->HWindow)) DestroyWindow(window->HWindow);
            delete window;
        }
    };
    std::unique_ptr<CViewerWindow, DeleteWindow> owned(new CViewerWindow(EnumFilesSourceUID, EnumFilesCurrentIndex));
    CViewerWindow* window = owned.get();
    if (window != NULL)
    {
        if (ReturnLock)
        {
            *Lock = window->GetLock();
            *LockOwner = TRUE;
        }
        CALL_STACK_MESSAGE1("ViewerThreadBody::CreateWindowEx");
        if (!ReturnLock || *Lock != NULL)
        {
            const auto configuration = sally::demo_actions::Configuration().Read().Values;
            if (configuration.SavePosition && configuration.Placement.length != 0)
            {
                WINDOWPLACEMENT place = configuration.Placement;
                // GetWindowPlacement respects the taskbar so if it sits at the top or left,
                // the coordinates are offset by its size; correct them.
                RECT monitorRect;
                RECT workRect;
                SalamanderGeneral->MultiMonGetClipRectByRect(&place.rcNormalPosition, &workRect, &monitorRect);
                OffsetRect(&place.rcNormalPosition, workRect.left - monitorRect.left,
                           workRect.top - monitorRect.top);
                SalamanderGeneral->MultiMonEnsureRectVisible(&place.rcNormalPosition, TRUE);
                Left = place.rcNormalPosition.left;
                Top = place.rcNormalPosition.top;
                Width = place.rcNormalPosition.right - place.rcNormalPosition.left;
                Height = place.rcNormalPosition.bottom - place.rcNormalPosition.top;
                ShowCmd = place.showCmd;
            }

            // NOTE: on an existing window/dialog the top-most state is easy to apply:
            //   SetWindowPos(HWindow, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE);

            if (window->CreateEx(AlwaysOnTop ? WS_EX_TOPMOST : 0,
                                 CWINDOW_CLASSNAME2,
                                 L"DOP Viewer",
                                 WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                 Left,
                                 Top,
                                 Width,
                                 Height,
                                 NULL,
                                 NULL,
                                 DLLInstance,
                                 window) != NULL)
            {
                CALL_STACK_MESSAGE1("ViewerThreadBody::ShowWindow");
                ShowWindow(window->HWindow, ShowCmd);
                SetForegroundWindow(window->HWindow);
                UpdateWindow(window->HWindow);
                *Success = TRUE;
            }
            else
            {
                if (ReturnLock && *Lock != NULL) { SalCloseEvent(*Lock); *Lock = NULL; }
            }
        }
    }

    CALL_STACK_MESSAGE1("ViewerThreadBody::SetEvent");
    BOOL openFile = *Success;
    CompleteStartup(openFile);

    // if everything went well, open the requested file in the window
    if (openFile)
    {
        CALL_STACK_MESSAGE1("ViewerThreadBody::OpenFile");
        window->OpenFile(Name.c_str(), FALSE);

        CALL_STACK_MESSAGE1("ViewerThreadBody::message-loop");
        // message loop
        MSG msg;
        while (window->HWindow && IsWindow(window->HWindow) && GetMessageW(&msg, NULL, 0, 0) > 0)
        {
            if (msg.message == WM_CLOSE && msg.hwnd == window->HWindow)
            {
                DispatchMessageW(&msg); continue;
            }
            CViewerWindow::ActionInteraction interaction(*window);
            if (!window->IsMenuBarMessage(&msg) && !window->Commands.HandleMessage(msg) &&
                (window->Commands.Connected() || !TranslateAccelerator(window->HWindow, ViewerAccels, &msg)))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }
    owned.reset();

    TRACE_I("End");
    return 0;
}

BOOL WINAPI
CPluginInterfaceForViewer::ViewFile(const wchar_t* name, int left, int top, int width, int height,
                                    UINT showCmd, BOOL alwaysOnTop, BOOL returnLock, HANDLE* lock,
                                    BOOL* lockOwner, CSalamanderPluginViewerData* viewerData,
                                    int enumFilesSourceUID, int enumFilesCurrentIndex)
{
    if (returnLock)
    {
        if (!lock || !lockOwner) return FALSE;
        *lock = NULL; *lockOwner = FALSE;
    }
    HANDLE event = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (!event) return FALSE;
    struct CloseEvent { HANDLE Event; ~CloseEvent() { CloseHandle(Event); } } close{event};
    BOOL success = FALSE;
    try
    {
        std::unique_ptr<CViewerThread> thread(new CViewerThread(name, left, top, width, height,
            showCmd, alwaysOnTop, returnLock, lock, lockOwner, event, &success,
            enumFilesSourceUID, enumFilesCurrentIndex));
        if (!sally::demo_actions::StartThread(thread.get())) return FALSE;
        thread.release();
        return SalWaitForSingleObject(event, INFINITE) == WAIT_OBJECT_0 && success;
    }
    catch (...) { return FALSE; }
}

//
// ****************************************************************************
// CRendererWindow
//

CRendererWindow::CRendererWindow()
    : CWindow(ooStatic)
{
    try
    {
        const auto language = sally::ui::ProcessDialogLanguage();
        // Filenames can use any script, independently of the UI language.
        // Select the system UI font instead of the raster DC default, keeping
        // the same owned font for painting and font/row-metric queries.
        const auto font = Sally::Appearance::LocalizedDialogFont(Sally::Appearance::SystemDialogFont(0), language);
        TextFont = HANDLES(CreateFontIndirectW(&font));
    }
    catch (...) {} // retain the native default if font discovery fails
}

CRendererWindow::~CRendererWindow()
{
    if (TextFont) HANDLES(DeleteObject(TextFont));
}

void CRendererWindow::OnContextMenu(const POINT* p)
{
    CViewerWindow::ActionInteraction interaction(*Viewer);
    const bool connected = Viewer->Commands.Connected();
    SallyActionOriginV1 origin{};
    if (connected && !Viewer->Commands.CaptureMenu(origin)) return;
    auto* popup = SalamanderGUI->CreateMenuPopup();
    if (!popup) { Viewer->Commands.EndMenu(); return; }
    struct Scope
    {
        CViewerWindow& Viewer; CGUIMenuPopupAbstract* Popup;
        ~Scope() { Viewer.Commands.EndMenu(); SalamanderGUI->DestroyMenuPopup(Popup); }
    } scope{*Viewer, popup};
    popup->LoadFromTemplate(HLanguage, PopupMenuTemplate, Viewer->Enablers, Viewer->HGrayToolBarImageList,
        Viewer->HHotToolBarImageList);
    popup->SetStyle(MENU_POPUP_UPDATESTATES); Viewer->UpdateActionMenu(popup);
    const auto command = popup->Track(MENU_TRACK_RIGHTBUTTON | MENU_TRACK_RETURNCMD | MENU_TRACK_NONOTIFY,
        p->x, p->y, HWindow, NULL);
    Viewer->Commands.EndMenu();
    if (command)
    {
        if (connected) Viewer->Commands.Route(command, &origin);
        else SendMessageW(Viewer->HWindow, WM_COMMAND, command, 0);
    }
}

LRESULT
CRendererWindow::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_GETFONT:
        return reinterpret_cast<LRESULT>(TextFont);
    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hDC = HANDLES(BeginPaint(HWindow, &ps));
        if (hDC != NULL)
        {
            SetBkColor(hDC, RGB(70, 110, 200));
            SetTextColor(hDC, RGB(0, 0, 0));
            const auto previousFont = TextFont ? SelectObject(hDC, TextFont) : nullptr;
            TEXTMETRICW metrics{};
            GetTextMetricsW(hDC, &metrics);
            const auto lineHeight = TextFont ? (std::max)(18L, metrics.tmHeight + 3) : 18;
            int i;
            for (i = 0; i < 12; i++)
                TextOutW(hDC, 5, 5 + i * lineHeight, Viewer->Name.c_str(), (int)Viewer->Name.size());
            if (previousFont) SelectObject(hDC, previousFont);

            CSalamanderPNGAbstract* salamanderPNG = SalamanderGeneral->GetSalamanderPNG();
            // for simplicity we skip error handling
            HBITMAP hBmp = salamanderPNG->LoadPNGBitmap(DLLInstance, MAKEINTRESOURCEW(IDB_GRAYALPHA_PNG), SALPNG_GETALPHA | SALPNG_PREMULTIPLE, 0);

            // obtain DIB details from the handle
            DIBSECTION dibSec;
            GetObject(hBmp, sizeof(dibSec), &dibSec);

            // example: tint the data green via direct access
            DWORD* ptr = (DWORD*)dibSec.dsBm.bmBits;
            int iterator;
            for (iterator = 0; iterator < dibSec.dsBm.bmWidth * dibSec.dsBm.bmHeight; iterator++)
            {
                DWORD argb = ptr[iterator];
                BYTE clrR = (BYTE)((argb & 0x00FF0000) >> 16);
                BYTE clrG = (BYTE)((argb & 0x0000FF00) >> 8);
                BYTE clrB = (BYTE)((argb & 0x000000FF));
                BYTE alpha = (BYTE)((argb & 0xFF000000) >> 24);
                clrR = clrR / 2;
                clrB = clrB / 2;
                ptr[iterator] = (DWORD)alpha << 24 | (DWORD)clrR << 16 | (DWORD)clrG << 8 | (DWORD)clrB;
            }

            HDC hMemDC = HANDLES(CreateCompatibleDC(NULL));
            HBITMAP hOldBitmap = (HBITMAP)SelectObject(hMemDC, hBmp);

            BLENDFUNCTION bf;
            bf.BlendOp = AC_SRC_OVER;
            bf.BlendFlags = 0;
            bf.AlphaFormat = AC_SRC_ALPHA; // use source alpha
            bf.SourceConstantAlpha = 0xff; // opaque (disable constant alpha)
            AlphaBlend(hDC, 30, 30, dibSec.dsBm.bmWidth, dibSec.dsBm.bmHeight, hMemDC, 0, 0, dibSec.dsBm.bmWidth, dibSec.dsBm.bmHeight, bf);

            SelectObject(hMemDC, hOldBitmap);
            HANDLES(DeleteDC(hMemDC));
            DeleteObject(hBmp);
        }
        HANDLES(EndPaint(HWindow, &ps));
        return 0;
    }

    case WM_COMMAND:
    {
        SendMessage(Viewer->HWindow, WM_COMMAND, wParam, lParam); // forward commands from context menu
        break;
    }

    case WM_RBUTTONDOWN:
    {
        POINT p;
        GetCursorPos(&p);
        OnContextMenu(&p);
        break;
    }
    }
    return CWindow::WindowProc(uMsg, wParam, lParam);
}

//
// ****************************************************************************
// CViewerWindow
//

CViewerWindow::CViewerWindow(int enumFilesSourceUID, int enumFilesCurrentIndex) : CWindow(ooStatic)
{
    Lock = NULL;
    Name.clear();
    Renderer.Viewer = this;
    HRebar = NULL;
    MainMenu = NULL;
    MenuBar = NULL;
    ToolBar = NULL;
    HGrayToolBarImageList = NULL;
    HHotToolBarImageList = NULL;

    EnumFilesSourceUID = enumFilesSourceUID;
    EnumFilesCurrentIndex = enumFilesCurrentIndex;

    ZeroMemory(Enablers, sizeof(Enablers));
}

BOOL CViewerWindow::IsMenuBarMessage(CONST MSG* lpMsg)
{
    if (MenuBar == NULL)
        return FALSE;
    ActionInteraction interaction(*this);
    return MenuBar->IsMenuBarMessage(lpMsg);
}

BOOL CViewerWindow::InitializeGraphics()
{
    HBITMAP hTmpMaskBitmap;
    HBITMAP hTmpGrayBitmap;
    HBITMAP hTmpColorBitmap;

    CSalamanderPNGAbstract* salamanderPNG = SalamanderGeneral->GetSalamanderPNG();
    hTmpColorBitmap = salamanderPNG->LoadPNGBitmap(DLLInstance, MAKEINTRESOURCEW(SalamanderGeneral->CanUse256ColorsBitmap() ? IDB_TOOLBAR256_PNG : IDB_TOOLBAR16_PNG), 0, 0);
    if (hTmpColorBitmap != NULL) // store the acquired bitmap handle in HANDLES
        HANDLES_ADD(__htBitmap, __hoCreateDIBitmap, hTmpColorBitmap);

    BOOL ok = SalamanderGUI->CreateGrayscaleAndMaskBitmaps(hTmpColorBitmap, RGB(255, 0, 255),
                                                           hTmpGrayBitmap, hTmpMaskBitmap);
    if (ok) // put the obtained bitmap handles into HANDLES (manual insertion example; easier
    {       // in this scenario DeleteObject follows immediately, so use the NOHANDLES macro with DeleteObject)
        HANDLES_ADD(__htBitmap, __hoCreateDIBitmap, hTmpGrayBitmap);
        HANDLES_ADD(__htBitmap, __hoCreateDIBitmap, hTmpMaskBitmap);
    }
    HHotToolBarImageList = ImageList_Create(16, 16, ILC_MASK | ILC_COLORDDB, IDX_TB_COUNT, 1);
    HGrayToolBarImageList = ImageList_Create(16, 16, ILC_MASK | ILC_COLORDDB, IDX_TB_COUNT, 1);
    ImageList_Add(HHotToolBarImageList, hTmpColorBitmap, hTmpMaskBitmap);
    ImageList_Add(HGrayToolBarImageList, hTmpGrayBitmap, hTmpMaskBitmap);
    HANDLES(DeleteObject(hTmpMaskBitmap));
    HANDLES(DeleteObject(hTmpGrayBitmap));
    HANDLES(DeleteObject(hTmpColorBitmap));
    return TRUE;
}

BOOL CViewerWindow::ReleaseGraphics()
{
    if (HHotToolBarImageList != NULL)
        ImageList_Destroy(HHotToolBarImageList);
    if (HGrayToolBarImageList != NULL)
        ImageList_Destroy(HGrayToolBarImageList);
    return TRUE;
}

void CViewerWindow::UpdateEnablers()
{
    //  Enablers[vweCut] = Renderer.Database.IsOpened();
    //  Enablers[vwePaste] = lstrcmpi(Renderer.Database.GetParserName(), "csv") == 0;
    if (ToolBar != NULL)
        ToolBar->UpdateItemsState();
}

BOOL CViewerWindow::FillToolBar()
{
    TLBI_ITEM_INFO2 tii;
    tii.Mask = TLBI_MASK_IMAGEINDEX | TLBI_MASK_ID | TLBI_MASK_ENABLER | TLBI_MASK_STYLE;

    ToolBar->SetImageList(HGrayToolBarImageList);
    ToolBar->SetHotImageList(HHotToolBarImageList);

    int i;
    for (i = 0; ToolBarButtons[i].ImageIndex != IDX_TB_TERMINATOR; i++)
    {
        if (ToolBarButtons[i].ImageIndex == IDX_TB_SEPARATOR)
        {
            tii.Style = TLBI_STYLE_SEPARATOR;
        }
        else
        {
            if (ToolBarButtons[i].ImageIndex == IDX_TB_FILTER)
                tii.Style = TLBI_STYLE_DROPDOWN | TLBI_STYLE_WHOLEDROPDOWN;
            else
                tii.Style = 0;
            tii.ImageIndex = ToolBarButtons[i].ImageIndex;
            tii.ID = ToolBarButtons[i].ID;
            if (ToolBarButtons[i].Enabler == vweAlwaysEnabled)
                tii.Enabler = NULL;
            else
                tii.Enabler = Enablers + ToolBarButtons[i].Enabler;
        }
        ToolBar->InsertItem2(0xFFFFFFFF, TRUE, &tii);
    }

    // iterate over the enablers
    ToolBar->UpdateItemsState();
    return TRUE;
}

BOOL CViewerWindow::InsertMenuBand()
{
    REBARBANDINFO rbbi;
    ZeroMemory(&rbbi, sizeof(rbbi));

    rbbi.cbSize = sizeof(REBARBANDINFO);
    rbbi.fMask = RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE | RBBIM_ID;
    rbbi.cxMinChild = MenuBar->GetNeededWidth();
    rbbi.cyMinChild = MenuBar->GetNeededHeight();
    rbbi.fStyle = RBBS_NOGRIPPER;
    rbbi.hwndChild = MenuBar->GetHWND();
    rbbi.wID = BANDID_MENU;
    SendMessage(HRebar, RB_INSERTBAND, (WPARAM)0, (LPARAM)&rbbi);
    return TRUE;
}

BOOL CViewerWindow::InsertToolBarBand()
{
    REBARBANDINFO rbbi;
    ZeroMemory(&rbbi, sizeof(rbbi));

    rbbi.cbSize = sizeof(REBARBANDINFO);
    rbbi.fMask = RBBIM_SIZE | RBBIM_CHILD | RBBIM_CHILDSIZE | RBBIM_STYLE | RBBIM_ID;
    rbbi.cxMinChild = ToolBar->GetNeededWidth();
    rbbi.cyMinChild = ToolBar->GetNeededHeight();
    rbbi.cx = 10000;
    rbbi.fStyle = RBBS_NOGRIPPER;
    rbbi.hwndChild = ToolBar->GetHWND();
    rbbi.wID = BANDID_TOOLBAR;
    SendMessage(HRebar, RB_INSERTBAND, (WPARAM)1, (LPARAM)&rbbi);
    return TRUE;
}

void CViewerWindow::LayoutWindows()
{
    RECT r;
    GetClientRect(HWindow, &r);
    SendMessage(HWindow, WM_SIZE, SIZE_RESTORED,
                MAKELONG(r.right - r.left, r.bottom - r.top));
}

void FillMenuFilter(CGUIMenuPopupAbstract* popup, int cmdFirst, int filterCount)
{
    popup->RemoveAllItems();

    MENU_ITEM_INFO mi;
    memset(&mi, 0, sizeof(mi));
    mi.Mask = MENU_MASK_TYPE | MENU_MASK_ID | MENU_MASK_STRING | MENU_MASK_STATE;
    mi.Type = MENU_TYPE_STRING;
    mi.State = 0;

    int index = 0;
    while (index < filterCount)
    {
        const std::wstring label = SPLFormatStringOwned(L"&%d %s %d", index < 9 ? index + 1 : 0, LangStr(IDS_FILTER).c_str(), index + 1);
        std::vector<wchar_t> mutableLabel(label.begin(), label.end());
        mutableLabel.push_back(L'\0');
        mi.String = mutableLabel.data();
        mi.ID = cmdFirst + index;
        popup->InsertItem(-1, TRUE, &mi);
        index++;
    }
}

LRESULT
CViewerWindow::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    if (uMsg == WM_CLOSE && (ActionInteractionDepth || Commands.Interacting()))
    {
        ActionClosePending = true; return 0;
    }
    if (uMsg == WM_EXITMENULOOP && ActionClosePending && !ActionInteractionDepth)
    {
        ActionClosePending = false; PostMessageW(HWindow, WM_CLOSE, 0, 0);
    }
    switch (uMsg)
    {
    case WM_CREATE:
    {
        InitializeGraphics();
        DragAcceptFiles(HWindow, TRUE); // drag&drop open file
        MainMenu = SalamanderGUI->CreateMenuPopup();
        if (MainMenu == NULL)
            return -1;
        ToolBar = SalamanderGUI->CreateToolBar(HWindow);
        if (ToolBar == NULL)
            return -1;
        MainMenu->LoadFromTemplate(HLanguage, MenuTemplate, Enablers, HGrayToolBarImageList, HHotToolBarImageList);
        MenuBar = SalamanderGUI->CreateMenuBar(MainMenu, HWindow);
        if (MenuBar == NULL)
            return -1;

        RECT r;
        GetClientRect(HWindow, &r);
        HRebar = CreateWindowEx(WS_EX_TOOLWINDOW, REBARCLASSNAME, L"",
                                WS_VISIBLE | /*WS_BORDER |  */ WS_CHILD |
                                    WS_CLIPCHILDREN | WS_CLIPSIBLINGS |
                                    RBS_VARHEIGHT | CCS_NODIVIDER |
                                    RBS_BANDBORDERS | CCS_NOPARENTALIGN |
                                    RBS_AUTOSIZE,
                                0, 0, r.right, r.bottom, // dummy
                                HWindow, (HMENU)0, DLLInstance, NULL);

        // we do not want visual styles for the rebar
        SalamanderGUI->DisableWindowVisualStyles(HRebar);

        Renderer.CreateEx(WS_EX_STATICEDGE /*WS_EX_CLIENTEDGE*/,
                          CWINDOW_CLASSNAME2,
                          L"",
                          WS_VISIBLE | WS_CHILD | WS_VSCROLL | WS_HSCROLL | WS_CLIPSIBLINGS,
                          0,
                          0,
                          0,
                          0,
                          HWindow,
                          NULL,
                          DLLInstance,
                          &Renderer);

        MenuBar->CreateWnd(HRebar);
        InsertMenuBand();
        ToolBar->CreateWnd(HRebar);
        FillToolBar();
        InsertToolBarBand();
        if (!ViewerWindowQueue.Add(new CWindowQueueItem(HWindow)) || !InitializeActions()) return -1;
        break;
    }

    case WM_ERASEBKGND:
    {
        return TRUE;
    }

    case WM_DESTROY:
    {
        Commands.Close();
        DragAcceptFiles(HWindow, FALSE); // drag&drop open file
        WINDOWPLACEMENT placement{}; placement.length = sizeof(placement);
        if (GetWindowPlacement(HWindow, &placement)) sally::demo_actions::Configuration().RememberPlacement(placement);
        if (ActionInteractionDepth) ActionGuiPending = true;
        else ReleaseActionGui();

        ViewerWindowQueue.Remove(HWindow);

        if (Lock != NULL)
        {
            SalSetEvent(Lock);
            Lock = NULL;
        }
        PostQuitMessage(0);
        break;
    }

    case WM_DROPFILES: // drag&drop open file
    {
        const UINT drag = DragQueryFileW((HDROP)wParam, 0xFFFFFFFF, NULL, 0); // how many files were dropped
        if (drag > 0)
        {
            const UINT length = DragQueryFileW((HDROP)wParam, 0, NULL, 0);
            std::vector<wchar_t> path((size_t)length + 1, L'\0');
            if (DragQueryFileW((HDROP)wParam, 0, path.data(), (UINT)path.size()) == length)
                OpenFile(path.data());
        }
        DragFinish((HDROP)wParam);
        break;
    }

    case WM_NOTIFY:
    {
        LPNMHDR lphdr = (LPNMHDR)lParam;
        if (lphdr->code == RBN_AUTOSIZE)
        {
            LayoutWindows();
            return 0;
        }
        break;
    }

    case WM_SIZE:
    {
        if (Renderer.HWindow != NULL && HRebar != NULL && MenuBar != NULL)
        {
            RECT r;
            GetClientRect(HWindow, &r);

            RECT rebarRect;
            GetWindowRect(HRebar, &rebarRect);
            int rebarHeight = rebarRect.bottom - rebarRect.top;

            HDWP hdwp = HANDLES(BeginDeferWindowPos(2));
            if (hdwp != NULL)
            {
                // +4: when widening the window the last four pixels refused to repaint
                // in the rebar; even after hours I could not find the cause; Salamander handles it fine;
                // this workaround suffices for now; maybe I will remember the cause later
                hdwp = HANDLES(DeferWindowPos(hdwp, HRebar, NULL,
                                              0, 0, r.right + 4, rebarHeight,
                                              SWP_NOACTIVATE | SWP_NOZORDER));

                hdwp = HANDLES(DeferWindowPos(hdwp, Renderer.HWindow, NULL,
                                              0, rebarHeight, r.right, r.bottom - rebarHeight,
                                              SWP_NOACTIVATE | SWP_NOZORDER));
                HANDLES(EndDeferWindowPos(hdwp));
            }
        }
        break;
    }

    case WM_SYSCOLORCHANGE:
    {
        // color remapping should happen here
        TRACE_I("CViewerWindow::WindowProc - WM_SYSCOLORCHANGE");
        break;
    }

    case WM_USER_VIEWERCFGCHNG:
    {
        if (ActionRevision != UINT64_MAX) ++ActionRevision;
        Commands.Invalidate();
        // configuration changes of the plugin should take effect here
        TRACE_I("CViewerWindow::WindowProc - config has changed");
        InvalidateRect(HWindow, NULL, TRUE);
        return 0;
    }

    case WM_USER_SETTINGCHANGE:
    {
        if (MenuBar != NULL)
            MenuBar->SetFont();
        if (ToolBar != NULL)
            ToolBar->SetFont();
        return 0;
    }

    case WM_ACTIVATE:
    {
        if (!LOWORD(wParam))
        {
            // keeps the main window from refreshing when leaving the viewer
            SalamanderGeneral->SkipOneActivateRefresh();
        }
        break;
    }

    case WM_SYSKEYDOWN:
    case WM_KEYDOWN:
    {
        if (wParam == VK_ESCAPE)
            PostMessage(HWindow, WM_CLOSE, 0, 0);

        BOOL ctrlPressed = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
        BOOL shiftPressed = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        BOOL altPressed = (GetKeyState(VK_MENU) & 0x8000) != 0;
        if ((wParam == VK_F10 && shiftPressed || wParam == VK_APPS))
        {
            POINT p;
            p.x = 0;
            p.y = 0;
            ClientToScreen(Renderer.HWindow, &p);
            Renderer.OnContextMenu(&p);
            return 0;
        }

        if (!Commands.Connected() && wParam == VK_SPACE)
        {
            if (!ctrlPressed && !altPressed)
            {
                BOOL ok = FALSE;
                BOOL srcBusy = FALSE;
                BOOL noMoreFiles = FALSE;
                std::wstring fileName;
                if (shiftPressed) // obsolete hotkey: use Backspace instead (see PictView, File/Other Files for the key bindings)
                {
                    ok = SPLGetAdjacentFileNameForViewerOwned(
                        SalamanderGeneral, TRUE, EnumFilesSourceUID,
                        &EnumFilesCurrentIndex, Name.c_str(), FALSE, TRUE,
                        fileName, &noMoreFiles, &srcBusy);
                }
                else
                {
                    ok = SPLGetAdjacentFileNameForViewerOwned(
                        SalamanderGeneral, FALSE, EnumFilesSourceUID,
                        &EnumFilesCurrentIndex, Name.c_str(), FALSE, TRUE,
                        fileName, &noMoreFiles, &srcBusy);
                }

                if (ok)
                    OpenFile(fileName.c_str()); // use the new name
                else
                {
                    if (noMoreFiles)
                        TRACE_I("Next/previous file does not exist.");
                    else
                    {
                        if (srcBusy)
                            TRACE_I("Connected panel or Find window is busy, please try to repeat your request later.");
                        else
                        {
                            if (EnumFilesSourceUID == -1)
                                TRACE_I("This service is not available from archive nor file system path.");
                            else
                                TRACE_I("Connected panel or Find window does not contain original list of files.");
                        }
                    }
                }
                return 0;
            }
        }
        break;
    }

        /*
    case WM_USER_ENTERMENULOOP: TRACE_I("enter loop"); break;
    case WM_USER_LEAVEMENULOOP: TRACE_I("leave loop"); break;
    case WM_USER_LEAVEMENULOOP2: TRACE_I("leave loop2"); break;
    case WM_USER_UNINITMENUPOPUP : TRACE_I("uninit popup"); break;
    case WM_USER_CONTEXTMENU: TRACE_I("context menu"); break;
    */

    case WM_USER_ENTERMENULOOP:
        ActionMenuCaptured = ActionMenuPending = ActionMenuDelivered = false;
        break;
    case WM_USER_LEAVEMENULOOP:
    case WM_USER_LEAVEMENULOOP2:
        Commands.EndMenu(); ActionMenuPending = ActionMenuCaptured;
        break;
    case WM_USER_INITMENUPOPUP:
    {
        if (Commands.Connected() && !ActionMenuCaptured) ActionMenuCaptured = Commands.CaptureMenu(ActionMenuOrigin);
        CGUIMenuPopupAbstract* popup = (CGUIMenuPopupAbstract*)wParam;
        WORD popupID = HIWORD(lParam);
        switch (popupID)
        {
        case CML_VIEWER_FILTER:
        {
            FillMenuFilter(popup, CM_FILTER_FIRST, FILTER_COUNT);
            break;
        }
        }
        UpdateActionMenu(popup);
        return 0;
    }

    case WM_USER_TBDROPDOWN:
    {
        ActionInteraction interaction(*this);
        if (ToolBar != NULL && ToolBar->GetHWND() == (HWND)wParam)
        {
            int index = (int)lParam;
            TLBI_ITEM_INFO2 tii;
            tii.Mask = TLBI_MASK_ID;
            if (!ToolBar->GetItemInfo2(index, TRUE, &tii))
                return 0;

            RECT r;
            ToolBar->GetItemRect(index, r);

            switch (tii.ID)
            {
            case CM_VIEWER_FILTER:
            {
                const bool connected = Commands.Connected(); SallyActionOriginV1 origin{};
                if (connected && !Commands.CaptureMenu(origin)) break;
                struct EndMenu { sally::plugin_actions::DialogActionWindow& Commands; ~EndMenu() { Commands.EndMenu(); } } end{Commands};
                CGUIMenuPopupAbstract* popup = SalamanderGUI->CreateMenuPopup();
                if (popup != NULL)
                {
                    FillMenuFilter(popup, CM_FILTER_FIRST, FILTER_COUNT);
                    UpdateActionMenu(popup);

                    // using windows popup menu
                    HMENU hMenu = CreatePopupMenu();
                    popup->FillMenuHandle(hMenu);
                    TPMPARAMS tpm;
                    tpm.cbSize = sizeof(tpm);
                    tpm.rcExclude = r;
                    DWORD flags = TPM_LEFTALIGN | TPM_RETURNCMD | TPM_NONOTIFY;
                    if (LOWORD(wParam) == IDC_CE_PB)
                        flags |= TPM_HORIZONTAL;
                    else
                        flags |= TPM_VERTICAL;
                    const auto command = TrackPopupMenuEx(hMenu, flags, r.left, r.bottom, HWindow, &tpm);
                    Commands.EndMenu();
                    if (command) { if (connected) Commands.Route(command, &origin); else SendMessageW(HWindow, WM_COMMAND, command, 0); }
                    DestroyMenu(hMenu);

                    // using Salamander popup menu
                    //               popup->Track(0, r.left, r.bottom, HWindow, &r);

                    SalamanderGUI->DestroyMenuPopup(popup);
                }
                break;
            }
            }
        }
        return 0;
    }

    case WM_COMMAND:
    {
        if (RouteAction(LOWORD(wParam))) return 0;
        if (LOWORD(wParam) >= CM_FILTER_FIRST && LOWORD(wParam) <= CM_FILTER_LAST)
        {
            const std::wstring message = SPLFormatStringOwned(
                L"%s %d", LangStr(IDS_FILTER).c_str(), LOWORD(wParam) - CM_FILTER_FIRST + 1);
            SalamanderGeneral->SalMessageBox(HWindow, message.c_str(), LangStr(IDS_PLUGINNAME).c_str(), MB_ICONINFORMATION | MB_OK);
            return 0;
        }

        switch (LOWORD(wParam))
        {
        case CM_VIEWER_OPEN:
            ExecuteAction(CM_VIEWER_OPEN);
            break;

        case CM_VIEWER_CUT:
        {
            if (!Enablers[vweCut])
                break;
            SalamanderGeneral->SalMessageBox(HWindow, L"TODO: Cut", LangStr(IDS_PLUGINNAME).c_str(), MB_ICONINFORMATION | MB_OK);
            Enablers[vwePaste] = TRUE;
            UpdateEnablers();
            break;
        }

        case CM_VIEWER_COPY:
        {
            SalamanderGeneral->SalMessageBox(HWindow, L"TODO: Copy", LangStr(IDS_PLUGINNAME).c_str(), MB_ICONINFORMATION | MB_OK);
            Enablers[vwePaste] = TRUE;
            UpdateEnablers();
            break;
        }

        case CM_VIEWER_PASTE:
        {
            if (!Enablers[vwePaste])
                break;
            SalamanderGeneral->SalMessageBox(HWindow, L"TODO: Paste", LangStr(IDS_PLUGINNAME).c_str(), MB_ICONINFORMATION | MB_OK);
            Enablers[vwePaste] = FALSE; // it's OK only if it was Cut (Copy should not change it)
            UpdateEnablers();
            break;
        }

        case CM_VIEWER_EXIT:
        {
            PostMessage(HWindow, WM_CLOSE, 0, 0);
            break;
        }

        case CM_VIEWER_CFG:
        {
            OnConfiguration(HWindow);
            break;
        }

        case CM_VIEWER_ABOUT:
        {
            OnAbout(HWindow);
            break;
        }
        }
        return 0;
    }

    case WM_USER_TBGETTOOLTIP:
    {
        HWND hToolBar = (HWND)wParam;
        if (ToolBar != NULL && hToolBar == ToolBar->GetHWND())
        {
            TOOLBAR_TOOLTIP* tt = (TOOLBAR_TOOLTIP*)lParam;
            const auto tooltip = Commands.MenuLabel(ToolBarButtons[tt->Index].ID, LangStr(ToolBarButtons[tt->Index].ToolTipResID).c_str());
            SalStrCopyN(tt->Buffer, tooltip.c_str(), TOOLTIP_TEXT_MAX);
            SPLPrepareToolTipTextForAbiBuffer(SalamanderGUI, tt->Buffer,
                                              TOOLTIP_TEXT_MAX, FALSE);
        }
        return 0;
    }
    }
    return CWindow::WindowProc(uMsg, wParam, lParam);
}

HANDLE
CViewerWindow::GetLock()
{
    if (Lock == NULL)
        Lock = SalCreateEvent(false, false); // plugins have no handle tracker
    return Lock;
}

void CViewerWindow::OpenFile(const wchar_t* name, BOOL setLock)
{
    if (setLock && Lock != NULL)
    {
        SalSetEvent(Lock);
        Lock = NULL; // from here on only the disk cache is responsible
    }
    Name = name != NULL ? name : L"";
    if (ActionRevision != UINT64_MAX) ++ActionRevision;
    Commands.Invalidate();
    SetWindowTextW(Renderer.HWindow, Name.c_str()); // accessible name reflects the actual rendered source
    InvalidateRect(HWindow, NULL, TRUE);
    InvalidateRect(Renderer.HWindow, NULL, TRUE);
}
