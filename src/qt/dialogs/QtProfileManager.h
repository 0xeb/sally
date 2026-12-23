// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtDialogHost.h"

namespace sally::qt
{
    class QtProfileCatalog;
    void OpenQtProfileManager(const CLanguageCatalog& language, QtProfileCatalog& catalog, std::wstring draft,
                              QtDialogHost& owner, std::function<void()> closed);
}
