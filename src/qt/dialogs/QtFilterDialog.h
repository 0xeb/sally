// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtFilterDialogContext
{
    std::vector<std::wstring>* history = nullptr;
    std::function<bool(const std::wstring&, const std::wstring&)> equalNoCase;
    std::function<void(const QPoint&, const std::wstring&)> showHint;
    std::function<void(const std::wstring&, const std::wstring&)> showError;
};

class QtFilterDialog final : public QtDialogHost
{
public:
    QtFilterDialog(const CLanguageCatalog& catalog, bool useFilter, const std::wstring& masks,
                   QtFilterDialogContext context, const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    bool UseFilter() const { return use_; }
    const std::wstring& Masks() const { return masks_; }

protected:
    void Clicked(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;

private:
    bool Using() const;

    const CLanguageCatalog& catalog_;
    QtFilterDialogContext context_;
    bool use_;
    std::wstring masks_;
};
}
