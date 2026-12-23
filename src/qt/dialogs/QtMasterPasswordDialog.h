// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/IRegistry.h"
#include "common/PasswordManagerState.h"

#include <functional>

namespace sally::qt
{
class QtMasterPasswordDialog final : public QtDialogHost
{
public:
    enum class Kind
    {
        Change,
        Remove,
        Enter,
    };
    static const SalLangDialog* Template(const CLanguageCatalog& catalog, Kind kind);

    QtMasterPasswordDialog(const CLanguageCatalog& catalog, Kind kind, passwords::PasswordManagerState& state,
                           const QtControlPainter& painter, QWidget* owner);

    void EditUpdated(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;
    std::function<RegistryResult(const std::string& password)> change;

private:
    std::wstring String(unsigned id) const;
    void EnableOk();
    void Error(unsigned text, std::uint32_t edit);

    const CLanguageCatalog& catalog_;
    Kind kind_;
    passwords::PasswordManagerState& state_;
    bool weakAccepted_ = false;
};
}
