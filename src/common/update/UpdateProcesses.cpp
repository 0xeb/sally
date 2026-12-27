// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "update/UpdateProcesses.h"

#include "SalText.h"

namespace Sally::Update
{

bool IsPathInsideFolder(const std::wstring& path, const std::wstring& folder)
{
    std::wstring base = folder;
    while (!base.empty() && (base.back() == L'\\' || base.back() == L'/'))
        base.pop_back();
    if (base.empty() || path.size() < base.size())
        return false;
#ifdef _WIN32
    const BOOL ignoreCase = TRUE;
#else
    const BOOL ignoreCase = FALSE;
#endif
    if (SalCompareStringOrdinal(path.data(), static_cast<int>(base.size()), base.data(),
                                static_cast<int>(base.size()), ignoreCase) != CSTR_EQUAL)
        return false;
    return path.size() == base.size() || path[base.size()] == L'\\' || path[base.size()] == L'/';
}

}
