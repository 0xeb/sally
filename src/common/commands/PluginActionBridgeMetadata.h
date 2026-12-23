// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PluginActionMetadata.h"
#include "../../plugins/shared/spl_actions.h"

namespace sally::commands
{
SallyActionStatusV1 CopyPluginDynamicActions(const SallyActionMetadataV1* const* rows, std::uint32_t count,
    const PluginActionMetadata& declared, PluginActionMetadata& result) noexcept;
}
