// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "common/OperationDestination.h"

#include <optional>
#include <string>
#include <vector>

// library initialization
BOOL InitializeShellib();

// library release
void ReleaseShellib();

// safe call to IContextMenu2::GetCommandString() where MS sometimes crashes
HRESULT AuxGetCommandString(IContextMenu2* menu, UINT_PTR idCmd, UINT uType,
                            UINT* pReserved, std::wstring& name);

// callback that returns names of selected files for creating the next interface
typedef const wchar_t* (*CEnumFileNamesFunction)(int index, void* param);

// Wide sibling, and the last of the five dependents of the ANSI shell
// namespace walk to get one. It binds through SHParseDisplayName like the other wide
// siblings rather than walking component by component out of a CP_ACP string - see
// BindShellFolderW. Unlike CreateIContextMenu2W it is ALL-OR-NOTHING: a data object
// becomes a clipboard payload or a drag, so a silently dropped file would copy nine of
// ten and report success.
IDataObject* CreateIDataObjectW(HWND hOwnerWindow, const wchar_t* rootDirW, int files,
                                CEnumFileNamesFunction nextFile, void* param);

// creates a context menu interface for selected files and directories from rootDir
IContextMenu2* CreateIContextMenu2(HWND hOwnerWindow, const wchar_t* rootDir, int files,
                                   CEnumFileNamesFunction nextFile, void* param);

// Special fallback for the "\\" and "\\server" shell-namespace forms, which cannot bind
// through SHParseDisplayName. The public input stays wide; this helper owns its one ACP
// namespace-walk conversion.
IContextMenu2* CreateNetworkRootContextMenu(HWND hOwnerWindow, const wchar_t* dirW);

// Wide sibling of the above: the directory's own menu (its verbs as an item in its
// parent), bound through SHParseDisplayName so the path is never narrowed to CP_ACP.
// The ANSI version reaches the folder by walking the shell namespace component by
// component out of the mirror, which cannot match a name outside the code page.
IContextMenu2* CreateIContextMenu2W(HWND hOwnerWindow, const wchar_t* dirW);

// How many of the requested selection names actually resolved to a shell PIDL.
// Reported so the caller can tell "nothing to show" from "some names were skipped" and
// say so, instead of failing silently the way the ANSI version does.
struct CShellPidlResolveStats
{
    int Requested = 0;
    int Resolved = 0;
};

// Wide version of the selection context menu.
//
// The ANSI version above resolves each name by widening the panel's CP_ACP name back to
// UTF-16 and handing that to ParseDisplayName. For a filename outside the ANSI code page
// that reconstruction does not name a real file, ParseDisplayName fails, and because
// CreateItemIdList() is all-or-nothing the whole menu is abandoned - with no error shown.
//
// This version takes the wide names the panel already holds in CFileData::NameW, binds
// the folder with SHParseDisplayName so the path is never narrowed either, and skips
// individual names it cannot resolve rather than discarding the selection. Returns NULL
// only when nothing at all resolved; 'stats' (optional) reports the counts.
IContextMenu2* CreateIContextMenu2W(HWND hOwnerWindow, const wchar_t* rootDirW,
                                    const std::vector<std::wstring>& names,
                                    CShellPidlResolveStats* stats = NULL);

// does the specified directory or file have a drop target?
BOOL HasDropTarget(const wchar_t* dir);

// Creates a drop target for a disk directory or file without narrowing its path.
IDropTarget* CreateIDropTargetW(HWND hOwnerWindow, const wchar_t* dirW);

// opens the special folder window
void OpenSpecFolder(HWND hOwnerWindow, int specFolder);

// Opens the 'dir' folder window and focuses 'item'.
void OpenFolderAndFocusItemW(HWND hOwnerWindow, const wchar_t* dir, const wchar_t* item);

// opens the browse dialog and selects a path (can be limited to a network path)
// hCenterWindow - window to which the dialog will be centered
// 2026-08-25: the narrow GetTargetDirectory/GetTargetDirectoryAux and the
// DirectoryBrowse/CBrowseData they alone used were deleted - confirmed-dead (zero callers; the
// legacy v107 ABI shim forwards to WideGeneral.GetTargetDirectory).
BOOL GetTargetDirectoryW(HWND parent, HWND hCenterWindow, const wchar_t* title, const wchar_t* comment,
                         std::wstring& path, BOOL onlyNet = FALSE, const wchar_t* initDir = NULL);

// detects whether it is a NetHood path (directory with target.lnk),
// optionally resolves target.lnk and returns the dynamically-owned path in 'path'
// 2026-08-25: the narrow ResolveNetHoodPath(char*) was deleted - confirmed-dead
// (its only caller, the narrow GetTargetDirectory, was deleted above).
void ResolveNetHoodPathW(std::wstring& path);

