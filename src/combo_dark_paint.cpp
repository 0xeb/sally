// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "combo_dark_paint.h"

#include "common/ui/ComboListItem.h"

#include <vector>

BOOL ComboDarkGetEditChildRect(HWND combo, RECT* editRectInParent)
{
    if (combo == NULL || editRectInParent == NULL || !IsWindow(combo))
        return FALSE;

    COMBOBOXINFO cbi = {0};
    cbi.cbSize = sizeof(cbi);
    if (!GetComboBoxInfo(combo, &cbi))
        return FALSE;

    HWND item = cbi.hwndItem;
    if (item == NULL || item == combo || !IsWindow(item))
        return FALSE;

    if (!GetWindowRect(item, editRectInParent))
        return FALSE;
    MapWindowPoints(NULL, combo, (POINT*)editRectInParent, 2);
    return TRUE;
}

void ComboDarkDrawSelectedItem(HWND combo, HDC dc, const RECT& client, const RECT& dropButton,
                               const ComboDarkColors& colors)
{
    if (combo == NULL || dc == NULL || !IsWindow(combo))
        return;

    LRESULT sel = SendMessage(combo, CB_GETCURSEL, 0, 0);
    if (sel == CB_ERR)
        return;
    LRESULT len = SendMessageW(combo, CB_GETLBTEXTLEN, (WPARAM)sel, 0);
    if (len == CB_ERR || len <= 0)
        return;

    std::vector<wchar_t> text((size_t)len + 1, 0);
    if (SendMessageW(combo, CB_GETLBTEXT, (WPARAM)sel, (LPARAM)text.data()) == CB_ERR)
        return;

    const CommandLineRect area = ComboDarkItemRect({client.left, client.top, client.right, client.bottom},
                                                   {dropButton.left, dropButton.top, dropButton.right, dropButton.bottom});
    RECT item = {area.left, area.top, area.right, area.bottom};
    if (item.right <= item.left || item.bottom <= item.top)
        return;

    const BOOL enabled = IsWindowEnabled(combo);
    const BOOL focused = (GetFocus() == combo);
    if (enabled && focused)
    {
        HBRUSH brush = CreateSolidBrush(colors.Highlight);
        if (brush != NULL)
        {
            FillRect(dc, &item, brush);
            DeleteObject(brush);
        }
    }

    HFONT font = (HFONT)SendMessage(combo, WM_GETFONT, 0, 0);
    HGDIOBJ oldFont = (font != NULL) ? SelectObject(dc, font) : NULL;
    int oldMode = SetBkMode(dc, TRANSPARENT);
    COLORREF oldText = SetTextColor(dc, !enabled  ? colors.DisabledText
                                        : focused ? colors.HighlightText
                                                  : colors.InputText);
    DrawTextW(dc, text.data(), -1, &item,
              DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX | DT_END_ELLIPSIS);
    SetTextColor(dc, oldText);
    SetBkMode(dc, oldMode);
    if (oldFont != NULL)
        SelectObject(dc, oldFont);
}
