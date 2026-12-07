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
// Shipped defaults are explicit source data, independent of current profile state.
// Native window/system controls and Escape cancellation are deliberately excluded.
std::vector<CoreDefault> CoreDefaults();
// Panel folder actions and legacy aliases. Editing and composition retain their
// native input ownership; all command shortcuts use the same binding layers.
std::vector<CoreDefault> CorePanelDefaults();
std::shared_ptr<CommandCatalog> MakeCoreCatalog();
BindingMap CorePanelPreset(const CommandCatalog& catalogue, bool shiftHotPaths);
}
