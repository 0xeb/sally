// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

bool FTPParseWorkingDirectoryReply(std::string_view reply,
                                   std::string& directory) noexcept;

bool FTPParsePassiveReply(std::string_view reply, std::uint32_t& ip,
                          std::uint16_t& port) noexcept;

std::string_view FTPParseServerSystemReply(std::string_view reply) noexcept;
