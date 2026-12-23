// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The main toolbars' buttons and their customizing, toolkit-neutral:
// - what each button does (ToolBarButtons' ID, LeftID and RightID) and which buttons each toolbar
//   offers (TopToolBarButtons for the top and middle toolbars, LeftToolBarButtons and
//   RightToolBarButtons for the panels' toolbars), their defaults (CConfiguration's DefTopToolBar...);
// - a toolbar's buttons as the configuration keeps them (CMainToolBar::Load, Save and FillTII: TBBE
//   indices separated by commas, -1 a separator);
// - the Customize Toolbar dialog (CTBCustomizeDialog): its two lists as it fills and edits them -
//   every list box message in native's order, so a frontend's list box shows what native's shows -
//   the buttons' enabling, Add, Remove, Move Up, Move Down, Reset, the double clicks and the drag
//   list's drops, each edit applied to the toolbar at once.
// Native Sally keeps its own copy (toolbar_mainbar_assets.cpp, toolbar_customize_dialog.cpp) for
// now; the Qt frontend customizes its bars with this one.

#include "MainToolBarButtons.h"
#include "resource.rh2" // CM_*

#include <climits>
#include <cwctype>
#include <functional>
#include <string>
#include <vector>

// CMainToolBarType
enum class MainToolBarKind
{
    Top,    // mtbtTop
    Middle, // mtbtMiddle (between the panels)
    Left,   // mtbtLeft (the left panel's directory line)
    Right,  // mtbtRight
};

// A button's commands (ToolBarButtons): for the top and middle toolbars, for the left panel's,
// for the right panel's (0: none, the button stays greyed there)
struct MainToolBarButtonCommand
{
    unsigned short id, leftId, rightId;
};

