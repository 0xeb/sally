// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSharesDialog.h"
#include "QtDialogControls.h"
#include "QtMessageBox.h"

#include "common/PaneDelete.h"

#include "lang/lang.rh"
#include "texts.rh2"

#include <QPointer>

#include <algorithm>
#include <cwctype>

namespace sally::qt
{
namespace
{
bool LessIgnoreCase(const std::wstring& a, const std::wstring& b)
{
    const size_t n = (std::min)(a.size(), b.size());
    for (size_t i = 0; i < n; i++)
    {
        const wchar_t x = static_cast<wchar_t>(std::towlower(a[i]));
        const wchar_t y = static_cast<wchar_t>(std::towlower(b[i]));
        if (x != y)
            return x < y;
    }
    return a.size() < b.size();
}
} // namespace

const SalLangDialog* QtSharesDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_SHARES);
}

std::wstring QtSharesDialog::Text(std::uint32_t id) const
{
    std::wstring s;
    catalog_.FindString(id, s);
    return s;
}

QtSharesDialog::QtSharesDialog(const CLanguageCatalog& catalog,
                               std::function<void(const std::wstring& localPath)> onFocus,
                               std::function<void(const std::wstring& title, const std::wstring& text)> showError,
                               std::function<std::wstring(std::uint32_t error)> errorText,
                               const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner),
      catalog_(catalog),
      onFocus_(std::move(onFocus)),
      showError_(std::move(showError)),
      errorText_(std::move(errorText))
{
    if (auto* list = ReplaceControl<QtDialogListView>(IDC_SHARES_LIST)) // the host makes no list view by itself
    {
        list->SetFullRowSelect(true);
        list->SetOnDoubleClick([this](int) { Command(1); });
        list->InsertColumn(Text(IDS_SHARES_NAME), false);
        list->InsertColumn(Text(IDS_SHARES_PATH), false);
        list->InsertColumn(Text(IDS_SHARES_COMMENT), false);
        const int w = list->ClientWidth();
        list->SetColumnWidth(0, (std::max)(80, w / 4));
        list->SetColumnWidth(1, (std::max)(140, w / 2));
        list->SetColumnWidth(2, (std::max)(80, w - (w / 4) - (w / 2)));
        list->SetDisplayInfo(
            [this](int item, int col) -> std::wstring {
                if (item < 0 || static_cast<size_t>(item) >= shares_.size())
                    return {};
                const QtLocalShare& s = shares_[static_cast<size_t>(item)];
                if (col == 0)
                    return s.name;
                if (col == 1)
                    return s.path;
                return s.comment;
            },
            nullptr);
        list->SetOnChanged([this]() { UpdateButtons(); });
    }
    Refresh();
}

void QtSharesDialog::Refresh()
{
    shares_ = QtPlatformLocalShares();
    std::sort(shares_.begin(), shares_.end(), [](const QtLocalShare& a, const QtLocalShare& b) {
        return LessIgnoreCase(a.name, b.name);
    });
    if (auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_SHARES_LIST)))
    {
        list->SetItemCount(static_cast<int>(shares_.size()));
        if (!shares_.empty())
            list->SetItemState(0, true, true);
    }
    UpdateButtons();
}

void QtSharesDialog::UpdateButtons()
{
    int focused = -1;
    if (auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_SHARES_LIST)))
        focused = list->FocusedItem();
    const bool hasSelection = focused >= 0 && static_cast<size_t>(focused) < shares_.size();
    if (QtDialogControl* stopBtn = Control(IDC_SHARES_STOP))
        stopBtn->SetEnabled(hasSelection);
    if (QtDialogControl* okBtn = Control(1)) // IDOK
        okBtn->SetEnabled(hasSelection);
}

void QtSharesDialog::Command(std::uint32_t id)
{
    if (id == IDC_SHARES_STOP)
    {
        int focused = -1;
        if (auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_SHARES_LIST)))
            focused = list->FocusedItem();
        if (focused >= 0 && static_cast<size_t>(focused) < shares_.size())
        {
            const std::wstring name = shares_[static_cast<size_t>(focused)].name;
            const QPointer<QtSharesDialog> self(this);
            if (QtMessageBox::ShellDecision(Text(IDS_QUESTION), PaneFormatOne(Text(IDS_CONFIRM_STOPSHARE), name), QtSystemIcon::Question, Painter(), this,
                                            QtMessageBoxButtons::OkCancel) != 1 ||
                self == nullptr)
                return;
            const std::uint32_t err = QtPlatformDeleteShare(name);
            if (err != 0 && showError_)
                showError_(Text(IDS_ERRORTITLE), errorText_ ? errorText_(err) : std::wstring());
            Refresh();
        }
        return;
    }
    if (id == 1) // IDOK
    {
        int focused = -1;
        if (auto* list = dynamic_cast<QtDialogListView*>(Control(IDC_SHARES_LIST)))
            focused = list->FocusedItem();
        if (focused >= 0 && static_cast<size_t>(focused) < shares_.size() && onFocus_)
            onFocus_(shares_[static_cast<size_t>(focused)].path);
        End(1);
        return;
    }
    if (id == 9) // IDHELP
        return;
    QtDialogHost::Command(id);
}

} // namespace sally::qt
