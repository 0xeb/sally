// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "QtDialogHost.h"

namespace sally::qt
{
class QtQuickRenameDialog final : public QtDialogHost
{
public:
    QtQuickRenameDialog(const CLanguageCatalog& catalog, const std::wstring& sourceName, bool directory,
                        const std::wstring& typed, std::vector<std::wstring>& history,
                        const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    void SelectName(bool directory, bool selectAll);
    SalAccessibleNode AccessibleSelf() const override;
    const std::wstring& Value() const { return value_; }
protected:
    void TransferFromControls() override;
private:
    std::wstring value_;
    std::vector<std::wstring>& history_;
};
}
