// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtQuickRenameDialog.h"
#include "QtDialogControls.h"
#include "common/HistoryList.h"
#include "common/PaneQuickRename.h"
#include "common/ui/StaticTextFit.h"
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
std::wstring Insert(std::wstring format, const std::wstring& value)
{
    const auto at = format.find(L"%s");
    if (at != std::wstring::npos)
        format.replace(at, 2, value);
    return format;
}
}
const SalLangDialog* QtQuickRenameDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_COPYMOVEDIALOG_CB);
}
QtQuickRenameDialog::QtQuickRenameDialog(const CLanguageCatalog& catalog, const std::wstring& sourceName,
                                       bool directory, const std::wstring& typed, std::vector<std::wstring>& history,
                                       const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), value_(typed), history_(history)
{
    setWindowTitle(QString::fromStdWString(String(catalog, IDS_RENAME_TITLE)));
    if (auto* subject = Control(IDS_SUBJECT))
    {
        const std::wstring format = Insert(String(catalog, IDS_RENAME_TO),
                                         String(catalog, directory ? IDS_QUESTION_DIRECTORY : IDS_QUESTION_FILE));
        const auto insertion = format.find(L"%s");
        const std::wstring text = Insert(format, sourceName);
        const auto widths = Text().CumulativeWidths(text);
        subject->SetText(insertion == std::wstring::npos ? text :
            StaticTextInsertionEllipsis(text, static_cast<int>(insertion), static_cast<int>(sourceName.size()),
                                       widths.data(), widths.empty() ? 0 : widths.back(), subject->Rect().width(),
                                       Text().PlainWidth(L"...")));
    }
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
    {
        std::vector<std::wstring> rows;
        for (const auto& entry : history_)
            if (!entry.empty())
                rows.push_back(entry);
        combo->SetItems(std::move(rows));
        combo->SetText(value_);
    }
}
SalAccessibleNode QtQuickRenameDialog::AccessibleSelf() const
{
    auto node = QtDialogHost::AccessibleSelf();
    node.name = windowTitle().toStdWString();
    return node;
}
void QtQuickRenameDialog::SelectName(bool directory, bool selectAll)
{
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDE_PATH)))
        combo->SetEditSelection(0, PaneRenameFirstSelectionEnd(value_, directory, selectAll));
}
void QtQuickRenameDialog::TransferFromControls()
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
