// SPDX-FileCopyrightText: 2025-2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later

#pragma once

namespace sally::plugin_sdk
{

inline int ResolveBuiltForVersion(int reqVersion, int sdkVersion, int minimumReqVersion)
{
    if (reqVersion < minimumReqVersion)
        return reqVersion;
    return sdkVersion >= reqVersion ? sdkVersion : reqVersion;
}

inline bool IsLoadable(int builtForVersion, int currentSdkVersion)
{
    return builtForVersion == currentSdkVersion;
}

}
