// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtViewerDialogs.h"

#include "common/ViewerSelection.h"
#include "common/text/LegacySearchTextEncoding.h"
#include "common/unicode/HexPattern.h"
#include "dialogs/QtDialogControls.h"
#include "dialogs/QtMessageBox.h"
#include "dialogs/QtRegularExpressionItems.h"
#include "lang/lang.rh"
#include "resource.rh2"
#include "texts.rh2"

#include "mainwindow/QtMainFrameSpec.h" // QtMenuPopupRow

#include <QPointer>

#include <algorithm>
#include <iterator>
#include <limits>

namespace sally::qt
{
namespace
{
std::wstring String(const CLanguageCatalog& catalog, std::uint32_t id)
{
    const std::wstring* s = catalog.FindStringPointer(id);
    return s != nullptr ? *s : std::wstring();
}

bool ReadViewerOffset(const std::wstring& text, bool hex, std::uint64_t& value)
{
    return sally::viewer::ParseOffsetText(text, hex, value) &&
           value <= static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)());
}

// HistoryComboBox's check in HEX-mode: hex digits, spaces and quoted text; the first character that is not, or
// an unclosed quote's; npos when the text is good
size_t HexPatternError(const std::wstring& text)
{
    size_t pos = 0, lastQuotes = std::wstring::npos;
    bool openedQuotes = false;
    while (pos < text.size() && (openedQuotes || text[pos] == L' ' || (text[pos] >= L'0' && text[pos] <= L'9') ||
                                 (text[pos] >= L'a' && text[pos] <= L'f') || (text[pos] >= L'A' && text[pos] <= L'F') ||
                                 text[pos] == L'"'))
    {
        if (text[pos] == L'"')
        {
            openedQuotes = !openedQuotes;
            lastQuotes = pos;
        }
        pos++;
    }
    if (openedQuotes)
        pos = lastQuotes;
    return pos < text.size() ? pos : std::wstring::npos;
}
} // namespace

const SalLangDialog* QtViewerFindDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_FINDSET);
}

QtViewerFindDialog::QtViewerFindDialog(const CLanguageCatalog& catalog, const QtViewerFindOptions& options,
                                       std::vector<std::wstring>& history, const std::vector<std::uint8_t>& seed,
                                       const std::wstring& seedText, const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), options_(options), history_(history)
{
    // Transfer (ttDataToWindow): the boxes, the text (the history in the list), then the selection's seed: hex
    // pairs in HEX-mode, else the bytes as code-page text; the direction and the options. WM_INITDIALOG: HEX-mode
    // disabled (and unchecked) with Regular expression; the expressions' button an arrow
    SetChecked(IDC_FINDHEX, options_.hex);
    SetChecked(IDC_VIEWREGEXP, options_.regular);
    if (auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDC_FINDTEXT)))
    {
        combo->SetItems(history_);
        std::wstring text = options_.text;
        if (!seed.empty())
        {
            std::wstring seeded;
            if (options_.hex)
            {
                if (Sally::Unicode::FormatHexPattern(seed.data(), seed.size(), seeded))
                    text = seeded;
            }
            else if (!seedText.empty())
                text = seedText; // GetFindTextW: decoded text's characters
            else if (sally::legacy_search::DecodeAcp(reinterpret_cast<const char*>(seed.data()), seed.size(), seeded) &&
                     !seeded.empty())
                text = seeded;
        }
        combo->SetText(text);
        combo->SetEditSelection(0, -1); // the dialog manager's focus selects an edit's text (DLGC_HASSETSEL)
        combo->SetChanged([this] { HexValidation(); });
    }
    if (auto* radio = dynamic_cast<QtDialogCheck*>(Control(options_.forward ? IDC_SFORWARD : IDC_SBACKWARD)))
        CheckRadio(radio);
    SetChecked(IDC_WHOLEWORDS, options_.wholeWords);
    SetChecked(IDC_CASESENSITIVE, options_.caseSensitive);
    if (QtDialogControl* hex = Control(IDC_FINDHEX))
        hex->SetEnabled(!options_.regular);
    if (options_.regular)
        SetChecked(IDC_FINDHEX, false);
    if (auto* browse = dynamic_cast<QtDialogPushButton*>(Control(IDC_REGEXP_BROWSE)))
        browse->SetSallyButton(QtDialogPushButton::SallyRightArrow); // ChangeToArrowButton
}

