// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <memory>
#include <string>

class ISalStringSource
{
public:
    virtual ~ISalStringSource() = default;
    virtual bool FindString(unsigned id, std::wstring& text) const = 0;
};

using SalLanguageCatalogProvider = std::shared_ptr<const ISalStringSource> (*)(const wchar_t* path);

void SalSetLanguageCatalogProvider(SalLanguageCatalogProvider provider);
