// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <array>
#include <cstddef>
#include <string>

namespace sally::dbviewer
{

constexpr std::size_t FindHistorySize = 10;
using FindHistoryEntries = std::array<std::wstring, FindHistorySize>;

bool RememberFindText(FindHistoryEntries& history, const std::wstring& text) noexcept;

}