class CMenuNew;

// returns the New menu - handle of popup-menu and IContextMenu through which commands run
void GetNewOrBackgroundMenuW(HWND hOwnerWindow, const wchar_t* dirW, CMenuNew* menu,
                             int minCmd, int maxCmd, BOOL backgoundMenu);

struct CDragDropOperData
{
    sally::tabs::OperationDestination Destination;
    std::wstring SrcPath;          // source path common to all files/dirs from Names
    TIndirectArray<wchar_t> Names; // allocated names of files/dirs (CF_HDROP does not distinguish file vs dir)

    CDragDropOperData() : Names(200, 200) {}
};

// determines whether 'pDataObject' contains disk files and dirs from a single path,
// optionally stores their names in 'namesList' (if not NULL)
BOOL IsSimpleSelection(IDataObject* pDataObject, CDragDropOperData* namesList);

// obtains the name for 'pidl' via GetDisplayNameOf(flags) (shortens the ID-list by one ID, gets
// the folder for the shortened ID-list from desktop, then calls GetDisplayNameOf for the last
// ID with the specified 'flags'); on success returns TRUE + name in 'name' (buffer size 'nameSize');
// does not deallocate 'pidl'; 'alloc' is the iface obtained via CoGetMalloc
BOOL GetSHObjectNameOwned(ITEMIDLIST* pidl, DWORD flags, std::wstring& name);
BOOL GetShellLinkPathOwned(IShellLinkW* link, DWORD flags, std::wstring& path,
                           WIN32_FIND_DATAW* findData = NULL);

// TRUE = drag&drop effect was calculated in plugin FS, so there is no need to force Copy
// in CImpIDropSource::GiveFeedback
extern BOOL DragFromPluginFSEffectIsFromPlugin;

//*****************************************************************************
//
// CImpIDropSource
//
// Basic version of the object, behaves normally (default cursors, etc.).
//
// Exception: when dragging from plugin FS (with possible Copy and Move effects) into Explorer
// to a disk with a TEMP directory, Move is offered by default instead of Copy (which makes no
// sense; users expect Copy), so we force this case by showing a different cursor than dwEffect
// in GiveFeedback and then taking the final effect from the last cursor shape instead of the
// result of DoDragDrop.

class CImpIDropSource : public IDropSource
{
private:
    long RefCount;
    DWORD MouseButton; // -1 = uninitialized value, otherwise MK_LBUTTON or MK_RBUTTON

public:
    // last effect returned by GiveFeedback - we track it because
    // DoDragDrop does not return dwEffect == DROPEFFECT_MOVE; for MOVE it returns dwEffect == 0,
    // for reasons see "Handling Shell Data Transfer Scenarios" section "Handling Optimized Move Operations":
    // http://msdn.microsoft.com/en-us/library/windows/desktop/bb776904%28v=vs.85%29.aspx
    // (short: optimized Move is used, which means no copy to target followed by deletion of the
    //          original; so the source does not accidentally delete the original (it may not yet
    //          be moved), it gets DROPEFFECT_NONE or DROPEFFECT_COPY as the result)
    DWORD LastEffect;

    BOOL DragFromPluginFSWithCopyAndMove; // dragging from plugin FS with possible Copy and Move, details above

public:
    CImpIDropSource(BOOL dragFromPluginFSWithCopyAndMove)
    {
        RefCount = 1;
        MouseButton = -1;
        LastEffect = -1;
        DragFromPluginFSWithCopyAndMove = dragFromPluginFSWithCopyAndMove;
    }

    virtual ~CImpIDropSource()
    {
        if (RefCount != 0)
            TRACE_E("Preliminary destruction of this object.");
    }

    STDMETHOD(QueryInterface)
    (REFIID, void FAR * FAR*);
    STDMETHOD_(ULONG, AddRef)
    (void) { return ++RefCount; }
    STDMETHOD_(ULONG, Release)
    (void)
    {
        if (--RefCount == 0)
        {
            delete this;
            return 0; // must not touch the object, it no longer exists
        }
        return RefCount;
    }

