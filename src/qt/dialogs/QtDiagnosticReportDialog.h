// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include "common/lang/LanguageCatalog.h"
#include <filesystem>
class QWidget;
namespace sally::qt
{
void QtOpenDiagnosticReports(const CLanguageCatalog& catalog, QWidget* owner,
                             const std::filesystem::path& selected = {}, bool automatic = false);
}
