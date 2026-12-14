// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

//****************************************************************************
//
// InitializeGraphics
//
// Initializes shared GDI objects used for Salamander operation.
// Called before opening the main window with firstRun==TRUE, colorsOnly==FALSE,
// and fonts==TRUE.
//
// If the colors or system settings change while the application is running,
// the function is called with the parameter firstRun==FALSE
//

BOOL InitializeGraphics(BOOL colorsOnly);
void ReleaseGraphics(BOOL colorsOnly);

// initialization of objects that do not change with color or resolution changes
BOOL InitializeConstGraphics();
void ReleaseConstGraphics();

class CMenuPopup;

//
// ****************************************************************************

class CFilesArray : public TDirectArray<CFileData>
{
protected:
    BOOL DeleteData; // should destructors of removed elements be called?

public:
    // j.r. is increasing the delta to 800 because when entering larger directories (several thousand files)
    // Enlarge() starts to really eat CPU according to the profiler
    CFilesArray(int base = 200, int delta = 800) : TDirectArray<CFileData>(base, delta) { DeleteData = TRUE; }
    ~CFilesArray() { Destroy(); }

    void SetDeleteData(BOOL deleteData) { DeleteData = deleteData; }

    void DestroyMembers()
    {
        if (DeleteData)
            TDirectArray<CFileData>::DestroyMembers();
        else
            TDirectArray<CFileData>::DetachMembers();
    }

    void Destroy()
    {
        if (!DeleteData)
            DetachMembers();
        TDirectArray<CFileData>::Destroy();
    }

    void Delete(int index)
    {
        if (DeleteData)
            TDirectArray<CFileData>::Delete(index);
        else
            TDirectArray<CFileData>::Detach(index);
    }

    virtual void CallDestructor(CFileData& member)
    {
#ifdef _DEBUG
        if (!DeleteData)
            TRACE_E("Unexpected situation in CFilesArray::CallDestructor()");
#endif // _DEBUG
        // Name is wide now and NameW is gone (P1.3): there is no second
        // wide name to free. The allocator is unchanged - these still come from
        // Salamander's heap via the one-allocator rule CFileData documents.
        free(member.Name);
        if (member.DosName != NULL)
            free(member.DosName);
    }
};

//****************************************************************************
//
// CNames
//
// array of allocated strings, can be sorted alphabetically and then searched
// (by interval halving)
//

class CNames
{
protected:
    TDirectArray<wchar_t*> Dirs;
    TDirectArray<wchar_t*> Files;
    BOOL CaseSensitive;
    BOOL NeedSort; // guard for proper class usage

public:
    CNames();
    ~CNames();

    // clears and deallocates both arrays
    void Clear();

    // sets the behavior of the Sort and Contains methods; if caseSensitive == TRUE,
    // names differing only in letter case will be distinguished
    void SetCaseSensitive(BOOL caseSensitive);

    // copies the content of 'name' into its own buffer
    // adds it to the list (to Dirs if 'nameIsDir' is TRUE, otherwise to Files)
    // returns TRUE on success, otherwise FALSE
    BOOL Add(BOOL nameIsDir, const wchar_t* name);

    // sorts the Dirs and Files lists so that Contains() can be called;
    void Sort();

    // returns TRUE if the name specified through 'nameIsDir' and 'name' is present in one
    // of the arrays; if 'foundOnIndex' is not NULL, it returns the index where the item was found
    BOOL Contains(BOOL nameIsDir, const wchar_t* name, int* foundOnIndex = NULL);

    // returns the total number of stored names
    int GetCount() { return Dirs.Count + Files.Count; }
    // returns the number of stored directories
    int GetDirsCount() { return Dirs.Count; }
    // returns the number of stored files
    int GetFilesCount() { return Files.Count; }

    // loads the list of names from the text on the clipboard; Dirs will stay empty, everything goes into Files
    // hWindow is for OpenClipboard (not sure whether it is necessary)
    BOOL LoadFromClipboard(HWND hWindow);
};

//
// ****************************************************************************

class CPathHistoryItem
{
protected:
    int Type;                             // type: 0 is a disk, 1 is an archive, 2 is FS
    // One value each. These were ANSI mirrors with wide twins beside
    // them; both halves of every pair were already wide, so the twins were duplicates
    // and the constructor was normalizing the same path twice.
    std::wstring PathOrArchiveOrFSName;   // disk path or archive name or FS name
    std::wstring ArchivePathOrFSUserPart; // path in an archive or the user part of an FS path
    HICON HIcon;                          // icon corresponding to the path (may be NULL); the icon will be destroyed in the destructor
    CPluginFSInterfaceAbstract* PluginFS; // only for Type==2: the last used interface for the FS path

    int TopIndex;      // top index at the time the panel state was saved
    std::wstring FocusedName; // focused item at the time the panel state was saved

public:
    CPathHistoryItem(int type, const wchar_t* pathOrArchiveOrFSName,
                     const wchar_t* archivePathOrFSUserPart, HICON hIcon,
                     CPluginFSInterfaceAbstract* pluginFS);
    ~CPathHistoryItem();

    // change of top index and focused name (repeated addition of one path to the history)
    void ChangeData(int topIndex, const wchar_t* focusedName);

    std::wstring GetPath() const;
    HICON GetIcon();
    BOOL Execute(CFilesWindow* panel); // returns TRUE if the change succeeded (FALSE - stays in place)

    BOOL IsTheSamePath(CPathHistoryItem& item, CPluginFSInterfaceEncapsulation* curPluginFS); // returns TRUE when paths match (each type compares differently)

    friend class CPathHistory;
};

class CPathHistory
{
protected:
    TIndirectArray<CPathHistoryItem> Paths;
    int ForwardIndex;            // -1 means 0 items for forward; otherwise, from this index
                                 // to the end of the Paths array is forward
    BOOL Lock;                   // is the object "locked" (changes are unwelcome - used by Execute - we
                                 // do not store our panel path changes... (interrupting history would be inappropriate)
    BOOL DontChangeForwardIndex; // TRUE = ForwardIndex must stay at -1 (pure backward)
    CPathHistoryItem* NewItem;   // allocated if Lock is raised during AddPathUnique (for later processing)

public:
    CPathHistory(BOOL dontChangeForwardIndex = FALSE);
    ~CPathHistory();

    // clears all history entries
    void ClearHistory();

