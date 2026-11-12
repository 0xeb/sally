// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "command_actions.h"
#include <cwchar>
namespace sally::automation_actions
{
plugin_actions::ActionCallGate& Calls()
{
    static plugin_actions::ActionCallGate gate;
    return gate;
}
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t* context, unsigned command)
{
    if (!context || std::wcscmp(context, L"configuration")) return {};
    const wchar_t* id = nullptr;
    switch (command)
    {
    case NewDirectory: id = L"configuration.add-directory"; break;
    case EditDirectory: id = L"configuration.edit-directory"; break;
    case RemoveScriptDirectory: id = L"configuration.remove-directory"; break;
    case MoveUp: id = L"configuration.move-up"; break;
    case MoveDown: id = L"configuration.move-down"; break;
    case Browse: id = L"configuration.browse-directory"; break;
    case SallyDirectory: id = L"configuration.insert-sally-directory"; break;
    case Environment: id = L"configuration.insert-environment-variable"; break;
    case Palette: id = L"configuration.palette"; break;
    }
    if (!id) return {};
    return plugin_actions::DialogActionIdentity{id, command == Palette ? SALLY_ACTION_ADAPTER_PALETTE : command, command};
}
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t* context, std::uint64_t adapter)
{
    if (adapter == SALLY_ACTION_ADAPTER_PALETTE) return Lookup(context, Palette);
    return adapter <= UINT_MAX ? Lookup(context, static_cast<unsigned>(adapter)) : std::nullopt;
}
}
#if defined(_M_IX86)
#pragma comment(linker, "/EXPORT:SallyPluginConnectActionsV1=_SallyPluginConnectActionsV1@16")
#endif
extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
