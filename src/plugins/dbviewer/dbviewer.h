// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "csv_config.h"
#include "../shared/actions/ActionEndpoint.h"
#include "../shared/actions/ActionState.h"

#define SizeOf(x) (sizeof(x) / sizeof(x[0]))

void GetDefaultLogFont(LOGFONT* lf);

// Configuration variables

extern BOOL CfgAutoSelect;
extern std::wstring CfgDefaultCoding;
extern CCSVConfig CfgDefaultCSV;

void OnConfiguration(HWND hParent, BOOL bFromSalamander);

extern MENU_TEMPLATE_ITEM PopupMenuTemplate[];

extern CSalamanderGUIAbstract* SalamanderGUI;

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
    virtual void WINAPI Configuration(HWND parent);

    virtual void WINAPI Connect(HWND parent, CSalamanderConnectAbstract* salamander);

    virtual void WINAPI ReleasePluginDataInterface(CPluginDataInterfaceAbstract* pluginData) { return; }

    virtual CPluginInterfaceForArchiverAbstract* WINAPI GetInterfaceForArchiver() { return NULL; }
    virtual CPluginInterfaceForViewerAbstract* WINAPI GetInterfaceForViewer();
    virtual CPluginInterfaceForMenuExtAbstract* WINAPI GetInterfaceForMenuExt() { return NULL; }
    virtual CPluginInterfaceForFSAbstract* WINAPI GetInterfaceForFS() { return NULL; }
    virtual CPluginInterfaceForThumbLoaderAbstract* WINAPI GetInterfaceForThumbLoader() { return NULL; }

    virtual void WINAPI Event(int event, DWORD param);
    virtual void WINAPI ClearHistory(HWND parent);
    virtual void WINAPI AcceptChangeOnPathNotification(const wchar_t* path, BOOL includingSubdirs) {}

    virtual void WINAPI PasswordManagerEvent(HWND parent, int event) {}
};

//
// ****************************************************************************
// CViewerWindow
//

enum CViewerWindowEnablerEnum
{
    vweAlwaysEnabled, // zero index is reserved
    vweDBOpened,
    vweCSVOpened,
    vweMoreBookmarks,
    vweUncertainEncoding, // Encoding can be changed if the file is not Unicode
    vwePrevFile,
    vweNextFile,
    vwePrevSelFile,
    vweNextSelFile,
    vweFirstFile,
    vweLastFile,
    vweActions,
    vweCount
};

class CViewerWindow : public CWindow
{
public:
    HANDLE Lock; // 'lock' object or NULL (goes to the signaled state once the file is closed)
    CRendererWindow Renderer;
    int ConversionsCount; // number of conversions retrieved including "Don't convert"; without separators
    CCSVConfig CfgCSV;
    CFindDialog FindDialog;

    HWND HRebar; // holds the MenuBar and ToolBar
    CGUIMenuPopupAbstract* MainMenu;
    CGUIMenuBarAbstract* MenuBar;
    CGUIToolBarAbstract* ToolBar;

    HIMAGELIST HGrayToolBarImageList; // toolbar and menu in a gray variant (derived from the colored one)
    HIMAGELIST HHotToolBarImageList;  // toolbar and menu in a colored variant

    DWORD Enablers[vweCount];
    BOOL IsSrcFileSelected; // valid only if Enablers[vweSelSrcFile]==TRUE: TRUE/FALSE source file is selected/unselected

    sally::plugin_actions::ActionEndpoint NamedActions;
    sally::plugin_actions::ActionState NamedState;
    bool NamedReadFailed = false, NamedExecuting = false, NamedForwardPending = false, NamedContextValid = false;
    unsigned NamedForwardCommand = 0;
    bool NamedMenuActive = false, NamedMenuPending = false, NamedMenuDelivered = false, NamedMenuCaptured = false;
    bool NamedPopupActive = false, NamedComposing = false;
    std::shared_ptr<const sally::dbviewer::EncodingSnapshot> EncodingMenu;
    bool NamedEncodingReady = false;
    bool SynchronizeEncodingActions(bool retry = false) noexcept;
    const sally::dbviewer::EncodingAction* EncodingForAdapter(std::uint64_t adapter) const;
    bool EncodingAvailable(const sally::dbviewer::EncodingAction& action);
    bool ApplyCodingCommand(unsigned command);
    SallyActionOriginV1 NamedMenuOrigin{};

public:
    CViewerWindow(int enumFilesSourceUID, int enumFilesCurrentIndex);

    HANDLE GetLock();
    BOOL IsMenuBarMessage(CONST MSG* lpMsg);

    void UpdateRowNumberOnToolBar(int cur, int tot);
    void UpdateEnablers();
    bool InitializeActions();
    bool SynchronizeActionContext() noexcept;
    bool ProcessActionMessage(const MSG& message);
    bool RouteActionCommand(unsigned command);
    void ObserveActions() noexcept;
    void ObserveRendererInput(UINT message);
    void RefreshActionLabels(CGUIMenuPopupAbstract* popup) noexcept;
    void TrackActionContextMenu(const POINT& point);
    bool ActionAvailable(unsigned command);

protected:
    static SallyActionStatusV1 SALLY_ACTION_CALL CaptureNamedAction(void*, SallyActionStateV1*);
    static SallyActionStatusV1 SALLY_ACTION_CALL QueryNamedAction(void*, std::uint64_t, const SallyActionOriginV1*, SallyActionQueryV1*);
    static SallyActionStatusV1 SALLY_ACTION_CALL ExecuteNamedAction(void*, std::uint64_t, const SallyActionOriginV1*);
    static void SALLY_ACTION_CALL NamedBindingsChanged(void*, std::uint64_t);

protected:
    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    BOOL InitializeGraphics();
    BOOL ReleaseGraphics();

    BOOL InitCodingSubmenu();
    BOOL GetCodingMenuIndex(const std::wstring& coding);
    BOOL GetNextCodingMenuIndex(const std::wstring& coding, BOOL next);
    void OnFind(WORD command);

    BOOL InsertMenuBand();
    BOOL InsertToolBarBand();
    BOOL FillToolBar();
    void LayoutWindows();
};
