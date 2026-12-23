// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later

// SalGetFullNameW + SalRemovePointsFromPath. Extracted from
// sally_path_utils.cpp so production and the private tests compile the same
// translation unit.
//
// Host seam: SalGetDefaultDirForDrive (see SalGetFullName.h) — production
// implements it over the DefaultDir table (sally_path_utils.cpp); tests
// provide a stub.

#ifdef SALLY_WORKER_CORE_STANDALONE
#include "common/WorkerCoreStandalone.h"
#include "texts.rh2"
#else
#include "precomp.h"
#endif

#include <cwctype>
#include <string>
#include <vector>

#include "common/PathFullName.h"
#include "common/SalGetFullName.h"
#include "common/unicode/helpers.h"

// A second definition of SalRemovePointsFromPath stood here,
// spelled wchar_t* where the surviving one below is spelled WCHAR* - the same
// signature, so the pair was a redefinition. It was also the wrong body: its
// two memmove calls sized themselves with strlen() on a wchar_t* and omitted
// sizeof(wchar_t) entirely. The WCHAR* body below is the correct one and is
// what every caller was already meant to reach.
// Both are common/PathFullName.h's Windows flavor, shared with the Qt panes.
BOOL SalRemovePointsFromPath(WCHAR* afterRoot)
{
    std::wstring path(afterRoot);
    const bool removed = PathRemovePoints(PathFlavor::Windows, path, 0);
    // the buffer holds the result, or what was removed before the failure (the path only shrinks)
    memcpy(afterRoot, path.c_str(), sizeof(WCHAR) * (path.size() + 1));
    return removed ? TRUE : FALSE;
}

BOOL IsNetworkNamespacePathW(const std::wstring& path)
{
    std::wstring resolved = path;
    int error = 0;
    BOOL callNethood = FALSE;
    return !SalGetFullNameW(resolved, &error, NULL, NULL, &callNethood) && callNethood &&
           (error == IDS_SERVERNAMEMISSING || error == IDS_SHARENAMEMISSING);
}

// Wide version of SalGetFullName
BOOL SalGetFullNameW(std::wstring& name, int* errTextID, const wchar_t* curDir,
                     std::wstring* nextFocus, BOOL* callNethood,
                     BOOL allowRelPathWithSpaces)
{
    bool nethood = callNethood != NULL && *callNethood != FALSE;
    const int err = PathFullName(PathFlavor::Windows, name, curDir, nextFocus, callNethood != NULL ? &nethood : nullptr,
                                 allowRelPathWithSpaces != FALSE, [](wchar_t drive) { return std::wstring(SalGetDefaultDirForDrive(drive)); });
    if (callNethood != NULL)
        *callNethood = nethood ? TRUE : FALSE;
    if (errTextID != NULL)
        *errTextID = err;
    return err == 0;
}
