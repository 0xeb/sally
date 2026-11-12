// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "command_actions.h"
#include "lang/lang.rh"
#include <cwchar>

namespace sally::peviewer
{
namespace
{
constexpr plugin_actions::DialogActionIdentity Definitions[] = {
    {L"configuration.palette", SALLY_ACTION_ADAPTER_PALETTE, PaletteCommand},
    {L"configuration.add", IDC_ADD, IDC_ADD},
    {L"configuration.remove", IDC_REMOVE, IDC_REMOVE},
    {L"configuration.move-up", IDC_UP, IDC_UP},
    {L"configuration.move-down", IDC_DOWN, IDC_DOWN},
    {L"configuration.reset", IDC_RESET, IDC_RESET}};
}
std::optional<plugin_actions::DialogActionIdentity> ActionForCommand(const wchar_t* context, unsigned command)
{
    if (!context || wcscmp(context, L"configuration")) return {};
    for (const auto& action : Definitions) if (action.Command == command) return action;
    return {};
}
std::optional<plugin_actions::DialogActionIdentity> ActionForAdapter(const wchar_t* context, std::uint64_t adapter)
{
    if (!context || wcscmp(context, L"configuration")) return {};
    for (const auto& action : Definitions) if (action.Adapter == adapter) return action;
    return {};
}
}