inline const MainToolBarButtonCommand MainToolBarButtonCommands[TBBE_TERMINATOR] = {
        /*TBBE_CONNECT_NET*/ {CM_CONNECTNET, 0, 0},
        /*TBBE_DISCONNECT_NET*/ {CM_DISCONNECTNET, 0, 0},
        /*TBBE_CREATE_DIR*/ {CM_CREATEDIR, 0, 0},
        /*TBBE_FIND_FILE*/ {CM_FINDFILE, 0, 0},
        /*TBBE_VIEW_MODE*/ {CM_ACTIVEVIEWMODE, CM_LEFTVIEWMODE, CM_RIGHTVIEWMODE},
        /*TBBE_DETAILED*/ {0, 0, 0},
        /*TBBE_SORT_NAME*/ {CM_ACTIVENAME, CM_LEFTNAME, CM_RIGHTNAME},
        /*TBBE_SORT_EXT*/ {CM_ACTIVEEXT, CM_LEFTEXT, CM_RIGHTEXT},
        /*TBBE_SORT_SIZE*/ {CM_ACTIVESIZE, CM_LEFTSIZE, CM_RIGHTSIZE},
        /*TBBE_SORT_DATE*/ {CM_ACTIVETIME, CM_LEFTTIME, CM_RIGHTTIME},
        /*TBBE_SORT_ATTR*/ {0, 0, 0},
        /*TBBE_PARENT_DIR*/ {CM_ACTIVEPARENTDIR, CM_LPARENTDIR, CM_RPARENTDIR},
        /*TBBE_ROOT_DIR*/ {CM_ACTIVEROOTDIR, CM_LROOTDIR, CM_RROOTDIR},
        /*TBBE_FILTER*/ {CM_CHANGEFILTER, CM_LCHANGEFILTER, CM_RCHANGEFILTER},
        /*TBBE_BACK*/ {CM_ACTIVEBACK, CM_LBACK, CM_RBACK},
        /*TBBE_FORWARD*/ {CM_ACTIVEFORWARD, CM_LFORWARD, CM_RFORWARD},
        /*TBBE_REFRESH*/ {CM_ACTIVEREFRESH, CM_LEFTREFRESH, CM_RIGHTREFRESH},
        /*TBBE_SWAP_PANELS*/ {CM_SWAPPANELS, 0, 0},
        /*TBBE_PROPERTIES*/ {CM_PROPERTIES, 0, 0},
        /*TBBE_USER_MENU_DROP*/ {CM_USERMENUDROP, 0, 0},
        /*TBBE_CMD*/ {CM_DOSSHELL, 0, 0},
        /*TBBE_COPY*/ {CM_COPYFILES, 0, 0},
        /*TBBE_MOVE*/ {CM_MOVEFILES, 0, 0},
        /*TBBE_DELETE*/ {CM_DELETEFILES, 0, 0},
        /*TBBE_COMPRESS*/ {CM_COMPRESS, 0, 0},
        /*TBBE_UNCOMPRESS*/ {CM_UNCOMPRESS, 0, 0},
        /*TBBE_QUICK_RENAME*/ {CM_RENAMEFILE, 0, 0},
        /*TBBE_CHANGE_CASE*/ {CM_CHANGECASE, 0, 0},
        /*TBBE_VIEW*/ {CM_VIEW, 0, 0},
        /*TBBE_EDIT*/ {CM_EDIT, 0, 0},
        /*TBBE_CLIPBOARD_CUT*/ {CM_CLIPCUT, 0, 0},
        /*TBBE_CLIPBOARD_COPY*/ {CM_CLIPCOPY, 0, 0},
        /*TBBE_CLIPBOARD_PASTE*/ {CM_CLIPPASTE, 0, 0},
        /*TBBE_CHANGE_ATTR*/ {CM_CHANGEATTR, 0, 0},
        /*TBBE_COMPARE_DIR*/ {CM_COMPAREDIRS, 0, 0},
        /*TBBE_DRIVE_INFO*/ {CM_DRIVEINFO, 0, 0},
        /*TBBE_CHANGE_DRIVE_L*/ {CM_LCHANGEDRIVE, CM_LCHANGEDRIVE, 0},
        /*TBBE_SELECT*/ {CM_ACTIVESELECT, 0, 0},
        /*TBBE_UNSELECT*/ {CM_ACTIVEUNSELECT, 0, 0},
        /*TBBE_INVERT_SEL*/ {CM_ACTIVEINVERTSEL, 0, 0},
        /*TBBE_SELECT_ALL*/ {CM_ACTIVESELECTALL, 0, 0},
        /*TBBE_PACK*/ {CM_PACK, 0, 0},
        /*TBBE_UNPACK*/ {CM_UNPACK, 0, 0},
        /*TBBE_OPEN_ACTIVE*/ {CM_OPENACTUALFOLDER, 0, 0},
        /*TBBE_OPEN_DESKTOP*/ {CM_OPENDESKTOP, 0, 0},
        /*TBBE_OPEN_MYCOMP*/ {CM_OPENMYCOMP, 0, 0},
        /*TBBE_OPEN_CONTROL*/ {CM_OPENCONROLPANEL, 0, 0},
        /*TBBE_OPEN_PRINTERS*/ {CM_OPENPRINTERS, 0, 0},
        /*TBBE_OPEN_NETWORK*/ {CM_OPENNETNEIGHBOR, 0, 0},
        /*TBBE_OPEN_RECYCLE*/ {CM_OPENRECYCLEBIN, 0, 0},
        /*TBBE_OPEN_FONTS*/ {CM_OPENFONTS, 0, 0},
        /*TBBE_CHANGE_DRIVE_R*/ {CM_RCHANGEDRIVE, 0, CM_RCHANGEDRIVE},
        /*TBBE_HELP_CONTENTS*/ {CM_HELP_CONTENTS, 0, 0},
        /*TBBE_HELP_CONTEXT*/ {CM_HELP_CONTEXT, 0, 0},
        /*TBBE_PERMISSIONS*/ {CM_SEC_PERMISSIONS, 0, 0},
        /*TBBE_CONVERT*/ {CM_CONVERTFILES, 0, 0},
        /*TBBE_UNSELECT_ALL*/ {CM_ACTIVEUNSELECTALL, 0, 0},
        /*TBBE_MENU*/ {CM_MENU, 0, 0},
        /*TBBE_ALTVIEW*/ {CM_ALTVIEW, 0, 0},
        /*TBBE_EXIT*/ {CM_EXIT, 0, 0},
        /*TBBE_OCCUPIEDSPACE*/ {CM_OCCUPIEDSPACE, 0, 0},
        /*TBBE_EDITNEW*/ {CM_EDITNEW, 0, 0},
        /*TBBE_CHANGEDIR*/ {CM_ACTIVE_CHANGEDIR, CM_LEFT_CHANGEDIR, CM_RIGHT_CHANGEDIR},
        /*TBBE_HOTPATHS*/ {CM_OPENHOTPATHS, 0, 0},
        /*TBBE_CONTEXTMENU*/ {CM_CONTEXTMENU, 0, 0},
        /*TBBE_VIEWWITH*/ {CM_VIEW_WITH, 0, 0},
        /*TBBE_EDITWITH*/ {CM_EDIT_WITH, 0, 0},
        /*TBBE_CALCDIRSIZES*/ {CM_CALCDIRSIZES, 0, 0},
        /*TBBE_FILEHISTORY*/ {CM_FILEHISTORY, 0, 0},
        /*TBBE_DIRHISTORY*/ {CM_DIRHISTORY, 0, 0},
        /*TBBE_HOTPATHSDROP*/ {CM_OPENHOTPATHSDROP, 0, 0},
        /*TBBE_USER_MENU*/ {CM_USERMENU, 0, 0},
        /*TBBE_EMAIL*/ {CM_EMAILFILES, 0, 0},
        /*TBBE_ZOOM_PANEL*/ {CM_ACTIVEZOOMPANEL, 0, 0},
        /*TBBE_SHARES*/ {CM_SHARES, 0, 0},
        /*TBBE_FULLSCREEN*/ {CM_FULLSCREEN, 0, 0},
        /*TBBE_PREV_SELECTED*/ {CM_GOTO_PREV_SEL, 0, 0},
        /*TBBE_NEXT_SELECTED*/ {CM_GOTO_NEXT_SEL, 0, 0},
        /*TBBE_RESELECT*/ {CM_RESELECT, 0, 0},
        /*TBBE_PASTESHORTCUT*/ {CM_CLIPPASTELINKS, 0, 0},
        /*TBBE_FOCUSSHORTCUT*/ {CM_AFOCUSSHORTCUT, 0, 0},
        /*TBBE_SAVESELECTION*/ {CM_STORESEL, 0, 0},
        /*TBBE_LOADSELECTION*/ {CM_RESTORESEL, 0, 0},
        /*TBBE_NEW*/ {CM_NEWDROP, 0, 0},
        /*TBBE_SEL_BY_EXT*/ {CM_SELECTBYFOCUSEDEXT, 0, 0},
        /*TBBE_UNSEL_BY_EXT*/ {CM_UNSELECTBYFOCUSEDEXT, 0, 0},
        /*TBBE_SEL_BY_NAME*/ {CM_SELECTBYFOCUSEDNAME, 0, 0},
        /*TBBE_UNSEL_BY_NAME*/ {CM_UNSELECTBYFOCUSEDNAME, 0, 0},
        /*TBBE_OPEN_FOLDER*/ {CM_OPEN_FOLDER_DROP, 0, 0},
        /*TBBE_CONFIGRATION*/ {CM_CONFIGURATION, 0, 0},
        /*TBBE_DIRMENU*/ {CM_DIRMENU, 0, 0},
        /*TBBE_OPEN_IN_OTHER_ACT*/ {CM_OPEN_IN_OTHER_PANEL_ACT, 0, 0},
        /*TBBE_OPEN_IN_OTHER*/ {CM_OPEN_IN_OTHER_PANEL, 0, 0},
        /*TBBE_AS_OTHER_PANEL*/ {CM_ACTIVE_AS_OTHER, CM_LEFT_AS_OTHER, CM_RIGHT_AS_OTHER},
        /*TBBE_HIDE_SELECTED*/ {CM_HIDE_SELECTED_NAMES, 0, 0},
        /*TBBE_HIDE_UNSELECTED*/ {CM_HIDE_UNSELECTED_NAMES, 0, 0},
        /*TBBE_SHOW_ALL*/ {CM_SHOW_ALL_NAME, 0, 0},
        /*TBBE_OPEN_MYDOC*/ {CM_OPENPERSONAL, 0, 0},
        /*TBBE_SMART_COLUMN_MODE*/ {CM_ACTIVE_SMARTMODE, CM_LEFT_SMARTMODE, CM_RIGHT_SMARTMODE},
};

