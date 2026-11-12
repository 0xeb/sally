// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>
#include <cstdint>
#include <memory>
#include "../spl_actions.h"

namespace sally::plugin_actions
{
// Compiled separately into each provider DLL. Nothing in this C++ helper is
// exported: only the versioned C tables cross the optional SDK boundary.
struct ActionConnection
{
    SallyActionHostV1 Host{};
    std::uint64_t Connection = 0;
};
std::shared_ptr<const ActionConnection> GetConnection();
SallyActionTextV1 Text(const wchar_t* value);
SallyActionStatusV1 Connect(const SallyActionHostV1* host, std::uint64_t connection,
                          SallyActionPluginV1* plugin) noexcept;
}