    // replaces this history with a copy of 'other' (Duplicate Tab)
    void CopyFrom(CPathHistory& other);

    // Stage an append without changing cursor/items. A locked Back/Forward or
    // same-path request produces no item. Commit transfers ownership without allocation.
    std::unique_ptr<CPathHistoryItem> PreparePath(int type, const wchar_t* primary, const wchar_t* secondary,
        CPluginFSInterfaceAbstract* fs = nullptr, CPluginFSInterfaceEncapsulation* current = nullptr);
    void CommitPreparedPath(std::unique_ptr<CPathHistoryItem> item) noexcept;

    // adds a path to the history. The wide-twin arguments that used to
    // ride alongside these are gone: the item holds one wide value, and Execute() replays
    // it through ChangePathToDisk / ChangePathToArchive unconditionally.
    void AddPath(int type, const wchar_t* pathOrArchiveOrFSName, const wchar_t* archivePathOrFSUserPart,
                 CPluginFSInterfaceAbstract* pluginFS, CPluginFSInterfaceEncapsulation* curPluginFS);

    // adds a path to the history only if the path is not already present (see Alt+F12; for FS it overwrites pluginFS with the newest one)
    void AddPathUnique(int type, const wchar_t* pathOrArchiveOrFSName, const wchar_t* archivePathOrFSUserPart,
                       HICON hIcon, CPluginFSInterfaceAbstract* pluginFS,
                       CPluginFSInterfaceEncapsulation* curPluginFS);

    // changes the data (top index and focused name) of the current path only if the given path
    // matches the current path in the history
    void ChangeActualPathData(int type, const wchar_t* pathOrArchiveOrFSName,
                              const wchar_t* archivePathOrFSUserPart,
                              CPluginFSInterfaceAbstract* pluginFS,
                              CPluginFSInterfaceEncapsulation* curPluginFS,
                              int topIndex, const wchar_t* focusedName);

    // deletes the current path from the history only if the given path matches the current
    // path in the history
    void RemoveActualPath(int type, const wchar_t* pathOrArchiveOrFSName,
                          const wchar_t* archivePathOrFSUserPart,
                          CPluginFSInterfaceAbstract* pluginFS,
                          CPluginFSInterfaceEncapsulation* curPluginFS);

    // populates the menu with items
    // IDs will start from one and correspond to the index parameter when calling the Execute() method
    void FillBackForwardPopupMenu(CMenuPopup* popup, BOOL forward);

    // populates the menu with items
    // IDs will start from firstID. When calling Execute they need to be offset so that the first has the value 1.
    // maxCount - maximum number of items to add; -1 - all available (separator is not counted)
    // separator - if the menu contains at least one item, a separator is inserted above it
    void FillHistoryPopupMenu(CMenuPopup* popup, DWORD firstID, int maxCount, BOOL separator);

    // called when closing an FS - the history stores FS interfaces that need to be NULLed after closing
    // (so there is no accidental match just because the FS interface was allocated at the same address)
    void ClearPluginFSFromHistory(CPluginFSInterfaceAbstract* fs);

    // index of the selected item in the forward/backward menu (indexed: forward from one, backward from two)
    void Execute(int index, BOOL forward, CFilesWindow* panel, BOOL allItems = FALSE, BOOL removeItem = FALSE);

    BOOL HasForward() { return ForwardIndex != -1; }
    BOOL HasBackward()
    {
        int count = (ForwardIndex == -1) ? Paths.Count : ForwardIndex;
        return count > 1;
    }
    BOOL HasPaths() { return Paths.Count > 0; }

    void SaveToRegistry(HKEY hKey, const wchar_t* name, BOOL onlyClear);
    void LoadFromRegistry(HKEY hKey, const wchar_t* name);
};

//*****************************************************************************
//
// CFileHistoryItem, CFileHistory
//
// Holds a list of files on which the user invoked View or Edit.
//

enum CFileHistoryItemTypeEnum
{
    fhitView,
    fhitEdit,
    fhitOpen,
};

class CFileHistoryItem
{
protected:
    CFileHistoryItemTypeEnum Type; // how the file was accessed
    DWORD HandlerID;               // viewer/editor ID for repeating the action
    HICON HIcon;                   // icon associated with the file
    // One name. The wide twin that used to sit here only confirmed the
    // dedup check in Equal(), and Execute() still replayed through the narrow half - that
    // deferred improvement lands with the collapse rather than after it.
    std::wstring FileName; // file name

public:
    CFileHistoryItem(CFileHistoryItemTypeEnum type, DWORD handlerID, const wchar_t* fileName);
    ~CFileHistoryItem();

    BOOL IsGood() { return !FileName.empty(); }

    // returns TRUE if the object was constructed from the specified data. The compare is
    // exact now: the CP_ACP mirror collision it used to need a wide confirmation for cannot
    // happen when the stored name is wide.
    BOOL Equal(CFileHistoryItemTypeEnum type, DWORD handlerID, const wchar_t* fileName);

    BOOL Execute();

    friend class CFileHistory;
};

class CFileHistory
{
protected:
    TIndirectArray<CFileHistoryItem> Files; // items with a smaller index are newer

public:
    CFileHistory();

    // removes all history items
    void ClearHistory();

    // searches the history and, if it does not find the item being added, inserts it at the top
    // if the item already exists, it will be pulled to the top position
    BOOL AddFile(CFileHistoryItemTypeEnum type, DWORD handlerID, const wchar_t* fileName);

    // populates the menu with items
    // IDs will start from one and correspond to the index parameter when calling the Execute() method
    BOOL FillPopupMenu(CMenuPopup* popup);

    // index of the selected item in the menu (indexed from one)
    BOOL Execute(int index);

    // does the history hold any item?
    BOOL HasItem();
};

//****************************************************************************
//
// CColumn
//

class CPluginDataInterfaceAbstract;

// this set of variables is used for Salamander`s column internal callbacks
// the plugin receives pointers to these pointers
extern const CFileData* TransferFileData;                     // pointer to the data used to draw the column
extern int TransferIsDir;                                     // 0 (file), 1 (directory), 2 (up-dir)
extern wchar_t TransferBuffer[TRANSFER_BUFFER_MAX]; // wide: the panel column transfer buffer              // pointer to an array with TRANSFER_BUFFER_MAX characters that serves as the return value
extern int TransferLen;                                       // number of returned characters
extern DWORD TransferRowData;                                 // user data, bits 0x00000001 to 0x00000080 are reserved for Salamander
extern CPluginDataInterfaceAbstract* TransferPluginDataIface; // plugin data interface of the panel in which the item is drawn (belongs to TransferFileData->PluginData)
extern DWORD TransferActCustomData;                           // column CustomData for which text is obtained (for which the callback is invoked) // FIXME_X64 - too small for a pointer, is it ever needed?

