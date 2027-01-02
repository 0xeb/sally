// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <functional>
#include <string>

namespace sally::qt
{
struct QtCompareArgsDialogContext
{
    std::function<void(const std::wstring& title, const std::wstring& text)> showError;
    std::function<void(bool files, const std::wstring& text, std::function<void(const std::wstring&)> chosen)> browse;
    std::function<void(const QPoint&, const std::wstring&)> showHint;
};

class QtCompareArgsDialog final : public QtDialogHost
{
public:
    QtCompareArgsDialog(const CLanguageCatalog& catalog, bool comparingFiles, const std::wstring& name1,
                        const std::wstring& name2, bool showNames, QtCompareArgsDialogContext context,
                        const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const std::wstring& Name1() const { return name1_; }
    const std::wstring& Name2() const { return name2_; }
    bool ShowNames() const { return showNames_; }

protected:
    void Command(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;

private:
    std::wstring String(std::uint32_t id) const;

    const CLanguageCatalog& catalog_;
    QtCompareArgsDialogContext context_;
    bool comparingFiles_;
    std::wstring name1_, name2_;
    bool showNames_;
};
}
