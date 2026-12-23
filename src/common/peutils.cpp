// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

#include "peutils.h"
#include "common/IModuleLoader.h"

BOOL DllExportsSalamanderEntry(const wchar_t* dllPath)
{
    HMODULE hMod = gModuleLoader->Load(dllPath, DONT_RESOLVE_DLL_REFERENCES);
    if (hMod == NULL)
        return FALSE;
    BOOL found = (gModuleLoader->GetSymbol(hMod, "SalamanderPluginEntry") != NULL);
    gModuleLoader->Free(hMod);
    return found;
}
