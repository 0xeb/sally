// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtLanguageSelectorDialog.h"
#include "QtDialogControls.h"
#include "web_link_url.h"

#include "lang/lang.rh"

#include <QDesktopServices>
#include <QUrl>

namespace sally::qt
{
const SalLangDialog* QtLanguageSelectorDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_LANGUAGESELECTOR);
}

QtLanguageSelectorDialog::QtLanguageSelectorDialog(const CLanguageCatalog& catalog, const std::wstring& persistedName,
                                                   const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), items_(QtBuiltinLanguages()), persistedName_(persistedName)
{
    setObjectName(QStringLiteral("languageSelector"));
    std::wstring column;
    for (size_t i = 0; i < ControlCount(); i++)
        if (ControlAtIndex(i)->Id() == IDC_LANGUAGE_DESCR)
        {
            column = ControlAtIndex(i)->Text();
            RemoveControls(i, 1);
            break;
        }
    list_ = ReplaceControl<QtDialogListView>(IDC_LANGUAGE_LIST);
    if (list_ == nullptr)
        return;
    list_->SetFullRowSelect(true);
    list_->InsertColumn(column, false);
    list_->SetDisplayInfo(
        [this](int item, int) {
            return item >= 0 && static_cast<size_t>(item) < items_.size() ? items_[static_cast<size_t>(item)].displayName
                                                                           : std::wstring();
        },
        nullptr);
    list_->SetItemCount(static_cast<int>(items_.size()));
    int preferred = 0, english = 0;
    bool found = false;
    for (size_t i = 0; i < items_.size(); i++)
    {
        if (!found && SalSameLanguage(items_[i].persistedName, persistedName_))
        {
            preferred = static_cast<int>(i);
            found = true;
        }
        if (SalSameLanguage(items_[i].persistedName, L"english.slg"))
            english = static_cast<int>(i);
    }
    if (!found)
        preferred = english;
    if (!items_.empty())
        list_->SetItemState(preferred, true, true);
    list_->SetOnChanged([this] { FillControls(); });
    list_->SetOnDoubleClick([this](int item) {
        if (item >= 0 && list_->Selected(item))
            Command(DialogIdOk);
    });
    FillControls();
    list_->SetColumnWidth(0, -2);
}

void QtLanguageSelectorDialog::FillControls()
{
    const int index = list_ != nullptr ? list_->FocusedItem() : -1;
    if (index < 0 || static_cast<size_t>(index) >= items_.size())
        return;
    const QtLanguageInfo& item = items_[static_cast<size_t>(index)];
    if (QtDialogControl* author = Control(IDC_LANGUAGE_AUTHOR))
        author->SetText(item.author);
    if (QtDialogControl* comment = Control(IDC_LANGUAGE_COMMENT))
        comment->SetText(item.comment);
    if (auto* web = dynamic_cast<QtDialogLink*>(Control(IDC_LANGUAGE_WEB)))
    {
        web->SetText(item.web);
        const std::wstring url = MakeOpenableWebUrl(item.web.c_str());
        web->SetAction([url] {
            if (!url.empty())
                QDesktopServices::openUrl(QUrl(QString::fromStdWString(url)));
        },
                       false);
    }
    Repaint();
}

void QtLanguageSelectorDialog::TransferFromControls()
{
    const int index = list_ != nullptr ? list_->FocusedItem() : -1;
    if (index >= 0 && static_cast<size_t>(index) < items_.size())
        persistedName_ = items_[static_cast<size_t>(index)].persistedName;
}
}
