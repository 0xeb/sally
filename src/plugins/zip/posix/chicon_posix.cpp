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

BOOL ChangeSfxIconAndAddManifest(const wchar_t*, CIcon*, int, LPVOID, DWORD)
{
    SetLastError(ERROR_NOT_SUPPORTED);
    return FALSE;
}

int LoadIcons(const wchar_t*, DWORD, CIcon** icons, int* count)
{
    if (icons != nullptr)
        *icons = nullptr;
    if (count != nullptr)
        *count = 0;
    return 4;
}

void DestroyIcons(CIcon* icons, int count)
{
    for (int i = 0; i < count && icons != nullptr; i++)
        free(icons[i].lpData);
    free(icons);
}
