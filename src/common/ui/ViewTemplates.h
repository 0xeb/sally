// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The panels' view templates (CViewTemplates), toolkit-neutral: the ten slots shared by both
// panels - 0 the unsupported tree, 1-6 Brief, Detailed, Icons, Thumbnails, Tiles and Types, 7-9
// Detailed views of the user's (undefined while unnamed) - each with its columns (VIEW_SHOW_*),
// the standard columns' widths and fixed flags per panel and Smart Column Mode per panel; the
// "View Templates" key as native writes and reads it; and the Views page's rules for a slot
// (rename, delete, move, the header's buttons).

#include "common/ConfigHotPaths.h" // ConfigHeaderButton
#include "common/IRegistry.h"
#include "ViewModeMenu.h"          // ViewTemplateCount, ViewTemplateDefault

#include <array>
#include <cstdint>
#include <cwchar>
#include <string>
#include <vector>

constexpr const wchar_t* ViewTemplatesKey = L"View Templates"; // SALAMANDER_VIEWTEMPLATES_REG
constexpr int ViewStandardColumnsCount = 9;                     // STANDARD_COLUMNS_COUNT
constexpr int ViewTemplateFirstUser = 7;                        // the Views page: the slots above 6

// VIEW_SHOW_*: the standard columns a view shows (Name always)
enum ViewShowFlag : std::uint32_t
{
    ViewShowExtension = 0x01,
    ViewShowDosName = 0x02,
    ViewShowSize = 0x04,
    ViewShowType = 0x08,
    ViewShowDate = 0x10,
    ViewShowTime = 0x20,
    ViewShowAttributes = 0x40,
    ViewShowDescription = 0x80,
};

// the standard columns in their fixed order (StdColumnsPrivate)
enum ViewStandardColumn : int
{
    ViewColumnName,
    ViewColumnExt,
    ViewColumnDosName,
    ViewColumnSize,
    ViewColumnType,
    ViewColumnDate,
    ViewColumnTime,
    ViewColumnAttr,
    ViewColumnDescription,
};

// each standard column's flag (Name: 0, always shown)
constexpr std::uint32_t ViewStandardColumnFlags[ViewStandardColumnsCount] = {
    0, ViewShowExtension, ViewShowDosName, ViewShowSize, ViewShowType, ViewShowDate, ViewShowTime, ViewShowAttributes,
    ViewShowDescription};

// VIEW_MODE_* (spl_com.h)
enum ViewTemplateMode : std::uint32_t
{
    ViewModeTree = 1,
    ViewModeBrief = 2,
    ViewModeDetailed = 3,
    ViewModeIcons = 4,
    ViewModeThumbnails = 5,
    ViewModeTiles = 6,
};

// CColumnConfig: a standard column's width and fixed flag in each panel (widths of 16 bits)
struct ViewColumnConfig
{
    unsigned leftWidth = 0;
    unsigned rightWidth = 0;
    bool leftFixed = false;
    bool rightFixed = false;

    bool operator==(const ViewColumnConfig& o) const
    {
        return leftWidth == o.leftWidth && rightWidth == o.rightWidth && leftFixed == o.leftFixed && rightFixed == o.rightFixed;
    }
};

// CViewTemplate
struct ViewTemplate
{
    std::uint32_t mode = ViewModeDetailed;
    std::wstring name;       // empty: the view is not defined
    std::uint32_t flags = 0; // VIEW_SHOW_*
    std::array<ViewColumnConfig, ViewStandardColumnsCount> columns{};
    bool leftSmartMode = true;
    bool rightSmartMode = true;

    bool Defined() const { return !name.empty(); }
    bool SmartMode(bool left) const { return left ? leftSmartMode : rightSmartMode; }
    void SetSmartMode(bool left, bool on) { (left ? leftSmartMode : rightSmartMode) = on; }
    unsigned Width(int column, bool left) const
    {
        const ViewColumnConfig& c = columns[static_cast<size_t>(column)];
        return left ? c.leftWidth : c.rightWidth;
    }
    bool Fixed(int column, bool left) const
    {
        const ViewColumnConfig& c = columns[static_cast<size_t>(column)];
        return left ? c.leftFixed : c.rightFixed;
    }
    // a width as the header keeps it (16 bits) and the column fixed or automatic
    void SetColumn(int column, bool left, unsigned width, bool fixed)
    {
        ViewColumnConfig& c = columns[static_cast<size_t>(column)];
        (left ? c.leftWidth : c.rightWidth) = width & 0xffffu;
        (left ? c.leftFixed : c.rightFixed) = fixed;
    }

