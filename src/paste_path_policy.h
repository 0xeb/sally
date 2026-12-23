// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <windows.h>
#include <string>

namespace sally
{

bool ResolvePastedFilePathW(const wchar_t* fullPath, DWORD attrs,
                            std::wstring& directoryOut, std::wstring& focusNameOut);

}
