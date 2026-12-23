// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <string_view>

#include <windows.h>

bool EncodeSplitBatchText(std::wstring_view text, std::string& bytes) noexcept;
bool DecodeSplitBatchText(std::string_view bytes, std::wstring& text) noexcept;
bool EscapeSplitBatchArgument(std::string_view bytes, std::string& escaped) noexcept;
bool EscapeSplitBatchEchoText(std::string_view bytes, std::string& escaped) noexcept;

bool FormatSplitLocalDateTime(const SYSTEMTIME& value, std::wstring& date,
                              std::wstring& time) noexcept;