// The buttons a toolbar can hold, in the Customize Toolbar dialog's order, ended by TBBE_TERMINATOR
// (TopToolBarButtons: the top and the middle toolbars; LeftToolBarButtons, RightToolBarButtons)
inline const int MainToolBarTopOffer[] = {
    TBBE_BACK, TBBE_FORWARD, TBBE_HOTPATHSDROP, TBBE_PARENT_DIR, TBBE_ROOT_DIR,

    TBBE_CONNECT_NET, TBBE_DISCONNECT_NET, TBBE_CREATE_DIR, TBBE_FIND_FILE, TBBE_CHANGEDIR, TBBE_SHARES,

    TBBE_VIEW_MODE, TBBE_SORT_NAME, TBBE_SORT_EXT, TBBE_SORT_SIZE, TBBE_SORT_DATE,

    TBBE_FILTER, TBBE_REFRESH, TBBE_SWAP_PANELS, TBBE_SMART_COLUMN_MODE,

    TBBE_USER_MENU_DROP, TBBE_CMD,

    TBBE_COPY, TBBE_MOVE, TBBE_DELETE, TBBE_EMAIL,

    TBBE_COMPRESS, TBBE_UNCOMPRESS, TBBE_QUICK_RENAME, TBBE_CHANGE_CASE, TBBE_CONVERT, TBBE_VIEW, TBBE_EDIT,
    TBBE_EDITNEW, TBBE_NEW,

    TBBE_CLIPBOARD_CUT, TBBE_CLIPBOARD_COPY, TBBE_CLIPBOARD_PASTE, TBBE_PASTESHORTCUT, TBBE_CHANGE_ATTR,
    TBBE_COMPARE_DIR, TBBE_DRIVE_INFO, TBBE_CALCDIRSIZES, TBBE_OCCUPIEDSPACE, TBBE_PERMISSIONS, TBBE_PROPERTIES,
    TBBE_FOCUSSHORTCUT,

    TBBE_OPEN_IN_OTHER_ACT, TBBE_OPEN_IN_OTHER, TBBE_AS_OTHER_PANEL,

    TBBE_SELECT, TBBE_UNSELECT, TBBE_INVERT_SEL, TBBE_SELECT_ALL, TBBE_UNSELECT_ALL, TBBE_RESELECT, TBBE_SEL_BY_EXT,
    TBBE_UNSEL_BY_EXT, TBBE_SEL_BY_NAME, TBBE_UNSEL_BY_NAME, TBBE_PREV_SELECTED, TBBE_NEXT_SELECTED,
    TBBE_SAVESELECTION, TBBE_LOADSELECTION, TBBE_HIDE_SELECTED, TBBE_HIDE_UNSELECTED, TBBE_SHOW_ALL,

    TBBE_PACK, TBBE_UNPACK,

    TBBE_OPEN_FOLDER, TBBE_OPEN_ACTIVE, TBBE_OPEN_DESKTOP, TBBE_OPEN_MYCOMP, TBBE_OPEN_CONTROL, TBBE_OPEN_PRINTERS,
    TBBE_OPEN_NETWORK, TBBE_OPEN_RECYCLE, TBBE_OPEN_FONTS, TBBE_OPEN_MYDOC,

    TBBE_CONFIGRATION,

    TBBE_HELP_CONTENTS, TBBE_HELP_CONTEXT,

    TBBE_TERMINATOR};

