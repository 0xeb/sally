// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

struct SalWindowStyleName
{
    const char* Name;
    uint32_t Value;
};

inline constexpr SalWindowStyleName SalWindowStyleNames[] = {
    {"BS_3STATE", 0x5},
    {"BS_AUTO3STATE", 0x6},
    {"BS_AUTOCHECKBOX", 0x3},
    {"BS_AUTORADIOBUTTON", 0x9},
    {"BS_BITMAP", 0x80},
    {"BS_BOTTOM", 0x800},
    {"BS_CENTER", 0x300},
    {"BS_CHECKBOX", 0x2},
    {"BS_COMMANDLINK", 0xE},
    {"BS_DEFCOMMANDLINK", 0xF},
    {"BS_DEFPUSHBUTTON", 0x1},
    {"BS_DEFSPLITBUTTON", 0xD},
    {"BS_FLAT", 0x8000},
    {"BS_GROUPBOX", 0x7},
    {"BS_ICON", 0x40},
    {"BS_LEFT", 0x100},
    {"BS_LEFTTEXT", 0x20},
    {"BS_MULTILINE", 0x2000},
    {"BS_NOTIFY", 0x4000},
    {"BS_OWNERDRAW", 0xB},
    {"BS_PUSHBOX", 0xA},
    {"BS_PUSHBUTTON", 0x0},
    {"BS_PUSHLIKE", 0x1000},
    {"BS_RADIOBUTTON", 0x4},
    {"BS_RIGHT", 0x200},
    {"BS_SPLITBUTTON", 0xC},
    {"BS_TOP", 0x400},
    {"BS_USERBUTTON", 0x8},
    {"BS_VCENTER", 0xC00},
    {"CBS_AUTOHSCROLL", 0x40},
    {"CBS_DISABLENOSCROLL", 0x800},
    {"CBS_DROPDOWN", 0x2},
    {"CBS_DROPDOWNLIST", 0x3},
    {"CBS_HASSTRINGS", 0x200},
    {"CBS_LOWERCASE", 0x4000},
    {"CBS_NOINTEGRALHEIGHT", 0x400},
    {"CBS_OEMCONVERT", 0x80},
    {"CBS_OWNERDRAWFIXED", 0x10},
    {"CBS_OWNERDRAWVARIABLE", 0x20},
    {"CBS_SIMPLE", 0x1},
    {"CBS_SORT", 0x100},
    {"CBS_UPPERCASE", 0x2000},
    {"DS_3DLOOK", 0x4},
    {"DS_ABSALIGN", 0x1},
    {"DS_CENTER", 0x800},
    {"DS_CENTERMOUSE", 0x1000},
    {"DS_CONTEXTHELP", 0x2000},
    {"DS_CONTROL", 0x400},
    {"DS_FIXEDSYS", 0x8},
    {"DS_LOCALEDIT", 0x20},
    {"DS_MODALFRAME", 0x80},
    {"DS_NOFAILCREATE", 0x10},
    {"DS_NOIDLEMSG", 0x100},
    {"DS_SETFONT", 0x40},
    {"DS_SETFOREGROUND", 0x200},
    {"DS_SYSMODAL", 0x2},
    {"DTS_APPCANPARSE", 0x10},
    {"DTS_LONGDATEFORMAT", 0x4},
    {"DTS_RIGHTALIGN", 0x20},
    {"DTS_SHORTDATECENTURYFORMAT", 0xC},
    {"DTS_SHOWNONE", 0x2},
    {"DTS_TIMEFORMAT", 0x9},
    {"DTS_UPDOWN", 0x1},
    {"ES_AUTOHSCROLL", 0x80},
    {"ES_AUTOVSCROLL", 0x40},
    {"ES_CENTER", 0x1},
    {"ES_LEFT", 0x0},
    {"ES_LOWERCASE", 0x10},
    {"ES_MULTILINE", 0x4},
    {"ES_NOHIDESEL", 0x100},
    {"ES_NUMBER", 0x2000},
    {"ES_OEMCONVERT", 0x400},
    {"ES_PASSWORD", 0x20},
    {"ES_READONLY", 0x800},
    {"ES_RIGHT", 0x2},
    {"ES_UPPERCASE", 0x8},
    {"ES_WANTRETURN", 0x1000},
    {"LBS_COMBOBOX", 0x8000},
    {"LBS_DISABLENOSCROLL", 0x1000},
    {"LBS_EXTENDEDSEL", 0x800},
    {"LBS_HASSTRINGS", 0x40},
    {"LBS_MULTICOLUMN", 0x200},
    {"LBS_MULTIPLESEL", 0x8},
    {"LBS_NODATA", 0x2000},
    {"LBS_NOINTEGRALHEIGHT", 0x100},
    {"LBS_NOREDRAW", 0x4},
    {"LBS_NOSEL", 0x4000},
    {"LBS_NOTIFY", 0x1},
    {"LBS_OWNERDRAWFIXED", 0x10},
    {"LBS_OWNERDRAWVARIABLE", 0x20},
    {"LBS_SORT", 0x2},
    {"LBS_USETABSTOPS", 0x80},
    {"LBS_WANTKEYBOARDINPUT", 0x400},
    {"LVS_ALIGNLEFT", 0x800},
    {"LVS_AUTOARRANGE", 0x100},
    {"LVS_EDITLABELS", 0x200},
    {"LVS_ICON", 0x0},
    {"LVS_LIST", 0x3},
    {"LVS_NOCOLUMNHEADER", 0x4000},
    {"LVS_NOLABELWRAP", 0x80},
    {"LVS_NOSCROLL", 0x2000},
    {"LVS_NOSORTHEADER", 0x8000},
    {"LVS_OWNERDATA", 0x1000},
    {"LVS_OWNERDRAWFIXED", 0x400},
    {"LVS_REPORT", 0x1},
    {"LVS_SHAREIMAGELISTS", 0x40},
    {"LVS_SHOWSELALWAYS", 0x8},
    {"LVS_SINGLESEL", 0x4},
    {"LVS_SMALLICON", 0x2},
    {"LVS_SORTASCENDING", 0x10},
    {"LVS_SORTDESCENDING", 0x20},
    {"PBS_MARQUEE", 0x8},
    {"PBS_SMOOTH", 0x1},
    {"PBS_VERTICAL", 0x4},
    {"SBS_BOTTOMALIGN", 0x4},
    {"SBS_HORZ", 0x0},
    {"SBS_SIZEBOX", 0x8},
    {"SBS_SIZEGRIP", 0x10},
    {"SBS_TOPALIGN", 0x2},
    {"SBS_VERT", 0x1},
    {"SS_BITMAP", 0xE},
    {"SS_BLACKFRAME", 0x7},
    {"SS_BLACKRECT", 0x4},
    {"SS_CENTER", 0x1},
    {"SS_CENTERIMAGE", 0x200},
    {"SS_EDITCONTROL", 0x2000},
    {"SS_ENDELLIPSIS", 0x4000},
    {"SS_ENHMETAFILE", 0xF},
    {"SS_ETCHEDFRAME", 0x12},
    {"SS_ETCHEDHORZ", 0x10},
    {"SS_ETCHEDVERT", 0x11},
    {"SS_GRAYFRAME", 0x8},
    {"SS_GRAYRECT", 0x5},
    {"SS_ICON", 0x3},
    {"SS_LEFT", 0x0},
    {"SS_LEFTNOWORDWRAP", 0xC},
    {"SS_NOPREFIX", 0x80},
    {"SS_NOTIFY", 0x100},
    {"SS_OWNERDRAW", 0xD},
    {"SS_PATHELLIPSIS", 0x8000},
    {"SS_REALSIZECONTROL", 0x40},
    {"SS_REALSIZEIMAGE", 0x800},
    {"SS_RIGHT", 0x2},
    {"SS_RIGHTJUST", 0x400},
    {"SS_SIMPLE", 0xB},
    {"SS_SUNKEN", 0x1000},
    {"SS_USERITEM", 0xA},
    {"SS_WHITEFRAME", 0x9},
    {"SS_WHITERECT", 0x6},
    {"SS_WORDELLIPSIS", 0xC000},
    {"TVS_CHECKBOXES", 0x100},
    {"TVS_DISABLEDRAGDROP", 0x10},
    {"TVS_EDITLABELS", 0x8},
    {"TVS_FULLROWSELECT", 0x1000},
    {"TVS_HASBUTTONS", 0x1},
    {"TVS_HASLINES", 0x2},
    {"TVS_INFOTIP", 0x800},
    {"TVS_LINESATROOT", 0x4},
    {"TVS_NOHSCROLL", 0x8000},
    {"TVS_NONEVENHEIGHT", 0x4000},
    {"TVS_NOSCROLL", 0x2000},
    {"TVS_NOTOOLTIPS", 0x80},
    {"TVS_RTLREADING", 0x40},
    {"TVS_SHOWSELALWAYS", 0x20},
    {"TVS_SINGLEEXPAND", 0x400},
    {"TVS_TRACKSELECT", 0x200},
    {"WS_BORDER", 0x800000},
    {"WS_CAPTION", 0xC00000},
    {"WS_CHILD", 0x40000000},
    {"WS_CLIPCHILDREN", 0x2000000},
    {"WS_CLIPSIBLINGS", 0x4000000},
    {"WS_DISABLED", 0x8000000},
    {"WS_DLGFRAME", 0x400000},
    {"WS_EX_ACCEPTFILES", 0x10},
    {"WS_EX_APPWINDOW", 0x40000},
    {"WS_EX_CLIENTEDGE", 0x200},
    {"WS_EX_COMPOSITED", 0x2000000},
    {"WS_EX_CONTEXTHELP", 0x400},
    {"WS_EX_CONTROLPARENT", 0x10000},
    {"WS_EX_DLGMODALFRAME", 0x1},
    {"WS_EX_LAYERED", 0x80000},
    {"WS_EX_LAYOUTRTL", 0x400000},
    {"WS_EX_LEFTSCROLLBAR", 0x4000},
    {"WS_EX_MDICHILD", 0x40},
    {"WS_EX_NOACTIVATE", 0x8000000},
    {"WS_EX_NOINHERITLAYOUT", 0x100000},
    {"WS_EX_NOPARENTNOTIFY", 0x4},
    {"WS_EX_RIGHT", 0x1000},
    {"WS_EX_RTLREADING", 0x2000},
    {"WS_EX_STATICEDGE", 0x20000},
    {"WS_EX_TOOLWINDOW", 0x80},
    {"WS_EX_TOPMOST", 0x8},
    {"WS_EX_TRANSPARENT", 0x20},
    {"WS_EX_WINDOWEDGE", 0x100},
    {"WS_GROUP", 0x20000},
    {"WS_HSCROLL", 0x100000},
    {"WS_MAXIMIZE", 0x1000000},
    {"WS_MAXIMIZEBOX", 0x10000},
    {"WS_MINIMIZE", 0x20000000},
    {"WS_MINIMIZEBOX", 0x20000},
    {"WS_POPUP", 0x80000000},
    {"WS_SYSMENU", 0x80000},
    {"WS_TABSTOP", 0x10000},
    {"WS_THICKFRAME", 0x40000},
    {"WS_VISIBLE", 0x10000000},
    {"WS_VSCROLL", 0x200000},
};

inline bool SalWindowStyleValue(const std::string& name, uint32_t& value)
{
    if (name.size() > 2 && name[0] == '0' && (name[1] == 'x' || name[1] == 'X'))
    {
        value = static_cast<uint32_t>(std::stoul(name, nullptr, 16));
        return true;
    }
    size_t lo = 0, hi = sizeof(SalWindowStyleNames) / sizeof(SalWindowStyleNames[0]);
    while (lo < hi)
    {
        const size_t mid = (lo + hi) / 2;
        const int c = std::strcmp(SalWindowStyleNames[mid].Name, name.c_str());
        if (c == 0)
        {
            value = SalWindowStyleNames[mid].Value;
            return true;
        }
        if (c < 0)
            lo = mid + 1;
        else
            hi = mid;
    }
    return false;
}

inline bool SalWindowStyleValue(const std::vector<std::string>& names, uint32_t& value)
{
    value = 0;
    for (const std::string& name : names)
    {
        uint32_t v;
        if (!SalWindowStyleValue(name, v))
            return false;
        value |= v;
    }
    return true;
}
