// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "precomp.h"
#include "common.h"
#include "zip.rh2"
#include "lang/lang.rh"
#include "add_del.h"
#include "dialogs.h"
#include <algorithm>
namespace
{
void Settings(sally::plugin_actions::ActionState::Fields& fields, const CSfxSettings& value)
{
    fields.push_back({70000, value.Flags, {}});
    fields.push_back({70001, value.MBoxStyle, ZipTextToWide(value.MBoxText.c_str())});
    unsigned id = 70002;
    for (const auto text : {value.Command, value.SfxFile, value.Text, value.Title, value.MBoxTitle, value.TargetDir,
        value.ExtractBtnText, value.Vendor, value.WWW, value.WaitFor, value.IconFile})
        fields.push_back({id++, 0, ZipTextToWide(text)});
    fields.push_back({id, static_cast<std::uint64_t>(value.IconIndex), {}});
}
}
bool CDlgRoot::InitializeActions(unsigned resource, sally::zip_actions::DialogActions::Native run)
{
    const wchar_t* context = nullptr;
    switch (resource)
    {
    case IDD_EXPACKOPTIONS: context = L"pack"; break;
    case IDD_CONFIG: context = L"configuration"; break;
    case IDD_CHANGEDISK2: case IDD_CHANGEDISK3: context = L"volume"; break;
    case IDD_ADVANCEDSE: context = L"sfx"; break;
    case IDD_SFXTEXTS: context = L"texts"; break;
    case IDD_MANFAVS: context = L"favorites"; break;
    case IDD_CREATESFX: context = L"create-sfx"; break;
    case IDD_COMMENT: context = L"comment"; break;
    }
    if (!context) return true;
    return NamedActions.Initialize(Dlg, context, std::move(run), [this](unsigned command) { return ActionAvailable(command); }, [this] { return ActionFields(); });
}
bool CDlgRoot::ActionAvailable(unsigned command)
{
    if (const auto control = GetDlgItem(Dlg, command)) return IsWindowEnabled(control) && IsWindowVisible(control);
    const auto menu = GetMenu(Dlg);
    const auto state = menu ? GetMenuState(menu, command, MF_BYCOMMAND) : UINT_MAX;
    return state == UINT_MAX || !(state & (MF_DISABLED | MF_GRAYED));
}
bool CPackDialog::ActionAvailable(unsigned command) { return CDlgRoot::ActionAvailable(command); }
sally::plugin_actions::ActionState::Fields CPackDialog::ActionFields()
{
    return {{70000, static_cast<std::uint64_t>(Config->Level), ZipFile},
        {70001, static_cast<std::uint64_t>(Config->ShowExOptions), Config->DefSfxFile}};
}
bool CAdvancedSEDialog::ActionAvailable(unsigned command)
{
    if (command == CM_SFX_LASTUSED) return sally::zip_actions::LastUsed().Read()->Value.has_value();
    if ((command == CM_SFX_RESETTEXTS || command == IDC_TEXTS || command == CM_SFX_PREVIEW) && !CurrentSfxLang) return false;
    return CDlgRoot::ActionAvailable(command);
}
sally::plugin_actions::ActionState::Fields CAdvancedSEDialog::ActionFields()
{
    sally::plugin_actions::ActionState::Fields fields;
    Settings(fields, TmpSfxSettings);
    fields.push_back({71000, static_cast<std::uint64_t>(*ChangeLangReaction), PackObject->ZipName});
    return fields;
}
bool CCommentDialog::ActionAvailable(unsigned command) { return !PackObject->MultiVol && CDlgRoot::ActionAvailable(command); }
sally::plugin_actions::ActionState::Fields CCommentDialog::ActionFields()
{
    return {{70000, static_cast<std::uint64_t>(PackObject->MultiVol), PackObject->ZipName}};
}
bool CManageFavoritiesDialog::ActionAvailable(unsigned command)
{
    if (FavoriteListGeneration != sally::zip_actions::Favorites().Read()->Generation) return false;
    const auto index = SendDlgItemMessageW(Dlg, IDC_FAVORITIES, LB_GETCURSEL, 0, 0);
    if (command == IDC_REMOVEALL) return !FavoriteListSnapshot.empty();
    return index >= 0 && static_cast<std::size_t>(index) < FavoriteListSnapshot.size();
}
sally::plugin_actions::ActionState::Fields CManageFavoritiesDialog::ActionFields()
{
    sally::plugin_actions::ActionState::Fields fields;
    for (const auto& row : FavoriteListSnapshot) fields.push_back({70000, row.Adapter, row.Identity});
    return fields;
}