// if the extension was already looked up in Associations, the search result is stored here
extern int TransferAssocIndex; // -2 not searched yet, -1 not present, >=0 valid index

// functions for filling Salamander standard columns
void WINAPI InternalGetDosName();
void WINAPI InternalGetSize();
void WINAPI InternalGetType();
void WINAPI InternalGetDate();
void WINAPI InternalGetDateOnlyForDisk();
void WINAPI InternalGetTime();
void WINAPI InternalGetTimeOnlyForDisk();
void WINAPI InternalGetAttr();
void WINAPI InternalGetDescr();

// function to get the index of simple icons for FS with custom icons (pitFromPlugin)
int WINAPI InternalGetPluginIconIndex();

//****************************************************************************
//
// CViews
//

#define STANDARD_COLUMNS_COUNT 9 // number of standard columns for the view
#define VIEW_TEMPLATES_COUNT 10
// column Name is always visible and if the flag VIEW_SHOW_EXTENSION is not set, it also contains the extension
#define VIEW_SHOW_EXTENSION 0x00000001
#define VIEW_SHOW_DOSNAME 0x00000002
#define VIEW_SHOW_SIZE 0x00000004
#define VIEW_SHOW_TYPE 0x00000008
#define VIEW_SHOW_DATE 0x00000010
#define VIEW_SHOW_TIME 0x00000020
#define VIEW_SHOW_ATTRIBUTES 0x00000040
#define VIEW_SHOW_DESCRIPTION 0x00000080

// structure for defining a single standard column
struct CColumDataItem
{
    DWORD Flag;
    int NameResID;
    int DescResID;
    FColumnGetText GetText;
    unsigned SupportSorting : 1;
    unsigned LeftAlignment : 1;
    unsigned ID : 4;
};

// definition of standard columns
CColumDataItem* GetStdColumn(int i, BOOL isDisk);

//****************************************************************************
//
// CViewTemplate, CViewTemplates
//
// Serves as a template for panel views. Determines the visibility of columns
// in individual views. The templates are shared by both panels. They do not contain
// data that depend on the panel (except for column widths and elasticity).
//

struct CColumnConfig
{
    unsigned LeftWidth : 16;
    unsigned RightWidth : 16;
    unsigned LeftFixedWidth : 1;
    unsigned RightFixedWidth : 1;
};

struct CViewTemplate
{
    DWORD Mode;               // view display mode (tree/brief/detailed)
    std::wstring Name;        // name under which the view will appear in the configuration/menu;
                              // empty means the view is not defined
    DWORD Flags;              // visibility of Salamander`s standard columns
                              // VIEW_SHOW_xxxx

    CColumnConfig Columns[STANDARD_COLUMNS_COUNT]; // stores widths and elasticity of columns

    BOOL LeftSmartMode;  // smart mode for the left panel (only the elastic Name column: the column narrows so a horizontal scrollbar is not needed)
    BOOL RightSmartMode; // smart mode for the right panel (only the elastic Name column: the column narrows so a horizontal scrollbar is not needed)
};

class CViewTemplates
{
public:
    // the first views cannot be moved or deleted; they can, however, be renamed
    // the Mode variable is fixed for all ten views and cannot be changed
    CViewTemplate Items[VIEW_TEMPLATES_COUNT];

public:
    CViewTemplates();

    BOOL IsValidIndex(int index) const;
    int NormalizeIndex(int index) const;

    // sets the attributes
    void Set(DWORD index, DWORD viewMode, const wchar_t* name, DWORD flags, BOOL leftSmartMode, BOOL rightSmartMode);
    void Set(DWORD index, const wchar_t* name, DWORD flags, BOOL leftSmartMode, BOOL rightSmartMode);

    BOOL SwapItems(int index1, int index2); // swaps two items in the array
    BOOL CleanName(std::wstring& name); // trims spaces and returns TRUE if name is ok

    std::wstring SaveColumns(const CColumnConfig* columns);             // convert the array to a string
    void LoadColumns(CColumnConfig* columns, const std::wstring& value); // and back again

    BOOL Save(HKEY hKey); // saves the entire array
    BOOL Load(HKEY hKey); // loads the entire array

    void Load(CViewTemplates& source)
    {
        std::copy(std::begin(source.Items), std::end(source.Items), std::begin(Items));
    }
};

//****************************************************************************
//
// CDynamicStringImp
//
// dynamically created string - reallocates itself as needed (current requirement + 100 characters)

class CDynamicStringImp : public CDynamicString
{
public:
    wchar_t* Text;
    int Allocated;
    int Length;

public:
    CDynamicStringImp()
    {
        Allocated = 0;
        Length = 0;
        Text = NULL;
    }
    ~CDynamicStringImp()
    {
        if (Text != NULL)
            free(Text);
    }

    // detaches the data from the object (so the buffer is not deallocated in the object's destructor)
    void DetachData();

    // returns TRUE if the string 'str' of length 'len' was successfully appended; if 'len' is -1,
    // 'len' is determined as "strlen(str)" (addition without the trailing zero); if 'len' is -2,
    // 'len' is determined as "strlen(str)+1" (addition including the trailing zero)
    virtual BOOL WINAPI Add(const wchar_t* str, int len = -1);
};

//****************************************************************************
//
// CTruncatedString
//
// String constructed based on str="xxxx "%s" xxxx" and subStr="data.txt".
// The substring will be trimmed if necessary according to the size of the dialog/message box.
//

class CTruncatedString
{
protected:
    // One representation. `std::string Text` and `std::string TruncatedText`
    // sat beside these as a CP_ACP mirror, discriminated by a UseWideText flag that the only
    // setter (SetW) always set TRUE - so the narrow half was written, never read, and the
    // narrow arm of TruncateText had not run since the mirror was introduced.
    std::wstring TextW; // complete text
    int SubStrIndex; // index of the first character of the truncatable substring; -1 if it does not exist
    int SubStrLen;   // number of characters in the substring

