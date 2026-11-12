// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "SallyUrls.h"

#include "webviewer.h"
#include "webviewer.rh"
#include "webviewer.rh2"
#include "lang\lang.rh"
#include "dbg.h"

#include "markdown.h"
#include "webviewer_text.h"

#include <shlobj.h>
#include <stdarg.h>
#include <atomic>

#if defined(_M_IX86)
#pragma comment(linker, "/EXPORT:SallyPluginConnectActionsV1=_SallyPluginConnectActionsV1@16")
#endif
extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(
    const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}

// plugin interface object, its methods are called from Salamander
CPluginInterface PluginInterface;
// CPluginInterface portion for the viewer
CPluginInterfaceForViewer InterfaceForViewer;

const wchar_t* WINDOW_CLASSNAME = L"Web Viewer Class";
ATOM AtomObject = 0;                                               // window "property" with a pointer to the object
CViewerWindowQueue CViewerMainWindow::ViewerWindowQueue;           // list of all viewer windows
sally::plugin_actions::ViewerThreadLifetime CViewerMainWindow::ThreadQueue;  // list of all window threads

HINSTANCE DLLInstance = NULL; // handle to the SPL module - language-independent resources
HINSTANCE HLanguage = NULL;   // handle to the module with language-dependent resources (this DLL)

int ConfigVersion = 0;           // 0 - default, 1 - SS 1.6 beta 3, 2 - SS 1.6 beta 4, 3 - SS 2.5 beta 1, 4 - AS 3.1 beta 1, 5 - Sally (PNG/SVG), 6 - PNG back to PictView
#define CURRENT_CONFIG_VERSION 6 // Sally: PNG belongs to PictView again
const wchar_t* CONFIG_VERSION = L"Version";
static std::atomic<unsigned> SvgBackgroundPreference{0};
static constexpr UINT CM_SVG_CHECKERBOARD = 40001;
static constexpr UINT CM_SVG_LIGHT = 40002;
static constexpr UINT CM_SVG_DARK = 40003;

// Salamander general interface - valid from startup until the plugin shuts down
CSalamanderGeneralAbstract* SalamanderGeneral = NULL;

// variable definition for "dbg.h"
CSalamanderDebugAbstract* SalamanderDebug = NULL;

// variable definition for "spl_com.h"
int SalamanderVersion = 0;

//
// ****************************************************************************
// DllMain
//

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    if (fdwReason == DLL_PROCESS_ATTACH)
        DLLInstance = hinstDLL;
    return TRUE; // DLL can be loaded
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
    // configure SalamanderDebug for "dbg.h"
    SalamanderDebug = salamander->GetSalamanderDebug();
    // configure SalamanderVersion for "spl_com.h"
    SalamanderVersion = salamander->GetVersion();

    CALL_STACK_MESSAGE1("SalamanderPluginEntry()");

    // this plugin is built for the current Salamander version and newer - perform a check
    if (SalamanderVersion < LAST_VERSION_OF_SALAMANDER)
    { // reject older versions
        // wide: same call-site-local widen shape used throughout this backlog
        // (205-226).
#define WEBVIEWER_WIDEN2(x) L##x
#define WEBVIEWER_WIDEN(x) WEBVIEWER_WIDEN2(x)
        MessageBoxW(salamander->GetParentWindow(),
                    WEBVIEWER_WIDEN(REQUIRE_LAST_VERSION_OF_SALAMANDER),
                    L"Web Viewer" /* neprekladat! */, MB_OK | MB_ICONERROR);
#undef WEBVIEWER_WIDEN
#undef WEBVIEWER_WIDEN2
        return NULL;
    }

    // the plugin's resources (every language) are in its own DLL
    HLanguage = DLLInstance;

    // obtain the general Salamander interface
    SalamanderGeneral = salamander->GetSalamanderGeneral();

    if (!InitViewer())
        return NULL; // error

    // configure the basic plugin information
    salamander->SetBasicPluginData(SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_PLUGINNAME).c_str(),
                                   FUNCTION_LOADSAVECONFIGURATION | FUNCTION_VIEWER,
                                   _CRT_WIDE(VERSINFO_VERSION_NO_PLATFORM),
                                   _CRT_WIDE(VERSINFO_COPYRIGHT),
                                   SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_PLUGIN_DESCRIPTION).c_str(),
                                   L"WEBVIEWER");

    salamander->SetPluginHomePageURL(Sally::Urls::Website);

    return &PluginInterface;
}

//
// ****************************************************************************
// CPluginInterface
//

void CPluginInterface::About(HWND parent)
{
    const std::wstring text = SPLFormatStringOwned(
        L"%ls %ls\n\n%ls\n\n%ls",
        SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_PLUGINNAME).c_str(),
        _CRT_WIDE(VERSINFO_VERSION), _CRT_WIDE(VERSINFO_COPYRIGHT),
        SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_PLUGIN_DESCRIPTION).c_str());
    SalamanderGeneral->SalMessageBox(parent, text.c_str(),
                                     SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_ABOUT).c_str(),
                                     MB_OK | MB_ICONINFORMATION);
}

BOOL CPluginInterface::Release(HWND parent, BOOL force)
{
    CALL_STACK_MESSAGE2("CPluginInterface::Release(, %d)", force);
    BOOL ret = CViewerMainWindow::ViewerWindowQueue.Empty();
    if (!ret)
    {
        ret = CViewerMainWindow::ViewerWindowQueue.CloseAllWindows(force) || force;
    }
    if (ret)
    {
        // Refuse a timeout even on forced release. Each worker also owns a
        // module reference through its final COM/C++ destructors and OS exit.
        if (!CViewerMainWindow::ThreadQueue.WaitForExit(force ? 200 : 1000))
            ret = FALSE;
        else
            ReleaseViewer();
    }
    return ret;
}

