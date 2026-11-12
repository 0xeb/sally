// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "command_actions.h"
#include <cwchar>
namespace sally::demo_actions
{
plugin_actions::ActionCallGate& Calls() { static plugin_actions::ActionCallGate gate; return gate; }
plugin_actions::ViewerThreadLifetime& Threads() { static plugin_actions::ViewerThreadLifetime threads; return threads; }
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t* context, unsigned command)
{
    if (!context) return {};
    struct Entry { const wchar_t* Context; const wchar_t* Id; unsigned Command; };
    static constexpr Entry entries[] = {
        {L"viewer", L"viewer.open", CM_VIEWER_OPEN}, {L"viewer", L"viewer.close", CM_VIEWER_EXIT},
        {L"viewer", L"viewer.cut", CM_VIEWER_CUT}, {L"viewer", L"viewer.copy", CM_VIEWER_COPY},
        {L"viewer", L"viewer.paste", CM_VIEWER_PASTE}, {L"viewer", L"viewer.configuration", CM_VIEWER_CFG},
        {L"viewer", L"viewer.about", CM_VIEWER_ABOUT}, {L"viewer", L"viewer.next", Next},
        {L"viewer", L"viewer.previous", Previous}, {L"viewer", L"viewer.palette", Palette},
        {L"controls", L"controls.open-project", OpenProject}, {L"controls", L"controls.message", CM_POSTEDCOMMAND},
        {L"controls", L"controls.modify", Modify}, {L"controls", L"controls.move-up", MoveUp},
        {L"controls", L"controls.move-down", MoveDown}, {L"controls", L"controls.palette", Palette}};
    for (const auto& entry : entries)
        if (command == entry.Command && !std::wcscmp(context, entry.Context))
            return plugin_actions::DialogActionIdentity{entry.Id,
                command == Palette ? SALLY_ACTION_ADAPTER_PALETTE : command, command};
    static constexpr const wchar_t* filters[] = {L"viewer.filter-1", L"viewer.filter-2", L"viewer.filter-3",
        L"viewer.filter-4", L"viewer.filter-5", L"viewer.filter-6", L"viewer.filter-7", L"viewer.filter-8",
        L"viewer.filter-9", L"viewer.filter-10"};
    if (!std::wcscmp(context, L"viewer") && command >= CM_FILTER_FIRST && command <= CM_FILTER_LAST)
        return plugin_actions::DialogActionIdentity{filters[command - CM_FILTER_FIRST], command, command};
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
