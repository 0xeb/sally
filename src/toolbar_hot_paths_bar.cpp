// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "mainwnd.h"
#include "usermenu.h"
#include "toolbar.h"
#include "common/ui/AccessibleWin32.h"
/*
#include "shellib.h"
#include "cfgdlg.h"
#include "execute.h"
extern "C" {
#include "shexreg.h"
}
#include "salshlib.h"
*/

//*****************************************************************************
//
// CHotPathsBar
//

CHotPathsBar::CHotPathsBar(HWND hNotifyWindow, CObjectOrigin origin)
    : CToolBar(hNotifyWindow, origin){
          CALL_STACK_MESSAGE_NONE}

      BOOL CHotPathsBar::CreateButtons()
{
    CALL_STACK_MESSAGE1("CHotPathsBar::CreateButtons()");
    if (HWindow == NULL)
        return FALSE;

    RemoveAllItems();

    SetStyle(TLB_STYLE_IMAGE | TLB_STYLE_TEXT);

    // load icons into own toolbar
    // insert only items and submenus from the top level; the rest will expand as submenus
    int level = 0;
    TLBI_ITEM_INFO2 tii;
    int i;
    for (i = 0; i < HOT_PATHS_COUNT; i++)
    {
        const std::wstring& srcName = MainWindow->HotPaths.GetNameW(i);
        if (!srcName.empty())
        {
            tii.Mask = TLBI_MASK_STYLE | TLBI_MASK_TEXT | TLBI_MASK_ICON | TLBI_MASK_ID;
            tii.Style = TLBI_STYLE_SHOWTEXT;
            std::wstring escapedName;
            escapedName.reserve(srcName.size());
            for (wchar_t ch : srcName)
            {
                escapedName.push_back(ch);
                if (ch == L'&')
                    escapedName.push_back(ch);
            }
            tii.Text = &escapedName[0];
            tii.HIcon = HFavoritIcon;
            tii.ID = CM_ACTIVEHOTPATH_MIN + i;
            InsertItem2(0xFFFFFFFF, TRUE, &tii);
        }
        /*
    switch (item->Type)
    {
      case umitSubmenuEnd:
      {
        level--;
        break;
      }

      case umitSeparator:
      {
        if (level == 0 && item->ShowInToolbar)
        {
          tii.Mask = TLBI_MASK_STYLE;
          tii.Style = TLBI_STYLE_SEPARATOR;
          InsertItem2(0xFFFFFFFF, TRUE, &tii);
        }
        break;
      }

      case umitItem:
      case umitSubmenuBegin:
      {
        if (level == 0 && item->ShowInToolbar)
        {
          tii.Mask = TLBI_MASK_STYLE | TLBI_MASK_TEXT | TLBI_MASK_ICON | TLBI_MASK_ID;
          tii.Style = TLBI_STYLE_SHOWTEXT | TLBI_STYLE_NOPREFIX;
          if (item->Type == umitSubmenuBegin)
            tii.Style |= TLBI_STYLE_WHOLEDROPDOWN | TLBI_STYLE_DROPDOWN;
          wchar_t buff[80];
          lstrcpyn(buff, item->ItemName.c_str(), 80);
          RemoveAmpersands(buff);
          tii.Text = buff;
          tii.HIcon = item->HIcon;
          tii.ID = CM_USERMENU_MIN + i;
          InsertItem2(0xFFFFFFFF, TRUE, &tii);
        }
        if (item->Type == umitSubmenuBegin)
          level++;
        break;
      }
    }
    */
    }
    return TRUE;
}

int CHotPathsBar::GetNeededHeight()
{
    CALL_STACK_MESSAGE_NONE
    // even if we hold no icon, return the correct height
    int height = CToolBar::GetNeededHeight();
    int iconSize = GetIconSizeForSystemDPI(ICONSIZE_16);
    int minH = 3 + iconSize + 3;
    if (height < minH)
        height = minH;
    return height;
}

