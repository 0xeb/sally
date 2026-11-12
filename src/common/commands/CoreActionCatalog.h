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
// Ctrl-letter actions formerly owned by CMainWindow::HandleCtrlLetter. Editing,
// composition and Ctrl+Shift+letter drive selection retain protected local input.
std::vector<CoreDefault> CorePanelDefaults();
std::shared_ptr<CommandCatalog> MakeCoreCatalog();
}
