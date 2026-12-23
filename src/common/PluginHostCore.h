// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

// Shared non-GUI SDK 109 plugin-host core contracts and helpers used by both native Sally
// (plugins_ordering.cpp / plugins_registry_dispatch.cpp / plugins_fs_encapsulation.cpp)
// and the Qt frontend (QtPluginHostSdk.cpp).

#include "ImportedPluginsCheck.h"
#include "PluginMenuModel.h"
#include "PluginRecordsConfig.h"
#include "PluginsVerPolicy.h"

#include <cwctype>
#include <string>
#include <vector>

namespace sally::plugins
{
    struct TestAllResult
    {
        int loaded = 0;
        bool failed = false;
    };

    // A failure does not prevent checking the remaining providers. Only new loads advance the bar.
    template <class Owner, class Resolve, class Loaded, class Test, class Begin, class Advance>
    TestAllResult TestInstalledPlugins(const std::vector<Owner>& owners, Resolve resolve, Loaded loaded,
                                       Test usable, Begin begin, Advance advance)
    {
        TestAllResult result;
        for (const auto& owner : owners)
        {
            const int i = resolve(owner);
            if (i < 0)
            {
                result.failed = true;
                continue;
            }
            const bool wasLoaded = loaded(i);
            if (!wasLoaded)
                begin(i);
            const int current = resolve(owner);
            if (current < 0 || !usable(current) || resolve(owner) < 0)
                result.failed = true;
            else if (!wasLoaded)
                advance(++result.loaded);
        }
        return result;
    }

    template <class Equal>
    std::wstring InstalledModuleName(const std::wstring& directory, const std::wstring& path, Equal equal)
    {
        if (directory.empty() || path.size() <= directory.size() || (path[directory.size()] != L'\\' && path[directory.size()] != L'/'))
            return path;
        return equal(directory, path.substr(0, directory.size())) ? path.substr(directory.size() + 1) : path;
    }

    // In manual order only the newly installed suffix is sorted.
    inline size_t PluginSortStart(bool keepSorted, size_t firstNew)
    {
        return keepSorted ? 0 : firstNew;
    }

inline bool EqualsIgnoreCaseAsciiOrWide(const std::wstring& a, const std::wstring& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (std::towlower(a[i]) != std::towlower(b[i]))
            return false;
    return true;
}

template <class OrderEntry>
inline bool IsPluginVisibleInBar(const std::vector<OrderEntry>& order, const std::wstring& dllName)
{
    for (const OrderEntry& entry : order)
        if (EqualsIgnoreCaseAsciiOrWide(dllName, entry.DLLName))
            return entry.ShowInBar != 0;
    return false;
}

template <class OrderEntry>
inline bool MovePluginOrderEntry(std::vector<OrderEntry>& order, int index, int newIndex)
{
    const int count = static_cast<int>(order.size());
    if (index < 0 || index >= count || newIndex < 0 || newIndex >= count || index == newIndex)
        return false;
    OrderEntry item = order[static_cast<size_t>(index)];
    if (index < newIndex)
    {
        for (int i = index; i < newIndex; i++)
            order[static_cast<size_t>(i)] = order[static_cast<size_t>(i + 1)];
    }
    else
    {
        for (int i = index; i > newIndex; i--)
            order[static_cast<size_t>(i)] = order[static_cast<size_t>(i - 1)];
    }
    order[static_cast<size_t>(newIndex)] = std::move(item);
    return true;
}

} // namespace sally::plugins
