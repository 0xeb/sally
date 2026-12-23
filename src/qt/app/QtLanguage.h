// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "common/lang/LanguageCatalog.h"

#include <cstdint>
#include <string>
#include <vector>

namespace sally::qt
{
class QtLanguage
{
public:
    bool Load(const std::wstring& name, std::string& error);

    std::wstring String(uint32_t id) const;
    const CLanguageCatalog& Catalog() const { return catalog_; }

private:
    CLanguageCatalog catalog_;
};

struct QtLanguageInfo
{
    std::wstring persistedName;
    std::wstring displayName;
    std::wstring author;
    std::wstring web;
    std::wstring comment;
};
std::vector<QtLanguageInfo> QtBuiltinLanguages();
std::wstring QtLanguageDisplayName(const std::wstring& persistedName);
}