    bool operator==(const ViewTemplate& o) const
    {
        return mode == o.mode && name == o.name && flags == o.flags && columns == o.columns &&
               leftSmartMode == o.leftSmartMode && rightSmartMode == o.rightSmartMode;
    }
};

// The language's names of the slots: the tree (IDS_TREE_VIEW) and the six built-in views
// (ViewTemplateDefaultNameIds: Brief ... Types)
struct ViewTemplateNames
{
    std::wstring tree;
    std::array<std::wstring, 6> builtIn;
};

// The views' order as the Views page left it: for each slot, the slot its view stood in before. Unmoved: its own
inline std::array<int, ViewTemplateCount> ViewOrderUnmoved()
{
    std::array<int, ViewTemplateCount> order{};
    for (int i = 0; i < ViewTemplateCount; i++)
        order[static_cast<size_t>(i)] = i;
    return order;
}

class ViewTemplates
{
public:
    std::array<ViewTemplate, ViewTemplateCount> items;

    // CViewTemplates(): the defaults - Detailed with Size, Date, Time and Attr, Types with Type too,
    // the user slots empty, every width automatic and 0, Smart Mode on
    explicit ViewTemplates(const ViewTemplateNames& names = ViewTemplateNames())
    {
        Set(0, ViewModeTree, names.tree, 0, true, true);
        const std::uint32_t modes[6] = {ViewModeBrief, ViewModeDetailed, ViewModeIcons, ViewModeThumbnails, ViewModeTiles,
                                        ViewModeDetailed};
        const std::uint32_t flags[6] = {0, ViewShowSize | ViewShowDate | ViewShowTime | ViewShowAttributes, 0, 0, 0,
                                        ViewShowSize | ViewShowType | ViewShowDate | ViewShowTime | ViewShowAttributes};
        for (int i = 0; i < 6; i++)
            Set(i + 1, modes[i], names.builtIn[static_cast<size_t>(i)], flags[i], true, true);
        for (int i = ViewTemplateFirstUser; i < ViewTemplateCount; i++)
            Set(i, ViewModeDetailed, std::wstring(), 0, true, true);
    }

    // Set: the name, columns and Smart Modes (the mode when given)
    void Set(int index, const std::wstring& name, std::uint32_t flags, bool leftSmartMode, bool rightSmartMode)
    {
        if (!InRange(index))
            return;
        ViewTemplate& t = items[static_cast<size_t>(index)];
        t.name = name;
        t.flags = flags;
        t.leftSmartMode = leftSmartMode;
        t.rightSmartMode = rightSmartMode;
    }
    void Set(int index, std::uint32_t mode, const std::wstring& name, std::uint32_t flags, bool leftSmartMode,
             bool rightSmartMode)
    {
        if (!InRange(index))
            return;
        items[static_cast<size_t>(index)].mode = mode;
        Set(index, name, flags, leftSmartMode, rightSmartMode);
    }

    static bool InRange(int index) { return index >= 0 && index < ViewTemplateCount; }

    // the built-in slots' names, the language's (CViewTemplates::Load: the user cannot change them)
    void SetBuiltInNames(const ViewTemplateNames& names)
    {
        items[0].name = names.tree;
        for (int i = 1; i < ViewTemplateFirstUser; i++)
            items[static_cast<size_t>(i)].name = names.builtIn[static_cast<size_t>(i - 1)];
    }

    // SwapItems: two slots exchanged whole; the first two (the tree, Brief) never move
    bool SwapItems(int index1, int index2)
    {
        if (index1 < 2 || index2 < 2 || index1 >= ViewTemplateCount || index2 >= ViewTemplateCount)
            return false;
        std::swap(items[static_cast<size_t>(index1)], items[static_cast<size_t>(index2)]);
        return true;
    }

    // CleanName: the spaces at both ends trimmed; false when nothing is left
    static bool CleanName(std::wstring& name)
    {
        const size_t first = name.find_first_not_of(L' ');
        if (first == std::wstring::npos)
        {
            name.clear();
            return false;
        }
        name = name.substr(first, name.find_last_not_of(L' ') - first + 1);
        return true;
    }

    // IsViewTemplateValid: a view a panel can be given (not the tree, named)
    bool IsValid(int index) const { return index >= 1 && InRange(index) && items[static_cast<size_t>(index)].Defined(); }

    // SelectViewTemplate's choice: the tree is refused (-1), an undefined view becomes Detailed
    int Chosen(int index) const
    {
        if (!InRange(index) || index == 0)
            return -1;
        return items[static_cast<size_t>(index)].Defined() ? index : ViewTemplateDefault;
    }

