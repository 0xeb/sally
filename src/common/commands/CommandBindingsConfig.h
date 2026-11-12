// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "KeyBindings.h"
#include "../IRegistry.h"

namespace sally::commands
{
bool EncodeSettings(const BindingSettings& settings, std::vector<std::uint8_t>& bytes);
// Failure leaves settings untouched. Unknown action records and unknown TLV
// types survive a successful decode/encode cycle; malformed records fail closed.
bool DecodeSettings(const std::vector<std::uint8_t>& bytes, BindingSettings& settings);

// The caller supplies its effective profile's configuration key. Two complete
// blobs and one atomic DWORD commit marker avoid exposing a partial generation.
// A failed staging write/flush/readback/commit does not change the active slot.
// Calls serialize within the process. The host must also hold its existing
// interprocess configuration-profile lease (the same lease used for Save Config).
RegistryResult LoadSettings(IRegistry& registry, HKEY profile, BindingSettings& settings);
RegistryResult SaveSettings(IRegistry& registry, HKEY profile, const BindingSettings& settings);
}
