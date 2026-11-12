// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "7zip.rh2"
#include "lang/lang.rh"
#include "command_actions.h"
#include <cwchar>
extern CSalamanderGeneralAbstract* SalamanderGeneral;
extern HINSTANCE HLanguage;
namespace sally::archive_actions
{
plugin_actions::ActionCallGate& Calls() { static plugin_actions::ActionCallGate value; return value; }
bool Release(bool force) { return Calls().Release(force); }
std::optional<plugin_actions::DialogActionIdentity> Command(const wchar_t* context, unsigned command)
{
    if (!context || wcscmp(context, L"pack")) return {};
    if (command == PaletteCommand) return plugin_actions::DialogActionIdentity{L"pack.palette", SALLY_ACTION_ADAPTER_PALETTE, PaletteCommand};
    if (command == IDC_SHOW_CONFIG) return plugin_actions::DialogActionIdentity{L"pack.configure", IDC_SHOW_CONFIG, IDC_SHOW_CONFIG};
    return {};
}
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t* context, std::uint64_t adapter)
{
    if (adapter == SALLY_ACTION_ADAPTER_PALETTE) return Command(context, PaletteCommand);
    return adapter == IDC_SHOW_CONFIG ? Command(context, IDC_SHOW_CONFIG) : std::nullopt;
}
bool DialogActions::Initialize(HWND window, plugin_actions::DialogActionWindow::Snapshot snapshot)
{
    if (!plugin_actions::GetConnection()) return true;
    const auto label = SPLLoadStrOwned(SalamanderGeneral, HLanguage, IDS_ACTION_PALETTE);
    return ForwardedDialogAction::Initialize(window, L"pack", label.c_str(), PaletteCommand, Command, Adapter,
        std::move(snapshot), [window](unsigned command) {
            const auto control = GetDlgItem(window, command);
            return command == IDC_SHOW_CONFIG && control && IsWindowEnabled(control);
        });
}
}
#if defined(_M_IX86)
#pragma comment(linker, "/EXPORT:SallyPluginConnectActionsV1=_SallyPluginConnectActionsV1@16")
#endif
extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(
    const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
