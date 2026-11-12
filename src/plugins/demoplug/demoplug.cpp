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

#define DEMOPLUG_WIDEN_IMPL(value) L##value
#define DEMOPLUG_WIDEN(value) DEMOPLUG_WIDEN_IMPL(value)

// plugin interface object whose methods are invoked by Salamander
CPluginInterface PluginInterface;
// additional parts of the CPluginInterface implementation
CPluginInterfaceForArchiver InterfaceForArchiver;
CPluginInterfaceForViewer InterfaceForViewer;
CPluginInterfaceForMenuExt InterfaceForMenuExt;
CPluginInterfaceForFS InterfaceForFS;
CPluginInterfaceForThumbLoader InterfaceForThumbLoader;

// global data
const wchar_t* PluginNameEN = L"DemoPlug"; // untranslated plugin name, used before the translated resources are needed and for debugging
const wchar_t* PluginNameShort = L"DEMOPLUG"; // plugin name (short form, without spaces)

sally::demo_actions::ConfigurationState& sally::demo_actions::Configuration()
{
    static ConfigurationState state;
    return state;
}
int Size2FixedWidth = 0;                  // Size2 column (archiver): low/high word -> left/right panel: FixedWidth
int Size2Width = 0;                       // Size2 column (archiver): low/high word -> left/right panel: Width
int CreatedFixedWidth = 0;                // Created column (FS): low/high word -> left/right panel: FixedWidth
int CreatedWidth = 0;                     // Created column (FS): low/high word -> left/right panel: Width
int ModifiedFixedWidth = 0;               // Modified column (FS): low/high word -> left/right panel: FixedWidth
int ModifiedWidth = 0;                    // Modified column (FS): low/high word -> left/right panel: Width
int AccessedFixedWidth = 0;               // Accessed column (FS): low/high word -> left/right panel: FixedWidth
int AccessedWidth = 0;                    // Accessed column (FS): low/high word -> left/right panel: Width
int DFSTypeFixedWidth = 0;                // DFS Type column (FS): low/high word -> left/right panel: FixedWidth
int DFSTypeWidth = 0;                     // DFS Type column (FS): low/high word -> left/right panel: Width


const wchar_t* CONFIG_KEY = L"test key";
const wchar_t* CONFIG_STR = L"test string";
const wchar_t* CONFIG_NUMBER = L"test number";
const wchar_t* CONFIG_SAVEPOS = L"SavePosition";
const wchar_t* CONFIG_WNDPLACEMENT = L"WindowPlacement";
const wchar_t* CONFIG_SIZE2FIXEDWIDTH = L"Size2FixedWidth";
const wchar_t* CONFIG_SIZE2WIDTH = L"Size2Width";
const wchar_t* CONFIG_CREATEDFIXEDWIDTH = L"CreatedFixedWidth";
const wchar_t* CONFIG_CREATEDWIDTH = L"CreatedWidth";
const wchar_t* CONFIG_MODIFIEDFIXEDWIDTH = L"ModifiedFixedWidth";
const wchar_t* CONFIG_MODIFIEDWIDTH = L"ModifiedWidth";
const wchar_t* CONFIG_ACCESSEDFIXEDWIDTH = L"AccessedFixedWidth";
const wchar_t* CONFIG_ACCESSEDWIDTH = L"AccessedWidth";
const wchar_t* CONFIG_DFSTYPEFIXEDWIDTH = L"DFSTypeFixedWidth";
const wchar_t* CONFIG_DFSTYPEWIDTH = L"DFSTypeWidth";

// ConfigVersion: 0 - no configuration was loaded from the registry (fresh plugin installation),
//                1 - first configuration version
//                2 - second configuration version (some configuration values were added)
//                3 - third configuration version (extension "dmp2" added)
//                4 - fourth configuration version (changed extension "dmp" (collides with minidumps) to "dop" and "dmp2" to "dop2")

int ConfigVersion = 0;           // version of the configuration loaded from the registry (see the descriptions above)
#define CURRENT_CONFIG_VERSION 4 // current configuration version (stored in the registry when the plugin unloads)
const wchar_t* CONFIG_VERSION = L"Version";

// pointers to lowercase/uppercase mapping tables
unsigned char* LowerCase = NULL;
unsigned char* UpperCase = NULL;

HINSTANCE DLLInstance = NULL; // handle to the SPL - language-independent resources
HINSTANCE HLanguage = NULL;   // handle to the module with language-dependent resources (this DLL)

// Salamander general interface - valid from startup until the plugin shuts down
CSalamanderGeneralAbstract* SalamanderGeneral = NULL;

// variable declaration for "dbg.h"
CSalamanderDebugAbstract* SalamanderDebug = NULL;

// variable declaration for "spl_com.h"
int SalamanderVersion = 0;

// interface that provides customized Windows controls used in Salamander
CSalamanderGUIAbstract* SalamanderGUI = NULL;

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    if (fdwReason == DLL_PROCESS_ATTACH)
    {
        DLLInstance = hinstDLL;

        INITCOMMONCONTROLSEX initCtrls;
        initCtrls.dwSize = sizeof(INITCOMMONCONTROLSEX);
        initCtrls.dwICC = ICC_BAR_CLASSES;
        if (!InitCommonControlsEx(&initCtrls))
        {
            // wide: English-only diagnostic, no LangStr involved (HLanguage
            // isn't set yet at DllMain time) - same shape as undelete.cpp's fix (208).
            MessageBoxW(NULL, L"InitCommonControlsEx failed!", L"Error", MB_OK | MB_ICONERROR);
            return FALSE; // DLL won't start
        }
    }

    return TRUE; // DLL can be loaded
}