void CPluginInterface::LoadConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry)
{
    CALL_STACK_MESSAGE1("CPluginInterface::LoadConfiguration(, ,)");
    DWORD background = 0;
    if (regKey != NULL)
        registry->GetValue(regKey, L"SvgBackground", REG_DWORD, &background, sizeof(background));
    SvgBackgroundPreference.store(static_cast<unsigned>(ValidateSvgBackground(background)));
    if (regKey != NULL) // load from the registry
    {
        if (!registry->GetValue(regKey, CONFIG_VERSION, REG_DWORD, &ConfigVersion, sizeof(DWORD)))
        {
            ConfigVersion = CURRENT_CONFIG_VERSION;
        }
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
    DWORD background = SvgBackgroundPreference.load();
    registry->SetValue(regKey, L"SvgBackground", REG_DWORD, &background, sizeof(background));
}

const wchar_t* MARKDOWN_EXTENSIONS = L"*.md;*.mdown;*.markdown";
const wchar_t* IMAGE_EXTENSIONS = L"*.svg"; // PNG is PictView's (WIC); SVG has no WIC decoder

void CPluginInterface::Connect(HWND parent, CSalamanderConnectAbstract* salamander)
{
    CALL_STACK_MESSAGE1("CPluginInterface::Connect(,)");

    std::wstring extensions = L"*.htm;*.html;*.xml;*.mht;";
    extensions += MARKDOWN_EXTENSIONS;
    extensions += L';';
    extensions += IMAGE_EXTENSIONS;
    salamander->AddViewer(extensions.c_str(), FALSE);

    if (ConfigVersion < 2) // before SS 1.6 beta 4
    {
        salamander->AddViewer(L"*.xml", TRUE);
        salamander->ForceRemoveViewer(L"*.jpg");
        salamander->ForceRemoveViewer(L"*.gif");
    }

    if (ConfigVersion < 3) // before SS 2.5 beta 1
    {
        salamander->AddViewer(L"*.mht", TRUE);
    }

    if (ConfigVersion < 4) // before AD 3.1 beta 1
    {
        salamander->AddViewer(MARKDOWN_EXTENSIONS, TRUE);
    }

    if (ConfigVersion < 5) // Sally: add SVG viewer support
    {
        salamander->AddViewer(IMAGE_EXTENSIONS, TRUE);
    }

    if (ConfigVersion < 6) // Sally: PNG was viewed here only while PictView could not load
    {
        salamander->ForceRemoveViewer(L"*.png");
    }
}

CPluginInterfaceForViewerAbstract*
CPluginInterface::GetInterfaceForViewer()
{
    return &InterfaceForViewer;
}

//***********************************************************************************
//
// CWebView2Host
//

// Get the user data folder for WebView2 cache
static std::wstring GetWebView2UserDataFolder()
{
    wchar_t* appDataPath = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &appDataPath)))
    {
        std::wstring path(appDataPath);
        CoTaskMemFree(appDataPath);
        path += L"\\Salamander\\WebView2";
        return path;
    }
    return L"";
}

// ---------------------------------------------------------------------------------------
// DPI diagnostics for the "markdown renders at half size" report.
//
// Sally is SYSTEM-DPI aware (src/manifest.xml: <dpiAware>true</dpiAware>) and explicitly does
// not support per-monitor DPI, while the WebView2 runtime IS per-monitor aware and paints in
// physical pixels. If the monitor's scale differs from the system DPI captured at logon, the
// bounds we hand to put_Bounds and the scale WebView2 renders at disagree, and the page ends
// up covering the wrong fraction of the window (measured: exactly half at a 2x mismatch).
//
// This records the numbers so a recurrence explains itself instead of costing another round of
// screenshots. Written to %TEMP%\sally-webviewer-dpi.log.
// Debug builds only.
//
// This was unconditional: every viewer open and every resize appended to a log file in %TEMP%,
// on every user machine, forever. It exists to diagnose the half-size rendering caused by the
// system-DPI vs per-monitor-DPI mismatch, which is a development concern - a shipped build
// should not be quietly writing diagnostics to disk.
//
// Emptying the function body is NOT enough: the format strings are call ARGUMENTS, so they
// are still emitted into .rdata and shipped. Measured in the Release DLL - "DPI FIX APPLIED",
// "resize IGNORED" and the rest were all present with the body already compiled out. So the
// call sites themselves have to disappear, which needs a macro, not an empty function.
#ifdef _DEBUG
static void WebViewerDiagLogImpl(const char* fmt, ...)
{
    const DWORD required = GetTempPathW(0, NULL);
    if (required == 0)
        return;
    std::vector<wchar_t> storage(required, L'\0');
    const DWORD length = GetTempPathW(required, storage.data());
    if (length == 0 || length >= required)
        return;
    std::wstring path(storage.data(), length);
    SPLSalPathAppendOwned(path, L"sally-webviewer-dpi.log");
    FILE* f = NULL;
    if (_wfopen_s(&f, path.c_str(), L"a") != 0 || f == NULL)
        return;
    SYSTEMTIME st;
    GetLocalTime(&st);
    fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d  ", st.wYear, st.wMonth, st.wDay,
            st.wHour, st.wMinute, st.wSecond);
    va_list args;
    va_start(args, fmt);
    vfprintf(f, fmt, args);
    va_end(args);
    fputc(10, f); // newline
    fclose(f);
}
#define WebViewerDiagLog(...) WebViewerDiagLogImpl(__VA_ARGS__)
#else
// Release: the whole call vanishes, arguments and literals included.
#define WebViewerDiagLog(...) ((void)0)
#endif // _DEBUG

// Opt-in candidate fix: pin the controller's rasterization scale to the host's DPI so both
// sides use the same coordinate space. Enabled with SALLY_WEBVIEWER_DPI_FIX=1 so it can be
// tested against the unfixed behaviour on the machine that reproduces the bug, rather than
// shipped on a hypothesis.
static BOOL WebViewerDpiFixEnabled()
{
    DWORD capacity = GetEnvironmentVariableW(L"SALLY_WEBVIEWER_DPI_FIX", nullptr, 0);
    while (capacity != 0)
    {
        std::wstring value(capacity, L'\0');
        const DWORD length = GetEnvironmentVariableW(L"SALLY_WEBVIEWER_DPI_FIX",
                                                     value.data(), capacity);
        if (length == 0)
            return FALSE;
        if (length < capacity)
            return value[0] == L'1';
        capacity = length + 1;
    }
    return FALSE;
}

