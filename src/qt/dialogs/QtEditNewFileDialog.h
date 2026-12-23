// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "QtDialogHost.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
struct QtMenuPopupRow;

class QtEditNewFileDialog final : public QtDialogHost
{
public:
    using OpenMenu = std::function<void(const std::vector<QtMenuPopupRow>& rows, const QRect& button, std::function<void(unsigned)> chosen)>;
    using DefaultChosen = std::function<std::uint32_t(unsigned command, const std::wstring& text)>;

    QtEditNewFileDialog(const CLanguageCatalog& catalog, const std::wstring& offered, int selectionEnd,
                        std::vector<std::wstring>& history, OpenMenu openMenu, DefaultChosen defaultChosen,
                        const QtControlPainter& painter, QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    SalAccessibleNode AccessibleSelf() const override;
    const std::wstring& Value() const { return value_; }

protected:
    void Command(std::uint32_t id) override;
    void TransferFromControls() override;

private:
    const CLanguageCatalog& catalog_;
    std::wstring value_;
    std::vector<std::wstring>& history_;
    OpenMenu openMenu_;
    DefaultChosen defaultChosen_;
};
}