std::wstring LangStr(int resID)
{
    return SPLLoadStrOwned(SalamanderGeneral, HLanguage, resID);
}

SallyActionStatusV1 OnConfiguration(HWND hParent, const std::function<bool()>& canCommit)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::demo_actions::Calls());
    if (!admission) return SALLY_ACTION_QUIESCING;
    auto& configuration = sally::demo_actions::Configuration();
    if (!configuration.BeginEdit())
    {
        SalamanderGeneral->SalMessageBox(hParent, LangStr(IDS_CFG_ALREADY_OPENED).c_str(), LangStr(IDS_PLUGINNAME).c_str(),
                                         MB_ICONINFORMATION | MB_OK);
        return SALLY_ACTION_UNAVAILABLE;
    }
    struct EndEdit { sally::demo_actions::ConfigurationState& State; ~EndEdit() { State.EndEdit(); } } end{configuration};
    auto draft = configuration.Read();
    const auto result = CConfigDialog(hParent, draft.Values).Execute();
    configuration.RememberPage(draft.Values.LastPage);
    if (result != IDOK) return result == IDCANCEL ? SALLY_ACTION_OK : SALLY_ACTION_UNAVAILABLE;
    if ((canCommit && !canCommit()) || !configuration.Commit(draft)) return SALLY_ACTION_STALE_ORIGIN;
    ViewerWindowQueue.BroadcastMessage(WM_USER_VIEWERCFGCHNG, 0, 0);
    return SALLY_ACTION_OK;
}

void OnAbout(HWND hParent)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::demo_actions::Calls());
    if (!admission) return;
    const std::wstring text = SPLFormatStringOwned(
        L"%s %s\n\n%s\n\n%s", LangStr(IDS_PLUGINNAME).c_str(),
        DEMOPLUG_WIDEN(VERSINFO_VERSION), DEMOPLUG_WIDEN(VERSINFO_COPYRIGHT),
        LangStr(IDS_PLUGIN_DESCRIPTION).c_str());
    SalamanderGeneral->SalMessageBox(hParent, text.c_str(), LangStr(IDS_ABOUT).c_str(), MB_OK | MB_ICONINFORMATION);
}

void InitIconOverlays()
{
    // clear the currently registered icon overlays so we stay clean even if an error occurs
    SalamanderGeneral->SetPluginIconOverlays(0, NULL);

    HINSTANCE imageResDLL = HANDLES(LoadLibraryExW(L"imageres.dll", NULL, LOAD_LIBRARY_AS_DATAFILE));
    // Salamander does not run without imageres.dll, so loading it here cannot fail

    // 48x48 only from XP onward (soon obsolete, we will run only on XP+, then drop it)
    // in reality large icons have been supported for a long time and can be enabled via
    // Desktop/Properties/???/Large Icons; note that there will be no system image list
    // for 32x32 icons in that case, and we should fetch the actual icon sizes from the system
    // for now we ignore it and enable 48x48 only from XP where they are normally available
    int iconSizes[3] = {16, 32, 48};
    if (!SalIsWindowsVersionOrGreater(5, 1, 0)) // not WindowsXPAndLater: not XP or later
        iconSizes[2] = 32;

    HINSTANCE iconDLL = imageResDLL;
    int iconOverlaysCount = 0;
    HICON iconOverlays[6];
    int iconIndex = 164; // shared icon-overlay
    for (int i = 0; i < 3; i++)
    {
        iconOverlays[iconOverlaysCount++] = (HICON)LoadImage(iconDLL, MAKEINTRESOURCE(iconIndex),
                                                             IMAGE_ICON, iconSizes[i], iconSizes[i],
                                                             SalamanderGeneral->GetIconLRFlags());
    }

    iconIndex = 97; // slow file icon-overlay
    for (int i = 0; i < 3; i++)
    {
        iconOverlays[iconOverlaysCount++] = (HICON)LoadImage(iconDLL, MAKEINTRESOURCE(iconIndex),
                                                             IMAGE_ICON, iconSizes[i], iconSizes[i],
                                                             SalamanderGeneral->GetIconLRFlags());
    }

    // register two overlays: shared + slow file
    // NOTE: if icon loading fails, SetPluginIconOverlays() fails but releases the valid icons in iconOverlays[]
    SalamanderGeneral->SetPluginIconOverlays(iconOverlaysCount / 3, iconOverlays);

    if (imageResDLL != NULL)
        HANDLES(FreeLibrary(imageResDLL));
}

//
// ****************************************************************************
// SalamanderPluginGetReqVer and SalamanderPluginGetSDKVer
//

#ifdef __BORLANDC__
extern "C"
{
    int WINAPI SalamanderPluginGetReqVer();
    int WINAPI SalamanderPluginGetSDKVer();
    CPluginInterfaceAbstract* WINAPI SalamanderPluginEntry(CSalamanderPluginEntryAbstract* salamander);
};
#endif // __BORLANDC__

int WINAPI SalamanderPluginGetReqVer()
{
#ifdef DEMOPLUG_COMPATIBLE_WITH_500
    return 103; // plugin works in Open Salamander 5.0 or later
#else           // DEMOPLUG_COMPATIBLE_WITH_500
    return LAST_VERSION_OF_SALAMANDER;
#endif          // DEMOPLUG_COMPATIBLE_WITH_500
}

