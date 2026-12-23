// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "CoreViewerCatalog.h"
#include "CoreActionCatalog.h"
#include "CatalogCodes.h"
#include "../../resource.rh2"
#include "../../texts.rh2"
#include "../../lang/lang.rh"

namespace sally::commands
{
namespace
{
struct Definition { unsigned Command; const wchar_t* Id; unsigned Label; };
constexpr Definition Definitions[] = {
#define VIEWER_ACTION(command, suffix, label) {command, L"core.viewer." suffix, label},
#include "CoreViewerActions.inc"
#undef VIEWER_ACTION
    {CM_RECOGNIZE_CODEPAGE, L"core.viewer.recognize-codepage", IDS_VIEWERAUTOCODING},
    {CM_SETDEFAULT_CODING, L"core.viewer.set-default-coding", IDS_VIEWERSETDEFAULTCODING},
    {CM_NEXTCODING, L"core.viewer.nextcoding", IDS_VIEWERNEXTCODING},
    {CM_PREVCODING, L"core.viewer.prevcoding", IDS_VIEWERPREVIOUSCODING},
    {CM_COMMAND_PALETTE, L"core.viewer.command-palette", IDS_ACTION_PALETTE}
};
constexpr CoreViewerDialogAction Dialogs[] = {
    {L"core.viewer.find", L"core.viewer.find.run", IDOK, IDS_ACTION_VIEWER_FIND_RUN},
    {L"core.viewer.find", L"core.viewer.find.forward", IDC_SFORWARD, IDS_ACTION_VIEWER_FIND_FORWARD},
    {L"core.viewer.find", L"core.viewer.find.backward", IDC_SBACKWARD, IDS_ACTION_VIEWER_FIND_BACKWARD},
    {L"core.viewer.find", L"core.viewer.find.whole-words", IDC_WHOLEWORDS, IDS_ACTION_VIEWER_FIND_WORDS},
    {L"core.viewer.find", L"core.viewer.find.case-sensitive", IDC_CASESENSITIVE, IDS_ACTION_VIEWER_FIND_CASE},
    {L"core.viewer.find", L"core.viewer.find.regular-expression", IDC_VIEWREGEXP, IDS_ACTION_VIEWER_FIND_REGEX},
    {L"core.viewer.find", L"core.viewer.find.hexadecimal", IDC_FINDHEX, IDS_ACTION_VIEWER_FIND_HEX},
    {L"core.viewer.find", L"core.viewer.find.help", IDHELP, IDS_ACTION_VIEWER_FIND_HELP},
    {L"core.viewer.find", L"core.viewer.find.command-palette", CM_COMMAND_PALETTE, IDS_ACTION_PALETTE},
    {L"core.viewer.offset", L"core.viewer.offset.run", IDOK, IDS_ACTION_VIEWER_OFFSET_RUN},
    {L"core.viewer.offset", L"core.viewer.offset.hexadecimal", IDC_VGTO_HEX, IDS_ACTION_VIEWER_OFFSET_HEX},
    {L"core.viewer.offset", L"core.viewer.offset.help", IDHELP, IDS_ACTION_VIEWER_OFFSET_HELP},
    {L"core.viewer.offset", L"core.viewer.offset.command-palette", CM_COMMAND_PALETTE, IDS_ACTION_PALETTE}
};
struct Alias { unsigned Command; Chord Key; };
constexpr Alias Aliases[] = {
    {CM_OPENFILE, {'O', Control}}, {CM_REREADFILE, {'R', Control}},
    {CM_PREVFILE, {VK_BACK, 0}}, {CM_NEXTFILE, {VK_SPACE, 0}},
    {CM_PREVSELFILE, {VK_BACK, Control}}, {CM_NEXTSELFILE, {VK_SPACE, Control}},
    {CM_FIRSTFILE, {VK_BACK, Shift}}, {CM_LASTFILE, {VK_SPACE, Shift}},
    {CM_COPYTOCLIP, {'C', Control}}, {CM_COPYTOCLIP, {VK_INSERT, Control | Extended}},
    {CM_COPYTOFILE, {'S', Control}}, {CM_SELECTALLTEXT, {'A', Control}},
    {CM_FINDSET, {'F', Control}}, {CM_FINDNEXT, {'L', Control}},
    {CM_FINDNEXT, {'N', Control}}, {CM_FINDPREV, {'P', Control}},
    {CM_TO_HEX, {'H', Control}}, {CM_TO_TEXT, {'T', Control}},
    {CM_WRAPED, {'W', Control}}, {CM_GOTOOFFSET, {'G', Control}}
};
}
const wchar_t* CoreViewerActionId(unsigned command)
{
    for (const auto& row : Definitions) if (row.Command == command) return row.Id;
    return nullptr;
}
const CoreViewerDialogAction* CoreViewerDialogCommand(std::wstring_view context, unsigned command)
{
    for (const auto& row : Dialogs) if (row.Context == context && row.Command == command) return &row;
    return nullptr;
}
std::vector<Action> CoreViewerActions()
{
    const auto defaults = CoreDefaults();
    std::vector<Action> result;
    for (const auto& row : Definitions)
    {
        Action action;
        action.Id = row.Id; action.Adapter = row.Command;
        action.LabelResource = row.Label; action.CategoryResource = IDS_VIEWERTITLE;
        action.Contexts = {L"core.viewer"}; action.OpensPalette = row.Command == CM_COMMAND_PALETTE;
        for (const auto& binding : defaults)
            if (binding.ActionId == action.Id) action.Defaults.push_back(binding.Default);
        for (const auto& alias : Aliases)
            if (alias.Command == row.Command) action.Defaults.push_back({L"core.viewer", alias.Key});
        result.push_back(std::move(action));
    }
    for (const auto& row : Dialogs)
    {
        Action action;
        action.Id = row.Id; action.Adapter = row.Command;
        action.LabelResource = row.Label; action.CategoryResource = IDS_VIEWERTITLE;
        action.Contexts = {row.Context}; action.OpensPalette = row.Command == CM_COMMAND_PALETTE;
        result.push_back(std::move(action));
    }
    return result;
}
}
