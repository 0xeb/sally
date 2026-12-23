// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtSelectMaskContext
{
    std::vector<std::wstring>* history = nullptr;
    std::function<bool(const std::wstring&, const std::wstring&)> equalNoCase;
    std::function<void(const QPoint&, const std::wstring&)> showHint;
    std::function<void(const std::wstring&, const std::wstring&)> showError;
};

class QtSelectMaskDialog final : public QtDialogHost
{
public:
    QtSelectMaskDialog(const CLanguageCatalog& catalog, bool select, std::wstring& mask, QtSelectMaskContext context,
                       const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog, bool select);

protected:
    bool Validate() override;
    void TransferFromControls() override;

private:
    const CLanguageCatalog& catalog_;
    std::wstring& mask_;
    QtSelectMaskContext context_;
};
}
