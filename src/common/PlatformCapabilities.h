// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

namespace sally
{

struct PlatformCapabilities
{
    bool supportsNtfsCompression = false;
    bool supportsNtfsEncryption = false;
    bool supportsNtfsPermissions = false;
    bool supportsWindowsShares = false;
    bool supportsSimpleMapi = false;
    bool supportsNativePluginDlls = false;
    bool supportsAlternateDataStreams = false;
    bool supportsDriveLetters = false;
    bool supportsShort83Paths = false;
    bool supportsShellFileUndo = false;
};

constexpr PlatformCapabilities PlatformCapabilitiesForWindows() noexcept
{
    return PlatformCapabilities{
        true,
        true,
        true,
        true,
        true,
        true,
        true,
        true,
        true,
        true,
    };
}

constexpr PlatformCapabilities PlatformCapabilitiesForPosix() noexcept
{
    return PlatformCapabilities{
        false,
        false,
        false,
        false,
        false,
        false,
        false,
        false,
        false,
        false,
    };
}

constexpr PlatformCapabilities CurrentPlatformCapabilities() noexcept
{
#ifdef _WIN32
    return PlatformCapabilitiesForWindows();
#else
    return PlatformCapabilitiesForPosix();
#endif
}

}
