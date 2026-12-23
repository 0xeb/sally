// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "../platform/QtNetworkServices.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{

// CSharesDialog (IDD_SHARES, "Shared Directories"): lists local shares (Name, Local Path, Comment),
// enables Focus (IDOK) and Stop Sharing (IDC_SHARES_STOP) on selection, and jumps the active panel
// to the selected share's local path on Focus.
class QtSharesDialog final : public QtDialogHost
{
public:
    QtSharesDialog(const CLanguageCatalog& catalog,
                   std::function<void(const std::wstring& localPath)> onFocus,
                   std::function<void(const std::wstring& title, const std::wstring& text)> showError,
                   std::function<std::wstring(std::uint32_t error)> errorText,
                   const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);

protected:
    void Command(std::uint32_t id) override;

private:
    void Refresh();
    void UpdateButtons();
    std::wstring Text(std::uint32_t id) const;

    const CLanguageCatalog& catalog_;
    std::vector<QtLocalShare> shares_;
    std::function<void(const std::wstring&)> onFocus_;
    std::function<void(const std::wstring&, const std::wstring&)> showError_;
    std::function<std::wstring(std::uint32_t)> errorText_;
};

} // namespace sally::qt