inline const int MainToolBarLeftOffer[] = {
    TBBE_CHANGE_DRIVE_L, TBBE_PARENT_DIR, TBBE_ROOT_DIR, TBBE_CHANGEDIR, TBBE_AS_OTHER_PANEL, TBBE_BACK,
    TBBE_FORWARD, TBBE_VIEW_MODE, TBBE_SORT_NAME, TBBE_SORT_EXT, TBBE_SORT_SIZE, TBBE_SORT_DATE, TBBE_FILTER,
    TBBE_REFRESH, TBBE_SMART_COLUMN_MODE, TBBE_TERMINATOR};

inline const int MainToolBarRightOffer[] = {
    TBBE_CHANGE_DRIVE_R, TBBE_PARENT_DIR, TBBE_ROOT_DIR, TBBE_CHANGEDIR, TBBE_AS_OTHER_PANEL, TBBE_BACK,
    TBBE_FORWARD, TBBE_VIEW_MODE, TBBE_SORT_NAME, TBBE_SORT_EXT, TBBE_SORT_SIZE, TBBE_SORT_DATE, TBBE_FILTER,
    TBBE_REFRESH, TBBE_SMART_COLUMN_MODE, TBBE_TERMINATOR};

// CMainToolBar::OnEnumButton's list for the toolbar
inline const int* MainToolBarOffer(MainToolBarKind kind)
{
    switch (kind)
    {
    case MainToolBarKind::Left:
        return MainToolBarLeftOffer;
    case MainToolBarKind::Right:
        return MainToolBarRightOffer;
    default:
        return MainToolBarTopOffer;
    }
}