    std::wstring TruncatedTextW; // truncated form of the text (if truncation was needed)
    BOOL HasTruncated;           // TRUE if TruncatedTextW contains valid data

public:
    CTruncatedString();
    ~CTruncatedString();

    // performs a copy
    BOOL CopyFrom(const CTruncatedString* src);

    // the contents of the variable str will be copied into the allocated Text buffer
    // if subStr is not NULL, its contents will be inserted into str via sprintf
    // it is assumed that str contains the %s format string
    // The narrow Set() is gone. Its declaration had already been widened
    // into an exact twin of SetW, and every string it produced was invisible: CMessageBox
    // reads Text.GetW() unconditionally (no IsWide() fallback), which Set() left empty --
    // three blank dialog bodies were fixed one at a time before the cause was removed.
    BOOL SetW(const wchar_t* str, const wchar_t* subStr);

    // the string will be truncated according to the size of the window specified by ctrlID
    // if the variable forMessageBox is set, the substring will be shortened so that
    // the message box does not exceed the screen boundaries
    BOOL TruncateText(HWND hWindow, BOOL forMessageBox = FALSE);

    // returns the truncated version of the text (if truncation was needed)
    const wchar_t* Get();
    const wchar_t* GetW();
    // Escape only the inserted filename after truncation; retain template mnemonics.
    std::wstring GetForPrefixControl();
    // IsWide() is gone - it could only ever answer TRUE. Its callers each had
    // an if/else whose two arms did the same thing; see dialogs_file_transforms.cpp.

    // returns TRUE if the string can be truncated
    BOOL NeedTruncate() { return SubStrIndex != -1; }
};

//****************************************************************************
//
// CShares
//
// list of shared directories

// Wide is the STORAGE here, not a sibling bolted on.
//
// `NetShareEnum` is a Unicode-only API - SHARE_INFO_502's netname/path/remark are
// LPWSTR and always have been. This data therefore arrives from the OS already wide,
// and CShares::Refresh() was narrowing it on ingestion through a bare
// WideCharToMultiByte(CP_ACP, 0, ...): best-fit ON, no lossy check, no failure path.
// So the long-standing note that "CShares is ANSI-only" had it backwards - nothing
// about this data was ever narrow; Sally was throwing the wide form away at the door.
//
// The second copy is GONE. It was described here as "the ANSI mirrors,
// kept only while the consumers migrate" - but a later sweep widened its members to
// wchar_t* without touching its construction, so it was being built by narrowing to
// CP_ACP and back. Its only reader was CShares::GetItem, which had no callers left.
struct CSharesItem
{
    std::wstring LocalPathW;  // local path of the shared resource
    std::wstring RemoteNameW; // name of the shared resource
    std::wstring CommentW;    // optional description of the shared resource
    size_t LocalNameOffsetW;  // offset into LocalPathW of the share directory's own name;
                              // 0 for a root path, where the name IS the whole path

    CSharesItem(const wchar_t* localPath, const wchar_t* remoteName, const wchar_t* comment);
    ~CSharesItem();

    void Cleanup(); // resets the item to empty

    const wchar_t* GetLocalNameW() const { return LocalPathW.c_str() + LocalNameOffsetW; }

    // the constructor leaves LocalPathW empty on every rejected/failed path
    BOOL IsGood() { return !LocalPathW.empty(); }
};

class CShares
{
protected:
    CRITICAL_SECTION CS;                // section used to synchronize object data
    TIndirectArray<CSharesItem> Data;   // list of shares
    TIndirectArray<CSharesItem> Wanted; // list of references into Data interesting for searching
    BOOL SubsetOnly;

public:
    CShares(BOOL subsetOnly = TRUE); // subsetOnly means that "special" shares will not be added
                                     // we could also skip filling Comment, but that is probably minimal harm
    ~CShares();

    void Refresh(); // reload shares from the system

    // The ANSI overloads are GONE. The note that used to stand here
    // justified them as re-widening their argument before calling the W form - but the
    // type sweep had already left them declared IDENTICALLY to their twins, so they were
    // duplicates, not conversions. Every caller now passes wide data it already had.

    // prepares for use by SearchW(); 'path' is the path where we care about shares ("" = this_computer)
    void PrepareSearchW(const wchar_t* path);

    // returns TRUE if 'path' from PrepareSearchW has a shared subdirectory (or root) named 'name'
    BOOL SearchW(const wchar_t* name);

    // returns TRUE if 'path' is the shared directory or its subdirectory
    // if no such share was found, returns FALSE
    // call without PrepareSearchW; scans all shares linearly
    // WARNING! not optimized for speed like PrepareSearchW/SearchW
    BOOL GetUNCPathW(const wchar_t* path, std::wstring& uncPath);

    // returns the number of shared directories
    int GetCount() { return Data.Count; }

    // returns information about a specific item; localPath, remoteName or comment
    // may contain NULL and will then not be returned
    BOOL GetItemW(int index, const wchar_t** localPath, const wchar_t** remoteName, const wchar_t** comment);

protected:
    // returns TRUE if it finds 'name' in Wanted + its 'index', otherwise FALSE + the 'index' where to insert
    BOOL GetWantedIndexW(const wchar_t* name, int& index);
};

class CSalamanderHelp : public CWinLibHelp
{
public:
    virtual void OnHelp(HWND hWindow, UINT helpID, HELPINFO* helpInfo,
                        BOOL ctrlPressed, BOOL shiftPressed);
    virtual void OnContextMenu(HWND hWindow, WORD xPos, WORD yPos);
};

extern CSalamanderHelp SalamanderHelp;

//****************************************************************************
//
// CLanguage
//

// One of the languages built into sally.exe (see common/BuiltinLanguages.h).
class CLanguage
{
public:
    LANGID LanguageID = 0;
    std::wstring Tag;         // BCP-47, e.g. "cs-CZ"; also the Configuration\Language value
    std::wstring DisplayName;   // the language's own name, e.g. "Čeština (Česko)"

    // translation credits, read from the language's own IDS_LANGMETA_xxx strings
    std::wstring Author;
    std::wstring Web;
    std::wstring Comment;

public:
    // FALSE if 'languageID' is not a built-in language; 'module' NULL = sally.exe
    BOOL Init(LANGID languageID, HMODULE module = NULL);
};