    // SaveColumns: eighteen hexadecimal fields, the left panel's nine then the right's, each the
    // width with the fixed flag in bit 16
    static std::wstring SaveColumns(const std::array<ViewColumnConfig, ViewStandardColumnsCount>& columns)
    {
        std::wstring value;
        for (int half = 0; half < 2; half++)
            for (int i = 0; i < ViewStandardColumnsCount; i++)
            {
                const ViewColumnConfig& c = columns[static_cast<size_t>(i)];
                if (half > 0 || i > 0)
                    value.push_back(L',');
                const std::uint32_t data = half == 0 ? ((c.leftWidth & 0xffffu) | (c.leftFixed ? 0x10000u : 0u))
                                                     : ((c.rightWidth & 0xffffu) | (c.rightFixed ? 0x10000u : 0u));
                wchar_t field[16];
                std::swprintf(field, 16, L"%x", static_cast<unsigned>(data));
                value += field;
            }
        return value;
    }

    // LoadColumns: a field of the left half sets both panels, of the right half the right panel; a
    // field that is not hexadecimal is skipped; widths over 2000 are read as 2000
    static void LoadColumns(std::array<ViewColumnConfig, ViewStandardColumnsCount>& columns, const std::wstring& value)
    {
        size_t start = 0;
        int token = 0;
        while (start <= value.size() && token < 2 * ViewStandardColumnsCount)
        {
            const size_t separator = value.find(L',', start);
            const std::wstring field = value.substr(start, separator == std::wstring::npos ? std::wstring::npos : separator - start);
            wchar_t* end = nullptr;
            const unsigned long parsed = std::wcstoul(field.c_str(), &end, 16);
            if (end != field.c_str() && *end == 0)
            {
                const std::uint32_t data = static_cast<std::uint32_t>(parsed);
                ViewColumnConfig& c = columns[static_cast<size_t>(token % ViewStandardColumnsCount)];
                unsigned width = data & 0xffffu;
                if (width > 2000)
                    width = 2000;
                const bool fixed = (data & 0x10000u) != 0;
                if (token < ViewStandardColumnsCount)
                {
                    c.leftWidth = width;
                    c.leftFixed = fixed;
                }
                c.rightWidth = width;
                c.rightFixed = fixed;
            }
            ++token;
            if (separator == std::wstring::npos)
                break;
            start = separator + 1;
        }
    }

    // --- the Views page (CCfgPageView)

    // GetEnabledFunctions: Modify for a user slot; Delete, Up (not the first user slot) and Down (not
    // the last) once it is named
    unsigned PageButtons(int index) const
    {
        unsigned mask = 0;
        if (index >= ViewTemplateFirstUser && index < ViewTemplateCount)
        {
            mask |= ConfigHeaderModify;
            if (items[static_cast<size_t>(index)].Defined())
            {
                mask |= ConfigHeaderDelete;
                if (index > ViewTemplateFirstUser)
                    mask |= ConfigHeaderUp;
                if (index < ViewTemplateCount - 1)
                    mask |= ConfigHeaderDown;
            }
        }
        return mask;
    }

    // LVN_ENDLABELEDIT (only a user slot is edited): the name cleaned; an undefined slot named
    // starts with Name only; an empty name undefines the slot
    bool Rename(int index, std::wstring name)
    {
        if ((PageButtons(index) & ConfigHeaderModify) == 0)
            return false;
        CleanName(name);
        ViewTemplate& t = items[static_cast<size_t>(index)];
        if (!t.Defined())
            t.flags = 0;
        t.name = name;
        return true;
    }

    // OnDelete: the slot's name cleared (its columns stay until it is named again)
    bool Delete(int index)
    {
        if ((PageButtons(index) & ConfigHeaderDelete) == 0)
            return false;
        items[static_cast<size_t>(index)].name.clear();
        return true;
    }

    // OnMove: the slot exchanged with the one above or below; the new index of the moved view
    // (the same when it cannot move)
    int Move(int index, bool up)
    {
        if ((PageButtons(index) & (up ? ConfigHeaderUp : ConfigHeaderDown)) == 0)
            return index;
        const int other = up ? index - 1 : index + 1;
        return SwapItems(index, other) ? other : index;
    }

