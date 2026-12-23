// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

#include "renamer_text.h"

inline std::string EncodeFileNameUtf8(const wchar_t* wideName)
{
    std::string out;
    if (!TryWideToRenamerText(wideName, out))
        out.clear();
    return out;
}
