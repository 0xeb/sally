// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "common/SalLanguageUi.h"
#include "common/SalSync.h"
#include "common/SalLocale.h"
#include "common/SalStr.h"
#include "common/SalText.h"
#include "common/IShell.h"
#include "common/SalCodePage.h"
#include "common/SalCrt.h"
#include "common/SalGuard.h"
#include "SallyUrls.h"
#include "viewer_registration.h"

#include "mmviewer.rh"
#include "mmviewer.rh2"
#include "lang\lang.rh"
#include "output.h"
#include "renderer.h"
#include "mmviewer.h"
#include "../shared/actions/ThreadLifetime.h"
#include <algorithm>

extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(
    const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
#include "auxtools.h"
#include "dialogs.h"
#include "buffer.h"
#include "parser.h"
#include "unicode/helpers.h"

// plugin interface object, its methods are called from Salamander
CPluginInterface PluginInterface;
// part of the CPluginInterface interface for the viewer
CPluginInterfaceForViewer InterfaceForViewer;
CPluginInterfaceForMenuExt InterfaceForMenuExt;

HINSTANCE DLLInstance = NULL; // handle to the SPL - language-independent resources
HINSTANCE HLanguage = NULL;   // handle to the module with language-dependent resources (this DLL)
HACCEL HAccel = NULL;

// general Salamander interface - valid from startup until the plugin shuts down
CSalamanderGeneralAbstract* SalGeneral = NULL;

// variable definition for "dbg.h"
CSalamanderDebugAbstract* SalamanderDebug = NULL;

// variable definition for "spl_com.h"
int SalamanderVersion = 0;

// interface providing customized Windows controls used in Salamander
CSalamanderGUIAbstract* SalamanderGUI = NULL;

HFONT HNormalFont = NULL;
HFONT HBoldFont = NULL;
int FontHeight = -1;

CWindowQueue ViewerWindowQueue("MMViewer Viewers"); // list of all viewer windows
sally::plugin_actions::ViewerThreadLifetime ThreadQueue;       // list of all window threads

const wchar_t* CONFIG_VERSION = L"Version";
const wchar_t* CONFIG_LOGFONT = L"LogFont";
const wchar_t* CONFIG_SAVEPOS = L"SavePosition";
const wchar_t* CONFIG_WNDPLACEMENT = L"WindowPlacement";
const wchar_t* CONFIG_AUTOSELECT = L"Auto Select";

const wchar_t* PLUGIN_NAME = L"MMVIEWER"; // plugin name required for WinLib

// Configuration variables

// CURRENT_CONFIG_VERSION: 0 - default,
//                         1 - po 2.5b6 major upgrade
//                         2 - remove unsupported OGG viewer registration
#define CURRENT_CONFIG_VERSION 2
int ConfigVersion = 0;

LOGFONT CfgLogFont;
BOOL CfgSavePosition = FALSE;
WINDOWPLACEMENT CfgWindowPlacement;

#define IDX_TB_TERMINATOR -2
#define IDX_TB_SEPARATOR -1
#define IDX_TB_PROPERTIES 0
#define IDX_TB_COPY 1
#define IDX_TB_FIND 2
#define IDX_TB_FULLSCREEN 3
#define IDX_TB_OPEN 4
#define IDX_TB_PREV 5
#define IDX_TB_NEXT 6
#define IDX_TB_EXP_HTML 7
//#define IDX_TB_EXP_XML     8
#define IDX_TB_COUNT 8

MENU_TEMPLATE_ITEM MenuTemplate[] =
    {
        {MNTT_PB, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        // Files
        {MNTT_PB, IDS_MENU_FILES, MNTS_B | MNTS_I | MNTS_A, CML_FILES, -1, 0, NULL},
        {MNTT_IT, IDS_COMMAND_PALETTE, MNTS_B | MNTS_I | MNTS_A, sally::mmviewer::PaletteCommand, -1, 0, (DWORD*)vweActionsConnected},
        {MNTT_IT, IDS_MENU_FILES_OPEN, MNTS_B | MNTS_I | MNTS_A, CM_FILES_OPEN, IDX_TB_OPEN, 0, NULL},
        {MNTT_SP, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_FILES_EXPORT_HTML, MNTS_B | MNTS_I | MNTS_A, CM_FILES_EXPORT_HTML, IDX_TB_EXP_HTML, 0, (DWORD*)vweFileOpened},
        //{MNTT_IT,    IDS_MENU_FILES_EXPORT_XML,    MNTS_B|MNTS_I|MNTS_A, CM_FILES_EXPORT_XML,        IDX_TB_EXP_XML,             0,              (DWORD*)vweFileOpened},
        {MNTT_SP, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        {MNTT_PB, IDS_MENU_FILE_OTHER, MNTS_B | MNTS_I | MNTS_A, CML_OTHERFILES, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_FILE_PREV, MNTS_B | MNTS_I | MNTS_A, CM_FILE_PREV, IDX_TB_PREV, 0, (DWORD*)vweFileSource},
        {MNTT_IT, IDS_MENU_FILE_NEXT, MNTS_B | MNTS_I | MNTS_A, CM_FILE_NEXT, IDX_TB_NEXT, 0, (DWORD*)vweFileSource},
        {MNTT_SP, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_FILE_FIRST, MNTS_B | MNTS_I | MNTS_A, CM_FILE_FIRST, -1, 0, (DWORD*)vweFileSource},
        {MNTT_IT, IDS_MENU_FILE_LAST, MNTS_B | MNTS_I | MNTS_A, CM_FILE_LAST, -1, 0, (DWORD*)vweFileSource},
        {MNTT_PE},
        {MNTT_SP, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        //    {MNTT_IT,    IDS_MENU_FILES_PROPERTIES,    MNTS_B|MNTS_I|MNTS_A, CM_PROPERTIES,              IDX_TB_PROPERTIES,       0,                 (DWORD*)vweDBOpened},
        //    {MNTT_SP,    -1,                           MNTS_B|MNTS_I|MNTS_A, 0,                          -1,                      0,                 NULL},
        {MNTT_IT, IDS_MENU_FILES_EXIT, MNTS_B | MNTS_I | MNTS_A, CM_EXIT, -1, 0, NULL},
        {MNTT_PE},

        // Edit
        {MNTT_PB, IDS_MENU_EDIT, MNTS_B | MNTS_I | MNTS_A, CML_EDIT, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_EDIT_COPY, MNTS_B | MNTS_I | MNTS_A, CM_COPY, IDX_TB_COPY, 0, (DWORD*)vweFileOpened},
        {MNTT_PE},

        // View
        {MNTT_PB, IDS_MENU_VIEW, MNTS_B | MNTS_I | MNTS_A, CML_VIEW, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_VIEW_FULLSCREEN, MNTS_B | MNTS_I | MNTS_A, CM_FULLSCREEN, IDX_TB_FULLSCREEN, 0, NULL},
        {MNTT_PE},

        // Options
        //   {MNTT_PB,     IDS_MENU_OPTIONS,             MNTS_B|MNTS_I|MNTS_A, CML_OPTIONS,                -1,                      0,                 NULL},
        //    {MNTT_IT,    IDS_MENU_OPTIONS_CONFIG,      MNTS_B|MNTS_I|MNTS_A, CM_CONFIGURATION,           -1,                      0,                 NULL},
        //   {MNTT_PE},

        // Help
        {MNTT_PB, IDS_MENU_HELP, MNTS_B | MNTS_I | MNTS_A, CML_HELP, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_HELP_ABOUT, MNTS_B | MNTS_I | MNTS_A, CM_ABOUT, -1, 0, NULL},
        {MNTT_PE},

        {MNTT_PE}, // terminator
};

MENU_TEMPLATE_ITEM PopupMenuTemplate[] =
    {
        {MNTT_PB, -1, MNTS_B | MNTS_I | MNTS_A, 0, -1, 0, NULL},
        {MNTT_IT, IDS_MENU_EDIT_COPY, MNTS_B | MNTS_I | MNTS_A, CM_COPY, IDX_TB_COPY, 0, (DWORD*)vweFileOpened},
        {MNTT_PE}, // terminator
};

struct CButtonData
{
    int ImageIndex;                   // zero base index
    WORD ToolTipResID;                // resource ID with the tooltip string
    WORD ID;                          // universal command
    CViewerWindowEnablerEnum Enabler; // control variable for enabling the button
};

CButtonData ToolBarButtons[] =
    {
        // ImageIndex          ToolTipResID          ID               Enabler
        {IDX_TB_OPEN, IDS_TBTT_OPEN, CM_FILES_OPEN, vweAlwaysEnabled},
        {IDX_TB_COPY, IDS_TBTT_COPY, CM_COPY, vweFileOpened},
        {IDX_TB_EXP_HTML, IDS_TBTT_EXP_HTML, CM_FILES_EXPORT_HTML, vweFileOpened},
        //{IDX_TB_EXP_XML,     IDS_TBTT_EXP_XML,     CM_FILES_EXPORT_XML,         vweFileOpened},
        //  {IDX_TB_PROPERTIES,  IDS_TBTT_PROPERTIES,  CM_PROPERTIES,   vweDBOpened},
        {IDX_TB_FULLSCREEN, IDS_TBTT_FULLSCREEN, CM_FULLSCREEN, vweAlwaysEnabled},
        {IDX_TB_SEPARATOR},
        {IDX_TB_PREV, IDS_TBTT_PREV, CM_FILE_PREV, vweFileSource},
        {IDX_TB_NEXT, IDS_TBTT_NEXT, CM_FILE_NEXT, vweFileSource},
        {IDX_TB_TERMINATOR}};

//
// ****************************************************************************
// DllMain
//

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    if (fdwReason == DLL_PROCESS_ATTACH)
        DLLInstance = hinstDLL;

    if (fdwReason == DLL_PROCESS_DETACH)
    {
        if (HAccel != NULL)
        {
            DestroyAcceleratorTable(HAccel);
            HAccel = NULL;
        }
    }

    return TRUE; // DLL can be loaded
}

//
// ****************************************************************************
// LangStr
//

// Wide - SalGeneral->LoadStr has returned WCHAR* since the v108 ABI break.
std::wstring LangStr(int resID)
{
    return SPLLoadStrOwned(SalGeneral, HLanguage, resID);
}

BOOL GDIInit()
{
    LOGFONTW font{};
    if (!GetObjectW(GetStockObject(DEFAULT_GUI_FONT), sizeof(font), &font)) return FALSE;
    const auto normal = CreateFontIndirectW(&font);
    font.lfWeight = FW_BOLD;
    const auto bold = CreateFontIndirectW(&font);
    const auto dc = GetDC(nullptr);
    bool measured = false;
    int height = 0;
    if (normal && bold && dc)
    {
        const auto previous = SelectObject(dc, normal);
        TEXTMETRICW normalMetrics{}, boldMetrics{};
        measured = GetTextMetricsW(dc, &normalMetrics) != FALSE;
        SelectObject(dc, bold);
        measured = GetTextMetricsW(dc, &boldMetrics) != FALSE && measured;
        height = (std::max)(normalMetrics.tmHeight, boldMetrics.tmHeight) + 2;
        SelectObject(dc, previous);
    }
    if (dc) ReleaseDC(nullptr, dc);
    if (!measured)
    {
        if (normal) DeleteObject(normal);
        if (bold) DeleteObject(bold);
        return FALSE;
    }
    HNormalFont = normal; HBoldFont = bold; FontHeight = height;
    return TRUE;
}

BOOL GDIRelease()
{
    if (HNormalFont != NULL)
    {
        DeleteObject(HNormalFont);
        HNormalFont = NULL;
    }

    if (HBoldFont != NULL)
    {
        DeleteObject(HBoldFont);
        HBoldFont = NULL;
    }

    return TRUE;
}

BOOL InitViewer()
{
    HAccel = SalLoadAccelerators(DLLInstance, IDA_ACCELERATORS);

    HFONT hFont = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    GetObject(hFont, sizeof(CfgLogFont), &CfgLogFont);

    if (!GDIInit()) return FALSE;

    CfgSavePosition = FALSE;
    CfgWindowPlacement.length = 0;

    if (!InitializeWinLib(PLUGIN_NAME, DLLInstance))
    {
        ReleaseWinLib(DLLInstance);
        GDIRelease();
        return FALSE;
    }
    SetWinLibStrings(L"Invalid number!", PLUGIN_NAME);
    return TRUE;
}

void ReleaseViewer()
{
    ReleaseWinLib(DLLInstance);
    GDIRelease();
}

//
// ****************************************************************************
// SalamanderPluginGetReqVer
//

int WINAPI SalamanderPluginGetReqVer()
{
    return LAST_VERSION_OF_SALAMANDER;
}

//
// ****************************************************************************
// SalamanderPluginEntry
//

CPluginInterfaceAbstract* WINAPI SalamanderPluginEntry(CSalamanderPluginEntryAbstract* salamander)
{
    // set SalamanderDebug for "dbg.h"
    SalamanderDebug = salamander->GetSalamanderDebug();
    // set SalamanderVersion for "spl_com.h"
    SalamanderVersion = salamander->GetVersion();

    HANDLES_CAN_USE_TRACE();

    CALL_STACK_MESSAGE1("SalamanderPluginEntry()");

    // this plugin is built for the current Salamander version and newer - perform a check
    if (SalamanderVersion < LAST_VERSION_OF_SALAMANDER)
    { // reject older versions
        // wide: REQUIRE_LAST_VERSION_OF_SALAMANDER is a shared narrow SDK macro
        // (spl_vers.h) used by ~35 plugins - widen only at this call site via the same
        // two-macro token-paste idiom already used for __WFILE__ in common/trace.h, rather
        // than touching the shared macro itself.
#define MMVIEWER_WIDEN2(x) L##x
#define MMVIEWER_WIDEN(x) MMVIEWER_WIDEN2(x)
        MessageBoxW(salamander->GetParentWindow(),
                    MMVIEWER_WIDEN(REQUIRE_LAST_VERSION_OF_SALAMANDER),
                    L"Multimedia Viewer" /* do not translate! */, MB_OK | MB_ICONERROR);
#undef MMVIEWER_WIDEN
#undef MMVIEWER_WIDEN2
        return NULL;
    }

    // the plugin's resources (every language) are in its own DLL
    HLanguage = DLLInstance;

    // obtain the general Salamander interface
    SalGeneral = salamander->GetSalamanderGeneral();

    // obtain the interface providing customized Windows controls used in Salamander
    SalamanderGUI = salamander->GetSalamanderGUI();

    // set the help file name
    SalGeneral->SetHelpFileName(L"mmviewer.chm");

    if (!InitViewer())
        return NULL; // error

    // set the basic plugin information
    salamander->SetBasicPluginData(SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PLUGIN_NAME).c_str(),
                                   FUNCTION_LOADSAVECONFIGURATION | FUNCTION_VIEWER /*|FUNCTION_CONFIGURATION*/,
                                   _CRT_WIDE(VERSINFO_VERSION_NO_PLATFORM),
                                   // warning, long string so it doesn't overflow in the Plugins Manager window
                                   _CRT_WIDE(VERSINFO_COPYRIGHT),
                                   SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PLUGIN_DESCRIPTION).c_str(),
                                   L"MMVIEWER");

    salamander->SetPluginHomePageURL(Sally::Urls::Website);

    return &PluginInterface;
}

//
// ****************************************************************************
// CPluginInterface
//

void MMViewerAbout(HWND parent)
{
    CAboutDialog dlg(parent);
    dlg.Execute();
}

void CPluginInterface::About(HWND parent)
{
    MMViewerAbout(parent);
}

BOOL CPluginInterface::Release(HWND parent, BOOL force)
{
    BOOL ret = ViewerWindowQueue.Empty();
    if (!ret && (force || SalGeneral->SalMessageBox(parent, SPLLoadStrOwned(SalGeneral, HLanguage, IDS_OPENED_WINDOWS).c_str(),
                                                    SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PLUGIN_NAME).c_str(),
                                                    MB_YESNO | MB_ICONQUESTION) == IDYES))
    {
        ret = ViewerWindowQueue.CloseAllWindows(force) || force;
    }
    if (ret)
    {
        if (!ThreadQueue.WaitForExit(force ? 200 : 1000))
            ret = FALSE;
        else
            ReleaseViewer();
    }
    return ret;
}

