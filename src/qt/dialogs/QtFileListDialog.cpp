// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtFileListDialog.h"
#include "QtDialogControls.h"
#include "../mainwindow/QtMenuPopup.h"

#include "common/HistoryList.h"
#include "common/UserMenuExpansion.h" // ErrorTextId
#include "common/text/CaseFolding.h"
#include "lang/lang.rh"
#include "texts.rh2"

#include <QPointer>

namespace sally::qt
{
namespace
{
constexpr std::uint32_t IdOk = 1, IdHelp = 9;

std::wstring FormatOne(const std::wstring& format, const std::wstring& value)
{
    std::wstring out = format;
    if (const size_t at = out.find(L"%s"); at != std::wstring::npos)
        out.replace(at, 2, value);
    return out;
}

// MakeFileListItems: the variables (their names, the menu's texts), the separators, $[] with the caret inside
struct Variable
{
    const wchar_t* text;
    std::uint32_t name; // 0: a separator
    int back;
};
constexpr Variable Variables[] = {
    {L"$(FileName)", IDS_FILEDATA_FILENAME, 0},       {L"$(FileNamePart)", IDS_FILEDATA_FILENAMEPART, 0},
    {L"$(FileExtension)", IDS_FILEDATA_FILEEXTENSION, 0}, {L"$(FileSize)", IDS_FILEDATA_FILESIZE, 0},
    {L"$(FileDate)", IDS_FILEDATA_FILEDATE, 0},       {L"$(FileTime)", IDS_FILEDATA_FILETIME, 0},
    {L"$(FileAttributes)", IDS_FILEDATA_FILEATTR, 0}, {L"$(FileDOSName)", IDS_FILEDATA_FILEDOSNAME, 0},
    {nullptr, 0, 0},
    {L"$(Drive)", IDS_EXECUTE_DRIVE, 0},              {L"$(Path)", IDS_EXECUTE_PATH, 0},
    {L"$(DOSPath)", IDS_EXECUTE_DOSPATH, 0},
    {nullptr, 0, 0},
    {L"$(LF)", IDS_FILEDATA_LF, 0},                   {L"$(CR)", IDS_FILEDATA_CR, 0},
    {L"$(CRLF)", IDS_FILEDATA_CRLF, 0},               {L"$(TAB)", IDS_FILEDATA_TAB, 0},
    {nullptr, 0, 0},
    {L"$[]", IDS_EXECUTE_ENV, 1},
};
}

const SalLangDialog* QtFileListDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_FILELIST);
}

QtFileListDialog::QtFileListDialog(const CLanguageCatalog& catalog, const PaneFileListKept& kept, QtFileListContext context,
                                   const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), kept_(kept), context_(std::move(context))
{
    // Transfer, ttDataToWindow: the destination, the file name, Append, the history and its first Line
    const std::uint32_t radios[] = {IDC_FL_CLIPBOARD, IDC_FL_VIEWER, IDC_FL_FILE};
    if (kept_.destination >= 0 && kept_.destination < 3)
        if (auto* radio = dynamic_cast<QtDialogCheck*>(Control(radios[kept_.destination])))
            CheckRadio(radio);
    if (QtDialogControl* name = Control(IDC_FL_FILENAME))
        name->SetText(kept_.fileName);
    if (auto* append = dynamic_cast<QtDialogCheck*>(Control(IDC_FL_APPEND)))
        append->SetChecked(kept_.append);
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDC_FL_LINE)))
    {
        std::vector<std::wstring> rows;
        for (const std::wstring& line : kept_.history)
            if (!line.empty())
                rows.push_back(line);
        combo->SetItems(rows);
        combo->SetText(kept_.history.empty() ? std::wstring() : kept_.history.front());
    }
    // WM_INITDIALOG: the line hints link, the variables' arrow button
    if (auto* link = dynamic_cast<QtDialogLink*>(Control(IDC_FL_LINE_HINT)))
    {
        const std::wstring hint = String(IDS_FILELISTLINE_HINT);
        auto show = context_.showHint;
        link->SetHint([show, hint](const QPoint& at) {
            if (show)
                show(at, hint);
        }, hint);
    }
    if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(IDC_FL_LINEBROWSE)))
        browse->SetSallyButton(QtDialogPushButton::SallyRightArrow); // ChangeToArrowButton
    EnableControls();
}

std::wstring QtFileListDialog::String(std::uint32_t id) const
{
    std::wstring s;
    catalog_.FindString(id, s);
    return s;
}

bool QtFileListDialog::Checked(std::uint32_t id) const
{
    const auto* check = dynamic_cast<const QtDialogCheck*>(Control(id));
    return check != nullptr && check->Checked();
}

void QtFileListDialog::EnableControls()
{
    const bool file = Checked(IDC_FL_FILE);
    for (std::uint32_t id : {IDC_FL_FILENAME, IDC_FL_FNBROWSE, IDC_FL_APPEND})
        if (QtDialogControl* c = Control(id))
            c->SetEnabled(file);
}

void QtFileListDialog::Clicked(std::uint32_t id)
{
    (void)id;
    EnableControls(); // BN_CLICKED
    Repaint();
}

