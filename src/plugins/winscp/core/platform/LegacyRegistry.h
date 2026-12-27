// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once
#ifdef _WIN32
#include <windows.h>
#include <string>
namespace winscp {
std::string ReadWinScpRegistryExport(HKEY root, const std::wstring& sessionsKey);
}
#endif
