// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <vector>

class CLanguageCatalog;

namespace sally::qt
{

class QtImportConfigDialog final
{
public:
    static bool Run(const CLanguageCatalog& catalog, const std::wstring& version, const std::wstring& defaultEntry,
                    const std::vector<int>& offered, int& load, std::vector<int>& remove);
};

}
