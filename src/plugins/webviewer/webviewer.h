// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <wrl.h>
#include <WebView2.h>
#include "svg_background.h"
#include "command_actions.h"
#include "../shared/actions/ThreadLifetime.h"

using Microsoft::WRL::ComPtr;
using Microsoft::WRL::Callback;

BOOL InitViewer();
void ReleaseViewer();

extern HINSTANCE DLLInstance;
extern HINSTANCE HLanguage;
extern CSalamanderGeneralAbstract* SalamanderGeneral;

//
// ****************************************************************************
// CPluginInterface
//

class CPluginInterfaceForViewer : public CPluginInterfaceForViewerAbstract
{
public:
    virtual BOOL WINAPI ViewFile(const wchar_t* name, int left, int top, int width, int height,
                                 UINT showCmd, BOOL alwaysOnTop, BOOL returnLock, HANDLE* lock,
                                 BOOL* lockOwner, CSalamanderPluginViewerData* viewerData,
                                 int enumFilesSourceUID, int enumFilesCurrentIndex);
    virtual BOOL WINAPI CanViewFile(const wchar_t* name) { return TRUE; }
};

class CPluginInterface : public CPluginInterfaceAbstract
{
public:
    virtual void WINAPI About(HWND parent);

    virtual BOOL WINAPI Release(HWND parent, BOOL force);

    virtual void WINAPI LoadConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry);
    virtual void WINAPI SaveConfiguration(HWND parent, HKEY regKey, CSalamanderRegistryAbstract* registry);
    virtual void WINAPI Configuration(HWND parent) {}

    virtual void WINAPI Connect(HWND parent, CSalamanderConnectAbstract* salamander);

    virtual void WINAPI ReleasePluginDataInterface(CPluginDataInterfaceAbstract* pluginData) { return; }

    virtual CPluginInterfaceForArchiverAbstract* WINAPI GetInterfaceForArchiver() { return NULL; }
    virtual CPluginInterfaceForViewerAbstract* WINAPI GetInterfaceForViewer();
    virtual CPluginInterfaceForMenuExtAbstract* WINAPI GetInterfaceForMenuExt() { return NULL; }
    virtual CPluginInterfaceForFSAbstract* WINAPI GetInterfaceForFS() { return NULL; }
    virtual CPluginInterfaceForThumbLoaderAbstract* WINAPI GetInterfaceForThumbLoader() { return NULL; }

    virtual void WINAPI Event(int event, DWORD param) {}
    virtual void WINAPI ClearHistory(HWND parent) {}
    virtual void WINAPI AcceptChangeOnPathNotification(const wchar_t* path, BOOL includingSubdirs) {}

    virtual void WINAPI PasswordManagerEvent(HWND parent, int event) {}
};

//***********************************************************************************
//
// CWebView2Host
//
// Wraps a WebView2 browser control in a parent window.
//

class CWebView2Host
{
    ComPtr<ICoreWebView2Environment> m_environment;
    ComPtr<ICoreWebView2Controller> m_controller;
    ComPtr<ICoreWebView2> m_webview;
    HWND m_hwndParent = nullptr;
    HWND m_failureView = nullptr;
    std::wstring m_initializationFailure;
    bool m_oleInitialized = false;
    bool m_composing = false;
    std::uint64_t m_documentGeneration = 1;

    bool ShowInitializationFailure(const wchar_t* stage, HRESULT result);
    void UpdateFailureText();

    // For Ctrl+R refresh of markdown files
    std::wstring m_markdownPath;
    std::wstring m_requestedUrl;     // the file the viewer was asked to show
    bool m_showingError = false;      // the error page is up; its own navigation is not checked
    std::string m_lastHtml;
    bool m_svgFile = false;
    SvgBackground m_svgBackground = SvgBackground::Checkerboard;

public:
    std::function<bool(unsigned, LPARAM)> NamedKey;
    bool Composing() const { return m_composing; }
    std::uint64_t DocumentGeneration() const { return m_documentGeneration; }

    ~CWebView2Host() { Close(); }

    // Synchronously creates WebView2 (pumps messages until ready).
    // Shows a native diagnostic view if browser initialization fails.
    bool Create(HWND hwndParent);

    // Releases all COM objects and closes the controller.
    void Close();

    // Navigate to a file:// URL.
    void Navigate(const std::wstring& url);
    // Shows what went wrong in place of a blank page.
    void ShowNavigationError(const std::wstring& detail);

    // Navigate to in-memory HTML content (for Markdown).
    void NavigateToString(const std::string& htmlContent);

    // Resize the WebView2 control to fill the parent.
    void Resize(int width, int height);

    // Store markdown path for Ctrl+R refresh.
    void SetMarkdownPath(const std::wstring& path) { m_markdownPath = path; }
    const std::wstring& GetMarkdownPath() const { return m_markdownPath; }

    // Store the last HTML for refresh.
    void SetLastHtml(const std::string& html) { m_lastHtml = html; }
    const std::string& GetLastHtml() const { return m_lastHtml; }

    // Get the underlying webview for event hookup.
    ICoreWebView2* GetWebView() const { return m_webview.Get(); }
    ICoreWebView2Controller* GetController() const { return m_controller.Get(); }

    bool IsReady() const { return m_webview != nullptr; }
    void SetSvgFile(bool value) { m_svgFile = value; }
    bool IsSvg() const { return m_svgFile; }
    SvgBackground GetSvgBackground() const { return m_svgBackground; }
    void SetSvgBackground(SvgBackground value);
};

//
// ****************************************************************************
// CViewerMainWindow
//

struct CViewerWindowQueueItem
{
    HWND HWindow;
    CViewerWindowQueueItem* Next;

    CViewerWindowQueueItem(HWND hWindow)
    {
        HWindow = hWindow;
        Next = NULL;
    }
};

class CViewerWindowQueue
{
protected:
    CViewerWindowQueueItem* Head;

    struct CCS // access from multiple threads -> synchronization required
    {
        CRITICAL_SECTION cs;

        CCS() { InitializeCriticalSection(&cs); }
        ~CCS() { DeleteCriticalSection(&cs); }

        void Enter() { EnterCriticalSection(&cs); }
        void Leave() { LeaveCriticalSection(&cs); }
    } CS;

public:
    CViewerWindowQueue() { Head = NULL; }
    ~CViewerWindowQueue();

    BOOL Add(CViewerWindowQueueItem* item); // add an item to the queue, returns success
    void Remove(HWND hWindow);              // remove an item from the queue
    BOOL Empty();                           // returns TRUE if the queue is empty

    // broadcast WM_CLOSE, then wait for an empty queue
    BOOL CloseAllWindows(BOOL force, int waitTime = 1000, int forceWaitTime = 0);
};

class CViewerMainWindow
{
public:
    HWND HWindow;                                    // viewer window handle
    HANDLE Lock;                                     // 'lock' object or NULL
    static CViewerWindowQueue ViewerWindowQueue;     // list of all viewer windows
    static sally::plugin_actions::ViewerThreadLifetime ThreadQueue;                 // list of all window threads

    CWebView2Host m_viewer;
    sally::webviewer::ViewerActions NamedActions;
    std::wstring SourcePath;
    sally::webviewer::MenuOrigin NamedMenu;
    bool ProcessActionMessage(const MSG& message);
    SallyActionStatusV1 ExecuteAction(unsigned command);
    void RefreshDocument();

public:
    CViewerMainWindow();

    HANDLE GetLock();

    static LRESULT CALLBACK ViewerMainWindowProc(HWND hwnd, UINT uMsg,
                                                 WPARAM wParam, LPARAM lParam);

protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};
