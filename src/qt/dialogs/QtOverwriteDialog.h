// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

#include <string>

namespace sally::qt
{
class QtOverwriteDialog final : public QtDialogHost
{
public:
    QtOverwriteDialog(const CLanguageCatalog& catalog, const std::wstring& overwritten, const std::wstring& overwrittenInfo,
                      const std::wstring& with, const std::wstring& withInfo, wchar_t separator,
                      const QtControlPainter& painter, QWidget* owner, bool operation = false, bool folder = false);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog, bool operation = false, bool folder = false);

protected:
    void Command(std::uint32_t id) override;
};
}
