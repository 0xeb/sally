// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SALLY_FIND_THEME_IDS_STANDALONE
#include "precomp.h"
#endif

#include "lang/lang.rh"
#include "find_dialog_theme_ids.h"

static const int g_findThemedComboIds[] = {
    IDC_FIND_NAMED,
    IDC_FIND_LOOKIN,
    IDC_FIND_CONTAINING,
    IDC_FIND_FILETYPE,
};

const int* GetFindThemedComboIds(int& count)
{
    count = (int)(sizeof(g_findThemedComboIds) / sizeof(g_findThemedComboIds[0]));
    return g_findThemedComboIds;
}