void CPluginInterface::ClearHistory(HWND parent)
{
}

void CPluginInterface::Event(int event, DWORD param)
{
    switch (event)
    {
    case PLUGINEVENT_SETTINGCHANGE:
        ViewerWindowQueue.BroadcastMessage(WM_USER_SETTINGCHANGE, 0, 0);
        break;
    }
}

void CPluginInterface::LoadConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry)
{
    CALL_STACK_MESSAGE1("CPluginInterface::LoadConfiguration(, ,)");
    if (regKey != NULL) // load from the registry
    {
        if (!registry->GetValue(regKey, CONFIG_VERSION, REG_DWORD, &ConfigVersion, sizeof(DWORD)))
        {
            ConfigVersion = CURRENT_CONFIG_VERSION; // probably some prankster... ;-)
        }
        registry->GetValue(regKey, CONFIG_LOGFONT, REG_BINARY, &CfgLogFont, sizeof(LOGFONT));
        registry->GetValue(regKey, CONFIG_SAVEPOS, REG_DWORD, &CfgSavePosition, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_WNDPLACEMENT, REG_BINARY, &CfgWindowPlacement, sizeof(WINDOWPLACEMENT));
    }
    else // default configuration
    {
        ConfigVersion = 0;
    }
}

void CPluginInterface::SaveConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry)
{
    DWORD v = CURRENT_CONFIG_VERSION;
    registry->SetValue(regKey, CONFIG_VERSION, REG_DWORD, &v, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_LOGFONT, REG_BINARY, &CfgLogFont, sizeof(LOGFONT));
    registry->SetValue(regKey, CONFIG_SAVEPOS, REG_DWORD, &CfgSavePosition, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_WNDPLACEMENT, REG_BINARY, &CfgWindowPlacement, sizeof(WINDOWPLACEMENT));
}

