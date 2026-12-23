// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"

#include "mainwnd.h"
#include "plugins.h"
#include "toolbar.h"
#include "common/ui/AccessibleWin32.h"

//*****************************************************************************
//
// CPluginsBar
//

CPluginsBar::CPluginsBar(HWND hNotifyWindow, CObjectOrigin origin)
    : CToolBar(hNotifyWindow, origin)
{
    CALL_STACK_MESSAGE_NONE
    HPluginsIcons = NULL;
    HPluginsIconsGray = NULL;
}

CPluginsBar::~CPluginsBar()
{
    DestroyImageLists();
}

void CPluginsBar::DestroyImageLists()
{
    if (HPluginsIcons != NULL)
    {
        ImageList_Destroy(HPluginsIcons);
        HPluginsIcons = NULL;
    }
    if (HPluginsIconsGray != NULL)
    {
        ImageList_Destroy(HPluginsIconsGray);
        HPluginsIconsGray = NULL;
    }
}

BOOL CPluginsBar::CreatePluginButtons()
{
    CALL_STACK_MESSAGE1("CPluginsBar::CreateButtons()");
    if (HWindow == NULL)
        return FALSE;

    RemoveAllItems();

    SetStyle(TLB_STYLE_IMAGE /*| TLB_STYLE_TEXT*/);

    DestroyImageLists();

    HPluginsIcons = Plugins.CreateIconsList(FALSE);
    HPluginsIconsGray = Plugins.CreateIconsList(TRUE);

    SetImageList(HPluginsIconsGray);
    SetHotImageList(HPluginsIcons);

    Plugins.InitPluginsBar(this);
    /*
  TLBI_ITEM_INFO2 tii;
  int i;
  for (i = 0; i < Order.GetCount(); i++)
  {
    CPluginData *plugin = Plugins.Get(i);
    if (plugin == NULL || plugin->MenuItems.Count == 0) 
      continue;

    tii.Mask = TLBI_MASK_STYLE | TLBI_MASK_IMAGEINDEX | TLBI_MASK_ID;
    tii.Style = TLBI_STYLE_WHOLEDROPDOWN | TLBI_STYLE_DROPDOWN;
    tii.ImageIndex = i;
    tii.ID = CM_PLUGINCMD_MIN + i; // do mainwnd3 prijde jako WM_USER_TBDROPDOWN
    InsertItem2(0xFFFFFFFF, TRUE, &tii);
  }
  */

    return TRUE;
}

int CPluginsBar::GetNeededHeight()
{
    CALL_STACK_MESSAGE_NONE
    // i v pripade, ze nedrzime zadnou ikonu budeem vracet spravnou vysku
    int height = CToolBar::GetNeededHeight();
    int iconSize = GetIconSizeForSystemDPI(ICONSIZE_16);
    int minH = 3 + iconSize + 3;
    if (height < minH)
        height = minH;
    return height;
}

void CPluginsBar::Customize()
{
    CALL_STACK_MESSAGE_NONE
    // show Plugins window
    PostMessage(MainWindow->HWindow, WM_COMMAND, CM_CUSTOMIZEPLUGINS, 0);
}

int CPluginsBar::AccessibleItem(int index) const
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

SalAccessibleNode CPluginsBar::AccessibleSelf() const
{
    return AccessibleSurface(SalAccessibleRole::ToolBar, LoadStrW(IDS_ACC_PLUGINBAR), SalAccessibleClientRect(HWindow));
}

int CPluginsBar::AccessibleChildCount() const
{
    int count = 0;
    while (AccessibleItem(count) != -1)
        count++;
    return count;
}

SalAccessibleNode CPluginsBar::AccessibleChild(int index) const
{
    ItemFacts facts;
    if (!GetItemFacts(AccessibleItem(index), facts))
        return SalAccessibleNode();
    // the tooltip (OnGetToolTip): the plugin's name
    CPluginData* plugin = Plugins.Get((int)facts.id - CM_PLUGINCMD_MIN);
    return AccessibleToolBarButton(plugin != NULL ? plugin->Name : std::wstring(), std::wstring(), LoadStrW(IDS_ACC_PRESS),
                                   facts.grayed, facts.rect);
}

bool CPluginsBar::AccessibleDoDefaultAction(int index)
{
    // what a click does: the plugin's menu (WM_USER_TBDROPDOWN, the whole button is its drop-down)
    const int item = AccessibleItem(index);
    if (item == -1)
        return false;
    PostMessage(HNotifyWindow, WM_USER_TBDROPDOWN, (WPARAM)HWindow, (LPARAM)item);
    return true;
}

LRESULT CPluginsBar::WindowProc(UINT uMsg, WPARAM wParam, LPARAM lParam)
{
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

void CPluginsBar::OnGetToolTip(LPARAM lParam)
{
    CALL_STACK_MESSAGE2("CPluginsBar::OnGetToolTip(0x%IX)", lParam);
    TOOLBAR_TOOLTIP* tt = (TOOLBAR_TOOLTIP*)lParam;

    int index = tt->ID - CM_PLUGINCMD_MIN;
    tt->Buffer[0] = 0;
    CPluginData* plugin = Plugins.Get(index);
    if (plugin != NULL)
        SalStrCopy(tt->Buffer, plugin->Name.c_str());
}
