// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtArchiveUpdateDialog.h"
#include "../platform/QtDpiImage.h"
#include "QtDialogControls.h"
#include "QtDialogListBox.h"
#include "QtMessageBox.h"
#include "common/lang/LanguageCatalog.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QPainter>

namespace sally::qt
{
namespace
{
QColor Color(SalRgb c) { return QColor(c.R, c.G, c.B); }
constexpr std::uint32_t IdOk = 1, IdCancel = 2;
}

const SalLangDialog* QtArchiveUpdateDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_ARCHIVEUPDATE);
}

QtArchiveUpdateDialog::QtArchiveUpdateDialog(const CLanguageCatalog& catalog, QtArchiveUpdateContext context,
                                             std::vector<sally::archives::EditStamp> files, const QtControlPainter& painter,
                                             QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), context_(std::move(context)), files_(std::move(files))
{
    setObjectName("archiveUpdateDialog");
    if (QtDialogControl* name = Control(IDT_ARCHIVENAME))
        name->SetText(context_.archive);
    list_ = ReplaceControl<QtDialogListBox>(IDL_UPDATEDFILES);
    if (list_ != nullptr)
    {
        list_->SetExtendedSelection(true);
        list_->SetItemHeight(Text().Metrics().height);
        list_->SetBackground(painter.Colors().window);
        list_->SetDrawRow([this](QImage& image, const QRect& r, int row, bool selected, bool focused) {
            DrawRow(image, r, row, selected, focused);
        });
        list_->SetRowName([this](int row) {
            return row >= 0 && static_cast<size_t>(row) < files_.size()
                       ? sally::archives::EditStampRow(files_[static_cast<size_t>(row)], context_.separator)
                       : std::wstring();
        });
        list_->SetSelChange([this](int) { EnableButtons(); });
    }
    Fill();
    SetFocusToId(IdOk);
}

std::wstring QtArchiveUpdateDialog::String(std::uint32_t id) const
{
    const std::wstring* text = catalog_.FindStringPointer(id);
    return text != nullptr ? *text : std::wstring();
}

void QtArchiveUpdateDialog::AskYesNo(std::uint32_t textId, std::function<void()> yes)
{
    QtMessageBox::Start(String(IDS_QUESTION), String(textId), QtSystemIcon::Question, Painter(), this,
                        [yes = std::move(yes)](int result) {
                            if (result == 6)
                                yes();
                        },
                        QtMessageBoxButtons::YesNo);
}

void QtArchiveUpdateDialog::Fill()
{
    if (list_ == nullptr)
        return;
    list_->ResetContent();
    for (size_t i = 0; i < files_.size(); i++)
        list_->InsertRow(-1);
    list_->SetSel(-1, true);
    EnableButtons();
}

void QtArchiveUpdateDialog::EnableButtons()
{
    const bool any = list_ != nullptr && list_->SelCount() > 0;
    for (std::uint32_t id : {static_cast<std::uint32_t>(IDB_COPYSELTO), static_cast<std::uint32_t>(IDB_IGNORESEL)})
        if (QtDialogControl* button = Control(id))
        {
            const bool hadFocus = FocusedId() == id;
            button->SetEnabled(any);
            if (hadFocus && !any)
                SetFocusToId(IdOk);
        }
    Repaint();
}

void QtArchiveUpdateDialog::DrawRow(QImage& image, const QRect& r, int row, bool selected, bool focused) const
{
    const QtControlColors& c = Painter().Colors();
    QPainter(&image).fillRect(r, Color(selected ? c.highlight : c.window));
    if (row < 0 || static_cast<size_t>(row) >= files_.size())
        return;
    const std::wstring text = sally::archives::EditStampRow(files_[static_cast<size_t>(row)], context_.separator);
    QImage cell = CopyLogicalRect(image, r);
    Text().Draw(cell, 2, 0, text, Color(selected ? c.highlightText : c.windowText), false);
    QPainter(&image).drawImage(r.topLeft(), cell);
    (void)focused;
}

void QtArchiveUpdateDialog::Command(std::uint32_t id)
{
    switch (id)
    {
    case IdCancel:
        if (files_.empty())
        {
            End(IdCancel);
            return;
        }
        AskYesNo(IDS_ARCREALLYIGNOREALL, [this] {
            files_.clear();
            End(IdCancel);
        });
        return;
    case IDB_COPYSELTO:
    {
        if (list_ == nullptr || list_->SelCount() == 0 || !context_.pickFolder || !context_.copyTo)
            return;
        std::vector<sally::archives::EditStamp> chosen;
        for (int row : list_->SelectedRows())
            if (static_cast<size_t>(row) < files_.size())
                chosen.push_back(files_[static_cast<size_t>(row)]);
        std::wstring start = context_.archive;
        const size_t cut = start.find_last_of(L"/\\");
        start = cut == std::wstring::npos ? std::wstring() : start.substr(0, cut);
        context_.pickFolder(start, [this, chosen](const std::wstring& folder) { context_.copyTo(chosen, folder); });
        return;
    }
    case IDB_IGNORESEL:
    {
        if (list_ == nullptr || list_->SelCount() == 0)
            return;
        AskYesNo(IDS_ARCREALLYIGNORESEL, [this] {
            const std::vector<int> rows = list_->SelectedRows();
            for (auto it = rows.rbegin(); it != rows.rend(); ++it)
                if (static_cast<size_t>(*it) < files_.size())
                    files_.erase(files_.begin() + *it);
            Fill();
            if (files_.empty())
                End(IdCancel);
        });
        return;
    }
    default:
        QtDialogHost::Command(id);
    }
}
}
