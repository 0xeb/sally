// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "command_actions.h"
#include <cwchar>
namespace sally::regedt_actions
{
plugin_actions::ActionCallGate& Calls() { static plugin_actions::ActionCallGate gate; return gate; }
plugin_actions::ViewerThreadLifetime& Threads() { static plugin_actions::ViewerThreadLifetime threads; return threads; }
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t* context, unsigned command)
{
    if (!context) return {};
    const bool results = std::wcscmp(context, L"find.results") == 0;
    if (results) context = L"find";
#define REGISTRY_ACTION(scope, id, adapter, label) if (command == adapter && std::wcscmp(context, scope) == 0) return plugin_actions::DialogActionIdentity{id, adapter, adapter};
#include "command_actions.inc"
#undef REGISTRY_ACTION
    if (command == Palette)
    {
        if (!std::wcscmp(context, L"raw-edit")) return plugin_actions::DialogActionIdentity{L"raw-edit.palette", SALLY_ACTION_ADAPTER_PALETTE, Palette};
        if (!std::wcscmp(context, L"configuration")) return plugin_actions::DialogActionIdentity{L"configuration.palette", SALLY_ACTION_ADAPTER_PALETTE, Palette};
        if (!std::wcscmp(context, L"export")) return plugin_actions::DialogActionIdentity{L"export.palette", SALLY_ACTION_ADAPTER_PALETTE, Palette};
        if (!std::wcscmp(context, L"find")) return plugin_actions::DialogActionIdentity{L"find.palette", SALLY_ACTION_ADAPTER_PALETTE, Palette};
    }
    return {};
}
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t* context, std::uint64_t adapter)
{
    return Lookup(context, adapter == SALLY_ACTION_ADAPTER_PALETTE ? Palette : adapter <= UINT_MAX ? static_cast<unsigned>(adapter) : 0);
}
}
#if defined(_M_IX86)
#pragma comment(linker, "/EXPORT:SallyPluginConnectActionsV1=_SallyPluginConnectActionsV1@16")
#endif
extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
