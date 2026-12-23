// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtConvertDialog.h"
#include "QtDialogControls.h"
#include "../mainwindow/QtMenuPopup.h"

#include "common/HistoryList.h"
#include "common/text/CaseFolding.h"
#include "common/text/MaskGroup.h"
#include "lang/lang.rh"
#include "resource.rh2"
#include "texts.rh2"

#include <QPointer>

namespace sally::qt
{
namespace
{
constexpr std::uint32_t IdHelp = 9;
constexpr int ConvertHistorySize = 15; // CONVERT_HISTORY_SIZE

// ti.RadioButton(id, value, EOFType)
struct RadioValue
{
    std::uint32_t id;
    int value;
};
constexpr RadioValue EolRadios[] = {{IDC_CHC_EOFNONE, 0}, {IDC_CHC_EOFCRLF, 1}, {IDC_CHC_EOFLF, 2}, {IDC_CHC_EOFCR, 3}};
}

const SalLangDialog* QtConvertDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_CHANGECODING);
}

QtConvertDialog::QtConvertDialog(const CLanguageCatalog& catalog, const sally::viewer::CodeTableSet& tables,
                                 std::vector<std::wstring> history, bool selectionContainsDirectory, QtConvertContext context,
                                 const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), tables_(tables), history_(std::move(history)),
      context_(std::move(context))
{
    // Transfer, ttDataToWindow: the history in the list, "*.*" in the edit; No change; the box off and
    // enabled only for a folder in the selection
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_FILEMASK)))
    {
        std::vector<std::wstring> rows;
        for (const std::wstring& mask : history_)
            if (!mask.empty())
                rows.push_back(mask);
        combo->SetItems(rows);
        combo->SetText(mask_);
    }
    for (const RadioValue& r : EolRadios)
        if (r.value == eolType_)
            if (auto* radio = dynamic_cast<QtDialogCheck*>(Control(r.id)))
                CheckRadio(radio);
    if (QtDialogControl* box = Control(IDC_RECURSESUBDIRS))
        box->SetEnabled(selectionContainsDirectory);
    // WM_INITDIALOG: the Convert button's arrow (BTF_RIGHTARROW), the coding's name, the mask hints link
    if (auto* button = dynamic_cast<QtDialogPushButton*>(Control(IDC_CHC_CHANGECODING)))
        button->SetSallyButton(QtDialogPushButton::SallyRightArrow);
    UpdateCodingText();
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_FILEMASK_HINT)))
    {
        const std::wstring hint = String(IDS_MASKS_HINT);
        auto show = context_.showHint;
        link->SetHint([show, hint](const QPoint& at) {
            if (show)
                show(at, hint);
        }, hint);
    }
}

std::wstring QtConvertDialog::String(std::uint32_t id) const
{
    std::wstring s;
    catalog_.FindString(id, s);
    return s;
}

void QtConvertDialog::UpdateCodingText()
{
    // GetCodeName (IDS_VIEWERNONECODING for 0), the '&' removed
    std::wstring name;
    tables_.CodeName(codeType_, String(IDS_VIEWERNONECODING), name);
    std::wstring shown;
    for (wchar_t c : name)
        if (c != L'&')
            shown.push_back(c);
    if (QtDialogControl* label = Control(IDC_CHC_CODING))
        label->SetText(shown);
}

void QtConvertDialog::CodingMenu()
{
    // CodeTables.InitMenu(hMenu, CodeType): "Don't Convert", the rows (a trailing separator left out), the
    // chosen one checked as a radio item; shown right of the button
    const QtDialogControl* button = Control(IDC_CHC_CHANGECODING);
    if (!context_.openMenu || button == nullptr)
        return;
    std::vector<QtMenuPopupRow> rows;
    QtMenuPopupRow none;
    none.id = CM_CODING_MIN;
    none.text = String(IDS_VIEWERNONECODING);
    none.radio = true;
    none.checked = codeType_ == 0;
    rows.push_back(none);
    for (int i = 0; i < tables_.Count(); i++)
    {
        const sally::viewer::CodeTableRow& table = tables_.rows[static_cast<size_t>(i)];
        if (CM_CODING_MIN + i + 1 > CM_CODING_MAX)
            break;
        QtMenuPopupRow row;
        if (table.separator)
        {
            if (i == tables_.Count() - 1)
                continue;
            row.separator = true;
        }
        else
        {
            row.id = static_cast<unsigned>(CM_CODING_MIN + i + 1);
            row.text = table.name;
            row.radio = true;
            row.checked = codeType_ == i + 1;
        }
        rows.push_back(row);
    }
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtConvertDialog> self(this);
    context_.openMenu(rows, global, [self](unsigned chosen) {
        if (self == nullptr || chosen < static_cast<unsigned>(CM_CODING_MIN) || chosen > static_cast<unsigned>(CM_CODING_MAX))
            return;
        self->codeType_ = static_cast<int>(chosen) - CM_CODING_MIN;
        self->UpdateCodingText();
        self->Repaint();
    });
}

void QtConvertDialog::Command(std::uint32_t id)
{
    if (id == IDC_CHC_CHANGECODING)
    {
        CodingMenu();
        return;
    }
    if (id == IdHelp)
        return; // no help in the Qt build yet
    QtDialogHost::Command(id);
}

bool QtConvertDialog::Validate()
{
    // the mask (the error, the bad character selected), then an action ("At least one convert action
    // must be specified.", the focus on the Convert button)
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_FILEMASK)))
    {
        MaskGroup masks;
        int errorPos = 0;
        if (!masks.Prepare(combo->Text(), false, errorPos))
        {
            if (context_.showError)
                context_.showError(String(IDS_ERRORTITLE), String(IDS_INCORRECTSYNTAX));
            SetFocusToId(IDE_FILEMASK);
            combo->SetEditSelection(errorPos, errorPos + 1);
            return false;
        }
    }
    const auto* none = dynamic_cast<const QtDialogCheck*>(Control(IDC_CHC_EOFNONE));
    if (none != nullptr && none->Checked() && codeType_ == 0)
    {
        if (context_.showError)
            context_.showError(String(IDS_ERRORTITLE), String(IDS_SPECIFY_CONVERT_ACTION));
        SetFocusToId(IDC_CHC_CHANGECODING);
        return false;
    }
    return true;
}

void QtConvertDialog::TransferFromControls()
{
    // Transfer, ttDataFromWindow: the mask (to the history's front, without case), the end of line, the box
    if (const QtDialogControl* combo = Control(IDE_FILEMASK))
    {
        mask_ = combo->Text();
        HistoryAddToFront(history_, ConvertHistorySize, mask_, [](const std::wstring& a, const std::wstring& b) {
            return sally::text::CompareFolded(a, b) == 0;
        });
    }
    for (const RadioValue& r : EolRadios)
        if (const auto* radio = dynamic_cast<const QtDialogCheck*>(Control(r.id)); radio != nullptr && radio->Checked())
            eolType_ = r.value;
    if (const auto* box = dynamic_cast<const QtDialogCheck*>(Control(IDC_RECURSESUBDIRS)))
        subDirs_ = box->Checked();
}
}