    STDMETHOD(GiveFeedback)
    (DWORD dwEffect)
    {
        if (DragFromPluginFSWithCopyAndMove && !DragFromPluginFSEffectIsFromPlugin)
        {
            BOOL shiftPressed = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
            BOOL controlPressed = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
            if ((!shiftPressed || controlPressed) && (dwEffect & DROPEFFECT_MOVE))
            { // Copy should be done, but Move is offered -> force this case, show Copy cursor and set LastEffect to Copy
                LastEffect = DROPEFFECT_COPY;
                SetCursor(LoadCursor(HInstance, MAKEINTRESOURCE(IDC_DRAGCOPYEFFECT)));
                return S_OK;
            }
        }
        DragFromPluginFSEffectIsFromPlugin = FALSE;
        LastEffect = dwEffect;
        return DRAGDROP_S_USEDEFAULTCURSORS;
    }

    STDMETHOD(QueryContinueDrag)
    (BOOL fEscapePressed, DWORD grfKeyState)
    {
        DWORD mb = grfKeyState & (MK_LBUTTON | MK_RBUTTON);
        if (mb == 0)
            return DRAGDROP_S_DROP;
        if (MouseButton == -1)
            MouseButton = mb;
        if (fEscapePressed || MouseButton != mb)
            return DRAGDROP_S_CANCEL;
        return S_OK;
    }
};

//*****************************************************************************
//
// CImpDropTarget
//
// calls defined callbacks to obtain drop target (directory),
// drop notification or ESC,
// leaves the rest of the operations to the system IDropTarget object from IShellFolder

// record used in data for copy and move callback
struct CCopyMoveRecord
{
    std::wstring FileName;
    std::optional<std::wstring> MapName;

    CCopyMoveRecord(const wchar_t* fileName, const wchar_t* mapName) noexcept;
    bool IsValid() const { return Valid; }

private:
    bool Valid;
};

// data for copy and move callback
class CCopyMoveData : public TIndirectArray<CCopyMoveRecord>
{
public:
    BOOL MakeCopyOfName; // TRUE if it should try "Copy of..." when target already exists

public:
    CCopyMoveData(int base, int delta) : TIndirectArray<CCopyMoveRecord>(base, delta)
    {
        MakeCopyOfName = FALSE;
    }
};

// callback for copy and move operations, handles destruction of 'data'
typedef BOOL (*CDoCopyMove)(BOOL copy, const wchar_t* targetDir,
                            CCopyMoveData* data, void* param);

// callback for drag&drop operations; 'copy' is TRUE/FALSE (copy/move), 'toArchive' is TRUE/FALSE
// (to archive/FS), 'archiveOrFSName' (may be NULL if the info should be obtained from the panel)
// is the archive file name or FS-name, 'archivePathOrUserPart' is a path in the archive or FS
// user-part path, 'data' contains description of source files/dirs, the function handles destruction
// of the 'data' object, 'param' is the parameter passed to CImpDropTarget constructor
typedef void (*CDoDragDropOper)(BOOL copy, BOOL toArchive, const wchar_t* archiveOrFSName,
                                const wchar_t* archivePathOrUserPart, CDragDropOperData* data,
                                void* param);

// callback that returns the UTF-16 target directory for point 'pt'
typedef const wchar_t* (*CGetCurDir)(POINTL& pt, void* param, DWORD* pdwEffect, BOOL rButton,
                                     BOOL& isTgtFile, DWORD keyState, int& tgtType, int srcType);

// callback notifying end of drop operation, drop == FALSE on ESC
typedef void (*CDropEnd)(BOOL drop, BOOL shortcuts, void* param, BOOL ownRutine,
                         BOOL isFakeDataObject, int tgtType);

// callback for query before completing the operation (drop)
typedef BOOL (*CConfirmDrop)(DWORD& effect, DWORD& defEffect, DWORD& grfKeyState);

// callback notifying mouse enter/leave of target
typedef void (*CEnterLeaveDrop)(BOOL enter, void* param);

// callback that allows use of our routines for copy/move
typedef BOOL (*CUseOwnRutine)(IDataObject* pDataObject);

// callback for determining default drop effect when dragging FS to FS
typedef void (*CGetFSToFSDropEffect)(const wchar_t* srcFSPath, const wchar_t* tgtFSPath,
                                     DWORD allowedEffects, DWORD keyState,
                                     DWORD* dropEffect, void* param);

enum CIDTTgtType
{
    idtttWindows,          // files/dirs from Windows path to Windows path
    idtttArchive,          // files/dirs from Windows path to archive
    idtttPluginFS,         // files/dirs from Windows path to FS
    idtttArchiveOnWinPath, // archiv na windowsove ceste (drop=pack to archive)
    idtttFullPluginFSPath, // FS to FS
};

