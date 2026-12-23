// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

// DiskMapPlugin.cpp : Defines the entry point for the DLL application.
//

#include "precomp.h"
#include "common/SalLanguageUi.h"
#include "SallyUrls.h"
#include "DiskMapPlugin.h"

#include "../DiskMap/GUI.MainWindow.h"

//for plugin registration... not translatable?
#define DISKMAP_WIDEN_IMPL(value) L##value
#define DISKMAP_WIDEN(value) DISKMAP_WIDEN_IMPL(value)
#define PLUGIN_NAME_EN L"DiskMap" //non-translated plugin name, used before the translated resources are needed + for debug purposes
#define PLUGIN_FILE L"DISKMAP"    //registry key

int SalamanderVersion;

CPluginInterface PluginInterface;
CPluginInterfaceForMenuExt InterfaceForMenuExt;

CMyThreadQueue ThreadQueue("DiskMap Windows and Workers");

const wchar_t* CONFIG_CLOSECONFIRMATION = L"Confirm ESC Close";
const wchar_t* CONFIG_SHOWFOLDERS = L"Highlight Folders";
const wchar_t* CONFIG_SHOWTOOLTIP = L"Display Tooltip";
const wchar_t* CONFIG_PATHFORMAT = L"Tooltip Path Format";

std::wstring LangStr(int resID);

const wchar_t* const szPluginWebsite = Sally::Urls::Website; // original domain not running: http://salamander.diskmap.net

HINSTANCE DLLInstance = NULL; // handle to SPL - language-independent resources
HINSTANCE HLanguage = NULL;   // handle to the module with language-dependent resources (this DLL)

HACCEL hAccelTable = NULL;

// general Salamander interface - valid from the moment the plugin starts until it shuts down
CSalamanderGeneralAbstract* SalamanderGeneral = NULL;

// variable definition for "dbg.h"
CSalamanderDebugAbstract* SalamanderDebug = NULL;

// interface providing custom Windows controls used in Salamander
CSalamanderGUIAbstract* SalamanderGUI = NULL;

BOOL APIENTRY DllMain(HMODULE hModule,
                      DWORD ul_reason_for_call,
                      LPVOID lpReserved)
{
    switch (ul_reason_for_call)
    {
    case DLL_PROCESS_ATTACH:
        DLLInstance = hModule;
        break;
    case DLL_THREAD_ATTACH:
    case DLL_THREAD_DETACH:
    case DLL_PROCESS_DETACH:
        break;
    }
    return TRUE;
}

class CSalamanderCallback : public CSalamanderCallbackAbstract
{
public:
    BOOL FocusFile(wchar_t const* fileName)
    {
        return QueuePanel(fileName, false);
    }
    BOOL OpenFolder(wchar_t const* path)
    {
        return QueuePanel(path, true);
    }
    BOOL QueuePanel(const wchar_t* path, bool directory)
    {
        if (!SalamanderGeneral->SalamanderIsNotBusy(nullptr)) return FALSE;
        const auto command = sally::diskmap_actions::QueuePanelRequest(path ? path : L"", directory);
        if (!command) return FALSE;
        return sally::diskmap_actions::PostPanelRequest(command);
    }
    BOOL DeliverPanel(unsigned command)
    {
        auto request = sally::diskmap_actions::TakePanelRequest(command);
        if (!request) return FALSE;
        std::wstring name;
        if (!request->Directory && !SPLCutDirectoryOwned(SalamanderGeneral, request->Path, &name)) return FALSE;
        SalamanderGeneral->SkipOneActivateRefresh();
        SalamanderGeneral->FocusNameInPanel(PANEL_SOURCE, request->Path.c_str(), name.c_str());
        return TRUE;
    }
    BOOL CanOpenFolder()
    {
        return SalamanderGeneral->SalamanderIsNotBusy(nullptr);
    }
    //config Properties
    void SetCloseConfirm(BOOL value) { sally::diskmap_actions::SetPreference(IDM_OPTIONS_CONSFIRMCLOSE, value); }
    BOOL GetCloseConfirm() { return sally::diskmap_actions::ReadPreferences().CloseConfirmation; }

