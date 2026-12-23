// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

namespace sally::qt
{
class QtChangeCaseDialog final : public QtDialogHost
{
public:
    QtChangeCaseDialog(const CLanguageCatalog& catalog, bool selectionContainsDirectory, const QtControlPainter& painter,
                       QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    int FileNameFormat() const { return format_; }
    int Change() const { return change_; }
    bool SubDirs() const { return subDirs_; }

protected:
    void TransferFromControls() override;

private:
    int format_ = 2;
    int change_ = 0;
    bool subDirs_ = false;
};
}
