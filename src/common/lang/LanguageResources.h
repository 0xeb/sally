// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "LanguageCatalog.h"

#include <cstdint>
#include <vector>

bool SalBuildDialogTemplate(const CLanguageCatalog& catalog, const SalLangDialog& dialog, std::vector<uint8_t>& out);
bool SalBuildMenuTemplate(const SalLangMenu& menu, std::vector<uint8_t>& out);
bool SalBuildAcceleratorTable(const SalLangAcceleratorTable& table, std::vector<uint8_t>& out);