bool CWebView2Host::Create(HWND hwndParent)
{
    CALL_STACK_MESSAGE1("CWebView2Host::Create()");
    m_hwndParent = hwndParent;

    // WebView2 requires COM initialized on this thread (STA)
    const HRESULT oleResult = OleInitialize(NULL);
    if (FAILED(oleResult))
    {
        TRACE_E("OleInitialize failed");
        return ShowInitializationFailure(L"COM initialization", oleResult);
    }
    m_oleInitialized = true;

    std::wstring userDataFolder = GetWebView2UserDataFolder();
    BOOL ready = FALSE;
    HRESULT initResult = S_OK;
    const wchar_t* initStage = L"WebView2 environment";

    HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(
        nullptr, // browserExecutableFolder (use installed Edge)
        userDataFolder.empty() ? nullptr : userDataFolder.c_str(),
        nullptr, // options
        Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>(
            [this, &ready, &initResult, &initStage](HRESULT result, ICoreWebView2Environment* env) -> HRESULT
            {
                if (FAILED(result) || env == nullptr)
                {
                    TRACE_E("CreateCoreWebView2Environment failed");
                    initResult = FAILED(result) ? result : E_POINTER;
                    ready = TRUE;
                    return result;
                }

                m_environment = env;

                initStage = L"WebView2 controller";
                const HRESULT controllerResult = env->CreateCoreWebView2Controller(
                    m_hwndParent,
                    Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(
                        [this, &ready, &initResult](HRESULT result, ICoreWebView2Controller* controller) -> HRESULT
                        {
                            if (FAILED(result) || controller == nullptr)
                            {
                                TRACE_E("CreateCoreWebView2Controller failed");
                                initResult = FAILED(result) ? result : E_POINTER;
                                ready = TRUE;
                                return result;
                            }

                            m_controller = controller;
                            const HRESULT webviewResult = controller->get_CoreWebView2(&m_webview);
                            if (FAILED(webviewResult) || m_webview == nullptr)
                            {
                                initResult = FAILED(webviewResult) ? webviewResult : E_POINTER;
                                ready = TRUE;
                                return S_OK;
                            }

                            // Make the controller visible
                            m_controller->put_IsVisible(TRUE);

                            // Fit the WebView to the parent window
                            RECT bounds;
                            GetClientRect(m_hwndParent, &bounds);
                            m_controller->put_Bounds(bounds);

                            // --- DPI diagnostics + opt-in rasterization-scale fix ---
                            {
                                HDC hScreen = GetDC(NULL);
                                int systemDpi = hScreen != NULL ? GetDeviceCaps(hScreen, LOGPIXELSX) : 0;
                                if (hScreen != NULL)
                                    ReleaseDC(NULL, hScreen);

                                // GetDpiForWindow is Win10 1607+; resolve dynamically so this
                                // still builds and runs on older targets.
                                UINT windowDpi = 0;
                                HMODULE hUser32 = GetModuleHandleW(L"user32.dll");
                                if (hUser32 != NULL)
                                {
                                    typedef UINT(WINAPI * PFNGETDPIFORWINDOW)(HWND);
                                    PFNGETDPIFORWINDOW pGetDpiForWindow =
                                        (PFNGETDPIFORWINDOW)GetProcAddress(hUser32, "GetDpiForWindow");
                                    if (pGetDpiForWindow != NULL)
                                        windowDpi = pGetDpiForWindow(m_hwndParent);
                                }

                                double rasterScale = 0.0;
                                ComPtr<ICoreWebView2Controller3> controller3;
                                if (SUCCEEDED(m_controller->QueryInterface(IID_ICoreWebView2Controller3,
                                                                           &controller3)) &&
                                    controller3 != nullptr)
                                {
                                    controller3->get_RasterizationScale(&rasterScale);

                                    if (WebViewerDpiFixEnabled() && windowDpi != 0)
                                    {
                                        // Make WebView2 use the SAME scale the host lays out in.
                                        const double hostScale = (double)windowDpi / 96.0;
                                        controller3->put_ShouldDetectMonitorScaleChanges(FALSE);
                                        controller3->put_RasterizationScale(hostScale);
                                        WebViewerDiagLog("DPI FIX APPLIED: rasterizationScale %.3f -> %.3f",
                                                         rasterScale, hostScale);
                                        controller3->get_RasterizationScale(&rasterScale);
                                    }
                                }

                                WebViewerDiagLog("viewer open: clientRect=%ldx%ld systemDpi=%d "
                                                 "windowDpi=%u rasterizationScale=%.3f fix=%d",
                                                 bounds.right - bounds.left, bounds.bottom - bounds.top,
                                                 systemDpi, windowDpi, rasterScale,
                                                 WebViewerDpiFixEnabled() ? 1 : 0);
                            }

                            // Configure settings
                            ComPtr<ICoreWebView2Settings> settings;
                            m_webview->get_Settings(&settings);
                            if (settings)
                            {
                                settings->put_AreDefaultContextMenusEnabled(FALSE);
                                settings->put_AreDevToolsEnabled(FALSE);
                                settings->put_IsStatusBarEnabled(FALSE);
                                settings->put_IsZoomControlEnabled(TRUE);
                            }

                            // A file WebView2 cannot display used to leave a blank white page with no
                            // reason given; show what it reported instead.
                            EventRegistrationToken navigationToken = {};
                            m_webview->add_NavigationCompleted(
                                Callback<ICoreWebView2NavigationCompletedEventHandler>(
                                    [this](ICoreWebView2*, ICoreWebView2NavigationCompletedEventArgs* args) -> HRESULT
                                    {
                                        BOOL success = TRUE;
                                        COREWEBVIEW2_WEB_ERROR_STATUS status = COREWEBVIEW2_WEB_ERROR_STATUS_UNKNOWN;
                                        args->get_IsSuccess(&success);
                                        args->get_WebErrorStatus(&status);
                                        if (m_showingError)
                                            m_showingError = false; // the error page itself
                                        else if (!success && status != COREWEBVIEW2_WEB_ERROR_STATUS_OPERATION_CANCELED)
                                            ShowNavigationError(L"WebView2 error " + std::to_wstring((int)status));
                                        else if (success && m_svgFile)
                                            SetSvgBackground(m_svgBackground);
                                        return S_OK;
                                    })
                                    .Get(),
                                &navigationToken);

                            ready = TRUE;
                            return S_OK;
                        })
                        .Get());
                if (FAILED(controllerResult))
                {
                    initResult = controllerResult;
                    ready = TRUE;
                }

                return S_OK;
            })
            .Get());

    if (FAILED(hr))
    {
        TRACE_E("CreateCoreWebView2EnvironmentWithOptions failed");
        return ShowInitializationFailure(L"WebView2 environment", hr);
    }

    // Pump messages until WebView2 initialization completes
    while (!ready)
    {
        DWORD dwResult = MsgWaitForMultipleObjectsEx(0, nullptr, 1000, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
        if (dwResult == WAIT_OBJECT_0)
        {
            MSG msg;
            while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }

    if (FAILED(initResult) || m_webview == nullptr)
        return ShowInitializationFailure(initStage, FAILED(initResult) ? initResult : E_POINTER);

    EventRegistrationToken inputToken{}, startingToken{};
    m_webview->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>(
        [this](ICoreWebView2*, ICoreWebView2NavigationStartingEventArgs*) -> HRESULT
        {
            ++m_documentGeneration; m_composing = false;
            return S_OK;
        }).Get(), &startingToken);
    m_webview->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>(
        [this](ICoreWebView2*, ICoreWebView2WebMessageReceivedEventArgs* args) -> HRESULT
        {
            LPWSTR value = nullptr;
            if (SUCCEEDED(args->TryGetWebMessageAsString(&value)) && value)
            {
                if (!wcscmp(value, L"sally-input:composition:start")) { m_composing = true; ++m_documentGeneration; }
                else if (!wcscmp(value, L"sally-input:composition:end")) { m_composing = false; ++m_documentGeneration; }
            }
            CoTaskMemFree(value);
            return S_OK;
        }).Get(), &inputToken);
    m_webview->AddScriptToExecuteOnDocumentCreated(
        LR"JS((()=>{document.addEventListener('compositionstart',()=>chrome.webview.postMessage('sally-input:composition:start'),true);document.addEventListener('compositionend',()=>chrome.webview.postMessage('sally-input:composition:end'),true);})())JS",
        nullptr);

    // Register accelerator key handler — WebView2 swallows keyboard input,
    // so we must use this event to intercept Escape, Ctrl+R, etc.
    EventRegistrationToken accelToken;
    m_controller->add_AcceleratorKeyPressed(
        Callback<ICoreWebView2AcceleratorKeyPressedEventHandler>(
            [this](ICoreWebView2Controller* sender,
                   ICoreWebView2AcceleratorKeyPressedEventArgs* args) -> HRESULT
            {
                COREWEBVIEW2_KEY_EVENT_KIND kind;
                args->get_KeyEventKind(&kind);
                if (kind != COREWEBVIEW2_KEY_EVENT_KIND_KEY_DOWN &&
                    kind != COREWEBVIEW2_KEY_EVENT_KIND_SYSTEM_KEY_DOWN)
                    return S_OK;

                UINT key;
                args->get_VirtualKey(&key);

                COREWEBVIEW2_PHYSICAL_KEY_STATUS physical{};
                args->get_PhysicalKeyStatus(&physical);
                const LPARAM flags = (physical.IsExtendedKey ? (1ll << 24) : 0) |
                    (physical.WasKeyDown ? (1ll << 30) : 0);
                if (NamedKey && NamedKey(key, flags))
                {
                    args->put_Handled(TRUE);
                    return S_OK;
                }

                if (key == VK_F10 || key == VK_MENU)
                {
                    args->put_Handled(TRUE);
                    PostMessageW(m_hwndParent, WM_SYSCOMMAND, SC_KEYMENU, 0);
                    return S_OK;
                }

                if (key == VK_ESCAPE)
                {
                    args->put_Handled(TRUE);
                    PostMessageW(m_hwndParent, WM_CLOSE, 0, 0);
                    return S_OK;
                }

                if (key == 'R' && (GetKeyState(VK_CONTROL) & 0x8000) != 0 &&
                    !sally::plugin_actions::GetConnection())
                {
                    args->put_Handled(TRUE);
                    // Post a custom message to the parent to trigger refresh
                    // (avoid doing heavy work inside the callback)
                    PostMessageW(m_hwndParent, WM_APP + 1, 0, 0);
                    return S_OK;
                }

                return S_OK;
            })
            .Get(),
        &accelToken);

    return true;
}

