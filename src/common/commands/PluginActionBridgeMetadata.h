// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "PluginActionMetadata.h"
#include "../../plugins/shared/spl_actions.h"

namespace sally::commands
{
// Named borrowed-C-descriptor adapter. On success, combines immutable resource
// declarations with exactly the new additional set, copying every pointer-backed
// value. Rebuilds always start from declared, never the previous dynamic set.
// No exception escapes this C-facing adapter; failure leaves result unchanged.
SallyActionStatusV1 CopyPluginDynamicActions(const SallyActionMetadataV1* const* rows, std::uint32_t count,
    const PluginActionMetadata& declared, PluginActionMetadata& result) noexcept;
}
