// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "QtPanel.h"
#include "common/ui/StockIconNames.h"

#include <string>
#include <vector>

namespace sally::qt
{
void LoadQtPanelIcons(const std::string& folderIconFile, QtPanelColors& colors);

QImage QtPanelDriveIcon(const QColor& face, const std::vector<StockIcon>& history,
                        const std::wstring& shellRoot = std::wstring());
QImage QtPanelDriveIcon(const QColor& face, const SalIconPixels& icon);
}
