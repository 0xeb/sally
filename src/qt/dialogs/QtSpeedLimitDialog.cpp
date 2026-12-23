// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSpeedLimitDialog.h"

#include "QtDialogControls.h"
#include "common/SpeedLimit.h"
#include "lang/lang.rh"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
std::wstring String(const CLanguageCatalog& catalog, std::uint32_t id)
{
    const std::wstring* s = catalog.FindStringPointer(id);
    return s != nullptr ? *s : std::wstring();
}
}

const SalLangDialog* QtSpeedLimitDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_SETSPEEDLIM);
}

QtSpeedLimitDialog::QtSpeedLimitDialog(const CLanguageCatalog& catalog, bool useSpeedLimit, std::uint32_t speedLimit,
                                       const QtControlPainter& painter, QWidget* owner,
                                       std::function<void(const std::wstring&, const std::wstring&)> showError)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), showError_(std::move(showError)), use_(useSpeedLimit),
      limit_(speedLimit)
{
    // Transfer, ttDataToWindow: the radio buttons, the limit in its largest unit, the units' list
    if (auto* radio = dynamic_cast<QtDialogCheck*>(Control(use_ ? IDC_SETSPLIMUSE : IDC_SETSPLIMDONTUSE)))
        CheckRadio(radio);
    DWORD number = 0;
    int units = 0;
    SalSpeedLimitToText(limit_, number, units);
    if (auto* list = dynamic_cast<QtDialogListCombo*>(Control(IDC_SETSPLIMUNITS)))
    {
        list->SetItems({String(catalog, IDS_SPEED_B_per_s), String(catalog, IDS_SPEED_KB_per_s), String(catalog, IDS_SPEED_MB_per_s),
                        String(catalog, IDS_SPEED_GB_per_s)});
        list->SetSelected(units);
    }
    if (QtDialogControl* edit = Control(IDE_SETSPLIMNUMBER))
        edit->SetText(std::to_wstring(number)); // EM_LIMITTEXT 19
    EnableControls();
}

bool QtSpeedLimitDialog::Using() const
{
    const auto* radio = dynamic_cast<const QtDialogCheck*>(Control(IDC_SETSPLIMUSE));
    return radio != nullptr && radio->Checked();
}

void QtSpeedLimitDialog::EnableControls()
{
    const bool on = Using();
    if (QtDialogControl* c = Control(IDE_SETSPLIMNUMBER))
        c->SetEnabled(on);
    if (QtDialogControl* c = Control(IDC_SETSPLIMUNITS))
        c->SetEnabled(on);
}

void QtSpeedLimitDialog::Clicked(std::uint32_t id)
{
    // BN_CLICKED on a radio button: the number and the unit follow it
    if (id == IDC_SETSPLIMDONTUSE || id == IDC_SETSPLIMUSE)
        EnableControls();
}

bool QtSpeedLimitDialog::Validate()
{
    if (!Using())
        return true;
    const auto* list = dynamic_cast<const QtDialogListCombo*>(Control(IDC_SETSPLIMUNITS));
    const QtDialogControl* edit = Control(IDE_SETSPLIMNUMBER);
    if (list != nullptr && edit != nullptr && SalSpeedLimitFromText(list->Selected(), edit->Text().c_str(), nullptr))
        return true;
    if (showError_)
        showError_(String(catalog_, IDS_ERRORTITLE), String(catalog_, IDS_SPEEDLIMITSIZE));
    SetFocusToId(IDE_SETSPLIMNUMBER); // ti.ErrorOn: the edit focused, its text selected
    return false;
}

void QtSpeedLimitDialog::TransferFromControls()
{
    use_ = Using();
    if (use_)
    {
        const auto* list = dynamic_cast<const QtDialogListCombo*>(Control(IDC_SETSPLIMUNITS));
        const QtDialogControl* edit = Control(IDE_SETSPLIMNUMBER);
        DWORD limit = 0; // GetSpeedLimit's
        if (list != nullptr && edit != nullptr && SalSpeedLimitFromText(list->Selected(), edit->Text().c_str(), &limit))
            limit_ = limit;
        else
            use_ = false;
    }
}
}