    void SetShowFolders(BOOL value) { sally::diskmap_actions::SetPreference(IDM_OPTIONS_SHOWFOLDERS, value); }
    BOOL GetShowFolders() { return sally::diskmap_actions::ReadPreferences().ShowFolders; }

    void SetShowTooltip(BOOL value) { sally::diskmap_actions::SetPreference(IDM_OPTIONS_SHOWTOOLTIP, value); }
    BOOL GetShowTooltip() { return sally::diskmap_actions::ReadPreferences().ShowTooltip; }

    void SetPathFormat(int value) { sally::diskmap_actions::SetPreference(IDM_PATHFORMAT_FIRST, value); }
    int GetPathFormat() { return sally::diskmap_actions::ReadPreferences().PathFormat; }

    BOOL ConfirmClose(HWND parent)
    {
        if (GetCloseConfirm() == FALSE)
            return TRUE;

        BOOL checkstate = FALSE;
        MSGBOXEX_PARAMS msgpars;
        const std::wstring caption = LangStr(IDS_PLUGIN_NAME);
        const std::wstring text = LangStr(IDS_CLOSE_CONFIRMATION);
        const std::wstring checkBoxText = LangStr(IDS_CLOSE_CONFIRMATION_CHECKBOX);
        memset(&msgpars, 0, sizeof(msgpars));
        msgpars.HParent = parent;
        msgpars.Caption = caption.c_str();
        msgpars.Text = text.c_str();
        msgpars.Flags = MSGBOXEX_YESNO | MSGBOXEX_ICONQUESTION | MSGBOXEX_DEFBUTTON1 | MSGBOXEX_ESCAPEENABLED | MSGBOXEX_SILENT;
        msgpars.HIcon = NULL;
        msgpars.ContextHelpId = 0;
        msgpars.HelpCallback = NULL;
        msgpars.CheckBoxText = checkBoxText.c_str();
        msgpars.CheckBoxValue = &checkstate;
        msgpars.AliasBtnNames = NULL; //TODO: better buttons texts
        BOOL ret = (SalamanderGeneral->SalMessageBoxEx(&msgpars) == DIALOG_YES);
        if (checkstate == TRUE)
        {
            this->SetCloseConfirm(FALSE);
        }
        return ret;
    }
    BOOL CanFocusFile()
    {
        return SalamanderGeneral->SalamanderIsNotBusy(NULL);
    }
    void About(HWND hWndParent)
    {
        PluginInterface.About(hWndParent);
    }
    int GetClusterSize(wchar_t const* path)
    {
        DWORD SectorsPerCluster = 0;
        DWORD BytesPerSector = 0;
        DWORD NumberOfFreeClusters = 0;
        DWORD TotalNumberOfClusters = 0;
        if (!SalamanderGeneral->SalGetDiskFreeSpace(path, &SectorsPerCluster, &BytesPerSector, &NumberOfFreeClusters, &TotalNumberOfClusters))
        {
            return 512;
        }
        return BytesPerSector * SectorsPerCluster;
    }
};

CSalamanderCallback SalamanderCallback;
// ****************************************************************************

// Resource text remains owned by each call instead of sharing a fixed cyclic buffer.
std::wstring LangStr(int resID)
{
    return SPLLoadStrOwned(SalamanderGeneral, HLanguage, resID);
}

int WINAPI SalamanderPluginGetReqVer()
{
#ifdef OPENSAL_VERSION // version built for Salamander distribution will not be backward compatible with version 4.0 (unnecessary complication)
    return LAST_VERSION_OF_SALAMANDER;
#else  // OPENSAL_VERSION
    return SALSDK_COMPATIBLE_WITH_VER;
#endif // OPENSAL_VERSION
}

int WINAPI SalamanderPluginGetSDKVer()
{
    return LAST_VERSION_OF_SALAMANDER; // return current SDK version
}