void OnConfiguration(HWND hParent)
{
    static BOOL InConfiguration = FALSE;
    if (InConfiguration)
    {
        SalGeneral->SalMessageBox(hParent,
                                  SPLLoadStrOwned(SalGeneral, HLanguage, IDS_CFG_CONFLICT).c_str(), SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PLUGIN_NAME).c_str(),
                                  MB_ICONINFORMATION | MB_OK);
        return;
    }
    InConfiguration = TRUE;
    /*
  if (CConfigurationDialog(hParent).Execute() == IDOK)
  {
    ViewerWindowQueue.BroadcastMessage(WM_USER_VIEWERCFGCHNG, 0, 0);
  }
  */
    InConfiguration = FALSE;
}

void CPluginInterface::Configuration(HWND parent)
{
    OnConfiguration(parent);
}

CPluginInterfaceForMenuExtAbstract*
CPluginInterface::GetInterfaceForMenuExt()
{
    return &InterfaceForMenuExt;
}

void CPluginInterface::Connect(HWND parent, CSalamanderConnectAbstract* salamander)
{
    CALL_STACK_MESSAGE1("CPluginInterface::Connect(,)");
    salamander->AddViewer(L""

#ifdef _MP4_SUPPORT_
                          L"*.aac;*.mp4;*.m4a;*.m4b"
#endif

#ifdef _MPG_SUPPORT_
                          L"*.mp3;*.mp2"
#endif

#ifdef _WAV_SUPPORT_
                          L";*.wav;*.wave"
#endif

#ifdef _WMA_SUPPORT_
                          L";*.wma"
#endif

#ifdef _VQF_SUPPORT_
                          L";*.vqf"
#endif

#ifdef _OGG_SUPPORT_
                          L";*.ogg"
#endif

#ifdef _MOD_SUPPORT_
                          L";*.it;*.s3m;*.stm;*.xm;*.mod;*.mtm;*.669"
#endif

                          ,
                          FALSE); // default (plugin installation), otherwise Salamander ignores it

    ApplyMMViewerUpgrade(*salamander, ConfigVersion,
#ifdef _WAV_SUPPORT_
            true,
#else
            false,
#endif
#ifdef _WMA_SUPPORT_
            true,
#else
            false,
#endif
#ifdef _OGG_SUPPORT_
            true
#else
            false
#endif
    );

    /* used by the export_mnu.py script, which generates salmenu.mnu for the Translator
   keep it synchronized with the salamander->AddMenuItem() calls below...
MENU_TEMPLATE_ITEM PluginMenu[] = 
{
  {MNTT_PB, 0
  {MNTT_IT, IDS_EXPORTHTML
  {MNTT_PE, 0
};
*/
    salamander->AddMenuItem(-1, SPLLoadStrOwned(SalGeneral, HLanguage, IDS_EXPORTHTML).c_str(), 0, MENUCMD_HTMLEXPORT, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);

    HBITMAP hBmp = (HBITMAP)HANDLES(LoadImage(DLLInstance, MAKEINTRESOURCE(IDB_TOOLBARMAIN), IMAGE_BITMAP, 16, 16, LR_DEFAULTCOLOR));
    salamander->SetBitmapWithIcons(hBmp);
    HANDLES(DeleteObject(hBmp));
    salamander->SetPluginIcon(0);
    salamander->SetPluginMenuAndToolbarIcon(0);
}

