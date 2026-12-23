// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SALLY_MENU_ITEM_TEXT_STANDALONE
#include "precomp.h"
#endif

#include "menu_item_text.h"
#include "common/SalText.h"
#include "common/ui/MenuItemColumns.h"
#include "common/ui/MenuKeys.h"

#include <cwchar>

BOOL ReadMenuItemTextW(HMENU hMenu, int item, std::wstring& out, BOOL byPosition)
{
    out.clear();

    // Ask for the length only. With dwTypeData NULL and MIIM_STRING set, cch comes back
    // as the character count excluding the terminator.
    MENUITEMINFOW mii;
    ZeroMemory(&mii, sizeof(mii));
    mii.cbSize = sizeof(mii);
    mii.fMask = MIIM_STRING | MIIM_FTYPE;
    mii.dwTypeData = NULL;
    mii.cch = 0;
    if (!GetMenuItemInfoW(hMenu, item, byPosition, &mii))
        return FALSE;

    // Separators and bitmap items carry no string; asking for one would be meaningless
    // rather than merely empty, so say so instead of returning an empty success.
    if (mii.fType & (MFT_SEPARATOR | MFT_BITMAP))
        return FALSE;

    if (mii.cch == 0)
        return TRUE;

    // +1 for the terminator GetMenuItemInfoW writes.
    out.resize(mii.cch);
    mii.fMask = MIIM_STRING;
    mii.dwTypeData = &out[0];
    mii.cch = (UINT)out.size() + 1;
    if (!GetMenuItemInfoW(hMenu, item, byPosition, &mii))
    {
        out.clear();
        return FALSE;
    }

    // The second call reports what it actually wrote, which can be shorter than the
    // first call promised if the menu changed underneath us.
    out.resize(mii.cch);
    return TRUE;
}

std::wstring DecorateMenuActionTextW(const wchar_t* baseText, const wchar_t* actionText)
{
    return DecorateMenuAction(baseText ? baseText : L"", actionText ? actionText : L"");
}

// CharUpperBuffW is the wide sibling of the CharUpper call that built the byte-indexed
// UpperCase table this code used to consult, so case folding stays the one the rest of
// Sally applies rather than the CRT's locale-dependent notion.
static wchar_t UpperW(wchar_t ch)
{
    SalCharUpperBuff(&ch, 1);
    return ch;
}

CMenuItemKeyMatch MatchMenuItemKeyW(const wchar_t* text, wchar_t key)
{
    // the rule shared with the Qt frontend (common/ui/MenuKeys.h)
    switch (MatchMenuKey(text, key, UpperW))
    {
    case MenuKeyMatch::Prefix:
        return mikmPrefix;
    case MenuKeyMatch::FirstChar:
        return mikmFirstChar;
    default:
        return mikmNone;
    }
}

void SplitMenuItemColumnsW(const wchar_t* text, BOOL threeCol, CMenuItemColumnsW& out)
{
    // common/ui/MenuItemColumns.h: the split the Qt frontend shares
    const MenuItemColumns columns = SplitMenuItemColumns(text, threeCol != FALSE);
    auto set = [text](const MenuItemColumnSpan& span, const wchar_t*& at, int& length) {
        at = span.present ? text + span.begin : NULL;
        length = span.present ? (int)span.length : 0;
    };
    set(columns.l1, out.L1, out.L1Len);
    set(columns.l2, out.L2, out.L2Len);
    set(columns.r, out.R, out.RLen);
}