CPluginInterfaceAbstract* WINAPI SalamanderPluginEntry(CSalamanderPluginEntryAbstract* salamander)
{
    // set SalamanderDebug for "dbg.h"
    SalamanderDebug = salamander->GetSalamanderDebug();
    // set SalamanderVersion for "spl_com.h"
    SalamanderVersion = salamander->GetVersion();
    //HANDLES_CAN_USE_TRACE();
    CALL_STACK_MESSAGE1("SalamanderPluginEntry()");

#ifdef OPENSAL_VERSION // version built for Salamander distribution will not be backward compatible with version 4.0 (unnecessary complication)
    // this plugin is made for the current Salamander version and higher - perform a check
    if (SalamanderVersion < LAST_VERSION_OF_SALAMANDER)
    { // reject older versions
        MessageBoxW(salamander->GetParentWindow(), DISKMAP_WIDEN(REQUIRE_LAST_VERSION_OF_SALAMANDER), PLUGIN_NAME_EN, MB_OK | MB_ICONERROR);
        return NULL;
    }
#else  // OPENSAL_VERSION
       // this plugin is made for Salamander 4.0 and higher - perform a check
    if (SalamanderVersion < SALSDK_COMPATIBLE_WITH_VER)
    { // reject older versions
        // wide: PLUGIN_NAME_EN is a fixed "DiskMap" narrow macro consumed at
        // several other call sites (SetThreadNameInVCAndTrace, ...) -
        // inlined the known wide literal here rather than widening the shared macro.
        MessageBoxW(salamander->GetParentWindow(), REQUIRE_COMPATIBLE_SAL_VERSION, L"DiskMap", MB_OK | MB_ICONERROR);
        return NULL;
    }
#endif // OPENSAL_VERSION

    // the plugin's resources (every language) are in its own DLL
    HLanguage = DLLInstance;

    // obtain the general Salamander interface
    SalamanderGeneral = salamander->GetSalamanderGeneral();
    // obtain the interface providing customized Windows controls used in Salamander
    SalamanderGUI = salamander->GetSalamanderGUI();

    // set the name of the help file
    SalamanderGeneral->SetHelpFileName(L"diskmap.chm");

    CWindow::SetHInstance(DLLInstance, HLanguage);

    if (!CMainWindow::RegisterClass())
    {
        // This used to call the SDK's LoadStr specifically to AVOID this file's
        // own, which was a narrow LoadStringA wrapper. That reason is gone - LangStr() below is
        // wide - but the SDK call stays: it is reached before CMainWindow::RegisterClass has
        // succeeded, and reaching for local infrastructure on a failure path is how a diagnostic
        // turns into a second fault.
        MessageBoxW(salamander->GetParentWindow(),
                    L"RegisterClassEx() failed",
                    SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_PLUGIN_NAME).c_str(), MB_OK | MB_ICONERROR);
        return NULL;
    }

    CMainWindow::LoadResourceStrings();

    // set basic information about the plugin
    salamander->SetBasicPluginData(
        LangStr(IDS_PLUGIN_NAME).c_str(),
        FUNCTION_LOADSAVECONFIGURATION, //no functions :-P
        DISKMAP_WIDEN(VERSINFO_VERSION_NO_PLATFORM), DISKMAP_WIDEN(VERSINFO_COPYRIGHT),
        LangStr(IDS_PLUGIN_DESCRIPTION).c_str(),
        L"DISKMAP", //regKeyName
        NULL,        //extensions
        NULL         //fsName
    );

    // set the plugin home page URL
    salamander->SetPluginHomePageURL(szPluginWebsite);

    // only needed for the message loop in the plugin - windows do not need it
    hAccelTable = SalLoadAccelerators(HLanguage, IDC_ZAREVAKDISKMAP);

    return &PluginInterface;
}

void WINAPI CPluginInterface::About(HWND parent)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::diskmap_actions::Calls());
    if (!admission) return;
    const std::wstring text = SPLFormatStringOwned(
        L"%s %s\n\n%s\n\n%s", LangStr(IDS_PLUGIN_NAME).c_str(),
        DISKMAP_WIDEN(VERSINFO_VERSION), DISKMAP_WIDEN(VERSINFO_COPYRIGHT),
        LangStr(IDS_PLUGIN_DESCRIPTION).c_str());
    SalamanderGeneral->SalMessageBox(parent, text.c_str(), LangStr(IDS_PLUGIN_ABOUT).c_str(), MB_OK | MB_ICONINFORMATION);
}

