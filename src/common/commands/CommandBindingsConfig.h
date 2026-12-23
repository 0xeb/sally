// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "KeyBindings.h"
#include "../IRegistry.h"

namespace sally::commands
{
bool EncodeSettings(const BindingSettings& settings, std::vector<std::uint8_t>& bytes);
bool DecodeSettings(const std::vector<std::uint8_t>& bytes, BindingSettings& settings);

RegistryResult LoadSettings(IRegistry& registry, HKEY profile, BindingSettings& settings);
RegistryResult SaveSettings(IRegistry& registry, HKEY profile, const BindingSettings& settings);
}
