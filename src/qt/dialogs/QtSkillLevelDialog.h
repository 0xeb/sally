// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

namespace sally::qt
{
class QtSkillLevelDialog final : public QtDialogHost
{
public:
    QtSkillLevelDialog(const CLanguageCatalog& catalog, int level, const QtControlPainter& painter, QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    int Level() const { return level_; }

protected:
    void TransferFromControls() override;

private:
    int level_ = 2;
};
}
