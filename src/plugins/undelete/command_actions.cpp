// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "command_actions.h"
#include "lang/lang.rh"
#include <cwchar>

extern CSalamanderGeneralAbstract* SalamanderGeneral;
namespace sally::undelete_actions
{
plugin_actions::ActionCallGate& Calls() { static plugin_actions::ActionCallGate gate; return gate; }
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t* context, unsigned command)
{
    if (!context) return {};
    struct Entry { const wchar_t* Context; const wchar_t* Id; unsigned Command; };
    static constexpr Entry entries[] = {
        {L"connect", L"connect.browse-image", IDC_BUTTON_BROWSE},
        {L"configuration", L"configuration.browse-temporary-directory", IDC_BUTTON_BROWSE},
        {L"restore", L"restore.browse-target", IDC_BUTTON_BROWSE},
        {L"file-name", L"file-name.accept-all", IDC_BUTTON_ALL},
        {L"connect", L"connect.palette", Palette},
        {L"configuration", L"configuration.palette", Palette},
        {L"restore", L"restore.palette", Palette},
        {L"file-name", L"file-name.palette", Palette}};
    for (const auto& entry : entries)
        if (command == entry.Command && !std::wcscmp(context, entry.Context))
            return plugin_actions::DialogActionIdentity{entry.Id,
                command == Palette ? SALLY_ACTION_ADAPTER_PALETTE : command, command};
    return {};
}
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t* context, std::uint64_t adapter)
{
    return Lookup(context, adapter == SALLY_ACTION_ADAPTER_PALETTE ? Palette : adapter <= UINT_MAX ? static_cast<unsigned>(adapter) : 0);
}
}

sally::plugin_actions::ActionState::Fields CActionDialog::ActionSnapshot()
{
    const unsigned ids[] = {IDC_EDIT_IMAGE, IDC_CHECK_IMAGE, IDC_LIST_VOLUMES,
        IDC_CHECK_SCANVACANT, IDC_CHECK_SHOWEXISTING, IDC_CHECK_SHOWZEROFILES,
        IDC_CHECK_SHOWEMPTYDIRS, IDC_CHECK_SHOWMETAFILES, IDC_CHECK_ESTIMATEDAMAGE,
        IDC_EDIT_FILENAME, IDC_EDIT_TEMPPATH, IDC_CHECK_ALWAYSREUSE,
        IDC_CHECK_SAMEPARTITION, IDC_CHECK_EFS, IDC_EDIT_TARGET, IDC_BUTTON_BROWSE, IDC_BUTTON_ALL};
    auto fields = sally::plugin_actions::DialogActionWindow::Controls(HWindow,
        {IDC_EDIT_IMAGE, IDC_CHECK_IMAGE, IDC_LIST_VOLUMES, IDC_CHECK_SCANVACANT,
         IDC_CHECK_SHOWEXISTING, IDC_CHECK_SHOWZEROFILES, IDC_CHECK_SHOWEMPTYDIRS,
         IDC_CHECK_SHOWMETAFILES, IDC_CHECK_ESTIMATEDAMAGE, IDC_EDIT_FILENAME,
         IDC_EDIT_TEMPPATH, IDC_CHECK_ALWAYSREUSE, IDC_CHECK_SAMEPARTITION,
         IDC_CHECK_EFS, IDC_EDIT_TARGET, IDC_BUTTON_BROWSE, IDC_BUTTON_ALL});
    for (const auto id : ids)
    {
        const auto control = GetDlgItem(HWindow, id);
        if (!control) continue;
        wchar_t type[32]{}; GetClassNameW(control, type, 32);
        if (!_wcsicmp(type, WC_LISTVIEWW))
            fields.push_back({0x20000u + id, static_cast<std::uint64_t>(ListView_GetNextItem(control, -1, LVNI_FOCUSED) + 1), {}});
    }
    return fields;
}
void CActionDialog::InitializeActions()
{
    const wchar_t* context = ResID == IDD_CONNECT ? L"connect" :
        ResID == IDD_CONFIG ? L"configuration" : ResID == IDD_RESTORE ? L"restore" :
        ResID == IDD_FILENAME ? L"file-name" : nullptr;
    if (!context || !Admission) return;
    // These actions replace/accept complete values. Native picker focus return
    // may select the edit text; caret movement is not a changed target.
    Commands.TrackListSelectionWrites();
    const auto label = SPLLoadStrOwned(SalamanderGeneral, Modul, sally::undelete_actions::PaletteLabel);
    Commands.Initialize(sally::plugin_actions::GetConnection(), HWindow, context,
        label.c_str(), sally::undelete_actions::Palette, sally::undelete_actions::Lookup, sally::undelete_actions::Adapter,
        [this] { return ActionSnapshot(); },
        [this](unsigned command) { const auto control = GetDlgItem(HWindow, command); return !control || IsWindowEnabled(control); },
        [this](unsigned command) {
            ActionResult = SALLY_ACTION_OK;
            ForwardedAction = command;
            DialogProc(WM_COMMAND, MAKEWPARAM(command, BN_CLICKED), reinterpret_cast<LPARAM>(GetDlgItem(HWindow, command)));
            ForwardedAction = 0;
            return ActionResult;
        });
}
bool CActionDialog::RouteAction(UINT message, WPARAM command)
{
    if (message != WM_COMMAND) return false;
    if (ForwardedAction == LOWORD(command)) { ForwardedAction = 0; return false; }
    return Commands.Route(LOWORD(command));
}
INT_PTR CActionDialog::DialogProc(UINT message, WPARAM command, LPARAM parameter)
{
    if (message == WM_DESTROY) Commands.Close();
    const auto result = CDialog::DialogProc(message, command, parameter);
    if (message == WM_INITDIALOG) InitializeActions();
    return result;
}
#if defined(_M_IX86)
#pragma comment(linker, "/EXPORT:SallyPluginConnectActionsV1=_SallyPluginConnectActionsV1@16")
#endif
extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
