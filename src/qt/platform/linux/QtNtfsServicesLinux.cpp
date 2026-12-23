// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#include "../QtNtfsServices.h"

namespace sally::qt
{

bool QtPlatformSetNtfsCompression(const std::wstring&, bool, std::uint32_t* error)
{
    if (error != nullptr)
        *error = 1;
    return false;
}

bool QtPlatformSetNtfsEncryption(const std::wstring&, bool, std::uint32_t* error)
{
    if (error != nullptr)
        *error = 1;
    return false;
}

bool QtPlatformShowSecurityPermissions(std::uintptr_t, const std::wstring&)
{
    return false;
}

}
