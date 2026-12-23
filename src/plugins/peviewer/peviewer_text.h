// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <string_view>

#include <windows.h>

bool EncodePeviewerReportText(std::wstring_view text, std::string& bytes) noexcept;

bool EncodePeviewerReportTextLossy(std::wstring_view text, std::string& bytes) noexcept;

bool EncodePeviewerResourceName(std::wstring_view name, std::string& bytes) noexcept;
bool GetPeviewerLocaleLanguageText(LANGID language, std::string& text) noexcept;
bool FormatPeviewerTimestamp(DWORD timestamp, std::string& text) noexcept;
