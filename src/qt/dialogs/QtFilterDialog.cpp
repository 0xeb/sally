// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtFilterDialog.h"

#include "QtDialogControls.h"
#include "common/PaneFilterSetting.h"
#include "common/ui/SelectMaskDialog.h"
#include "lang/lang.rh"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
std::wstring String(const CLanguageCatalog& catalog, std::uint32_t id)
{
    const std::wstring* text = catalog.FindStringPointer(id);
    return text != nullptr ? *text : std::wstring();
}
}

const SalLangDialog* QtFilterDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_CHANGEFILTER);
}

QtFilterDialog::QtFilterDialog(const CLanguageCatalog& catalog, bool useFilter, const std::wstring& masks,
                               QtFilterDialogContext context, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner),
      catalog_(catalog),
      context_(std::move(context)),
      use_(useFilter),
      masks_(masks)
{
    // Transfer, ttDataToWindow: the radio buttons, the history into the list, the masks into the edit
    if (QtDialogControl* radio = Control(use_ ? IDC_USEFILTER : IDC_DONTUSEFILTER))
        CheckRadio(radio);
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_FILTER)))
    {
        if (context_.history != nullptr)
            combo->SetItems(SelectMaskListRows(*context_.history)); // LoadComboFromStdHistoryValues
        combo->SetText(masks_);
        // CBN_EDITCHANGE, CBN_SELCHANGE: typing in the box or taking a row of its list chooses "Use
        // filter:" (CheckDlgButton: no BN_CLICKED, the focus stays in the box)
        combo->SetChanged([this] {
            if (!Using())
                if (QtDialogControl* use = Control(IDC_USEFILTER))
                    CheckRadio(use);
        });
    }
    // WM_INITDIALOG: the hint link (CHyperLink, SetActionShowHint(IDS_MASKS_HINT))
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_FILEMASK_HINT)))
    {
        const std::wstring hint = String(catalog_, IDS_MASKS_HINT);
        auto show = context_.showHint;
        link->SetHint([show, hint](const QPoint& at) {
            if (show)
                show(at, hint);
        }, hint);
    }
    // WM_INITDIALOG with the filter on: the focus in the box (WM_NEXTDLGCTL: its text selected), not
    // on the first tab stop
    if (use_)
    {
        SetFocusToId(IDE_FILTER);
        KeepOwnFocus();
    }
}

bool QtFilterDialog::Using() const
{
    const auto* radio = dynamic_cast<const QtDialogCheck*>(Control(IDC_USEFILTER));
    return radio != nullptr && radio->Checked();
}

void QtFilterDialog::Clicked(std::uint32_t id)
{
    // BN_CLICKED on "Use filter:": the focus to the box (WM_NEXTDLGCTL: its text selected)
    if (id == IDC_USEFILTER)
        SetFocusToId(IDE_FILTER);
}

bool QtFilterDialog::Validate()
{
    // "Use filter:": the masks must prepare; "Do not use filter": nothing is checked
    auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_FILTER));
    if (combo == nullptr)
        return true;
    const PaneFilterCheck check = PaneFilterValidate(Using(), combo->Text());
    if (check.valid)
        return true;
    if (context_.showError)
        context_.showError(String(catalog_, IDS_ERRORTITLE), String(catalog_, IDS_INCORRECTSYNTAX));
    SetFocusToId(IDE_FILTER); // ti.ErrorOn, then the wrong character selected
    combo->SetEditSelection(check.errorPos, check.errorPos + 1);
    Repaint();
    return false;
}

void QtFilterDialog::TransferFromControls()
{
    // Transfer, ttDataFromWindow: the choice and, in use, the masks, also to the front of the history both panels
    // share; unused ones were not checked and are left as they were
    use_ = Using();
    if (!use_)
        return;
    if (const auto* combo = dynamic_cast<const QtDialogCombo*>(Control(IDE_FILTER)))
        masks_ = combo->Text();
    if (context_.history != nullptr && context_.equalNoCase)
        PaneFilterRemember(*context_.history, masks_, context_.equalNoCase);
}
}
