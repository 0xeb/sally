// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

// The internal viewer's dialogs: Find (CFindSetDialog, IDD_FINDSET) and Go To Offset (CViewerGoToOffsetDialog,
// IDD_VIEWERGOTOOFFSET), built from the catalog's templates.

#include "dialogs/QtDialogHost.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtMenuPopupRow;

// CFindSetDialog's data: the text and the options (Forward, WholeWords, CaseSensitive, HexMode, Regular)
struct QtViewerFindOptions
{
    std::wstring text;
    bool forward = true;
    bool wholeWords = false;
    bool caseSensitive = false;
    bool hex = false;
    bool regular = false;
};

constexpr size_t ViewerHistorySize = 30; // VIEWER_HISTORY_SIZE

// IDD_FINDSET: the text over the find history (shared by every viewer), HEX-mode, the direction, Whole words, Case
// sensitive, Regular expression. The text starts as the last one, or as the viewer's selection ('seed': its first
// bytes, written as hex pairs in HEX-mode, else 'seedText' - decoded text's characters - or the bytes as code-page
// text). The arrow button's menu (TrackExecuteMenu, RegularExpressionItems) puts an expression's piece in place of
// the text's selection and turns Regular expression on. Regular expression turns HEX-mode off and
// disables it; HEX-mode turns Case sensitive on; in HEX-mode the typed text is spaced as pairs and OK refuses one
// that is not a hex pattern. OK keeps everything and puts the text at the front of the history; Cancel nothing.
class QtViewerFindDialog final : public QtDialogHost
{
public:
    using OpenMenu = std::function<void(const std::vector<QtMenuPopupRow>& rows, const QRect& button,
                                        std::function<void(unsigned)> chosen)>;
    QtViewerFindDialog(const CLanguageCatalog& catalog, const QtViewerFindOptions& options,
                       std::vector<std::wstring>& history, const std::vector<std::uint8_t>& seed,
                       const std::wstring& seedText, const QtControlPainter& painter, QWidget* owner);
    void SetOpenMenu(OpenMenu open) { openMenu_ = std::move(open); }

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const QtViewerFindOptions& Options() const { return options_; }

protected:
    void Clicked(std::uint32_t id) override;
    void Command(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;

private:
    bool Checked(std::uint32_t id) const;
    void SetChecked(std::uint32_t id, bool checked);
    void HexValidation(); // DoHexValidation: CBN_EDITUPDATE in HEX-mode
    void ExpressionsMenu(); // IDC_REGEXP_BROWSE

    const CLanguageCatalog& catalog_;
    QtViewerFindOptions options_;
    std::vector<std::wstring>& history_;
    OpenMenu openMenu_;
};

// IDD_VIEWERGOTOOFFSET: the offset (the top line's) in hex or decimal by the HEX box, which converts the number
// in place; OK refuses a text that is not a number ("Invalid number.")
class QtViewerGoToDialog final : public QtDialogHost
{
public:
    QtViewerGoToDialog(const CLanguageCatalog& catalog, std::int64_t offset, bool hex, const QtControlPainter& painter,
                       QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    std::int64_t Offset() const { return offset_; }
    bool Hex() const { return hex_; } // Configuration.GoToOffsetIsHex

protected:
    void Clicked(std::uint32_t id) override;
    bool Validate() override;

private:
    bool HexChecked() const;

    const CLanguageCatalog& catalog_;
    std::int64_t offset_;
    bool hex_;
};
} // namespace sally::qt
