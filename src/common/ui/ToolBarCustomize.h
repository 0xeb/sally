// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "MainToolBarButtons.h"
#include "resource.rh2"

#include <climits>
#include <cwctype>
#include <functional>
#include <string>
#include <vector>

enum class MainToolBarKind
{
    Top,
    Middle,
    Left,
    Right,
};

struct MainToolBarButtonCommand
{
    unsigned short id, leftId, rightId;
};

inline const MainToolBarButtonCommand MainToolBarButtonCommands[TBBE_TERMINATOR] = {
          {CM_CONNECTNET, 0, 0},
          {CM_DISCONNECTNET, 0, 0},
          {CM_CREATEDIR, 0, 0},
          {CM_FINDFILE, 0, 0},
          {CM_ACTIVEVIEWMODE, CM_LEFTVIEWMODE, CM_RIGHTVIEWMODE},
          {0, 0, 0},
          {CM_ACTIVENAME, CM_LEFTNAME, CM_RIGHTNAME},
          {CM_ACTIVEEXT, CM_LEFTEXT, CM_RIGHTEXT},
          {CM_ACTIVESIZE, CM_LEFTSIZE, CM_RIGHTSIZE},
          {CM_ACTIVETIME, CM_LEFTTIME, CM_RIGHTTIME},
          {0, 0, 0},
          {CM_ACTIVEPARENTDIR, CM_LPARENTDIR, CM_RPARENTDIR},
          {CM_ACTIVEROOTDIR, CM_LROOTDIR, CM_RROOTDIR},
          {CM_CHANGEFILTER, CM_LCHANGEFILTER, CM_RCHANGEFILTER},
          {CM_ACTIVEBACK, CM_LBACK, CM_RBACK},
          {CM_ACTIVEFORWARD, CM_LFORWARD, CM_RFORWARD},
          {CM_ACTIVEREFRESH, CM_LEFTREFRESH, CM_RIGHTREFRESH},
          {CM_SWAPPANELS, 0, 0},
          {CM_PROPERTIES, 0, 0},
          {CM_USERMENUDROP, 0, 0},
          {CM_DOSSHELL, 0, 0},
          {CM_COPYFILES, 0, 0},
          {CM_MOVEFILES, 0, 0},
          {CM_DELETEFILES, 0, 0},
          {CM_COMPRESS, 0, 0},
          {CM_UNCOMPRESS, 0, 0},
          {CM_RENAMEFILE, 0, 0},
          {CM_CHANGECASE, 0, 0},
          {CM_VIEW, 0, 0},
          {CM_EDIT, 0, 0},
          {CM_CLIPCUT, 0, 0},
          {CM_CLIPCOPY, 0, 0},
          {CM_CLIPPASTE, 0, 0},
          {CM_CHANGEATTR, 0, 0},
          {CM_COMPAREDIRS, 0, 0},
          {CM_DRIVEINFO, 0, 0},
          {CM_LCHANGEDRIVE, CM_LCHANGEDRIVE, 0},
          {CM_ACTIVESELECT, 0, 0},
          {CM_ACTIVEUNSELECT, 0, 0},
          {CM_ACTIVEINVERTSEL, 0, 0},
          {CM_ACTIVESELECTALL, 0, 0},
          {CM_PACK, 0, 0},
          {CM_UNPACK, 0, 0},
          {CM_OPENACTUALFOLDER, 0, 0},
          {CM_OPENDESKTOP, 0, 0},
          {CM_OPENMYCOMP, 0, 0},
          {CM_OPENCONROLPANEL, 0, 0},
          {CM_OPENPRINTERS, 0, 0},
          {CM_OPENNETNEIGHBOR, 0, 0},
          {CM_OPENRECYCLEBIN, 0, 0},
          {CM_OPENFONTS, 0, 0},
          {CM_RCHANGEDRIVE, 0, CM_RCHANGEDRIVE},
          {CM_HELP_CONTENTS, 0, 0},
          {CM_HELP_CONTEXT, 0, 0},
          {CM_SEC_PERMISSIONS, 0, 0},
          {CM_CONVERTFILES, 0, 0},
          {CM_ACTIVEUNSELECTALL, 0, 0},
          {CM_MENU, 0, 0},
          {CM_ALTVIEW, 0, 0},
          {CM_EXIT, 0, 0},
          {CM_OCCUPIEDSPACE, 0, 0},
          {CM_EDITNEW, 0, 0},
          {CM_ACTIVE_CHANGEDIR, CM_LEFT_CHANGEDIR, CM_RIGHT_CHANGEDIR},
          {CM_OPENHOTPATHS, 0, 0},
          {CM_CONTEXTMENU, 0, 0},
          {CM_VIEW_WITH, 0, 0},
          {CM_EDIT_WITH, 0, 0},
          {CM_CALCDIRSIZES, 0, 0},
          {CM_FILEHISTORY, 0, 0},
          {CM_DIRHISTORY, 0, 0},
          {CM_OPENHOTPATHSDROP, 0, 0},
          {CM_USERMENU, 0, 0},
          {CM_EMAILFILES, 0, 0},
          {CM_ACTIVEZOOMPANEL, 0, 0},
          {CM_SHARES, 0, 0},
          {CM_FULLSCREEN, 0, 0},
          {CM_GOTO_PREV_SEL, 0, 0},
          {CM_GOTO_NEXT_SEL, 0, 0},
          {CM_RESELECT, 0, 0},
          {CM_CLIPPASTELINKS, 0, 0},
          {CM_AFOCUSSHORTCUT, 0, 0},
          {CM_STORESEL, 0, 0},
          {CM_RESTORESEL, 0, 0},
          {CM_NEWDROP, 0, 0},
          {CM_SELECTBYFOCUSEDEXT, 0, 0},
          {CM_UNSELECTBYFOCUSEDEXT, 0, 0},
          {CM_SELECTBYFOCUSEDNAME, 0, 0},
          {CM_UNSELECTBYFOCUSEDNAME, 0, 0},
          {CM_OPEN_FOLDER_DROP, 0, 0},
          {CM_CONFIGURATION, 0, 0},
          {CM_DIRMENU, 0, 0},
          {CM_OPEN_IN_OTHER_PANEL_ACT, 0, 0},
          {CM_OPEN_IN_OTHER_PANEL, 0, 0},
          {CM_ACTIVE_AS_OTHER, CM_LEFT_AS_OTHER, CM_RIGHT_AS_OTHER},
          {CM_HIDE_SELECTED_NAMES, 0, 0},
          {CM_HIDE_UNSELECTED_NAMES, 0, 0},
          {CM_SHOW_ALL_NAME, 0, 0},
          {CM_OPENPERSONAL, 0, 0},
          {CM_ACTIVE_SMARTMODE, CM_LEFT_SMARTMODE, CM_RIGHT_SMARTMODE},
};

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

