// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>
#include <string_view>

bool FtpRememberSelectedDirectory(std::wstring_view fileName,
                                  std::wstring& initDir) noexcept;

bool FtpParseTrailingPositiveIndex(std::string_view stem,
                                   size_t& digitsBegin, int& value) noexcept;
