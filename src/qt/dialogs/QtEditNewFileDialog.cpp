// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtEditNewFileDialog.h"
#include "QtDialogControls.h"
#include "QtMessageBox.h"
#include "../mainwindow/QtMenuPopup.h"
#include "common/HistoryList.h"
#include "../platform/QtPlatformServices.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QPointer>

namespace sally::qt
{
namespace
{
std::wstring String(const CLanguageCatalog& catalog, unsigned id)
{
    const auto* text = catalog.FindStringPointer(id);
    return text ? *text : std::wstring();
}

DialogControlLayout* Item(DialogLayout& layout, std::uint32_t id)
{
    for (auto& item : layout.controls)
        if (item.control != nullptr && item.control->Id == id)
            return &item;
    return nullptr;
}
}

const SalLangDialog* QtEditNewFileDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_COPYMOVEDIALOG_CB_BTSML);
}

QtEditNewFileDialog::QtEditNewFileDialog(const CLanguageCatalog& catalog, const std::wstring& offered, int selectionEnd,
                                         std::vector<std::wstring>& history, OpenMenu openMenu, DefaultChosen defaultChosen,
                                         const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner,
                   [](DialogLayout& layout, const QtGdiText&, const DialogBaseUnits&) {
                       const DialogControlLayout* combo = Item(layout, IDE_PATH);
                       if (DialogControlLayout* browse = Item(layout, IDB_BROWSE); browse != nullptr && combo != nullptr)
                       {
                           browse->rect.y = combo->rect.y;
                           browse->rect.cy = combo->rect.cy;
                       }
                   }),
      catalog_(catalog), value_(offered), history_(history), openMenu_(std::move(openMenu)),
      defaultChosen_(std::move(defaultChosen))
{
    setWindowTitle(QString::fromStdWString(String(catalog, IDS_EDITNEWFILE)));
    if (auto* subject = Control(IDS_SUBJECT))
        subject->SetText(String(catalog, IDS_NEWFILENAME));
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
    {
        std::vector<std::wstring> rows;
        for (const auto& entry : history_)
            if (!entry.empty())
                rows.push_back(entry);
        combo->SetItems(std::move(rows));
        combo->SetText(value_);
        combo->SetEditSelection(0, selectionEnd);
    }
    if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(IDB_BROWSE)))
        browse->SetSallyButton(QtDialogPushButton::SallyRightArrow);
}

SalAccessibleNode QtEditNewFileDialog::AccessibleSelf() const
{
    auto node = QtDialogHost::AccessibleSelf();
    node.name = windowTitle().toStdWString();
    return node;
}

void QtEditNewFileDialog::Command(std::uint32_t id)
{
    if (id != IDB_BROWSE)
    {
        QtDialogHost::Command(id);
        return;
    }
    const QtDialogControl* button = Control(IDB_BROWSE);
    if (!openMenu_ || button == nullptr)
        return;
    std::vector<QtMenuPopupRow> rows(3);
    rows[0].id = 1;
    rows[0].text = String(catalog_, IDS_EDITNEWFILE_SAVEASDEFAULT);
    rows[1].id = 2;
    rows[1].text = String(catalog_, IDS_EDITNEWFILE_REVERTDEFAULT);
    if (const size_t at = rows[1].text.find(L"%s"); at != std::wstring::npos)
        rows[1].text.replace(at, 2, String(catalog_, IDS_EDITNEWFILE_DEFAULTNAME));
    rows[2].id = 3;
    rows[2].text = String(catalog_, IDS_EDITNEWFILE_DERIVEDDEFAULT);
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtEditNewFileDialog> self(this);
    openMenu_(rows, global, [self](unsigned chosen) {
        if (self == nullptr || (chosen != 1 && chosen != 2 && chosen != 3))
            return;
        std::wstring text;
        if (auto* combo = dynamic_cast<QtDialogCombo*>(self->Control(IDE_PATH)))
            text = combo->Text();
        if (const std::uint32_t problem = self->defaultChosen_ ? self->defaultChosen_(chosen, text) : 0)
        {
            QtMessageBox::Start(String(self->catalog_, IDS_ERRORTITLE), String(self->catalog_, problem), QtSystemIcon::Exclamation,
                                self->Painter(), self);
            self->SetFocusToId(IDE_PATH);
        }
        self->Repaint();
    });
}

void QtEditNewFileDialog::TransferFromControls()
{
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
    {
        value_ = combo->Text();
        const auto folds = QtPlatformMaskFolds();
        HistoryAddToFront(history_, 20, value_, [folds](const std::wstring& a, const std::wstring& b) {
            return folds.compareNoCase(a.c_str(), b.c_str()) == 0;
        });
    }
}
}