bool QtViewerFindDialog::Checked(std::uint32_t id) const
{
    const auto* check = dynamic_cast<const QtDialogCheck*>(Control(id));
    return check != nullptr && check->Checked();
}

void QtViewerFindDialog::SetChecked(std::uint32_t id, bool checked)
{
    if (auto* check = dynamic_cast<QtDialogCheck*>(Control(id)))
        check->SetChecked(checked);
}

void QtViewerFindDialog::Clicked(std::uint32_t id)
{
    if (id == IDC_VIEWREGEXP) // Regular expression: HEX-mode disabled and unchecked
    {
        const bool regular = Checked(IDC_VIEWREGEXP);
        if (QtDialogControl* hex = Control(IDC_FINDHEX))
            hex->SetEnabled(!regular);
        if (regular)
            SetChecked(IDC_FINDHEX, false);
        Repaint();
    }
    else if (id == IDC_FINDHEX && Checked(IDC_FINDHEX)) // HEX-mode: Case sensitive on
    {
        SetChecked(IDC_CASESENSITIVE, true);
        Repaint();
    }
}

void QtViewerFindDialog::Command(std::uint32_t id)
{
    if (id == IDC_REGEXP_BROWSE)
    {
        ExpressionsMenu();
        return;
    }
    QtDialogHost::Command(id);
}

void QtViewerFindDialog::ExpressionsMenu()
{
    // TrackExecuteMenu(RegularExpressionItems) at the button's right top: the piece replaces the combo's selection
    // (ReplaceText), EIF_CURSOR_1/2 the caret one or two characters back, the focus to the text; any piece but
    // Help turns Regular expression on (BN_CLICKED: HEX-mode off and disabled)
    const QtDialogControl* button = Control(IDC_REGEXP_BROWSE);
    if (!openMenu_ || button == nullptr)
        return;
    std::vector<QtMenuPopupRow> rows;
    for (size_t i = 0; i < std::size(RegularExpressionItems); i++)
    {
        QtMenuPopupRow row;
        row.id = RegularExpressionRowId(i);
        row.separator = row.id == 0;
        if (!row.separator)
            row.text = String(catalog_, RegularExpressionItems[i].name);
        rows.push_back(row);
    }
    const QRect global(mapToGlobal(button->Rect().topLeft()), button->Rect().size());
    QPointer<QtViewerFindDialog> self(this);
    openMenu_(rows, global, [self](unsigned chosen) {
        const QtRegularExpressionItem* item = RegularExpressionItemOf(chosen);
        if (self == nullptr || item == nullptr)
            return;
        const QtRegularExpressionItem& piece = *item;
        if (piece.text == nullptr)
        {
            if (piece.name == IDS_REGEXP_HELP)
                RequestHelp(IDH_REGEXP);
            return;
        }
        if (auto* combo = dynamic_cast<QtDialogCombo*>(self->Control(IDC_FINDTEXT)))
        {
            // the caret as it is after the piece, kept when the focus (which selects the text) comes back
            combo->ReplaceSelection(piece.text, piece.back);
            const int caret = combo->SelectionEnd();
            self->SetFocusToId(IDC_FINDTEXT);
            combo->SetEditSelection(caret, caret);
        }
        if (!self->Checked(IDC_VIEWREGEXP))
        {
            self->SetChecked(IDC_VIEWREGEXP, true);
            self->Clicked(IDC_VIEWREGEXP);
        }
        self->Repaint();
    });
}

void QtViewerFindDialog::HexValidation()
{
    // CBN_EDITUPDATE with HEX-mode (and no expression): DoHexValidation spaces the text as pairs, the
    // selection kept with it
    if (Checked(IDC_VIEWREGEXP) || !Checked(IDC_FINDHEX))
        return;
    auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDC_FINDTEXT));
    if (combo == nullptr)
        return;
    std::wstring text = combo->Text();
    int start = combo->SelectionStart(), end = combo->SelectionEnd();
    const std::wstring before = text;
    Sally::Unicode::NormalizeHexPatternInput(text, start, end);
    if (text == before)
        return;
    combo->SetText(text);
    combo->SetEditSelection(start, end);
    Repaint();
}

