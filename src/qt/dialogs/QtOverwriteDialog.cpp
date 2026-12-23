// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "QtOverwriteDialog.h"

#include "QtDialogControls.h"
#include "lang/lang.rh"

namespace sally::qt
{
namespace
{
constexpr std::uint32_t IdYes = 6, IdNo = 7;
}

const SalLangDialog* QtOverwriteDialog::Template(const CLanguageCatalog& catalog, bool operation, bool folder)
{
    return catalog.FindDialog(folder ? IDD_DIROVERWRITE : operation ? IDD_OVERWRITE : IDD_OVERWRITE2);
}

QtOverwriteDialog::QtOverwriteDialog(const CLanguageCatalog& catalog, const std::wstring& overwritten,
                                     const std::wstring& overwrittenInfo, const std::wstring& with,
                                     const std::wstring& withInfo, wchar_t separator, const QtControlPainter& painter,
                                     QWidget* owner, bool operation, bool folder)
    : QtDialogHost(*Template(catalog, operation, folder), painter, owner)
{
    SetPathText(IDS_SOURCENAME, overwritten, separator);
    SetPathText(IDS_TARGETNAME, with, separator);
    if (QtDialogControl* info = Control(IDS_SOURCEATTR))
        info->SetText(overwrittenInfo);
    if (QtDialogControl* info = Control(IDS_TARGETATTR))
        info->SetText(withInfo);
}

void QtOverwriteDialog::Command(std::uint32_t id)
{
    if (id == IdYes || id == IdNo || id == IDB_ALL || id == IDB_SKIP || id == IDB_SKIPALL)
        End(static_cast<int>(id));
    else
        QtDialogHost::Command(id);
}
}