//*****************************************************************************
//
// CSystemPolicies
//
// Information is loaded when Salamander starts and adjusts certain properties
// and features of the program.
//

class CSystemPolicies
{
private:
    DWORD NoRun;
    DWORD NoDrives;
    // DWORD NoViewOnDrive;
    DWORD NoFind;
    DWORD NoShellSearchButton;
    DWORD NoNetHood;
    // DWORD NoEntireNetwork;
    // DWORD NoComputersNearMe;
    DWORD NoNetConnectDisconnect;
    DWORD RestrictRun;
    DWORD DisallowRun;
    DWORD NoDotBreakInLogicalCompare;
    TDirectArray<wchar_t*> RestrictRunList;
    TDirectArray<wchar_t*> DisallowRunList;

public:
    CSystemPolicies();
    ~CSystemPolicies();

    // retrieves settings from the registry
    void LoadFromRegistry();

    // If your application has a "run" function that allows a user to start a program
    // by typing in its name and path in a dialog, then your application must disable
    // that functionality when this policy is enabled
    //
    // 0 - The policy is disabled or not configured. The Run command appears.
    // 1 - The policy is enabled. The Run command is removed.
    DWORD GetNoRun() { return NoRun; }

    // Your application must hide any drives that are hidden by the system when this
    // policy is enabled; this includes any buttons, menu options, icons, or any other
    // visual representation of drives in your application. This does not preclude the
    // user from accessing drives by manually entering drive letters in dialogs
    //
    // 0x00000000 - Do not restrict drives. All drives appear.
    // 0x00000001 - Restrict A drive only.
    // 0x00000002 - Restrict B drive only.
    // ....
    // 0x0000000F - Restrict A, B, C, and D drives only.
    // ....
    // 0x03FFFFFF - Restrict all drives.
    DWORD GetNoDrives() { return NoDrives; }

    // When a drive is represented in the value of this entry, users cannot view the
    // contents of the selected drives in Computer or Windows Explorer. Also, they
    // cannot use the Run dialog box, the Map Network Drive dialog box, or the Dir command
    // to view the directories on these drives.
    //
    // 0x00000000 - Do not restrict drives. All drives appear.
    // 0x00000001 - Restrict A drive only.
    // 0x00000002 - Restrict B drive only.
    // ....
    // 0x0000000F - Restrict A, B, C, and D drives only.
    // ....
    // 0x03FFFFFF - Restrict all drives.
    // DWORD GetNoViewOnDrive() {return NoViewOnDrive;}

    // When the value of this entry is 1, the following features are removed or disabled.
    // When the value is 0, these features operate normally.
    // The Search item is removed from the Start menu and from the context menu that
    // appears when you right-click the Start menu.
    // The system does not respond when users press F3 or the Application key (the key
    // with the Windows logo) + F.
    // In Windows Explorer, the Search item still appears on the Standard buttons toolbar,
    // but the system does not respond when the user presses Ctrl + F.
    // In Windows Explorer, the Search item does not appear in the context menu when you
    // right-click an icon representing a drive or a folder.
    //
    // 0 - The policy is disabled or not configured.
    // 1 - The policy is enabled.
    DWORD GetNoFind() { return NoFind; }

    // Removes the Search button from the Standard Buttons toolbar that appears in
    // Windows Explorer and other programs that use the Windows Explorer window,
    // such as Computer and Network.
    //
    // 0 - The policy is disabled or not configured. The Search button appears on the Windows Explorer toolbar.
    // 1 - The policy is enabled. The Search button is removed from the Windows Explorer toolbar.
    DWORD GetNoShellSearchButton() { return NoShellSearchButton; }

    // Removes the My Network Places icon from the desktop.
    //
    // 0 - The policy is disabled or not configured. The My Network Places icon appears on the desktop.
    // 1 - The policy is enabled. The My Network Places icon is hidden.
    DWORD GetNoNetHood() { return NoNetHood; }

    // Removes the Entire Network option and the icons representing networked computers
    // from My Network Places and from the Map Network Drive browser. As a result, users
    // cannot view computers outside of their workgroup or local domain in lists of network
    // resources in Windows Explorer and My Network Places.
    //
    // 0 - The policy is disabled or not configured. The Entire Network option appears.
    // 1 - The policy is enabled. The Entire Network option is removed.
    // DWORD GetNoEntireNetwork() {return NoEntireNetwork;}

    // Removes the Computers Near Me icon, and the icons representing computers in the
    // workgroup, from My Network Places and from the Map Network Drive browser window.
    //
    // 0 - The policy is disabled or not configured. The Computers Near Me icon appears
    //     when the computer is a member of a workgroup.
    // 1 - The policy is enabled.The Computers Near Me icon never appears.
    // DWORD GetNoComputersNearMe() {return NoComputersNearMe;}

    // Prevents users from using Windows Explorer or My Network Places to map or
    // disconnect network drives.
    //
    // 0 - The policy is disabled or not configured. Users can map and disconnect network drives.
    // 1 - The policy is enabled. Users can't map and disconnect network drives.
    DWORD GetNoNetConnectDisconnect() { return NoNetConnectDisconnect; }

    // are there restrictions imposed on launching applications?
    BOOL GetMyRunRestricted() { return RestrictRun != 0 || DisallowRun != 0; }
    // is the file 'fileName' restricted (it can also be a full path)
    BOOL GetMyCanRun(const wchar_t* fileName);

    // 1 = our StrCmpLogicalExW and the system StrCmpLogicalW under Vista do not treat the dot as
    // a separator in names ("File.txt" is greater than "File (4).txt")
    DWORD GetNoDotBreakInLogicalCompare() { return NoDotBreakInLogicalCompare; }

private:
    // sets all values to the enabled state and destroys the list of strings
    void EnableAll();
    // loads all keys and adds them to the list
    // returns FALSE if there was not enough memory to allocate the list
    BOOL LoadList(TDirectArray<wchar_t*>* list, HKEY hRootKey, const wchar_t* keyName);
    // returns TRUE if 'name' is in the list
    BOOL FindNameInList(TDirectArray<wchar_t*>* list, const wchar_t* name);
};

extern CSystemPolicies SystemPolicies;

