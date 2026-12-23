// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSelectMaskDialog.h"

#include "QtDialogControls.h"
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

const SalLangDialog* QtSelectMaskDialog::Template(const CLanguageCatalog& catalog, bool select)
{
    return catalog.FindDialog(select ? IDD_SELECTMASK : IDD_DESELECTMASK);
}

QtSelectMaskDialog::QtSelectMaskDialog(const CLanguageCatalog& catalog, bool select, std::wstring& mask,
                                       QtSelectMaskContext context, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog, select), painter, owner),
      catalog_(catalog),
      mask_(mask),
      context_(std::move(context))
{
    // Transfer, ttDataToWindow: the history into the list, the mask into the edit
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_FILEMASK)))
    {
        if (context_.history != nullptr)
            combo->SetItems(SelectMaskListRows(*context_.history));
        combo->SetText(mask_);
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
}

bool QtSelectMaskDialog::Validate()
{
    auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_FILEMASK));
    if (combo == nullptr)
        return true;
    const SelectMaskCheck check = SelectMaskValidate(combo->Text());
    if (check.valid)
        return true;
    // the error, then the focus to the combo box with the wrong character selected
    if (context_.showError)
        context_.showError(String(catalog_, IDS_ERRORTITLE), String(catalog_, IDS_INCORRECTSYNTAX));
    SetFocusToId(IDE_FILEMASK);
    combo->SetEditSelection(check.errorPos, check.errorPos + 1);
    return false;
}

void QtSelectMaskDialog::TransferFromControls()
{
    // Transfer, ttDataFromWindow: the mask out, to the front of the shared history
    auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_FILEMASK));
    if (combo == nullptr)
        return;
    mask_ = combo->Text();
    if (context_.history != nullptr && context_.equalNoCase)
        SelectMaskRemember(*context_.history, mask_, context_.equalNoCase);
}
}
