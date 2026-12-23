// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtChangeCaseDialog.h"
#include "QtDialogControls.h"

#include "lang/lang.rh"

namespace sally::qt
{
namespace
{
struct RadioValue
{
    std::uint32_t id;
    int value;
};
constexpr RadioValue FormatRadios[] = {{IDC_CAPITALIZE, 1}, {IDC_LOWERCASE, 2}, {IDC_UPPERCASE, 3}, {IDC_PARTMIXEDCASE, 7}};
constexpr RadioValue ChangeRadios[] = {{IDC_WHOLENAME, 0}, {IDC_ONLYNAME, 1}, {IDC_ONLYEXT, 2}};
}

const SalLangDialog* QtChangeCaseDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_CHANGECASE);
}

QtChangeCaseDialog::QtChangeCaseDialog(const CLanguageCatalog& catalog, bool selectionContainsDirectory,
                                       const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner)
{
    for (const RadioValue& r : FormatRadios)
        if (r.value == format_)
            if (auto* radio = dynamic_cast<QtDialogCheck*>(Control(r.id)))
                CheckRadio(radio);
    for (const RadioValue& r : ChangeRadios)
        if (r.value == change_)
            if (auto* radio = dynamic_cast<QtDialogCheck*>(Control(r.id)))
                CheckRadio(radio);
    if (auto* box = Control(IDC_RECURSESUBDIRS))
        box->SetEnabled(selectionContainsDirectory);
}

void QtChangeCaseDialog::TransferFromControls()
{
    for (const RadioValue& r : FormatRadios)
        if (const auto* radio = dynamic_cast<const QtDialogCheck*>(Control(r.id)); radio != nullptr && radio->Checked())
            format_ = r.value;
    for (const RadioValue& r : ChangeRadios)
        if (const auto* radio = dynamic_cast<const QtDialogCheck*>(Control(r.id)); radio != nullptr && radio->Checked())
            change_ = r.value;
    if (const auto* box = dynamic_cast<const QtDialogCheck*>(Control(IDC_RECURSESUBDIRS)))
        subDirs_ = box->Checked();
}
}