void WINAPI CPluginInterface::Connect(HWND parent, CSalamanderConnectAbstract* salamander)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::diskmap_actions::Calls());
    if (!admission) return;
    //CALL_STACK_MESSAGE1("CPluginInterface::Connect(,)");

    /* TODO */ //Petr: now it is always Windows 2000, XP, Vista (there used to be a condition for W2K+)

    HICON icon = LoadIcon(DLLInstance, MAKEINTRESOURCE(IDI_ZAREVAKDISKMAP));
    if (icon != NULL)
    {
        CGUIIconListAbstract* iconList = SalamanderGUI->CreateIconList();
        if (iconList != NULL)
        {
            iconList->Create(16, 16, 1);
            iconList->ReplaceIcon(0, icon);
            salamander->SetIconListForGUI(iconList);
            salamander->SetPluginIcon(0);
            salamander->SetPluginMenuAndToolbarIcon(0);
        }
        DestroyIcon(icon);
    }
    /* used by the export_mnu.py script, which generates salmenu.mnu for Translator
   keep synchronized with the salamander->AddMenuItem() calls below...
MENU_TEMPLATE_ITEM PluginMenu[] = 
{
	{MNTT_PB, 0
	{MNTT_IT, IDS_PLUGIN_MENU
	{MNTT_PE, 0
};
*/
    //('eventMask' & 'state_or') != 0 && ('eventMask' & 'state_and') == 'state_and',
    salamander->AddMenuItem(
        -1,                                              //icon
        LangStr(IDS_PLUGIN_MENU).c_str(),                        //text
        SALHOTKEY('D', HOTKEYF_CONTROL | HOTKEYF_SHIFT), //hotkey
        MENUCMD_OPEN,                                    //id
        FALSE,                                           //callGetState
        MENU_EVENT_TRUE,                                 //OR mask
        MENU_EVENT_DISK,                                 //AND mask
        MENU_SKILLLEVEL_ALL);
}

void WINAPI CPluginInterface::Event(int event, DWORD param)
{
}

CPluginInterfaceForMenuExtAbstract* WINAPI CPluginInterface::GetInterfaceForMenuExt()
{
    return &InterfaceForMenuExt;
}

void WINAPI CPluginInterface::LoadConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::diskmap_actions::Calls());
    if (!admission) return;
    auto settings = sally::diskmap_actions::ReadPreferences();
    if (regKey)
    {
        registry->GetValue(regKey, CONFIG_CLOSECONFIRMATION, REG_DWORD, &settings.CloseConfirmation, sizeof(settings.CloseConfirmation));
        registry->GetValue(regKey, CONFIG_SHOWFOLDERS, REG_DWORD, &settings.ShowFolders, sizeof(settings.ShowFolders));
        registry->GetValue(regKey, CONFIG_SHOWTOOLTIP, REG_DWORD, &settings.ShowTooltip, sizeof(settings.ShowTooltip));
        registry->GetValue(regKey, CONFIG_PATHFORMAT, REG_DWORD, &settings.PathFormat, sizeof(settings.PathFormat));
    }
    if (settings.PathFormat < 0 || settings.PathFormat > IDM_PATHFORMAT_LAST - IDM_PATHFORMAT_FIRST) settings.PathFormat = 2;
    sally::diskmap_actions::PublishPreferences(settings);
}

void WINAPI CPluginInterface::SaveConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::diskmap_actions::Calls());
    if (!admission) return;
    auto settings = sally::diskmap_actions::ReadPreferences();
    registry->SetValue(regKey, CONFIG_CLOSECONFIRMATION, REG_DWORD, &settings.CloseConfirmation, sizeof(settings.CloseConfirmation));
    registry->SetValue(regKey, CONFIG_SHOWFOLDERS, REG_DWORD, &settings.ShowFolders, sizeof(settings.ShowFolders));
    registry->SetValue(regKey, CONFIG_SHOWTOOLTIP, REG_DWORD, &settings.ShowTooltip, sizeof(settings.ShowTooltip));
    registry->SetValue(regKey, CONFIG_PATHFORMAT, REG_DWORD, &settings.PathFormat, sizeof(settings.PathFormat));
}

