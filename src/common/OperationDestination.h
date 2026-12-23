// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PanelDestination.h"
#include <functional>

namespace sally::tabs
{
struct OperationDestination
{
    std::wstring Family;
    std::optional<PanelLocation> Suggested;
    std::function<void(const PanelLocation&, bool)> Complete;
    std::wstring Path() const
    {
        if (!Suggested) return {};
        auto path = Suggested->Primary;
        if (Suggested->Kind == LocationKind::PluginFS) return path + L":" + Suggested->Secondary;
        if (!Suggested->Secondary.empty())
        {
            if (!path.empty() && path.back() != static_cast<wchar_t>(92)) path += static_cast<wchar_t>(92);
            path += Suggested->Secondary;
        }
        return path;
    }
};
class ExplicitDestinationScope
{
    inline static thread_local const OperationDestination* Current = nullptr;
    const OperationDestination* Previous;
public:
    explicit ExplicitDestinationScope(const OperationDestination& value) : Previous(Current)
    { if (value.Complete) Current = &value; }
    ~ExplicitDestinationScope() { Current = Previous; }
    static const OperationDestination* Read() { return Current; }
};
}