void QtFileListDialog::VariablesMenu()
{
    // TrackExecuteMenu(MakeFileListItems): the variable replaces the Line's selection, $[] with the caret
    // between its brackets; the focus back to the Line
    const QtDialogControl* button = Control(IDC_FL_LINEBROWSE);
    if (!context_.openMenu || button == nullptr)
        return;
    std::vector<QtMenuPopupRow> rows;
    for (size_t i = 0; i < std::size(Variables); i++)
    {
        QtMenuPopupRow row;
        row.separator = Variables[i].name == 0;
        row.id = row.separator ? 0 : static_cast<unsigned>(i + 1);
        if (!row.separator)
            row.text = String(Variables[i].name);
        rows.push_back(row);
    }
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtFileListDialog> self(this);
    context_.openMenu(rows, global, [self](unsigned chosen) {
        if (self == nullptr || chosen == 0 || chosen > std::size(Variables) || Variables[chosen - 1].text == nullptr)
            return;
        if (auto* combo = dynamic_cast<QtDialogCombo*>(self->Control(IDC_FL_LINE)))
        {
            combo->ReplaceSelection(Variables[chosen - 1].text, Variables[chosen - 1].back);
            const int caret = combo->SelectionEnd();
            self->SetFocusToId(IDC_FL_LINE);
            combo->SetEditSelection(caret, caret);
        }
        self->Repaint();
    });
}

void QtFileListDialog::Command(std::uint32_t id)
{
    if (id == IDC_FL_LINEBROWSE)
    {
        VariablesMenu();
        return;
    }
    if (id == IDC_FL_FNBROWSE)
    {
        // BrowseFileName from the name made full against the panel (as it is when it cannot be)
        QtDialogControl* edit = Control(IDC_FL_FILENAME);
        if (edit == nullptr || !context_.browse)
            return;
        std::wstring name = edit->Text();
        std::uint32_t error = 0;
        if (!context_.fullName || !context_.fullName(name, error))
            name = edit->Text();
        QPointer<QtFileListDialog> self(this);
        context_.browse(name, [self](const std::wstring& chosen) {
            if (self == nullptr || chosen.empty())
                return;
            if (QtDialogControl* e = self->Control(IDC_FL_FILENAME))
                e->SetText(chosen);
            self->Repaint();
        });
        return;
    }
    if (id == IdHelp)
        return; // no help in the Qt build yet
    QtDialogHost::Command(id);
}

bool QtFileListDialog::Validate()
{
    // the Line: ValidateMakeFileList (the error under "Error", the faulty part selected)
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDC_FL_LINE)))
    {
        sally::unicode::WideVarError error;
        if (!PaneFileListValidate(combo->Text(), error))
        {
            std::wstring text = String(sally::usermenu::ErrorTextId(error.Kind));
            if (error.Kind == sally::unicode::WideVarErrorKind::VariableNotFound)
                text = FormatOne(text, error.Argument);
            if (context_.showError)
                context_.showError(String(IDS_ERRORTITLE), text);
            SetFocusToId(IDC_FL_LINE);
            combo->SetEditSelection(error.Position1, error.Position2);
            return false;
        }
    }
    if (!Checked(IDC_FL_FILE))
        return true;
    QtDialogControl* edit = Control(IDC_FL_FILENAME);
    if (edit == nullptr)
        return true;
    auto refuse = [this](const std::wstring& text) {
        if (context_.showError)
            context_.showError(String(IDS_ERRORTITLE), text);
        SetFocusToId(IDC_FL_FILENAME);
        return false;
    };
    std::wstring name = edit->Text();
    std::uint32_t errorText = 0;
    if (context_.fullName && !context_.fullName(name, errorText))
        return refuse(String(errorText));
    if (name.find_first_not_of(L' ') == std::wstring::npos) // ValidatePathIsNotEmpty
        return refuse(String(IDS_INCOMLETEFILENAME));
    const DWORD attributes = context_.attributes ? context_.attributes(name) : INVALID_FILE_ATTRIBUTES;
    if (attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY))
        return refuse(String(IDS_NAMEALREADYUSEDFORDIR));
    if (!Checked(IDC_FL_APPEND) && attributes != INVALID_FILE_ATTRIBUTES && !replaceAsked_ && context_.askYesNo)
    {
        // "File ... already exists. Do you want to replace it?": Yes goes on (OK again), No back to the name
        QPointer<QtFileListDialog> self(this);
        context_.askYesNo(String(IDS_QUESTION), FormatOne(String(IDS_FILEALREADYEXIST), name), [self](bool yes) {
            if (self == nullptr)
                return;
            if (!yes)
            {
                self->SetFocusToId(IDC_FL_FILENAME);
                self->Repaint();
                return;
            }
            self->replaceAsked_ = true;
            self->Command(IdOk);
            self->replaceAsked_ = false;
        });
        return false;
    }
    return true;
}

void QtFileListDialog::TransferFromControls()
{
    // Transfer, ttDataFromWindow: the destination, the name, Append, the Line to the history's front
    kept_.destination = Checked(IDC_FL_VIEWER) ? 1 : Checked(IDC_FL_FILE) ? 2 : 0;
    if (const QtDialogControl* name = Control(IDC_FL_FILENAME))
        kept_.fileName = name->Text();
    kept_.append = Checked(IDC_FL_APPEND);
    if (const QtDialogControl* combo = Control(IDC_FL_LINE))
    {
        // AddValueToStdHistoryValues (without case): moved or added to the front, at most 15
        HistoryAddToFront(kept_.history, PaneFileListHistorySize, combo->Text(), [](const std::wstring& a, const std::wstring& b) {
            return sally::text::CompareFolded(a, b) == 0;
        });
    }
}
}