class CImpDropTarget : public IDropTarget
{
private:
    long RefCount;
    HWND OwnerWindow;
    IDataObject* OldDataObject;
    BOOL OldDataObjectIsFake;
    int OldDataObjectIsSimple;                 // -1 (unknown value), TRUE/FALSE = is/is not simple (all names on one path)
    int OldDataObjectSrcType;                  // 0 (unknown type), 1/2 = archive/FS
    std::wstring OldDataObjectSrcFSPath; // only for FS type: source FS path

    CDoCopyMove DoCopyMove;
    void* DoCopyMoveParam;

    CDoDragDropOper DoDragDropOper;
    void* DoDragDropOperParam;

    CGetCurDir GetCurDir;
    void* GetCurDirParam;

    CDropEnd DropEnd;
    void* DropEndParam;

    CConfirmDrop ConfirmDrop;
    BOOL* ConfirmDropEnable;

    int TgtType; // values see CIDTTgtType; idtttWindows also for archives and FS without ability to drop current dataobject
    IDropTarget* CurDirDropTarget;
    std::wstring CurDir;

    CEnterLeaveDrop EnterLeaveDrop;
    void* EnterLeaveDropParam;

    BOOL RButton; // action by right mouse button?

    CUseOwnRutine UseOwnRutine;

    DWORD LastEffect; // last effect found in DragEnter or DragOver (-1 => invalid)

    CGetFSToFSDropEffect GetFSToFSDropEffect;
    void* GetFSToFSDropEffectParam;

public:
    CImpDropTarget(HWND ownerWindow, CDoCopyMove doCopyMove, void* doCopyMoveParam,
                   CGetCurDir getCurDir, void* getCurDirParam, CDropEnd dropEnd,
                   void* dropEndParam, CConfirmDrop confirmDrop, BOOL* confirmDropEnable,
                   CEnterLeaveDrop enterLeaveDrop, void* enterLeaveDropParam,
                   CUseOwnRutine useOwnRutine, CDoDragDropOper doDragDropOper,
                   void* doDragDropOperParam, CGetFSToFSDropEffect getFSToFSDropEffect,
                   void* getFSToFSDropEffectParam)
    {
        RefCount = 1;
        OwnerWindow = ownerWindow;
        DoCopyMove = doCopyMove;
        DoCopyMoveParam = doCopyMoveParam;
        DoDragDropOper = doDragDropOper;
        DoDragDropOperParam = doDragDropOperParam;
        GetCurDir = getCurDir;
        GetCurDirParam = getCurDirParam;
        TgtType = idtttWindows;
        CurDirDropTarget = NULL;
        DropEnd = dropEnd;
        DropEndParam = dropEndParam;
        OldDataObject = NULL;
        OldDataObjectIsFake = FALSE;
        OldDataObjectIsSimple = -1; // unknown value
        OldDataObjectSrcType = 0;   // unknown type
        OldDataObjectSrcFSPath.clear();
        ConfirmDrop = confirmDrop;
        ConfirmDropEnable = confirmDropEnable;
        RButton = FALSE;
        EnterLeaveDrop = enterLeaveDrop;
        EnterLeaveDropParam = enterLeaveDropParam;
        UseOwnRutine = useOwnRutine;
        LastEffect = -1;
        GetFSToFSDropEffect = getFSToFSDropEffect;
        GetFSToFSDropEffectParam = getFSToFSDropEffectParam;
    }
    virtual ~CImpDropTarget()
    {
        if (RefCount != 0)
            TRACE_E("Preliminary destruction of this object.");
        if (CurDirDropTarget != NULL)
            CurDirDropTarget->Release();
    }

    void SetDirectory(const wchar_t* path, DWORD grfKeyState, POINTL pt,
                      DWORD* effect, IDataObject* dataObject, BOOL tgtIsFile, int tgtType);
    BOOL TryCopyOrMove(BOOL copy, IDataObject* pDataObject, UINT CF_FileMapA,
                       UINT CF_FileMapW, BOOL cfFileMapA, BOOL cfFileMapW);
    BOOL ProcessClipboardData(BOOL copy, const std::vector<std::wstring>& paths,
                              const std::vector<std::wstring>* mappedNames);

    STDMETHOD(QueryInterface)
    (REFIID, void FAR * FAR*);
    STDMETHOD_(ULONG, AddRef)
    (void) { return ++RefCount; }
    STDMETHOD_(ULONG, Release)
    (void)
    {
        if (--RefCount == 0)
        {
            delete this;
            return 0; // nesmime sahnout do objektu, uz neexistuje
        }
        return RefCount;
    }

