// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#include <windows.h>
#include <functional>
#include <string_view>

DWORD Win32ReadPackerListingLines(HANDLE pipe, const std::function<bool(std::string_view)>& acceptLine);
