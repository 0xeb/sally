// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "../platform/QtNetworkServices.h"

#include <string>
#include <vector>

namespace sally::qt
{
#if !defined(_WIN32)
class QtNetworkPasswordDialog final : public QtDialogHost
{
public:
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    QtNetworkPasswordDialog(const CLanguageCatalog& catalog, const std::wstring& share, const QtShareLogon& suggested,
                            const QtControlPainter& painter, QWidget* owner);
    void TransferFromControls() override;
    const QtShareLogon& Logon() const { return logon_; }

private:
    QtShareLogon logon_;
};

class QtSelectShareDialog final : public QtDialogHost
{
public:
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    QtSelectShareDialog(const CLanguageCatalog& catalog, const std::wstring& server, std::vector<std::wstring> shares,
                        const QtControlPainter& painter, QWidget* owner);
    void TransferFromControls() override;
    const std::wstring& Share() const { return share_; }

private:
    int Focused() const;
    std::vector<std::wstring> shares_;
    std::wstring share_;
};
#endif
}