    // LoadControls: "Available Columns" lists the columns of Detailed, Types and the user slots
    // (named or not); the tree, Brief, Icons, Thumbnails and Tiles have none
    static bool PageColumnsListed(int index)
    {
        return index >= 2 && index < ViewTemplateCount && index != 3 && index != 4 && index != 5;
    }
    // EnableControls: the list, the widths and the Smart Modes can be changed for a named view only
    bool PageColumnsEnabled(int index) const
    {
        return PageColumnsListed(index) && items[static_cast<size_t>(index)].Defined();
    }
    // the list's rows are the standard columns in their order without Description (CFGP2Flags):
    // Name, Ext, DOS Name, Size, Type, Date, Time, Attr
    static constexpr int PageColumnRows = 8;
    static bool PageRowChecked(const ViewTemplate& t, int row)
    {
        return row == 0 || (row > 0 && row < PageColumnRows && (t.flags & ViewStandardColumnFlags[row]) != 0);
    }
    // StoreControls: the checked rows become the view's columns (Name always; Description dropped)
    static std::uint32_t PageFlags(const std::array<bool, PageColumnRows>& checked)
    {
        std::uint32_t flags = 0;
        for (int row = 1; row < PageColumnRows; row++)
            if (checked[static_cast<size_t>(row)])
                flags |= ViewStandardColumnFlags[row];
        return flags;
    }
};

// BuildColumnsTemplate: the standard columns a view shows, in their order (Name first; the
// Description column never: "not used yet"; DOS Name only where the file system has DOS names)
// GetNextTemplateIndex (files_window_actions.cpp:920-956): from 'current' the next (forward) or previous view template
// that is defined ('defined(i)', i 1..9); wrap - past an end, round to the other; otherwise past an end, 'current'
template <typename Defined>
inline int NextViewTemplate(int current, bool forward, bool wrap, const Defined& defined)
{
    int next = current;
    const int delta = forward ? 1 : -1;
    do
    {
        next += delta;
        if (next > 9)
            next = wrap ? 1 : current;
        else if (next < 1)
            next = wrap ? 9 : current;
    } while (!defined(next) && next != current);
    return next;
}

inline std::vector<int> ViewTemplateShownColumns(std::uint32_t flags, bool dosNames)
{
    std::vector<int> shown{ViewColumnName};
    for (int i = 1; i < ViewStandardColumnsCount; i++)
    {
        if (i == ViewColumnDescription || (i == ViewColumnDosName && !dosNames))
            continue;
        if (flags & ViewStandardColumnFlags[i])
            shown.push_back(i);
    }
    return shown;
}

// CViewTemplates::Load: the keys "1" ... "9" and "0" (slots 0-9); a key is taken only with its Name,
// Flags and Columns (the Smart Modes on when absent); the built-in slots keep the language's names;
// the Types slot is not read before configuration version 23
inline void ReadViewTemplates(IRegistry& registry, HKEY key, DWORD configVersion, ViewTemplates& views)
{
    for (int i = 0; i < ViewTemplateCount; i++)
    {
        if (i == 6 && configVersion < 23)
            continue; // IDS_TYPES_VIEW: the default columns
        const std::wstring keyName = std::to_wstring(i < ViewTemplateCount - 1 ? i + 1 : 0);
        HKEY slot = NULL;
        if (!registry.OpenKeyReadWrite(key, keyName.c_str(), slot).success)
            continue;
        DWORD leftSmart = TRUE, rightSmart = TRUE, flags = 0;
        registry.GetDWord(slot, L"Left Smart Mode", leftSmart);
        registry.GetDWord(slot, L"Right Smart Mode", rightSmart);
        std::wstring name, columns;
        if (registry.GetString(slot, L"Name", name).success && registry.GetDWord(slot, L"Flags", flags).success &&
            registry.GetString(slot, L"Columns", columns).success)
        {
            ViewTemplate& t = views.items[static_cast<size_t>(i)];
            ViewTemplates::LoadColumns(t.columns, columns);
            ViewTemplates::CleanName(name);
            if (i < ViewTemplateFirstUser)
                name = t.name; // the language's: the user cannot change it anyway
            views.Set(i, name, flags, leftSmart != 0, rightSmart != 0);
        }
        registry.CloseKey(slot);
    }
}

// CViewTemplates::Save: every slot's key with Name, Flags, Columns and the Smart Modes
inline void WriteViewTemplates(IRegistry& registry, HKEY key, const ViewTemplates& views)
{
    for (int i = 0; i < ViewTemplateCount; i++)
    {
        const std::wstring keyName = std::to_wstring(i < ViewTemplateCount - 1 ? i + 1 : 0);
        HKEY slot = NULL;
        if (!registry.CreateKey(key, keyName.c_str(), slot).success)
            continue;
        const ViewTemplate& t = views.items[static_cast<size_t>(i)];
        registry.SetString(slot, L"Name", t.name.c_str());
        registry.SetDWord(slot, L"Flags", t.flags);
        registry.SetString(slot, L"Columns", ViewTemplates::SaveColumns(t.columns).c_str());
        registry.SetDWord(slot, L"Left Smart Mode", t.leftSmartMode ? 1 : 0);
        registry.SetDWord(slot, L"Right Smart Mode", t.rightSmartMode ? 1 : 0);
        registry.CloseKey(slot);
    }
}
