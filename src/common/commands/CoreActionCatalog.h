// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "CommandCatalog.h"
#include <memory>

namespace sally::commands
{
struct CoreDefault
{
    std::uint32_t AcceleratorResource;
    std::uint32_t Command;
    const wchar_t* ActionId;
    Binding Default;
};
std::vector<CoreDefault> CoreDefaults();
std::vector<CoreDefault> CorePanelDefaults();
std::shared_ptr<CommandCatalog> MakeCoreCatalog();
BindingMap CorePanelPreset(const CommandCatalog& catalogue, bool shiftHotPaths);
}
