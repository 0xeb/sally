// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtFileErrorDialog.h"

#include "QtDialogControls.h"
#include "lang/lang.rh"
#include "texts.rh2"

namespace sally::qt
{
namespace
{
constexpr std::uint32_t IdRetry = 4;
}

const SalLangDialog* QtFileErrorDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_CANNOTOPEN);
}

QtFileErrorDialog::QtFileErrorDialog(const CLanguageCatalog& catalog, const std::wstring& caption, const std::wstring& file,
                                     const std::wstring& error, wchar_t separator, const QtControlPainter& painter,
                                     QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner)
{
    // WM_INITDIALOG: the caption, the name (CStaticText STF_PATH_ELLIPSIS, SetTextToDblQuotesIfNeeded),
    // the error
    setWindowTitle(QString::fromStdWString(caption));
    SetPathText(IDS_FILENAME, file, separator);
    if (QtDialogControl* text = Control(IDS_ERROR))
        text->SetText(error);
}

QtFileErrorDialog::QtFileErrorDialog(Buttons buttons, const CLanguageCatalog& catalog, const std::wstring& caption,
                                     const std::wstring& file, const std::wstring& error, wchar_t separator,
                                     const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*catalog.FindDialog(buttons.templateId), painter, owner)
{
    setWindowTitle(QString::fromStdWString(caption));
    SetPathText(IDS_FILENAME, file, separator);
    if (QtDialogControl* text = Control(IDS_ERROR))
        text->SetText(error);
}

QtFileErrorDialog::QtFileErrorDialog(StreamsLost kind, const CLanguageCatalog& catalog, const std::wstring& file,
                                     const std::wstring& streams, wchar_t separator, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*catalog.FindDialog(IDD_CONFIRMADSLOSS), painter, owner)
{
    const auto string = [&catalog](std::uint32_t id) {
        const auto* text = catalog.FindStringPointer(id);
        return text != nullptr ? *text : std::wstring();
    };
    SetPathText(IDS_FILENAME, file, separator);
    if (QtDialogControl* list = Control(IDE_ALTSTREAMS))
        list->SetText(streams);
    if (kind.isFile)
        if (QtDialogControl* label = Control(IDT_FILEORDIR))
            label->SetText(string(IDS_FILETITLE));
    if (QtDialogControl* text = Control(IDS_ERROR))
        text->SetText(string(kind.isMove ? (kind.isFile ? IDS_CONFADSLOSS_WARNING_MOVE_FILE : IDS_CONFADSLOSS_WARNING_MOVE_DIR)
                                         : (kind.isFile ? IDS_CONFADSLOSS_WARNING_COPY_FILE : IDS_CONFADSLOSS_WARNING_COPY_DIR)));
}

const SalLangDialog* QtFileErrorDialog::MoveTemplate(const CLanguageCatalog& catalog, bool folder)
{
    return catalog.FindDialog(folder ? IDD_RENAMEDIR : IDD_CANNOTMOVE);
}

QtFileErrorDialog::QtFileErrorDialog(const CLanguageCatalog& catalog, bool folder, const std::wstring& source,
                                     const std::wstring& target, const std::wstring& error, wchar_t separator,
                                     const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*MoveTemplate(catalog, folder), painter, owner)
{
    // CCannotMoveDlg's WM_INITDIALOG: the names (CStaticText STF_PATH_ELLIPSIS), the error; the
    // caption the template's
    SetPathText(IDS_SOURCENAME, source, separator);
    SetPathText(IDS_TARGETNAME, target, separator);
    if (QtDialogControl* text = Control(IDS_ERROR))
        text->SetText(error);
}

QtFileErrorDialog::QtFileErrorDialog(SystemOrHidden, const CLanguageCatalog& catalog, const std::wstring& caption,
                                     const std::wstring& file, const std::wstring& question, wchar_t separator,
                                     const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*catalog.FindDialog(IDD_SYSTEMORHIDDEN), painter, owner)
{
    setWindowTitle(QString::fromStdWString(caption));
    SetPathText(IDS_FILENAME, file, separator);
    if (QtDialogControl* text = Control(IDS_ERROR))
        text->SetText(question);
}

QtFileErrorDialog::QtFileErrorDialog(Ignorable, const CLanguageCatalog& catalog, const std::wstring& caption,
                                     const std::wstring& file, const std::wstring& error, wchar_t separator,
                                     const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*catalog.FindDialog(IDD_CANNOTOPENADS), painter, owner)
{
    setWindowTitle(QString::fromStdWString(caption));
    SetPathText(IDS_FILENAME, file, separator);
    if (auto* ignore = dynamic_cast<QtDialogPushButton*>(Control(IDB_IGNORE)))
        ignore->SetSallyButton(QtDialogPushButton::SallyDropDown);
    if (QtDialogControl* text = Control(IDS_ERROR))
        text->SetText(error);
}

QtFileErrorDialog::QtFileErrorDialog(DirTime, const CLanguageCatalog& catalog, const std::wstring& folder, const std::wstring& error,
                                     wchar_t separator, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*catalog.FindDialog(IDD_CANNOTCOPYDIRTIME), painter, owner)
{
    // WM_INITDIALOG: the folder (STF_PATH_ELLIPSIS, quoted if needed), the error's text
    SetPathText(IDS_TARGETNAME, folder, separator);
    if (QtDialogControl* text = Control(IDS_ERROR))
        text->SetText(error);
}

QtFileErrorDialog::QtFileErrorDialog(LinkTarget, const CLanguageCatalog& catalog, const std::wstring& link, const std::wstring& details,
                                     wchar_t separator, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*catalog.FindDialog(IDD_CONFIRMLINKTGTCOPY), painter, owner)
{
    // WM_INITDIALOG: the link (CStaticText STF_PATH_ELLIPSIS, SetTextToDblQuotesIfNeeded), the details into
    // their read-only edit
    SetPathText(IDS_FILENAME, link, separator);
    if (QtDialogControl* text = Control(IDS_DETAILS))
        text->SetText(details);
}

void QtFileErrorDialog::Command(std::uint32_t id)
{
    // Retry, Yes, No, All, Skip, Skip All, Ignore and Ignore All end the dialog with their ids, Cancel
    // (Esc, the close box) with its own
    if (id == IdRetry || id == 6 || id == 7 || id == IDB_ALL || id == IDB_SKIP || id == IDB_SKIPALL || id == IDB_IGNORE || id == IDB_IGNOREALL)
        End(static_cast<int>(id));
    else
        QtDialogHost::Command(id);
}
}
