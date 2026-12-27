// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

#include "plugin_text_encoding.h"
#include "retained_text.h"

inline std::wstring SalWide(const char* text)
{
    std::wstring wide;
    if (text != NULL && !sally::plugin_text::DecodeAcp(text, wide))
        wide.clear();
    return wide;
}

inline bool SalNarrowExact(const wchar_t* text, std::string& bytes)
{
    if (text == NULL)
    {
        bytes.clear();
        return true;
    }
    return sally::plugin_text::EncodeAcpExact(text, bytes);
}
