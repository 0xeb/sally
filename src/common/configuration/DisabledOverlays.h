// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Sally Authors
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cwchar>
#include <cwctype>
#include <string>

namespace sally::configuration
{
    // Overlay names are equal ignoring case (_wcsicmp's meaning, on every platform: SalCrt.h's macros stay out of the Qt host)
    inline bool OverlayNamesEqual(const std::wstring& a, const std::wstring& b)
    {
        if (a.size() != b.size())
            return false;
        for (std::size_t i = 0; i < a.size(); ++i)
            if (std::towlower(a[i]) != std::towlower(b[i]))
                return false;
        return true;
    }

    // Whether 'name' is in the list "Disabled Custom Icon Overlays": names parted by ';', a ';' of a name doubled
    inline bool IsOverlayDisabled(const std::wstring& list, const std::wstring& name)
    {
        std::wstring entry;
        for (std::size_t i = 0; i < list.size(); ++i)
        {
            if (list[i] != L';')
                entry.push_back(list[i]);
            else if (i + 1 < list.size() && list[i + 1] == L';')
            {
                entry.push_back(L';');
                ++i;
            }
            else
            {
                if (OverlayNamesEqual(name, entry))
                    return true;
                entry.clear();
            }
        }
        return !list.empty() && OverlayNamesEqual(name, entry);
    }
} // namespace sally::configuration