struct TThreadInfoItem
{
    HANDLE Thread;
    std::atomic<HWND> MainWindow{nullptr};
    std::atomic<UINT_PTR> WindowIdentity{0};
    TThreadInfoItem* Next;
    TThreadInfoItem() { Clear(); }
    void Clear()
    {
        Thread = 0;
        MainWindow = 0;
        WindowIdentity = 0;
        Next = NULL;
    }
};

TThreadInfoItem BaseThreadItem;
TThreadInfoItem* FirstThreadItem = &BaseThreadItem;

// variant of starting the viewer thread without using the CThread object
struct CTVData
{
    BOOL AlwaysOnTop;
    const wchar_t* Name;
    int Left, Top, Width, Height;
    UINT ShowCmd;
    TThreadInfoItem* ThreadInfo;
    //BOOL ReturnLock;
    //HANDLE *Lock;
    //BOOL *LockOwner;
    BOOL Success;
    HANDLE Continue;
};

unsigned int WINAPI WindowThreadBody(void* param)
{
    CTVData* data = static_cast<CTVData*>(param);
    struct Startup
    {
        CTVData*& Data;
        ~Startup() { if (Data) { Data->Success = FALSE; SalSetEvent(Data->Continue); } }
    } startup{data};
    struct WindowOwner
    {
        void operator()(CMainWindow* window) const
        {
            if (window->GetHandle()) window->Destroy();
            delete window;
        }
    };
    bool initialized = false;
    TThreadInfoItem* info = nullptr;
    unsigned result = 1;
    try
    {
        sally::plugin_actions::ActionCallGate::Lease admission(sally::diskmap_actions::Calls());
        if (!admission) return result;
        TraceAttachCurrentThread();
        SetThreadNameInVCAndTrace(L"DiskMap");
        const auto com = CoInitialize(nullptr);
        initialized = SUCCEEDED(com);
        if (!initialized) return result;
        info = data->ThreadInfo;
        std::unique_ptr<CMainWindow, WindowOwner> window(new CMainWindow(nullptr));
        if (info)
        {
            window->NativeWindowRecord = &info->MainWindow;
            info->WindowIdentity.store(window->ActionSource->Identity);
        }
        if (!window->Create(data->Left, data->Top, data->Width, data->Height, data->AlwaysOnTop))
        {
            if (initialized) { CoUninitialize(); initialized = false; }
            return result;
        }
        sally::diskmap_actions::SetThreadSource(window->ActionSource);
#ifdef SAL_POSIX_PLUGIN
        sally::diskmap_actions::SetWindowSource(window->GetHandle(), window->ActionSource);
#endif
        window->SetCallback(&SalamanderCallback);
        window->Show(data->ShowCmd);
        data->Success = window->SetPath(data->Name, FALSE) && window->InitializeActions();
        info = data->ThreadInfo;
        if (info) info->MainWindow = window->GetHandle();
        const bool ready = data->Success != FALSE;
        SalSetEvent(data->Continue);
        data = nullptr;
        if (ready)
        {
            window->PopulateStart();
            MSG message;
            while (window->GetHandle() && GetMessageW(&message, nullptr, 0, 0) > 0)
            {
                if (!window->ProcessActionMessage(message) &&
                    (sally::plugin_actions::GetConnection() || !TranslateAccelerator(message.hwnd, hAccelTable, &message)))
                {
                    TranslateMessage(&message);
                    DispatchMessageW(&message);
                }
            }
            result = 0;
        }
        if (info) info->MainWindow = nullptr;
        window.reset(); // Native owners and endpoint cells close before thread admission ends.
        if (initialized) { CoUninitialize(); initialized = false; }
    }
    catch (...)
    {
        // The owning UI thread unwinds all native owners before returning to Win32.
    }
    if (info) info->MainWindow = nullptr;
    if (initialized) CoUninitialize();
    return result;
}

DWORD WINAPI WindowThreadBodyTrace(void* param)
{
    return SalamanderDebug->CallWithCallStack(WindowThreadBody, param);
}

