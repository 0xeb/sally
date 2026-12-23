// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <string>

bool FtpEncodePersistedText(const char* text, std::string& encoded) noexcept;
bool FtpDecodePersistedText(const char* encoded, std::string& text) noexcept;
