// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

#include <cstdint>
#include <string>

namespace sally::qt
{

bool QtPlatformSetNtfsCompression(const std::wstring& path, bool compress, std::uint32_t* error = nullptr);

bool QtPlatformSetNtfsEncryption(const std::wstring& path, bool encrypt, std::uint32_t* error = nullptr);

bool QtPlatformShowSecurityPermissions(std::uintptr_t ownerWinId, const std::wstring& path);

}