bool QtViewerFindDialog::Validate()
{
    // HistoryComboBox in HEX-mode: a text that is not a hex pattern refused, its bad character selected
    if (Checked(IDC_VIEWREGEXP) || !Checked(IDC_FINDHEX))
        return true;
    auto* combo = dynamic_cast<QtDialogCombo*>(Control(IDC_FINDTEXT));
    if (combo == nullptr)
        return true;
    const size_t bad = HexPatternError(combo->Text());
    if (bad == std::wstring::npos)
        return true;
    QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), String(catalog_, IDS_STRINGISNOTHEX), QtSystemIcon::Exclamation,
                        Painter(), this);
    SetFocusToId(IDC_FINDTEXT);
    combo->SetEditSelection(static_cast<int>(bad), static_cast<int>(bad) + 1);
    return false;
}

void QtViewerFindDialog::TransferFromControls()
{
    // Transfer (ttDataFromWindow): the options; a text not empty to the front of the history (moved there when
    // it is in it already, the last one dropped when it is full)
    options_.hex = Checked(IDC_FINDHEX);
    options_.regular = Checked(IDC_VIEWREGEXP);
    if (const auto* combo = dynamic_cast<const QtDialogCombo*>(Control(IDC_FINDTEXT)))
        options_.text = combo->Text();
    if (!options_.text.empty())
    {
        const auto it = std::find(history_.begin(), history_.end(), options_.text);
        if (it != history_.end())
            history_.erase(it);
        history_.insert(history_.begin(), options_.text);
        if (history_.size() > ViewerHistorySize)
            history_.resize(ViewerHistorySize);
    }
    options_.forward = Checked(IDC_SFORWARD);
    options_.wholeWords = Checked(IDC_WHOLEWORDS);
    options_.caseSensitive = Checked(IDC_CASESENSITIVE);
}

const SalLangDialog* QtViewerGoToDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_VIEWERGOTOOFFSET);
}

QtViewerGoToDialog::QtViewerGoToDialog(const CLanguageCatalog& catalog, std::int64_t offset, bool hex,
                                       const QtControlPainter& painter, QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), catalog_(catalog), offset_(offset), hex_(hex)
{
    // Transfer (ttDataToWindow): the HEX box, the offset in its base, all of it selected
    if (auto* check = dynamic_cast<QtDialogCheck*>(Control(IDC_VGTO_HEX)))
        check->SetChecked(hex_);
    if (auto* edit = dynamic_cast<QtDialogEdit*>(Control(IDE_VGTO_OFFSET)))
    {
        edit->SetLimit(25);
        edit->SetText(sally::viewer::FormatOffsetText(static_cast<std::uint64_t>(offset_), hex_));
        edit->SetEditSelection(0, -1);
    }
}

bool QtViewerGoToDialog::HexChecked() const
{
    const auto* check = dynamic_cast<const QtDialogCheck*>(Control(IDC_VGTO_HEX));
    return check != nullptr && check->Checked();
}

void QtViewerGoToDialog::Clicked(std::uint32_t id)
{
    // the HEX box: the number read in the other base (quietly; nothing when it is no number) and written in this
    if (id != IDC_VGTO_HEX)
        return;
    auto* edit = dynamic_cast<QtDialogEdit*>(Control(IDE_VGTO_OFFSET));
    if (edit == nullptr)
        return;
    const bool h = HexChecked();
    std::uint64_t value = 0;
    if (ReadViewerOffset(edit->Text(), !h, value))
        edit->SetText(sally::viewer::FormatOffsetText(value, h));
    Repaint();
}

bool QtViewerGoToDialog::Validate()
{
    // Validate: EditLine's number check ("Invalid number.", the edit focused, its text selected)
    auto* edit = dynamic_cast<QtDialogEdit*>(Control(IDE_VGTO_OFFSET));
    std::uint64_t value = 0;
    if (edit && ReadViewerOffset(edit->Text(), HexChecked(), value))
    {
        offset_ = static_cast<std::int64_t>(value);
        hex_ = HexChecked();
        return true;
    }
    QtMessageBox::Start(String(catalog_, IDS_ERRORTITLE), String(catalog_, IDS_INVALIDNUMBER), QtSystemIcon::Exclamation, Painter(), this);
    SetFocusToId(IDE_VGTO_OFFSET);
    if (edit)
        edit->SetEditSelection(0, -1);
    return false;
}
} // namespace sally::qt