CPluginInterfaceForViewerAbstract*
CPluginInterface::GetInterfaceForViewer()
{
    return &InterfaceForViewer;
}

//
// ****************************************************************************
// CPluginInterfaceForViewer
//

struct CTVData
{
    BOOL AlwaysOnTop;
    const wchar_t* Name;
    int Left, Top, Width, Height;
    UINT ShowCmd;
    BOOL ReturnLock;
    HANDLE* Lock;
    BOOL* LockOwner;
    BOOL Success;
    HANDLE Continue;
    int EnumFilesSourceUID;    // source UID for enumerating files in the viewer
    int EnumFilesCurrentIndex; // index of the first file in the viewer within the source
};

unsigned WINAPI ViewerThreadBody(void* param)
{
    CALL_STACK_MESSAGE1("ViewerThreadBody()");
    // SetThreadNameInVCAndTrace is a byte-only diagnostic API.
    SetThreadNameInVCAndTrace(LangStr(IDS_PLUGIN_NAME).c_str());
    TRACE_I("Begin");

    CTVData* data = (CTVData*)param;

    const std::wstring name = data->Name != NULL ? data->Name : L"";
    CViewerWindow* window = data->Name != NULL ? new CViewerWindow(data->EnumFilesSourceUID, data->EnumFilesCurrentIndex) : NULL;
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
                // GetWindowPlacement counts the Taskbar, so if the Taskbar is at the top or on the left,
                // the values are shifted by its dimensions. We will correct that.
                RECT monitorRect;
                RECT workRect;
                SalGeneral->MultiMonGetClipRectByRect(&place.rcNormalPosition, &workRect, &monitorRect);
                OffsetRect(&place.rcNormalPosition, workRect.left - monitorRect.left,
                           workRect.top - monitorRect.top);
                SalGeneral->MultiMonEnsureRectVisible(&place.rcNormalPosition, TRUE);

                data->Left = place.rcNormalPosition.left;
                data->Top = place.rcNormalPosition.top;
                data->Width = place.rcNormalPosition.right - place.rcNormalPosition.left;
                data->Height = place.rcNormalPosition.bottom - place.rcNormalPosition.top;
                data->ShowCmd = place.showCmd;
            }
            if (window->CreateEx(data->AlwaysOnTop ? WS_EX_TOPMOST : 0,
                                 CWINDOW_CLASSNAME2,
                                 LangStr(IDS_PLUGIN_NAME).c_str(),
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
                // WARNING! icons obtained here must be destroyed in WM_DESTROY
                SendMessageW(window->HWindow, WM_SETICON, ICON_BIG,
                            (LPARAM)LoadIcon(DLLInstance, MAKEINTRESOURCE(IDI_MAIN)));
                SendMessageW(window->HWindow, WM_SETICON, ICON_SMALL,
                            (LPARAM)LoadImage(DLLInstance, MAKEINTRESOURCE(IDI_MAIN),
                                              IMAGE_ICON, 16, 16, SalGeneral->GetIconLRFlags()));
                ShowWindow(window->HWindow, data->ShowCmd);
                SetForegroundWindow(window->HWindow);
                data->Success = TRUE;
                window->Renderer.Creating = FALSE;
            }
            else
            {
                if (data->ReturnLock && *data->Lock != NULL)
                    SalCloseEvent(*data->Lock);
            }
        }
    }

    CALL_STACK_MESSAGE1("ViewerThreadBody::SetEvent");
    BOOL openFile = data->Success;
    SalSetEvent(data->Continue); // let the main thread continue, data are invalid from this point (=NULL)
    data = NULL;

    // if everything went smoothly, open the requested file in the window
    if (openFile)
    {
        CALL_STACK_MESSAGE1("ViewerThreadBody::OpenFile");
        window->Renderer.OpenFile(name.c_str());

        CALL_STACK_MESSAGE1("ViewerThreadBody::message-loop");
        // message loop
        MSG msg;
        while (GetMessageW(&msg, NULL, 0, 0))
        {
            if (!window->NamedActions.Busy() && (msg.message == WM_KEYDOWN || msg.message == WM_SYSKEYDOWN))
                window->SynchronizeActionContext();
            if ((!window->IsMenuBarMessage(&msg)) && !window->ProcessActionMessage(msg) &&
                (sally::plugin_actions::GetConnection() || !TranslateAccelerator(window->HWindow, HAccel, &msg)))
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

static DWORD WINAPI ViewerThreadEntry(void* data)
{
    return ViewerThreadBody(data);
}

BOOL CPluginInterfaceForViewer::ViewFile(const wchar_t* name, int left, int top, int width, int height,
                                         UINT showCmd, BOOL alwaysOnTop, BOOL returnLock, HANDLE* lock,
                                         BOOL* lockOwner, CSalamanderPluginViewerData* viewerData,
                                         int enumFilesSourceUID, int enumFilesCurrentIndex)
{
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
    data.EnumFilesSourceUID = enumFilesSourceUID;
    data.EnumFilesCurrentIndex = enumFilesCurrentIndex;
    if (data.Continue == NULL)
    {
        TRACE_E("Failed to create the Continue event.");
        return FALSE;
    }

    if (ThreadQueue.Start(ViewerThreadEntry, &data))
    {
        // wait until the thread processes the passed data and returns the results
        SalWaitForSingleObject(data.Continue, INFINITE);
    }
    else
        data.Success = FALSE;
    SalCloseEvent(data.Continue);
    return data.Success;
}

//
// ****************************************************************************
// CViewerWindow
//

#define BANDID_MENU 1
#define BANDID_TOOLBAR 2

#define CODING_MENU_INDEX 3

CViewerWindow::CViewerWindow(int enumFilesSourceUID, int enumFilesCurrentIndex) : CWindow(ooStatic), Renderer(enumFilesSourceUID, enumFilesCurrentIndex)
{
    Renderer.Viewer = this;
    Lock = NULL;
    HRebar = NULL;
    MainMenu = NULL;
    MenuBar = NULL;
    ToolBar = NULL;
    HGrayToolBarImageList = NULL;
    HHotToolBarImageList = NULL;
    ZeroMemory(Enablers, sizeof(Enablers));
}

BOOL CViewerWindow::IsMenuBarMessage(CONST MSG* lpMsg)
{
    if (MenuBar == NULL)
        return FALSE;
    return MenuBar->IsMenuBarMessage(lpMsg);
}

BOOL CViewerWindow::InitializeGraphics()
{
    HBITMAP hTmpMaskBitmap;
    HBITMAP hTmpGrayBitmap;
    HBITMAP hTmpColorBitmap;

    hTmpColorBitmap = LoadBitmap(DLLInstance, MAKEINTRESOURCE(SalGeneral->CanUse256ColorsBitmap() ? IDB_TOOLBAR256 : IDB_TOOLBAR16));
    SalamanderGUI->CreateGrayscaleAndMaskBitmaps(hTmpColorBitmap, RGB(255, 0, 255),
                                                 hTmpGrayBitmap, hTmpMaskBitmap);
    HHotToolBarImageList = ImageList_Create(16, 16, ILC_MASK | ILC_COLORDDB, IDX_TB_COUNT, 1);
    HGrayToolBarImageList = ImageList_Create(16, 16, ILC_MASK | ILC_COLORDDB, IDX_TB_COUNT, 1);
    ImageList_Add(HHotToolBarImageList, hTmpColorBitmap, hTmpMaskBitmap);
    ImageList_Add(HGrayToolBarImageList, hTmpGrayBitmap, hTmpMaskBitmap);
    DeleteObject(hTmpMaskBitmap);
    DeleteObject(hTmpGrayBitmap);
    DeleteObject(hTmpColorBitmap);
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
    SendMessageW(HRebar, RB_INSERTBAND, (WPARAM)0, (LPARAM)&rbbi);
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
    SendMessageW(HRebar, RB_INSERTBAND, (WPARAM)1, (LPARAM)&rbbi);
    return TRUE;
}

void CViewerWindow::LayoutWindows()
{
    RECT r;
    GetClientRect(HWindow, &r);
    SendMessageW(HWindow, WM_SIZE, SIZE_RESTORED,
                MAKELONG(r.right - r.left, r.bottom - r.top));
}

HANDLE
CViewerWindow::GetLock()
{
    if (Lock == NULL)
        Lock = SalCreateEvent(false, false);
    return Lock;
}

void CViewerWindow::UpdateEnablers()
{
    Enablers[vweActionsConnected] = NamedActions.Ready();
    Enablers[vweFileSource] = Renderer.SourceUid() >= 0;
    Enablers[vweFileOpened] = !Renderer.FileName.empty();
    if (ToolBar != NULL)
        ToolBar->UpdateItemsState();
}

LRESULT
CViewerWindow::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    switch (uMsg)
    {
    case WM_CREATE:
    {
        InitializeGraphics();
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

        Renderer.CreateEx(WS_EX_CLIENTEDGE,
                          CWINDOW_CLASSNAME2,
                          L"",
                          WS_VISIBLE | WS_CHILD | WS_VSCROLL | WS_HSCROLL | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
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

        ViewerWindowQueue.Add(new CWindowQueueItem(HWindow));
        if (!InitializeActions()) return -1;
        UpdateEnablers();
        RefreshActionLabels(MainMenu);
        break;
    }

    case WM_USER_ENTERMENULOOP:
        if (NamedActions.Connected())
        {
            NamedMenuPending = true; NamedMenuDelivered = false;
            NamedMenuCaptured = NamedActions.CaptureMenu(NamedMenuOrigin);
            NamedMenuActive = true;
        }
        return 0;
    case WM_USER_LEAVEMENULOOP:
        NamedMenuActive = false; NamedActions.EndMenu();
        return 0;
    case WM_USER_LEAVEMENULOOP2:
        NamedMenuPending = NamedMenuCaptured = NamedMenuDelivered = false;
        return 0;
    case WM_USER_INITMENUPOPUP:
        RefreshActionLabels(reinterpret_cast<CGUIMenuPopupAbstract*>(wParam));
        return 0;

    case WM_ERASEBKGND:
    {
        return 1;
    }

    case WM_COMMAND:
        if (RouteAction(LOWORD(wParam))) return 0;
        [[fallthrough]];
    case WM_SYSKEYDOWN:
        if (uMsg == WM_SYSKEYDOWN && wParam == VK_SPACE)
            return CWindow::WindowProc(uMsg, wParam, lParam);
        //    case WM_SYSKEYUP:
        //    case WM_KEYDOWN:
        //    case WM_KEYUP:
        {
            // Instead of Post we must call Send, because if this window becomes active,
            // WM_CONTEXTMENU arrives here when Shift+F10 is pressed instead of being captured
            // in the Renderer window. That would activate the system menu of this window.
            if (Renderer.HWindow != NULL)
                SendMessageW(Renderer.HWindow, uMsg, wParam, lParam);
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
        if (NamedActions.Connected()) NamedActions.Invalidate();
        if (Renderer.HWindow != NULL && HRebar != NULL && MenuBar != NULL)
        {
            RECT r;
            GetClientRect(HWindow, &r);

            RECT rebarRect;
            GetWindowRect(HRebar, &rebarRect);
            int rebarHeight = rebarRect.bottom - rebarRect.top;

            HDWP hdwp = BeginDeferWindowPos(2);
            if (hdwp != NULL)
            {
                // + 4: when increasing the window width the last 4 points of the rebar were not redrawn
                // in the rebar; even after several hours I did not find the cause; it works in Salamander;
                // for now I'm handling it like this; maybe I'll remember later where the problem is
                hdwp = DeferWindowPos(hdwp, HRebar, NULL,
                                      0, 0, r.right + 4, rebarHeight,
                                      SWP_NOACTIVATE | SWP_NOZORDER);

                hdwp = DeferWindowPos(hdwp, Renderer.HWindow, NULL,
                                      0, rebarHeight, r.right, r.bottom - rebarHeight,
                                      SWP_NOACTIVATE | SWP_NOZORDER);
                EndDeferWindowPos(hdwp);
            }
        }
        break;
    }

    case WM_KEYDOWN:
    {
        if (wParam == VK_ESCAPE)
            PostMessage(HWindow, WM_CLOSE, 0, 0);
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
        // changes in the plugin configuration should take effect here
        TRACE_I("CViewerWindow::WindowProc - config has changed");
        // Renderer.RebuildGraphics();
        // Renderer.SetupScrollBars();
        InvalidateRect(Renderer.HWindow, NULL, TRUE);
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
            // the main window will not refresh when switching away from the viewer
            SalGeneral->SkipOneActivateRefresh();
        }
        break;
    }

    case WM_SETFOCUS:
    {
        if (Renderer.HWindow != NULL)
            SetFocus(Renderer.HWindow);
        break;
    }

    case WM_DESTROY:
    {
        NamedActions.Close();
        if (CfgSavePosition)
        {
            CfgWindowPlacement.length = sizeof(WINDOWPLACEMENT);
            GetWindowPlacement(HWindow, &CfgWindowPlacement);
        }

        if (MenuBar != NULL)
        {
            SalamanderGUI->DestroyMenuBar(MenuBar);
            MenuBar = NULL;
        }
        if (MainMenu != NULL)
        {
            SalamanderGUI->DestroyMenuPopup(MainMenu);
            MainMenu = NULL;
        }
        if (ToolBar != NULL)
        {
            SalamanderGUI->DestroyToolBar(ToolBar);
            ToolBar = NULL;
        }

        if (Renderer.HWindow != NULL)
            DestroyWindow(Renderer.HWindow);
        ViewerWindowQueue.Remove(HWindow);

        if (Lock != NULL)
        {
            SalSetEvent(Lock);
            Lock = NULL;
        }
        ReleaseGraphics();

        // icons obtained without the LR_SHARED flag must be destroyed (ICON_SMALL)
        // and destroying shared ones (ICON_BIG) does no harm (nothing happens)
        HICON hIcon = (HICON)SendMessageW(HWindow, WM_SETICON, ICON_BIG, NULL);
        if (hIcon != NULL)
            DestroyIcon(hIcon);
        hIcon = (HICON)SendMessageW(HWindow, WM_SETICON, ICON_SMALL, NULL);
        if (hIcon != NULL)
            DestroyIcon(hIcon);

        PostQuitMessage(0);
        break;
    }

    case WM_USER_TBGETTOOLTIP:
    {
        TOOLBAR_TOOLTIP* tt = (TOOLBAR_TOOLTIP*)lParam;
        const auto command = ToolBarButtons[tt->Index].ID;
        const auto action = sally::mmviewer::ActionForCommand(command);
        const auto original = SPLLoadStrOwned(SalGeneral, HLanguage, action ? action->Label : ToolBarButtons[tt->Index].ToolTipResID);
        const auto label = NamedActions.Connected() && action ? NamedActions.MenuLabel(command, original.c_str()) : original;
        SalStrCopyN(tt->Buffer, label.c_str(), TOOLTIP_TEXT_MAX);
        SPLPrepareToolTipTextForAbiBuffer(SalamanderGUI, tt->Buffer,
                                          TOOLTIP_TEXT_MAX, FALSE);
        return TRUE;
    }
    }
    return CWindow::WindowProc(uMsg, wParam, lParam);
}

DWORD
CPluginInterfaceForMenuExt::GetMenuItemState(int id, DWORD eventMask)
{
    if (id != MENUCMD_HTMLEXPORT || !vweFileOpened)
        return 0;

    if (eventMask & (MENU_EVENT_DISK |
                     MENU_EVENT_FILES_SELECTED |
                     MENU_EVENT_DIRS_SELECTED |
                     MENU_EVENT_FILE_FOCUSED |
                     MENU_EVENT_DIR_FOCUSED))
        return MENU_ITEM_STATE_ENABLED;

    return 0;
}

struct SMMVOperationFromDiskData
{
    CQuadWord* RetSize;
    HWND Parent;
    BOOL Success;
    COutput* Output;
    int TotalFiles, ProcessedFiles;
};

void WINAPI MMVOperationFromDisk(const wchar_t* sourcePath, SalEnumSelection2 next, void* nextParam, void* param)
{
    SMMVOperationFromDiskData* data = (SMMVOperationFromDiskData*)param;

    data->Success = TRUE; // for now we report the operation as successful

    BOOL isDir;
    const wchar_t* name;
    const wchar_t* dosName;
    CQuadWord size;
    DWORD attr;
    FILETIME lastWrite;
    CQuadWord totalSize(0, 0);
    int errorOccured;

    data->ProcessedFiles = 0;
    data->TotalFiles = 0;

    while ((name = next(data->Parent, 1, &dosName, &isDir, &size, &attr, &lastWrite, nextParam, &errorOccured)) != NULL)
    {
        //if (errorOccured == SALENUM_ERROR); // SALENUM_CANCEL cannot arrive here
        //  data->Success = FALSE; // Petr: I think skipped files do not block further processing (the user knows about them)

        if (!isDir)
        {
            data->TotalFiles++;

            std::wstring pathname = sourcePath;
            SPLSalPathAppendOwned(pathname, name);

            CParserInterface* parser;
            CParserResultEnum result = CreateAppropriateParser(pathname.c_str(), &parser);
            if (result == preOK)
            {
                data->Output->AddHeader(name, TRUE);
                data->Output->AddSeparator();

                parser->GetFileInfo(data->Output);

                parser->CloseFile();
                delete (parser);

                data->ProcessedFiles++;
            }
        }
    }

    if (errorOccured == SALENUM_CANCEL || // Petr: I think skipped files do not block further processing (the user knows about them), but if the user pressed Cancel we abort the operation
        data->ProcessedFiles == 0)
    {
        data->Success = FALSE;
    }
}

BOOL CPluginInterfaceForMenuExt::ExecuteMenuItem(CSalamanderForOperationsAbstract* salamander, HWND parent,
                                                 int id, DWORD eventMask)
{
    CALL_STACK_MESSAGE3("CPluginInterfaceForMenuExt::ExecuteMenuItem(, , %d, 0x%X)", id, eventMask);

    if (id != MENUCMD_HTMLEXPORT)
        return FALSE;

    int ret = FALSE;

    COutput output;
    std::wstring fname;
    if (ShowOpenFileDialog(parent, NULL, LangStr(IDS_HTMLEXPFILTER).c_str(), fname,
                           LangStr(IDS_HTMLEXT).c_str(), TRUE))
    {
        CQuadWord size = CQuadWord(-1, -1); // error
        SMMVOperationFromDiskData data;
        data.RetSize = &size;
        data.Parent = parent;
        data.Success = FALSE;
        data.Output = &output;
        data.TotalFiles = 0;
        data.ProcessedFiles = 0;

        SalGeneral->CreateSafeWaitWindow(SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PROCESSINGFILES).c_str(), SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PLUGIN_NAME).c_str(), 500, NULL, NULL);

        SalGeneral->CallPluginOperationFromDisk(PANEL_SOURCE, MMVOperationFromDisk, &data);

        if (data.Success)
        {
            int r = ExportToHTML(fname.c_str(), output);

            SalGeneral->DestroySafeWaitWindow();

            if (r > 0)
            {
                ret = TRUE;

                // Composed wide, so neither FStr's narrow formatter nor the
                // conversion after it is in the path any more.
                const std::wstring processed = SPLFormatStringOwned(
                    LangStr(IDS_FILESPROCESSED).c_str(), data.ProcessedFiles, data.TotalFiles);
                SalGeneral->SalMessageBox(parent, processed.c_str(),
                                          SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PLUGIN_NAME).c_str(), MB_OK | MB_ICONINFORMATION);

                if (SalGeneral->SalMessageBox(parent, SPLLoadStrOwned(SalGeneral, HLanguage, IDS_EXPORTOPEN).c_str(), SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PLUGIN_NAME).c_str(), MB_YESNO | MB_ICONQUESTION) == DIALOG_YES)
                    ExecuteFile(fname.c_str());
            }
            else
            {
                switch (r)
                {
                case -1:
                case -2:
                default: // for now treat all errors as write errors
                    SalGeneral->SalMessageBox(parent, SPLLoadStrOwned(SalGeneral, HLanguage, IDS_MMV_WRITE_ERROR).c_str(), SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PLUGIN_NAME).c_str(), MB_OK | MB_ICONEXCLAMATION);
                    break;
                }
            }
        }
        else
        {
            SalGeneral->DestroySafeWaitWindow();
            const std::wstring processed = SPLFormatStringOwned(
                LangStr(IDS_FILESPROCESSED).c_str(), data.ProcessedFiles, data.TotalFiles);
            SalGeneral->SalMessageBox(parent, processed.c_str(),
                                      SPLLoadStrOwned(SalGeneral, HLanguage, IDS_PLUGIN_NAME).c_str(), MB_OK | MB_ICONSTOP);
        }
    }

    return ret;
}