int WINAPI SalamanderPluginGetSDKVer()
{
    return LAST_VERSION_OF_SALAMANDER; // return current SDK version
}

//
// ****************************************************************************
// SalamanderPluginEntry
//

/*
void WINAPI TestLoadOrSaveConfiguration(BOOL load, HKEY regKey,
                                        CSalamanderRegistryAbstract *registry, void *param)
{
  CALL_STACK_MESSAGE2("TestLoadOrSaveConfiguration(%d, ,)", load);
  std::wstring buf;
  if (load)  // load
  {
    // load default configuration
    buf[0] = 0;

    if (regKey != NULL)   // load from the registry
    {
      HKEY actKey;
      if (registry->OpenKey(regKey, "test-key", actKey))
      {
        if (!registry->GetValue(actKey, "test-value", REG_SZ, buf, buf.Size())) buf[0] = 0;
        registry->CloseKey(actKey);
      }
    }
  }
  else  // save
  {
    strcpy(buf, "test-string");
    HKEY actKey;
    if (registry->CreateKey(regKey, "test-key", actKey))
    {
      registry->SetValue(actKey, "test-value", REG_SZ, buf, -1);
      registry->CloseKey(actKey);
    }
  }
}
*/

/*
struct VS_VERSIONINFO_HEADER
{
  WORD  wLength;
  WORD  wValueLength;
  WORD  wType;
};

BOOL GetModuleVersion(HINSTANCE hModule, char *buffer, int bufferLen)
{
  HRSRC hRes = FindResource(hModule, MAKEINTRESOURCE(VS_VERSION_INFO), RT_VERSION);
  if (hRes == NULL)
  {
    lstrcpyn(buffer, "unknown", bufferLen);
    return FALSE;
  }

  HGLOBAL hVer = LoadResource(hModule, hRes);
  if (hVer == NULL)
  {
    lstrcpyn(buffer, "unknown", bufferLen);
    return FALSE;
  }

  DWORD resSize = SizeofResource(hModule, hRes);
  const BYTE *first = (BYTE*)LockResource(hVer);
  if (resSize == 0 || first == 0)
  {
    lstrcpyn(buffer, "unknown", bufferLen);
    return FALSE;
  }
  const BYTE *iterator = first + sizeof(VS_VERSIONINFO_HEADER);

  DWORD signature = 0xFEEF04BD;

  while (memcmp(iterator, &signature, 4) != 0)
  {
    iterator++;
    if (iterator + 4 >= first + resSize)
    {
      lstrcpyn(buffer, "unknown", bufferLen);
      return FALSE;
    }
  }

  VS_FIXEDFILEINFO *ffi = (VS_FIXEDFILEINFO *)iterator;

  char buff[200];
  sprintf(buff, "%d.%d.%d.%d", HIWORD(ffi->dwFileVersionMS), LOWORD(ffi->dwFileVersionMS),
           HIWORD(ffi->dwFileVersionLS), LOWORD(ffi->dwFileVersionLS));
  lstrcpyn(buffer, buff, bufferLen);
  return TRUE;
}
*/
/*

BOOL GetVerInfo(const char *fileName)
{
   BOOL bResult = FALSE;
   DWORD  handle;
   UINT  uiInfoSize;
   UINT  uiVerSize ;
   UINT  uiSize ;
   BYTE* pbData = NULL ;
   DWORD* lpBuffer;;
   char szName[512] ;

   // Get the size of the version information.
   uiInfoSize = ::GetFileVersionInfoSize(fileName, &handle);
   if (uiInfoSize == 0) return FALSE ;

   // Allocate a buffer for the version information.
   pbData = new BYTE[uiInfoSize] ;

   // Fill the buffer with the version information.
   bResult = ::GetFileVersionInfo(fileName, handle, uiInfoSize, pbData);
   if (!bResult) goto NastyGoto ;

   // Get the translation information.
   bResult = 
     ::VerQueryValue( pbData,
                      "\\VarFileInfo\\Translation",
                      (void**)&lpBuffer,
                      &uiVerSize);
   if (!bResult) goto NastyGoto ;

   bResult = uiVerSize ;
   if (!bResult) goto NastyGoto ;

   // Build the path to the OLESelfRegister key
   // using the translation information.
   sprintf( szName,
             "\\StringFileInfo\\%04hX%04hX\\OLESelfRegister",
             LOWORD(*lpBuffer),
             HIWORD(*lpBuffer)) ;

   // Search for the key.
   bResult = ::VerQueryValue( pbData, 
                              szName, 
                              (void**)&lpBuffer, 
                              &uiSize);

NastyGoto:
   delete [] pbData ;
   return bResult ;
}


*/
CPluginInterfaceAbstract* WINAPI SalamanderPluginEntry(CSalamanderPluginEntryAbstract* salamander)
{
    // set SalamanderDebug for "dbg.h"
    SalamanderDebug = salamander->GetSalamanderDebug();
    // set SalamanderVersion for "spl_com.h"
    SalamanderVersion = salamander->GetVersion();

    HANDLES_CAN_USE_TRACE();
    CALL_STACK_MESSAGE1("SalamanderPluginEntry()");

    //  char path[MAX_PATH];
    //  GetModuleFileName(DLLInstance, path, MAX_PATH);
    //  GetVerInfo(path, path, MAX_PATH);

    // this plugin targets the current Salamander version and newer - perform a check
#ifdef DEMOPLUG_COMPATIBLE_WITH_500
    if (SalamanderVersion < 103) // plugin works in Open Salamander 5.0 or later
#else                            // DEMOPLUG_COMPATIBLE_WITH_500
    if (SalamanderVersion < LAST_VERSION_OF_SALAMANDER)
#endif                           // DEMOPLUG_COMPATIBLE_WITH_500
    {                            // reject older versions
        // wide: DEMOPLUG_COMPATIBLE_WITH_500 is unconditionally defined
        // (precomp.h:39), so only this branch's literal is ever live for this build - the
        // #else branch below is dead code, left untouched (same treatment as diskmap's dead
        // #ifdef OPENSAL_VERSION branch, iteration 213).
        MessageBoxW(salamander->GetParentWindow(),
#ifdef DEMOPLUG_COMPATIBLE_WITH_500
                    L"This plugin requires Open Salamander 5.0 or later.",
#else  // DEMOPLUG_COMPATIBLE_WITH_500
                   REQUIRE_LAST_VERSION_OF_SALAMANDER,
#endif // DEMOPLUG_COMPATIBLE_WITH_500
                    L"DemoPlug", MB_OK | MB_ICONERROR);
        return NULL;
    }

    // the plugin's resources (every language) are in its own DLL
    HLanguage = DLLInstance;

    // obtain the general Salamander interface
    SalamanderGeneral = salamander->GetSalamanderGeneral();
    SalamanderGeneral->GetLowerAndUpperCase(&LowerCase, &UpperCase);
    // obtain the interface providing customized Windows controls used in Salamander
    SalamanderGUI = salamander->GetSalamanderGUI();

    // configure the help file name
    SalamanderGeneral->SetHelpFileName(L"demoplug.chm");

    //  BYTE c = SalamanderGeneral->GetUserDefaultCharset();

    if (!InitViewer())
        return NULL; // error

    if (!InitFS())
    {
        ReleaseViewer();
        return NULL; // error
    }

    InitIconOverlays();

    /*
  // demonstration of an application crash
  int *p = 0;
  *p = 0;       // ACCESS VIOLATION !
*/

#ifndef DEMOPLUG_QUIET
    // display a test notification
    const std::wstring message = SPLFormatStringOwned(
        L"SalamanderPluginEntry called, Salamander version %d", salamander->GetVersion());
    TRACE_IW(message.c_str()); // into TRACE SERVER
    SalamanderGeneral->SalMessageBox(salamander->GetParentWindow(), message.c_str(), LangStr(IDS_PLUGINNAME).c_str(),
                                     MB_OK | MB_ICONINFORMATION); // into a window
#endif                                                            // DEMOPLUG_QUIET

    // provide basic information about the plugin
    salamander->SetBasicPluginData(LangStr(IDS_PLUGINNAME).c_str(),
                                   FUNCTION_PANELARCHIVERVIEW | FUNCTION_PANELARCHIVEREDIT |
                                       FUNCTION_CUSTOMARCHIVERPACK | FUNCTION_CUSTOMARCHIVERUNPACK |
                                       FUNCTION_CONFIGURATION | FUNCTION_LOADSAVECONFIGURATION |
                                       FUNCTION_VIEWER |
#ifdef ENABLE_DYNAMICMENUEXT
                                       FUNCTION_DYNAMICMENUEXT |
#endif // ENABLE_DYNAMICMENUEXT
                                       FUNCTION_FILESYSTEM,
                                   DEMOPLUG_WIDEN(VERSINFO_VERSION_NO_PLATFORM), DEMOPLUG_WIDEN(VERSINFO_COPYRIGHT), LangStr(IDS_PLUGIN_DESCRIPTION).c_str(),
                                   PluginNameShort, L"dop;dop2", L"dfs");

    // request notifications about master password creation, changes, and removal
    SalamanderGeneral->SetPluginUsesPasswordManager();

    // set the plugin home page URL
    salamander->SetPluginHomePageURL(LangStr(IDS_PLUGIN_HOME).c_str());

    // obtain our FS name (it might not stay "dfs" because Salamander can adjust it)
    AssignedFSName = SPLGetPluginFSNameOwned(SalamanderGeneral, 0);
    AssignedFSNameLen = (int)AssignedFSName.length();

    // test adding multiple filesystem names
    std::wstring demoFSAssignedFSName; // should live in a global variable (so it can be used throughout the plugin)
    int demoFSFSNameIndex; // should live in a global variable (so it can be used throughout the plugin)
    if (salamander->AddFSName(L"demofs", &demoFSFSNameIndex))
    {
        demoFSAssignedFSName = SPLGetPluginFSNameOwned(
            SalamanderGeneral, demoFSFSNameIndex);
    }
    std::wstring demoAssignedFSName; // should live in a global variable (so it can be used throughout the plugin)
    int demoFSNameIndex; // should live in a global variable (so it can be used throughout the plugin)
    if (salamander->AddFSName(L"demo", &demoFSNameIndex))
    {
        demoAssignedFSName = SPLGetPluginFSNameOwned(SalamanderGeneral,
                                                      demoFSNameIndex);
    }

    // test module enumeration
    /*
  int index = 0;
  std::wstring module;
  std::wstring version;
  while (SalamanderGeneral->EnumInstalledModules(&index, module, version))
  {
    TRACE_I("Module " << module << ", version " << version);
  }
*/
    // test CallLoadOrSaveConfiguration
    //  SalamanderGeneral->CallLoadOrSaveConfiguration(TRUE, TestLoadOrSaveConfiguration, (void *)0x1234);

    // test CopyTextToClipboard
    //  BOOL success = SalamanderGeneral->CopyTextToClipboard(L"test", -1,
    //                                                        TRUE, salamander->GetParentWindow());

    // test CopyTextToClipboardW
    //  BOOL success = SalamanderGeneral->CopyTextToClipboard(L"test", -1,
    //                                                         TRUE, salamander->GetParentWindow());

    // test SetPluginBugReportInfo
    //  SalamanderGeneral->SetPluginBugReportInfo(LangStr(IDS_PLUGIN_BUGREP).c_str(), LangStr(IDS_PLUGIN_EMAIL).c_str());
    /*
  int gcp_type;
  BOOL gcp_val;
  char gcp_val2[300];
  BOOL gcp_ret = SalamanderGeneral->GetConfigParameter(SALCFG_SELOPINCLUDEDIRS, &gcp_val,
                                                       sizeof(gcp_val), &gcp_type);
  gcp_ret = SalamanderGeneral->GetConfigParameter(SALCFG_INFOLINECONTENT, &gcp_val,
                                                  sizeof(gcp_val), &gcp_type);
  gcp_ret = SalamanderGeneral->GetConfigParameter(SALCFG_INFOLINECONTENT, gcp_val2, 300, &gcp_type);
  int gcp_val3;
  gcp_ret = SalamanderGeneral->GetConfigParameter(SALCFG_USERECYCLEBIN, &gcp_val3, sizeof(gcp_val3), &gcp_type);
  gcp_ret = SalamanderGeneral->GetConfigParameter(SALCFG_COMPDIRSUSETIMERES, &gcp_val,
                                                  sizeof(gcp_val), &gcp_type);
  gcp_ret = SalamanderGeneral->GetConfigParameter(SALCFG_COMPDIRTIMERES, &gcp_val3, sizeof(gcp_val3), NULL);
  LOGFONT lf;
  gcp_ret = SalamanderGeneral->GetConfigParameter(SALCFG_VIEWERFONT, &lf, sizeof(lf), &gcp_type);
*/
    /*
  BOOL fsItemVisible = SalamanderGeneral->GetChangeDriveMenuItemVisibility();
  if (salamander->GetLoadInformation() & LOADINFO_INSTALL) // probably better to check according to the plugin configuration version
    SalamanderGeneral->SetChangeDriveMenuItemVisibility(FALSE);
*/

    // configure the plugin to load with Salamander startup so we can clean up regularly
    // the temporary directory left by previous DemoPlug instances
    SalamanderGeneral->SetFlagLoadOnSalamanderStart(TRUE);

    // if the plugin was loaded because of the "load on start" flag, verify whether
    // this Salamander process is the first instance and trigger the temp-directory cleanup if so
    if (salamander->GetLoadInformation() & LOADINFO_LOADONSTART)
    {
        if (SalamanderGeneral->IsFirstInstance3OrLater())
            SalamanderGeneral->PostMenuExtCommand(MENUCMD_CHECKDEMOPLUGTMPDIR, TRUE); // delivered when Salamander becomes idle (otherwise it could not be triggered from the entry point)
        SalamanderGeneral->PostUnloadThisPlugin();                                    // after all commands are processed the plugin unloads (keeping it loaded would be pointless)
    }

    return &PluginInterface;
}