static void SafeOleUninitialize()
{
    __try
    {
        OleUninitialize();
    }
    __except (EXCEPTION_EXECUTE_HANDLER)
    {
    }
}

void CWebView2Host::Close()
{
    CALL_STACK_MESSAGE1("CWebView2Host::Close()");
    m_webview = nullptr;
    if (m_controller)
    {
        m_controller->Close();
        m_controller = nullptr;
    }
    m_environment = nullptr;

    // Match the OleInitialize in Create()
    if (m_oleInitialized)
    {
        SafeOleUninitialize();
        m_oleInitialized = false;
    }
    if (m_failureView != nullptr && IsWindow(m_failureView))
        DestroyWindow(m_failureView);
    m_failureView = nullptr;
}

bool CWebView2Host::ShowInitializationFailure(const wchar_t* stage, HRESULT result)
{
    wchar_t code[16];
    swprintf_s(code, L"0x%08lX", static_cast<unsigned long>(result));
    m_initializationFailure = std::wstring(stage) + L": " + code;
    if (m_controller != nullptr)
        m_controller->put_IsVisible(FALSE);
    m_failureView = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                   WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL |
                                       ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL,
                                   0, 0, 0, 0, m_hwndParent, nullptr, DLLInstance, nullptr);
    if (m_failureView == nullptr)
        return false;
    SendMessageW(m_failureView, WM_SETFONT,
                 reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)), TRUE);
    UpdateFailureText();
    RECT client;
    GetClientRect(m_hwndParent, &client);
    Resize(client.right, client.bottom);
    return true;
}

void CWebView2Host::UpdateFailureText()
{
    if (m_failureView != nullptr)
    {
        const std::wstring text = WebViewerInitializationErrorText(
            SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_NAVIGATIONFAILED),
            m_initializationFailure, m_markdownPath.empty() ? m_requestedUrl : m_markdownPath);
        SetWindowTextW(m_failureView, text.c_str());
    }
}

