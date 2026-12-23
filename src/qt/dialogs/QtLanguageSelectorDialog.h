// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"
#include "../app/QtLanguage.h"

#include <string>
#include <vector>

namespace sally::qt
{
class QtDialogListView;

class QtLanguageSelectorDialog final : public QtDialogHost
{
public:
    QtLanguageSelectorDialog(const CLanguageCatalog& catalog, const std::wstring& persistedName, const QtControlPainter& painter,
                             QWidget* owner);

    static const SalLangDialog* Template(const CLanguageCatalog& catalog);
    const std::wstring& PersistedName() const { return persistedName_; }

protected:
    void TransferFromControls() override;

private:
    void FillControls();
    std::vector<QtLanguageInfo> items_;
    std::wstring persistedName_;
    QtDialogListView* list_ = nullptr;
};
}