//
// ****************************************************************************
// CPluginInterface
//

void WINAPI
CPluginInterface::About(HWND parent)
{
    OnAbout(parent);
}

BOOL WINAPI
CPluginInterface::Release(HWND parent, BOOL force)
{
    CALL_STACK_MESSAGE2("CPluginInterface::Release(, %d)", force);
    BOOL ret = ViewerWindowQueue.Empty();
    if (!ret && (force || SalamanderGeneral->SalMessageBox(parent, LangStr(IDS_VIEWER_OPENWNDS).c_str(),
                                                           LangStr(IDS_PLUGINNAME).c_str(),
                                                           MB_YESNO | MB_ICONQUESTION) == IDYES))
    {
        ret = ViewerWindowQueue.CloseAllWindows(force) || force;
    }
    if (ret)
    {
        if (!sally::demo_actions::Threads().WaitForExit(force ? 250 : 2000, true))
        {
            if (force)
            {
                sally::demo_actions::Calls().Release(true);
                sally::plugin_actions::ViewerThreadLifetime::RetainModuleUntilExit();
            }
            return FALSE;
        }
        if (!sally::demo_actions::Calls().Release(force != FALSE)) return FALSE;
        else
        {
            // test CallLoadOrSaveConfiguration
            //SalamanderGeneral->CallLoadOrSaveConfiguration(FALSE, TestLoadOrSaveConfiguration, (void *)0x1234);

            ReleaseViewer();
            ReleaseFS();

            // remove all filesystem file copies from the disk cache (theoretically redundant, each FS should clean its copies)
            std::wstring uniqueFileName = AssignedFSName + L":";
            // disk names are case-insensitive while the disk cache is case-sensitive, converting
            // to lowercase makes the disk cache behave as case-insensitive as well
            std::transform(uniqueFileName.begin(), uniqueFileName.end(), uniqueFileName.begin(), towlower);
            SalamanderGeneral->RemoveFilesFromCache(uniqueFileName.c_str());
        }
    }
    if (ret && InterfaceForFS.GetActiveFSCount() != 0)
    {
        TRACE_E("Some FS interfaces were not closed (count=" << InterfaceForFS.GetActiveFSCount() << ")");
    }
    return ret;
}