void CWebView2Host::Navigate(const std::wstring& url)
{
    m_requestedUrl = url;
    if (!m_webview)
    {
        UpdateFailureText();
        return;
    }
    const HRESULT hr = m_webview->Navigate(url.c_str());
    if (FAILED(hr))
    {
        wchar_t code[16];
        swprintf_s(code, L"0x%08lX", static_cast<unsigned long>(hr));
        ShowNavigationError(std::wstring(L"WebView2 Navigate ") + code);
    }
}

void CWebView2Host::ShowNavigationError(const std::wstring& detail)
{
    if (!m_webview)
        return;
    m_showingError = true;
    const std::wstring html = WebViewerNavigationErrorHtml(
        SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_NAVIGATIONFAILED), detail, m_requestedUrl);
    m_webview->NavigateToString(html.c_str());
}

void CWebView2Host::NavigateToString(const std::string& htmlContent)
{
    if (!m_webview)
    {
        UpdateFailureText();
        return;
    }
    if (m_webview)
    {
        std::wstring wideHtml;
        if (!WebViewerDecodeHtmlUtf8(htmlContent, wideHtml))
        {
            TRACE_E("Invalid UTF-8 HTML content");
            return;
        }
        m_webview->NavigateToString(wideHtml.c_str());
    }
}

void CWebView2Host::SetSvgBackground(SvgBackground value)
{
    m_svgBackground = value;
    if (m_svgFile && !m_showingError && m_webview)
    {
        const std::wstring script = SvgBackgroundScript(value);
        m_webview->ExecuteScript(script.c_str(), nullptr);
    }
}

void CWebView2Host::Resize(int width, int height)
{
    if (m_failureView != nullptr)
        MoveWindow(m_failureView, 0, 0, width, height, TRUE);
    if (m_controller)
    {
        RECT bounds = {0, 0, width, height};
        m_controller->put_Bounds(bounds);

        // Log the first few resizes: if the page still covers only part of the window AFTER a
        // resize, the bounds are fine and the mismatch is DPI - if it snaps to fill, the initial
        // bounds were simply stale.
        static int loggedResizes = 0;
        if (loggedResizes < 8)
        {
            loggedResizes++;
            WebViewerDiagLog("resize: put_Bounds %dx%d", width, height);
        }
    }
    else
    {
        WebViewerDiagLog("resize IGNORED (controller not created yet): %dx%d", width, height);
    }
}

//***********************************************************************************
//
// Thread message loop and ViewFile
//

struct CTVData
{
    BOOL AlwaysOnTop;
    std::wstring Name;
    std::wstring NavigationUrl; // Non-empty for files navigated directly by WebView2
    std::string HtmlContent; // Non-empty for Markdown (pre-rendered HTML)
    int Left, Top, Width, Height;
    UINT ShowCmd;
    BOOL ReturnLock;
    HANDLE* Lock;
    BOOL* LockOwner;
    BOOL Success;
    HANDLE Continue;
};

// Build a title string from the file path
static std::wstring MakeWindowTitle(const std::wstring& filePath, const wchar_t* pluginName)
{
    std::wstring title = filePath;
    title += L" - ";
    title += pluginName;
    return title;
}

unsigned WINAPI ThreadViewerMessageLoop(void* param)
{
    CALL_STACK_MESSAGE1("ThreadViewerMessageLoop(Version 2.00)");
    SetThreadNameInVCAndTrace(L"WebViewLoop");
    TRACE_I("Begin");

    CTVData* data = (CTVData*)param;

    CViewerMainWindow* window = new CViewerMainWindow;
    if (window) window->SourcePath = data->Name;
    if (window != NULL)
    {
        window->m_viewer.SetSvgFile(IsSvgFile(data->Name));
        window->m_viewer.SetSvgBackground(ValidateSvgBackground(SvgBackgroundPreference.load()));
        if (data->ReturnLock)
        {
            *data->Lock = window->GetLock();
            *data->LockOwner = TRUE;
        }
        CALL_STACK_MESSAGE1("ThreadViewerMessageLoop::CreateWindowEx");
        if ((!data->ReturnLock || *data->Lock != NULL) &&
            CreateWindowExW(data->AlwaysOnTop ? WS_EX_TOPMOST : 0,
                            WINDOW_CLASSNAME,
                            MakeWindowTitle(data->Name, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_PLUGINNAME).c_str()).c_str(),
                            WS_OVERLAPPEDWINDOW,
                            data->Left,
                            data->Top,
                            data->Width,
                            data->Height,
                            NULL,
                            NULL,
                            DLLInstance,
                            window) != NULL)
        {
            SendMessageW(window->HWindow, WM_SETICON, ICON_BIG,
                         (LPARAM)LoadIconW(DLLInstance, MAKEINTRESOURCEW(IDI_WEBVIEWER)));
            SendMessageW(window->HWindow, WM_SETICON, ICON_SMALL,
                         (LPARAM)LoadIconW(DLLInstance, MAKEINTRESOURCEW(IDI_WEBVIEWER)));
            CALL_STACK_MESSAGE1("ThreadViewerMessageLoop::ShowWindow");
            ShowWindow(window->HWindow, data->ShowCmd);
            SetForegroundWindow(window->HWindow);
            UpdateWindow(window->HWindow);

            // Re-apply WebView2 bounds now that the window is shown and sized
            RECT rc;
            GetClientRect(window->HWindow, &rc);
            window->m_viewer.Resize(rc.right - rc.left, rc.bottom - rc.top);

            data->Success = TRUE;
        }
        else
        {
            CALL_STACK_MESSAGE1("ThreadViewerMessageLoop::delete-window");
            if (data->ReturnLock && *data->Lock != NULL)
                CloseHandle(*data->Lock);
            window->NamedActions.Close();
            window->m_viewer.Close();
            delete window;
            window = NULL;
        }
    }

    CALL_STACK_MESSAGE1("ThreadViewerMessageLoop::SetEvent");
    std::wstring name = data->Name;
    std::wstring navigationUrl = std::move(data->NavigationUrl);
    std::string htmlContent = std::move(data->HtmlContent);
    BOOL openFile = data->Success;
    SetEvent(data->Continue); // let the main thread continue; data are invalid from this point
    data = NULL;

    // if everything succeeded, open the requested file in the viewer
    if (window != NULL && openFile)
    {
        CALL_STACK_MESSAGE1("ThreadViewerMessageLoop::Navigate");
        if (!htmlContent.empty())
        {
            window->m_viewer.SetMarkdownPath(name);
            window->m_viewer.SetLastHtml(htmlContent);
            window->m_viewer.NavigateToString(htmlContent);
        }
        else
        {
            window->m_viewer.Navigate(navigationUrl);
        }

        CALL_STACK_MESSAGE1("ThreadViewerMessageLoop::message-loop");
        MSG msg;
        while (GetMessageW(&msg, NULL, 0, 0))
        {
            if (!window->ProcessActionMessage(msg))
            {
                TranslateMessage(&msg);
                DispatchMessageW(&msg);
            }
        }
    }

    CALL_STACK_MESSAGE1("ThreadViewerMessageLoop::message_loop done");
    delete window;

    TRACE_I("End");
    return 0;
}