//
// ****************************************************************************
//
// horizontally and vertically centered dialog
// base class of all dialogs in Salamander
// ensures ArrangeHorizontalLines is called for all dialogs
//
// If 'HCenterAgains' is different from NULL, it is centered to it, otherwise to the parent.
// sets the message box parent for plug-ins to this dialog (only while it exists)
//

class CCommonDialog : public CDialog
{
protected:
    HWND HCenterAgains;
    HWND HOldPluginMsgBoxParent;
    BOOL CallEndStopRefresh; // EndStopRefresh needs to be called

public:
    CCommonDialog(HINSTANCE modul, int resID, HWND parent,
                  CObjectOrigin origin = ooStandard, HWND hCenterAgains = NULL)
        : CDialog(modul, resID, parent, origin)
    {
        HCenterAgains = hCenterAgains;
        HOldPluginMsgBoxParent = NULL;
        CallEndStopRefresh = FALSE;
    }
    // A second overload used to sit here whose ONLY reason to exist was carrying
    // the Unicode opt-in - same parameters otherwise. With the flag gone it was an exact
    // duplicate of the one above, so it is deleted rather than kept as a synonym.
    CCommonDialog(HINSTANCE modul, int resID, UINT helpID, HWND parent,
                  CObjectOrigin origin = ooStandard, HWND hCenterAgains = NULL)
        : CDialog(modul, resID, helpID, parent, origin)
    {
        HCenterAgains = hCenterAgains;
        HOldPluginMsgBoxParent = NULL;
        CallEndStopRefresh = FALSE;
    }
    ~CCommonDialog()
    {
        if (CallEndStopRefresh)
            TRACE_E("CCommonDialog::~CCommonDialog(): EndStopRefresh() was not called!");
    }

protected:
    virtual INT_PTR DialogProc(UINT uMsg, WPARAM wParam, LPARAM lParam);

    virtual void NotifDlgJustCreated();
};

//
// ****************************************************************************
//
// base class of all property-sheet pages in Salamander
// ensures ArrangeHorizontalLines is called for all pages
//

class CCommonPropSheetPage : public CPropSheetPage
{
public:
    CCommonPropSheetPage(wchar_t* title, HINSTANCE modul, int resID,
                         DWORD flags /* = PSP_USETITLE*/, HICON icon,
                         CObjectOrigin origin = ooStatic)
        : CPropSheetPage(title, modul, resID, flags, icon, origin) {}
    CCommonPropSheetPage(wchar_t* title, HINSTANCE modul, int resID, UINT helpID,
                         DWORD flags /* = PSP_USETITLE*/, HICON icon,
                         CObjectOrigin origin = ooStatic)
        : CPropSheetPage(title, modul, resID, helpID, flags, icon, origin) {}

protected:
    virtual void NotifDlgJustCreated();
};

//****************************************************************************
//
// CMessagesKeeper
//
// Circular queue that holds the last X MSG structures
// that we intercepted in the hook
//
// If Salamander crashes, we insert this list into the Bug Report
//

// number of stored messages
#define MESSAGES_KEEPER_COUNT 30

class CMessagesKeeper
{
private:
    MSG Messages[MESSAGES_KEEPER_COUNT]; // actual messages
    int Index;                           // index into the Messages array pointing to a free slot
    int Count;                           // number of valid items

public:
    CMessagesKeeper();

    // inserts a message into the queue
    void Add(const MSG* msg);

    // returns the number of valid messages
    int GetCount() { return Count; }

    // inserts the item according to 'index' into 'buffer' (pass buffer size in 'buffMax')
    // 'index': for value 0 it will be the oldest item, for value Count
    // it will be the last added message
    // if the index is out of the array, it inserts the text "error"
    void Print(char* buffer, int buffMax, int index);
};

// for the main application loop
extern CMessagesKeeper MessagesKeeper;

//****************************************************************************
//
// CWayPointsKeeper
//
// Circular queue that holds the last X waypoints (id, custom data, and insertion time)
// that we scattered throughout the code
//
// If Salamander crashes we insert this list into the Bug Report
//

// number of stored waypoints
#define WAYPOINTS_KEEPER_COUNT 100

struct CWayPoint
{
    DWORD WayPoint;     // value defined in the code
    WPARAM CustomData1; // user-defined value
    LPARAM CustomData2; // user-defined value
    DWORD Time;         // insertion time
};

class CWayPointsKeeper
{
private:
    CWayPoint WayPoints[WAYPOINTS_KEEPER_COUNT]; // actual waypoints
    int Index;                                   // index into the WayPoints array pointing to a free slot
    int Count;                                   // number of valid items
    BOOL Stopped;                                // TRUE/FALSE = storing waypoints enabled/disabled
    CRITICAL_SECTION CS;                         // section used to synchronize object data

public:
    CWayPointsKeeper();
    ~CWayPointsKeeper();

    // inserts a waypoint into the queue
    void Add(DWORD waypoint, WPARAM customData1 = 0, LPARAM customData2 = 0);

    // if 'stop' is TRUE, stops storing waypoints (calls to Add method are ignored);
    // if 'stop' is FALSE, storing waypoints is allowed again
    void StopStoring(BOOL stop);

    // returns the number of valid waypoints
    int GetCount()
    {
        HANDLES(EnterCriticalSection(&CS));
        int count = Count;
        HANDLES(LeaveCriticalSection(&CS));
        return count;
    }

    // inserts the item according to 'index' into 'buffer' (pass buffer size in 'buffMax')
    // 'index': for value 0 it will be the oldest item, value Count
    // it will be the last added waypoint
    // if the index is out of the array, it inserts the text "error"
    void Print(wchar_t* buffer, int buffMax, int index);
};

//******************************************************************************
//
// CITaskBarList3
//
// Encapsulation of the ITaskBarList3 interface that Microsoft introduced starting with Windows 7
//

class CITaskBarList3
{
public:
    ITaskbarList3* Iface;
    HWND HWindow;

public:
    CITaskBarList3()
    {
        Iface = NULL;
        HWindow = NULL;
    }

    ~CITaskBarList3()
    {
        if (Iface != NULL)
        {
            Iface->Release();
            Iface = NULL;
            CoUninitialize();
        }
    }