void WINAPI
CPluginInterface::LoadConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::demo_actions::Calls());
    if (!admission) return;
    CALL_STACK_MESSAGE1("CPluginInterface::LoadConfiguration(, ,)");

    auto loaded = sally::demo_actions::Configuration().Read();
    auto& values = loaded.Values;
    if (regKey != NULL) // load from the registry
    {
        if (!registry->GetValue(regKey, CONFIG_VERSION, REG_DWORD, &ConfigVersion, sizeof(DWORD)))
            ConfigVersion = 1; // configuration version stored in the registry (used previously, just without a version number)

        HKEY actKey;
        if (registry->OpenKey(regKey, CONFIG_KEY, actKey))
        {
            SPLRegistryGetStringOwned(registry, actKey, CONFIG_STR, values.Text);
            registry->CloseKey(actKey);
        }

        registry->GetValue(regKey, CONFIG_NUMBER, REG_DWORD, &values.Number, sizeof(DWORD));

        registry->GetValue(regKey, CONFIG_SAVEPOS, REG_DWORD, &values.SavePosition, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_WNDPLACEMENT, REG_BINARY, &values.Placement, sizeof(WINDOWPLACEMENT));

        registry->GetValue(regKey, CONFIG_SIZE2FIXEDWIDTH, REG_DWORD, &Size2FixedWidth, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_SIZE2WIDTH, REG_DWORD, &Size2Width, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_CREATEDFIXEDWIDTH, REG_DWORD, &CreatedFixedWidth, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_CREATEDWIDTH, REG_DWORD, &CreatedWidth, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_MODIFIEDFIXEDWIDTH, REG_DWORD, &ModifiedFixedWidth, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_MODIFIEDWIDTH, REG_DWORD, &ModifiedWidth, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_ACCESSEDFIXEDWIDTH, REG_DWORD, &AccessedFixedWidth, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_ACCESSEDWIDTH, REG_DWORD, &AccessedWidth, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_DFSTYPEFIXEDWIDTH, REG_DWORD, &DFSTypeFixedWidth, sizeof(DWORD));
        registry->GetValue(regKey, CONFIG_DFSTYPEWIDTH, REG_DWORD, &DFSTypeWidth, sizeof(DWORD));
        sally::demo_actions::Configuration().Replace(loaded);
    }
}