static DWORD WINAPI ViewerThreadEntry(void* data)
{
    return ThreadViewerMessageLoop(data);
}

enum FileFormatEnum
{
    ffeHTML,
    ffeMarkdown
};

FileFormatEnum GetFileFormat(const wchar_t* name)
{
    FileFormatEnum ret = ffeHTML;
    CSalamanderMaskGroup* masks = SalamanderGeneral->AllocSalamanderMaskGroup();
    if (masks != NULL)
    {
        masks->SetMasksString(MARKDOWN_EXTENSIONS, FALSE);
        int err;
        if (masks->PrepareMasks(err) && masks->AgreeMasks(name, NULL))
            ret = ffeMarkdown;
        SalamanderGeneral->FreeSalamanderMaskGroup(masks);
    }
    return ret;
}

BOOL CPluginInterfaceForViewer::ViewFile(const wchar_t* name, int left, int top, int width,
                                         int height, UINT showCmd, BOOL alwaysOnTop,
                                         BOOL returnLock, HANDLE* lock, BOOL* lockOwner,
                                         CSalamanderPluginViewerData* viewerData,
                                         int enumFilesSourceUID, int enumFilesCurrentIndex)
{
    CALL_STACK_MESSAGE11("CPluginInterfaceForViewer::ViewFile(%ls, %d, %d, %d, %d, "
                         "0x%X, %d, %d, , , , %d, %d)",
                         name, left, top, width, height,
                         showCmd, alwaysOnTop, returnLock, enumFilesSourceUID, enumFilesCurrentIndex);

    FileFormatEnum fileFormat = GetFileFormat(name);

    CTVData data;
    data.AlwaysOnTop = alwaysOnTop;
    data.Name = name;
    if (fileFormat == ffeMarkdown)
    {
        data.HtmlContent = ConvertMarkdownToHTML(data.Name);
        if (data.HtmlContent.empty())
        {
            SalamanderGeneral->SalMessageBox(NULL,
                                             SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_UNABLETOOPENIE).c_str(),
                                             SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_ERRORTITLE).c_str(),
                                             MB_ICONEXCLAMATION | MB_OK | MB_SETFOREGROUND);
            return FALSE;
        }
    }
    else if (!WebViewerBuildFileUrl(data.Name, data.NavigationUrl))
    {
        SalamanderGeneral->SalMessageBox(NULL,
                                         SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_UNABLETOOPENIE).c_str(),
                                         SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_ERRORTITLE).c_str(),
                                         MB_ICONEXCLAMATION | MB_OK | MB_SETFOREGROUND);
        return FALSE;
    }
    data.Left = left;
    data.Top = top;
    data.Width = width;
    data.Height = height;
    data.ShowCmd = showCmd;
    data.ReturnLock = returnLock;
    data.Lock = lock;
    data.LockOwner = lockOwner;
    data.Success = FALSE;
    data.Continue = CreateEventW(NULL, FALSE, FALSE, NULL);
    if (data.Continue == NULL)
    {
        TRACE_E("Failed to create the Continue event.");
        return FALSE;
    }

    if (CViewerMainWindow::ThreadQueue.Start(ViewerThreadEntry, &data))
    {
        // wait until the thread processes the passed data and returns results
        WaitForSingleObject(data.Continue, INFINITE);
    }
    else
        data.Success = FALSE;
    CloseHandle(data.Continue);

    if (!data.Success)
    {
        SalamanderGeneral->SalMessageBox(NULL,
                                         SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_UNABLETOOPENIE).c_str(),
                                         SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_ERRORTITLE).c_str(),
                                         MB_ICONEXCLAMATION | MB_OK | MB_SETFOREGROUND);
    }

    return data.Success;
}

//
// ****************************************************************************
// InitViewer & ReleaseViewer
//

BOOL InitViewer()
{
    CALL_STACK_MESSAGE1("InitViewer()");
    AtomObject = GlobalAddAtomW(L"object handle");
    if (AtomObject == 0)
    {
        TRACE_E("GlobalAddAtom has failed");
        return FALSE;
    }

    WNDCLASSW wc = {};
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = CViewerMainWindow::ViewerMainWindowProc;
    wc.hInstance = DLLInstance;
    wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = WINDOW_CLASSNAME;
    if (RegisterClassW(&wc) == 0)
    {
        TRACE_E("RegisterClass has failed");
        return FALSE;
    }
    return TRUE;
}

void ReleaseViewer()
{
    CALL_STACK_MESSAGE1("ReleaseViewer()");
    if (AtomObject != 0)
        GlobalDeleteAtom(AtomObject);
    if (!UnregisterClassW(WINDOW_CLASSNAME, DLLInstance))
        TRACE_E("UnregisterClass(WINDOW_CLASSNAME) has failed");
}

//
// ****************************************************************************
// CViewerWindowQueue
//

CViewerWindowQueue::~CViewerWindowQueue()
{
    if (!Empty())
        TRACE_E("A viewer window remained open!");
    CViewerWindowQueueItem* last;
    CViewerWindowQueueItem* item = Head;
    while (item != NULL)
    {
        last = item;
        item = item->Next;
        delete last;
    }
}

