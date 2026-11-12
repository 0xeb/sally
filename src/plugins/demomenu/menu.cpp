// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

//****************************************************************************
//
// Copyright (c) 2023 Open Salamander Authors
//
// This is a part of the Open Salamander SDK library.
//
//****************************************************************************

#include "precomp.h"
#include "command_actions.h"

// ****************************************************************************
// MENU SECTION
// ****************************************************************************

BOOL WINAPI
CPluginInterfaceForMenuExt::ExecuteMenuItem(CSalamanderForOperationsAbstract* salamander,
                                            HWND parent, int id, DWORD eventMask)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::demo_menu_actions::Calls());
    if (!admission) return FALSE;
    switch (id)
    {
    case MENUCMD_TESTCMD:
    {
        SalamanderGeneral->ShowMessageBox(L"You are trying Test Command.", LoadStr(IDS_PLUGINNAME).c_str(), MSGBOX_INFO);
        //      SalamanderGeneral->SetUserWorkedOnPanelPath(PANEL_SOURCE);  // Treat this command as operating on the path (it appears in Alt+F12)
        break;
    }

    default:
        SalamanderGeneral->ShowMessageBox(L"Unknown command.", LoadStr(IDS_PLUGINNAME).c_str(), MSGBOX_ERROR);
        break;
    }
    return FALSE; // do not unselect items in the panel
}

BOOL WINAPI
CPluginInterfaceForMenuExt::HelpForMenuItem(HWND parent, int id)
{
    sally::plugin_actions::ActionCallGate::Lease admission(sally::demo_menu_actions::Calls());
    if (!admission) return FALSE;
    int helpID = 0;
    switch (id)
    {
    case MENUCMD_TESTCMD:
        helpID = IDH_TESTCMD;
        break;
    }
    if (helpID != 0)
        SalamanderGeneral->OpenHtmlHelp(parent, HHCDisplayContext, helpID, FALSE);
    return helpID != 0;
}