    BOOL Init(HWND hWindow) // call after receiving the TaskbarBtnCreatedMsg message
    {
        // Initialize COM for this thread...
        CoInitialize(NULL);
        CoCreateInstance(CLSID_TaskbarList, NULL, CLSCTX_INPROC_SERVER, IID_ITaskbarList3, (void**)&Iface);
        if (Iface == NULL)
        {
            TRACE_E("CoCreateInstance() failed for IID_ITaskbarList3!");
            CoUninitialize();
            return FALSE;
        }
        HWindow = hWindow;
        return TRUE;
    }

    void SetProgress2(const CQuadWord& progressCurrent, const CQuadWord& progressTotal)
    {
        // it may happen that progressTotal is 1 and progressCurrent is a large number, then the computation
        // is nonsensical (and also crashes due to RTC) and we need to explicitly set 0% or 100% (value 1000)
        SetProgressValue(progressCurrent >= progressTotal ? (progressTotal.Value == 0 ? 0 : 1000) : (DWORD)((progressCurrent * CQuadWord(1000, 0)) / progressTotal).Value,
                         1000);
    }

    void SetProgressValue(ULONGLONG ullCompleted, ULONGLONG ullTotal)
    {
        if (Iface != NULL)
        {
            HRESULT hres = Iface->SetProgressValue(HWindow, ullCompleted, ullTotal);
            if (hres != S_OK)
                TRACE_E("SetProgressValue failed! hres=" << hres);
        }
    }

    void SetProgressState(TBPFLAG tbpFlags)
    {
        if (Iface != NULL)
        {
            HRESULT hres = Iface->SetProgressState(HWindow, tbpFlags);
            if (hres != S_OK)
                TRACE_E("SetProgressState failed! hres=" << hres);
        }
    }
};

//****************************************************************************
//
// CShellExecuteWnd
//
// window used as the parent when calling InvokeCommand, SHFileOperation, etc.
// if someone calls DestroyWindow on this handle before the destructor is invoked,
// a MessageBox is displayed saying that some shell extension shot us and asks
// for the next Break bug report to be sent; it contains the call stack
//
class CShellExecuteWnd : public CWindow
{
protected:
    BOOL CanClose;

public:
    CShellExecuteWnd();
    ~CShellExecuteWnd();

    // 'format' is a format string for sprintf; string pointers may be NULL, they will be translated to "(null)"
    // on success returns the handle of the created window
    // WARNING: on failure returns hParent
    HWND Create(HWND hParent, const wchar_t* format, ...);
    HWND CreateV(HWND hParent, const wchar_t* format, va_list args);

    virtual LRESULT WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam);
};

// A CShellExecuteWnd for context-menu commands, which may keep working after InvokeCommand
// returns (Send To > Compressed (zipped) folder does, and stops when its parent window goes
// away). At the end of its scope the window is hidden and parked instead of destroyed; parked
// windows are released later (common/ShellParentParking.h) and all of them by
// ReleaseParkedShellExecuteWnds() when the main window closes.
class CKeptShellExecuteWnd
{
public:
    CKeptShellExecuteWnd();
    ~CKeptShellExecuteWnd();
    CKeptShellExecuteWnd(const CKeptShellExecuteWnd&) = delete;
    CKeptShellExecuteWnd& operator=(const CKeptShellExecuteWnd&) = delete;

    // as CShellExecuteWnd::Create
    HWND Create(HWND hParent, const wchar_t* format, ...);

private:
    CShellExecuteWnd* Wnd;
};

// Destroys every parked CShellExecuteWnd; called while the main window is being destroyed,
// before its child windows go.
void ReleaseParkedShellExecuteWnds();

// for window 'hParent' enumerates all children and searches for CShellExecuteWnd windows
// appends their names to 'text', separated by line endings "\r\n"
// returns the number of windows found
int EnumCShellExecuteWnd(HWND hParent, std::wstring& text);

//
// ****************************************************************************

class CSalamanderSafeFile : public CSalamanderSafeFileAbstract
{
public:
    virtual BOOL WINAPI SafeFileOpen(SAFE_FILE* file,
                                     const wchar_t* fileName,
                                     DWORD dwDesiredAccess,
                                     DWORD dwShareMode,
                                     DWORD dwCreationDisposition,
                                     DWORD dwFlagsAndAttributes,
                                     HWND hParent,
                                     DWORD flags,
                                     DWORD* pressedButton,
                                     DWORD* silentMask);

    BOOL SafeFileOpenW(SAFE_FILE* file,
                       const wchar_t* fileName,
                       const wchar_t* displayFileName,
                       DWORD dwDesiredAccess,
                       DWORD dwShareMode,
                       DWORD dwCreationDisposition,
                       DWORD dwFlagsAndAttributes,
                       HWND hParent,
                       DWORD flags,
                       DWORD* pressedButton,
                       DWORD* silentMask);

    virtual HANDLE WINAPI SafeFileCreate(const wchar_t* fileName,
                                         DWORD dwDesiredAccess,
                                         DWORD dwShareMode,
                                         DWORD dwFlagsAndAttributes,
                                         BOOL isDir,
                                         HWND hParent,
                                         const wchar_t* srcFileName,
                                         const wchar_t* srcFileInfo,
                                         DWORD* silentMask,
                                         BOOL allowSkip,
                                         BOOL* skipped,
                                         wchar_t* skipPath,
                                         int skipPathMax,
                                         CQuadWord* allocateWholeFile,
                                         SAFE_FILE* file);

    HANDLE SafeFileCreateW(const wchar_t* fileName,
                           const wchar_t* displayFileName,
                           DWORD dwDesiredAccess,
                           DWORD dwShareMode,
                           DWORD dwFlagsAndAttributes,
                           BOOL isDir,
                           HWND hParent,
                           const wchar_t* srcFileName,
                           const wchar_t* srcFileInfo,
                           DWORD* silentMask,
                           BOOL allowSkip,
                           BOOL* skipped,
                           wchar_t* skipPath,
                           int skipPathMax,
                           CQuadWord* allocateWholeFile,
                           SAFE_FILE* file);

    virtual void WINAPI SafeFileClose(SAFE_FILE* file);

    virtual BOOL WINAPI SafeFileSeek(SAFE_FILE* file,
                                     CQuadWord* distance,
                                     DWORD moveMethod,
                                     DWORD* error);

    virtual BOOL WINAPI SafeFileSeekMsg(SAFE_FILE* file,
                                        CQuadWord* distance,
                                        DWORD moveMethod,
                                        HWND hParent,
                                        DWORD flags,
                                        DWORD* pressedButton,
                                        DWORD* silentMask,
                                        BOOL seekForRead);