constexpr const wchar_t* MainToolBarDefaultLeft = L"36";
constexpr const wchar_t* MainToolBarDefaultRight = L"51";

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

inline bool MainToolBarFillItem(MainToolBarKind kind, int tbbe, MainToolBarItem& item)
{
    if (tbbe < -1 || tbbe >= TBBE_TERMINATOR)
        return false;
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
        if (value < TBBE_TERMINATOR)
            value = value * 10 + (token[i] - L'0');
    const bool number = i > digits;
    while (i < token.size() && std::iswspace(token[i]))
        i++;
    if (negative)
        value = -value;
    return number && i == token.size() && value >= -1 && value < TBBE_TERMINATOR ? value : TBBE_TERMINATOR;
}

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

struct ToolBarCustomizeListMessage
{
    enum class Kind
    {
        ResetContent,
        Insert,
        Delete,
        SetCurSel,
    };
    Kind kind = Kind::ResetContent;
    int index = -1;
    int data = 0;
    bool operator==(const ToolBarCustomizeListMessage& other) const
    {
        return kind == other.kind && index == other.index && data == other.data;
    }
};

struct ToolBarCustomizeListBox
{
    std::vector<int> data;
    int selected = -1;
    std::function<void(const ToolBarCustomizeListMessage&)> sent;

    int Count() const { return static_cast<int>(data.size()); }
    int ItemData(int index) const
    {
        return index >= 0 && index < Count() ? data[static_cast<size_t>(index)] : -1;
    }
    void ResetContent()
    {
        data.clear();
        selected = -1;
        Send({ToolBarCustomizeListMessage::Kind::ResetContent, -1, 0});
    }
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

class ToolBarCustomizeModel
{
public:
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
    std::function<void()> changed;

    MainToolBarKind Kind() const { return kind_; }
    const std::vector<MainToolBarItem>& ToolBar() const { return toolBar_; }
    const std::vector<MainToolBarItem>& Items() const { return all_; }
    bool RemoveEnabled() const { return removeEnabled_; }
    bool UpEnabled() const { return upEnabled_; }
    bool DownEnabled() const { return downEnabled_; }

    void Init()
    {
        EnumButtons();
        FillLists();
        EnableControls();
    }

    void SelChange(ToolBarCustomizeListBox& list, int index)
    {
        if (index >= -1 && index < list.Count())
            list.selected = index;
        EnableControls();
    }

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
            available.SetCurSel(0);
            available.SetCurSel(aIndex);
            current.Insert(cIndex, data);
            current.SetCurSel(cIndex + 1);
            Changed();
        }
        EnableControls();
    }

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
            if (data != 0)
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

    void OnReset()
    {
        toolBar_ = MainToolBarLoad(kind_, MainToolBarDefault(kind_));
        FillLists();
        Changed();
    }

    void DoubleClicked(const ToolBarCustomizeListBox& list)
    {
        if (&list == &current)
            OnRemove();
        if (&list == &available)
            OnAdd();
    }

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
            if (overAvailable || currentIndex == -1)
                OnRemove();
            else
            {
                if (dragIndex_ != currentIndex && currentIndex != dragIndex_ + 1)
                    MoveItem(dragIndex_, currentIndex);
            }
        }
        drag_ = Drag::None;
    }
    void CancelDrag() { drag_ = Drag::None; }

private:
    void Changed()
    {
        if (changed)
            changed();
    }

    bool InsertItem(int position, const MainToolBarItem& item)
    {
        if (position == -1 || position < -1 || position > static_cast<int>(toolBar_.size()))
            position = static_cast<int>(toolBar_.size());
        toolBar_.insert(toolBar_.begin() + position, item);
        return true;
    }

    bool RemoveItem(int position)
    {
        if (position < 0 || position >= static_cast<int>(toolBar_.size()))
            return false;
        toolBar_.erase(toolBar_.begin() + position);
        return true;
    }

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
                continue;
            current.Insert(-1, index);
        }
        current.Insert(-1, -1);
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