BOOL CViewerWindowQueue::Add(CViewerWindowQueueItem* item)
{
    CALL_STACK_MESSAGE1("CViewerWindowQueue::Add()");
    CS.Enter();
    if (item != NULL)
    {
        item->Next = Head;
        Head = item;
        CS.Leave();
        return TRUE;
    }
    CS.Leave();
    return FALSE;
}

void CViewerWindowQueue::Remove(HWND hWindow)
{
    CALL_STACK_MESSAGE1("CViewerWindowQueue::Remove()");
    CS.Enter();
    CViewerWindowQueueItem* last = NULL;
    CViewerWindowQueueItem* item = Head;
    while (item != NULL)
    {
        if (item->HWindow == hWindow) // found, remove it
        {
            if (last != NULL)
                last->Next = item->Next;
            else
                Head = item->Next;
            delete item;
            CS.Leave();
            return;
        }
        last = item;
        item = item->Next;
    }
    CS.Leave();
}

BOOL CViewerWindowQueue::Empty()
{
    BOOL e;
    CS.Enter();
    e = Head == NULL;
    CS.Leave();
    return e;
}

BOOL CViewerWindowQueue::CloseAllWindows(BOOL force, int waitTime, int forceWaitTime)
{
    CALL_STACK_MESSAGE4("CViewerWindowQueue::CloseAllWindows(%d, %d, %d)", force, waitTime, forceWaitTime);
    CS.Enter();
    CViewerWindowQueueItem* item = Head;
    while (item != NULL)
    {
        PostMessageW(item->HWindow, WM_CLOSE, 0, 0);
        item = item->Next;
    }
    CS.Leave();

    DWORD ti = GetTickCount();
    DWORD w = force ? forceWaitTime : waitTime;
    while ((w == INFINITE || w > 0) && !Empty())
    {
        DWORD t = GetTickCount() - ti;
        if (w == INFINITE || t < w)
        {
            if (w == INFINITE || 50 < w - t)
                Sleep(50);
            else
            {
                Sleep(w - t);
                break;
            }
        }
        else
            break;
    }
    return force || Empty();
}

//
// ****************************************************************************
// CViewerMainWindow
//

CViewerMainWindow::CViewerMainWindow()
{
    HWindow = NULL;
    Lock = NULL;
}

LRESULT
CViewerMainWindow::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CViewerMainWindow::WindowProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    switch (uMsg)
    {
    case WM_CREATE:
    {
        m_viewer.NamedKey = [this](unsigned key, LPARAM flags) { if (!NamedMenu.IsActive()) NamedMenu.Clear(); return NamedActions.HandleKey(key, flags, m_viewer.Composing()); };
        if (!m_viewer.Create(HWindow))
            return -1;
        HMENU menu = CreateMenu();
        HMENU view = CreatePopupMenu();
        AppendMenuW(view, MF_STRING, sally::webviewer::RefreshCommand, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_COMMAND_REFRESH).c_str());
        AppendMenuW(view, MF_STRING, sally::webviewer::PaletteCommand, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_COMMAND_PALETTE).c_str());
        AppendMenuW(view, MF_STRING, sally::webviewer::CloseCommand, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_COMMAND_CLOSE).c_str());
        if (m_viewer.IsSvg())
        {
            HMENU background = CreatePopupMenu();
            AppendMenuW(background, MF_STRING, CM_SVG_CHECKERBOARD, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_SVG_CHECKERBOARD).c_str());
            AppendMenuW(background, MF_STRING, CM_SVG_LIGHT, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_SVG_LIGHT).c_str());
            AppendMenuW(background, MF_STRING, CM_SVG_DARK, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_SVG_DARK).c_str());
            AppendMenuW(view, MF_POPUP, (UINT_PTR)background, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_SVG_BACKGROUND).c_str());
        }
        AppendMenuW(menu, MF_POPUP, (UINT_PTR)view, SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_VIEW).c_str());
        SetMenu(HWindow, menu);
        if (!NamedActions.Initialize(HWindow, m_viewer.IsSvg() ? L"viewer.svg" : L"viewer",
            [this] { return sally::webviewer::ViewerActions::Fields{
                {1, m_viewer.DocumentGeneration(), SourcePath},
                {2, static_cast<std::uint64_t>(m_viewer.GetSvgBackground()), {}},
                {3, m_viewer.Composing() ? 1ull : 0ull, {}}}; },
            [this](unsigned command) { return IsWindowVisible(HWindow) && IsWindowEnabled(HWindow) && !m_viewer.Composing() &&
                (command == sally::webviewer::CloseCommand || command == sally::webviewer::PaletteCommand ||
                (command == sally::webviewer::RefreshCommand ? m_viewer.GetWebView() != nullptr : m_viewer.IsSvg())); },
            [this](unsigned command) { return ExecuteAction(command); })) return -1;
        NamedActions.UpdateMenu(menu);
        if (!NamedActions.Connected()) EnableMenuItem(menu, sally::webviewer::PaletteCommand, MF_BYCOMMAND | MF_GRAYED);
        return 0;
    }

    case WM_ENTERMENULOOP:
    {
        SallyActionOriginV1 origin{};
        const bool captured = NamedActions.CaptureMenu(origin);
        NamedMenu.Begin(NamedActions, captured, origin);
        break;
    }

    case WM_EXITMENULOOP:
        NamedMenu.End(NamedActions);
        break;

    case WM_INITMENUPOPUP:
        NamedActions.UpdateMenu(GetMenu(HWindow));
        if (m_viewer.IsSvg())
            CheckMenuRadioItem((HMENU)wParam, CM_SVG_CHECKERBOARD, CM_SVG_DARK,
                               CM_SVG_CHECKERBOARD + static_cast<unsigned>(m_viewer.GetSvgBackground()), MF_BYCOMMAND);
        break;

    case sally::webviewer::DeliverActions:
        NamedActions.Deliver();
        return 0;

    case WM_COMMAND:
        if (NamedActions.Connected() && NamedMenu.Route(NamedActions, LOWORD(wParam))) return 0;
        if (LOWORD(wParam) == sally::webviewer::RefreshCommand) { RefreshDocument(); return 0; }
        if (LOWORD(wParam) == sally::webviewer::CloseCommand) { PostMessageW(HWindow, WM_CLOSE, 0, 0); return 0; }
        if (m_viewer.IsSvg() && LOWORD(wParam) >= CM_SVG_CHECKERBOARD && LOWORD(wParam) <= CM_SVG_DARK)
        {
            const unsigned background = LOWORD(wParam) - CM_SVG_CHECKERBOARD;
            SvgBackgroundPreference.store(background);
            m_viewer.SetSvgBackground(ValidateSvgBackground(background));
            return 0;
        }
        break;

    case WM_DESTROY:
    {
        TRACE_I("CViewerMainWindow::WindowProc WM_DESTROY");
        NamedActions.Close();
        m_viewer.NamedKey = {};
        if (Lock != NULL)
        {
            SetEvent(Lock);
            Lock = NULL;
        }
        TRACE_I("CViewerMainWindow::WindowProc m_viewer.Close()");
        m_viewer.Close();
        TRACE_I("CViewerMainWindow::WindowProc PostQuitMessage");
        PostQuitMessage(0);
        break;
    }

    case WM_SETFOCUS:
    {
        // WebView2 manages its own focus; just tell the controller
        if (m_viewer.GetController())
            m_viewer.GetController()->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC);
        return 0;
    }

    case WM_ACTIVATE:
    {
        if (!LOWORD(wParam))
        {
            SalamanderGeneral->SkipOneActivateRefresh();
        }
        break;
    }

    case WM_SIZE:
    {
        m_viewer.Resize(LOWORD(lParam), HIWORD(lParam));
        break;
    }

    case WM_APP + 1: // Ctrl+R refresh (posted by AcceleratorKeyPressed handler)
    {
        RefreshDocument();
        return 0;
    }

    }
    return DefWindowProcW(HWindow, uMsg, wParam, lParam);
}

