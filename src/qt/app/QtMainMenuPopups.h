// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../mainwindow/QtMainFrameSpec.h"
#include "../platform/QtPlatformServices.h"

#include <functional>
#include <string>
#include <vector>

namespace sally::qt
{
class QtLanguage;

std::vector<std::vector<QtMenuPopupRow>> MainMenuPopups(const QtLanguage& language, unsigned char skill,
                                                       std::vector<unsigned>* labelIds = nullptr);

std::vector<std::vector<QtMenuPopupRow>> FindMenuPopups(const std::function<std::wstring(std::uint32_t)>& text,
                                                       std::vector<std::wstring>* labels);

bool SpecialFolderCommand(unsigned id, QtSpecialFolder& folder);

void AssignHotKeys(std::vector<QtMenuPopupRow>& rows);
}