BOOL OpenDiskMapWindow(HWND parent, const wchar_t* name)
{
    TThreadInfoItem* NewThreadInfo = NULL;
    TThreadInfoItem* tmpThreadInfo = FirstThreadItem;

    // find the first unused one
    while (true) //tmpThreadInfo->Next != NULL)
    {
        // only for those that do not currently have a window displayed
        if (tmpThreadInfo->MainWindow == 0)
        {
            // the thread has never existed
            if (tmpThreadInfo->Thread == 0)
            {
                NewThreadInfo = tmpThreadInfo;
                break;
            }
            else
            {
                if (ThreadQueue.WaitForExit(tmpThreadInfo->Thread, 0))
                {
                    // can be used if the thread is no longer running...
                    NewThreadInfo = tmpThreadInfo;
                    break;
                }
            }
        }

        // the last element is also used, so add a new one
        if (tmpThreadInfo->Next == NULL)
        {
            NewThreadInfo = new TThreadInfoItem();
            tmpThreadInfo->Next = NewThreadInfo;
            break;
        }

        tmpThreadInfo = tmpThreadInfo->Next;
    }

    CTVData data;

    data.Name = name;

    data.AlwaysOnTop = FALSE;
    data.Left = CW_USEDEFAULT;
    data.Top = CW_USEDEFAULT;
    data.Width = CW_USEDEFAULT;
    data.Height = CW_USEDEFAULT;
    data.ShowCmd = SW_SHOW;

    data.ThreadInfo = NewThreadInfo;

    data.Success = FALSE;

    WINDOWPLACEMENT wndpl;
    wndpl.length = sizeof(WINDOWPLACEMENT);
    if (GetWindowPlacement(parent, &wndpl))
    {
        data.ShowCmd = wndpl.showCmd;
    }

    RECT rect;
    if (GetWindowRect(parent, &rect))
    {
        data.Left = rect.left;
        data.Top = rect.top;

        data.Width = rect.right - rect.left;
        data.Height = rect.bottom - rect.top;
    }

    BOOL alwaysOnTop = FALSE;
    if (SalamanderGeneral->GetConfigParameter(SALCFG_ALWAYSONTOP, &alwaysOnTop, sizeof(alwaysOnTop), NULL))
    {
        data.AlwaysOnTop = alwaysOnTop;
    }

    data.Continue = SalCreateEvent(false, false);

    if (data.Continue == NULL)
    {
        //TRACE_E("Unable to create Continue event.");
        return FALSE;
    }

    DWORD threadId = 0;
    HANDLE hThread = SalCreateThread(WindowThreadBodyTrace, &data, &threadId, 0, true); // CREATE_SUSPENDED: register before executing plugin code

    if (hThread != NULL)
    {
        if (!ThreadQueue.Add(hThread, threadId))
        {
            SalTerminateThread(hThread, 1); SalWaitForSingleObject(hThread, INFINITE); CloseHandle(hThread);
            CloseHandle(data.Continue); return FALSE;
        }
        NewThreadInfo->Thread = hThread;
        if (SalResumeThread(hThread) == DWORD(-1))
        {
            SalTerminateThread(hThread, 1); ThreadQueue.WaitForExit(hThread, INFINITE);
            NewThreadInfo->Thread = nullptr; CloseHandle(data.Continue); return FALSE;
        }
        //TRACE_I("hThread created");
        // wait until the thread processes the provided data and returns the results (on POSIX the thread's windows are
        // made on this, the UI thread: it runs them while it waits)
#ifdef SAL_POSIX_PLUGIN
        SalWaitPumpingPosix(data.Continue, INFINITE);
#else
        SalWaitForSingleObject(data.Continue, INFINITE);
#endif
        SalCloseEvent(data.Continue);

        return data.Success;
    }
    else
    {
        NewThreadInfo->Thread = 0; // signals that the thread was not created
        //TRACE_I("hThread problem");
        SalCloseEvent(data.Continue);
        return FALSE;
    }
}

