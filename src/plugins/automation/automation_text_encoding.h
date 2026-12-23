// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include "../shared/plugin_text_encoding.h"

#include <string>

namespace sally::automation_text
{

inline bool DecodeScriptSource(const char* bytes, size_t byteCount,
                               std::wstring& source) noexcept
{
    return sally::plugin_text::DecodeAcp(bytes, byteCount, source);
}

}