bool CViewerMainWindow::ProcessActionMessage(const MSG& message)
{
    if (!NamedMenu.IsActive() && (message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN ||
        message.message == WM_LBUTTONDOWN || message.message == WM_RBUTTONDOWN)) NamedMenu.Clear();
    return (message.message == WM_KEYDOWN || message.message == WM_SYSKEYDOWN) &&
        (message.hwnd == HWindow || IsChild(HWindow, message.hwnd)) &&
        NamedActions.HandleKey(message.wParam, message.lParam, m_viewer.Composing());
}
SallyActionStatusV1 CViewerMainWindow::ExecuteAction(unsigned command)
{
    if (command == sally::webviewer::RefreshCommand) RefreshDocument();
    else if (command == sally::webviewer::CloseCommand) PostMessageW(HWindow, WM_CLOSE, 0, 0);
    else if (command >= CM_SVG_CHECKERBOARD && command <= CM_SVG_DARK && m_viewer.IsSvg())
    {
        const unsigned background = command - CM_SVG_CHECKERBOARD;
        SvgBackgroundPreference.store(background);
        m_viewer.SetSvgBackground(ValidateSvgBackground(background));
    }
    else return SALLY_ACTION_UNAVAILABLE;
    return SALLY_ACTION_OK;
}
void CViewerMainWindow::RefreshDocument()
{
    NamedActions.Invalidate();
        const std::wstring& mdPath = m_viewer.GetMarkdownPath();
        if (!mdPath.empty())
        {
            std::string html = ConvertMarkdownToHTML(mdPath);
            if (!html.empty())
            {
                m_viewer.SetLastHtml(html);
                m_viewer.NavigateToString(html);
            }
        }
        else if (m_viewer.GetWebView())
        {
            m_viewer.GetWebView()->Reload();
        }
}

HANDLE
CViewerMainWindow::GetLock()
{
    if (Lock == NULL)
        Lock = CreateEventW(NULL, FALSE, FALSE, NULL);
    return Lock;
}

// ****************************************************************************
// static function CViewerMainWindow::ViewerMainWindowProc for all messages of all viewer
// windows, distributes messages to individual viewer windows

LRESULT CALLBACK
CViewerMainWindow::ViewerMainWindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE5("CViewerMainWindow::ViewerMainWindowProc(0x%p, 0x%X, 0x%IX, 0x%IX)", hwnd, uMsg, wParam, lParam);
    CViewerMainWindow* wnd;
    switch (uMsg)
    {
    case WM_CREATE: // first message - attach the object to the window
    {
        wnd = (CViewerMainWindow*)((CREATESTRUCT*)lParam)->lpCreateParams;
        if (wnd == NULL)
        {
            TRACE_E("Error while creating the window.");
            return FALSE;
        }
        else
        {
            wnd->HWindow = hwnd;
            SetPropW(hwnd, (LPCWSTR)(ULONG_PTR)AtomObject, (HANDLE)wnd);
            ViewerWindowQueue.Add(new CViewerWindowQueueItem(wnd->HWindow));
        }
        break;
    }

    case WM_NCDESTROY: // also delivered when CREATE or endpoint registration fails
    {
        wnd = (CViewerMainWindow*)GetPropW(hwnd, (LPCWSTR)(ULONG_PTR)AtomObject);
        if (wnd != NULL)
        {
            wnd->NamedActions.Close();
            LRESULT res = wnd->WindowProc(uMsg, wParam, lParam);
            ViewerWindowQueue.Remove(hwnd);
            RemovePropW(hwnd, (LPCWSTR)(ULONG_PTR)AtomObject);
            if (res == 0)
                return 0;
            wnd = NULL;
        }
        break;
    }

    default:
    {
        wnd = (CViewerMainWindow*)GetPropW(hwnd, (LPCWSTR)(ULONG_PTR)AtomObject);
    }
    }
    if (wnd != NULL)
    {
        try { return wnd->WindowProc(uMsg, wParam, lParam); }
        catch (...)
        {
            wnd->NamedActions.Invalidate();
            if (uMsg == WM_CREATE) return -1;
            return DefWindowProcW(hwnd, uMsg, wParam, lParam);
        }
    }
    else
        return DefWindowProcW(hwnd, uMsg, wParam, lParam);
}