    virtual BOOL WINAPI SafeFileGetSize(SAFE_FILE* file,
                                        CQuadWord* fileSize,
                                        DWORD* error);

    virtual BOOL WINAPI SafeFileRead(SAFE_FILE* file,
                                     LPVOID lpBuffer,
                                     DWORD nNumberOfBytesToRead,
                                     LPDWORD lpNumberOfBytesRead,
                                     HWND hParent,
                                     DWORD flags,
                                     DWORD* pressedButton,
                                     DWORD* silentMask);

    virtual BOOL WINAPI SafeFileWrite(SAFE_FILE* file,
                                      LPVOID lpBuffer,
                                      DWORD nNumberOfBytesToWrite,
                                      LPDWORD lpNumberOfBytesWritten,
                                      HWND hParent,
                                      DWORD flags,
                                      DWORD* pressedButton,
                                      DWORD* silentMask);
};

extern BOOL GotMouseWheelScrollLines;

// An OS independent method to retrieve the number of wheel scroll lines.
// Returns: Number of scroll lines where WHEEL_PAGESCROLL indicates to scroll a page at a time.
UINT GetMouseWheelScrollLines();
UINT GetMouseWheelScrollChars(); // for horizontal scrolling

BOOL InitializeMenuWheelHook();
BOOL ReleaseMenuWheelHook();

// The producer transfers the reason before firing TASKLIST_TODO_BREAK and then freezes.
// The report thread receives a stable non-owning view of that process-lifetime UTF-16 text.
void SetBugReportReasonBreak(std::wstring reason);
const wchar_t* GetBugReportReasonBreak();

extern CShares Shares; // the loaded shared directories are stored here

extern CSalamanderSafeFile SalSafeFile; // interface for comfortable work with files

extern const wchar_t* SalamanderConfigurationRoots[];                                                           // description in main_window_config_persistence.cpp
BOOL GetUpgradeInfo(BOOL* autoImportConfig, std::wstring& autoImportConfigFromKey); // description in main_window_config_persistence.cpp
BOOL FindLatestConfiguration(BOOL* deleteConfigurations, const wchar_t*& loadConfiguration);                    // description in main_window_config_persistence.cpp

// creates and attaches a special class to the edit line/combobox 'ctrlID' that enables
// capturing keys and sending the WM_USER_KEYDOWN message to the dialog 'hDialog'
// LOWORD(wParam) contains ctrlID, and lParam contains the pressed key (wParam from the WM_KEYDOWN/WM_SYSKEYDOWN message)
BOOL CreateKeyForwarder(HWND hDialog, int ctrlID);
// call after receiving the WM_USER_KEYDOWN message; returns TRUE if the key was processed
DWORD OnDirectoryKeyDown(DWORD keyCode, HWND hDialog, int editID, int editBufSize, int buttonID);
DWORD OnDirectoryKeyDownW(DWORD keyCode, HWND hDialog, int editID, int buttonID, HWND hUnicodeCtrl);
// call after receiving the WM_USER_BUTTON message; ensures the menu behind the 'buttonID' button is opened
// and subsequently fills the 'editID' edit line
void OnDirectoryButton(HWND hDialog, int editID, int editBufSize, int buttonID, WPARAM wParam, LPARAM lParam);
void OnDirectoryButtonW(HWND hDialog, int editID, int buttonID, WPARAM wParam, LPARAM lParam, HWND hUnicodeCtrl);

// call after receiving the WM_USER_BUTTON message; ensures Ctrl+A works on systems up to Windows Vista,
// where the shortcut is already supported system-wide
DWORD OnKeyDownHandleSelectAll(DWORD keyCode, HWND hDialog, int editID);

// returns TRUE if the hot key belongs to Salamander
BOOL IsSalHotKey(WORD hotKey);
// Compatibility reservations for interaction families not yet owned by actions.
BOOL IsLegacySalHotKey(WORD hotKey);

void GetNetworkDrives(DWORD& netDrives, std::wstring* netRemotePaths = NULL);
void GetNetworkDrivesBody(DWORD& netDrives, std::wstring* netRemotePaths,
                          BYTE* buffer, DWORD bufferSize); // direct scratch buffer is for bug-report use

// returns the SID (as a string) for our process
// the returned SID must be freed using a call to LocalFree
//   LPWSTR sid;
//   if (GetStringSid(&sid))
//     LocalFree(sid);
BOOL GetStringSid(LPWSTR* stringSid);

// returns the MD5 hash computed from the SID, giving us a 16-byte array from a variable-length SID
// 'sidMD5' must point to an array of 16 bytes
// on success returns TRUE, otherwise FALSE and zeros the entire 'sidMD5' array
BOOL GetSidMD5(BYTE* sidMD5);

// prepares SECURITY_ATTRIBUTES so that objects created with them (mutexes, mapped memory) are protected
// this means that the Everyone group is denied WRITE_DAC | WRITE_OWNER access; otherwise everything is allowed
// provides stronger security than a "NULL DACL", where the object is fully open to everyone
// can be called on any OS; returns a pointer on Windows 2000 and newer, otherwise returns NULL
// if it returns 'psidEveryone' or 'paclNewDacl' non-NULL, they must be destroyed
SECURITY_ATTRIBUTES* CreateAccessableSecurityAttributes(SECURITY_ATTRIBUTES* sa, SECURITY_DESCRIPTOR* sd,
                                                        DWORD allowedAccessMask, PSID* psidEveryone, PACL* paclNewDacl);

// On success returns TRUE and fills the DWORD referenced by 'integrityLevel'
// otherwise (on failure or on OS older than Vista) returns FALSE
BOOL GetProcessIntegrityLevel(DWORD* integrityLevel);

// same function as the API GetProcessId(), but works under W2K as well
DWORD SalGetProcessId(HANDLE hProcess);

// must be called after launching the process; stores differences in environment variables
// so that the RegenEnvironmentVariables() function works later
void InitEnvironmentVariablesDifferences();

// loads the current environment variables and applies the differences
void RegenEnvironmentVariables();

// attempt to detect SSD; see CSalamanderGeneralAbstract::IsPathOnSSD() for details
// Wide-only — the narrow form's sole caller was the SDK
// forwarder, which is wide now.
BOOL IsPathOnSSDW(const wchar_t* path);
