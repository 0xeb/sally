// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtNetworkShareDialogs.h"

#if !defined(_WIN32)

#include "QtDialogControls.h"

#include "common/PaneDelete.h"
#include "lang/lang.rh"

#include <QString>

#include <algorithm>

namespace sally::qt
{
const SalLangDialog* QtNetworkPasswordDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_ENTERPASSWD);
}

QtNetworkPasswordDialog::QtNetworkPasswordDialog(const CLanguageCatalog& catalog, const std::wstring& share, const QtShareLogon& suggested,
                                                 const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner)
{
    setObjectName("networkPasswordDialog");
    if (QtDialogControl* path = Control(IDS_NETPATH))
        path->SetText(share);
    if (auto* user = dynamic_cast<QtDialogEdit*>(Control(IDE_NETUSER)))
    {
        user->SetLimit(513);
        user->SetText(suggested.domain.empty() ? suggested.user : suggested.domain + L"\\" + suggested.user);
    }
    if (auto* password = dynamic_cast<QtDialogEdit*>(Control(IDE_NETPASSWD)))
        password->SetLimit(256);
    if (!suggested.user.empty())
    {
        KeepOwnFocus();
        SetFocusToId(IDE_NETPASSWD);
    }
}

void QtNetworkPasswordDialog::TransferFromControls()
{
    if (const QtDialogControl* user = Control(IDE_NETUSER))
        SmbSplitUser(user->Text(), logon_.domain, logon_.user);
    if (const QtDialogControl* password = Control(IDE_NETPASSWD))
        logon_.password = password->Text();
}

const SalLangDialog* QtSelectShareDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_SELECT_SHARE);
}

QtSelectShareDialog::QtSelectShareDialog(const CLanguageCatalog& catalog, const std::wstring& server, std::vector<std::wstring> shares,
                                         const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), shares_(std::move(shares))
{
    setObjectName("selectShareDialog");
    std::sort(shares_.begin(), shares_.end(), [](const std::wstring& a, const std::wstring& b) {
        const int order = QString::compare(QString::fromStdWString(a), QString::fromStdWString(b), Qt::CaseInsensitive);
        return order != 0 ? order < 0 : a < b;
    });
    if (QtDialogControl* label = Control(IDC_SELECT_SHARE_LABEL))
        label->SetText(PaneFormatOne(label->Text(), server));
    if (auto* list = ReplaceControl<QtDialogListView>(IDC_SELECT_SHARE_LIST))
    {
        list->SetFullRowSelect(true);
        list->SetNoColumnHeader(true);
        list->InsertColumn(std::wstring(), false);
        list->SetColumnWidth(0, list->ClientWidth());
        list->SetDisplayInfo(
            [this](int item, int) { return item >= 0 && static_cast<size_t>(item) < shares_.size() ? shares_[static_cast<size_t>(item)] : std::wstring(); },
            nullptr);
        list->SetItemCount(static_cast<int>(shares_.size()));
        if (!shares_.empty())
            list->SetItemState(0, true, true);
        list->SetOnDoubleClick([this](int) { Command(1); });
        list->SetOnChanged([this] {
            if (QtDialogControl* ok = Control(1))
                ok->SetEnabled(Focused() >= 0);
        });
    }
}

int QtSelectShareDialog::Focused() const
{
    const auto* list = dynamic_cast<const QtDialogListView*>(Control(IDC_SELECT_SHARE_LIST));
    const int item = list != nullptr ? list->FocusedItem() : -1;
    return item >= 0 && static_cast<size_t>(item) < shares_.size() ? item : -1;
}

void QtSelectShareDialog::TransferFromControls()
{
    if (const int item = Focused(); item >= 0)
        share_ = shares_[static_cast<size_t>(item)];
}
}

#endif