// The panels' toolbars' defaults (DefLeftToolBar, DefRightToolBar): the change-drive button
constexpr const wchar_t* MainToolBarDefaultLeft = L"36";
constexpr const wchar_t* MainToolBarDefaultRight = L"51";

// CMainToolBar::OnReset's default for the toolbar
inline const wchar_t* MainToolBarDefault(MainToolBarKind kind)
{
    switch (kind)
    {
    case MainToolBarKind::Top:
        return MainToolBarDefaultTop;
    case MainToolBarKind::Middle:
        return MainToolBarDefaultMiddle;
    case MainToolBarKind::Left:
        return MainToolBarDefaultLeft;
    case MainToolBarKind::Right:
        return MainToolBarDefaultRight;
    }
    return L"";
}

// A toolbar's item as FillTII describes it: a separator, or a button (its TBBE index, kept as the
// item's custom data, and its command on this toolbar; 0: none, the button greyed for good)
struct MainToolBarItem
{
    bool separator = false;
    int tbbe = -1;
    unsigned id = 0;

    bool operator==(const MainToolBarItem& other) const
    {
        return separator == other.separator && tbbe == other.tbbe && id == other.id;
    }
};

// CMainToolBar::FillTII: false for a button this version no longer has (and for an index out of the
// table); the panels' change-drive button is the panel's own
inline bool MainToolBarFillItem(MainToolBarKind kind, int tbbe, MainToolBarItem& item)
{
    if (tbbe < -1 || tbbe >= TBBE_TERMINATOR)
        return false;
    // native reads the table at -1 too (before its own separator check): a separator is never a removed
    // button there
    if (tbbe >= 0 && MainToolBarButtons[tbbe].ImageIndex == 0xFFFF)
        return false;
    item = MainToolBarItem();
    if (tbbe == -1)
    {
        item.separator = true;
        return true;
    }
    if (kind == MainToolBarKind::Left && tbbe == TBBE_CHANGE_DRIVE_R)
        tbbe = TBBE_CHANGE_DRIVE_L;
    if (kind == MainToolBarKind::Right && tbbe == TBBE_CHANGE_DRIVE_L)
        tbbe = TBBE_CHANGE_DRIVE_R;
    item.tbbe = tbbe;
    const MainToolBarButtonCommand& command = MainToolBarButtonCommands[tbbe];
    item.id = kind == MainToolBarKind::Left ? command.leftId : kind == MainToolBarKind::Right ? command.rightId : command.id;
    return true;
}

// A saved button's index: blanks around a whole decimal number from -1 (a separator) on; TBBE_TERMINATOR (no button)
// for anything else
inline int MainToolBarParseIndex(const std::wstring& token)
{
    size_t i = 0;
    while (i < token.size() && std::iswspace(token[i]))
        i++;
    bool negative = false;
    if (i < token.size() && (token[i] == L'+' || token[i] == L'-'))
        negative = token[i++] == L'-';
    const size_t digits = i;
    int value = 0;
    for (; i < token.size() && token[i] >= L'0' && token[i] <= L'9'; i++)
        if (value < TBBE_TERMINATOR) // further digits only keep it out of range
            value = value * 10 + (token[i] - L'0');
    const bool number = i > digits;
    while (i < token.size() && std::iswspace(token[i]))
        i++;
    if (negative)
        value = -value;
    return number && i == token.size() && value >= -1 && value < TBBE_TERMINATOR ? value : TBBE_TERMINATOR;
}

// CMainToolBar::Load: the comma-separated indices (wcstok: empty fields skipped), each in the table
// and still a button, in order
inline std::vector<MainToolBarItem> MainToolBarLoad(MainToolBarKind kind, const std::wstring& data)
{
    std::vector<MainToolBarItem> items;
    size_t begin = 0;
    while (begin < data.size())
    {
        size_t end = data.find(L',', begin);
        if (end == std::wstring::npos)
            end = data.size();
        if (end > begin)
        {
            MainToolBarItem item;
            const int index = MainToolBarParseIndex(data.substr(begin, end - begin));
            if (index != TBBE_TERMINATOR && MainToolBarFillItem(kind, index, item))
                items.push_back(item);
        }
        begin = end + 1;
    }
    return items;
}

