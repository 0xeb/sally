// SPDX-FileCopyrightText: 2023 Open Salamander Authors
// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "common/DriveInfoTexts.h"

#include <functional>
#include <string>

namespace sally::qt
{
// CDriveInfo (IDD_DRIVEINFO, "Drive Information"): the volume's name (editable), mount point, GUID path, serial
// number, type, used and free space and capacity in both forms, the cluster figures, the file system's name, long
// names and flags (common/DriveInfoTexts.h). OK with another name renames the volume ('setLabel': the error code,
// 0 when it worked); a failure says "Unable to change drive label." and keeps the dialog open.
class QtDriveInfoDialog final : public QtDialogHost
{
public:
    QtDriveInfoDialog(const CLanguageCatalog& catalog, const DriveInfoTexts& texts,
                      const QImage& driveIcon,
                      std::function<std::uint32_t(const std::wstring& label)> setLabel,
                      std::function<void(const std::wstring& title, const std::wstring& text)> showError,
                      std::function<std::wstring(std::uint32_t error)> errorText, const QtControlPainter& painter,
                      QWidget* owner);
    static const SalLangDialog* Template(const CLanguageCatalog& catalog);

protected:
    bool Validate() override;
    void Command(std::uint32_t id) override;

private:
    const CLanguageCatalog& catalog_;
    std::wstring oldName_;
    std::function<std::uint32_t(const std::wstring&)> setLabel_;
    std::function<void(const std::wstring&, const std::wstring&)> showError_;
    std::function<std::wstring(std::uint32_t)> errorText_;
};
}
