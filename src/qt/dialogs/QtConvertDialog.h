// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/ViewerCodeTables.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtMenuPopupRow;

struct QtConvertContext
{
    std::function<void(const std::wstring& title, const std::wstring& text)> showError;
    std::function<void(const QPoint& screenAt, const std::wstring& text)> showHint;
    std::function<void(const std::vector<QtMenuPopupRow>& rows, const QRect& button, std::function<void(unsigned)> chosen)> openMenu;
};

class QtConvertDialog final : public QtDialogHost
{
public:
    QtConvertDialog(const CLanguageCatalog& catalog, const sally::viewer::CodeTableSet& tables, std::vector<std::wstring> history,
                    bool selectionContainsDirectory, QtConvertContext context, const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);

    const std::wstring& Mask() const { return mask_; }
    int CodeType() const { return codeType_; }
    int EolType() const { return eolType_; }
    bool SubDirs() const { return subDirs_; }
    const std::vector<std::wstring>& History() const { return history_; }

protected:
    void Command(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;

private:
    std::wstring String(std::uint32_t id) const;
    void UpdateCodingText();
    void CodingMenu();

    const CLanguageCatalog& catalog_;
    const sally::viewer::CodeTableSet& tables_;
    std::vector<std::wstring> history_;
    QtConvertContext context_;
    std::wstring mask_ = L"*.*";
    int codeType_ = 0;
    int eolType_ = 0;
    bool subDirs_ = false;
};
}