BOOL WINAPI
CPluginInterfaceForMenuExt::HelpForMenuItem(HWND parent, int id)
{
    int helpID = 0;
    switch (id)
    {
    case MENUCMD_HTMLEXPORT:
        helpID = IDH_EXPORT;
        break;
    }
    if (helpID != 0)
        SalGeneral->OpenHtmlHelp(parent, HHCDisplayContext, helpID, FALSE);
    return helpID != 0;
}

std::wstring FStrW(const wchar_t* format, ...)
{
    va_list args;
    va_start(args, format);
    std::wstring result = SPLFormatStringOwnedV(format, args);
    va_end(args);
    return result;
}

char* FormatDiagnostic(const char* format, ...)
{
    static thread_local std::string buffer;
    static char empty[] = "";
    if (format == NULL)
        return empty;

    va_list args;
    va_start(args, format);
    va_list lengthArgs;
    va_copy(lengthArgs, args);
    const int length = _vscprintf(format, lengthArgs);
    va_end(lengthArgs);
    if (length < 0)
    {
        va_end(args);
        return empty;
    }

    try
    {
        buffer.resize(static_cast<size_t>(length) + 1);
        vsnprintf_s(buffer.data(), buffer.size(), _TRUNCATE, format, args);
        buffer.resize(static_cast<size_t>(length));
        va_end(args);
        return buffer.data();
    }
    catch (...)
    {
        va_end(args);
        return empty;
    }
}