BOOL WINAPI CPluginInterface::Release(HWND parent, BOOL force)
{
    const bool idle = sally::diskmap_actions::Calls().Release(force != FALSE);
    if (!idle && !force) return FALSE;
    for (auto* item = FirstThreadItem; item; item = item->Next)
    {
        const HWND window = item->MainWindow.load();
        const auto message = sally::diskmap_actions::NativeCloseMessage();
        const auto identity = item->WindowIdentity.load();
        if (window && message && identity) PostMessageW(window, message, identity, 0);
    }
#ifdef SAL_POSIX_PLUGIN
    // on POSIX this thread (the UI thread) runs the windows' closing: it runs it while it waits for their threads, so
    // they have ended when they are counted below (on Windows each thread closes its own windows meanwhile)
    // a finished thread's handle is the thread queue's, closed once the queue sees it ended (a window closed before
    // this one): the queue is asked whether it still runs, the handle never waited on here
    const ULONGLONG until = GetTickCount64() + 3000;
    for (auto* item = FirstThreadItem; item; item = item->Next)
        while (item->Thread && !ThreadQueue.WaitForExit(item->Thread, 0) && GetTickCount64() < until)
            SalPumpPosix(20);
#endif
    if (force) sally::diskmap_actions::ClosePanelRequests();
    // Never terminate an executing UI/worker frame. A forced refusal retains
    // its module and resource owners until process exit; ordinary refusal resumes.
    if (!idle || !ThreadQueue.KillAll(FALSE, 0))
    {
        if (force) sally::plugin_actions::ViewerThreadLifetime::RetainModuleUntilExit();
        else sally::diskmap_actions::Calls().Resume();
        return FALSE;
    }
    sally::diskmap_actions::ClosePanelRequests();
    auto* item = FirstThreadItem;
    while (item)
    {
        auto* next = item->Next;
        if (item != &BaseThreadItem) delete item;
        item = next;
    }
    BaseThreadItem.Clear();
    BaseThreadItem.Next = nullptr;
    DestroyAcceleratorTable(hAccelTable);
    CMainWindow::UnloadResourceStrings();
    CMainWindow::UnregisterClass();
    return TRUE;
}

BOOL WINAPI CPluginInterfaceForMenuExt::ExecuteMenuItem(CSalamanderForOperationsAbstract* salamander, HWND parent, int id, DWORD eventMask)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::diskmap_actions::Calls());
    if (!admission) return FALSE;
    if (id >= sally::diskmap_actions::PanelRequestFirst && id <= sally::diskmap_actions::PanelRequestLast)
    {
        SalamanderCallback.DeliverPanel(static_cast<unsigned>(id));
        return TRUE;
    }
    switch (id)
    {
    case MENUCMD_OPEN: // example of how to process the input path to a directory/file
    {
        //TRACE_I("MENUCMD_OPEN");
        // path suggestion - here only the Windows path in the target panel (otherwise an empty string)

        // the current path is needed to convert relative paths to absolute ones
        int type;
        BOOL curPathIsDisk = FALSE;
        std::wstring wideCurPath;
        if (SPLGetPanelPathOwned(SalamanderGeneral, PANEL_SOURCE, wideCurPath, &type))
        {
            if (type == PATH_TYPE_WINDOWS) // we take only disk paths
                curPathIsDisk = TRUE;
        }

        //TODO: there should be a prompt asking the user for the path and confirming it...

        if (curPathIsDisk) // 'path' is the path to a file/directory, perform the requested action with it
        {
            //TRACE_I("Opening(" << wideCurPath << ")." /*"): " << GetErrorText(error)*/);
            OpenDiskMapWindow(parent, wideCurPath.c_str());
        }
        else
        {
            //TRACE_I("Not disk.");
        }

        return FALSE; // do not unselect items in the panel
    }
    default:
        SalamanderGeneral->ShowMessageBox(L"Unknown command.", L"DISKMAP", MSGBOX_ERROR);
        break;
    }
    return FALSE;
}

BOOL WINAPI CPluginInterfaceForMenuExt::HelpForMenuItem(HWND parent, int id)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::diskmap_actions::Calls());
    if (!admission) return FALSE;
    int helpID = 0;
    switch (id)
    {
    case MENUCMD_OPEN:
        helpID = IDH_SHOWDISKMAP;
        break;
    }
    if (helpID != 0)
        SalamanderGeneral->OpenHtmlHelp(parent, HHCDisplayContext, helpID, FALSE);
    return helpID != 0;
}
