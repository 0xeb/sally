// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <cstdint>
#include <functional>
#include <string>

namespace sally::qt
{
// CSetSpeedLimDialog (IDD_SETSPEEDLIM, "Set Speed Limit"): not to use one, or a number and its unit
// (B/s, KB/s, MB/s, GB/s; the limit shown in the largest unit it divides into); the number and the
// unit enabled only with the limit chosen; OK checks the number (IDS_SPEEDLIMITSIZE, the edit focused)
class QtSpeedLimitDialog final : public QtDialogHost
{
public:
    QtSpeedLimitDialog(const CLanguageCatalog& catalog, bool useSpeedLimit, std::uint32_t speedLimit, const QtControlPainter& painter,
                       QWidget* owner, std::function<void(const std::wstring&, const std::wstring&)> showError);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    bool UseSpeedLimit() const { return use_; }
    std::uint32_t SpeedLimit() const { return limit_; }

protected:
    void Clicked(std::uint32_t id) override;
    bool Validate() override;
    void TransferFromControls() override;

private:
    void EnableControls();
    bool Using() const;

    const CLanguageCatalog& catalog_;
    std::function<void(const std::wstring&, const std::wstring&)> showError_;
    bool use_;
    std::uint32_t limit_;
};
}
