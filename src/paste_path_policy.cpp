// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#ifndef SALLY_PASTE_PATH_POLICY_STANDALONE
#include "precomp.h"
#endif

#include "paste_path_policy.h"
#include "common/SalPathWide.h"

namespace sally
{

bool ResolvePastedFilePathW(const wchar_t* fullPath, DWORD attrs,
                            std::wstring& directoryOut, std::wstring& focusNameOut)
{
    if (fullPath == nullptr || fullPath[0] == 0)
        return false;
    if (attrs == INVALID_FILE_ATTRIBUTES)
        return false;
    if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0)
        return false;

    std::wstring directory(fullPath);
    std::wstring name;
    if (!CutDirectoryW(directory, &name) || name.empty())
        return false;

    directoryOut = directory;
    focusNameOut = name;
    return true;
}

}
