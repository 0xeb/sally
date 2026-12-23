// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../precomp.h"

#include <vector>
#include "spl_com.h"
#include "spl_base.h"
#include "spl_gen.h"
#include "spl_arc.h"
#include "spl_menu.h"
#include "dbg.h"
#include "array2.h"
#include "../selfextr/comdefs.h"
#include "../config.h"
#include "../typecons.h"
#include "../chicon.h"
#include "../common.h"
#include "../prevsfx.h"

INT_PTR WINAPI SfxPreviewDlgProc(HWND dlg, UINT uMsg, WPARAM, LPARAM)
{
    if (uMsg == WM_INITDIALOG)
    {
        EndDialog(dlg, IDCANCEL);
        return TRUE;
    }
    return FALSE;
}
