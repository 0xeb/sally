// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtCompareArgsDialog.h"

#include "QtDialogControls.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QPointer>

namespace sally::qt
{
const SalLangDialog* QtCompareArgsDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_USERMENUCOMPAREARGS);
}

QtCompareArgsDialog::QtCompareArgsDialog(const CLanguageCatalog& catalog, bool comparingFiles, const std::wstring& name1,
                                         const std::wstring& name2, bool showNames, QtCompareArgsDialogContext context,
                                         const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner),
      catalog_(catalog),
      context_(std::move(context)),
      comparingFiles_(comparingFiles),
      name1_(name1),
      name2_(name2),
      showNames_(showNames)
{
    // WM_INITDIALOG: for folders the caption and the two labels say so
    if (!comparingFiles_)
    {
        setWindowTitle(QString::fromStdWString(String(IDS_USERMENUCOMPAREARGSTITLE)));
        if (QtDialogControl* label = Control(IDT_UMC_NAME1))
            label->SetText(String(IDS_USERMENUCOMPAREARG1));
        if (QtDialogControl* label = Control(IDT_UMC_NAME2))
            label->SetText(String(IDS_USERMENUCOMPAREARG2));
    }
    // Transfer, ttDataToWindow: the names; the check box the reverse of CnfrmShowNamesToCompare
    if (QtDialogControl* box = Control(IDE_UMC_NAME1))
        box->SetText(name1_);
    if (QtDialogControl* box = Control(IDE_UMC_NAME2))
        box->SetText(name2_);
    if (auto* check = dynamic_cast<QtDialogCheck*>(Control(IDC_UMC_SHOWTHISDLG)))
        check->SetChecked(!showNames_);
    // the "how to revert" link (CHyperLink, SetActionShowHint(IDS_UMCCONFIRMHOWTOREV))
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDT_UMC_HOWTOREVERT)))
    {
        const std::wstring hint = String(IDS_UMCCONFIRMHOWTOREV);
        auto show = context_.showHint;
        link->SetHint([show, hint](const QPoint& at) {
            if (show)
                show(at, hint);
        }, hint);
    }
}

std::wstring QtCompareArgsDialog::String(std::uint32_t id) const
{
    const std::wstring* text = catalog_.FindStringPointer(id);
    return text != nullptr ? *text : std::wstring();
}

void QtCompareArgsDialog::Command(std::uint32_t id)
{
    if (id == IDB_UMC_BROWSENAME1 || id == IDB_UMC_BROWSENAME2)
    {
        // BrowseCommand (a file that exists, "All files (*.*)") or GetTargetDirectoryW ("Choose Directory"),
        // from the box's text; the name chosen into the box
        const std::uint32_t edit = id == IDB_UMC_BROWSENAME1 ? IDE_UMC_NAME1 : IDE_UMC_NAME2;
        QtDialogControl* box = Control(edit);
        if (box == nullptr || !context_.browse)
            return;
        QPointer<QtCompareArgsDialog> self(this);
        context_.browse(comparingFiles_, box->Text(), [self, edit](const std::wstring& name) {
            if (self != nullptr)
                if (QtDialogControl* target = self->Control(edit))
                    target->SetText(name);
        });
        return;
    }
    QtDialogHost::Command(id);
}

bool QtCompareArgsDialog::Validate()
{
    // Validate: an empty name refused - the error, then that box (the first one first)
    for (std::uint32_t edit : {static_cast<std::uint32_t>(IDE_UMC_NAME1), static_cast<std::uint32_t>(IDE_UMC_NAME2)})
    {
        const QtDialogControl* box = Control(edit);
        if (box != nullptr && box->Text().empty())
        {
            if (context_.showError)
                context_.showError(String(IDS_ERRORTITLE), String(IDS_FF_EMPTYSTRING));
            SetFocusToId(edit);
            return false;
        }
    }
    return true;
}

void QtCompareArgsDialog::TransferFromControls()
{
    // Transfer, ttDataFromWindow: the names; CnfrmShowNamesToCompare the check box's reverse
    if (const QtDialogControl* box = Control(IDE_UMC_NAME1))
        name1_ = box->Text();
    if (const QtDialogControl* box = Control(IDE_UMC_NAME2))
        name2_ = box->Text();
    if (const auto* check = dynamic_cast<const QtDialogCheck*>(Control(IDC_UMC_SHOWTHISDLG)))
        showNames_ = !check->Checked();
}
}