// CMainToolBar::Save: each item's index (-1 a separator), separated by commas
inline std::wstring MainToolBarSave(const std::vector<MainToolBarItem>& items)
{
    std::wstring data;
    for (size_t i = 0; i < items.size(); i++)
    {
        data += std::to_wstring(items[i].separator ? -1 : items[i].tbbe);
        if (i + 1 < items.size())
            data.push_back(L',');
    }
    return data;
}

// What the dialog tells one of its list boxes, in order: native's list box messages (LB_RESETCONTENT,
// LB_ADDSTRING, LB_INSERTSTRING with the LB_SETITEMDATA after it, LB_DELETESTRING, LB_SETCURSEL). A
// frontend's list box applies them as the system's does (its top item follows them).
struct ToolBarCustomizeListMessage
{
    enum class Kind
    {
        ResetContent,
        Insert, // 'index' -1: added at the end (LB_ADDSTRING)
        Delete,
        SetCurSel,
    };
    Kind kind = Kind::ResetContent;
    int index = -1;
    int data = 0; // Insert: the item's data
    bool operator==(const ToolBarCustomizeListMessage& other) const
    {
        return kind == other.kind && index == other.index && data == other.data;
    }
};

// One of the dialog's list boxes (LBS_OWNERDRAWFIXED without strings, single selection): each row's
// data - an index into the dialog's buttons (0 the separator, which "Available toolbar buttons:" always
// offers), -1 the current list's end entry - and the selection, kept as the system's list box keeps
// them; 'sent' hears every message
struct ToolBarCustomizeListBox
{
    std::vector<int> data;
    int selected = -1; // LB_GETCURSEL (LB_ERR: none)
    std::function<void(const ToolBarCustomizeListMessage&)> sent;

    int Count() const { return static_cast<int>(data.size()); }
    int ItemData(int index) const // LB_GETITEMDATA (LB_ERR out of range)
    {
        return index >= 0 && index < Count() ? data[static_cast<size_t>(index)] : -1;
    }
    void ResetContent()
    {
        data.clear();
        selected = -1;
        Send({ToolBarCustomizeListMessage::Kind::ResetContent, -1, 0});
    }
    // LB_ADDSTRING / LB_INSERTSTRING, then LB_SETITEMDATA (the end entry: its lParam is its data)
    int Insert(int index, int itemData)
    {
        if (index == -1)
            index = Count();
        else if (index < 0 || index > Count())
            return -1;
        data.insert(data.begin() + index, itemData);
        if (index <= selected)
            selected++;
        Send({ToolBarCustomizeListMessage::Kind::Insert, index, itemData});
        return index;
    }
    bool Delete(int index)
    {
        if (index < 0 || index >= Count())
            return false;
        data.erase(data.begin() + index);
        if (index == selected)
            selected = -1;
        else if (index < selected)
            selected--;
        Send({ToolBarCustomizeListMessage::Kind::Delete, index, 0});
        return true;
    }
    void SetCurSel(int index)
    {
        // a single-selection list box: an index past the rows leaves the selection as it is
        if (index >= -1 && index < Count())
            selected = index;
        Send({ToolBarCustomizeListMessage::Kind::SetCurSel, index, 0});
    }

private:
    void Send(const ToolBarCustomizeListMessage& message)
    {
        if (sent)
            sent(message);
    }
};

// The Customize Toolbar dialog over one toolbar (CTBCustomizeDialog): the buttons the toolbar can hold
// (EnumButtons: the separator first, then the offer), its two lists, the buttons' enabling, and the
// toolbar itself, edited at once (each change told through 'changed': WM_USER_TBCHANGED, the
// configuration saving it)
class ToolBarCustomizeModel
{
public:
    // CTBCustomizeDialog's drag list (DL_BEGINDRAG): from which list the drag began
    enum class Drag
    {
        None,
        Available,
        Current,
    };

    ToolBarCustomizeModel(MainToolBarKind kind, std::vector<MainToolBarItem> toolBar)
        : kind_(kind), toolBar_(std::move(toolBar))
    {
    }

    ToolBarCustomizeListBox available, current;
    std::function<void()> changed; // WM_USER_TBCHANGED

