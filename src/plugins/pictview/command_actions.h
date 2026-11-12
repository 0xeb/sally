// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>
#include <memory>
#include <cstdint>
#include "spl_actions.h"
#include "../shared/actions/ActionConnection.h"
#include "../shared/actions/MainTargetOrigin.h"

namespace pictview
{
using ActionConnection = sally::plugin_actions::ActionConnection;
struct ViewerActionDefinition
{
    const wchar_t* Id;
    std::uint64_t Adapter;
    unsigned Command;
    unsigned Label;
    int ZoomHundredths = 0;
};
inline constexpr int ViewerZoomPresets[] = {600, 1200, 2500, 5000, 7500, 10000, 12500, 15000, 20000, 40000, 60000, 80000, 100000, 160000};
constexpr unsigned ViewerZoomPresetCommand(int hundredths) { return 62000 + static_cast<unsigned>(hundredths / 100); }
constexpr unsigned HistogramFirstChannelCommand = 101;
constexpr unsigned HistogramOtherChannelsCommand = 106;
constexpr unsigned HistogramCloseCommand = 61007;
std::shared_ptr<const ActionConnection> GetActionConnection();
const ViewerActionDefinition* ViewerActionForCommand(unsigned command);
const ViewerActionDefinition* ViewerActionForAdapter(std::uint64_t adapter);
const ViewerActionDefinition* HistogramActionForCommand(unsigned command);
const ViewerActionDefinition* HistogramActionForAdapter(std::uint64_t adapter);
const ViewerActionDefinition* CopyToActionForCommand(unsigned command);
const ViewerActionDefinition* CopyToActionForAdapter(std::uint64_t adapter);
const ViewerActionDefinition* MetadataActionForCommand(unsigned command);
const ViewerActionDefinition* MetadataActionForAdapter(std::uint64_t adapter);
const ViewerActionDefinition* DialogActionForCommand(const wchar_t* context, unsigned command);
const ViewerActionDefinition* DialogActionForAdapter(const wchar_t* context, std::uint64_t adapter);
constexpr unsigned ColorCustomCommand(unsigned slot) { return 64000 + slot * 2; }
constexpr unsigned ColorAutomaticCommand(unsigned slot) { return 64001 + slot * 2; }
SallyActionTextV1 ActionText(const wchar_t* text);
}