    STDMETHOD(DragEnter)
    (IDataObject* pDataObject, DWORD grfKeyState,
     POINTL pt, DWORD* pdwEffect);
    STDMETHOD(DragOver)
    (DWORD grfKeyState, POINTL pt, DWORD* pdwEffect);
    STDMETHOD(DragLeave)
    ();
    STDMETHOD(Drop)
    (IDataObject* pDataObject, DWORD grfKeyState, POINTL pt,
     DWORD* pdwEffect);
};

struct IShellFolder;
struct IContextMenu;
struct IContextMenu2;

class CMenuNew
{
protected:
    IContextMenu2* Menu2; // menu-interface 2
    HMENU Menu;           // submenu New
    HMENU NewSubmenu;     // borrowed child when Menu contains the entire background menu

public:
    CMenuNew() { Init(); }
    ~CMenuNew() { Release(); }

    void Init()
    {
        Menu2 = NULL;
        Menu = NULL;
        NewSubmenu = NULL;
    }

    void Set(IContextMenu2* menu2, HMENU menu, HMENU newSubmenu)
    {
        if (menu == NULL)
            return; // is-not-set
        Menu2 = menu2;
        Menu = menu;
        NewSubmenu = newSubmenu;
    }

    BOOL MenuIsAssigned() { return Menu != NULL; }

    HMENU GetMenu() { return Menu; }
    BOOL IsNewCommand(UINT command) const;
    IContextMenu2* GetMenu2() { return Menu2; }

    void Release();
    void ReleaseBody();
};

//
//*****************************************************************************
// CTextDataObject
//

class CTextDataObject : public IDataObject
{
private:
    long RefCount;
    HGLOBAL Data;
    HGLOBAL UnicodeData;

public:
    CTextDataObject(HGLOBAL data)
    {
        RefCount = 1;
        Data = data;
        UnicodeData = NULL;
    }
    CTextDataObject(HGLOBAL data, BOOL unicodeText)
    {
        RefCount = 1;
        Data = unicodeText ? NULL : data;
        UnicodeData = unicodeText ? data : NULL;
    }
    virtual ~CTextDataObject()
    {
        if (RefCount != 0)
            TRACE_E("Preliminary destruction of this object.");
        if (Data != NULL)
            NOHANDLES(GlobalFree(Data));
        if (UnicodeData != NULL)
            NOHANDLES(GlobalFree(UnicodeData));
    }

    STDMETHOD(QueryInterface)
    (REFIID, void FAR * FAR*);
    STDMETHOD_(ULONG, AddRef)
    (void) { return ++RefCount; }
    STDMETHOD_(ULONG, Release)
    (void)
    {
        if (--RefCount == 0)
        {
            delete this;
            return 0; // nesmime sahnout do objektu, uz neexistuje
        }
        return RefCount;
    }

    STDMETHOD(GetData)
    (FORMATETC* formatEtc, STGMEDIUM* medium);

    STDMETHOD(GetDataHere)
    (FORMATETC* pFormatetc, STGMEDIUM* pmedium)
    {
        return E_NOTIMPL;
    }

    STDMETHOD(QueryGetData)
    (FORMATETC* formatEtc)
    {
        if (formatEtc == NULL)
            return E_INVALIDARG;
        if ((formatEtc->cfFormat == CF_TEXT || formatEtc->cfFormat == CF_UNICODETEXT) &&
            (formatEtc->tymed & TYMED_HGLOBAL))
        {
            return S_OK;
        }
        return (formatEtc->tymed & TYMED_HGLOBAL) ? DV_E_FORMATETC : DV_E_TYMED;
    }

    STDMETHOD(GetCanonicalFormatEtc)
    (FORMATETC* pFormatetcIn, FORMATETC* pFormatetcOut)
    {
        return E_NOTIMPL;
    }

    STDMETHOD(SetData)
    (FORMATETC* pFormatetc, STGMEDIUM* pmedium, BOOL fRelease)
    {
        return E_NOTIMPL;
    }

    STDMETHOD(EnumFormatEtc)
    (DWORD dwDirection, IEnumFORMATETC** ppenumFormatetc)
    {
        return E_NOTIMPL;
    }

    STDMETHOD(DAdvise)
    (FORMATETC* pFormatetc, DWORD advf, IAdviseSink* pAdvSink,
     DWORD* pdwConnection)
    {
        return E_NOTIMPL;
    }

    STDMETHOD(DUnadvise)
    (DWORD dwConnection)
    {
        return OLE_E_ADVISENOTSUPPORTED;
    }

    STDMETHOD(EnumDAdvise)
    (IEnumSTATDATA** ppenumAdvise)
    {
        return OLE_E_ADVISENOTSUPPORTED;
    }
};

// release CopyMoveData
void DestroyCopyMoveData(CCopyMoveData* data);