    MainToolBarKind Kind() const { return kind_; }
    const std::vector<MainToolBarItem>& ToolBar() const { return toolBar_; }
    // AllItems: [0] the separator, then each button the toolbar can hold
    const std::vector<MainToolBarItem>& Items() const { return all_; }
    bool RemoveEnabled() const { return removeEnabled_; }
    bool UpEnabled() const { return upEnabled_; }
    bool DownEnabled() const { return downEnabled_; }

    // WM_INITDIALOG: EnumButtons, FillLists, EnableControls
    void Init()
    {
        EnumButtons();
        FillLists();
        EnableControls();
    }

    // LBN_SELCHANGE: the list box moved its own selection to 'index' (a click that changed it, or a key,
    // which notifies even when it stays), then EnableControls
    void SelChange(ToolBarCustomizeListBox& list, int index)
    {
        if (index >= -1 && index < list.Count())
            list.selected = index;
        EnableControls();
    }

    // IDB_CTB_ADD, a double click on "Available toolbar buttons:"
    void OnAdd()
    {
        int aCount = available.Count();
        int aIndex = available.selected;
        int cIndex = current.selected;
        int data = available.ItemData(aIndex);
        if (data >= 0 && data < static_cast<int>(all_.size()) && InsertItem(cIndex, all_[static_cast<size_t>(data)]))
        {
            if (aIndex > 0)
            {
                available.Delete(aIndex);
                if (aIndex >= aCount - 1)
                    aIndex = aCount - 2;
            }
            // the list scrolled down and shortened at its end: the top item put right
            available.SetCurSel(0);
            available.SetCurSel(aIndex);
            current.Insert(cIndex, data);
            current.SetCurSel(cIndex + 1);
            Changed();
        }
        EnableControls();
    }

    // IDB_CTB_REMOVE, a double click on "Current toolbar buttons:"
    void OnRemove()
    {
        int cIndex = current.selected;
        int cCount = current.Count();
        if (cIndex < 0 || cIndex >= cCount - 1)
            return;
        if (RemoveItem(cIndex))
        {
            int data = current.ItemData(cIndex);
            current.Delete(cIndex);
            current.SetCurSel(0);
            current.SetCurSel(cIndex);
            int index = 0;
            if (data != 0) // a button goes back in its place; a separator just goes
            {
                int aCount = available.Count();
                for (index = 0; index < aCount; index++)
                    if (available.ItemData(index) > data)
                        break;
                available.Insert(index, data);
            }
            available.SetCurSel(index);
            Changed();
        }
        EnableControls();
    }

    // a current entry moved before 'tgtIndex' (MoveItem: Move Up, Move Down, a drag within the list)
    void MoveItem(int srcIndex, int tgtIndex)
    {
        int data = current.ItemData(srcIndex);
        int delta = srcIndex < tgtIndex ? 1 : 0;
        RemoveItem(srcIndex);
        if (data >= 0 && data < static_cast<int>(all_.size()))
            InsertItem(tgtIndex - delta, all_[static_cast<size_t>(data)]);
        current.Delete(srcIndex);
        current.Insert(tgtIndex - delta, data);
        current.SetCurSel(tgtIndex - delta);
        Changed();
        EnableControls();
    }

    void OnUp()
    {
        int cIndex = current.selected;
        int cCount = current.Count();
        if (cIndex >= cCount - 1 || cIndex <= 0)
            return;
        MoveItem(cIndex, cIndex - 1);
    }

    void OnDown()
    {
        int cIndex = current.selected;
        int cCount = current.Count();
        if (cIndex >= cCount - 2)
            return;
        MoveItem(cIndex, cIndex + 2);
    }

    // IDB_CTB_RESET: the toolbar's default (WM_USER_TBRESET), both lists filled again; the buttons'
    // enabling is left as it was (native calls no EnableControls here)
    void OnReset()
    {
        toolBar_ = MainToolBarLoad(kind_, MainToolBarDefault(kind_));
        FillLists();
        Changed();
    }

    // LBN_DBLCLK
    void DoubleClicked(const ToolBarCustomizeListBox& list)
    {
        if (&list == &current)
            OnRemove();
        if (&list == &available)
            OnAdd();
    }

