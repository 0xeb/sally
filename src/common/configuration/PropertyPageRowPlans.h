// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "ResponsiveLayout.h"
#include "../../lang/lang.rh"
#include "../../resource.rh2"

namespace sally::configuration
{
    inline bool HasPageRows(unsigned id)
    {
        return id == IDD_CFGPAGE_TABS || id == IDD_CFGPAGE_KEYBOARD || id == IDD_CFGPAGE_MAINWINDOW ||
               id == IDD_CFGPAGE_DRIVES || id == IDD_CFGPAGE_VIEWER || id == IDD_CFGPAGE_COLORS;
    }

    inline void PlanPageRows(PageRows& rows, unsigned id, int width, int button, int gap, int availableHeight, int listHeaderHeight)
    {
        switch (id)
        {
        case IDD_CFGPAGE_TABS:
            rows.Text(IDC_TABS_GENERAL);
            rows.Text(IDC_TABSATEND, true);
            rows.Space();
            rows.Text(IDC_TREE_GROUP);
            rows.Text(IDC_TREE_SELECTNEW, true);
            rows.Text(IDC_TREE_REVEAL_ACTIVATE, true);
            rows.Text(IDC_TREE_REVEAL_SELECT, true);
            rows.Field(IDC_TREE_SEARCH_LABEL, IDC_TREE_SEARCH_FOLLOW);
            rows.Space();
            rows.Text(IDC_DESTINATION_GROUP);
            rows.Field(IDC_DESTINATION_LABEL, IDC_DESTINATION_POLICY);
            rows.Text(IDC_DESTINATION_NOTE);
            rows.Text(IDC_FIXED_DESTINATION_LABEL);
            rows.Color(IDE_FIXED_DESTINATION, IDB_FIXED_DESTINATION, button * 4);
            break;
        case IDD_CFGPAGE_KEYBOARD:
        {
            rows.Text(IDC_STATIC_1);
            rows.Color(IDC_STATIC_2, IDC_KEYBOARD_SHORTCUTS, button * 3);
            rows.Text(IDC_ACTION_KEYBOARD, true);
            rows.Text(IDC_STATIC_3);
            rows.Space();
            const int groupTop = rows.Position();
            rows.Space();
            rows.Space();
            rows.InlineField(IDC_SHELL_DEFAULT_LABEL, IDC_SHELL_DEFAULT);
            rows.InlineField(IDC_SHELL_CTRL_LABEL, IDC_SHELL_CTRL);
            rows.InlineField(IDC_SHELL_SHIFT_LABEL, IDC_SHELL_SHIFT);
            rows.InlineField(IDC_SHELL_ALT_LABEL, IDC_SHELL_ALT);
            rows.Color(IDC_SHELL_NOTE, IDC_SHELL_REFRESH, button * 7);
            rows.Text(IDC_SHELL_STATUS);
            rows.Place(IDC_SHELL_GROUP, 0, groupTop, width, rows.Position() - groupTop + gap);
            break;
        }
        case IDD_CFGPAGE_MAINWINDOW:
            rows.Text(IDC_SPLASHSCREEN, true);
            rows.Text(IDC_STATUSAREA, true);
            rows.Field(IDC_TITLEBAR_PATH, IDC_TITLEBAR_MODE);
            rows.Field(IDC_TITLEBAR_PREFIX, IDC_TITLEBAR_PREFIX_TEXT);
            break;
        case IDD_CFGPAGE_DRIVES:
        {
            const int groups[][3] = {{IDC_STATIC_10, IDC_DRVSPEC_FLOPPYMON, IDC_DRVSPEC_FLOPPYSIMPLE},
                                     {IDC_STATIC_2, IDC_DRVSPEC_REMOVABLEMON, IDC_DRVSPEC_REMOVABLESIMPLE},
                                     {IDC_STATIC_4, IDC_DRVSPEC_FIXEDMON, IDC_DRVSPEC_FIXEDSIMPLE},
                                     {IDC_STATIC_6, IDC_DRVSPEC_CDROMMON, IDC_DRVSPEC_CDROMSIMPLE},
                                     {IDC_STATIC_8, IDC_DRVSPEC_REMOTEMON, IDC_DRVSPEC_REMOTESIMPLE}};
            for (const auto& group : groups)
            {
                rows.Text(group[0]);
                rows.Checks({group[1], group[2]}, 2);
                rows.Space();
            }
            rows.Text(IDC_DRVSPEC_REMOTEACT, true);
            rows.Field(IDC_STATIC_9, IDE_DRVSPEC_ONERRGOTO, IDB_BROWSECOMMAND);
            break;
        }
        case IDD_CFGPAGE_VIEWER:
            rows.Text(IDC_STATIC_1);
            rows.Checks({IDC_CRLFEOL, IDC_CREOL, IDC_LFEOL, IDC_NULLEOL}, 2);
            for (int label : {IDC_STATIC_2, IDC_STATIC_3, IDC_STATIC_4})
                rows.Text(label);
            rows.Space();
            rows.Text(IDC_STATIC_5);
            rows.Checks({IDC_SAVEONCLOSE, IDC_SETBYMAINWINDOW}, 2);
            rows.Space();
            rows.Text(IDC_STATIC_6);
            rows.Text(IDC_COPYFINDTEXT, true);
            rows.Field(IDC_STATIC_7, IDC_TABSIZE);
            rows.Space();
            rows.Text(IDC_STATIC_14);
            rows.Field(IDC_STATIC_12, IDC_VIEW_INTEXT);
            rows.Field(IDC_STATIC_13, IDC_VIEW_INHEX);
            rows.Text(IDC_FILEMASK_HINT);
            rows.Space();
            rows.Text(IDC_STATIC_9);
            rows.ButtonField(IDB_VIEWERFONT, IDE_VIEWERFONT, button * 4);
            rows.Color(IDC_STATIC_10, IDC_IV_NORMAL_TEXT, button * 4);
            rows.Color(IDC_STATIC_11, IDC_IV_SELECTED_TEXT, button * 4);
            break;
        case IDD_CFGPAGE_COLORS:
            rows.Fields(IDC_STATIC_1, IDC_C_SCHEME, IDC_STATIC_2, IDC_C_ITEM);
            for (int i = 0; i < 5; ++i)
                rows.Color(IDC_C_ITEM1_L + i, IDC_C_ITEM1_C + i, button * 4);
            rows.Space();
            rows.Text(IDC_STATIC_5);
            rows.List(IDC_C_LIST_HEADER, IDC_C_LIST, button * 4, listHeaderHeight);
            rows.Text(IDC_STATIC_3);
            rows.Checks({IDC_C_ARCHIVE, IDC_C_READONLY, IDC_C_HIDDEN, IDC_C_SYSTEM, IDC_C_COMPRESSED, IDC_C_ENCRYPTED, IDC_C_DIRECTORY}, 3);
            rows.Text(IDC_STATIC_6);
            for (int i = 0; i < 5; ++i)
                rows.Color(IDC_C_MASK1_L + i, IDC_C_MASK1_C + i, button * 4);
            rows.FillHeight(IDC_C_LIST, availableHeight);
            break;
        }
    }
}
