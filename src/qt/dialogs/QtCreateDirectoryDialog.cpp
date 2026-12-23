// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtCreateDirectoryDialog.h"
#include "QtDialogControls.h"
#include "common/HistoryList.h"
#include "../platform/QtPlatformServices.h"
#include "lang/lang.rh"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
std::wstring String(const CLanguageCatalog& catalog, unsigned id)
{
    const auto* text = catalog.FindStringPointer(id);
    return text ? *text : std::wstring();
}
}

const SalLangDialog* QtCreateDirectoryDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_COPYMOVEDIALOG_CB);
}

QtCreateDirectoryDialog::QtCreateDirectoryDialog(const CLanguageCatalog& catalog, const std::wstring& typed,
                                                 std::vector<std::wstring>& history, const QtControlPainter& painter,
                                                 QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), value_(typed), history_(history)
{
    setWindowTitle(QString::fromStdWString(String(catalog, IDS_CREATEDIRECTORY_TITLE)));
    if (auto* subject = Control(IDS_SUBJECT))
        subject->SetText(String(catalog, IDS_CREATEDIRECTORY_TEXT));
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
    {
        std::vector<std::wstring> rows;
        for (const auto& entry : history_)
            if (!entry.empty())
                rows.push_back(entry);
        combo->SetItems(std::move(rows));
        combo->SetText(value_);
        combo->SetEditSelection(0, -1);
    }
}

SalAccessibleNode QtCreateDirectoryDialog::AccessibleSelf() const
{
    auto node = QtDialogHost::AccessibleSelf();
    node.name = windowTitle().toStdWString();
    return node;
}

void QtCreateDirectoryDialog::TransferFromControls()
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