void WINAPI
CPluginInterface::SaveConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::demo_actions::Calls());
    if (!admission) return;
    CALL_STACK_MESSAGE1("CPluginInterface::SaveConfiguration(, ,)");

    const auto values = sally::demo_actions::Configuration().Read().Values;
    DWORD v = CURRENT_CONFIG_VERSION;
    registry->SetValue(regKey, CONFIG_VERSION, REG_DWORD, &v, sizeof(DWORD));

    HKEY actKey;
    if (registry->CreateKey(regKey, CONFIG_KEY, actKey))
    {
        SPLRegistrySetString(registry, actKey, CONFIG_STR, values.Text);
        registry->CloseKey(actKey);
    }

    registry->SetValue(regKey, CONFIG_NUMBER, REG_DWORD, &values.Number, sizeof(DWORD));

    registry->SetValue(regKey, CONFIG_SAVEPOS, REG_DWORD, &values.SavePosition, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_WNDPLACEMENT, REG_BINARY, &values.Placement, sizeof(WINDOWPLACEMENT));
    registry->SetValue(regKey, CONFIG_SIZE2FIXEDWIDTH, REG_DWORD, &Size2FixedWidth, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_SIZE2WIDTH, REG_DWORD, &Size2Width, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_CREATEDFIXEDWIDTH, REG_DWORD, &CreatedFixedWidth, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_CREATEDWIDTH, REG_DWORD, &CreatedWidth, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_MODIFIEDFIXEDWIDTH, REG_DWORD, &ModifiedFixedWidth, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_MODIFIEDWIDTH, REG_DWORD, &ModifiedWidth, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_ACCESSEDFIXEDWIDTH, REG_DWORD, &AccessedFixedWidth, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_ACCESSEDWIDTH, REG_DWORD, &AccessedWidth, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_DFSTYPEFIXEDWIDTH, REG_DWORD, &DFSTypeFixedWidth, sizeof(DWORD));
    registry->SetValue(regKey, CONFIG_DFSTYPEWIDTH, REG_DWORD, &DFSTypeWidth, sizeof(DWORD));
}

void WINAPI
CPluginInterface::Configuration(HWND parent)
{
    CALL_STACK_MESSAGE1("CPluginInterface::Configuration()");
    OnConfiguration(parent);
}

void WINAPI
CPluginInterface::Connect(HWND parent, CSalamanderConnectAbstract* salamander)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::demo_actions::Calls());
    if (!admission) return;
    CALL_STACK_MESSAGE1("CPluginInterface::Connect(,)");

    // basic section:
    // salamander->AddCustomPacker("DemoPlug (Plugin)", "dop", FALSE);      // first version: 'update==FALSE' (there is no upgrade involved)
    // salamander->AddCustomUnpacker("DemoPlug (Plugin)", "*.dop", FALSE);  // first version: 'update==FALSE' (there is no upgrade involved)
    salamander->AddCustomPacker(L"DemoPlug (Plugin)", L"dop", ConfigVersion < 4);            // in version 4 we changed the extension to "dop", hence 'update==ConfigVersion < 4' (older versions must update the extension to "dop")
    salamander->AddCustomUnpacker(L"DemoPlug (Plugin)", L"*.dop;*.dop2", ConfigVersion < 4); // in version 4 we changed the extensions to *.dop and *.dop2, hence 'update==ConfigVersion < 4' (older versions must update the extensions to "*.dop;*.dop2")
    salamander->AddPanelArchiver(L"dop;dop2", TRUE, FALSE);
    salamander->AddViewer(L"*.dop;*.dop2", FALSE);

