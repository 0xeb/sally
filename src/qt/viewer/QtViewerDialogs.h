// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "dialogs/QtDialogHost.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtMenuPopupRow;

struct QtViewerFindOptions
{
    std::wstring text;
    bool forward = true;
    bool wholeWords = false;
    bool caseSensitive = false;
    bool hex = false;
    bool regular = false;
};

constexpr size_t ViewerHistorySize = 30;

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
    void HexValidation();
    void ExpressionsMenu();

    const CLanguageCatalog& catalog_;
    QtViewerFindOptions options_;
    std::vector<std::wstring>& history_;
    OpenMenu openMenu_;
};

class QtViewerGoToDialog final : public QtDialogHost
{
public:
    QtViewerGoToDialog(const CLanguageCatalog& catalog, std::int64_t offset, bool hex, const QtControlPainter& painter,
                       QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    std::int64_t Offset() const { return offset_; }
    bool Hex() const { return hex_; }

protected:
    void Clicked(std::uint32_t id) override;
    bool Validate() override;

private:
    bool HexChecked() const;

    const CLanguageCatalog& catalog_;
    std::int64_t offset_;
    bool hex_;
};
}