void CHotPathsBar::Customize()
{
    CALL_STACK_MESSAGE_NONE
    // let it open the HotPaths page
    PostMessage(MainWindow->HWindow, WM_USER_CONFIGURATION, 1, -1);
}

int CHotPathsBar::AccessibleItem(int index) const
{
    int found = -1;
    for (int i = 0; i < Items.Count; i++)
    {
        ItemFacts facts;
        if (GetItemFacts(i, facts) && !facts.separator && ++found == index)
            return i;
    }
    return -1;
}

SalAccessibleNode CHotPathsBar::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::ToolBar, LoadStrW(IDS_ACC_HOTPATHBAR), SalAccessibleClientRect(HWindow));
}

int CHotPathsBar::AccessibleChildCount() const
{
    int count = 0;
    while (AccessibleItem(count) != -1)
        count++;
    return count;
}

SalAccessibleNode CHotPathsBar::AccessibleChild(int index) const
{
    ItemFacts facts;
    if (!GetItemFacts(AccessibleItem(index), facts))
        return SalAccessibleNode();
    // common/ui/AccessibleSpec.h: the name (not its escaped button text), the path (the tooltip)
    const int hotPath = (int)facts.id - CM_ACTIVEHOTPATH_MIN;
    if (hotPath < 0 || hotPath >= HOT_PATHS_COUNT)
        return SalAccessibleNode();
    return AccessibleHotPathButton(MainWindow->HotPaths.GetNameW(hotPath), MainWindow->HotPaths.GetPathW(hotPath),
                                   LoadStrW(IDS_ACC_PRESS), facts.rect);
}

bool CHotPathsBar::AccessibleDoDefaultAction(int index)
{
    // what a click does: go to the hot path
    ItemFacts facts;
    if (!GetItemFacts(AccessibleItem(index), facts) || facts.id == 0)
        return false;
    PostMessage(HNotifyWindow, WM_COMMAND, MAKEWPARAM(facts.id, 0), (LPARAM)HWindow);
    return true;
}

void CHotPathsBar::OnGetToolTip(LPARAM lParam)
{
    CALL_STACK_MESSAGE2("CHotPathsBar::OnGetToolTip(0x%IX)", lParam);
    TOOLBAR_TOOLTIP* tt = (TOOLBAR_TOOLTIP*)lParam;
    int index = tt->ID - CM_ACTIVEHOTPATH_MIN;
    tt->Buffer[0] = 0;
    if (index >= 0 && index < HOT_PATHS_COUNT)
    {
        if (MainWindow->HotPaths.GetNameLen(index) > 0)
        {
            SalStrCopyN(tt->Buffer, MainWindow->HotPaths.GetPathW(index).c_str(), TOOLTIP_TEXT_MAX);
        }
    }
}

LRESULT
CHotPathsBar::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    CALL_STACK_MESSAGE4("CHotPathsBar::WindowProc(0x%X, 0x%IX, 0x%IX)", uMsg, wParam, lParam);
    /*
  switch (uMsg)
  {
    case WM_CREATE:
    {
      CUMDropTarget *dropTarget = new CUMDropTarget(this);
      if (dropTarget != NULL)
      {
        if (HANDLES(RegisterDragDrop(HWindow, dropTarget)) != S_OK)
        {
          TRACE_E("RegisterDragDrop error.");
        }
        dropTarget->Release();  // RegisterDragDrop volala AddRef()
      }
      break;
    }

    case WM_DESTROY:
    {
      HANDLES(RevokeDragDrop(HWindow));
      break;
    }
  }
  */
    if (uMsg == WM_GETOBJECT)
    {
        LRESULT accessible = 0;
        if (SalAccessibleGetObject(HWindow, wParam, lParam, this, accessible))
            return accessible;
    }
    else if (uMsg == WM_NCDESTROY)
        SalAccessibleWindowGone(HWindow);
    return CToolBar::WindowProc(uMsg, wParam, lParam);
}
