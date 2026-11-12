// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "command_actions.h"
#include "mmviewer.rh2"
#include "lang/lang.rh"
#include <cwchar>

namespace sally::mmviewer
{
namespace
{
constexpr ActionDefinition Actions[] = {
    {L"viewer.palette", SALLY_ACTION_ADAPTER_PALETTE, PaletteCommand, IDS_COMMAND_PALETTE, false},
    {L"viewer.open", CM_FILES_OPEN, CM_FILES_OPEN, IDS_MENU_FILES_OPEN, false},
    {L"viewer.copy-all", CM_COPY, CM_COPY, IDS_MENU_EDIT_COPY, false},
    {L"viewer.export-html", CM_FILES_EXPORT_HTML, CM_FILES_EXPORT_HTML, IDS_MENU_FILES_EXPORT_HTML, false},
    {L"viewer.maximize", CM_FULLSCREEN, CM_FULLSCREEN, IDS_ACTION_MAXIMIZE, false},
    {L"viewer.previous", CM_FILE_PREV, CM_FILE_PREV, IDS_MENU_FILE_PREV, true},
    {L"viewer.next", CM_FILE_NEXT, CM_FILE_NEXT, IDS_MENU_FILE_NEXT, true},
    {L"viewer.first", CM_FILE_FIRST, CM_FILE_FIRST, IDS_MENU_FILE_FIRST, true},
    {L"viewer.last", CM_FILE_LAST, CM_FILE_LAST, IDS_MENU_FILE_LAST, true},
    {L"viewer.about", CM_ABOUT, CM_ABOUT, IDS_MENU_HELP_ABOUT, false},
    {L"viewer.exit", CM_EXIT, CM_EXIT, IDS_MENU_FILES_EXIT, false},
    {L"about.email", IDC_ABOUT_EMAIL, IDC_ABOUT_EMAIL, IDS_ACTION_ABOUT_MAIL, false},
    {L"about.website", IDC_ABOUT_WWW, IDC_ABOUT_WWW, IDS_ACTION_ABOUT_WEB, false}};
bool Matches(const wchar_t* context, const ActionDefinition& action)
{
    if (!context) return false;
    if (!wcscmp(context, L"about")) return action.Command == PaletteCommand || action.Command == IDC_ABOUT_EMAIL || action.Command == IDC_ABOUT_WWW;
    return (!wcscmp(context, L"viewer.source") || !wcscmp(context, L"viewer.standalone") || !wcscmp(context, L"viewer")) &&
        action.Command != IDC_ABOUT_EMAIL && action.Command != IDC_ABOUT_WWW;
}
}
const ActionDefinition* ActionForCommand(unsigned command)
{
    for (const auto& action : Actions) if (action.Command == command) return &action;
    return nullptr;
}
std::optional<plugin_actions::DialogActionIdentity> ContextCommand(const wchar_t* context, unsigned command)
{
    const auto action = ActionForCommand(command);
    if (!action || !Matches(context, *action)) return {};
    return plugin_actions::DialogActionIdentity{action->Id, action->Adapter, action->Command};
}
std::optional<plugin_actions::DialogActionIdentity> ContextAdapter(const wchar_t* context, std::uint64_t adapter)
{
    for (const auto& action : Actions) if (action.Adapter == adapter && Matches(context, action))
        return plugin_actions::DialogActionIdentity{action.Id, action.Adapter, action.Command};
    return {};
}
}
