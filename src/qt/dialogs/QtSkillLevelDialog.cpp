// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtSkillLevelDialog.h"
#include "QtDialogControls.h"

#include "lang/lang.rh"

namespace sally::qt
{
namespace
{
constexpr std::uint32_t LevelRadios[] = {IDC_SL_BEGINNER, IDC_SL_INTERMEDIATE, IDC_SL_ADVANCED};
}

const SalLangDialog* QtSkillLevelDialog::Template(const CLanguageCatalog& catalog)
{
    return catalog.FindDialog(IDD_SKILLLEVEL);
}

QtSkillLevelDialog::QtSkillLevelDialog(const CLanguageCatalog& catalog, int level, const QtControlPainter& painter,
                                       QWidget* owner)
    : QtDialogHost(*Template(catalog), painter, owner), level_(level)
{
    if (level >= 0 && level < 3)
        if (auto* radio = dynamic_cast<QtDialogCheck*>(Control(LevelRadios[level])))
            CheckRadio(radio);
}

void QtSkillLevelDialog::TransferFromControls()
{
    for (int i = 0; i < 3; i++)
        if (const auto* radio = dynamic_cast<const QtDialogCheck*>(Control(LevelRadios[i])))
            if (radio->Checked())
                level_ = i;
}
}