#if !defined(ENABLE_DYNAMICMENUEXT)
    salamander->AddMenuItem(0, L"E&nter Disk Path", SALHOTKEY('Z', HOTKEYF_CONTROL | HOTKEYF_SHIFT), MENUCMD_ENTERDISKPATH, FALSE, MENU_EVENT_TRUE, MENU_EVENT_DISK, MENU_SKILLLEVEL_ALL);
    salamander->AddMenuItem(-1, NULL, 0, 0, FALSE, 0, 0, MENU_SKILLLEVEL_ALL); // separator
    salamander->AddMenuItem(-1, L"&Disconnect", 0, MENUCMD_DISCONNECT_ACTIVE, FALSE, MENU_EVENT_TRUE, MENU_EVENT_THIS_PLUGIN_FS, MENU_SKILLLEVEL_ALL);
    salamander->AddMenuItem(-1, NULL, 0, 0, FALSE, 0, 0, MENU_SKILLLEVEL_ALL); // separator
    salamander->AddMenuItem(-1, L"&Always", 0, MENUCMD_ALWAYS, FALSE, MENU_EVENT_TRUE, MENU_EVENT_TRUE, MENU_SKILLLEVEL_ALL);
    salamander->AddMenuItem(-1, L"D&irectory", 0, MENUCMD_DIR, FALSE, MENU_EVENT_TRUE, MENU_EVENT_DIR_FOCUSED, MENU_SKILLLEVEL_ALL);
    salamander->AddMenuItem(-1, L"A&rchive File", 0, MENUCMD_ARCFILE, FALSE, MENU_EVENT_TRUE, MENU_EVENT_ARCHIVE_FOCUSED, MENU_SKILLLEVEL_ALL);
    salamander->AddMenuItem(-1, NULL, 0, 0, FALSE, 0, 0, MENU_SKILLLEVEL_ALL); // separator
    salamander->AddMenuItem(-1, L"&File on Disk", 0, MENUCMD_FILEONDISK, FALSE,
                            MENU_EVENT_TRUE, MENU_EVENT_DISK | MENU_EVENT_FILE_FOCUSED, MENU_SKILLLEVEL_ALL);
    salamander->AddMenuItem(-1, L"Ar&chive File on Disk", 0, MENUCMD_ARCFILEONDISK, FALSE, MENU_EVENT_TRUE,
                            MENU_EVENT_DISK | MENU_EVENT_ARCHIVE_FOCUSED, MENU_SKILLLEVEL_ALL);
    salamander->AddMenuItem(-1, NULL, 0, 0, FALSE, 0, 0, MENU_SKILLLEVEL_ALL); // separator
    salamander->AddMenuItem(-1, L"*.D&OP File(s)", 0, MENUCMD_DOPFILES, TRUE, 0, 0, MENU_SKILLLEVEL_ALL);
    salamander->AddMenuItem(-1, L"Fil&e(s) and/or Directory(ies) in Archive", 0, MENUCMD_FILESDIRSINARC, FALSE,
                            MENU_EVENT_FILE_FOCUSED | MENU_EVENT_DIR_FOCUSED |
                                MENU_EVENT_FILES_SELECTED | MENU_EVENT_DIRS_SELECTED,
                            MENU_EVENT_THIS_PLUGIN_ARCH, MENU_SKILLLEVEL_ALL);
    salamander->AddMenuItem(-1, NULL, 0, 0, FALSE, 0, 0, MENU_SKILLLEVEL_ALL); // separator
    salamander->AddSubmenuStart(-1, L"Skill Level Demo", 0, FALSE, MENU_EVENT_TRUE, MENU_EVENT_TRUE,
                                MENU_SKILLLEVEL_BEGINNER | MENU_SKILLLEVEL_INTERMEDIATE | MENU_SKILLLEVEL_ADVANCED);
    salamander->AddMenuItem(-1, L"For Beginning, Intermediate, and Advanced Users", 0, MENUCMD_ALLUSERS, FALSE, MENU_EVENT_TRUE, MENU_EVENT_TRUE,
                            MENU_SKILLLEVEL_BEGINNER | MENU_SKILLLEVEL_INTERMEDIATE | MENU_SKILLLEVEL_ADVANCED);
    salamander->AddSubmenuStart(0, L"Intermediate and Advanced", 0, FALSE, MENU_EVENT_TRUE, MENU_EVENT_TRUE,
                                MENU_SKILLLEVEL_INTERMEDIATE | MENU_SKILLLEVEL_ADVANCED);
    salamander->AddMenuItem(-1, L"For Intermediate and Advanced Users", 0, MENUCMD_INTADVUSERS, FALSE, MENU_EVENT_TRUE, MENU_EVENT_TRUE,
                            MENU_SKILLLEVEL_INTERMEDIATE | MENU_SKILLLEVEL_ADVANCED);
    salamander->AddMenuItem(0, L"For Advanced Users", 0, MENUCMD_ADVUSERS, FALSE, MENU_EVENT_TRUE, MENU_EVENT_TRUE,
                            MENU_SKILLLEVEL_ADVANCED);
    salamander->AddSubmenuEnd();
    salamander->AddSubmenuEnd();
    salamander->AddMenuItem(-1, NULL, 0, 0, FALSE, 0, 0, MENU_SKILLLEVEL_ALL); // separator
    salamander->AddMenuItem(-1, L"&Controls provided by Open Salamander...", 0, MENUCMD_SHOWCONTROLS, FALSE, MENU_EVENT_TRUE, MENU_EVENT_TRUE,
                            MENU_SKILLLEVEL_BEGINNER | MENU_SKILLLEVEL_INTERMEDIATE | MENU_SKILLLEVEL_ADVANCED);
    salamander->AddMenuItem(-1, NULL, 0, MENUCMD_SEP, TRUE, 0, 0, MENU_SKILLLEVEL_ADVANCED); // separator
    salamander->AddMenuItem(-1, L"Press Shift key when opening menu to hide this item", 0, MENUCMD_HIDDENITEM, TRUE, 0, 0, MENU_SKILLLEVEL_ADVANCED);
