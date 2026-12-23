// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <commctrl.h>

#define ListView_SetItemTextW(hwndLV, i, iSubItem_, pszText_)                    \
    {                                                                            \
        LV_ITEMW _ms_lvi;                                                        \
        _ms_lvi.iSubItem = iSubItem_;                                            \
        _ms_lvi.pszText = pszText_;                                              \
        SNDMSG((hwndLV), LVM_SETITEMTEXTW, (WPARAM)(i), (LPARAM)(LV_ITEM*)&_ms_lvi); \
    }

#define ListView_InsertItemW(hwndLV, pitem) \
    ((int)SNDMSG((hwndLV), LVM_INSERTITEMW, 0, (LPARAM)(const LV_ITEMW*)(pitem)))

#define ListView_GetItemW(hwndLV, pitem) \
    ((BOOL)SNDMSG((hwndLV), LVM_GETITEMW, 0, (LPARAM)(LV_ITEMW*)(pitem)))

#define ListView_InsertColumnW(hwndLV, iCol, pcolW) \
    ((int)SNDMSG((hwndLV), LVM_INSERTCOLUMNW, (WPARAM)(int)(iCol), (LPARAM)(const LVCOLUMNW*)(pcolW)))

#define ListView_GetItemTextW(hwndLV, i, iSubItem_, pszText_, cchTextMax_) \
    {                                                                      \
        LV_ITEMW _ms_lvi;                                                  \
        _ms_lvi.iSubItem = iSubItem_;                                      \
        _ms_lvi.cchTextMax = cchTextMax_;                                  \
        _ms_lvi.pszText = pszText_;                                        \
        SNDMSG((hwndLV), LVM_GETITEMTEXTW, (WPARAM)(i), (LPARAM)(LV_ITEM*)&_ms_lvi); \
    }