bool IsUTF8Text(const char* s)
{
    int nUTF8 = 0, cnt = (int)strlen(s);

    while (cnt-- > 0)
    {
        if (*s & 0x80)
        {
            if ((*s & 0xe0) == 0xc0)
            {
                if (!s[1])
                {
                    if (cnt)
                    { // incomplete 2-byte sequence
                        nUTF8 = 0;
                    }
                    break;
                }
                else if ((s[1] & 0xc0) != 0x80)
                {
                    nUTF8 = 0;
                    break; // not in UCS2
                }
                else
                {
                    nUTF8++;
                    s += 2;
                    cnt--;
                }
            }
            else if ((*s & 0xf0) == 0xe0)
            {
                if (!s[1] || !s[2])
                {
                    if (cnt > 1)
                    { // incomplete 3-byte sequence
                        nUTF8 = 0;
                    }
                    break;
                }
                else if ((s[1] & 0xc0) != 0x80 || (s[2] & 0xc0) != 0x80)
                {
                    nUTF8 = 0;
                    break; // not in UCS2
                }
                else
                {
                    nUTF8++;
                    s += 3;
                    cnt -= 2;
                }
            }
            else
            {
                nUTF8 = 0;
                break; // not in UCS2
            }
        }
        else
        {
            s++;
        }
    }

    if (nUTF8 > 0)
    {
        // At least one 2-or-more-bytes UTF8 sequence found and no invalid sequences found
        return true;
    }
    return false;
}