#endif // !defined(ENABLE_DYNAMICMENUEXT)

    CGUIIconListAbstract* iconList = SalamanderGUI->CreateIconList();
    iconList->Create(16, 16, 1);
    HICON hIcon = (HICON)LoadImage(DLLInstance, MAKEINTRESOURCE(IDI_FS), IMAGE_ICON, 16, 16, SalamanderGeneral->GetIconLRFlags());
    iconList->ReplaceIcon(0, hIcon);
    DestroyIcon(hIcon);
    salamander->SetIconListForGUI(iconList); // Salamander handles destroying the icon list

    salamander->SetChangeDriveMenuItem(L"\tDemoPlug FS", 0);
    salamander->SetPluginIcon(0);
    salamander->SetPluginMenuAndToolbarIcon(0);

    salamander->SetThumbnailLoader(L"*.bmp"); // we provide thumbnails for .BMP files

    // section for upgrades:
    /*
  if (ConfigVersion < 3)   // version 3: added the "dmp2" extension (no longer relevant in version 4, so it stays commented)
  {
    salamander->AddPanelArchiver("dmp2", TRUE, TRUE);
    salamander->AddViewer("*.dmp2", TRUE);
  }
*/
    if (ConfigVersion < 4) // version 4: changed the extensions from "dmp/dmp2" to "dop/dop2"
    {
        // add new extensions
        salamander->AddPanelArchiver(L"dop;dop2", TRUE, TRUE);
        salamander->AddViewer(L"*.dop;*.dop2", TRUE);
        // remove the old extensions
        salamander->ForceRemovePanelArchiver(L"dmp");
        salamander->ForceRemovePanelArchiver(L"dmp2");
        salamander->ForceRemoveViewer(L"*.dmp");
        salamander->ForceRemoveViewer(L"*.dmp2");
    }
}

void WINAPI
CPluginInterface::ReleasePluginDataInterface(CPluginDataInterfaceAbstract* pluginData)
{
    if (pluginData != &ArcPluginDataInterface) // release an allocated FS data object if necessary
    {
        delete ((CPluginFSDataInterface*)pluginData);
    }
}

void WINAPI
CPluginInterface::ClearHistory(HWND parent)
{
    ViewerWindowQueue.BroadcastMessage(WM_USER_CLEARHISTORY, 0, 0);
    /*
  int i;
  for (i = 0; i < FIND_HISTORY_SIZE; i++)
  {
    if (FindHistory[i] != NULL)
    {
      free(FindHistory[i]);
      FindHistory[i] = NULL;
    }
  }
  */
}

void WINAPI
CPluginInterface::PasswordManagerEvent(HWND parent, int event)
{
    TRACE_I("PasswordManagerEvent(): event=" << event);
}

CPluginInterfaceForArchiverAbstract* WINAPI
CPluginInterface::GetInterfaceForArchiver()
{
    return &InterfaceForArchiver;
}

CPluginInterfaceForViewerAbstract* WINAPI
CPluginInterface::GetInterfaceForViewer()
{
    return &InterfaceForViewer;
}

CPluginInterfaceForMenuExtAbstract* WINAPI
CPluginInterface::GetInterfaceForMenuExt()
{
    return &InterfaceForMenuExt;
}

CPluginInterfaceForFSAbstract* WINAPI
CPluginInterface::GetInterfaceForFS()
{
    return &InterfaceForFS;
}

CPluginInterfaceForThumbLoaderAbstract* WINAPI
CPluginInterface::GetInterfaceForThumbLoader()
{
    return &InterfaceForThumbLoader;
}

void WINAPI
CPluginInterface::Event(int event, DWORD param)
{
    switch (event)
    {
    case PLUGINEVENT_COLORSCHANGED:
    {
        InitIconOverlays();

        // DFSImageList must be non-null, otherwise the entry point would report an error
        COLORREF bkColor = SalamanderGeneral->GetCurrentColor(SALCOL_ITEM_BK_NORMAL);
        if (ImageList_GetBkColor(DFSImageList) != bkColor)
            ImageList_SetBkColor(DFSImageList, bkColor);
        break;
    }

    case PLUGINEVENT_SETTINGCHANGE:
    {
        ViewerWindowQueue.BroadcastMessage(WM_USER_SETTINGCHANGE, 0, 0);
        break;
    }
    }
}
