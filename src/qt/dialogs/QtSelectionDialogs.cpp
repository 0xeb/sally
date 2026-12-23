// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSelectionDialogs.h"

#include "QtDialogControls.h"
#include "lang/lang.rh"

namespace sally::qt
{
namespace
{
QtDialogCheck* Radio(QtDialogHost& host, std::uint32_t id)
{
    return dynamic_cast<QtDialogCheck*>(host.Control(id));
}
bool Checked(const QtDialogHost& host, std::uint32_t id)
{
    const auto* radio = dynamic_cast<const QtDialogCheck*>(host.Control(id));
    return radio != nullptr && radio->Checked();
}
}

const SalLangDialog* QtSaveSelectionDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_SAVESELECTION);
}

QtSaveSelectionDialog::QtSaveSelectionDialog(const CLanguageCatalog& catalog, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner)
{
    // Transfer, ttDataToWindow: the memory checked (clipboard FALSE)
    if (QtDialogCheck* memory = Radio(*this, IDC_SAVESEL_MEMORY))
        memory->SetChecked(true);
}

void QtSaveSelectionDialog::TransferFromControls()
{
    clipboard_ = Checked(*this, IDC_SAVESEL_CLIPBOARD);
}

const SalLangDialog* QtLoadSelectionDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_LOADSELECTION);
}

QtLoadSelectionDialog::QtLoadSelectionDialog(const CLanguageCatalog& catalog, bool clipboardValid, bool memoryValid,
                                             const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner)
{
    // RestoreGlobalSelection: the clipboard when the memory is empty; Replace; a source with nothing
    // in it disabled (Transfer, ttDataToWindow)
    clipboard_ = !memoryValid;
    if (QtDialogCheck* clipboard = Radio(*this, IDC_LOADSEL_CLIPBOARD))
    {
        clipboard->SetChecked(clipboard_);
        clipboard->SetEnabled(clipboardValid);
    }
    if (QtDialogCheck* memory = Radio(*this, IDC_LOADSEL_MEMORY))
    {
        memory->SetChecked(!clipboard_);
        memory->SetEnabled(memoryValid);
    }
    if (QtDialogCheck* copy = Radio(*this, IDC_LOADSEL_COPY))
        copy->SetChecked(true);
}

void QtLoadSelectionDialog::TransferFromControls()
{
    clipboard_ = Checked(*this, IDC_LOADSEL_CLIPBOARD);
    operation_ = Checked(*this, IDC_LOADSEL_OR)     ? StoredSelectionOperation::Add
                 : Checked(*this, IDC_LOADSEL_DIFF) ? StoredSelectionOperation::Remove
                 : Checked(*this, IDC_LOADSEL_AND)  ? StoredSelectionOperation::Intersect
                                                    : StoredSelectionOperation::Replace;
}
}