void ExecuteFile(const wchar_t* fname)
{
    if (!SalShellExecute(::GetDesktopWindow(), L"open", fname, L"", L".", SW_SHOW).success)
    {
        // let the user choose what to associate it with
        const std::wstring parameters = std::wstring(L"shell32.dll, OpenAs_RunDLL \"") + fname + L"\"";
        SalShellExecute(NULL, L"open", L"rundll32.exe", parameters.c_str(), NULL, SW_SHOW);
    }
}

BOOL ShowOpenFileDialog(HWND parent, const wchar_t* title, const wchar_t* filter,
                        std::wstring& fileName, const wchar_t* ext, BOOL save)
{
    CALL_STACK_MESSAGE4("ShowOpenFileDialog(, %ls, %ls, , %d)", title, filter, save);
    OPENFILENAMEW ofn;
    memset(&ofn, 0, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = parent;
    ofn.Flags = OFN_EXPLORER | OFN_HIDEREADONLY | OFN_NOCHANGEDIR /*| OFN_ENABLEHOOK*/;
    ofn.nFilterIndex = 1;

    // Build the double-NUL-terminated wide filter directly from the '|'-separated source,
    // rather than mutating 'filter' in place (narrow) and re-widening the result.
    std::wstring filterW;
    {
        const wchar_t* segStart = filter;
        for (const wchar_t* s = filter;; s++)
        {
            if (*s == L'|' || *s == 0)
            {
                filterW.append(segStart, s - segStart);
                filterW.push_back(L'\0');
                if (*s == 0)
                    break;
                segStart = s + 1;
            }
        }
    }
    filterW.push_back(L'\0');
    DWORD attr = SalGeneral->SalGetFileAttributes(fileName.c_str());
    std::wstring initialDirectory;
    if (attr != 0xFFFFFFFF && (attr & FILE_ATTRIBUTE_DIRECTORY))
    {
        initialDirectory = fileName;
        fileName.clear();
        ofn.lpstrInitialDir = initialDirectory.c_str();
    }
    ofn.lpstrFilter = filterW.c_str();
    ofn.lpstrTitle = title;
    ofn.lpstrDefExt = ext != NULL && *ext == L'.' ? ext + 1 : ext;

    if (save)
    {
        ofn.Flags |= OFN_OVERWRITEPROMPT;
        return SPLSafeGetSaveFileNameOwned(SalGeneral, &ofn, fileName);
    }

    ofn.Flags |= OFN_FILEMUSTEXIST;
    std::vector<std::wstring> files{fileName};
    if (!SPLSafeGetOpenFileNamesOwned(SalGeneral, &ofn, files))
        return FALSE;
    fileName = files[0];
    return TRUE;
}