    // DL_BEGINDRAG at the row 'index' under the pointer (LBItemFromPt; -1 none) of 'list': false when
    // the drag is refused - the current list's end entry and past it, as native refuses them, and any
    // current row without a button (below the rows, or the end entry of a toolbar holding a button the
    // list does not show), which native lets begin and whose drop on a row inserts what lies before its
    // buttons (MoveItem with LB_ERR's data)
    bool BeginDrag(const ToolBarCustomizeListBox& list, int index)
    {
        drag_ = &list == &available ? Drag::Available : Drag::Current;
        dragIndex_ = index;
        if (drag_ == Drag::Current &&
            (dragIndex_ >= static_cast<int>(toolBar_.size()) || current.ItemData(dragIndex_) == -1))
        {
            drag_ = Drag::None;
            return false;
        }
        return true;
    }
    Drag Dragging() const { return drag_; }
    int DragIndex() const { return dragIndex_; }

    // DL_DROPPED: 'currentIndex' the current list's row under the pointer (-1 none), 'overAvailable'
    // the pointer over "Available toolbar buttons:" (WindowFromPoint)
    void Dropped(int currentIndex, bool overAvailable)
    {
        if (drag_ == Drag::Available && currentIndex != -1)
        {
            current.SetCurSel(currentIndex);
            OnAdd();
            current.SetCurSel(currentIndex);
        }
        if (drag_ == Drag::Current)
        {
            if (overAvailable || currentIndex == -1) // also outside both lists, as the cursor says
                OnRemove();
            else
            {
                if (dragIndex_ != currentIndex && currentIndex != dragIndex_ + 1)
                    MoveItem(dragIndex_, currentIndex);
            }
        }
        drag_ = Drag::None;
    }
    // DL_CANCELDRAG
    void CancelDrag() { drag_ = Drag::None; }

private:
    void Changed()
    {
        if (changed)
            changed();
    }

    // CToolBar::InsertItem2 by position: past the end, at the end
    bool InsertItem(int position, const MainToolBarItem& item)
    {
        if (position == -1 || position < -1 || position > static_cast<int>(toolBar_.size()))
            position = static_cast<int>(toolBar_.size());
        toolBar_.insert(toolBar_.begin() + position, item);
        return true;
    }

    // CToolBar::RemoveItem by position
    bool RemoveItem(int position)
    {
        if (position < 0 || position >= static_cast<int>(toolBar_.size()))
            return false;
        toolBar_.erase(toolBar_.begin() + position);
        return true;
    }

    // EnumButtons: the separator, then OnEnumButton's list (each FillTII'd with its name)
    void EnumButtons()
    {
        all_.clear();
        MainToolBarItem separator;
        separator.separator = true;
        all_.push_back(separator);
        for (const int* tbbe = MainToolBarOffer(kind_); *tbbe != TBBE_TERMINATOR; tbbe++)
        {
            MainToolBarItem item;
            if (MainToolBarFillItem(kind_, *tbbe, item))
                all_.push_back(item);
        }
    }

    bool PresentInToolBar(unsigned id) const
    {
        for (const MainToolBarItem& item : toolBar_)
            if (id == item.id)
                return true;
        return false;
    }

    bool FindIndex(unsigned id, int& index) const
    {
        // past the separator
        for (size_t i = 1; i < all_.size(); i++)
            if (id == all_[i].id)
            {
                index = static_cast<int>(i);
                return true;
            }
        return false;
    }

    void FillLists()
    {
        available.ResetContent();
        current.ResetContent();
        for (size_t i = 0; i < all_.size(); i++)
            if (i == 0 || !PresentInToolBar(all_[i].id))
                available.Insert(-1, static_cast<int>(i));
        for (const MainToolBarItem& item : toolBar_)
        {
            int index = 0;
            if (!item.separator && !FindIndex(item.id, index))
                continue; // a button the dialog does not offer: on the toolbar, not in the list
            current.Insert(-1, index);
        }
        current.Insert(-1, -1); // the end entry
        available.SetCurSel(0);
        current.SetCurSel(0);
    }

    void EnableControls()
    {
        int cIndex = current.selected;
        int cCount = current.Count();
        removeEnabled_ = cIndex < cCount - 1;
        upEnabled_ = cIndex < cCount - 1 && cIndex > 0;
        downEnabled_ = cIndex < cCount - 2;
    }

    MainToolBarKind kind_;
    std::vector<MainToolBarItem> toolBar_;
    std::vector<MainToolBarItem> all_;
    bool removeEnabled_ = false, upEnabled_ = false, downEnabled_ = false;
    Drag drag_ = Drag::None;
    int dragIndex_ = -1;
};
