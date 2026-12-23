// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "QtDialogHost.h"

#include <string>
#include <vector>

namespace sally::qt
{
class QtCreateDirectoryDialog final : public QtDialogHost
{
public:
    QtCreateDirectoryDialog(const CLanguageCatalog& catalog, const std::wstring& typed, std::vector<std::wstring>& history,
                            const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    SalAccessibleNode AccessibleSelf() const override;
    const std::wstring& Value() const { return value_; }

protected:
    void TransferFromControls() override;

private:
    std::wstring value_;
    std::vector<std::wstring>& history_;
};
}
